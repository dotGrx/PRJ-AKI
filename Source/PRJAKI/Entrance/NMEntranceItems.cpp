#include "Entrance/NMEntranceItems.h"

#include "Arena/NMProps.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/StaticMesh.h"
#include "Animation/Skeleton.h"
#include "Animation/PreviewAssetAttachComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMItems, Log, All);

const TArray<FNMEntranceItem>* NMEntranceItems::ForCostume(const FString& Row, int32 Costume)
{
	// -NMItemFor=<row>,<weapon row>[,<walk>,<pose>]
	static FString ProbeRow;
	static TArray<FNMEntranceItem> ProbeItems;
	static bool bProbeRead = false;
	if (!bProbeRead)
	{
		bProbeRead = true;
		FString Arg;
		TArray<FString> Parts;
		if (FParse::Value(FCommandLine::Get(), TEXT("NMItemFor="), Arg, false) && Arg.ParseIntoArray(Parts, TEXT(",")) >= 2)
		{
			ProbeRow = Parts[0];
			FNMEntranceItem& It = ProbeItems.AddDefaulted_GetRef();
			It.Weapon.DataTable = LoadObject<UDataTable>(nullptr, NMPaths::WeaponsTable);
			It.Weapon.RowName = FName(*Parts[1]);
			It.WalkAnim = Parts.IsValidIndex(2) ? FName(*Parts[2]) : NAME_None;
			It.PoseAnim = Parts.IsValidIndex(3) ? FName(*Parts[3]) : NAME_None;
		}
	}
	if (!ProbeRow.IsEmpty() && Row == ProbeRow)
	{
		return &ProbeItems;
	}
	const UNMRosterData* Roster = UNMRosterData::Get();
	const UNMWrestlerData* W = Roster ? Roster->FindWrestler(Row) : nullptr;
	if (!W || !W->Attributes.Costumes.IsValidIndex(Costume))
	{
		return nullptr;
	}
	const TArray<FNMEntranceItem>& Items = W->Attributes.Costumes[Costume].EntranceItems;
	return Items.Num() > 0 ? &Items : nullptr;
}

USceneComponent* NMEntranceItems::Hold(AActor* Owner, USkeletalMeshComponent* Body, const FNMEntranceItem& Item)
{
	const FNMWeaponRow* Row = Item.Weapon.GetRow<FNMWeaponRow>(TEXT("NMEntranceItems"));
	if (!Owner || !Body || !Row || Row->Meshes.Num() == 0)
	{
		UE_LOG(LogNMItems, Error, TEXT("NMITEM %s: no weapon row %s (DT_NM_Weapons) or it has no parts"), *GetNameSafe(Owner), *Item.Weapon.RowName.ToString());
		return nullptr;
	}
	// glTF's "." can arrive as "_"
	const TCHAR* Side = Item.Hand == ENMItemHand::Left ? TEXT("L") : TEXT("R");
	FName Bone(*FString::Printf(TEXT("hand.%s"), Side));
	if (Body->GetBoneIndex(Bone) == INDEX_NONE)
	{
		Bone = FName(*FString::Printf(TEXT("hand_%s"), Side));
	}
	if (Body->GetBoneIndex(Bone) == INDEX_NONE)
	{
		UE_LOG(LogNMItems, Error, TEXT("NMITEM %s: the body has no hand.%s bone"), *GetNameSafe(Owner), Side);
		return nullptr;
	}
	const FTransform Grip = Item.bOwnGrip ? Item.Grip : Row->bBoneGrip ? Row->HandGrip : ANMObject::GripRelative(Body, Bone, Row->GripOffset);
	USceneComponent* Root = NewObject<USceneComponent>(Owner, MakeUniqueObjectName(Owner, USceneComponent::StaticClass(), TEXT("EntranceItem")));
	Root->SetMobility(EComponentMobility::Movable);
	// the socket as moved for this body
	const FName Socket = SocketName(Item.Hand);
	const USkeletalMesh* Asset = Body->GetSkeletalMeshAsset();
	if (Asset && Asset->FindSocket(Socket))
	{
		const FTransform Hold = ANMObject::GripRelativeOnMesh(Asset, Bone, FVector::ZeroVector);
		Root->SetupAttachment(Body, Socket);
		Root->RegisterComponent();
		Root->SetRelativeTransform(Grip * Hold.Inverse());
	}
	else
	{
		Root->SetupAttachment(Body, Bone);
		Root->RegisterComponent();
		Root->SetRelativeTransform(Grip);
	}
	for (const TSoftObjectPtr<UStaticMesh>& Soft : Row->Meshes)
	{
		UStaticMesh* Mesh = Soft.LoadSynchronous();
		if (!Mesh)
		{
			continue;
		}
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Owner);
		Part->SetStaticMesh(Mesh);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetRenderCustomDepth(true);
		Part->SetCustomDepthStencilValue(1);
		Part->SetupAttachment(Root);
		Part->RegisterComponent();
	}
	UE_LOG(LogNMItems, Log, TEXT("NMITEM %s holds %s (%s) in his %s hand (%s)"), *GetNameSafe(Owner), *Item.Weapon.RowName.ToString(), *Row->WeaponName,
		Item.Hand == ENMItemHand::Left ? TEXT("left") : TEXT("right"), Root->GetAttachSocketName() == Socket ? *Socket.ToString() : TEXT("the hand bone: no socket"));
	return Root;
}

