#include "Core/NMData.h"
#include "Wrestler/NMMoveTuningData.h"
#include "Core/NMTableAsset.h"

#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Animation/PreviewAssetAttachComponent.h"
#include "Serialization/JsonWriter.h"
#include "Entrance/NMEntrance.h"
#include "Entrance/NMEntranceItems.h"
#include "JsonObjectConverter.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Wrestler/NMAkiBodies.h"
#include "Wrestler/NMAkiLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialParameterCollection.h"
#include "Story/NMStoryEngine.h"
#include "Core/NMPaths.h"
#include "Core/NMAssetIndex.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMData, Log, All);

namespace
{
	FNMMoveRow MakeRow(const FNMMoveSlot& At, int32 Slot, const UNMMoveDefinition* Def)
	{
		FNMMoveRow R;
		static_cast<FNMMoveData&>(R) = Def->Move;
		R.Slot = Slot;
		R.Grapple = At.Grapple;
		R.Button = At.Button;
		R.Direction = At.Direction;
		R.MinDistance = At.MinDistance;
		R.MaxDistance = At.MaxDistance;
		R.CounterSlot = Def->CounterSlotOffset ? Slot + Def->CounterSlotOffset : 0;
		return R;
	}
}

void UNMMoveset::BuildTable(TArray<FNMMoveRow>& Out, const TMap<int32, UNMMoveDefinition*>& Overrides) const
{
	Out.Reset();
	TSet<int32> Used;
	struct FPlaced { int32 Slot; const UNMMoveDefinition* Def; };
	TArray<FPlaced> Pending;
	for (const FNMMoveSlot& S : Slots)
	{
		UNMMoveDefinition* const* Over = Overrides.Find(S.Slot);
		const UNMMoveDefinition* Def = Over ? *Over : S.Move.Get();
		if (!Def)
		{
			UE_LOG(LogNMData, Warning, TEXT("%s: slot 0x%X has no move"), *GetName(), S.Slot);
			continue;
		}
		Out.Add(MakeRow(S, S.Slot, Def));
		Used.Add(S.Slot);
		Pending.Add({ S.Slot, Def });
	}
	for (const TPair<int32, UNMMoveDefinition*>& O : Overrides)
	{
		if (O.Value && !Used.Contains(O.Key))
		{
			FNMMoveSlot S;
			S.Slot = O.Key;
			S.Move = O.Value;
			Out.Add(MakeRow(S, O.Key, O.Value));
			Used.Add(O.Key);
			Pending.Add({ O.Key, O.Value });
		}
	}
	for (int32 I = 0; I < Pending.Num(); ++I)
	{
		const FPlaced P = Pending[I];
		for (const FNMMoveSlot& F : P.Def->FollowUps)
		{
			const int32 Slot = P.Slot + F.Slot;
			if (F.Move && !Used.Contains(Slot))
			{
				Used.Add(Slot);
				Out.Add(MakeRow(F, Slot, F.Move));
				Pending.Add({ Slot, F.Move.Get() });
			}
		}
	}
}

const UNMMoveDefinition* UNMMoveset::FindMove(int32 Slot) const
{
	for (const FNMMoveSlot& S : Slots)
	{
		if (S.Slot == Slot)
		{
			return S.Move;
		}
	}
	return nullptr;
}

void UNMWrestlerData::PostLoad()
{
	Super::PostLoad();
	if (Attributes.bVPW2Walkout)
	{
		Attributes.WalkoutStyle = ENMWalkoutStyle::VPW2;
		Attributes.bVPW2Walkout = false;
	}
}

UNMRosterData* UNMRosterData::Get()
{
	return LoadObject<UNMRosterData>(nullptr, NMPaths::RosterData);
}

UNMWrestlerData* UNMRosterData::FindWrestler(const FString& CharacterId) const
{
	const FString Asset = TEXT("CH_") + CharacterId;
	for (const TSoftObjectPtr<UNMWrestlerData>& W : Wrestlers)
	{
		if (W.GetAssetName() == Asset)
		{
			return W.LoadSynchronous();
		}
	}
	return nullptr;
}

FString FNMWrestlerRef::Row() const
{
	if (Wrestler.IsNull())
	{
		return FString();
	}
	FString R = Wrestler.GetAssetName();
	R.RemoveFromStart(TEXT("CH_"));
	return R;
}

int32 FNMWrestlerRef::NMId() const
{
	return IsSet() ? NMStoryRoster::IdOfRow(Row()) : 0;
}

