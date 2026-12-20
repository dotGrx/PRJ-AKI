#include "Wrestler/NMHandParts.h"

#include "Core/NMData.h"
#include "Wrestler/NMHandSet.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Wrestler/NMAnimInstance.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMHands, Log, All);

namespace
{
	// D_800484E0's order
	struct FNodeDef
	{
		int32 Part;
		const TCHAR* Bone;
		const TCHAR* BoneAlt;   // Interchange may rename "hand.R" (see NM::BoneGame)
		const TCHAR* SlotPrefix;
		int32 Side;
		bool bFingers;
	};
	const FNodeDef NodeDefs[4] = {
		{ 17, TEXT("hand.R"), TEXT("hand_R"), TEXT("part17_"), 1, false },
		{ 18, TEXT("fingers.R"), TEXT("fingers_R"), TEXT("part18_"), 1, true },
		{ 9, TEXT("hand.L"), TEXT("hand_L"), TEXT("part09_"), 0, false },
		{ 10, TEXT("fingers.L"), TEXT("fingers_L"), TEXT("part10_"), 0, true },
	};

	UStaticMesh* LoadModel(const UNMHandSet* Set, int32 File)
	{
		if (!Set || File < 0)
		{
			return nullptr;
		}
		const FString Name = NMPaths::Object(Set->ModelFolder.Path, Set->ModelNamePrefix + FString::Printf(TEXT("%04X"), File));
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *Name, nullptr, LOAD_NoWarn);
		if (!M)
		{
			UE_LOG(LogNMHands, Error, TEXT("NMHANDS model %s not imported (PRJAKI_ONLY=handparts)"), *Name);
		}
		return M;
	}
}

const UNMHandSet* UNMHandSet::For(ENMHandSet Set)
{
	const FString Key = StaticEnum<ENMHandSet>()->GetNameStringByValue(int64(Set));
	return LoadObject<UNMHandSet>(nullptr, *NMPaths::Object(FString(NMPaths::Game(Key)) + TEXT("/HandParts"), TEXT("DA_HandSet_") + Key), nullptr, LOAD_NoWarn);
}
UNMHandParts::UNMHandParts()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UNMHandParts::Setup(USkeletalMeshComponent* InBody, int32 InHandBody, const UNMHandSet* InSet, bool bInDefJamStyle)
{
	// a re-Setup must remove the last wrestler's swapped models, or they stay on a body without part sections
	for (FNode& Node : Nodes)
	{
		if (Node.Model)
		{
			Node.Model->SetVisibility(false);
		}
		Node.bModel = false;
		Node.Slot = Node.Section = INDEX_NONE;
		Node.Shown = 0;
	}
	Body = InBody;
	Set = InSet;
	// a Def Jam-style wrestler's clips have no hand events, so he keeps his own parts at rest
	bSharedAtRest = Set && Set->bSharedAtRest && !bInDefJamStyle;
	HandBody = Set && Set->Sides.Num() > 0 ? FMath::Clamp(InHandBody, 0, FMath::Max(Set->Sides[0].HandsByBody.Num() - 1, 0)) : 0;
	State = 0;
	USkeletalMesh* Asset = Body ? Cast<USkeletalMesh>(Body->GetSkinnedAsset()) : nullptr;
	if (!Asset || !Set)
	{
		UE_CLOG(Asset && !Set, LogNMHands, Error, TEXT("NMHANDS %s: no hand set (DA_HandSet_*, PRJAKI_ONLY=handparts)"), *GetNameSafe(Asset));
		return;
	}
	// NM has every model in memory before the first frame, so a swap never loads
	Loaded.Reset();
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (!Set->Sides.IsValidIndex(Side))
		{
			continue;
		}
		const FNMHandSide& S = Set->Sides[Side];
		for (int32 File : S.HandsByBody.IsValidIndex(HandBody) ? S.HandsByBody[HandBody].Ids : TArray<int32>())
		{
			Loaded.Add(LoadModel(Set, File));
		}
		for (int32 File : S.Fingers.Ids)
		{
			Loaded.Add(LoadModel(Set, File));
		}
	}
	const TArray<FName> Slots = Body->GetMaterialSlotNames();
	const FSkeletalMeshRenderData* Render = Asset->GetResourceForRendering();
	for (int32 N = 0; N < 4; ++N)
	{
		const FNodeDef& Def = NodeDefs[N];
		FNode& Node = Nodes[N];
		Node.Slot = Node.Section = INDEX_NONE;
		for (int32 I = 0; I < Slots.Num(); ++I)
		{
			if (Slots[I].ToString().StartsWith(Def.SlotPrefix))
			{
				Node.Slot = I;
			}
		}
		if (Render && Render->LODRenderData.Num() > 0)
		{
			const TIndirectArray<FSkeletalMeshLODRenderData>& LODs = Render->LODRenderData;
			for (int32 S = 0; S < LODs[0].RenderSections.Num(); ++S)
			{
				if (LODs[0].RenderSections[S].MaterialIndex == Node.Slot)
				{
					Node.Section = S;
				}
			}
		}
		const FName Bone = Body->GetBoneIndex(Def.Bone) != INDEX_NONE ? FName(Def.Bone) : FName(Def.BoneAlt);
		if (Node.Slot == INDEX_NONE || Node.Section == INDEX_NONE || Body->GetBoneIndex(Bone) == INDEX_NONE)
		{
			UE_CLOG(Slots.ContainsByPredicate([](const FName& N) { return N.ToString().StartsWith(TEXT("part")); }), LogNMHands, Error, TEXT("NMHANDS %s: part %d has no section or joint (slot %d section %d)"), *GetNameSafe(Asset), Def.Part,
				Node.Slot, Node.Section);
			Node.Slot = INDEX_NONE;
			continue;
		}
		if (!Node.Model)
		{
			Node.Model = NewObject<UStaticMeshComponent>(GetOwner(), FName(*FString::Printf(TEXT("HandPart%d"), Def.Part)));
			Node.Model->SetRenderCustomDepth(true);
			Node.Model->SetCustomDepthStencilValue(1);
			Node.Model->SetMobility(EComponentMobility::Movable);
			Node.Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Node.Model->SetVisibility(false);
			Node.Model->SetupAttachment(Body, Bone);
			Node.Model->RegisterComponent();
			Models.Add(Node.Model);
		}
		else if (Node.Model->GetAttachSocketName() != Bone)
		{
			Node.Model->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Bone);
		}
		const FTransform Rest(Asset->GetComposedRefPoseMatrix(Bone));
		Node.Model->SetRelativeTransform(FTransform(Rest.GetRotation().Inverse()));
		Body->ShowMaterialSection(Node.Slot, Node.Section, true, 0);
		Node.Model->SetVisibility(false);
		Node.bModel = false;
		Node.Shown = bSharedAtRest ? -1 : 0;
		// warm the pipeline states now, or the first swap leaves the hand missing for a few frames
		if (UStaticMesh* Warm = LoadModel(Set, ModelFile(N, 1)))
		{
			Node.Model->SetStaticMesh(Warm);
			Node.Model->SetMaterial(0, Body->GetMaterial(Node.Slot));
		}
	}
	if (bSharedAtRest)
	{
		Commit();
	}
}