FName NMEntranceItems::SocketName(ENMItemHand Hand)
{
	static const FName Right(TEXT("NM_Item_R")), Left(TEXT("NM_Item_L"));
	return Hand == ENMItemHand::Left ? Left : Right;
}

TArray<USkeletalMesh*> NMEntranceItems::AddItemSockets()
{
	TArray<USkeletalMesh*> Changed;
#if WITH_EDITOR
	const UNMRosterData* Roster = UNMRosterData::Get();
	if (!Roster)
	{
		return Changed;
	}
	auto Preview = [](const FNMCostumeStats* Costume, ENMItemHand Hand) -> UStaticMesh*
	{
		for (const FNMEntranceItem& It : Costume ? Costume->EntranceItems : TArray<FNMEntranceItem>())
		{
			const FNMWeaponRow* Row = It.Hand == Hand ? It.Weapon.GetRow<FNMWeaponRow>(TEXT("NMEntranceItems")) : nullptr;
			if (Row && Row->Meshes.Num() > 0)
			{
				return Row->Meshes[0].LoadSynchronous();
			}
		}
		return nullptr;
	};
	auto Add = [&Changed, &Preview](const TSoftObjectPtr<USkeletalMesh>& Soft, const FNMCostumeStats* Costume)
	{
		USkeletalMesh* M = Soft.IsNull() ? nullptr : Soft.LoadSynchronous();
		const USkeleton* Skel = M ? M->GetSkeleton() : nullptr;
		if (!Skel)
		{
			return;
		}
		for (const ENMItemHand Hand : { ENMItemHand::Right, ENMItemHand::Left })
		{
			const FName Socket = SocketName(Hand);
			const TCHAR* Side = Hand == ENMItemHand::Left ? TEXT("L") : TEXT("R");
			FName Bone(*FString::Printf(TEXT("hand.%s"), Side));
			if (Skel->GetReferenceSkeleton().FindBoneIndex(Bone) == INDEX_NONE)
			{
				Bone = FName(*FString::Printf(TEXT("hand_%s"), Side));
			}
			if (M->FindSocket(Socket) || Skel->GetReferenceSkeleton().FindBoneIndex(Bone) == INDEX_NONE)
			{
				continue;
			}
			const FTransform At = ANMObject::GripRelativeOnMesh(M, Bone, FVector::ZeroVector);
			USkeletalMeshSocket* S = NewObject<USkeletalMeshSocket>(M);
			S->SocketName = Socket;
			S->BoneName = Bone;
			S->RelativeLocation = At.GetLocation();
			S->RelativeRotation = At.Rotator();
			S->RelativeScale = FVector::OneVector;
			M->Modify();
			M->AddSocket(S, false);
			if (UStaticMesh* Item = Preview(Costume, Hand))
			{
				M->GetPreviewAttachedAssetContainer().AddAttachedObject(Item, Socket);
			}
			M->MarkPackageDirty();
			Changed.AddUnique(M);
		}
	};
	for (const TSoftObjectPtr<UNMWrestlerData>& Soft : Roster->Wrestlers)
	{
		const UNMWrestlerData* W = Soft.LoadSynchronous();
		if (!W)
		{
			continue;
		}
		const FNMWrestlerRow& R = W->Attributes;
		Add(R.Mesh, R.Costumes.IsValidIndex(0) ? &R.Costumes[0] : nullptr);
		for (int32 C = 0; C < R.Costumes.Num(); ++C)
		{
			Add(R.Costumes[C].Mesh, &R.Costumes[C]);
			Add(R.Costumes[C].EntranceMesh, &R.Costumes[C]);
		}
	}
#endif
	return Changed;
}

void NMEntranceItems::Release(USceneComponent* Root)
{
	if (!Root)
	{
		return;
	}
	TArray<USceneComponent*> Children;
	Root->GetChildrenComponents(true, Children);
	for (USceneComponent* C : Children)
	{
		C->DestroyComponent();
	}
	Root->DestroyComponent();
}

UNiagaraComponent* NMEntranceItems::PlayParticle(USceneComponent* Root, const FNMEntranceItem& Item)
{
	UNiagaraSystem* System = Item.Particle.IsNull() ? nullptr : Item.Particle.LoadSynchronous();
	if (!Root || !System)
	{
		return nullptr;
	}
	UNiagaraComponent* C = UNiagaraFunctionLibrary::SpawnSystemAttached(System, Root, NAME_None, Item.ParticleAt.GetLocation(), Item.ParticleAt.Rotator(),
		EAttachLocation::KeepRelativeOffset, true);
	UE_LOG(LogNMItems, Log, TEXT("NMITEM particle %s on %s"), *System->GetName(), *Item.Weapon.RowName.ToString());
	return C;
}