int32 FNMWrestlerRef::Packed() const
{
	const int32 Id = NMId();
	return Id == 0 ? 0 : (Id & 0xFFF) | Type() << 12;
}

FNMWrestlerRef FNMWrestlerRef::Make(const FString& InRow, int32 InType)
{
	FNMWrestlerRef R;
	R.Costume = (InType & 3) + 1;
	if (InRow.IsEmpty())
	{
		return R;
	}
	const FString Asset = TEXT("CH_") + InRow;
	if (const UNMRosterData* Roster = UNMRosterData::Get())
	{
		for (const TSoftObjectPtr<UNMWrestlerData>& W : Roster->Wrestlers)
		{
			if (W.GetAssetName() == Asset)
			{
				R.Wrestler = W;
				return R;
			}
		}
	}
	R.Wrestler = TSoftObjectPtr<UNMWrestlerData>(NMAssetIndex::Find(NMAssetIndex::EKind::Characters, FName(*Asset)));
	return R;
}

FNMWrestlerRef FNMWrestlerRef::FromPacked(int32 Packed)
{
	const int32 Id = Packed & 0xFFF;
	return Make(Id != 0 ? NMStoryRoster::RowOfId(Id) : FString(), (Packed >> 12) & 3);
}

static const UNMEngineConfig* EngineConfig()
{
	static const TSoftObjectPtr<UNMEngineConfig> Engine{ FSoftObjectPath(NMPaths::EngineData) };
	return Engine.LoadSynchronous();
}

bool FNMWrestlerRow::IsModular(int32 Costume) const
{
	if (!Costumes.IsValidIndex(Costume) || !Costumes[Costume].Appearance.IsSet())
	{
		return false;
	}
	static const bool bAll = FParse::Param(FCommandLine::Get(), TEXT("NMAkiBodies"));
	return bAll || Costumes[Costume].BuildMethod == ENMBodyBuild::AkiModular;
}

bool FNMWrestlerRow::HasBody() const
{
	if (!Mesh.IsNull())
	{
		return true;
	}
	for (int32 C = 0; C < Costumes.Num(); ++C)
	{
		if (IsModular(C))
		{
			return true;
		}
	}
	return false;
}

int32 FNMWrestlerRow::AkiBodyType(int32 Costume, const UNMAkiLibrary** OutLibrary) const
{
	if (!Costumes.IsValidIndex(Costume) || !Costumes[Costume].Appearance.IsSet())
	{
		return -1;
	}
	const UNMAkiLibrary* Lib = Costumes[Costume].Appearance.Library.LoadSynchronous();
	const int32 Base = Costumes[Costume].Appearance.BodyBase;
	if (!Lib || !Lib->Tables.BodyBases.IsValidIndex(Base))
	{
		return -1;
	}
	if (OutLibrary)
	{
		*OutLibrary = Lib;
	}
	return Lib->Tables.BodyBases[Base].BodyType;
}

int32 FNMWrestlerRow::HandBodyFor(int32 Costume) const
{
	const UNMAkiLibrary* Lib = nullptr;
	const int32 BT = AkiBodyType(Costume, &Lib);
	return Lib && Lib->Tables.BodyTypes.IsValidIndex(BT) ? Lib->Tables.BodyTypes[BT].HandBody : HandBody;
}

USkeletalMesh* FNMWrestlerRow::BodyForCostume(int32 Costume, bool bEntrance) const
{
	if (IsModular(Costume))
	{
		if (UNMAkiBodies* Bodies = UNMAkiBodies::Get())
		{
			if (USkeletalMesh* Body = Bodies->Body(Costumes[Costume].Appearance, !bEntrance))
			{
				return Body;
			}
		}
		UE_LOG(LogNMData, Error, TEXT("NMDATA %s Type %d: no assembled body (its appearance or the part library); the whole mesh instead"), *DisplayName, Costume + 1);
	}
	if (bEntrance && Costumes.IsValidIndex(Costume) && !Costumes[Costume].EntranceMesh.IsNull())
	{
		return Costumes[Costume].EntranceMesh.LoadSynchronous();
	}
	return MeshForCostume(Costume).LoadSynchronous();
}