int32 UNMHandParts::VariantOf(int32 N) const
{
	return Set && Set->StateVariants.IsValidIndex(N) && Set->StateVariants[N].Ids.IsValidIndex(State) ? Set->StateVariants[N].Ids[State] : 0;
}

int32 UNMHandParts::ModelFile(int32 N, int32 Variant) const
{
	const FNodeDef& Def = NodeDefs[N];
	if (!Set || !Set->Sides.IsValidIndex(Def.Side) || (Variant <= 0 && !bSharedAtRest))
	{
		return -1;
	}
	const int32 I = Variant - Set->VariantBase;
	const FNMHandSide& S = Set->Sides[Def.Side];
	const TArray<int32>& List = Def.bFingers ? S.Fingers.Ids : (S.HandsByBody.IsValidIndex(HandBody) ? S.HandsByBody[HandBody].Ids : S.Fingers.Ids);
	return I < 0 || List.Num() == 0 ? -1 : List[FMath::Min(I, List.Num() - 1)];
}

void UNMHandParts::SetState(int32 InState)
{
	if (InState >= 0 && InState < (Set ? Set->States : 0))
	{
		State = InState;
	}
}

void UNMHandParts::HandleEvent(int32 EventCode)
{
	if (EventCode >= 0xB0 && EventCode < 0xC8)
	{
		SetState(EventCode - 0xB0);
	}
}

void UNMHandParts::Commit()
{
	for (int32 N = 0; N < 4; ++N)
	{
		if (Nodes[N].Slot != INDEX_NONE && Nodes[N].Shown != VariantOf(N))
		{
			ApplyNode(N, VariantOf(N));
		}
	}
	// a body skinned to finger bones poses its fingers instead of swapping parts
	if (Body)
	{
		if (UNMAnimInstance* Anim = Cast<UNMAnimInstance>(Body->GetAnimInstance()))
		{
			Anim->SetHandState(State);
		}
	}
}

void UNMHandParts::ApplyNode(int32 N, int32 Variant)
{
	FNode& Node = Nodes[N];
	const FNodeDef& Def = NodeDefs[N];
	// func_8000DEC4
	const int32 File = ModelFile(N, Variant);
	UStaticMesh* Mesh = File >= 0 ? LoadModel(Set, File) : nullptr;
	if (!Mesh)
	{
		// func_8000E014
		Body->ShowMaterialSection(Node.Slot, Node.Section, true, 0);
		Node.Model->SetVisibility(false);
		Node.bModel = false;
		Node.Shown = Variant;
		return;
	}
	Node.Model->SetStaticMesh(Mesh);
	Node.Model->SetMaterial(0, Body->GetMaterial(Node.Slot));
	Node.Model->SetCastShadow(Body->CastShadow);
	Node.Model->bCastDynamicShadow = Body->bCastDynamicShadow;
	Node.Model->SetLightingChannels(Body->LightingChannels.bChannel0, Body->LightingChannels.bChannel1, Body->LightingChannels.bChannel2);
	Node.Model->SetVisibility(Body->IsVisible());
	Body->ShowMaterialSection(Node.Slot, Node.Section, false, 0);
	Node.bModel = true;
	Node.Shown = Variant;
	UE_LOG(LogNMHands, Verbose, TEXT("NMHANDS %s part %d variant %d model %04X (state %d)"), *GetNameSafe(GetOwner()), Def.Part, Variant, File, State);
}

void UNMHandParts::SyncVisibility()
{
	if (!Body)
	{
		return;
	}
	const bool bVisible = Body->IsVisible();
	for (const FNode& Node : Nodes)
	{
		if (Node.Model)
		{
			Node.Model->SetVisibility(bVisible && Node.bModel);
		}
	}
}