uint32 FNMWrestlerRow::Params34Word() const
{
	static constexpr uint32 StanceBits[] = {0x8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x200};
	static constexpr uint32 EntryBits[] = {0, 0x8000, 0x10000, 0x20000, 0x40000, 0x80000};
	static constexpr uint32 EvadeBits[] = {0, 0x100000, 0x200000, 0x400000};
	// the edit writes Turnbuckle Climbing twice: fields 0xF (0x800000 / 0x1000000) and 0x10 (0x2000000 / 0x4000000)
	const bool bJumpClimb = ClimbStyle == ENMClimbStyle::Jump;
	return (FighterType == ENMFighterType::ProWrestler ? 1u : FighterType == ENMFighterType::Combo ? 2u : 4u)
		| StanceBits[StanceBitSet()]
		| (0x400u << FMath::Min(int32(WeightClass), 2))
		| (bIrishWhipAbility ? 0x2000u : 0u)
		| (bMountInsteadOfPin ? 0x4000u : 0u)
		| EntryBits[FMath::Min(int32(RingEntry), 5)]
		| EvadeBits[FMath::Min(int32(WhipEvasionMove), 3)]
		| (bJumpClimb ? 0x1000000u | 0x4000000u : 0x800000u | 0x2000000u);
}

const FNMReversalVariant* FNMMoveData::PickReversalVariant() const
{
	const float Roll = FMath::FRand();
	float Sum = 0.f;
	for (const FNMReversalVariant& V : ReversalVariants)
	{
		Sum += V.Chance;
		if (Roll < Sum && V.AttackerMontage && V.ReceiverMontage)
		{
			return &V;
		}
	}
	return nullptr;
}

FName FNMWrestlerRow::StyledAnim(FName Field) const
{
	const FNameProperty* Prop = FindFProperty<FNameProperty>(FNMBaseAnims::StaticStruct(), Field);
	if (!Prop)
	{
		return NAME_None;
	}
	// a stance picked in the dropdown wins over the gameplay style's
	const FName ByStance = StanceAnim(Field);
	if (GameplayStyle == ENMGameplayStyle::DefJam && ByStance.IsNone())
	{
		if (const UNMEngineConfig* Config = EngineConfig())
		{
			const FName Styled = *Prop->ContainerPtrToValuePtr<FName>(&Config->DefJamAnims);
			if (!Styled.IsNone())
			{
				return Styled;
			}
		}
	}
	return ByStance.IsNone() ? *Prop->ContainerPtrToValuePtr<FName>(&Anims) : ByStance;
}

FNMStanceSource NMStanceSource(ENMStance Stance)
{
	const int32 V = int32(Stance);
	if (V >= int32(ENMStance::DJV0) && V <= int32(ENMStance::DJV9))
	{
		return {ENMStanceGame::Vendetta, V - int32(ENMStance::DJV0)};
	}
	if (V >= int32(ENMStance::FFNY0) && V <= int32(ENMStance::FFNY16))
	{
		const int32 N = V - int32(ENMStance::FFNY0);
		return {ENMStanceGame::FightForNY, N < 10 ? N : N + 1};
	}
	switch (Stance)
	{
	case ENMStance::NMSet3: return {ENMStanceGame::NoMercy, 3};
	case ENMStance::NMSet5: return {ENMStanceGame::NoMercy, 5};
	case ENMStance::VPW2Wrestling: return {ENMStanceGame::VPW2, 0};
	case ENMStance::VPW2Shoot: return {ENMStanceGame::VPW2, 1};
	case ENMStance::VPW2MartialArts: return {ENMStanceGame::VPW2, 2};
	case ENMStance::VPW2Normal: return {ENMStanceGame::VPW2, 4};
	case ENMStance::VPW2Women: return {ENMStanceGame::VPW2, 6};
	default: break;
	}
	static constexpr int32 SetOf[] = {0, 1, 2, 4, 6};
	return {ENMStanceGame::NoMercy, SetOf[FMath::Clamp(V, 0, 4)]};
}

int32 FNMWrestlerRow::StanceSet() const
{
	const FNMStanceSource Source = NMStanceSource(Stance);
	return Source.Game == ENMStanceGame::NoMercy ? Source.Index : 0;
}

int32 FNMWrestlerRow::StanceBitSet() const
{
	const FNMStanceSource Source = NMStanceSource(Stance);
	return Source.Game == ENMStanceGame::NoMercy || Source.Game == ENMStanceGame::VPW2 ? Source.Index : 0;
}

namespace
{
	struct FStanceTTables
	{
		int32 Idle[7] = {}, Walk[7][4] = {}, RunLoop[7] = {}, Block[7] = {}, BlockHit[7] = {};
	};
	/** Rebuilt when the asset changes; game thread only. */
	const FStanceTTables& StanceT()
	{
		static TNMTableCache<FStanceTTables> Cache;
		return Cache.Get([](FStanceTTables& T)
		{
			const UNMMoveTuningData& D = UNMMoveTuningData::Get();
			(void)D;
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Clips = [](const TArray<TSoftObjectPtr<UAnimMontage>>& L, int32* Out, int32 N, int32 Less) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I].IsNull() ? 0 : NMMoveTuning::AnimId(L[I]) - Less; } };
			(void)Ints; (void)Floats; (void)Clips;
			Clips(D.Vpw2StanceIdle, T.Idle, 7, 0);
			for (int32 I = 0; I < 7 && I < D.Vpw2StanceWalks.Num(); ++I) { Clips(D.Vpw2StanceWalks[I].Clips, T.Walk[I], 4, 0); }
			Clips(D.StanceRunLoop, T.RunLoop, 7, 0);
			Clips(D.StanceBlock, T.Block, 7, 0);
			Clips(D.StanceBlockHit, T.BlockHit, 7, 0);
		});
	}
}

FName FNMWrestlerRow::StanceAnim(FName Field) const
{
	const FNMStanceSource Source = NMStanceSource(Stance);
	if (Source.Game == ENMStanceGame::Vendetta || Source.Game == ENMStanceGame::FightForNY)
	{
		return Field == TEXT("Idle") ? FName(*FString::Printf(TEXT("A_%04X"), (Source.Game == ENMStanceGame::Vendetta ? 0xD000 : 0xB000) + Source.Index)) : NAME_None;
	}
	const int32 Set = Source.Index;
	if (Source.Game == ENMStanceGame::VPW2)
	{
		// func3_8014173C
		static constexpr int32 DirOf[] = {0, 1, 1, 2, 3, 3};
		static const FName WalkFields[] = {TEXT("WalkForward"), TEXT("WalkLeftBack"), TEXT("WalkLeft"), TEXT("WalkBack"), TEXT("WalkRight"), TEXT("WalkRightBack")};
		if (Field == TEXT("Idle"))
		{
			return FName(*FString::Printf(TEXT("A_%04X"), StanceT().Idle[Set]));
		}
		for (int32 Dir = 0; Dir < 6; ++Dir)
		{
			if (Field == WalkFields[Dir])
			{
				return FName(*FString::Printf(TEXT("A_%04X"), StanceT().Walk[Set][DirOf[Dir]]));
			}
		}
	}
	if (Set == 0)
	{
		return NAME_None;
	}
	// func_80130364
	static const FName Walks[] = {TEXT("WalkForward"), TEXT("WalkLeftBack"), TEXT("WalkLeft"), TEXT("WalkBack"), TEXT("WalkRight"), TEXT("WalkRightBack")};
	int32 Id = 0;
	if (Field == TEXT("Idle"))
	{
		Id = 0x2DD9 + Set;
	}
	else if (Field == TEXT("Run"))
	{
		Id = StanceT().RunLoop[Set];
	}
	else if (Field == TEXT("RunStart") && Set == 6)
	{
		Id = 0x2E3C;
	}
	else if (Field == TEXT("RunStop") && Set == 6)
	{
		Id = 0x2E47;
	}
	else if (Field == TEXT("Block"))
	{
		Id = StanceT().Block[Set];
	}
	else if (Field == TEXT("BlockHit"))
	{
		Id = StanceT().BlockHit[Set];
	}
	else
	{
		for (int32 Dir = 0; Dir < 6; ++Dir)
		{
			if (Field == Walks[Dir])
			{
				Id = 0x2DE8 + 6 * Set + Dir;   // func_80130690
			}
		}
	}
	return Id ? FName(*FString::Printf(TEXT("A_%04X"), Id)) : NAME_None;
}

FName FNMWrestlerRow::StyledLying(int32 Posture) const
{
	if (GameplayStyle == ENMGameplayStyle::DefJam)
	{
		if (const UNMEngineConfig* Config = EngineConfig())
		{
			const int32 Index = Posture - 20;
			if (Config->DefJamAnims.LyingLoops.IsValidIndex(Index))
			{
				return Config->DefJamAnims.LyingLoops[Index];
			}
		}
	}
	return NAME_None;
}

TArray<USkeletalMesh*> UNMDataImportLibrary::AddBeltSockets()
{
	return UNMEntrance::AddBeltSockets();
}

TArray<USkeletalMesh*> UNMDataImportLibrary::AddItemSockets()
{
	return NMEntranceItems::AddItemSockets();
}

FString UNMDataImportLibrary::SaveMeshSockets(USkeletalMesh* Mesh)
{
	if (!Mesh)
	{
		return FString();
	}
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Sockets, Previews;
	for (const USkeletalMeshSocket* S : Mesh->GetMeshOnlySocketList())
	{
		if (!S)
		{
			continue;
		}
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("Name"), S->SocketName.ToString());
		O->SetStringField(TEXT("Bone"), S->BoneName.ToString());
		O->SetArrayField(TEXT("Location"), { MakeShared<FJsonValueNumber>(S->RelativeLocation.X), MakeShared<FJsonValueNumber>(S->RelativeLocation.Y),
			MakeShared<FJsonValueNumber>(S->RelativeLocation.Z) });
		O->SetArrayField(TEXT("Rotation"), { MakeShared<FJsonValueNumber>(S->RelativeRotation.Pitch), MakeShared<FJsonValueNumber>(S->RelativeRotation.Yaw),
			MakeShared<FJsonValueNumber>(S->RelativeRotation.Roll) });
		O->SetArrayField(TEXT("Scale"), { MakeShared<FJsonValueNumber>(S->RelativeScale.X), MakeShared<FJsonValueNumber>(S->RelativeScale.Y),
			MakeShared<FJsonValueNumber>(S->RelativeScale.Z) });
		Sockets.Add(MakeShared<FJsonValueObject>(O));
	}
#if WITH_EDITOR
	const FPreviewAssetAttachContainer& Container = Mesh->GetPreviewAttachedAssetContainer();
	for (int32 I = 0; I < Container.Num(); ++I)
	{
		if (const UObject* Obj = Container[I].GetAttachedObject())
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("Object"), Obj->GetPathName());
			O->SetStringField(TEXT("To"), Container[I].AttachedTo.ToString());
			Previews.Add(MakeShared<FJsonValueObject>(O));
		}
	}
#endif
	Root->SetArrayField(TEXT("Sockets"), Sockets);
	Root->SetArrayField(TEXT("Previews"), Previews);
	FString Out;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(Root, Writer);
	return Out;
}

int32 UNMDataImportLibrary::RestoreMeshSockets(USkeletalMesh* Mesh, const FString& Saved)
{
#if !WITH_EDITOR
	return 0;
#else
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Saved);
	if (!Mesh || Saved.IsEmpty() || !FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		return 0;
	}
	auto Vec = [](const TSharedPtr<FJsonObject>& O, const TCHAR* Field, const FVector& Default) -> FVector
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		return O->TryGetArrayField(Field, A) && A->Num() == 3 ? FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber()) : Default;
	};
	int32 Count = 0;
	Mesh->Modify();
	const TArray<TSharedPtr<FJsonValue>>* Sockets = nullptr;
	if (Root->TryGetArrayField(TEXT("Sockets"), Sockets))
	{
		for (const TSharedPtr<FJsonValue>& V : *Sockets)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O.IsValid())
			{
				continue;
			}
			const FName Name(*O->GetStringField(TEXT("Name")));
			USkeletalMeshSocket* S = nullptr;
			for (USkeletalMeshSocket* Own : Mesh->GetMeshOnlySocketList())
			{
				if (Own && Own->SocketName == Name)
				{
					S = Own;
				}
			}
			if (!S)
			{
				S = NewObject<USkeletalMeshSocket>(Mesh);
				S->SocketName = Name;
				Mesh->AddSocket(S, false);
			}
			S->BoneName = FName(*O->GetStringField(TEXT("Bone")));
			S->RelativeLocation = Vec(O, TEXT("Location"), FVector::ZeroVector);
			const FVector R = Vec(O, TEXT("Rotation"), FVector::ZeroVector);
			S->RelativeRotation = FRotator(R.X, R.Y, R.Z);
			S->RelativeScale = Vec(O, TEXT("Scale"), FVector::OneVector);
			++Count;
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* Previews = nullptr;
	if (Root->TryGetArrayField(TEXT("Previews"), Previews))
	{
		FPreviewAssetAttachContainer& Container = Mesh->GetPreviewAttachedAssetContainer();
		for (const TSharedPtr<FJsonValue>& V : *Previews)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			UObject* Obj = O.IsValid() ? LoadObject<UObject>(nullptr, *O->GetStringField(TEXT("Object")), nullptr, LOAD_NoWarn) : nullptr;
			const FName To = O.IsValid() ? FName(*O->GetStringField(TEXT("To"))) : NAME_None;
			if (Obj && Container.GetAttachedObjectByAttachName(To) != Obj)
			{
				Container.AddAttachedObject(Obj, To);
			}
		}
	}
	Mesh->MarkPackageDirty();
	return Count;
#endif
}

int32 UNMDataImportLibrary::UseMeshFingerJoints(USkeleton* Skeleton)
{
	int32 Count = 0;
#if WITH_EDITOR
	if (Skeleton)
	{
		const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
		for (const TCHAR* Side : { TEXT("L"), TEXT("R") })
		{
			for (const TCHAR* Finger : { TEXT("index1"), TEXT("index2"), TEXT("middle1"), TEXT("middle2"), TEXT("ring1"), TEXT("ring2"), TEXT("pinky1"), TEXT("pinky2"), TEXT("thumb0"), TEXT("thumb1"), TEXT("thumb2") })
			{
				int32 Bone = Ref.FindBoneIndex(FName(*FString::Printf(TEXT("%s.%s"), Finger, Side)));
				if (Bone == INDEX_NONE)
				{
					Bone = Ref.FindBoneIndex(FName(*FString::Printf(TEXT("%s_%s"), Finger, Side)));
				}
				if (Bone != INDEX_NONE)
				{
					Skeleton->SetBoneTranslationRetargetingMode(Bone, EBoneTranslationRetargetingMode::Skeleton);
					++Count;
				}
			}
		}
		for (int32 Bone = 0; Bone < Ref.GetRawBoneNum(); ++Bone)
		{
			const FString Name = Ref.GetBoneName(Bone).ToString();
			if (Name.StartsWith(TEXT("face_")) || Name.StartsWith(TEXT("ffny_")))
			{
				// Fight for NY's mouth corners move in its mouth poses: their library's translations must come through
				const bool bMoves = Name == TEXT("ffny_L_Lip") || Name == TEXT("ffny_R_Lip");
				Skeleton->SetBoneTranslationRetargetingMode(Bone, bMoves ? EBoneTranslationRetargetingMode::Animation : EBoneTranslationRetargetingMode::Skeleton);
				++Count;
			}
		}
	}
#endif
	return Count;
}

int32 UNMDataImportLibrary::MatchCollectionIds(UMaterialParameterCollection* Collection, UMaterial* From)
{
	int32 Changed = 0;
#if WITH_EDITORONLY_DATA
	if (!Collection || !From)
	{
		return 0;
	}
	for (UMaterialExpression* E : From->GetExpressions())
	{
		const UMaterialExpressionCollectionParameter* C = Cast<UMaterialExpressionCollectionParameter>(E);
		if (!C || C->Collection != Collection)
		{
			continue;
		}
		for (FCollectionVectorParameter& P : Collection->VectorParameters)
		{
			if (P.ParameterName == C->ParameterName && P.Id != C->ParameterId)
			{
				P.Id = C->ParameterId;
				++Changed;
			}
		}
		for (FCollectionScalarParameter& P : Collection->ScalarParameters)
		{
			if (P.ParameterName == C->ParameterName && P.Id != C->ParameterId)
			{
				P.Id = C->ParameterId;
				++Changed;
			}
		}
	}
	if (Changed)
	{
		Collection->Modify();
		Collection->PostEditChange();
	}
#endif
	return Changed;
}

int32 UNMDataImportLibrary::MergeMeshBones(USkeletalMesh* Mesh, USkeleton* Skeleton)
{
	int32 Added = 0;
#if WITH_EDITOR
	if (Mesh && !Skeleton)
	{
		Skeleton = Mesh->GetSkeleton();
	}
	if (Mesh && Skeleton)
	{
		const int32 Before = Skeleton->GetReferenceSkeleton().GetRawBoneNum();
		if (Skeleton->MergeAllBonesToBoneTree(Mesh))
		{
			Added = Skeleton->GetReferenceSkeleton().GetRawBoneNum() - Before;
			if (Added > 0)
			{
				Skeleton->MarkPackageDirty();
			}
			if (Mesh->GetSkeleton() != Skeleton)
			{
				Mesh->SetSkeleton(Skeleton);
				Mesh->MarkPackageDirty();
			}
		}
		else
		{
			Added = -1;
		}
	}
#endif
	return Added;
}

bool UNMDataImportLibrary::FillFromJson(UObject* Asset, const FString& Json)
{
	TSharedPtr<FJsonObject> Obj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!Asset || !FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid())
	{
		return false;
	}
	return FJsonObjectConverter::JsonObjectToUStruct(Obj.ToSharedRef(), Asset->GetClass(), Asset);
}

