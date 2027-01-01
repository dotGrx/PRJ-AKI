#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMMoveTuningData.h"
#include "Core/NMTableAsset.h"
#include "Match/Types/RoyalRumble/NMRumble.h"
#include "Arena/NMFFNYEntity.h"

#include "Wrestler/NMAnimInstance.h"
#include "Arena/NMRopes.h"
#include "Arena/NMRingActor.h"
#include "Match/NMMatchGameMode.h"
#include "Backstage/NMBackstageMatch.h"
#include "Camera/NMMatchCamera.h"
#include "AI/NMAIController.h"
#include "Match/NMReferee.h"
#include "Match/NMMatchTally.h"
#include "Arena/NMArena.h"
#include "Wrestler/NMHandParts.h"
#include "Wrestler/NMHandSet.h"
#include "Core/NMGameInstance.h"
#include "FX/NMBloodSweat.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StreamableManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/PlatformTime.h"
#include "Misc/PackageName.h"
#include "Core/NMPaths.h"
#include "Core/NMAssetIndex.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMWrestler, Log, All);

namespace
{
	struct FWrestlerTTables
	{
		float RopeHitOffsets[6] = {}, RopeReboundOffsets[16] = {};
		int32 Limit[6] = {};
		int32 HunchStrong[4] = {}, HunchWeak[4][2] = {}, MidStrong[4] = {}, MidWeak[4] = {}, DazedStrong[4] = {}, DazedWeak[4] = {}, ApronKick[4] = {};
		int32 Flinch[7] = {}, HeightClass[7] = {}, DazeOf[5] = {}, DownOf[5] = {}, Daze[3] = {}, Down[3] = {};
		float OldR[20] = {}, SubmissionDelta[3][3] = {}, BloodySpirit[3] = {};
		int32 Pick[4] = {}, Flat[4][5] = {}, Seated[4][3] = {};
	};
	/** UNMMoveTuningData in the shapes this file's code reads, made again when the asset changes (game thread only). */
	const FWrestlerTTables& WrestlerT()
	{
		static TNMTableCache<FWrestlerTTables> Cache;
		return Cache.Get([](FWrestlerTTables& T)
		{
			const UNMMoveTuningData& D = UNMMoveTuningData::Get();
			(void)D;
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Clips = [](const TArray<TSoftObjectPtr<UAnimMontage>>& L, int32* Out, int32 N, int32 Less) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I].IsNull() ? 0 : NMMoveTuning::AnimId(L[I]) - Less; } };
			(void)Ints; (void)Floats; (void)Clips;
			Floats(D.RopeHitOffsets, T.RopeHitOffsets, 6);
			Floats(D.RopeReboundOffsets, T.RopeReboundOffsets, 16);
			Ints(D.Vpw2WalkLastFrame, T.Limit, 6);
			Ints(D.HunchedStrongChance, T.HunchStrong, 4);
			for (int32 I = 0; I < 4 && I < D.HunchedWeakWeights.Num(); ++I) { T.HunchWeak[I][0] = D.HunchedWeakWeights[I].X; T.HunchWeak[I][1] = D.HunchedWeakWeights[I].Y; }
			Ints(D.RunningStrongChance, T.MidStrong, 4);
			Ints(D.RunningWeakChance, T.MidWeak, 4);
			Ints(D.DazedStrongChance, T.DazedStrong, 4);
			Ints(D.ApronKickChance, T.ApronKick, 4);
			Ints(D.DazedWeakChance, T.DazedWeak, 4);
			Clips(D.FlinchByHitHeight, T.Flinch, 7, 0);
			Ints(D.HeightClassOfHitHeight, T.HeightClass, 7);
			Clips(D.DazeByHeightClass, T.DazeOf, 5, 0);
			Clips(D.DownByHeightClass, T.DownOf, 5, 0);
			Clips(D.ThrownDaze, T.Daze, 3, 0);
			Clips(D.ThrownDown, T.Down, 3, 0);
			Floats(D.DefaultHitRadii, T.OldR, 20);
			for (int32 I = 0; I < 3 && I < D.SubmissionDelta.Num(); ++I) { Floats(D.SubmissionDelta[I].Values, T.SubmissionDelta[I], 3); }
			Floats(D.BleedingSpirit, T.BloodySpirit, 3);
			Ints(D.BorrowedTauntSlots, T.Pick, 4);
			for (int32 I = 0; I < 4 && I < D.PickUpFlat.Num(); ++I) { Clips(D.PickUpFlat[I].Clips, T.Flat[I], 5, 0); }
			for (int32 I = 0; I < 4 && I < D.PickUpSeated.Num(); ++I) { Clips(D.PickUpSeated[I].Clips, T.Seated[I], 3, 0); }
		});
	}
}

namespace
{
	const FName NAME_Pelvis(TEXT("pelvis"));

	constexpr int32 MaskABLR = int32(ENMButton::A) | int32(ENMButton::B) | int32(ENMButton::L) | int32(ENMButton::R);
	constexpr int32 MaskHoldCommand = int32(ENMButton::A) | int32(ENMButton::B) | int32(ENMButton::L) | int32(ENMButton::Taunt)
		| int32(ENMButton::CUp) | int32(ENMButton::CDown) | int32(ENMButton::CRight);

	FVector2D YawDir(float Deg)
	{
		const float R = FMath::DegreesToRadians(Deg);
		return FVector2D(FMath::Cos(R), FMath::Sin(R));
	}

	float DirYaw(const FVector2D& D)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
	}

	/** Actor-local ground offset (X forward, Y left, NM style) -> world, for an actor facing Deg. */
	FVector2D LocalToWorld(const FVector2D& Local, float Deg)
	{
		const FVector2D F = YawDir(Deg);
		const FVector2D Right(-F.Y, F.X);
		return F * Local.X - Right * Local.Y;
	}

	FVector2D Rotate2D(const FVector2D& V, float Deg)
	{
		const float R = FMath::DegreesToRadians(Deg), C = FMath::Cos(R), S = FMath::Sin(R);
		return FVector2D(V.X * C - V.Y * S, V.X * S + V.Y * C);
	}

	bool IsFreeState(ENMState S)
	{
		return S == ENMState::Idle || S == ENMState::Walk || S == ENMState::Block;
	}

	/** func_80130690: the walk anim's index from d = facing - move direction (NM units). */
	int32 WalkIndex(float D)
	{
		const float A = FMath::Abs(D) * 4096.f / 360.f;
		if (A <= float(0x154)) return 0;
		if (A >= float(0x6AB)) return 3;
		if (D < 0.f) return A < float(0x38E) ? 1 : 2;
		return A < float(0x38E) ? 5 : 4;
	}

	const FName WalkFields[6] = { "WalkForward", "WalkLeftBack", "WalkLeft", "WalkBack", "WalkRight", "WalkRightBack" };

	/** Game-space location of the first of the given bones that exists (importers write "hand.L" or "hand_L"). */
	bool BoneWorld(const USkeletalMeshComponent* Mesh, std::initializer_list<const TCHAR*> Names, FVector& Out)
	{
		for (const TCHAR* N : Names)
		{
			if (Mesh && Mesh->GetBoneIndex(N) != INDEX_NONE)
			{
				Out = NM::DrawnToGame(FVector(Mesh->GetBoneLocation(N)));
				return true;
			}
		}
		return false;
	}
}

ANMWrestler::ANMWrestler()
{
	// Logic is stepped by the match game mode; the actor tick only places the shadows after animation.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetRenderCustomDepth(true);
	Mesh->SetCustomDepthStencilValue(NMStencil::Wrestler);
	Mesh->SetupAttachment(Root);
	// NM animations face model -z, which the glTF import puts on UE -Y; turn it onto the actor's +X.
	Mesh->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
	Mesh->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Mesh->SetAnimInstanceClass(UNMAnimInstance::StaticClass());
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->bCastDynamicShadow = true;
	HandParts = CreateDefaultSubobject<UNMHandParts>(TEXT("HandParts"));
}

void ANMWrestler::InitWrestler(const UNMWrestlerData* InData, const UNMEngineConfig* InConfig, const FVector2D& GroundPos, float FacingDeg, int32 InSlot)
{
	Data = InData;
	Row = InData->Attributes;
	Config = InConfig;
	Slot = InSlot;
	{
		// -NMMove<n>=<hex slot>:<MD asset>[,...]: that move in that slot for this match (unsaved).
		TMap<int32, UNMMoveDefinition*> Overrides;
		FString Spec;
		if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMMove%d="), InSlot + 1), Spec, false))
		{
			TArray<FString> Parts;
			Spec.ParseIntoArray(Parts, TEXT(","));
			for (const FString& P : Parts)
			{
				FString S, Name;
				if (P.Split(TEXT(":"), &S, &Name))
				{
					if (UNMMoveDefinition* Def = NMAssetIndex::Load<UNMMoveDefinition>(NMAssetIndex::EKind::Moves, Name))
					{
						Overrides.Add(int32(FParse::HexNumber(*S)), Def);
					}
				}
			}
		}
		// -NMMoveset<n>=<Key>: another character's moveset (MS_<Key>) on this body for this match.
		const UNMMoveset* UseMoveset = InData->Moveset;
		FString MovesetKey;
		if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMMoveset%d="), InSlot + 1), MovesetKey))
		{
			if (const UNMMoveset* Other = NMAssetIndex::Load<UNMMoveset>(NMAssetIndex::EKind::Characters, TEXT("MS_") + MovesetKey))
			{
				UseMoveset = Other;
			}
			else
			{
				UE_LOG(LogNMWrestler, Warning, TEXT("-NMMoveset%d=%s: no such moveset"), InSlot + 1, *MovesetKey);
			}
		}
		if (UseMoveset)
		{
			UseMoveset->BuildTable(MoveTable, Overrides);
		}
		MoveSlotIndex.Reset();
		for (int32 I = 0; I < MoveTable.Num(); ++I)
		{
			MoveSlotIndex.Add(MoveTable[I].Slot, I);
		}
	}
	// -NMCostume<n>=<1..4>
	const UNMGameInstance* SetupGI = Cast<UNMGameInstance>(GetGameInstance());
	Costume = SetupGI && SetupGI->Setup.bActive ? (InSlot == 2 ? SetupGI->Setup.RefCostume : SetupGI->Setup.Costume[FMath::Clamp(InSlot, 0, 1)]) : 0;
	if (CostumeOverride >= 0)
	{
		Costume = CostumeOverride;
	}
	int32 CostumeArg = 0;
	if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMCostume%d="), InSlot + 1), CostumeArg))
	{
		Costume = FMath::Clamp(CostumeArg - 1, 0, 3);
	}
	if (USkeletalMesh* SkMesh = Row.BodyForCostume(Costume))
	{
		Mesh->SetSkeletalMesh(SkMesh);
	}
	Mesh->SetRelativeScale3D(FVector(Row.BodyScaleFor(Costume)));
	Mesh->SetAnimInstanceClass(UNMAnimInstance::StaticClass());
	AnimInst = Cast<UNMAnimInstance>(Mesh->GetAnimInstance());
	if (AnimInst)
	{
		AnimInst->SetDefJamFace(Row.GameplayStyle == ENMGameplayStyle::DefJam);
	}
	HandParts->Setup(Mesh, Row.HandBodyFor(Costume), UNMHandSet::For(Row.HandSet), Row.GameplayStyle == ENMGameplayStyle::DefJam);
	// -NMStance<n>=<stance>: an ENMStance entry by name (DJV3, FFNY11, Shoot) or by number.
	FString StanceArg;
	if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMStance%d="), InSlot + 1), StanceArg))
	{
		const UEnum* Stances = StaticEnum<ENMStance>();
		const int64 Value = StanceArg.IsNumeric() ? FCString::Atoi64(*StanceArg) : Stances->GetValueByNameString(StanceArg);
		if (Value != INDEX_NONE && Stances->IsValidEnumValue(Value))
		{
			Row.Stance = ENMStance(Value);
		}
		else
		{
			UE_LOG(LogNMWrestler, Warning, TEXT("-NMStance%d=%s: no such stance"), InSlot + 1, *StanceArg);
		}
	}

	Base.Reset();
	AnimCache.Reset();
	for (TFieldIterator<FNameProperty> It(FNMBaseAnims::StaticStruct()); It; ++It)
	{
		UAnimMontage* Seq = ResolveAnim(Row.StyledAnim(It->GetFName()));
		if (!Seq && !Row.StanceAnim(It->GetFName()).IsNone())
		{
			UE_LOG(LogNMWrestler, Warning, TEXT("%s: stance anim %s missing, using %s"), *Row.DisplayName, *Row.StanceAnim(It->GetFName()).ToString(),
				*It->ContainerPtrToValuePtr<FName>(&Row.Anims)->ToString());
			Seq = ResolveAnim(*It->ContainerPtrToValuePtr<FName>(&Row.Anims));
		}
		if (Seq)
		{
			Base.Add(It->GetFName(), Seq);
		}
	}
	StyleLoops.Reset();
	for (int32 Posture = 20; Posture <= 43; ++Posture)
	{
		if (UAnimMontage* Loop = ResolveAnim(Row.StyledLying(Posture)))
		{
			StyleLoops.Add(Loop);
		}
	}
	StyleSitLoops.Reset();
	for (int32 Posture = 44; Posture <= 45; ++Posture)
	{
		if (UAnimMontage* Loop = ResolveAnim(Row.StyledLying(Posture)))
		{
			StyleSitLoops.Add(Loop);
		}
	}
	const int32 Moves = MoveTable.Num();
	UE_LOG(LogNMWrestler, Log, TEXT("%s: mesh %s, %d base anims, %d moves, %d animations loaded"), *Row.DisplayName,
		*GetNameSafe(Mesh->GetSkeletalMeshAsset()), Base.Num(), Moves, AnimCache.Num());

	Mesh->SetCastShadow(true);
	Mesh->bCastDynamicShadow = true;
	{
		// Never bleeding at a match start; health and the parts come from the slot's save.
		const ANMReferee::FSlotSave& S = ANMReferee::SlotSave(InSlot);
		bBleedingFlag = false;
		FaceState = -1;
		MaxHealth = Condition = float(S.B[0]);
		BodyPart[0] = S.B[1];
		BodyPart[1] = S.B[4];
		BodyPart[2] = S.B[2];
		BodyPart[3] = S.B[3];
		BodyPart[4] = S.B[5];
		TiredPart = S.B[7] > 3 ? 0 : int8(S.B[7]);
		UE_LOG(LogNMWrestler, Log, TEXT("%s: slot %d load: health %d, parts %d %d %d %d %d, bleeding byte %d (not read), E7 %d"),
			*Row.DisplayName, InSlot, S.B[0], S.B[1], S.B[4], S.B[2], S.B[3], S.B[5], S.B[6], S.B[7] > 3 ? 0 : S.B[7]);
		if (bBleedingFlag)
		{
			ApplyBloodLook();
		}
	}
	int32 FaceStateArg = -1;   // -NMFaceState<slot>=<0..6 mist, 7 blood>: on from the start
	if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMFaceState%d="), InSlot + 1), FaceStateArg))
	{
		ApplyFaceState(FaceStateArg);
	}
	FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMHealth%d="), InSlot + 1), Condition);   // -NMHealth<n>= / -NMMaxHealth<n>=
	FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMMaxHealth%d="), InSlot + 1), MaxHealth);
	float PartsOverride = -1.f;
	if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMParts%d="), InSlot + 1), PartsOverride))
	{
		for (float& P : BodyPart) { P = PartsOverride; }
	}
	{
		// -NMPartN<slot>=<part 0..3>,<health>: that part at that health, and the one he holds.
		FString Spec, K, V;
		if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMPartN%d="), InSlot + 1), Spec, false) && Spec.Split(TEXT(","), &K, &V))
		{
			TiredPart = int8(FMath::Clamp(FCString::Atoi(*K), 0, 3));
			BodyPart[TiredPart] = FCString::Atof(*V);
		}
	}
	float SpiritOverride = -1.f;
	if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMSpirit%d="), InSlot + 1), SpiritOverride))
	{
		ChangeSpirit(SpiritOverride - Spirit, false);
	}
	float ConditionOverride = -1.f;
	if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMCondition%d="), InSlot + 1), ConditionOverride))
	{
		Condition = ConditionOverride;
	}
	Ground = PrevGround = GroundPos;
	PrevBaseZ = BaseZ();
	// -NMFace1=<deg>: starting facing (0 = +X), held through the pre-bell idle up to -NMFaceHold1=<updates> (default 40).
	if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMFace%d="), InSlot + 1), FacingDeg))
	{
		FaceTestYaw = FacingDeg;
		FaceTestHold = 40;
		FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMFaceHold%d="), InSlot + 1), FaceTestHold);
	}
	Facing = PrevFacing = FacingDeg;
	State = ENMState::Idle;
	PlayAnim(StanceAnim(), true, 0);
	UpdatePresentation(1.f, 0.f);
}

UAnimMontage* ANMWrestler::ResolveAnim(FName Name)
{
	if (Name.IsNone())
	{
		return nullptr;
	}
	if (const TObjectPtr<UAnimMontage>* Found = AnimCache.Find(Name))
	{
		return Found->Get();
	}
	UAnimMontage* Seq = NMMontages::Load(Name);
	if (!Seq)
	{
		UE_LOG(LogNMWrestler, Warning, TEXT("%s: missing animation %s"), *Row.DisplayName, *Name.ToString());
	}
	AnimCache.Add(Name, Seq);
	return Seq;
}

void ANMWrestler::PreloadMoveAnims()
{
	// The move rows hold their montages, so they are loaded with the moveset. The rest is the engine's generic block, that NMAnim(id) computes at run time.
	TSet<FName> Names;
	// Every clip of the generic block, so no family is missed.
	const TMap<FName, FSoftObjectPath>& Clips = NMAssetIndex::All(NMAssetIndex::EKind::Montages);
	for (const TPair<FName, FSoftObjectPath>& A : Clips)
	{
		const FString S = A.Key.ToString();
		if (S.Len() == 6 && S.StartsWith(TEXT("A_")) && FParse::HexNumber(*S.Mid(2)) < 0x3300)
		{
			Names.Add(A.Key);
		}
	}
	TArray<FSoftObjectPath> Paths;
	for (const FName& N : Names)
	{
		const FString S = N.ToString();
		if (N.IsNone() || !S.StartsWith(TEXT("A_")) || AnimCache.Contains(N))
		{
			continue;
		}
		Paths.Add(Clips.FindChecked(N));
	}
	if (Paths.Num() == 0)
	{
		return;
	}
	static FStreamableManager Streamable;
	static TArray<TSharedPtr<FStreamableHandle>> Pending;
	Pending.RemoveAll([](const TSharedPtr<FStreamableHandle>& H) { return !H.IsValid() || H->HasLoadCompletedOrStalled(); });
	const double T0 = FPlatformTime::Seconds();
	TWeakObjectPtr<ANMWrestler> WeakThis(this);
	bMovePreloadPending = true;
	Pending.Add(Streamable.RequestAsyncLoad(Paths, FStreamableDelegate::CreateLambda([WeakThis, Paths, T0]()
	{
		ANMWrestler* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		int32 Added = 0;
		for (const FSoftObjectPath& P : Paths)
		{
			if (UAnimMontage* Seq = Cast<UAnimMontage>(P.ResolveObject()))
			{
				if (!Self->AnimCache.Contains(Seq->GetFName()))
				{
					Self->AnimCache.Add(Seq->GetFName(), Seq);
					++Added;
				}
			}
		}
		Self->bMovePreloadPending = false;
		UE_LOG(LogNMWrestler, Log, TEXT("%s: preloaded %d move anims (%d requested) in %.0f ms"), *Self->Row.DisplayName, Added, Paths.Num(),
			(FPlatformTime::Seconds() - T0) * 1000.0);
	}), FStreamableManager::AsyncLoadHighPriority));
}

UAnimMontage* ANMWrestler::BaseAnim(FName Field) const
{
	if (HeldObject)
	{
		if (UAnimMontage* Held = HeldBaseAnim(Field))
		{
			return Held;
		}
	}
	if (IsTired())
	{
		int32 Id = 0;
		if (Field == TEXT("Idle")) { Id = 0x2DE2 + TiredPart; }
		else if (Field == TEXT("Block")) { Id = 0x2E59 + TiredPart; }
		else if (Field == TEXT("BlockHit")) { Id = 0x2E60 + TiredPart; }
		else
		{
			for (int32 D = 0; D < 6; ++D)
			{
				if (Field == WalkFields[D]) { Id = 0x2E15 + 6 * TiredPart + D; }
			}
		}
		if (Id)
		{
			if (UAnimMontage* Tired = const_cast<ANMWrestler*>(this)->NMAnim(Id))
			{
				return Tired;
			}
		}
	}
	if (UAnimMontage* Far = Vpw2FarAnim(Field))
	{
		return Far;
	}
	const TObjectPtr<UAnimMontage>* Found = Base.Find(Field);
	return Found ? Found->Get() : nullptr;
}

UAnimMontage* ANMWrestler::Vpw2FarIdleAnim() const
{
	return NMStanceSource(Row.Stance).Game == ENMStanceGame::VPW2 ? const_cast<ANMWrestler*>(this)->NMAnim(0x2DE0) : nullptr;
}

UAnimMontage* ANMWrestler::Vpw2FarAnim(FName Field) const
{
	// VPW2's stance sets only: within 340 of the opponent the stance's own idle and walk, beyond 360 the neutral ones, between them
	// whichever he is playing now.
	if (!Opponent || NMStanceSource(Row.Stance).Game != ENMStanceGame::VPW2)
	{
		return nullptr;
	}
	bool bWalk = false;
	for (int32 D = 0; D < 6; ++D)
	{
		bWalk |= Field == WalkFields[D];
	}
	if (!bWalk && Field != TEXT("Idle"))
	{
		return nullptr;
	}
	UAnimMontage* Far = bWalk ? const_cast<ANMWrestler*>(this)->NMAnim(0x2E06) : Vpw2FarIdleAnim();
	if (!Far)
	{
		return nullptr;
	}
	const float Dist = float(FVector2D::Distance(PelvisWorld(), Opponent->PelvisWorld()));
	if (Dist < 340.f)
	{
		return nullptr;
	}
	return 360.f < Dist || CurAnim == Far ? Far : nullptr;
}

FName ANMWrestler::GetAnimName() const
{
	return CurAnim ? CurAnim->GetFName() : NAME_None;
}

FVector ANMWrestler::GetFocusPoint() const
{
	return GetActorLocation() + FVector(0.f, 0.f, 90.f);
}

int32 ANMWrestler::AnimLengthFrames(const UAnimMontage* Seq) const
{
	return Seq ? FMath::Max(1, FMath::RoundToInt(Seq->GetPlayLength() * NM::FrameRate) + 1) : 1;
}

bool ANMWrestler::AnimAtLastFrame() const
{
	// the last frame of the anim, or the end of a cycle for a looping one
	return !CurAnim || AnimFrame >= AnimLengthFrames(CurAnim) - 1;
}

// A bone in the anim, in mesh-component space (the Def Jam rig has frames between the pelvis and the root).
static FTransform AnimBoneComponent(const UAnimMontage* Seq, int32 Bone, double TimeSeconds)
{
	const FReferenceSkeleton& Ref = Seq->GetSkeleton()->GetReferenceSkeleton();
	const FAnimExtractContext Ctx(TimeSeconds);
	FTransform Component = FTransform::Identity;
	for (int32 B = Bone; Ref.GetParentIndex(B) != INDEX_NONE; B = Ref.GetParentIndex(B))
	{
		FTransform L;
		NMMontages::Source(Seq)->GetBoneTransform(L, FSkeletonPoseBoneIndex(B), Ctx, false);
		Component = Component * L;
	}
	return Component;
}

FVector2D ANMWrestler::PelvisGround(const UAnimMontage* Seq, float TimeSeconds) const
{
	if (!Seq || !Seq->GetSkeleton())
	{
		return FVector2D::ZeroVector;
	}
	const int32 Bone = Seq->GetSkeleton()->GetReferenceSkeleton().FindBoneIndex(NAME_Pelvis);
	if (Bone == INDEX_NONE)
	{
		return FVector2D::ZeroVector;
	}
	const FTransform T = AnimBoneComponent(Seq, Bone, double(TimeSeconds));
	// The mesh is yawed +90; in game space NM's model is the drawn model mirrored in x.
	const FVector Local = NM::AnimLocalToGame(Mesh->GetRelativeRotation().RotateVector(T.GetLocation()));
	return FVector2D(Local.X, -Local.Y);
}

float ANMWrestler::PelvisLocalHeight(const UAnimMontage* Seq, float TimeSeconds) const
{
	if (!Seq || !Seq->GetSkeleton())
	{
		return 0.f;
	}
	const int32 Bone = Seq->GetSkeleton()->GetReferenceSkeleton().FindBoneIndex(NAME_Pelvis);
	return Bone == INDEX_NONE ? 0.f : float(AnimBoneComponent(Seq, Bone, double(TimeSeconds)).GetLocation().Z);
}

void ANMWrestler::EndPose(const UAnimMontage* Seq, float& OutPelvisHeight, bool& bOutFaceUp) const
{
	OutPelvisHeight = 90.f;
	bOutFaceUp = true;
	if (!Seq || !Seq->GetSkeleton())
	{
		return;
	}
	const FReferenceSkeleton& Ref = Seq->GetSkeleton()->GetReferenceSkeleton();
	const int32 Bone = Ref.FindBoneIndex(NAME_Pelvis);
	if (Bone == INDEX_NONE)
	{
		return;
	}
	const FTransform T = AnimBoneComponent(Seq, Bone, double(Seq->GetPlayLength()));
	OutPelvisHeight = T.GetLocation().Z;
	FTransform RefComponent = FTransform::Identity;
	for (int32 B = Bone; Ref.GetParentIndex(B) != INDEX_NONE; B = Ref.GetParentIndex(B))
	{
		RefComponent = RefComponent * Ref.GetRefBonePose()[B];
	}
	const FQuat Delta = T.GetRotation() * RefComponent.GetRotation().Inverse();
	bOutFaceUp = Delta.RotateVector(FVector(0.f, 1.f, 0.f)).Z >= 0.f;
}

/** One of Fight for NY's armed clips. */
static bool IsWeaponSetClip(const UAnimMontage* M)
{
	if (!M)
	{
		return false;
	}
	const FString Name = M->GetName();
	if (Name.Len() != 6 || !Name.StartsWith(TEXT("A_B1")))
	{
		return false;
	}
	const int32 Id = FCString::Strtoi(*Name + 2, nullptr, 16);
	return Id >= 0xB1B4 && Id <= 0xB1E3;
}

void ANMWrestler::PlayAnim(UAnimMontage* Seq, bool bLoop, int32 Blend, bool bForceAnchor)
{
	if (!Seq)
	{
		bRebaseAnchorSet = false;
		return;
	}
	// NM's pain loops match the end pose of NM's moves, so they cut in. A gameplay style's are only close, so they fade in.
	if (Blend == 1 && (StyleLoops.Contains(Seq) || StyleSitLoops.Contains(Seq)))
	{
		Blend = 3;
	}
	// Fight for NY's armed clips meet none of NM's poses, so a cut into or out of one snaps; they cross-fade as that game does.
	if (!(Blend & 2) && CurAnim && Seq != CurAnim && (IsWeaponSetClip(Seq) || IsWeaponSetClip(CurAnim)))
	{
		Blend |= 2;
	}
	LastBlendArg = Blend;
	if (PendingTurn != 0.f)
	{
		Facing = FRotator::NormalizeAxis(Facing + PendingTurn);
		PrevFacing = Facing;
		PendingTurn = 0.f;
	}
	if (((Blend & 1) || bForceAnchor) && CurAnim)
	{
		// Keep the body where it is: the anchor is the pelvis as last displayed, moved only by this update's base translations.
		const FVector2D Anchor = bPosedValid ? PosedPelvis + (Ground - BeginGround)
			: bRebaseAnchorSet ? RebaseAnchor
			: Ground + LocalToWorld(PelvisGround(CurAnim, float(AnimFrame) / NM::FrameRate), Facing);
		const FVector2D NewGround = Anchor - LocalToWorld(PelvisGround(Seq, 0.f), Facing);
		static const bool bLogAnchor = FParse::Param(FCommandLine::Get(), TEXT("NMLogAnchor"));
		if (bLogAnchor)
		{
			const FVector Shown = NM::DrawnToGame(FVector(Mesh->GetBoneLocation(NAME_Pelvis)));
			UE_LOG(LogNMWrestler, Log, TEXT("NMANCHOR %s u%d %s f%d -> %s anchor (%.1f,%.1f) shown (%.1f,%.1f) new pelvis0 (%.1f,%.1f) set %d"),
				*Row.DisplayName, CurrentUpdate, *CurAnim->GetName(), AnimFrame, *Seq->GetName(), Anchor.X, Anchor.Y, Shown.X, Shown.Y,
				PelvisGround(Seq, 0.f).X, PelvisGround(Seq, 0.f).Y, bRebaseAnchorSet ? 1 : 0);
		}
		if (Blend & 8)
		{
			// Ladder departures: the base's height is also re-based so the body stays where it is shown, whatever height the new clip is authored at.
			const float ShownZ = bPosedValid ? PosedPelvisZ + (BaseZ() - BeginBaseZ) : BaseZ() + PelvisLocalHeight(CurAnim, float(AnimFrame) / NM::FrameRate);
			const float Delta = ShownZ - (BaseZ() + PelvisLocalHeight(Seq, 0.f));
			BaseZOffset += Delta;
			PrevBaseZ += Delta;
			BeginBaseZ += Delta;
		}
		PrevGround += NewGround - Ground;
		if (bPosedValid)
		{
			// A re-base is not a translation: a second anchored anim set in the same update must still anchor on the shown pelvis.
			BeginGround += NewGround - Ground;
		}
		Ground = NewGround;
	}
	bRebaseAnchorSet = false;
	if (Seq != CurAnim && RingRopes)
	{
		RingRopes->ReleaseWrestler(this);
	}
	if (bHeightPending)
	{
		// The old pose kept showing until now, so the new height starts with this anim and the blend correction carries the pose across.
		HeightLevel = PendingHeight;
		bHeightPending = false;
		PrevBaseZ = BaseZ();
	}
	int32 LoopFlag = 0;
	bLoop |= NMNotifies::FindEvent(Seq, ENMEvent::Loop, LoopFlag);
	bLoopWrapAnchored = Seq == CurAnim && (((Blend & 1) != 0) || bForceAnchor);
	if (Seq != CurAnim)
	{
		HandParts->SetState(0);
	}
	CurAnim = Seq;
	AnimFrame = 0;
	AnimAge = 0;
	ShownFrame = 0;
	bAnimLoop = bLoop;
	if (AnimInst)
	{
		const bool bFade = (Blend & 2) != 0;
		const float Frames = bFade ? 5.f : (Blend != 0 || bForceAnchor ? 3.f : 0.f);
		AnimInst->PlayMontage(Seq, 0.f, Frames / NM::FrameRate, bFade);
		bBlendCorrectionPending = Frames > 0.f;
	}
}

int32 ANMWrestler::CommitAnimEnd()
{
	RebaseAnchor = Ground + LocalToWorld(PelvisGround(CurAnim, float(AnimFrame) / NM::FrameRate), Facing);
	bRebaseAnchorSet = true;
	int32 Units = 0;
	if (NMNotifies::FindEvent(CurAnim, ENMEvent::FacingChange, Units) && Units != 0)
	{
		// Applied when the next animation starts. NM's angle grows by Units and game yaw is 90 - angle, so the yaw turns by -Units.
		const int32 Signed = Units >= 2048 ? Units - 4096 : Units;
		PendingTurn = NM::GameToDrawnTurn(float(Signed) * (360.f / 4096.f));
	}
	int32 Posture = -1;
	NMNotifies::FindEvent(CurAnim, ENMEvent::Posture, Posture);
	return Posture;
}

void ANMWrestler::ApplyPosture(int32 Posture, bool bPostureMap)
{
	if (Location == ENMLocation::Apron && (Posture < 0 || Posture <= 1 || Posture == 3 || Posture == 4 || Posture == 5 || Posture == 13))
	{
		SettleOnApron(Posture == 4);
		return;
	}
	if (!bPostureMap && (Posture == 2 || Posture == 4 || Posture == 7 || Posture == 8 || Posture == 10 || (Posture >= 20 && Posture <= 47)))
	{
		bRise8A10 = false;
		SetState(ENMState::Recover);
		return;
	}
	if (Posture < 0)
	{
		SettleFromPose(bPostureMap);
	}
	else if (Posture >= 20 && Posture <= 47)
	{
		GoDown(Posture);
	}
	else if (Posture == 3)
	{
		StartDazed();
	}
	else if (Posture == 7 || Posture == 8)
	{
		EnterCornerPosture(Posture, false);
	}
	else if (Posture == 10)
	{
		StartTreeOfWoe();
	}
	else if (Posture == 12)
	{
		StartForcedRun();
	}
	else if (Posture == 6)
	{
		ToIdle();
	}
	else if (Posture == 4)
	{
		StartHunched();
	}
	else
	{
		bRise8A10 = Posture == 0 || Posture == 1 || Posture == 2 || Posture == 13 || Posture == 49;
		SetState(ENMState::Recover);
	}
}

void ANMWrestler::SettleFromPose(bool bPostureMap)
{
	// An anim without a posture code (data-driven fallbacks only): lying takes the posture path.
	float Height;
	bool bFaceUp;
	EndPose(CurAnim, Height, bFaceUp);
	if (Height < 32.f)
	{
		if (bPostureMap)
		{
			GoDown(bFaceUp ? 20 : 21);
		}
		else
		{
			bDownFaceUp = bFaceUp;
			DownPosture = bFaceUp ? 20 : 21;
			bRise8A10 = false;
			StartQuickGetUp(0);
			RerunHandler();
		}
	}
	else if (Height < 62.f)
	{
		StartGetUp(false);
	}
	else
	{
		ToIdle();
	}
}

USoundBase* ANMWrestler::GetShout(int32 Index) const
{
	return Row.Shouts.IsValidIndex(Index) && !Row.Shouts[Index].IsNull() ? Row.Shouts[Index].LoadSynchronous() : nullptr;
}

void ANMWrestler::FireEvents(const FNMFrameNotifies& N)
{
	for (const TPair<ENMEvent, int32>& E : N.Events)
	{
		if (E.Key == ENMEvent::Contact)
		{
			bPastContact = true;
			if (State == ENMState::MoveVictim && PendingDamage > 0.f && Opponent && bWallMove && E.Value > 0 && E.Value < 100)
			{
				// Fight for NY's wall moves: a clip with extra damage frames gives the damage frame 70 % of the move and shares 30 % among the rest.
				const float Share = float(E.Value) * 0.01f;
				FNMMoveRow Part = CurMove;
				Part.Damage *= Share;
				Part.SpiritAttacker *= Share;
				Part.SpiritVictim *= Share;
				for (float& P : Part.PartDamage)
				{
					P *= Share;
				}
				const float Before = Condition;
				ApplyHit(Opponent, Part);
				PendingDamage -= CurMove.Damage * Share;
				if (PendingDamage < 0.5f)
				{
					PendingDamage = 0.f;
				}
				UE_LOG(LogTemp, Log, TEXT("NMFFNY %s: %s hit at frame %d, %d %% of the move: health %.1f -> %.1f"), *Row.DisplayName, *CurMove.MoveName, AnimFrame, E.Value, Before, Condition);
			}
			else if (State == ENMState::MoveVictim && PendingDamage > 0.f && Opponent)
			{
				const float Before = Condition;
				ApplyHit(Opponent, CurMove);
				PendingDamage = 0.f;
				if (bWallMove)
				{
					UE_LOG(LogTemp, Log, TEXT("NMFFNY %s: %s hit at frame %d, the whole move: health %.1f -> %.1f"), *Row.DisplayName, *CurMove.MoveName, AnimFrame, Before, Condition);
				}
			}
			if (State == ENMState::MoveVictim && bWallMove)
			{
				PlaySurfaceImpact(LastFace);
				// On a placed Fight for NY prop: the wall's env attack on the move's damage frame.
				if (!bWallEntityUsed && StuckEntity.IsValid() && StuckHotspot.IsValid() && !(E.Value > 0 && E.Value < 50))
				{
					bWallEntityUsed = true;
					StuckEntity->Use(StuckHotspot.Get(), bHotspotMove, this);
				}
			}
		}
		if (E.Key == ENMEvent::Effect)
		{
			HandParts->HandleEvent(E.Value);
			// Def Jam sprays: NM's impact sound codes mark the moments the Def Jam game tags. A move's victim sprays on the blow and the landing;
			// a struck wrestler on the landing only (the hit itself sprayed him).
			const int32 C = E.Value;
			const bool bLanding = (C >= 0x18 && C <= 0x1D) || C == 0x08 || C == 0x09;
			const bool bStruck = C == 0x04 || C == 0x0B || C == 0x0D || C == 0x0E || C == 0x10 || C == 0x12 || C == 0x13 || C == 0x17 || C == 0x1E || C == 0x23;
			const bool bVictim = State == ENMState::MoveVictim;
			const bool bFalling = State == ENMState::HitReact || State == ENMState::KnockedOut || State == ENMState::OverTop || State == ENMState::PostRammed;
			if ((bVictim && (bLanding || bStruck)) || (bFalling && bLanding))
			{
				const ANMMatchGameMode* GM = GetWorld()->GetAuthGameMode<ANMMatchGameMode>();
				if (UNMBloodSweat* BloodSweat = GM ? GM->GetBloodSweat() : nullptr)
				{
					BloodSweat->OnBlow(this, Opponent, bVictim ? CurMove.Damage : LastBlowDamage, false);
				}
			}
		}
		if (E.Key == ENMEvent::CameraShake)
		{
			const ANMMatchGameMode* GM = GetWorld()->GetAuthGameMode<ANMMatchGameMode>();
			if (ANMMatchCamera* Cam = GM ? GM->GetMatchCamera() : nullptr)
			{
				Cam->OnCameraShakeNotify(float(E.Value));
			}
		}
		OnAnimEvent.Broadcast(this, E.Key, E.Value);
	}
	if (N.Sprays.Num() > 0)
	{
		const ANMMatchGameMode* GM = GetWorld()->GetAuthGameMode<ANMMatchGameMode>();
		if (UNMBloodSweat* BloodSweat = GM ? GM->GetBloodSweat() : nullptr)
		{
			for (const FNMSprayNote& Note : N.Sprays)
			{
				BloodSweat->OnNotify(this, Note);
			}
		}
	}
}

float ANMWrestler::GetFullHealth() const
{
	return Config ? Config->ConditionMax : 255.f;
}

void ANMWrestler::SetState(ENMState NewState, ENMSet How)
{
	const ENMState Old = State;
	if (bAisleHidden && NewState != ENMState::ObjectAction)
	{
		ShowAfterAisle();
	}
	if (Old == ENMState::Ladder && NewState != ENMState::Ladder && bOnLadder)
	{
		LeaveLadder();
		if (BaseZOffset > 0.f)
		{
			FallVel = -8.f;
		}
	}
	if (Old == ENMState::Cage && NewState != ENMState::Cage && Location == ENMLocation::Cage)
	{
		// Only the cage's own states run on a wall; taken off it by anything else, he is put in the ring and drops to the mat.
		Location = ENMLocation::Ring;
		HeightLevel = ENMLocation::Ring;
		if (BaseZOffset > 0.f)
		{
			FallVel = -8.f;
		}
	}
	State = NewState;
	if (NewState != ENMState::Dive)
	{
		LadderDiveScale = 1.f;
		ReleaseDiveLadderSlot();
	}
	if (How != ENMSet::Same)
	{
		// The ducked-under flag does not outlive a state change, except into the posture recovery, which sets it again.
		if (NewState != ENMState::Recover)
		{
			bStrikeDucked = false;
		}
		bAttemptWhiff = false;
		if (NewState == ENMState::Idle || NewState == ENMState::Down || NewState == ENMState::CornerDazed || NewState == ENMState::Hunched)
		{
			Pending8C &= ~0x3000;
		}
		if (NewState != ENMState::GuestRef)
		{
			bRefKneel = false;
		}
		bRefKnockedOff = false;
	}
	if (How == ENMSet::Pair || How == ENMSet::PairRerun)
	{
		if (Acting && Acting != this)
		{
			CreditSlot = Acting->Slot;
		}
		else if (Acting == this && Opponent && Bodies.Num() > 2)
		{
			CreditSlot = Opponent->Slot;
		}
		LinkPair();
	}
	StateFrame = 0;
	bRanAfterSet = false;
	bRunHandlerNow = false;
	if (NewState != ENMState::Down)
	{
		bHeavyDown = false;
	}
	if (LegacyLoop())
	{
		How = How == ENMSet::Same ? ENMSet::Same : ENMSet::Next;
	}
	switch (How)
	{
	case ENMSet::Rerun: case ENMSet::PairRerun: bRerun = true; break;
	case ENMSet::Next: bRerun = false; break;
	case ENMSet::Pair: bRerun = false; bRanThisUpdate = true; break;
	case ENMSet::Same: break;
	}
	// The ring-out flag survives the update only for a plain state change, not a re-run pass. A port sub-state change has no NM setter.
	if (How != ENMSet::Same)
	{
		F80 |= 1;
	}
	if (NewState == ENMState::Grappled)
	{
		F80 &= ~0x20;
	}
	if (NewState == ENMState::GrappleStart)
	{
		bCrouchGrab = false;
		if (Old != ENMState::GrappleStart)
		{
			GrappleStartD0 = 0;
		}
	}
	if (NewState == ENMState::Grappled && Old != ENMState::Grappled)
	{
		LockB2 = 0;
	}
	if (NewState != ENMState::CatchAttempt && NewState != ENMState::DoubleTeamLead && NewState != ENMState::DoubleTeamJoin)
	{
		bDoubleCatch = false;
		CatchPartner = nullptr;
	}
	if (NewState != ENMState::Strike)
	{
		bWeaponSwing = false;
		bTableStrike = false;
	}
	if (NewState != ENMState::Dive || Old != ENMState::Dive)
	{
		// the dive sub-modes live only inside the dive state that set them
		bApronRunDive = bSpringboard = bRopeOutside = bRopeOutsideDive = bApronDiveIn = bRingDive = false;
		bTransitSteps = false;
	}
	if (!(NewState == ENMState::Lockup || NewState == ENMState::GrappleHold || NewState == ENMState::GrappleDecode
		|| NewState == ENMState::GrappleBreak || NewState == ENMState::Grappled || NewState == ENMState::MoveAttacker
		|| NewState == ENMState::MoveVictim || NewState == ENMState::HoldAttacker || NewState == ENMState::HoldVictim))
	{
		bCornerGrapple = bApronGrapple = bApronAttack = false;
		bTopGrab = bTopGrabIdle = bTopGrabBack = false;
	}
	if (NewState != ENMState::GrappleStart && NewState != ENMState::GrappleAttempt)
	{
		bApronGrab = false;
	}
	if (NewState != ENMState::GrappleAttempt)
	{
		bReachUnder = false;
	}
	if (NewState != ENMState::FloorPair)
	{
		FloorPair = EFloorPair::None;
	}
	if (NewState != ENMState::FloorPair && NewState != ENMState::RunEntry)
	{
		FaceOverride.Reset();
	}
	// The run flags live in the run states only; any other state clears them.
	if (!(NewState == ENMState::Run || NewState == ENMState::Ropes || NewState == ENMState::Whipped || NewState == ENMState::RunUnder))
	{
		bWhipped = bRopeHoldA = bRunUnderActive = bRanUnder = bCornerTryUsed = bEvadePassed = false;
		CornerFlip = 0;
	}
	if (NewState != ENMState::RunUnder)
	{
		bRunUnderActive = false;
	}
	if (NewState != ENMState::Strike)
	{
		bCornerBoot = false;
	}
	if (NewState != ENMState::CatchAttempt)
	{
		bRunGrapple = false;
	}
	if (NewState != ENMState::Lockup && NewState != ENMState::GrappleHold && NewState != ENMState::GrappleDecode)
	{
		bRunCornerForce = bRunApronForce = false;
	}
	if (NewState != ENMState::Evade)
	{
		bEvadeActive = false;
	}
	if (NewState != ENMState::GrappleStart)
	{
		bStrikeLatch = false;
		bTauntLatch = false;
	}
	if (NewState != ENMState::MoveVictim)
	{
		bCatchSlide = bRunGrappleSlide = bCounterSlide = bCounterPending = false;
		CatchSlideLeft = 0;
	}
	if (NewState != ENMState::MoveAttacker)
	{
		bSnapBaseOnStart = false;
	}
	if (NewState != ENMState::MoveAttacker && NewState != ENMState::MoveVictim)
	{
		bShovePair = false;
		// Fight for NY leaves both where their clips end: nothing is moved at the end of a wall move.
		bWallMove = false;
	}
	if (NewState != ENMState::Taunt)
	{
		bHeldTaunt = false;
	}
	bTauntPause = bTauntNoMock = bTauntPart2 = false;
	bCrawlRequest = false;
	// The setter ran the new state's step 0: a pass later in this update skips the handler.
	StateSetUpdate = Opponent ? FMath::Max(CurrentUpdate, Opponent->CurrentUpdate) : CurrentUpdate;
	if (NewState == ENMState::Recover && How == ENMSet::Rerun)
	{
		RerunHandler();
	}
	if (Old != NewState)
	{
		OnStateChanged.Broadcast(this, Old, NewState);
	}
}

void ANMWrestler::ToIdle(bool bRebase, ENMSet How)
{
	DownCount = 0;
	bGroundStrike = false;
	// State 1 has no steps: entered through a re-run, its handler runs again in this update; a change inside idle / walk is no NM state change.
	const bool bWasFree = State == ENMState::Idle || State == ENMState::Walk;
	if (bWasFree && How == ENMSet::Rerun)
	{
		How = ENMSet::Same;
	}
	SetState(ENMState::Idle, How);
	if (How == ENMSet::Rerun)
	{
		RerunHandler();
	}
	WalkDir = -1;
	PlayAnim(BaseAnim("Idle"), true, bRebase ? 3 : 2);
}

void ANMWrestler::TickButtons(const FNMPadFrame& Pad)
{
	ActA = ActB = 0;
	bCombo = false;
	const int32 HoldFrames = Config->HoldFrames;
	auto Decode = [&](ENMButton Button, int32& Hold, bool& bFired, int32& Act)
	{
		if (Pad.IsHeld(Button))
		{
			++Hold;
			if (!bFired && Hold >= HoldFrames)
			{
				Act = 2;
				bFired = true;
			}
		}
		else
		{
			if (Hold > 0 && !bFired)
			{
				Act = 1;
			}
			Hold = 0;
			bFired = false;
		}
	};
	Decode(ENMButton::A, HoldA, bFiredA, ActA);
	Decode(ENMButton::B, HoldB, bFiredB, ActB);
	HeldABUpdates = (Pad.Held & (int32(ENMButton::A) | int32(ENMButton::B))) ? HeldABUpdates + 1 : 0;
	if (HoldA > 0 && HoldB > 0 && !bFiredA && !bFiredB && FMath::Abs(HoldA - HoldB) <= 3)
	{
		bCombo = true;
		bFiredA = bFiredB = true;
		ActA = ActB = 0;
	}
}

ENMDir ANMWrestler::PadDir(const FNMPadFrame& Pad) const
{
	const FVector2D S = Pad.Stick;
	if (S.Size() < Config->StickThreshold)
	{
		return ENMDir::None;
	}
	if (FMath::Abs(S.Y) >= FMath::Abs(S.X) * 0.9f)
	{
		return S.Y > 0.f ? ENMDir::Up : ENMDir::Down;
	}
	return ENMDir::LeftRight;
}

FVector2D ANMWrestler::StickToWorld(const FVector2D& Stick, float CameraYawDeg) const
{
	// The screen direction is a drawn one, mirrored into game space.
	return NM::StickToGame(Stick, CameraYawDeg);
}

float ANMWrestler::DistanceToOpponent() const
{
	return Opponent ? FVector2D::Distance(Opponent->Ground, Ground) : 100000.f;
}

float ANMWrestler::YawToOpponent() const
{
	// From his own pelvis to the opponent's pelvis, not the bases, which sit apart from the pelvis after a push-out.
	return Opponent ? DirYaw(Opponent->PelvisWorld() - PelvisWorld()) : Facing;
}

bool ANMWrestler::OpponentInReach(float Range, float HalfAngleDeg) const
{
	return Opponent && DistanceToOpponent() <= Range
		&& FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, YawToOpponent())) <= HalfAngleDeg;
}

bool ANMWrestler::IsBehindOpponent() const
{
	return IsBehindBody(Opponent);
}

bool ANMWrestler::IsBehindBody(const ANMWrestler* Other) const
{
	// On his committed facing (NM adds an anim's facing change at its end).
	const float D = FMath::FindDeltaAngleDegrees(Other->Facing + Other->PendingTurn, DirYaw(PelvisWorld() - Other->PelvisWorld()));
	return FMath::Abs(D) > 90.f;
}

TArray<ANMWrestler*, TInlineAllocator<8>> ANMWrestler::OtherBodies() const
{
	TArray<ANMWrestler*, TInlineAllocator<8>> List;
	if (Opponent)
	{
		List.Add(Opponent);
	}
	for (ANMWrestler* B : Bodies)
	{
		if (B && B != this && B->bInMatch && !B->IsHidden())
		{
			List.AddUnique(B);
		}
	}
	return List;
}

void ANMWrestler::BeginUpdate()
{
	bRanThisUpdate = false;
	LadderTouched.Reset();
	BodyTouch = -1;
	ObjLandBits = 0;
	PrevGround = Ground;
	PrevFacing = Facing;
	PrevBaseZ = BaseZ();
	PrevLadderLeanQ = LadderLeanQ;
	PosedPelvis = Ground + LocalToWorld(PelvisGround(CurAnim, float(ShownFrame) / NM::FrameRate), Facing);
	BeginBaseZ = BaseZ();
	PosedPelvisZ = BeginBaseZ + PelvisLocalHeight(CurAnim, float(ShownFrame) / NM::FrameRate);
	if (State == ENMState::Ladder && bOnLadder && !LadderLeanQ.IsIdentity(1.e-4f))
	{
		NM::FRingScope RingScope(Ring);
		FTransform J;
		if (ANMObject::LogicBoneWorld(this, ShownFrame, TEXT("pelvis"), J))
		{
			FVector V = J.GetLocation() - DrawnActorTransform(Ground, BaseZ(), Facing).GetLocation();
			if (!NM::Frame().bIdentity)
			{
				V = NM::Frame().Quat().UnrotateVector(V);
			}
			PosedPelvisZ = BeginBaseZ + float(LadderLeanQ.RotateVector(V).Z);
		}
	}
	BeginGround = Ground;
	bPosedValid = CurAnim != nullptr;
	PosedAnim = CurAnim;
	PosedFrame = ShownFrame;
	PosedGround = Ground;
	PosedFacing = Facing;
}

void ANMWrestler::RecordStruggle(const FNMPadFrame& Pad)
{
	StruggleBits &= ~1;
	const int32 A = int32(ENMButton::A), R = int32(ENMButton::R), L = int32(ENMButton::L);
	const bool bHunched = State == ENMState::Hunched;
	const bool bDazed = State == ENMState::Dazed;
	const bool bDaze35 = State == ENMState::HitReact && HitOutcome == 1 && !bDownReact;
	if (!bHunched && !bDazed && !bDaze35)
	{
		return;
	}
	if (Pad.Pressed & (A | R | L))
	{
		StruggleCount = 0;
		StruggleType = (Pad.Pressed & R) ? 8 : (Pad.Pressed & L) ? 0x10 : 4;
	}
	if (!(Pad.Held & (A | R | L)))
	{
		StruggleType = 0;
	}
	else if (((Pad.Held & R) && (StruggleType & 8)) || ((Pad.Held & L) && (StruggleType & 0x10)) || ((Pad.Held & A) && (StruggleType & 4)))
	{
		++StruggleCount;
	}
	StruggleBits = 1 | (bDazed ? 0x100 : bDaze35 ? 0x80 : bHunched ? (HunchStep == 1 ? 0x20 : 0x40) : 0);
}

bool ANMWrestler::StruggleCounter(int32 Type) const
{
	const int32 Want = Type == 3 ? 0x10 : Type == 2 ? 8 : 4;
	if (!(StruggleBits & 1) || !(StruggleType & Want) || StruggleCount >= 3)
	{
		return false;
	}
	int32 P = 0;
	if (StruggleBits & 0x20)
	{
		const int32 T = DownTimer;
		P = T >= 120 ? 100 : T >= 60 ? 125 : T >= 45 ? 166 : T >= 30 ? 222 : T >= 15 ? 333 : 666;
	}
	else if (StruggleBits & 0x40) P = 700;
	else if (StruggleBits & 0x80) P = 500;
	else if (StruggleBits & 0x100) P = 600;
	static float Forced = -2.f;
	if (Forced < -1.f && !FParse::Value(FCommandLine::Get(), TEXT("NMReversal="), Forced))
	{
		Forced = -1.f;
	}
	if (Forced >= 0.f)
	{
		return FMath::FRand() < Forced;
	}
	return P > 0 && FMath::RandRange(0, 999) <= P;
}

bool ANMWrestler::IsPairLeaderState() const
{
	if (!Opponent)
	{
		return false;
	}
	switch (State)
	{
	case ENMState::Lockup: case ENMState::GrappleHold: case ENMState::GrappleDecode: case ENMState::MoveAttacker:
	case ENMState::Whip: case ENMState::GroundGrapple: case ENMState::PickUp: case ENMState::HoldAttacker:
	case ENMState::CornerPull: case ENMState::PostRam: case ENMState::BackDrag: case ENMState::BackCarry:
	case ENMState::ShootTakedown: case ENMState::MountApproach: case ENMState::Mount:
	case ENMState::ComboAttacker:
	case ENMState::DoubleTeamLead:
		return true;
	case ENMState::Backstage:
		return AreaState == 0xD0;
	case ENMState::ChangePosition: case ENMState::GrappleBreak:
		return !bGrappleVictimDummy;
	case ENMState::Block:
		return BlockStep >= 4 && BlockStep <= 6;
	case ENMState::FloorPair:
		return bFloorPairAttacker;
	default:
		return false;
	}
}

TArray<int32> ANMWrestler::UpdateOrder(const TArray<TObjectPtr<ANMWrestler>>& All, int32 Update)
{
	TArray<int32> Order;
	if (All.Num() != 2)
	{
		for (int32 i = 0; i < All.Num(); ++i) { Order.Add(i); }
		return Order;
	}
	int32 First = (Update & 3) == 1 ? 1 : 0;
	if (All[0]->bPairLeader != All[1]->bPairLeader)
	{
		First = All[0]->bPairLeader ? 0 : 1;
	}
	Order = { First, 1 - First };
	All[First]->UpdateRank = 0;
	All[1 - First]->UpdateRank = 1;
	return Order;
}

void ANMWrestler::UpdatePairLeader(const TArray<TObjectPtr<ANMWrestler>>& All)
{
	// Per pair, as NM: a pair's start clears only the leader pointers that name either of its two, never another pair's leader.
	TArray<ANMWrestler*, TInlineAllocator<NM::MaxBodies * 2>> Cleared;
	for (ANMWrestler* W : All)
	{
		if (W && W->bLeaderClear)
		{
			W->bLeaderClear = false;
			W->bPairLeader = false;
			W->PairPartner = nullptr;
			Cleared.Add(W);
			if (W->Opponent)
			{
				Cleared.Add(W->Opponent);
			}
		}
	}
	TArray<ANMWrestler*, TInlineAllocator<NM::MaxBodies>> NewLeaders;
	for (ANMWrestler* W : All)
	{
		if (!W)
		{
			continue;
		}
		const bool bNow = W->IsPairLeaderState();
		if (bNow && !W->bWasLeaderState && !Cleared.Contains(W))
		{
			NewLeaders.Add(W);
		}
		W->bWasLeaderState = bNow;
	}
	for (ANMWrestler* L : NewLeaders)
	{
		const bool bTrio = L->State == ENMState::DoubleTeamLead;
		TArray<ANMWrestler*, TInlineAllocator<3>> Members = { L };
		if (bTrio)
		{
			Members.Add(L->TeamJoiner.Get());
			Members.Add(L->TeamVictim.Get());
		}
		else
		{
			Members.Add(L->Opponent);
		}
		for (ANMWrestler* M : Members)
		{
			if (M)
			{
				M->bPairLeader = false;
				M->PairPartner = nullptr;
			}
		}
		for (ANMWrestler* X : All)
		{
			if (X && X->PairPartner && Members.Contains(X->PairPartner.Get()))
			{
				X->PairPartner = nullptr;
				X->bPairLeader = false;
			}
		}
		L->bPairLeader = true;
		L->PairPartner = bTrio ? nullptr : L->Opponent;
	}
}

int32 ANMWrestler::ReversalParam() const
{
	static TMap<int32, int32> Cache;
	if (const int32* V = Cache.Find(Row.RosterIndex))
	{
		return *V;
	}
	const int32 V = int32(int8(FNMAISense::Profile(this).Params[0x15]));
	Cache.Add(Row.RosterIndex, V);
	return V;
}

bool ANMWrestler::ReversalRoll(int32 Kind, const ANMWrestler* Att) const
{
	// -NMReversal=<0..1>: the success probability of every grapple / ground reversal roll (1 = always).
	static float Forced = -2.f;
	if (Forced < -1.f && !FParse::Value(FCommandLine::Get(), TEXT("NMReversal="), Forced))
	{
		Forced = -1.f;
	}
	if (Forced >= 0.f)
	{
		return FMath::FRand() < Forced;
	}
	const int32 S = FMath::FloorToInt(Spirit);
	int32 P = S >= 100 ? 500 : S >= 81 ? 333 : S >= 61 ? 250 : S >= 31 ? 125 : S >= 11 ? 62 : 31;
	if (Kind == 1 && Att)
	{
		if (ReversalParam() / 3 - Att->ReversalParam() / 3 > 0)
		{
			P <<= 1;
		}
		if (Att->bStrongGrapple)
		{
			const float H = HealthForRolls();
			P <<= (H >= 192.f ? 2 : H >= 128.f ? 1 : 0);
		}
		if (Row.WeightClass == ENMWeightClass::Heavy)
		{
			P = 500 - 10 * FMath::Max(0, FMath::FloorToInt(Att->Spirit) - S);
		}
	}
	P = FMath::Min(P, 1000);
	return P > 0 && FMath::RandRange(0, 999) <= P;
}

void ANMWrestler::BeginPairSlide(const FVector2D& Target, float TargetFacing, int32 Updates, bool bFirstStepNow)
{
	// The caller snapped the base under the pelvis before starting the new anim; one step per update follows.
	const int32 N = FMath::Max(1, Updates);
	CatchSlideLeft = N;
	CatchSlideStep = (Target - Ground) / float(N);
	const int32 Turn = FMath::RoundToInt(FMath::FindDeltaAngleDegrees(Facing, TargetFacing) * (4096.f / 360.f));
	CatchSlideTurn = float(Turn / N) * (360.f / 4096.f);
	if (bFirstStepNow)
	{
		StepPairSlide();
	}
}

bool ANMWrestler::StepPairSlide()
{
	if (CatchSlideLeft <= 0)
	{
		return true;
	}
	Ground += CatchSlideStep;
	Vel288 = CatchSlideStep;
	Facing = FRotator::NormalizeAxis(Facing + CatchSlideTurn);
	--CatchSlideLeft;
	return CatchSlideLeft <= 0;
}

bool ANMWrestler::CanBeGrabbed(const ANMWrestler* By) const
{
	if (IsRefKneeling())
	{
		return false;
	}
	if (bRumblePending || State == ENMState::Entry || !bInMatch)
	{
		return false;
	}
	// Down, in a pin or hold pair, or busy -> never grabbed. A man in another's lock-up is the double team's case.
	if ((F80 & 8) || ((F80 & 0xC0) && !(F80 & 0x200)) || (F80 & 3))
	{
		return false;
	}
	// func_801269DC has no list of states: the busy flag and the clip's protected window decide. Below are the men the port keeps in a pair
	// or on a prop without that flag, and the original's own exceptions.
	switch (State)
	{
	case ENMState::Lockup: case ENMState::GrappleHold: case ENMState::GrappleDecode: case ENMState::GrappleBreak: case ENMState::ChangePosition:
	case ENMState::Grappled: case ENMState::MoveAttacker: case ENMState::MoveVictim: case ENMState::HoldAttacker: case ENMState::HoldVictim:
	case ENMState::Whip: case ENMState::Whipped: case ENMState::GroundGrapple: case ENMState::GroundVictim: case ENMState::LegCaught:
	case ENMState::FloorPair: case ENMState::CornerPull: case ENMState::CornerPulled: case ENMState::PinApproach: case ENMState::PinCovered:
	case ENMState::RollOver: case ENMState::RolledOver: case ENMState::HunchTurn: case ENMState::HunchTurned: case ENMState::KnockedOut:
	case ENMState::Bleeding: case ENMState::PostRam: case ENMState::PostRammed: case ENMState::BackDrag: case ENMState::BackDragged:
	case ENMState::BackCarry: case ENMState::BackCarried: case ENMState::ShootTakedown: case ENMState::ShootTakedownVictim:
	case ENMState::MountApproach: case ENMState::MountApproached: case ENMState::Mount: case ENMState::Mounted: case ENMState::ComboAttacker:
	case ENMState::ComboVictim: case ENMState::Ladder: case ENMState::GuestRef: case ENMState::LeaveRing: case ENMState::LostRoll:
	case ENMState::LostWalk: case ENMState::DoubleTeamLead: case ENMState::DoubleTeamJoin: case ENMState::DoubleTeamVictim: case ENMState::TagIn:
	case ENMState::TagOut: case ENMState::Cage: case ENMState::Backstage:
		return false;
	case ENMState::Down:
		// the crawl to the knees: busy to frame 82, then grabbable on his knees
		return DownStep == 6;
	case ENMState::CounterStance:
		// The stance's own answer is only for a man in front of him in his own area; from behind he is taken at any time.
		if (By && By->IsBehindBody(this))
		{
			return true;
		}
		return StanceTimer <= 4 && (!By || (By->Location == ENMLocation::Ring) == (Location == ENMLocation::Ring));
	case ENMState::Turnbuckle: case ENMState::Dive:
		// On top, the top taunt, the first frames of the climb-down, a dive before its busy frame. The climb itself cannot be grabbed.
		return IsTopGrabTarget();
	default:
		return true;
	}
}

bool ANMWrestler::IsTopGrabTarget() const
{
	return (F4Bits & 0xF) != 0 || (State == ENMState::Dive && !bSlideDive && !(F80 & 1));
}

void ANMWrestler::TurnToward(float TargetYaw, float MaxStep)
{
	const float D = FMath::FindDeltaAngleDegrees(Facing, TargetYaw);
	Facing = FRotator::NormalizeAxis(Facing + FMath::Clamp(D, -MaxStep, MaxStep));
}

float ANMWrestler::WalkSpeed(bool bBackward) const
{
	// Legs health drops the speed class. Class 0 has no case in NM, so no effect.
	const TArray<float>& Table = bBackward ? Config->WalkBackward : Config->WalkForward;
	int32 Tier = Row.SpeedClass;
	const float Legs = PartHealth(3);
	if (Row.SpeedClass == 1)
	{
		Tier -= Legs < 10.f ? 1 : 0;
	}
	else if (Row.SpeedClass >= 2)
	{
		Tier -= (Legs < 30.f ? 1 : 0) + (Legs < 10.f ? 1 : 0);
	}
	return Table.Num() ? Table[FMath::Clamp(Tier, 0, Table.Num() - 1)] : 4.5f;
}

const FNMMoveRow* ANMWrestler::FindMove(ENMGrapple Grapple, ENMButtonSlot Button, ENMDir Dir, float Distance) const
{
	const FNMMoveRow* Fallback = nullptr;
	for (const FNMMoveRow& Entry : MoveTable)
	{
		const FNMMoveRow* M = &Entry;
		if (M->Grapple != Grapple || M->Button != Button || Distance < M->MinDistance || Distance >= M->MaxDistance)
		{
			continue;
		}
		if (M->Direction == Dir || (M->Direction == ENMDir::Any && Dir != ENMDir::None))
		{
			return M;
		}
		if (M->Direction == ENMDir::None)
		{
			Fallback = M;
		}
	}
	return Fallback;
}

void ANMWrestler::HandlerPreamble(bool bFirstOfCall)
{
	// Before the state handler, on every pass, so a re-run repeats it.
	BeginF80(bFirstOfCall);
	TagF2 &= ~0x18;
	if (TagTickedUpdate != CurrentUpdate)
	{
		TagTickedUpdate = CurrentUpdate;
		TagHelpTick();
	}
	// In a Royal Rumble a body booked or entering is busy every update, and so is everyone while an entrant loads and runs in.
	if (bRumblePending || State == ENMState::Entry)
	{
		F80 |= 1;
	}
	else if (const UNMRumble* Held = Bodies.Num() > 2 ? Rumble() : nullptr; Held && Held->IsFrozen())
	{
		F80 |= 1;
	}
	if (CalmFrames > 0)
	{
		--CalmFrames;
	}
	else
	{
		HitsTaken = 0;
	}
	StepRunInJob();
	StepSpiritTimer();
	StepFall();
	if (const float Div = PushDivisor())
	{
		BodyPush(Div);
		if (State == ENMState::Apron)
		{
			ApronCollide();
		}
	}
}

void ANMWrestler::RerunHandler()
{
	if (LegacyLoop())
	{
		return;
	}
	bRerun = true;
	bRunHandlerNow = true;
}

bool ANMWrestler::LegacyLoop()
{
	// -NMLegacyLoop: the old model (one handler run per update, slot order, every change next update).
	static const bool bLegacy = FParse::Param(FCommandLine::Get(), TEXT("NMLegacyLoop"));
	return bLegacy;
}

void ANMWrestler::RunUpdate(const TArray<TObjectPtr<ANMWrestler>>& All, int32 Update, TFunctionRef<void(int32)> Run,
	TFunctionRef<void()> StepObjects)
{
	// Pair leaders and their partners first, then everyone not yet run, then two re-run passes; object rows run between them.
	const int32 N = All.Num();
	for (ANMWrestler* W : All)
	{
		W->bRanThisUpdate = false;
		W->CurrentUpdate = Update;
	}
	if (LegacyLoop())
	{
		for (const int32 I : UpdateOrder(All, Update))
		{
			Run(I);
			All[I]->FinishUpdate();
			All[I]->bFinished = true;
		}
		StepObjects();
		return;
	}
	// NM's start slot cycles over four records; with more slots the cycle covers every slot. A slot left out never updates at all.
	const int32 Cycle = FMath::Max(4, N);
	const int32 Start = Update % Cycle;
	TArray<int32> Rot;
	for (int32 K = 0; K < Cycle; ++K)
	{
		const int32 S = (Start + K) % Cycle;
		if (S < N)
		{
			Rot.Add(S);
		}
	}
	int32 Rank = 0;
	auto RunOne = [&](int32 I)
	{
		if (!All[I]->bRanThisUpdate)
		{
			All[I]->UpdateRank = Rank++;
		}
		Run(I);
	};
	for (const int32 S : Rot)
	{
		ANMWrestler* W = All[S];
		if (W->bPairLeader && !W->bRanThisUpdate)
		{
			const bool bTrio = W->State == ENMState::DoubleTeamLead;
			RunOne(S);
			if (bTrio)
			{
				for (ANMWrestler* P : { W->TeamJoiner.Get(), W->TeamVictim.Get() })
				{
					const int32 I = P ? All.IndexOfByKey(P) : INDEX_NONE;
					if (I != INDEX_NONE && !P->bRanThisUpdate)
					{
						RunOne(I);
					}
				}
			}
			else if (ANMWrestler* P = W->PairPartner.Get(); P && !P->bRanThisUpdate && All.IndexOfByKey(P) != INDEX_NONE)
			{
				RunOne(All.IndexOfByKey(P));
			}
		}
	}
	for (const int32 S : Rot)
	{
		if (!All[S]->bRanThisUpdate)
		{
			RunOne(S);
		}
	}
	for (const int32 S : Rot)
	{
		if (All[S]->bRerun)
		{
			RunOne(S);
		}
	}
	StepObjects();
	for (const int32 S : Rot)
	{
		if (All[S]->bRerun)
		{
			RunOne(S);
		}
	}
}

void ANMWrestler::FinishUpdate()
{
	if (bFinished)
	{
		bFinished = false;
		return;
	}
	UpdateHeadLook();
	StepSpirit();
	bSpiritEnded = false;
	// show this frame, then advance (the pose holds on the last frame)
	ShownFrame = AnimFrame;
	if (CurAnim)
	{
		const int32 Len = AnimLengthFrames(CurAnim);
		AnimFrame = bAnimLoop ? (AnimFrame + 1) % FMath::Max(1, Len) : FMath::Min(AnimFrame + 1, Len - 1);
	}
	++AnimAge;
	if (StateSetUpdate != CurrentUpdate || bRanAfterSet)
	{
		++StateFrame;
	}
	bRanAfterSet = false;
}

void ANMWrestler::StepLogic(const FNMPadFrame& Pad, float CameraYawDeg, int32 Update)
{
	// A second call in the same update shifts the pad history again and repeats the handler loop.
	const bool bRepeatCall = bRanThisUpdate;
	bRanThisUpdate = true;
	TGuardValue<ANMWrestler*> ActingScope(Acting, this);
	CurrentUpdate = Update;
	{
		// -NMCornerDaze2=<corner 0..3>: starts dazed in that corner at update 2.
		int32 DazeCorner = -1;
		if (Update == 2 && Opponent && FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMCornerDaze%d="), Slot + 1), DazeCorner)
			&& DazeCorner >= 0 && DazeCorner <= 3)
		{
			StartCornerDaze(DazeCorner, false);
		}
	}
	// The pad history shifts once per call, so the button decode runs per call; a repeat call sees this update's entry twice.
	if (!bRepeatCall)
	{
		HandParts->Commit();
		Buffered = Pad.Pressed | PrevPressed;
		TickButtons(Pad);
	}
	else
	{
		Buffered = Pad.Pressed;
		const int32 AB = int32(ENMButton::A) | int32(ENMButton::B);
		HeldABUpdates = (Pad.Held & AB) ? HeldABUpdates + 1 : 0;
		HoldA = Pad.IsHeld(ENMButton::A) ? HoldA + 1 : HoldA;
		HoldB = Pad.IsHeld(ENMButton::B) ? HoldB + 1 : HoldB;
	}

	if (Update < FaceTestHold && State == ENMState::Idle)
	{
		Facing = PrevFacing = FaceTestYaw;
	}
	PressedNow = Pad.Pressed;
	HeldNow = Pad.Held;
	bCDownHeld = Pad.IsHeld(ENMButton::CDown);
	bAnalogHeld = AnalogDeflected(Pad);
	PrevPressed = Pad.Pressed;

	int32 Pass = 0;
	do
	{
	bRerun = false;
	HandlerPreamble(Pass == 0);
	RecordStruggle(Pad);
	// The setter did the new state's step 0, so a later pass skips the handler unless RerunHandler asked for it.
	const bool bFresh = StateSetUpdate == Update && !bRunHandlerNow;
	if (bRunHandlerNow)
	{
		bRanAfterSet = true;
	}
	bRunHandlerNow = false;
	Notes = NMNotifies::Query(CurAnim, AnimFrame);
	if (!bFresh)
	{
		if (!(EventsUpdate == Update && EventsAnim == CurAnim))
		{
			FireEvents(Notes);
			EventsUpdate = Update;
			EventsAnim = CurAnim;
		}
		StepComboReversalAlign();
		if (!StepRefereeHooks(Pad))
		switch (State)
		{
		case ENMState::Idle:
		case ENMState::Walk:          StepFree(Pad, CameraYawDeg); break;
		case ENMState::PinApproach:   StepPinApproach(); break;
		case ENMState::PinCovered:    StepPinCovered(); break;
		case ENMState::Block:         StepBlock(Pad); break;
		case ENMState::Whip:          StepWhip(); break;
		case ENMState::Whipped:       StepWhipped(); break;
		case ENMState::CornerDazed:   StepCornerDazed(Pad); break;
		case ENMState::GroundGrapple: StepGroundGrapple(Pad, CameraYawDeg); break;
		case ENMState::GroundVictim:  StepGroundVictim(Pad); break;
		case ENMState::RollOver:      StepRollOver(); break;
		case ENMState::RolledOver:    StepRolledOver(); break;
		case ENMState::HunchTurn:     StepHunchTurn(); break;
		case ENMState::HunchTurned:   StepHunchTurned(Pad, CameraYawDeg); break;
		case ENMState::KnockedOut:    StepKnockedOut(Pad); break;
		case ENMState::PostRam:       StepPostRam(); break;
		case ENMState::PostRammed:    StepPostRammed(); break;
		case ENMState::BackDrag:      StepBackDrag(Pad, CameraYawDeg); break;
		case ENMState::BackDragged:   StepBackDragged(Pad); break;
		case ENMState::BackCarry:     StepBackCarry(Pad, CameraYawDeg); break;
		case ENMState::BackCarried:   StepBackCarried(Pad); break;
		case ENMState::DoubleTeamLead:   StepDoubleTeamLead(); break;
		case ENMState::DoubleTeamJoin:   StepDoubleTeamJoin(); break;
		case ENMState::DoubleTeamVictim: StepDoubleTeamVictim(); break;
		case ENMState::ShootTakedown:       StepShootTakedown(); break;
		case ENMState::ShootTakedownVictim: StepShootTakedownVictim(); break;
		case ENMState::MountApproach:       StepMountApproach(); break;
		case ENMState::MountApproached:     StepMountApproached(); break;
		case ENMState::Mount:               StepMount(Pad, CameraYawDeg); break;
		case ENMState::Mounted:             StepMounted(Pad, CameraYawDeg); break;
		case ENMState::ComboAttacker:       StepComboAttacker(Pad, CameraYawDeg); break;
		case ENMState::ComboVictim:         StepComboVictim(Pad, CameraYawDeg); break;
		case ENMState::Bleeding:      StepBleeding(); break;
		case ENMState::PickUp:        StepPickUp(Pad); break;
		case ENMState::PickedUp:      StepPickedUp(); break;
		case ENMState::Hunched:       StepHunched(Pad, CameraYawDeg); break;
		case ENMState::CornerPull:    StepCornerPull(); break;
		case ENMState::CornerPulled:  StepCornerPulled(); break;
		case ENMState::CatchAttempt:  StepCatchAttempt(); break;
		case ENMState::LegCaught:     StepLegCaught(Pad); break;
		case ENMState::RopeStagger:   StepRopeStagger(Pad); break;
		case ENMState::OverTop:       StepOverTop(); break;
		case ENMState::RingTransit:   StepRingTransit(Pad); break;
		case ENMState::Apron:         StepApron(Pad, CameraYawDeg); break;
		case ENMState::TreeOfWoe:     StepTreeOfWoe(Pad); break;
		case ENMState::ObjectAction:  StepObjectAction(Pad); break;
		case ENMState::FloorPair:     StepFloorPair(); break;
		case ENMState::WallCrash:     StepWallCrash(Pad); break;
		case ENMState::RunEntry:      StepRunEntry(); break;
		case ENMState::Evade:         StepEvade(); break;
		case ENMState::RunUnder:      StepRunUnder(); break;
		case ENMState::CounterStance: StepCounterStance(); break;
		case ENMState::Ladder:        StepLadderState(Pad); break;
		case ENMState::Cage:          StepCageState(Pad); break;
		case ENMState::Backstage:     StepBackstageState(Pad); break;
		case ENMState::GuestRef:      StepGuestRef(Pad); break;
		case ENMState::Stomp:         StepStomp(); break;
		case ENMState::Entry:         StepEntry(); break;
		case ENMState::LeaveRing:     StepLeaveRing(); break;
		case ENMState::LostRoll:      StepLostRoll(); break;
		case ENMState::LostWalk:      StepLostWalk(); break;
		case ENMState::TagWalkBack:   StepTagWalkBack(); break;
		case ENMState::TagIn:         StepTagIn(); break;
		case ENMState::TagOut:        StepTagOut(); break;
		case ENMState::TagReach:      StepTagReach(Pad); break;
		case ENMState::Bump:
			if (AnimAtLastFrame())
			{
				if (Location == ENMLocation::Apron)
				{
					ApplyPosture(CommitAnimEnd(), false);
				}
				else
				{
					ToIdle();
				}
			}
			break;
		case ENMState::Run:           StepRun(Pad, CameraYawDeg); break;
		case ENMState::Ropes:         StepRopes(); break;
		case ENMState::HoldAttacker:  StepHoldAttacker(Pad); break;
		case ENMState::HoldVictim:    StepHoldVictim(Pad, CameraYawDeg); break;
		case ENMState::Turnbuckle:    StepTurnbuckle(Pad); break;
		case ENMState::Dive:          StepDive(); break;
		case ENMState::Taunt:         StepTaunt(Pad, CameraYawDeg); break;
		case ENMState::Strike:        StepStrike(); break;
		case ENMState::GrappleStart:  StepGrappleStart(Pad, CameraYawDeg); break;
		case ENMState::GrappleAttempt: StepGrappleAttempt(); break;
		case ENMState::Lockup:        StepLockup(); break;
		case ENMState::GrappleHold:   StepGrappleHold(Pad, CameraYawDeg); break;
		case ENMState::GrappleDecode: StepGrappleDecode(Pad, CameraYawDeg); break;
		case ENMState::GrappleBreak:  StepGrappleBreak(); break;
		case ENMState::ChangePosition: StepChangePosition(); break;
		case ENMState::Grappled:      StepGrappled(Pad); break;
		case ENMState::MoveAttacker:  StepMoveAttacker(); break;
		case ENMState::MoveVictim:    StepMoveVictim(); break;

		case ENMState::Recover:       StepRecover(Pad, CameraYawDeg); break;

		case ENMState::HitReact:
			if (bDownReact && bDownHitStep1)
			{
				PlayDownHitAnim(Opponent, DownHitSlot);
				break;
			}
			if (bDownReact && AnimAtLastFrame())
			{
				bDownReact = false;
				const int32 P = CommitAnimEnd();
				const int32 Held = DownTimer;
				const int32 Timer = DownTimer - 15;
				ReturnToLying(P);
				// A knock-out or bleeding while down, unless he stayed up.
				if (!bStayedUp && Opponent && TryKnockOut(Opponent, Opponent->CurMove, 1))
				{
					break;
				}
				DownTimer = bStayedUp ? Held : bComboHit ? DownTime() : Timer;
				bStayedUp = false;
				LastAction = FString::Printf(TEXT("down (%d upd)"), DownTimer);
				break;
			}
			if (AnimAtLastFrame())
			{
				const int32 P = CommitAnimEnd();
				if (P >= 0)
				{
					ApplyPosture(P, true);
				}
				else if (bKnockedDown)
				{
					GoDown(bHitFromBehind ? 21 : 20);
				}
				else if (HitOutcome == 1)
				{
					StartDazed();
				}
				else
				{
					ToIdle();
				}
				bKnockedDown = false;
			}
			break;

		case ENMState::Dazed:
			if (AnimA2() < 1)
			{
				if (DazedStep == 0)
				{
					DazedStep = 1;
					PlayAnim(NMAnim(0x3113), false, 1);
				}
				else if (DazedStep == 2)
				{
					// The Def Jam style's one clip steps him back, so he stands where it left him, and is free.
					CommitAnimEnd();
					ToIdle();
				}
				else
				{
					ToIdle();
				}
			}
			break;

		case ENMState::Down:   StepDown(Pad); break;
		case ENMState::GetUp:  StepGetUp(Pad, CameraYawDeg); break;
		}
	}
	if (++Pass >= 8 && bRerun)
	{
		UE_LOG(LogNMWrestler, Warning, TEXT("%s: re-run loop cut after 8 passes (%s)"), *GetDisplayName(), *UEnum::GetValueAsString(State));
		bRerun = false;
	}
	}
	while (bRerun);

	// NM fires a frame's events when it poses it, so an anim started this update still fires the frame it shows now.
	if (CurAnim && !(EventsUpdate == Update && EventsAnim == CurAnim))
	{
		FireEvents(NMNotifies::Query(CurAnim, AnimFrame));
		EventsUpdate = Update;
	}
	EventsAnim = CurAnim;

	StateWorldCollide();
	TagReadyFlags();
	EndF80();
}

void ANMWrestler::StepFree(const FNMPadFrame& InPad, float CameraYawDeg)
{
	if (HeldObject && HeldObject->IsBroken())
	{
		StartObjectAction(EObjAction::Discard);
		return;
	}
	// The C-right target switch, opens the chain: a switch ends the idle update there. A booked body's pad reads zero.
	if (TryTargetSwitch(bRumblePending ? FNMPadFrame() : InPad))
	{
		return;
	}
	bool bZeroPad = false;
	if (RumbleIdle(InPad, CameraYawDeg, bZeroPad))
	{
		return;
	}
	if (SideBodyIdle())
	{
		return;
	}
	if (TagOutOfPlace())
	{
		return;
	}
	const FNMPadFrame Pad = bZeroPad ? FNMPadFrame() : InPad;
	StepWalk(Pad, CameraYawDeg, true);
	const bool bInRing = Location == ENMLocation::Ring;
	if (bInRing && Pad.WasPressed(ENMButton::CDown) && TryClimb(Pad, CameraYawDeg))
	{
		return;
	}
	if (bInRing && Pad.WasPressed(ENMButton::A) && TryCornerDive(Pad, CameraYawDeg))
	{
		return;
	}
	if (bInRing && AnalogDeflected(Pad) && TryCornerTaunt(Pad, CameraYawDeg))
	{
		return;
	}
	if (bInRing && (TryRopeOutside(Pad, CameraYawDeg) || TryRopeMoonsault(Pad, CameraYawDeg)))
	{
		return;
	}
	if (Location == ENMLocation::Table && TryTableDive(Pad, CameraYawDeg))
	{
		return;
	}
	if (Pad.WasPressed(ENMButton::CUp) && TryTag(Pad, CameraYawDeg, false))
	{
		return;
	}
	if (Pad.WasPressed(ENMButton::CUp) && TryCageClimbOn(Pad, CameraYawDeg, false))
	{
		return;
	}
	if (Pad.WasPressed(ENMButton::CUp) && TryRingTransit(Pad, CameraYawDeg))
	{
		return;
	}
	if (TryPropActions(Pad, CameraYawDeg))
	{
		return;
	}
	if (TryCageShake(Pad, CameraYawDeg, false))
	{
		return;
	}
	if (TryIdleActions(Pad, CameraYawDeg, false, false))
	{
		return;
	}
	if (Pad.WasPressed(ENMButton::Taunt))
	{
		if (IsSpecial() && Opponent && FindMoveBySlot(0x5E) && Opponent->IsRunFlag() && Opponent->IsWhipLike()
			&& ((Location == ENMLocation::Ring && Opponent->Location == ENMLocation::Ring)
				|| (Location == ENMLocation::Floor && Opponent->Location == ENMLocation::Floor)))
		{
			ReleaseHeld(0);
			StartCatch(0x5E);
			return;
		}
		StartTaunt(Pad);
		return;
	}
}

bool ANMWrestler::TryIdleActions(const FNMPadFrame& Pad, float CameraYawDeg, bool bFromTaunt, bool bRPressEdge)
{
	// The handlers both the idle chain and the taunt share, in NM's order, so every action near a lying opponent is the same from a taunt.
	if (Location != ENMLocation::Apron && Pad.IsHeld(ENMButton::CDown) && TryStepOver(Pad, CameraYawDeg))
	{
		return true;
	}
	if (Location != ENMLocation::Apron && Pad.IsHeld(ENMButton::CDown) && PickRunTarget(Pad, CameraYawDeg))
	{
		// A run refused at a wall leaves him idle without a state change, so the head look does not reset every update.
		SetState(ENMState::Run);
		RunStep = 0;
		WalkDir = -1;
		RerunHandler();
		return true;
	}
	// R held -> block; it beats A / B / L / the stick. Holding an object puts it down instead.
	if (bRPressEdge ? Pad.WasPressed(ENMButton::R) : Pad.IsHeld(ENMButton::R))
	{
		if (HeldObject)
		{
			StartObjectAction(EObjAction::PutDown);
			return true;
		}
		if (TryPickUp())
		{
			return true;
		}
		StartBlock();
		return true;
	}
	if (!(Pad.IsHeld(ENMButton::A) && HeldObject) && TryGroundGrapple(Pad, CameraYawDeg))
	{
		return true;
	}
	if (Pad.IsHeld(ENMButton::A) && HoldB == 0)
	{
		if (HeldObject)
		{
			StartObjectAction(EObjAction::PutDown);
			return true;
		}
		ReleaseHeld(0);
		SetState(ENMState::GrappleStart);
		LatchUpdates = LegacyLoop() ? 1 : 0;
		bTauntLatch = bFromTaunt;
		bGrappleVictimDummy = false;
		LastAction = TEXT("grapple...");
		RerunHandler();
		return true;
	}
	// B held, not on the apron, at a lying opponent
	if (Pad.IsHeld(ENMButton::B) && Location != ENMLocation::Apron && TryGroundStrike())
	{
		return true;
	}
	if (Pad.IsHeld(ENMButton::B) && Location != ENMLocation::Apron && TryStomp(false))
	{
		return true;
	}
	if (!HeldObject && !LegacyLoop() && Pad.IsHeld(ENMButton::B) && Location != ENMLocation::Apron)
	{
		ReleaseHeld(0);
		SetState(ENMState::GrappleStart);
		bStrikeLatch = true;
		bTauntLatch = bFromTaunt;
		LatchUpdates = 0;
		bGrappleVictimDummy = false;
		LastAction = TEXT("strike...");
		RerunHandler();
		return true;
	}
	bWeaponKick = Pad.Stick.Size() >= Config->StickThreshold;
	if (ActB && HeldObject && TryWeaponStrike(ActB == 2 ? 1 : 0, false))
	{
		return true;
	}
	if (bCombo)
	{
		StartStrike(ENMGrapple::StrikeCombo, ENMDir::None);
		return true;
	}
	if (ActB)
	{
		RouteStrike(Pad, ActB);
		return true;
	}
	if (Pad.IsHeld(ENMButton::L))
	{
		if (HeldObject)
		{
			StartObjectAction(EObjAction::PutDown);
			return true;
		}
		if (Row.WhipEvasionMove != ENMWhipEvasionMove::None && Opponent && Location == ENMLocation::Ring && Opponent->Location == ENMLocation::Ring
			&& Opponent->IsRunFlag() && Opponent->bWhipped)
		{
			const float D = FMath::Abs(FMath::FindDeltaAngleDegrees(YawToOpponent(), Opponent->Facing));
			if (D < NM::AngleToDeg(0x71) || D >= NM::AngleToDeg(0x790))
			{
				StartEvade(Pad);
				return true;
			}
		}
		if (TryHunchTurn())
		{
			return true;
		}
		if (!(Opponent && Opponent->State == ENMState::Hunched && SameArea() && DistanceToOpponent() < 85.f) && TryPin())
		{
			return true;
		}
		if (TryCornerTurn())
		{
			return true;
		}
		if (Opponent && Opponent->State == ENMState::TreeOfWoe && Opponent->CornerStep == 0 && Location == ENMLocation::Ring
			&& Opponent->Location == ENMLocation::Ring && FVector2D::Distance(PelvisWorld(), Opponent->PelvisWorld()) < 120.f)
		{
			ReleaseHeld(0);
			StartCornerPull(true);
			return true;
		}
		if (Location == ENMLocation::Ring || Location == ENMLocation::Floor)
		{
			StartCounterStance();
			return true;
		}
	}
	if (bGuestRef && TryGuestRefCLeft(Pad))
	{
		return true;
	}
	if (TryHeldActions(Pad))
	{
		return true;
	}
	if (TryMountLadder(Pad))
	{
		return true;
	}
	return false;
}

bool ANMWrestler::TryTableStrike()
{
	if (Location != ENMLocation::Table || !Opponent || Opponent->Location != ENMLocation::Floor || HeldObject
		|| FVector2D::Distance(PelvisWorld(), Opponent->PelvisWorld()) >= 160.f
		|| FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, YawToOpponent())) >= 90.f)
	{
		return false;
	}
	UAnimMontage* Anim = NMAnim(0x330B);
	const FNMMoveRow* Rec = Props ? Props->GenericRecord(0x49) : nullptr;
	if (!Anim || !Rec)
	{
		UE_LOG(LogNMWrestler, Error, TEXT("%s: state 0xBF needs anim A_330B (bake it) and generic record 0x49"), *Row.DisplayName);
		return false;
	}
	CurMove = *Rec;
	CurMove.Slot = 0x49;
	CurMove.AttackerMontage = ResolveAnim(FName(TEXT("A_330B")));
	bHitDone = false;
	bGroundStrike = false;
	WalkDir = -1;
	SetState(ENMState::Strike);
	bTableStrike = true;
	PlayAnim(Anim, false, 3);
	LastAction = TEXT("strike off the table (0xBF)");
	return true;
}

void ANMWrestler::RouteStrike(const FNMPadFrame& Pad, int32 Act)
{
	if (Act == 1 && TryCageLegGrab())
	{
		return;
	}
	if (Act == 1 && TryTableStrike())
	{
		return;
	}
	if (Act == 1 && IsRunnerAtMe(NM::AngleToDeg(0x600)) && SameArea())
	{
		if (const FNMMoveRow* Counter = FindMoveBySlot(0xCD))
		{
			StartSlotStrike(*Counter);
			return;
		}
	}
	if (Act == 1 && Opponent && (Opponent->IsCornerEC1() || (Opponent->State == ENMState::TreeOfWoe && Opponent->CornerStep == 0))
		&& SameArea() && Location == ENMLocation::Ring && DistanceToOpponent() < 180.f)
	{
		if (const FNMMoveRow* CornerKick = FindMoveBySlot(PadDir(Pad) == ENMDir::None ? 0xB0 : 0xB1))
		{
			StartSlotStrike(*CornerKick);
			return;
		}
	}
	StartStrike(Act == 2 ? ENMGrapple::StrikeStrong : ENMGrapple::StrikeWeak, PadDir(Pad));
}

FVector2D ANMWrestler::WalkVelocity(const FVector2D& Move) const
{
	const FVector2D M = Move.GetSafeNormal();
	const FVector2D Opp = Opponent ? Opponent->Ground : Ground;
	const float Fwd = WalkSpeed(false), Back = WalkSpeed(true);
	const auto Axis = [&](float D, float Me, float Him)
	{
		return D * ((D > 0.f ? Him > Me : Him < Me) ? Fwd : Back);
	};
	return FVector2D(Axis(M.X, Ground.X, Opp.X), Axis(M.Y, Ground.Y, Opp.Y));
}

bool ANMWrestler::IsStrideHeld() const
{
	const FString Name = GetNameSafe(CurAnim);
	const int32 Id = Name.StartsWith(TEXT("A_")) ? int32(FParse::HexNumber(*Name.Mid(2))) : 0;
	const bool bWalkAnim = (Id >= 0x2DE8 && Id < 0x2DE8 + 0x2A) || (Id >= 0x2E15 && Id <= 0x2E15 + 0x17);
	if (WalkDir >= 0 && WalkDir < 6 && !HeldObject && !IsTired() && NMStanceSource(Row.Stance).Game == ENMStanceGame::VPW2 && CurAnim == BaseAnim(WalkFields[WalkDir]))
	{
		return AnimFrame <= WrestlerT().Limit[WalkDir];
	}
	return bWalkAnim && AnimFrame <= 7;
}

void ANMWrestler::StepWalk(const FNMPadFrame& Pad, float CameraYawDeg, bool bChangeState, const FVector2D* WorldDir)
{
	if (Opponent && !WorldDir)
	{
		TurnToward(YawToOpponent(), Config->TurnRate);
	}
	if (WorldDir || Pad.Stick.Size() >= Config->StickThreshold)
	{
		const FVector2D Move = WorldDir ? *WorldDir : StickToWorld(Pad.Stick, CameraYawDeg);
		const FVector2D Vel = WalkVelocity(Move);
		const float D = FMath::FindDeltaAngleDegrees(Facing, DirYaw(Move));
		const bool bOppHunched = Opponent && Opponent->State == ENMState::Hunched;
		if (bPushWalk)
		{
			if (FMath::Abs(D) > NM::AngleToDeg(0x100) || !bOppHunched)
			{
				bPushWalk = false;
				Ground += Vel;
				PlayAnim(BaseAnim(WalkFields[0]), true, 1);
				WalkDir = 0;
			}
			else
			{
				Ground += Vel * 0.5f;
				Opponent->Ground += Vel * 0.5f;
			}
			return;
		}
		Ground += Vel;
		// The push walk starts only when the first body touched is the target, he is hunched, I am empty-handed, facing him
		// and walking along the facing.
		bPushWalk = bOppHunched && SameArea() && !HeldObject && FirstBodyTouched() == Opponent
			&& FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, YawToOpponent())) < NM::AngleToDeg(0x17) && FMath::Abs(D) <= NM::AngleToDeg(0x100);
		const int32 Dir = WalkIndex(D);
		if (bChangeState && State != ENMState::Walk)
		{
			SetState(ENMState::Walk, ENMSet::Same);
		}
		// Picks the anim every update; a new id starts at frame 0
		UAnimMontage* Want = bPushWalk ? NMAnim(0x2E2D) : BaseAnim(WalkFields[Dir]);
		if (!Want)
		{
			Want = BaseAnim("Idle");
		}
		if (Want && CurAnim != Want)
		{
			PlayAnim(Want, true, 3);
		}
		WalkDir = Dir;
	}
	else
	{
		bPushWalk = false;
		if (IsStrideHeld())
		{
			return;
		}
		if (WalkDir >= 0 || (bChangeState && State != ENMState::Idle))
		{
			if (bChangeState)
			{
				ToIdle(true);
			}
			else
			{
				PlayAnim(BaseAnim("Idle"), true, 3);
			}
			WalkDir = -1;
		}
		else if (bChangeState && State == ENMState::Idle && CurAnim != BaseAnim("Idle")
			&& (CurAnim == StanceAnim() || CurAnim == TiredIdleAnim() || (CurAnim && CurAnim == Vpw2FarIdleAnim())))
		{
			PlayAnim(BaseAnim("Idle"), true, 3);
		}
	}
}

UAnimMontage* ANMWrestler::StanceAnim() const
{
	const TObjectPtr<UAnimMontage>* Found = Base.Find(TEXT("Idle"));
	return Found ? Found->Get() : nullptr;
}

UAnimMontage* ANMWrestler::TiredIdleAnim() const
{
	return const_cast<ANMWrestler*>(this)->NMAnim(0x2DE2 + TiredPart);
}

float ANMWrestler::RunSpeed() const
{
	return WalkSpeed(false) * 2.f;
}

namespace
{
	float RunRopeStopNow() { return NM::Ring().RopePlane - 30.f; }
	struct FCornerPosts { const FVector2D& operator[](int32 C) const { return NM::Ring().Posts[C]; } } CornerPost;

	float SideYaw(int32 Side, bool bOutward)
	{
		const FVector2D N = ANMRopes::Outward(Side) * (bOutward ? 1.f : -1.f);
		return FMath::RadiansToDegrees(FMath::Atan2(N.Y, N.X));
	}
}

bool ANMWrestler::PickRunTarget(const FNMPadFrame& Pad, float CameraYawDeg)
{
	bCornerRun = false;
	bNoInputRun = false;
	bBackedIntoRope = false;
	const FVector2D In = StickToWorld(Pad.Stick, CameraYawDeg);
	if (Location != ENMLocation::Ring)
	{
		if (In.Size() >= Config->StickThreshold)
		{
			const float Deg = DirYaw(In);
			const float FromAxis = FMath::Abs(FMath::Fmod(FMath::Abs(Deg) + 45.f, 90.f) - 45.f);
			RunTarget = FromAxis > 22.5f ? 45.f * (2.f * FMath::RoundToFloat((Deg - 45.f) / 90.f) + 1.f) : 90.f * FMath::RoundToFloat(Deg / 90.f);
		}
		else
		{
			bNoInputRun = true;
			RunTarget = Opponent ? YawToOpponent() : Facing;
		}
		return RunStartAllowed();
	}
	auto CornerOf = [](const FVector2D& D)
	{
		for (int32 C = 0; C < 4; ++C)
		{
			if (FMath::Sign(CornerPost[C].X) == FMath::Sign(D.X) && FMath::Sign(CornerPost[C].Y) == FMath::Sign(D.Y)) { return C; }
		}
		return 0;
	};
	if (In.Size() >= Config->StickThreshold)
	{
		const float Deg = FMath::RadiansToDegrees(FMath::Atan2(In.Y, In.X));
		const float FromAxis = FMath::Abs(FMath::Fmod(FMath::Abs(Deg) + 45.f, 90.f) - 45.f);
		if (FromAxis > 22.5f)
		{
			RunSide = CornerOf(In);
			if (FVector2D::Distance(Ground, CornerPost[RunSide]) < NM::Ring().CornerStand)
			{
				return false;
			}
			bCornerRun = true;
			RunTarget = DirYaw(CornerPost[RunSide] - Ground);
			return true;
		}
		RunSide = ANMRopes::SideFacing(In);
		RunTarget = SideYaw(RunSide, true);
		const float Toward = FVector2D::DotProduct(Ground, ANMRopes::Outward(RunSide));
		bBackedIntoRope = Toward > 150.f && FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, SideYaw(RunSide, false))) < 85.f;
		return bBackedIntoRope || RunStartAllowed();
	}
	bNoInputRun = true;
	const FVector2D Dir = Opponent ? YawDir(YawToOpponent()) : YawDir(Facing);
	float BestT = TNumericLimits<float>::Max();
	for (int32 S2 = 0; S2 < 4; ++S2)
	{
		const float Dn = FVector2D::DotProduct(Dir, ANMRopes::Outward(S2));
		if (Dn > KINDA_SMALL_NUMBER)
		{
			const float T = (NM::Ring().RopePlane - FVector2D::DotProduct(Ground, ANMRopes::Outward(S2))) / Dn;
			if (T < BestT) { BestT = T; RunSide = S2; }
		}
	}
	const FVector2D Hit = Ground + Dir * BestT;
	const int32 C = CornerOf(Hit);
	if (FVector2D::Distance(Hit, CornerPost[C]) < 43.84f)
	{
		RunSide = C;
		bCornerRun = true;
		RunTarget = DirYaw(CornerPost[C] - Ground);
		return FVector2D::Distance(Ground, CornerPost[C]) >= NM::Ring().CornerStand;
	}
	RunTarget = DirYaw(Dir);
	return RunStartAllowed();
}

bool ANMWrestler::RunBlocked()
{
	// func_8010FF78: refused for every kind of run
	const FVector2D V = YawDir(RunTarget) * RunSpeed();
	Ground += V;
	const bool bBlocked = RunContact() != nullptr || LadderBodyTouched() != nullptr;
	Ground -= V;
	return bBlocked;
}

ANMWrestler* ANMWrestler::RunContact()
{
	ANMWrestler* const Target = Opponent;
	ANMWrestler* Best = nullptr;
	float BestD = TNumericLimits<float>::Max();
	for (ANMWrestler* B : OtherBodies())
	{
		Opponent = B;
		const bool bLying = B->State == ENMState::Down || B->IsLyingShape();
		const float D = FVector2D::Distance(PelvisWorld(), B->PelvisWorld());
		if (D < BestD && (bLying ? RunnerLyingContact() != 0 : Touches(B)))
		{
			BestD = D;
			Best = B;
		}
	}
	Opponent = Target;
	return Best;
}

bool ANMWrestler::RunStartAllowed() const
{
	// A face one step ahead refuses the run, unless it is an entry face met near head-on, which starts the running entry.
	FNMFace F;
	const FVector2D V = YawDir(RunTarget) * RunSpeed();
	if (!ProbeSphere(V, 30.f, F))
	{
		return true;
	}
	return (F.Flags & NMFace::RunEntry) && FVector2D::DotProduct(V.GetSafeNormal(), F.N) < -0.6428f;
}

void ANMWrestler::AnchorBody()
{
	if (CurAnim && !bRebaseAnchorSet)
	{
		RebaseAnchor = Ground + LocalToWorld(PelvisGround(CurAnim, float(AnimFrame) / NM::FrameRate), Facing);
		bRebaseAnchorSet = true;
	}
}

UAnimMontage* ANMWrestler::RunLoopAnim() const
{
	UAnimMontage* Whip = bWhipped && !HeldObject && Row.Stance == ENMStance::Women ? const_cast<ANMWrestler*>(this)->NMAnim(0x2E3F) : nullptr;
	return Whip ? Whip : BaseAnim("Run");
}

void ANMWrestler::StartRunStop()
{
	if (State != ENMState::Run)
	{
		SetState(ENMState::Run);
	}
	RunStep = 3;
	RunVel = FVector2D::ZeroVector;
	UAnimMontage* Stop = BaseAnim("RunStop");
	if (Stop && Stop->GetFName() == FName(TEXT("A_2E46")) && Row.WeightClass == ENMWeightClass::Light && NMAnim(0x2E45))
	{
		Stop = NMAnim(0x2E45);
	}
	PlayAnim(Stop ? Stop : BaseAnim("Idle"), false, 1);
	LastAction = TEXT("run stop");
}

bool ANMWrestler::RunMeetsBody(ANMWrestler* Body)
{
	if (Body->State == ENMState::Down || Body->IsLyingShape())
	{
		// A lying body stops the runner, or with C-down held he hurdles it; never a pass-through.
		switch (RunnerLyingContact())
		{
		case 1:
			StartRunStop();
			return true;
		case 2:
			if (UAnimMontage* Hop = NMAnim(0x2ECC))
			{
				if (State != ENMState::Run)
				{
					SetState(ENMState::Run);
				}
				else if (RunStep == 1)
				{
					Facing = RunTarget;
				}
				ReleaseHeld(0);
				bHoppedOpponent = true;
				Body->DownTimer += 17;
				PlayAnim(Hop, false, 3);
				RunStep = 4;
				LastAction = TEXT("hop over");
				return true;
			}
			StartRunStop();
			return true;
		default:
			return false;
		}
	}
	bHoppedOpponent = false;
	if (RunIntoLadder())
	{
		return true;   // whipped into the man on the ladder
	}
	const ENMState O = Body->State;
	const bool bMeBehindHim = IsBehindOpponent();
	const bool bHeBehindMe = Body->IsBehindBody(this);
	if (O == ENMState::Evade && (Body->bEvadeActive || bRanUnder))
	{
	}
	else if (Body->IsRunFlag())
	{
		ReleaseHeld(0);
		Body->ReleaseHeld(0);
		Body->StartBump(bMeBehindHim);
		StartBump(bHeBehindMe);
		return true;
	}
	else if (O == ENMState::Block && Body->BlockStep != 4 && !bMeBehindHim)
	{
		// A blocker who does not have me behind him: the runner bumps, the blocker takes the block hit (no spirit).
		Body->BlockStep = 3;
		Body->bBlockHitSpirit = false;
		Body->PlayAnim(Body->BaseAnim("BlockHit"), false, 1);
		ReleaseHeld(0);
		StartBump(bHeBehindMe);
		return true;
	}
	else if (bWhipped && Location == ENMLocation::Ring && O == ENMState::CornerDazed && Body->CornerStep != 5 && Body->CornerStep != 6)
	{
		const bool bHisBack = bMeBehindHim;
		Body->bHitFromBehind = bHisBack;
		Body->HitOutcome = 0;
		Body->bKnockedDown = false;
		Body->bDownReact = false;
		Body->bHitRunning = false;
		Body->WalkDir = -1;
		Body->SetState(ENMState::HitReact, ENMSet::Next);
		Body->PlayAnim(Body->NMAnim(bHisBack ? 0x2F21 : 0x2F20), false, 3);
		Body->LastAction = TEXT("hit by the runner in the corner");
		StartBump(bHeBehindMe);
		return true;
	}
	else if (bWhipped && O == ENMState::RopeStagger && Body->RopeStep == 1)
	{
		Body->StartOverTop(true, false, Body->RopeSide);
		StartBump(bHeBehindMe);
		return true;
	}
	else if (O == ENMState::Turnbuckle || O == ENMState::Dive)
	{
	}
	else if (O != ENMState::Down && !Body->IsLyingShape())
	{
		StartRunStop();
		return true;
	}
	return false;
}

bool ANMWrestler::RunMove(bool bCanRebound)
{
	Ground += RunVel;
	Vel288 = RunVel;
	// func_801112F0: the nearest body touched, whoever it is
	ANMWrestler* const Contact = RunContact();
	if (!Contact)
	{
		bHoppedOpponent = false;
	}
	else
	{
		ANMWrestler* const Target = Opponent;
		Opponent = Contact;
		const bool bEnded = RunMeetsBody(Contact);
		if (Opponent == Contact)
		{
			Opponent = Target;
		}
		if (bEnded)
		{
			return true;
		}
	}
	if (RunIntoLadder())
	{
		return true;
	}
	if (Location != ENMLocation::Ring)
	{
		const FVector2D Before = Ground;
		WorldCollide(1.f, 0x2u, 0, nullptr, false);
		const FVector2D Push = Ground - Before;
		// The wall reactions only in the run loop; the start anim only pushes.
		if (bCanRebound && !Push.IsNearlyZero() && FVector2D::DotProduct(Push.GetSafeNormal(), RunVel.GetSafeNormal()) < -0.0349f)
		{
			if (!bWhipped && Props && (PressedNow | HeldNow) & int32(ENMButton::CLeft))
			{
				if (const FNMFace* F = Props->FindPushedFace(PelvisWorld(), RunVel, NMFace::Crowd))
				{
					if (!Cast<ANMRingSteps>(F->Owner))
					{
						ObjFace = *F;
						StartObjectAction(EObjAction::Crowd);
						return true;
					}
				}
			}
			if (bWhipped && bHasLastFace && (LastFace.Flags & NMFace::Backstage) && IsLegal())
			{
				const ANMMatchGameMode* BackGM = GetWorld()->GetAuthGameMode<ANMMatchGameMode>();
				if (UNMBackstageMatch* Back = BackGM ? BackGM->GetBackstage() : nullptr; Back && Back->RequestChange(this, nullptr, LastFace))
				{
					return true;
				}
			}
			if (bWhipped && bHasLastFace && (LastFace.Word26 == 0 || (LastFace.Word26 & 0x30F8)) && !(LastFace.Flags & NMFace::Backstage))
			{
				if (LastFace.Flags & 1)
				{
					StartWallCrash(LastFace);
					return true;
				}
				if (LastFace.Flags & 2)
				{
					bWhipped = false;
					LadderRunCrash(500);
					return true;
				}
				if (LastFace.Flags & 0x400)
				{
					StartWallSlam(LastFace, true);
					return true;
				}
			}
			bWhipped = false;
			StartRunStop();
			return true;
		}
		return false;
	}
	bool bTouchedTarget = false;
	for (int32 S2 = 0; S2 < 4; ++S2)
	{
		const FVector2D N = ANMRopes::Outward(S2);
		const float P = FVector2D::DotProduct(Ground, N);
		if (P > RunRopeStopNow())
		{
			Ground -= N * (P - RunRopeStopNow());
			if (!bCornerRun && FVector2D::DotProduct(RunVel.GetSafeNormal(), N) > 0.0349f)
			{
				bTouchedTarget = true;
			}
		}
	}
	if (bCornerRun && !bWhipped && FVector2D::Distance(Ground, CornerPost[RunSide]) < NM::Ring().CornerStand && CornerFree(RunSide))
	{
		if (bAnalogHeld)
		{
			if (HeldObject)
			{
				StartRunStop();
				return true;
			}
			StartCornerTaunt(RunSide);
			if (State == ENMState::Taunt)
			{
				return true;
			}
		}
		else if (bCDownHeld && PickDiveRow())
		{
			StartClimb(RunSide);
			return true;
		}
	}
	if (bWhipped && bCornerRun && Location == ENMLocation::Ring && !bCornerTryUsed && !bRanUnder && Row.bIrishWhipAbility
		&& (IsSpecial() || !Opponent || !Opponent->IsSpecial()) && (PressedNow & MaskABLR))
	{
		const float D = FVector2D::Distance(PelvisWorld(), CornerPost[RunSide]);
		if (D >= 75.27f && D <= 175.27f)
		{
			bCornerTryUsed = true;
			if (WhipSpecialRoll())
			{
				CornerFlip = (PressedNow & int32(ENMButton::A)) ? 0x1A : 0x19;
			}
		}
	}
	int32 ArrivedCorner = -1;
	if (bCornerRun && (bWhipped || bRanUnder))
	{
		// The base is clamped where NM clamps the pelvis sphere, so the test reads the pelvis.
		const FVector2D Pelvis = PelvisWorld();
		for (int32 C = 0; C < 4; ++C)
		{
			if (FMath::Min(FVector2D::Distance(Pelvis, CornerPost[C]), FVector2D::Distance(Ground, CornerPost[C])) < 43.84f)
			{
				ArrivedCorner = C;
			}
		}
	}
	else if (bCornerRun && FVector2D::Distance(Ground, CornerPost[RunSide]) < 43.84f)
	{
		StartRunStop();
		return true;
	}
	if (ArrivedCorner >= 0)
	{
		if (CornerFlip)
		{
			StartCornerFlip(ArrivedCorner, CornerFlip == 0x1A);
			return true;
		}
		if (Opponent && Opponent->State == ENMState::Turnbuckle && Opponent->Corner == ArrivedCorner)
		{
			StartRunStop();
			return true;
		}
		RunSide = ArrivedCorner;
		StartCornerCrash();
		return true;
	}
	// The run-under touching the rope early and square to it goes over the top rope instead of rebounding.
	if (bCanRebound && bTouchedTarget && bRunUnderActive && bRanUnder && AnimFrame < 20
		&& FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, SideYaw(RunSide, true))) < 20.f)
	{
		if (IsCageMatch())
		{
			// The cage rule: the ladder's crash with its chance, not over the top.
			LadderRunCrash(500);
			return true;
		}
		StartOverTop(false, true, RunSide);
		return true;
	}
	if (bCanRebound && bTouchedTarget)
	{
		SetState(ENMState::Ropes);
		RunStep = 0;
		RerunHandler();
		return true;
	}
	return false;
}

void ANMWrestler::StepRun(const FNMPadFrame& Pad, float CameraYawDeg)
{
	if (RunStep >= 20 && RunStep <= 23)
	{
		StepApronRun(Pad, CameraYawDeg);
		return;
	}
	const bool bStickActive = Pad.Stick.Size() >= Config->StickThreshold;
	const bool bDirPressed = (bStickActive && !bStickWasActive)
		|| (Pad.Pressed & (int32(ENMButton::DUp) | int32(ENMButton::DDown) | int32(ENMButton::DLeft) | int32(ENMButton::DRight)));
	bStickWasActive = bStickActive;
	switch (RunStep)
	{
	case 0:
		if (!PickRunTarget(Pad, CameraYawDeg) || RunBlocked())
		{
			SetState(ENMState::Idle, ENMSet::Next);
			WalkDir = -1;
			return;
		}
		RopeHits = 0;
		RunUnders = 0;
		RunRopesLeft = 0;
		RunVel = YawDir(RunTarget) * RunSpeed();
		if (bBackedIntoRope)
		{
			SetState(ENMState::Ropes);
			RunStep = 5;
			RerunHandler();
			return;
		}
		PlayAnim(BaseAnim("RunStart") ? BaseAnim("RunStart") : BaseAnim("Run"), false, 3);
		RunTurnLeft = FMath::Max(1, AnimLengthFrames(CurAnim));
		RunTurn = FMath::FindDeltaAngleDegrees(Facing, RunTarget) / float(RunTurnLeft);
		bStickWasActive = bStickActive;
		RunStep = 1;
		LastAction = bCornerRun ? TEXT("corner run") : TEXT("run");
		[[fallthrough]];
	case 1:
		// While the start anim plays only the move, the contacts and the running entries; no action inputs. The facing turns
		// over the start anim, then snaps to the target.
		Facing = FRotator::NormalizeAxis(Facing + RunTurn);
		if (RunMove(false) || TryRunEntry(Pad, RunTarget))
		{
			return;
		}
		if (AnimAtLastFrame())
		{
			Facing = RunTarget;
			RunStep = 2;
		}
		return;
	case 2:
		if (CurAnim != RunLoopAnim())
		{
			PlayAnim(RunLoopAnim(), true, 1);
		}
		if (!bWhipped && TagOutOfPlace(false))
		{
			StartRunStop();
			return;
		}
		if (bCornerRun)
		{
			Facing = DirYaw(CornerPost[RunSide] - Ground);
			RunVel = YawDir(Facing) * RunSpeed();
		}
		// The move, the contacts and the running entries before the action inputs, so a weapon swing can't start from a
		// contact the move would have stopped at.
		if (RunMove(true) || TryRunEntry(Pad, Facing))
		{
			return;
		}
		if (!bWhipped && Pad.IsHeld(ENMButton::B) && TryStomp(true))
		{
			return;
		}
		if (TryRunGroundStrike(Pad))
		{
			return;
		}
		if (!bWhipped && Pad.IsHeld(ENMButton::B) && TryCageRunStrike())
		{
			return;
		}
		if (TryRunAttack(Pad))
		{
			return;
		}
		if (bDirPressed && !bWhipped)
		{
			StartRunStop();
		}
		return;
	case 4:
		WorldCollide(1.f, 0x2u, 0, nullptr, false);
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			if (bCDownHeld)
			{
				PlayAnim(BaseAnim("Run"), true, 3);
				RunStep = 2;
			}
			else
			{
				StartRunStop();
				RunStep = 5;
			}
		}
		return;
	case 6:
		// The running duck: the run's velocity, the body push and the world only. It neither rebounds nor stops at a wrestler: the ropes
		// just hold him, and the rebound comes from the run loop once the duck has ended.
		Ground += RunVel;
		Vel288 = RunVel;
		WorldCollide(1.f, 0x22u, 0, nullptr, false);
		DuckUnderStrike();
		// L released at frame 11: the rise
		if (AnimFrame == 11 && !Pad.IsHeld(ENMButton::L) && NMAnim(0x2E4B))
		{
			PlayAnim(NMAnim(0x2E4B), false, 1);
			RunStep = 13;
			return;
		}
		if (AnimAtLastFrame())
		{
			RunStep = 2;
		}
		return;
	case 13:
		WorldCollide(1.f, 0x22u, 0, nullptr, false);
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	case 10:
		if (Opponent)
		{
			Opponent->bFreezeRequest = true;
			if (Opponent->State == ENMState::Down)
			{
				Opponent->bFreezeRequest = false;
				Opponent->bDownFrozen = true;
			}
		}
		PlayAnim(BaseAnim("Run"), true, 1);
		RunStep = 11;
		return;
	case 11:
		RunStep = 12;
		ForcedRunLeft = 0;
		return;
	case 12:
	{
		// Toward the rope a ray along the facing hits, at full speed, turned onto its normal over 6 updates; world collision only.
		if (ForcedRunLeft == 0)
		{
			const FVector2D P = PelvisWorld(), Dir = YawDir(Facing);
			float BestT = TNumericLimits<float>::Max();
			for (int32 S2 = 0; S2 < 4; ++S2)
			{
				const float Dn = FVector2D::DotProduct(Dir, ANMRopes::Outward(S2));
				if (Dn > KINDA_SMALL_NUMBER)
				{
					const float T = (NM::Ring().RopePlane - FVector2D::DotProduct(P, ANMRopes::Outward(S2))) / Dn;
					if (T < BestT) { BestT = T; RunSide = S2; }
				}
			}
			if (Opponent && FMath::Abs(FMath::FindDeltaAngleDegrees(SideYaw(RunSide, true), Opponent->Facing)) < 60.f)
			{
				RunSide = (RunSide + 3) & 3;
			}
			RunVel = ANMRopes::Outward(RunSide) * RunSpeed();
			ForcedRunTurn = FMath::FindDeltaAngleDegrees(Facing, SideYaw(RunSide, true)) / 6.f;
			ForcedRunLeft = 6;
		}
		Facing = FRotator::NormalizeAxis(Facing + ForcedRunTurn);
		Ground += RunVel;
		Vel288 = RunVel;
		WorldCollide(1.f, 0x2u, 0, nullptr, false);
		if (--ForcedRunLeft <= 0)
		{
			Facing = SideYaw(RunSide, true);
			RunRopesLeft = 3;
			RopeHits = 0;
			RunStep = 2;
		}
		return;
	}
	default:
		WorldCollide(1.f, 0x2u, 0, nullptr, false);
		if (RunStep == 3 && TryRunGroundStrike(Pad))
		{
			return;
		}
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
}

void ANMWrestler::KnockApronMen(int32 ReactFlags)
{
	// func_801211F8
	for (ANMWrestler* B : OtherBodies())
	{
		const bool bBusy = (B->F80 & 1) || B->State == ENMState::OverTop || B->State == ENMState::Turnbuckle || B->State == ENMState::Dive
			|| (B->State == ENMState::Apron && (B->ApronBusy > 0 || B->ApronStep == 3));
		if (B->Location == ENMLocation::Apron && !bBusy && FVector2D::Distance(PelvisWorld(), B->PelvisWorld()) <= 66.f)
		{
			B->StartApronKnockOff(ReactFlags);
		}
	}
}

void ANMWrestler::StepRopes()
{
	const FVector2D N = ANMRopes::Outward(RunSide);
	auto Along = [this]() { return FVector2D::DotProduct(Ground, ANMRopes::AlongAxis(RunSide)); };
	auto RunOn = [this]()
	{
		RunSide = (RunSide + 2) & 3;
		RunVel = YawDir(Facing) * RunSpeed();
		SetState(ENMState::Run);
		RunStep = 2;
		bStickWasActive = true;
		RerunHandler();
	};
	switch (RunStep)
	{
	case 0:
		AnchorBody();
		Facing = PrevFacing = SideYaw(RunSide, true);
		PlayAnim(BaseAnim("RopeHit"), false, 1);
		++RopeHits;
		bNoInputRun = false;
		if (RingRopes)
		{
			RingRopes->Impulse(FVector2D::DotProduct(Ground, N) >= NM::Ring().RopePlane ? 12 : 6, RunSide, Along(), this);
		}
		LastAction = TEXT("ropes");
		RunStep = 1;
		[[fallthrough]];
	case 1:
		KnockApronMen(0x800);
		// Only the plain rope-hit anims take the offsets; the holding ones carry their own motion.
		if (!HeldObject || CurAnim == NMAnim(0x2EB1))
		{
			Ground += N * WrestlerT().RopeHitOffsets[FMath::Clamp(AnimFrame, 0, 5)];
		}
		if (bWhipped && !bRopeHoldA && !bRanUnder && RopeHits == 1 && AnimFrame < 3 && (PressedNow & MaskABLR) && !HeldObject
			&& Row.bIrishWhipAbility && (IsSpecial() || !Opponent || !Opponent->IsSpecial()) && WhipSpecialRoll())
		{
			if (PressedNow & int32(ENMButton::A))
			{
				bRopeHoldA = true;
			}
			else if (UAnimMontage* Hold = Row.GameplayStyle == ENMGameplayStyle::DefJam ? BaseAnim(TEXT("RopeHold")) : nullptr)
			{
				// The Def Jam style holds with Vendetta's own one clip, which carries its own motion; the side's ropes come to his body while it plays.
				AnchorBody();
				PlayAnim(Hold, false, 3);
				if (!RingRopes || !RingRopes->BodyPin(3, RunSide, this, Hold))
				{
					if (RingRopes)
					{
						RingRopes->Impulse(7, RunSide, Along(), this);
					}
				}
				bWhipped = false;
				RunStep = 10;
				LastAction = TEXT("holds the ropes (Def Jam)");
				return;
			}
			else
			{
				AnchorBody();
				PlayAnim(NMAnim(0x2EB3), false, 1);
				// The ropes hold every wrestler who grabs them; impulse 7 only for ropes that can't be held.
				if (RingRopes && !RingRopes->BodyPin(3, RunSide, this, CurAnim.Get()))
				{
					RingRopes->Impulse(7, RunSide, Along(), this);
				}
				bWhipped = false;
				RunStep = 8;
				LastAction = TEXT("holds the ropes");
				return;
			}
		}
		if (AnimAtLastFrame())
		{
			AnchorBody();
			Facing = PrevFacing = SideYaw(RunSide, false);
			PlayAnim(BaseAnim("RopeRebound"), false, 1);
			RunStep = 2;
		}
		return;
	case 2:
		if (!HeldObject || CurAnim == NMAnim(0x2EB2))
		{
			Ground += N * WrestlerT().RopeReboundOffsets[FMath::Clamp(AnimFrame, 0, 15)];
		}
		if (AnimAtLastFrame())
		{
			if (bWhipped && !bRopeHoldA && RopeHits >= 2)
			{
				AnchorBody();
				ToIdle(true);
				LastAction = TEXT("whip run over");
				return;
			}
			if (bRopeHoldA && bWhipped)
			{
				bWhipped = false;
				bRanUnder = false;
				RunRopesLeft = 0;
				LastAction = TEXT("off the ropes (free)");
			}
			RunOn();
			if (RunRopesLeft > 0 && --RunRopesLeft == 0)
			{
				StartRunStop();
			}
		}
		return;
	case 5:
		PlayAnim(BaseAnim("RopeBackIn"), false, 3);
		RunVel = N * RunSpeed();
		RunTurnLeft = 6;
		RunTurn = FMath::FindDeltaAngleDegrees(Facing, SideYaw(RunSide, false)) / 6.f;
		RunStep = 6;
		[[fallthrough]];
	case 6:
		if (RunTurnLeft > 0)
		{
			Facing = FRotator::NormalizeAxis(Facing + RunTurn);
			--RunTurnLeft;
		}
		Ground += RunVel;
		Vel288 = RunVel;
		if (FVector2D::DotProduct(Ground, N) >= RunRopeStopNow())
		{
			Ground -= N * (FVector2D::DotProduct(Ground, N) - RunRopeStopNow());
			AnchorBody();
			Facing = PrevFacing = SideYaw(RunSide, false);
			PlayAnim(BaseAnim("RopeBackHit"), false, 1);
			++RopeHits;
			RunStep = 7;
		}
		return;
	case 8:
		// Past the table's entries the ROM reads zeros.
		Ground += N * WrestlerT().RopeHitOffsets[FMath::Clamp(AnimFrame, 0, 5)];
		if (AnimAtLastFrame())
		{
			AnchorBody();
			Facing = PrevFacing = SideYaw(RunSide, false);
			PlayAnim(NMAnim(0x2EB4), false, 1);
			Ground += N * WrestlerT().RopeReboundOffsets[0];
			if (RingRopes)
			{
				RingRopes->BodyPin(3, RunSide, this, CurAnim.Get());
			}
			RunStep = 9;
		}
		return;
	case 9:
		Ground += N * WrestlerT().RopeReboundOffsets[FMath::Clamp(AnimFrame, 0, 15)];
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	case 10:
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	default:
		KnockApronMen(0x800);
		if (AnimFrame == 4 && RingRopes)
		{
			RingRopes->Impulse(6, RunSide, Along(), this);
		}
		if (AnimAtLastFrame())
		{
			RunOn();
		}
		return;
	}
}

void ANMWrestler::StartStrike(ENMGrapple Kind, ENMDir Dir)
{
	const float Dist = DistanceToOpponent();
	const FNMMoveRow* Strike = FindMove(Kind, ENMButtonSlot::B, Dir == ENMDir::None ? ENMDir::None : ENMDir::Any, Dist);
	UAnimMontage* Anim = Strike ? Strike->AttackerMontage.Get() : nullptr;
	if (!Anim)
	{
		LastAction = TEXT("strike (no slot)");
		return;
	}
	CurMove = *Strike;
	bHitDone = false;
	bGroundStrike = false;
	WalkDir = -1;
	const bool bState23 = Kind == ENMGrapple::StrikeStrong || Kind == ENMGrapple::StrikeCombo;
	SetState(ENMState::Strike, bState23 ? ENMSet::Rerun : ENMSet::Same);
	PlayAnim(Anim, false, 3);
	LastAction = FString::Printf(TEXT("strike: %s"), *Strike->MoveName);
	if (Kind == ENMGrapple::StrikeStrong || Kind == ENMGrapple::StrikeCombo)
	{
		// The strong strike state starts its anim and runs its first hit test in this update; the weak strikes do not.
		RerunHandler();
	}
}


void ANMWrestler::StepStrike()
{
	if (bSlideDive && DiveRow.Slot == 0x10B)
	{
		// The ropes he plays against do not push him off.
		if (AnimAtLastFrame())
		{
			bSlideDive = false;
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
	if (bSlideDive)
	{
		const bool bK1 = CurAnim == DiveRow.ReceiverMontage.Get();
		if (!bK1 && AnimAtLastFrame())
		{
			PlayAnim(DiveRow.ReceiverMontage.Get(), false, 1);
			return;
		}
		if (bK1)
		{
			KnockApronMen(0x400);
		}
		if (bK1 && !bHitDone && Notes.In(ENMWindow::Active))
		{
			FindBodyHit(0x18, [this]()
			{
				if (DiveHitsStanding())
				{
					bHitDone = true;
					NMTally::CountHit(this, HitKeepTarget ? HitKeepTarget.Get() : Opponent.Get(), 0);
					Opponent->ReceiveDiveHit(this, DiveRow);
				}
				return bHitDone;
			});
		}
		if (bK1 && AnimAtLastFrame())
		{
			bSlideDive = false;
			const int32 P = CommitAnimEnd();
			int32 Code = 0;
			if (NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code) && Code >= 1 && Code <= 3)
			{
				Location = Code == 2 ? ENMLocation::Floor : Code == 3 ? ENMLocation::Apron : ENMLocation::Ring;
				PendingHeight = Location;
				bHeightPending = true;
			}
			ApplyPosture(P, false);
		}
		return;
	}
	if (bCornerBoot)
	{
		TurnToward(CornerBootYaw, NM::AngleToDeg(0x155));
	}
	else if (Opponent && !bGroundStrike && !bWeaponSwing && Location != ENMLocation::Apron && CurMove.Grapple != ENMGrapple::Running
		&& !(CurMove.Grapple == ENMGrapple::StrikeCounter && CurMove.Slot == 0xCD))
	// Object swings, the strike at a runner and the running attack never turn the attacker.
	{
		int32 D3 = 0, D4 = -1;
		if (NMNotifies::FindWindow(CurAnim, ENMWindow::Active, D3, D4) && AnimFrame < D3)
		{
			const float MaxStep = (AnimFrame < D3 / 2 ? 0x16 : 0x0B) * 360.f / 4096.f;
			Facing = FRotator::NormalizeAxis(Facing + FMath::Clamp(FMath::FindDeltaAngleDegrees(Facing, YawToOpponent()), -MaxStep, MaxStep));
		}
	}
	if (!bHitDone && Opponent && bGroundStrike)
	{
		// Ground strikes have no limb or distance test, only the target filter: a drop triggered far from the body still lands. They only ever
		// try the striker's own target.
		if (Notes.In(ENMWindow::Active) && SameArea() && Opponent->IsGroundStrikeTarget())
		{
			bHitDone = true;
			NMTally::CountHit(this, Opponent, (bWeaponSwing && WeaponSwingKind == 3) ? 2 : 0);
			if (bWeaponSwing && HeldObject && (WeaponSwingKind == 3 || HeldObject->Wears()))
			{
				WeaponSwingLanded(Opponent);
				if (WeaponSwingKind == 3)
				{
					OnWeaponFoul(Opponent);
				}
			}
			Opponent->ReceiveGroundHit(this, AnimLengthFrames(CurAnim) - AnimFrame, CurMove);
		}
	}
	else if (!bHitDone && Opponent)
	{
		// func_8012069C: one hit, on the first candidate in reach. The candidates stand in slot order with the striker's target swapped to the
		// front, so the target is a priority, not a filter.
		const auto Lands = [this]()
		{
			if (!bWeaponSwing)
			{
				return Notes.In(ENMWindow::Active) && StrikeContact();
			}
			// A clip with a Def Jam Weapon Hit Check state uses Fight for NY's check (the weapon as a line, 60 checks a second); otherwise
			// No Mercy's held object's hit circle inside the Active window.
			FNMWeaponHitNote Sweep;
			static const bool bForceNM = FParse::Param(FCommandLine::Get(), TEXT("NMWeaponCheckNM"));   // -NMWeaponCheckNM: No Mercy's check on every clip
			return !bForceNM && NMNotifies::FindWeaponHit(CurAnim, Sweep) ? WeaponSweepHits(Sweep) : Notes.In(ENMWindow::Active) && WeaponSwingHits();
		};
		ANMWrestler* const Keep = Opponent;
		TArray<ANMWrestler*, TInlineAllocator<NM::MaxBodies>> List;
		for (ANMWrestler* B : Bodies)
		{
			if (IsStrikeCandidate(B))
			{
				List.Add(B);
			}
		}
		if (Bodies.Num() == 0 && IsStrikeCandidate(Keep))
		{
			List.Add(Keep);   // a plain pair keeps no body list
		}
		if (const int32 T = List.Find(Keep); T > 0)
		{
			List.Swap(0, T);
		}
		for (ANMWrestler* B : List)
		{
			Opponent = B;
			if (Lands())
			{
				bHitDone = true;
				B->ReceiveHit(this, CurMove);
				if (B != Keep)
				{
					UE_LOG(LogNMWrestler, Log, TEXT("%s: the strike lands on %s, not on its target %s"), *Row.DisplayName, *B->Row.DisplayName, *Keep->Row.DisplayName);
				}
				break;
			}
		}
		// A strike does not change its striker's target, unless the hit started a pair with the body it found.
		if (!bHitDone || State == ENMState::Strike)
		{
			Opponent = Keep;
		}
	}
	// The upright ladder comes after the wrestlers in the candidate list, so a strike reaches it only when it has landed on nobody.
	if (!bHitDone && !bGroundStrike && StrikeLadder())
	{
		bHitDone = true;
	}
	if (AnimAtLastFrame())
	{
		ApplyPosture(CommitAnimEnd(), false);
	}
}

void ANMWrestler::StepGrappleStart(const FNMPadFrame& Pad, float CameraYawDeg)
{
	if (bTauntLatch && AnimA2() < 1)
	{
		bTauntLatch = false;
	}
	++GrappleStartD0;
	if (!bApronGrab && !bTauntLatch)
	{
		StepWalk(Pad, CameraYawDeg, false);
	}
	if (TryDoubleCatch())
	{
		return;
	}
	if (!bApronGrab && (bStrikeLatch || Pad.WasPressed(ENMButton::B)))
	{
		bStrikeLatch = true;
		if (!Pad.IsHeld(ENMButton::B))
		{
			RouteStrike(Pad, 1);
		}
		else if (HoldB >= Config->HoldFrames)
		{
			if (Pad.IsHeld(ENMButton::A))
			{
				StartStrike(ENMGrapple::StrikeCombo, ENMDir::None);
			}
			else
			{
				RouteStrike(Pad, 2);
			}
		}
		else
		{
			return;
		}
		if (State == ENMState::GrappleStart)
		{
			ToIdle(false);
		}
		return;
	}
	if (Pad.IsHeld(ENMButton::A))
	{
		// A or B held across the last 8 pad-history entries = hold. A button already held when the state starts counts
		// its whole hold.
		++LatchUpdates;
		if (HeldABUpdates >= (LegacyLoop() ? 9 : Config->HoldFrames) && (!LegacyLoop() || LatchUpdates >= Config->GrappleHoldUpdates))
		{
			bStrongGrapple = true;
			SetState(ENMState::GrappleAttempt);
			RerunHandler();
		}
	}
	else
	{
		bStrongGrapple = false;
		SetState(ENMState::GrappleAttempt);
		RerunHandler();
	}
}

bool ANMWrestler::TryConnect() const
{
	// One reach point, my pelvis pushed along my facing by my hand's reach. It hits when within his chest or pelvis
	// radius; no nearest-body or angle test. Joints as posed by the last advance, as every hit test.
	FVector HandA, HandB, MyPelvis, HisChest, HisPelvis;
	float Unused = 0.f, RChest = 0.f, RPelvis = 0.f;
	if (!Opponent || !StrikeJoint(9, HandA, Unused) || !StrikeJoint(17, HandB, Unused) || !StrikeJoint(1, MyPelvis, Unused)
		|| !Opponent->StrikeJoint(3, HisChest, RChest) || !Opponent->StrikeJoint(1, HisPelvis, RPelvis))
	{
		return Opponent && OpponentInReach(Config->GrappleRange, Config->GrappleHalfAngle);
	}
	const float H = 0.5f * FVector2D::Distance(FVector2D(HandA), FVector2D(HandB));
	const float R = FVector2D::Distance(FVector2D(HandA), FVector2D(MyPelvis)) - H;
	const FVector2D P = FVector2D(MyPelvis) + YawDir(Facing) * R;
	const float DChest = FVector2D::Distance(P, FVector2D(HisChest));
	const float DPelvis = FVector2D::Distance(P, FVector2D(HisPelvis));
	static const bool bLogGrab = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
	if (bLogGrab)
	{
		UE_LOG(LogNMWrestler, Log, TEXT("%s reach on %s frame %d: P %.1f ahead, chest %.1f <= %.1f, pelvis %.1f <= %.1f"), *Row.DisplayName,
			*Opponent->Row.DisplayName, AnimFrame, R, DChest, RChest + H, DPelvis, 0.8f * RPelvis + H);
	}
	return DChest <= RChest + H || DPelvis <= 0.8f * RPelvis + H;
}

bool ANMWrestler::GrabsUnder() const
{
	return Location == ENMLocation::Floor && Opponent && (Opponent->Location == ENMLocation::Ring || Opponent->Location == ENMLocation::Table);
}

bool ANMWrestler::GrabTouches() const
{
	// func_80126384 for one body
	if (!Opponent || Opponent->IsOnCage())
	{
		return false;
	}
	if (Opponent->IsOnLadder())
	{
		return Opponent->GetLadderLevel() < 4 && Opponent->GetLadderState() != 0xB5 && Opponent->GetLadderState() != 0xB3 && TryConnect();
	}
	if (GrabsUnder())
	{
		return ReachUnderConnects();
	}
	if (bApronGrab)
	{
		FVector H, F, T;
		float Unused = 0.f;
		return Opponent->Location == ENMLocation::Ring && Opponent->StrikeJoint(1, T, Unused)
			&& ((StrikeJoint(17, H, Unused) && FVector2D::Distance(FVector2D(H), FVector2D(T)) <= 35.f)
				|| (StrikeJoint(18, F, Unused) && FVector2D::Distance(FVector2D(F), FVector2D(T)) <= 35.f));
	}
	if (Location == ENMLocation::Ring ? Opponent->Location == ENMLocation::Floor
		: Location == ENMLocation::Floor ? (Opponent->Location != ENMLocation::Floor && Opponent->Location != ENMLocation::Apron) : Opponent->Location != Location)
	{
		return false;
	}
	return TryConnect();
}

void ANMWrestler::RetargetGrab()
{
	if (Bodies.Num() <= 2 || !Opponent || !Notes.In(ENMWindow::Active))
	{
		return;
	}
	ANMWrestler* Keep = Opponent;
	// Every other present body, the partner left out, the target first: the first body the reach touches decides, and no other body is tried
	// this update.
	TArray<ANMWrestler*, TInlineAllocator<NM::MaxBodies>> List;
	const ANMWrestler* Partner = PartnerBody();
	for (ANMWrestler* B : Bodies)
	{
		if (!B || B == this || B == Partner || !B->bInMatch || B->IsHidden())
		{
			continue;
		}
		const bool bHeld = B->State == ENMState::Grappled && !bApronGrab && !DoubleTeamOff();
		if ((B->F80 & 3) && !bHeld && !B->IsOnLadder())
		{
			continue;
		}
		List.Add(B);
	}
	if (const int32 T = List.Find(Keep); T > 0)
	{
		List.Swap(0, T);
	}
	for (ANMWrestler* B : List)
	{
		Opponent = B;
		if (GrabTouches())
		{
			if (B != Keep)
			{
				UE_LOG(LogNMWrestler, Log, TEXT("%s: the grab finds %s, not its target %s (%s)"), *Row.DisplayName, *B->Row.DisplayName, *Keep->Row.DisplayName,
					(B->CanBeGrabbed(this) || B->State == ENMState::Grappled || B->IsOnLadder()) ? TEXT("taken") : TEXT("refused: no grab this update"));
			}
			return;
		}
	}
	Opponent = Keep;
}

void ANMWrestler::DuckUnderStrike()
{
	// During the duck, my target's strike in its active window, near me, facing away from my heading and to one side
	// of it, ends in the spin instead of idle. The side test is one-sided in the original.
	int32 From = 0;
	if (!Opponent || !NMNotifies::FindEvent(CurAnim, ENMEvent::ReversalPoint, From) || AnimFrame < From)
	{
		return;
	}
	if (Location != Opponent->Location || (Location != ENMLocation::Ring && Location != ENMLocation::Floor))
	{
		return;
	}
	const ENMGrapple G = Opponent->CurMove.Grapple;
	const bool bStriking = Opponent->State == ENMState::Strike && !Opponent->bGroundStrike
		&& (Opponent->bWeaponSwing || G == ENMGrapple::StrikeWeak || G == ENMGrapple::StrikeStrong || G == ENMGrapple::StrikeCombo
			|| G == ENMGrapple::CrouchStrike || G == ENMGrapple::Running);
	int32 First = 0, Last = -1;
	if (!bStriking || !NMNotifies::FindWindow(Opponent->CurAnim, ENMWindow::Active, First, Last) || Opponent->AnimFrame < First || Opponent->AnimFrame > Last)
	{
		return;
	}
	if (FVector2D::Distance(PelvisWorld(), Opponent->PelvisWorld()) >= 120.f)
	{
		return;
	}
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(Opponent->Facing, Facing)) <= NM::AngleToDeg(0x2AA))
	{
		return;
	}
	// The port's yaw is 90 - NM's angle, so NM's wrap(facing - yaw) is the yaw to him minus my facing here.
	const float Side = FMath::FindDeltaAngleDegrees(Facing, YawToOpponent());
	if (Side >= -NM::AngleToDeg(0x5FF) && Side <= -NM::AngleToDeg(0xE4))
	{
		if (!Opponent->bStrikeDucked)
		{
			UE_LOG(LogNMWrestler, Log, TEXT("%s ducks under %s's strike"), *Row.DisplayName, *Opponent->Row.DisplayName);
		}
		Opponent->bStrikeDucked = true;
	}
}

void ANMWrestler::StepGrappleAttempt()
{
	if (bAttemptWhiff)
	{
		if (AnimAtLastFrame())
		{
			bAttemptWhiff = false;
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
	if (StateFrame == 0 && !bCrouchGrab)
	{
		bSpecialAtAttempt = IsSpecial();
		bStickSpecial = false;
		// A runner coming at me in the same area is always a catch, not a normal reach.
		if (!bApronGrab && Opponent && Opponent->IsRunFlag() && SameArea())
		{
			int32 Catch = 0;
			if (Opponent->IsWhipLike())
			{
				Catch = bStrongGrapple ? (Opponent->bStrongWhip ? 0x5C : 0x58) : (Opponent->bStrongWhip ? 0x5A : 0x56);
			}
			else if (!Opponent->HeldObject && FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, Opponent->Facing)) >= NM::AngleToDeg(0x71D))
			{
				Catch = bStrongGrapple ? 0x58 : 0x56;
			}
			// A moveset without a catch makes the normal reach.
			const FNMMoveRow* CatchRow = Catch ? FindMoveBySlot(Catch) : nullptr;
			if (CatchRow && CatchRow->AttackerMontage.Get())
			{
				StartCatch(Catch);
				return;
			}
		}
		if (TryReachUnder())
		{
			return;
		}
		if (bApronGrab)
		{
			PlayAnim(NMAnim(bStrongGrapple ? 0x2E7F : 0x2E7E), false, 3);
			LastAction = TEXT("apron grab attempt");
			return;
		}
		const int32 Strong = bStrongGrapple ? 1 : 0;
		if (IsShootFighter() && NMAnim(0x2E7A + Strong))
		{
			UAnimMontage* Fast = bSpecialAtAttempt ? NMAnim(0x9B48 + Strong) : nullptr;
			PlayAnim(Fast ? Fast : NMAnim(0x2E7A + Strong), false, 3);
			LastAction = FString::Printf(TEXT("%sshoot grab attempt%s"), Strong ? TEXT("") : TEXT("weak "), Fast ? TEXT(" (SPECIAL)") : TEXT(""));
			return;
		}
		UAnimMontage* Fast = bSpecialAtAttempt ? NMAnim(0x2E78 + Strong) : nullptr;
		PlayAnim(Fast ? Fast : BaseAnim(Strong ? "GrappleAttemptStrong" : "GrappleAttemptWeak"), false, 3);
		LastAction = FString::Printf(TEXT("%s grapple attempt%s"), Strong ? TEXT("strong") : TEXT("weak"), Fast ? TEXT(" (SPECIAL)") : TEXT(""));
		return;
	}
	int32 First = 0, Last = -1;
	const bool bHasWindow = NMNotifies::FindWindow(CurAnim, ENMWindow::Active, First, Last);
	if (Opponent && (!bHasWindow || AnimFrame <= Last) && !bApronGrab)
	{
		TurnToward(YawToOpponent(), Config->AttemptTurnRate);
	}
	if (Opponent && Opponent->IsOnCage())
	{
		if (Notes.In(ENMWindow::Active) && TryCagePull())
		{
			return;
		}
	}
	ANMWrestler* const ReachTarget = Opponent;
	RetargetGrab();
	if (Opponent && Opponent->IsOnLadder() && Notes.In(ENMWindow::Active) && GrabTouches())
	{
		// A climber is in reach only below the top two levels; he is pulled off the ladder.
		StartLadderPull();
		return;
	}
	// Ring -> ring / apron; apron -> ring only, within 35 of the target's pelvis.
	bool bReach = false;
	bool bUnderShove = false;
	const bool bHeldTarget = Opponent && Opponent->State == ENMState::Grappled && !bApronGrab && !DoubleTeamOff();
	if (GrabsUnder() && Notes.In(ENMWindow::Active))
	{
		// The reach under the bottom rope uses NM's own target filter, so a rope runner is a valid target. A man in a lock-up fails
		// the area test: no connect.
		if (ReachUnderConnects() && !Opponent->IsTopGrabTarget() && Opponent->State != ENMState::Grappled)
		{
			GrabConnects(Opponent);
			const bool bVictimBack = FMath::Abs(FMath::FindDeltaAngleDegrees(Opponent->Facing, DirYaw(Ground - Opponent->Ground))) > 90.f;
			if (Opponent->State == ENMState::CounterStance)
			{
			}
			else if (!bVictimBack && Opponent->State != ENMState::Grappled && Opponent->StruggleCounter(3))
			{
				bReach = bUnderShove = true;
			}
			else
			{
				StartFloorPair(bVictimBack ? EFloorPair::Trip : EFloorPair::PullOut, FNMFace());
				return;
			}
		}
	}
	else if (Notes.In(ENMWindow::Active) && Opponent && (Opponent->CanBeGrabbed(this) || bHeldTarget))
	{
		if (Location == ENMLocation::Floor && Opponent->Location == ENMLocation::Apron)
		{
			// A floor attacker's normal connect at a man on the apron is the shared move of slot 0x9A.
			const FNMMoveRow* R9A = FindMoveBySlot(0x9A);
			if (!bHeldTarget && R9A && R9A->AttackerMontage.Get() && R9A->ReceiverMontage.Get() && TryConnect())
			{
				FloorPairRow = *R9A;
				CurMove = *R9A;
				StartFloorPair(EFloorPair::ApronFromFloor, FNMFace());
				return;
			}
		}
		else
		{
			bReach = GrabTouches();
		}
	}
	// A reach that took nobody leaves the target as it was: it changes only when a pair starts.
	if (!bReach && ReachTarget && Opponent != ReachTarget)
	{
		Opponent = ReachTarget;
	}
	if (bReach)
	{
		GrabConnects(Opponent);
	}
	if (bReach && bHeldTarget)
	{
		if (TryJoinDoubleTeam(Opponent))
		{
			return;
		}
		bReach = false;
		if (ReachTarget && Opponent != ReachTarget)
		{
			Opponent = ReachTarget;
		}
	}
	// A target on the turnbuckle or in a dive state: no connect unless the attacker is in the ring.
	if (bReach && !bUnderShove && Opponent->IsTopGrabTarget())
	{
		bReach = false;
		if (Location == ENMLocation::Ring)
		{
			StartTopGrab();
			return;
		}
	}
	if (bReach && !bUnderShove && Opponent->State == ENMState::TreeOfWoe)
	{
		if (Opponent->CornerStep == 0 && Location == ENMLocation::Ring && Opponent->Location == ENMLocation::Ring)
		{
			UE_LOG(LogNMWrestler, Log, TEXT("NMGRAB %s's grab pulls %s down from the Tree of Woe"), *Row.DisplayName, *Opponent->Row.DisplayName);
			StartCornerPull(true);
			return;
		}
		bReach = false;
		if (ReachTarget && Opponent != ReachTarget)
		{
			Opponent = ReachTarget;
		}
	}
	if (bReach && !bUnderShove && TryWallMove())
	{
		return;
	}
	// A target that tapped L shoves the grab off like the counter stance (only from the front).
	const bool bStruggleShove = bUnderShove || (bReach && Opponent->State != ENMState::Grappled && !IsBehindOpponent() && SameArea()
		&& Opponent->StruggleCounter(3));
	if (bReach && ((Opponent->State == ENMState::CounterStance && Opponent->StanceTimer <= 4 && SameArea() && !IsBehindOpponent()) || bStruggleShove))
	{
		FNMMoveRow Shove;
		Shove.MoveName = TEXT("counter stance shove");
		Shove.AttackerMontage = ResolveAnim(FName(TEXT("A_2E69")));
		Shove.ReceiverMontage = ResolveAnim(FName(TEXT("A_2E6A")));
		Opponent->StartPairMove(this, Shove, 3, 3, 0.f, false);
		PendingDamage = 0.f;
		bShovePair = Opponent->bShovePair = true;
		Opponent->LastAction = TEXT("counter stance: shoved him off");
		return;
	}
	// An apron attacker's grab on a target in the corner daze not facing the post, or from behind, is the hold through
	// the ropes at once. No lock-up, so he isn't brought round to face the apron.
	if (bReach && bApronGrab)
	{
		const bool bCornerMan = Opponent->State == ENMState::CornerDazed && (Opponent->CornerStep == 2 || Opponent->CornerStep == 3);
		if ((bCornerMan ? !Opponent->bCornerBack : IsBehindOpponent()) && StartApronBackHold())
		{
			return;
		}
	}
	if (bReach && TryTestOfStrength())
	{
		return;
	}
	if (bReach)
	{
		bSimulGrab = Opponent->bSimulGrab = false;
		bSimulDone = Opponent->bSimulDone = false;
		if (SameArea() && !bApronGrab && !IsBehindOpponent() && NMAnim(0x2EA1) && Opponent->NMAnim(0x2EA2)
			&& ((Opponent->State == ENMState::GrappleAttempt && Opponent->AnimFrame < 3)
				|| (Opponent->State != ENMState::Grappled && Opponent->StruggleCounter(4))))
		{
			bSimulGrab = Opponent->bSimulGrab = true;
		}
		// VPW2: a shoot fighter's strong grab is the takedown, not a lock-up; never across the ropes.
		if (IsShootFighter() && bStrongGrapple && !bSimulGrab && !bApronGrab && Opponent->Location == Location
			&& NMAnim(0x317F) && Opponent->NMAnim(0x3180))
		{
			bSimulGrab = Opponent->bSimulGrab = false;
			StartShootTakedown();
			return;
		}
		bApronGrapple = Location == ENMLocation::Ring && Opponent->Location == ENMLocation::Apron;
		bApronAttack = bApronGrab;
		bBackGrapple = IsBehindOpponent();
		LockTargetFacing = DirYaw(Opponent->PelvisWorld() - PelvisWorld());
		UE_LOG(LogNMWrestler, Log, TEXT("NMGRAB %s locks up %s (%s): his state %s, anim %s f%d, 80 0x%X, facing %.0f (+%.0f pending), %s, pelvis gap %.1f"),
			*Row.DisplayName, *Opponent->Row.DisplayName, bBackGrapple ? TEXT("from behind") : TEXT("in front"), *UEnum::GetValueAsString(Opponent->State),
			Opponent->CurAnim ? *Opponent->CurAnim->GetName() : TEXT("-"), Opponent->AnimFrame, Opponent->F80, Opponent->Facing, Opponent->PendingTurn,
			Opponent == ReachTarget ? TEXT("his target") : TEXT("another body in reach"), FVector2D::Distance(PelvisWorld(), Opponent->PelvisWorld()));
		// The victim in the corner daze loop or its recovery, not the impact.
		bCornerGrapple = Opponent->State == ENMState::CornerDazed && (Opponent->CornerStep == 2 || Opponent->CornerStep == 3)
			&& Location == ENMLocation::Ring;
		if (bCornerGrapple)
		{
			Corner = Opponent->Corner;
			bBackGrapple = Opponent->bCornerBack;
			LockTargetFacing = bBackGrapple ? Opponent->Facing : FRotator::NormalizeAxis(Opponent->Facing + 180.f);
		}
		if (bApronGrapple || bApronAttack)
		{
			bBackGrapple = false;
			bCornerGrapple = false;
		}
		bGrappleVictimDummy = false;
		SetState(ENMState::Lockup, ENMSet::Pair);
		Opponent->ReceiveLockup(this, bBackGrapple, LockTargetFacing);
		LastAction = FString::Printf(TEXT("%s %s lock-up"), bStrongGrapple ? TEXT("strong") : TEXT("weak"), bBackGrapple ? TEXT("back") : TEXT("front"));
		return;
	}
	if (Opponent)
	{
		BodyPush(2.f);
	}
	if (AnimAtLastFrame())
	{
		const int32 P = CommitAnimEnd();
		ApplyPosture(P >= 0 ? P : 1, false);
		LastAction = TEXT("grapple whiff");
	}
}

void ANMWrestler::StepLockup()
{
	if (!Opponent)
	{
		ToIdle();
		return;
	}
	if (StateFrame == 0)
	{
		// Both pelvises as posed at the connect, not the victim's current anim: when his slot runs first his new anim's
		// pelvis would put a back grapple too far away.
		const FVector2D MyPelvis = PosedPelvis;
		const FVector2D VictimPelvis = Opponent->PosedPelvis;
		if (!bCornerGrapple && !bApronGrapple && !bApronAttack)
		{
			// Recomputed now; a victim whose slot runs after mine reads it this update.
			LockTargetFacing = DirYaw(VictimPelvis - MyPelvis);
			if (Opponent->RunsAfter(this))
			{
				Opponent->LockTargetFacing = bBackGrapple ? LockTargetFacing : FRotator::NormalizeAxis(LockTargetFacing + 180.f);
			}
		}
		PrevGround += MyPelvis - Ground;
		Ground = MyPelvis;
		if (bApronGrapple || bApronAttack)
		{
			const int32 S = bApronGrapple ? Opponent->TransitSide : TransitSide;
			const FVector2D N = ANMRopes::Outward(S);
			const int32 NFrames = FMath::Max(1, Config->LockupSlideFrames);
			if (bApronGrapple)
			{
				const FVector2D VP = Opponent->PelvisWorld();
				const FVector2D O = VP - N * (FVector2D::DotProduct(VP, N) - NM::Ring().ApronLine);
				SlideStep = (O - N * 76.f - Ground) / float(NFrames);
				LockTargetFacing = DirYaw(N);
				PlayAnim(NMAnim(0x2E91), false, 2);
			}
			else
			{
				SlideStep = FVector2D::ZeroVector;
				LockTargetFacing = Facing;
				PlayAnim(NMAnim(0x2E95), false, 2);
			}
			FacingStep = FMath::FindDeltaAngleDegrees(Facing, LockTargetFacing) / float(NFrames);
		}
		else
		{
		PlayAnim(bSimulGrab ? NMAnim(0x2EA1) : bCornerGrapple ? NMAnim(bBackGrapple ? 0x2E8D : 0x2E89)
			: BaseAnim(bBackGrapple ? "LockupBackAttacker" : "LockupFrontAttacker"), false, 2);
		const float D = bCornerGrapple ? (bBackGrapple ? 30.f : 72.1f) : bBackGrapple ? Config->LockupBackDistance : Config->LockupFrontDistance;
		const FVector2D Target = VictimPelvis + YawDir(LockTargetFacing + 180.f) * D;
		const int32 N = FMath::Max(1, Config->LockupSlideFrames);
		SlideStep = (Target - Ground) / float(N);
		FacingStep = FMath::FindDeltaAngleDegrees(Facing, LockTargetFacing) / float(N);
		}
	}
	if (StateFrame < Config->LockupSlideFrames)
	{
		Ground += SlideStep;
		Vel288 = SlideStep;
		Facing = FRotator::NormalizeAxis(Facing + FacingStep);
	}
	else if (bSimulGrab)
	{
		if (StateFrame == Config->LockupSlideFrames)
		{
			Facing = LockTargetFacing;
		}
		if (!bSimulDone && AnimAtLastFrame() && ShownFrame >= AnimLengthFrames(CurAnim) - 1)
		{
			bSimulDone = true;
			CommitAnimEnd();
			PlayAnim(NMAnim(0x2E86), false, 1);
		}
	}
	else
	{
		Facing = LockTargetFacing;
		HoldTimer = HoldTimerFor(Opponent);
		DirHoldUpdates = 0;
		bDirLatched = false;
		HoldBranch = 0;
		ChangePosCount = 0;
		SetState((bRunCornerForce || bRunApronForce) ? ENMState::GrappleDecode : ENMState::GrappleHold, ENMSet::Same);
	}
}

void ANMWrestler::HoldShuffle(int32 Branch)
{
	static const TCHAR* const Att[4] = { TEXT("LockupFrontAttacker"), TEXT("HoldTurnFrontAttacker"), TEXT("HoldPushFrontAttacker"), TEXT("HoldPullFrontAttacker") };
	static const TCHAR* const Vic[4] = { TEXT("LockupFrontVictim"), TEXT("HoldTurnFrontVictim"), TEXT("HoldPushFrontVictim"), TEXT("HoldPullFrontVictim") };
	if (bBackGrapple || !Opponent || Branch == HoldBranch || !BaseAnim(Att[1]))
	{
		return;
	}
	UAnimMontage* A = BaseAnim(Att[Branch]);
	UAnimMontage* V = BaseAnim(Vic[Branch]);
	if (!A || !V)
	{
		return;
	}
	HoldBranch = Branch;
	PlayAnim(A, true, 6);
	Opponent->PlayAnim(V, true, 6);
}

void ANMWrestler::StepGrappleHold(const FNMPadFrame& Pad, float CameraYawDeg)
{
	if (!Opponent || (Opponent->State != ENMState::Grappled && Opponent->State != ENMState::ChangePosition))
	{
		ToIdle();
		return;
	}
	// A D-pad direction held 7 updates latches for the rest of the hold. Latched on a plain standing hold, the attacker
	// orbits toward the D-pad or the pair steps forward / back, then the attacker is re-seated off the victim at the hold's angle.
	// The direction is one of 8 fixed world angles, never the analog angle.
	FVector2D In = StickToWorld(Pad.Stick, CameraYawDeg);
	const bool bDir = In.Size() >= Config->StickThreshold;
	if (bDir)
	{
		In = YawDir(45.f * FMath::RoundToFloat(DirYaw(In) / 45.f));
	}
	DirHoldUpdates = bDir ? DirHoldUpdates + 1 : 0;
	if (DirHoldUpdates >= Config->TurnHoldUpdates)
	{
		bDirLatched = true;
	}
	// A corner hold latches the direction but does not move.
	if (bDirLatched && HoldDraggable())
	{
		FVector2D Walk = FVector2D::ZeroVector;
		int32 Branch = 0;
		if (bDir)
		{
			const float D = FMath::FindDeltaAngleDegrees(Facing, DirYaw(In));
			const float A = FMath::Abs(D);
			if (A >= NM::AngleToDeg(0xE4) && A <= NM::AngleToDeg(0x71C))
			{
				// 0x2D every update, not scaled.
				const float Step = -FMath::Sign(D) * NM::AngleToDeg(0x2D);
				Opponent->Facing = FRotator::NormalizeAxis(Opponent->Facing + Step);
				Facing = FRotator::NormalizeAxis(Facing + Step);
				Branch = 1;
			}
			else
			{
				Walk = YawDir(Facing) * (A < 90.f ? 2.f : -2.f);
				Branch = A < 90.f ? 2 : 3;
			}
		}
		HoldShuffle(Branch);
		Ground = Opponent->Ground + YawDir(Facing + 180.f) * (bBackGrapple ? Config->LockupBackDistance : Config->LockupFrontDistance);
		Ground += Walk;
		Opponent->Ground += Walk;
	}
	else if (bDirLatched && (bApronGrapple || bApronAttack) && bDir)
	{
		// Across the ropes, latched: the D-pad moves both men along the rope only.
		const int32 S = bApronGrapple ? Opponent->TransitSide : TransitSide;
		const FVector2D Along = ANMRopes::AlongAxis(S);
		const float D = FVector2D::DotProduct(In, Along);
		if (FMath::Abs(D) > 0.3f)
		{
			const FVector2D Step = Along * (D > 0.f ? 2.f : -2.f);
			Ground += Step;
			Opponent->Ground += Step;
		}
		ANMWrestler* ApronMan = bApronGrapple ? Opponent.Get() : this;
		ANMWrestler* RingMan = ApronMan == this ? Opponent.Get() : this;
		const FVector2D Before = ApronMan->Ground;
		const FVector2D AN = ANMRopes::Outward(S), AA = ANMRopes::AlongAxis(S);
		const float Al = FMath::Clamp(float(FVector2D::DotProduct(ApronMan->Ground, AA)), -NM::Ring().ApronAlongMax, NM::Ring().ApronAlongMax);
		ApronMan->Ground = AN * float(FVector2D::DotProduct(ApronMan->Ground, AN)) + AA * Al;
		RingMan->Ground += ApronMan->Ground - Before;
	}
	// R alone in the press buffer ends the hold before the decrement, so the break is in this same update.
	if ((Buffered & MaskABLR) == int32(ENMButton::R))
	{
		HoldTimer = 0;
	}
	if (const ANMReferee* Over = Referee(); Over && Over->IsMatchOver())
	{
		HoldTimer = 0;
	}
	if (--HoldTimer < 0)
	{
		// The break anim starts in this update; the victim sees it this update when his slot runs after mine.
		SetState(ENMState::GrappleBreak, ENMSet::Same);
		RerunHandler();
		Opponent->ReceiveBreak();
		if (Opponent->RunsAfter(this))
		{
			Opponent->bRunHandlerNow = true;
		}
		LastAction = TEXT("grapple broken");
		return;
	}
	// The analog stick with SPECIAL ready at the attempt goes to the decode; else a press edge of A, B, L, C-up, C-down or C-right.
	// The stick is not one of them.
	if (AnalogDeflected(Pad) && bSpecialAtAttempt)
	{
		bStickSpecial = true;
		SetState(ENMState::GrappleDecode, ENMSet::Same);
	}
	else if (Pad.Pressed & (MaskHoldCommand & ~int32(ENMButton::Taunt)))
	{
		SetState(ENMState::GrappleDecode, ENMSet::Same);
	}
}

/**
 * A Def Jam move's own reversal as a row: the clips are that game's and are the whole of it, nothing chained or held. The record
 * is the No Mercy reversal's it plays in place of, where the reverser's moveset has one.
 */
static FNMMoveRow NMReversalVariantRow(const FNMMoveRow* Record, const FNMMoveRow& Reversed, const FNMReversalVariant& Variant)
{
	FNMMoveRow Own = Record ? *Record : Reversed;
	Own.MoveName = Reversed.MoveName + TEXT(" (reversal)");
	Own.AttackerMontage = Variant.AttackerMontage;
	Own.ReceiverMontage = Variant.ReceiverMontage;
	Own.ReversalAttackerMontage = Own.ReversalReceiverMontage = nullptr;
	Own.ReversalBlockAttackerMontage = Own.ReversalBlockReceiverMontage = nullptr;
	Own.ReversalVariants.Reset();
	Own.bReversible = false;
	Own.bEndFromData = true;
	Own.Continuation = 0;
	Own.NextSlot = 0;
	Own.RecordFlags &= ~0x1E00;
	if (!Record)
	{
		Own.Damage = 8.f;
	}
	return Own;
}

void ANMWrestler::StepGrappleDecode(const FNMPadFrame& Pad, float CameraYawDeg)
{
	const bool bRunApron = bRunApronForce;
	const int32 Cmd = (bRunCornerForce || bRunApron) ? int32(ENMButton::A) : Buffered;
	bRunCornerForce = bRunApronForce = false;
	const bool bAPress = (Cmd & int32(ENMButton::A)) != 0;
	const bool bABPress = bAPress && (Cmd & int32(ENMButton::B));
	// SPECIAL: the stick with a strong grapple plays my own special; A + B with SPECIAL ready steals the opponent's (never reversed).
	// In a tag match A + B + L + R loads the partner's.
	const int32 ABLR = int32(ENMButton::A) | int32(ENMButton::B) | int32(ENMButton::L) | int32(ENMButton::R);
	const bool bABLRPress = (Cmd & ABLR) == ABLR;
	auto TrySpecial = [this, bABPress, bABLRPress](int32 SpecialSlot) -> bool
	{
		const bool bStick = bStickSpecial && bStrongGrapple;
		const bool bPartnerFinisher = !bStick && bSpecialAtAttempt && bStrongGrapple && bABLRPress && TagPartner && IsTagKind();
		const bool bSteal = !bStick && !bPartnerFinisher && bSpecialAtAttempt && bStrongGrapple && bABPress;
		if (!bStick && !bSteal && !bPartnerFinisher)
		{
			return false;
		}
		const ANMWrestler* MoveOwner = bStick ? this : bPartnerFinisher ? TagPartner.Get() : Opponent.Get();
		const FNMMoveRow* Special = MoveOwner->FindMoveBySlot(SpecialSlot);
		if (!Special)
		{
			return false;
		}
		CurMove = *Special;
		CurMove.bReversible = false;
		PairAnim = Special->AttackerMontage;
		PairBlend = -1;
		bInExit = false;
		bCounterMove = false;
		bPreMove = false;
		SetState(ENMState::MoveAttacker, ENMSet::Next);
		Opponent->ReceiveMove(this, *Special, NextUpdate(Opponent), false);
		LastAction = FString::Printf(TEXT("SPECIAL: %s%s"), *Special->MoveName, MoveOwner == TagPartner ? TEXT(" (his partner's)") : MoveOwner != this ? TEXT(" (stolen)") : TEXT(""));
		return true;
	};
	if ((bApronGrapple || bApronAttack) && bStickSpecial && !bRunApron && TrySpecial(bApronGrapple ? 0x93 : 0x97))
	{
		return;
	}
	if ((bApronGrapple || bApronAttack) && (Cmd & (int32(ENMButton::A) | int32(ENMButton::B))))
	{
		const int32 S = bRunApron ? 0x91 : bApronGrapple ? (bStrongGrapple ? 0x92 : 0x91) : (bStrongGrapple ? 0x96 : 0x95);
		const FNMMoveRow* Picked = FindMoveBySlot(S);
		if (Picked && (Picked->RecordFlags & 1) && Opponent->bReversalArmed)
		{
			const FNMMoveRow* Rev = Opponent->FindMoveBySlot(bApronGrapple ? 0x94 : 0x98);
			if (const FNMReversalVariant* Variant = Picked->PickReversalVariant())
			{
				StartImmediateCounter(Opponent, NMReversalVariantRow(Rev, *Picked, *Variant), TEXT("reversed!"));
				return;
			}
			if (Rev)
			{
				StartImmediateCounter(Opponent, *Rev, TEXT("reversed!"));
				return;
			}
		}
		if (const FNMMoveRow* Move = Picked)
		{
			CurMove = *Move;
			PairAnim = Move->AttackerMontage;
			PairBlend = -1;
			bInExit = false;
			bCounterMove = false;
			SetState(ENMState::MoveAttacker, ENMSet::Next);
			Opponent->ReceiveMove(this, *Move, NextUpdate(Opponent), false);
			return;
		}
	}
	if ((bApronGrapple || bApronAttack) && (Cmd & int32(ENMButton::CDown)))
	{
		StartPostRam(DPadBits(Pad, CameraYawDeg));
		return;
	}
	if (bApronGrapple || bApronAttack)
	{
		SetState(ENMState::GrappleHold, ENMSet::Same);
		return;
	}
	auto CornerPreMove = [this]()
	{
		bPreMove = (CurMove.RecordFlags & 0x100000) != 0;
		if (bPreMove)
		{
			const int32 Pre = bBackGrapple ? 0x2F45 : 0x2F43;
			PairAnim = ResolveAnim(FName(*FString::Printf(TEXT("A_%04X"), Pre)));
			PairBlend = 1;
			Opponent->PairAnim = ResolveAnim(FName(*FString::Printf(TEXT("A_%04X"), Pre + 1)));
			Opponent->PairBlend = 1;
			Opponent->PendingDamage = 0.f;
		}
	};
	if (bCornerGrapple && TrySpecial(bBackGrapple ? 0x8A : 0x80))
	{
		CornerPreMove();
		return;
	}
	if (bCornerGrapple && (Cmd & (int32(ENMButton::A) | int32(ENMButton::B))) && !(!bBackGrapple && (Cmd & int32(ENMButton::L))))
	{
		const int32 FirstSlot = bBackGrapple ? 0x82 : 0x6C;
		const int32 Step = bBackGrapple ? 2 : 5;
		const int32 Index = (bStrongGrapple ? 2 : 0) + (bAPress ? 0 : 1);
		if (const FNMMoveRow* Move = FindMoveBySlot(FirstSlot + Step * Index))
		{
			CurMove = *Move;
			PairAnim = Move->AttackerMontage;
			PairBlend = -1;
			bInExit = false;
			bCounterMove = false;
			SetState(ENMState::MoveAttacker, ENMSet::Next);
			Opponent->ReceiveMove(this, *Move, NextUpdate(Opponent), false);
			CornerPreMove();
			return;
		}
	}
	if (bCornerGrapple && !bBackGrapple && (Cmd & int32(ENMButton::L)))
	{
		const bool bSwap = Opponent->bReversalArmed;
		Opponent->bReversalArmed = false;
		CurMove = FNMMoveRow();
		CurMove.MoveName = bSwap ? TEXT("Tree of Woe (reversed)") : TEXT("Tree of Woe");
		PairAnim = ResolveAnim(FName(bSwap ? TEXT("A_2F33") : TEXT("A_2F2A")));
		PairBlend = 3;
		bInExit = false;
		bCounterMove = false;
		bPreMove = false;
		SetState(ENMState::MoveAttacker, ENMSet::Next);
		Opponent->ReceiveMove(this, CurMove, NextUpdate(Opponent), false);
		Opponent->PairAnim = ResolveAnim(FName(bSwap ? TEXT("A_2F32") : TEXT("A_2F2B")));
		Opponent->PairBlend = 3;
		Opponent->PendingDamage = 0.f;
		Opponent->Corner = Corner;
		return;
	}
	if ((Cmd & int32(ENMButton::CDown)) && !bBackGrapple)
	{
		// Def Jam: Fight for NY: the throw button toward a hotspot wall in reach is its hotspot attack, not the throw.
		if (!bCornerGrapple && TryHotspotAttack(Pad, CameraYawDeg))
		{
			return;
		}
		bCageWhip = false;
		// A door behind or beside me within reach: the whip backstage, not the Irish whip.
		if (!bCornerGrapple && TryBackstagePair(Pad, CameraYawDeg))
		{
			return;
		}
		StartWhip(Pad, CameraYawDeg);
		return;
	}
	if ((Cmd & int32(ENMButton::CRight)) && !bBackGrapple && !bCornerGrapple && IsCageMatch())
	{
		bCageWhip = true;
		StartWhip(Pad, CameraYawDeg);
		return;
	}
	if ((Cmd & int32(ENMButton::CUp)) && !bBackGrapple && !bCornerGrapple && TryToss(Pad, CameraYawDeg))
	{
		return;
	}
	if (!bCornerGrapple && TrySpecial(bBackGrapple ? 0x51 : 0x46))
	{
		return;
	}
	if ((Cmd & int32(ENMButton::L)) && ChangePosCount < 2 && !bCornerGrapple)
	{
		++ChangePosCount;
		SetState(ENMState::ChangePosition, ENMSet::Same);
		Opponent->ReceiveChangePosition();
		LastAction = TEXT("change position");
		return;
	}
	if ((Cmd & int32(ENMButton::B)) && !(Cmd & int32(ENMButton::A)) && CanStartCombo())
	{
		StartCombo();
		return;
	}
	if (!bCornerGrapple && (Cmd & (int32(ENMButton::A) | int32(ENMButton::B))))
	{
		const ENMButtonSlot Button = (Cmd & int32(ENMButton::A)) ? ENMButtonSlot::A : ENMButtonSlot::B;
		const ENMDir Pressed = PadDir(Pad);
		const bool bStrongBank = bStrongGrapple || IsShootFighter();
		const ENMGrapple Type = bBackGrapple ? (bStrongBank ? ENMGrapple::BackStrong : ENMGrapple::Back)
			: (bStrongBank ? ENMGrapple::Strong : ENMGrapple::Weak);
		const ENMDir Dir = bBackGrapple ? (Pressed == ENMDir::None ? ENMDir::None : ENMDir::Any) : Pressed;
		const FNMMoveRow* Picked = (IsShootFighter() && bBackGrapple && FindMoveBySlot(0x49)) ? FindMoveBySlot(0x49) : FindMove(Type, Button, Dir);
		FNMMoveRow Failed;
		const bool bFailedLift = Picked && FailedLift(*Picked, bBackGrapple, Failed);
		if (bFailedLift)
		{
			Picked = &Failed;
		}
		if (bBackGrapple && Picked && Picked->bReversible && Opponent->bReversalArmed)
		{
			const FNMMoveRow* Esc = Opponent->Row.WeightClass == ENMWeightClass::Heavy && Opponent->FindMoveBySlot(0xA2) ? Opponent->FindMoveBySlot(0xA2)
				: Opponent->FindMove(ENMGrapple::Escape, bStrongGrapple ? ENMButtonSlot::B : ENMButtonSlot::A, ENMDir::None);
			if (const FNMReversalVariant* Variant = Picked->PickReversalVariant())
			{
				StartImmediateCounter(Opponent, NMReversalVariantRow(Esc, *Picked, *Variant), TEXT("reversed!"));
				return;
			}
			if (Esc)
			{
				StartImmediateCounter(Opponent, *Esc, TEXT("escaped!"));
				return;
			}
		}
		if (const FNMMoveRow* Move = Picked)
		{
			// The attacker starts next update; the victim in the same update if his slot comes after the attacker's, else one update later.
			CurMove = *Move;
			PairAnim = Move->AttackerMontage;
			PairBlend = -1;
			bInExit = false;
			bCounterMove = false;
			SetState(ENMState::MoveAttacker, ENMSet::Next);
			Opponent->ReceiveMove(this, *Move, NextUpdate(Opponent), false);
			if ((Move->RecordFlags & 0x800) && Move->Continuation == 1 && Location == ENMLocation::Ring)
			{
				BeginCarry();
			}
			return;
		}
	}
	if (bBackGrapple && (Cmd & (int32(ENMButton::CUp) | int32(ENMButton::CDown)))
		&& StartBackPair((Cmd & int32(ENMButton::CUp)) != 0))
	{
		return;
	}
	SetState(ENMState::GrappleHold, ENMSet::Same);
	LastAction = TEXT("no move in that slot");
}

void ANMWrestler::StepGrappleBreak()
{
	if (StateFrame == 0)
	{
		const bool bBack = bBackGrapple;
		int32 Id = 0;
		if (bCornerGrapple) Id = (bBack ? 0x2E8F : 0x2E8B) + (bGrappleVictimDummy ? 1 : 0);
		else if (bApronGrapple) Id = 0x2E93 + (bGrappleVictimDummy ? 1 : 0);
		else if (bApronAttack) Id = 0x2E97 + (bGrappleVictimDummy ? 1 : 0);
		if (Id && NMAnim(Id))
		{
			PlayAnim(NMAnim(Id), false, 1);
			return;
		}
		const FName Field = bGrappleVictimDummy ? (bBack ? "BreakBackVictim" : "BreakFrontVictim")
			: (bBack ? "BreakBackAttacker" : "BreakFrontAttacker");
		PlayAnim(BaseAnim(Field), false, 1);
		bBreakFlinch = false;
		return;
	}
	if (bGrappleVictimDummy)
	{
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
	if (bBreakFlinch)
	{
		if (AnimAtLastFrame())
		{
			bBreakFlinch = false;
			ApplyPosture(CommitAnimEnd(), true);
		}
		return;
	}
	// Waits one update after the last frame, commits the facing; the ring attacker of a rope / apron grapple flinches.
	if (AnimA2() < 1)
	{
		const int32 P = CommitAnimEnd();
		if (bApronGrapple && NMAnim(0x30F3))
		{
			bBreakFlinch = true;
			PlayAnim(NMAnim(0x30F3), false, 3);
			return;
		}
		ApplyPosture(P, true);
	}
}

void ANMWrestler::StepChangePosition()
{
	if (StateFrame == 0)
	{
		const FName Field = bGrappleVictimDummy ? (bBackGrapple ? "ChangePosBackVictim" : "ChangePosFrontVictim")
			: (bBackGrapple ? "ChangePosBackAttacker" : "ChangePosFrontAttacker");
		PlayAnim(BaseAnim(Field), false, bGrappleVictimDummy ? 3 : 2);
		return;
	}
	// Each side ends its own anim, commits its facing and plays the new lock-up loop, pelvis anchored: nobody is moved. The direction
	// latch stays; the victim gets a new reversal try.
	if (!Opponent || AnimA2() >= 1)
	{
		return;
	}
	CommitAnimEnd();
	bBackGrapple = !bBackGrapple;
	PlayAnim((bGrappleVictimDummy ? Opponent.Get() : this)->BaseAnim(bBackGrapple ? (bGrappleVictimDummy ? "LockupBackVictim" : "LockupBackAttacker")
		: (bGrappleVictimDummy ? "LockupFrontVictim" : "LockupFrontAttacker")), true, 1);
	if (bGrappleVictimDummy)
	{
		bReversalTried = bReversalArmed = false;
		SetState(ENMState::Grappled, ENMSet::Same);
		StateFrame = 100;
		return;
	}
	HoldTimer = HoldTimerFor(Opponent);
	SetState(ENMState::GrappleHold, ENMSet::Same);
	StateFrame = 100;
}

int32 ANMWrestler::HoldTimerFor(const ANMWrestler* Victim) const
{
	if (Victim && Victim->IsSpecial())
	{
		return 90;
	}
	return bStrongGrapple ? Config->HoldTimerStrong : Config->HoldTimerWeak;
}

bool ANMWrestler::FailedLift(const FNMMoveRow& Picked, bool bBehind, FNMMoveRow& Out) const
{
	// func_8012888C: the picked move's record says whether it can lift a heavyweight
	if (!Opponent || Opponent->Row.WeightClass != ENMWeightClass::Heavy || (Picked.RecordFlags & 0x2000))
	{
		return false;
	}
	const FNMMoveRow* Lift = FindMoveBySlot(bBehind ? 0xA1 : 0x9F);
	if (!Lift || !Lift->AttackerMontage.Get() || !Lift->ReceiverMontage.Get())
	{
		return false;
	}
	Out = *Lift;
	if (!bBehind)
	{
		if (const FNMMoveRow* Escape = FindMoveBySlot(0xA0))
		{
			Out.CounterSlot = 0xA0;
			Out.ReversalAttackerMontage = Escape->AttackerMontage;
			Out.ReversalReceiverMontage = Escape->ReceiverMontage;
		}
	}
	UE_LOG(LogNMWrestler, Log, TEXT("%s cannot lift %s with %s (slot 0x%03X): slot 0x%03X"), *Row.DisplayName, *Opponent->Row.DisplayName, *Picked.MoveName,
		Picked.Slot, Out.Slot);
	return true;
}

bool ANMWrestler::TryContinueBackHold()
{
	// A move whose anim ends in a back hold (posture 6) with no continuation leaves the reverser holding the opponent
	// from behind. Counters that chain into another move do not.
	ANMWrestler* V = Opponent;
	if (!V || bInExit || bPreMove || CurMove.NextSlot > 0)
	{
		return false;
	}
	int32 Posture = -1;
	if (!NMNotifies::FindEvent(CurAnim, ENMEvent::Posture, Posture) || Posture != 6)
	{
		return false;
	}
	UAnimMontage* AttLock = BaseAnim("LockupBackAttacker");
	UAnimMontage* VicLock = V->BaseAnim("LockupBackVictim");
	if (!AttLock || !VicLock)
	{
		return false;
	}
	// The victim's own end would apply the move damage; this continuation pre-empts it, so it is applied here, with no knock-out roll.
	if (V->PendingDamage > 0.f)
	{
		V->ApplyHit(this, V->CurMove, false);
		V->PendingDamage = 0.f;
	}
	const bool bStrong = V->bStrongGrapple;
	CommitAnimEnd();
	V->CommitAnimEnd();
	bBackGrapple = true;
	bStrongGrapple = bStrong;
	bCornerGrapple = bApronGrapple = bApronAttack = false;
	bSimulGrab = bSimulDone = false;
	bSpecialAtAttempt = bStickSpecial = false;
	bGrappleVictimDummy = false;
	bCounterMove = bInExit = bPreMove = false;
	HoldTimer = bStrong ? Config->HoldTimerStrong : Config->HoldTimerWeak;
	DirHoldUpdates = 0;
	bDirLatched = false;
	ChangePosCount = 0;
	PlayAnim(AttLock, true, 1);
	SetState(ENMState::GrappleHold, ENMSet::Next);
	StateFrame = 100;
	LockTargetFacing = Facing;
	V->bBackGrapple = true;
	V->bStrongGrapple = false;
	V->bCornerGrapple = V->bApronGrapple = V->bApronAttack = false;
	V->bSimulGrab = V->bSimulDone = false;
	V->bGrappleVictimDummy = true;
	V->bCounterMove = V->bInExit = V->bCounterPending = false;
	V->bReversalTried = V->bReversalArmed = false;
	V->PlayAnim(VicLock, true, 1);
	V->SetState(ENMState::Grappled, ENMSet::Next);
	V->StateFrame = 100;
	V->LockTargetFacing = V->Facing;
	LastAction = TEXT("into a back grapple");
	V->LastAction = TEXT("held from behind");
	UE_LOG(LogNMWrestler, Log, TEXT("%s: %s ends in posture 6 -> back grapple on %s (timer %d)"), *Row.DisplayName,
		*CurAnim->GetName(), *V->GetDisplayName(), HoldTimer);
	return true;
}

void ANMWrestler::StepMoveAttacker()
{
	if (Location == ENMLocation::Table && Notes.Events.ContainsByPredicate([](const TPair<ENMEvent, int32>& E) { return E.Key == ENMEvent::Contact; }))
	{
		TryBreakTable();
	}
	if (StateFrame == 0)
	{
		if (bSnapBaseOnStart)
		{
			bSnapBaseOnStart = false;
			const FVector2D MyPelvis = PosedPelvis;
			PrevGround += MyPelvis - Ground;
			Ground = MyPelvis;
		}
		if (bWallMove && bSeatOnStart)
		{
			bSeatOnStart = false;
			Ground = PrevGround = SeatGround;
			Facing = PrevFacing = SeatFacing;
		}
		PlayAnim(PairAnim.Get(), false, PairBlend >= 0 ? PairBlend : ((bBackGrapple || bCornerGrapple) ? 1 : 3));
		if (bCarryPart1)
		{
			CarryTurnStep = FMath::FindDeltaAngleDegrees(Facing, CarryYaw) / float(FMath::Max(1, AnimA2()));
		}
		if (bTopGrab)
		{
			BeginTopGrabAttacker();
			NMTally::CountHit(this, Opponent, 0);
		}
		if (!bCounterMove && !bInExit)
		{
			LastAction = CurMove.MoveName;
			UE_LOG(LogNMWrestler, Log, TEXT("%s: %s (slot 0x%03X, %s / %s)"), *Row.DisplayName, *CurMove.MoveName, CurMove.Slot,
				*GetNameSafe(CurMove.AttackerMontage), *GetNameSafe(CurMove.ReceiverMontage));
			OnMoveStarted.Broadcast(this, CurMove);
		}
		return;
	}
	if (bCarryPart1)
	{
		StepCarryTurn();
	}
	if (bTopGrab)
	{
		StepPairSlide();
	}
	// Front reversal: at the attacker anim's reversal frame an armed victim turns the move around. A move from the top plays its climb
	// pair first; the reversal waits for the move's own reversal frame, never the climb's.
	const bool bReversalFrame = !bPreMove
		&& Notes.Events.ContainsByPredicate([](const TPair<ENMEvent, int32>& E) { return E.Key == ENMEvent::ReversalPoint; });
	if (bReversalFrame && !bTopGrab && !bCounterMove && CurMove.bReversible && Opponent && Opponent->bReversalArmed
		&& Opponent->State == ENMState::MoveVictim && CurMove.ReversalAttackerMontage != nullptr
		&& CurMove.ReversalBlockAttackerMontage && CurMove.ReversalBlockReceiverMontage && FMath::FRand() < CurMove.ReversalBlockChance)
	{
		Opponent->bReversalArmed = false;
		FNMMoveRow Block = CurMove;
		Block.MoveName = CurMove.MoveName + TEXT(" (reversal held off)");
		Block.AttackerMontage = CurMove.ReversalBlockAttackerMontage;
		Block.ReceiverMontage = CurMove.ReversalBlockReceiverMontage;
		Block.ReversalAttackerMontage = Block.ReversalReceiverMontage = nullptr;
		Block.ReversalBlockAttackerMontage = Block.ReversalBlockReceiverMontage = nullptr;
		Block.ReversalVariants.Reset();
		Block.bReversible = false;
		Block.Damage = 0.f;
		Block.ComboDamage = 0.f;
		Block.SpiritAttacker = Block.SpiritVictim = 0.f;
		Block.PartDamage.Reset();
		Block.Continuation = 0;
		Block.RecordFlags &= ~0x1E00;
		Block.NextSlot = CurMove.Slot;
		CurMove = Block;
		PairAnim = Block.AttackerMontage;
		PairBlend = 1;
		PlayAnim(PairAnim.Get(), false, 1);
		Opponent->CurMove = Block;
		Opponent->PairAnim = Block.ReceiverMontage;
		Opponent->PairBlend = 1;
		Opponent->PendingDamage = 0.f;
		if (Opponent->bVictimAnimStarted)
		{
			Opponent->PlayAnim(Block.ReceiverMontage.Get(), false, 1);
		}
		LastAction = TEXT("held the reversal off");
		Opponent->LastAction = TEXT("reversal held off");
		UE_LOG(LogNMWrestler, Log, TEXT("%s holds off the reversal of %s (%s / %s), then slot 0x%03X"), *Row.DisplayName, *Block.MoveName,
			*GetNameSafe(Block.AttackerMontage), *GetNameSafe(Block.ReceiverMontage), Block.NextSlot);
		return;
	}
	if (bReversalFrame && !bTopGrab && !bCounterMove && CurMove.bReversible && Opponent && Opponent->bReversalArmed
		&& Opponent->State == ENMState::MoveVictim && CurMove.ReversalAttackerMontage != nullptr)
	{
		Opponent->bReversalArmed = false;
		const FNMReversalVariant* Variant = CurMove.PickReversalVariant();
		// The counter's k1 now, pelvis anchored, nobody placed. The victim sees it in his own handler: the same update when
		// his slot runs after mine, else the next.
		bCounterMove = true;
		// The counter's whole record is the reverser's: its damage hits me at its end, and its continuation is read, not my move's.
		FNMMoveRow Counter = CurMove;
		const FNMMoveRow* CounterRec = CurMove.CounterSlot > 0 ? FindMoveBySlot(CurMove.CounterSlot) : nullptr;
		if (CounterRec)
		{
			Counter = *CounterRec;
			Counter.CounterName = Counter.MoveName;
			Counter.ReversalAttackerMontage = Counter.AttackerMontage;
			Counter.ReversalReceiverMontage = Counter.ReceiverMontage;
			Counter.bReversible = false;
			PendingDamage = Counter.Damage;
		}
		else
		{
			Counter.Continuation = 0;
			Counter.NextSlot = 0;
			PendingDamage = 15.f;
		}
		if (Variant)
		{
			Counter.ReversalAttackerMontage = Variant->AttackerMontage;
			Counter.ReversalReceiverMontage = Variant->ReceiverMontage;
		}
		Counter.ReversalVariants.Reset();
		CurMove = Counter;
		Opponent->CurMove = Counter;
		PairAnim = CurMove.ReversalReceiverMontage;
		PairBlend = 1;
		SetState(ENMState::MoveVictim, ENMSet::Same);
		bVictimAnimStarted = true;
		bVictimLastSeen = false;
		bPastContact = false;
		PlayAnim(PairAnim.Get(), false, 1);
		Opponent->bCounterPending = true;
		LastAction = TEXT("reversed");
		return;
	}
	StepMoveFX();
	if (bPreMove && Opponent && AnimLengthFrames(CurAnim) - AnimFrame <= 2)
	{
		bPreMove = false;
		PairAnim = CurMove.AttackerMontage;
		PairBlend = 1;
		SetState(ENMState::MoveAttacker, ENMSet::Next);
		Opponent->ReceiveMove(this, CurMove, CurrentUpdate + 1, false);
		Opponent->PairBlend = 1;
		return;
	}
	if (AnimAtLastFrame() && Opponent && (Opponent->State == ENMState::MoveVictim) && TryContinueBackHold())
	{
		return;
	}
	if (AnimAtLastFrame() && CurMove.Continuation && !bInExit && Opponent && Opponent->State == ENMState::MoveVictim)
	{
		bCounterMove = false;
		Opponent->bCounterMove = false;
		if (!bCarryPart1)
		{
			NMTally::CountHit(this, Opponent, 0);
		}
		StartHoldPart();
		return;
	}
	if (AnimAtLastFrame() && CurMove.NextSlot > 0 && !bInExit && Opponent && Opponent->State == ENMState::MoveVictim)
	{
		int32 S = CurMove.NextSlot;
		const bool bExact = bExactChain;
		bExactChain = false;
		if (bExact)
		{
		}
		else if (S >= 0x49 && S <= 0x4C)
		{
			S = 0x49 + FMath::RandRange(0, 3);
		}
		else if (S >= 0x4D && S <= 0x50)
		{
			S = 0x4D + FMath::RandRange(0, 3);
		}
		else if (S == 0xB7 || S == 0xB8)
		{
			S = 0xB7 + FMath::RandRange(0, 1);
		}
		if (const FNMMoveRow* Next = FindMoveBySlot(S))
		{
			if (Opponent->PendingDamage > 0.f)
			{
				Opponent->ApplyHit(this, Opponent->CurMove, false);
				Opponent->PendingDamage = 0.f;
			}
			if (S == 0xBA || S == 0xBC || S == 0xBE || (S >= 0xC0 && S <= 0xC6 && !(S & 1)))
			{
				// Only my facing is committed; the strike of this slot plays by itself and runs its hit test in this update.
				// The partner plays out his anim alone.
				CommitAnimEnd();
				bReversalTried = bReversalArmed = Opponent->bReversalTried = Opponent->bReversalArmed = false;
				bCounterMove = false;
				bInExit = false;
				bLeaderClear = true;
				CurMove = *Next;
				bHitDone = false;
				bGroundStrike = false;
				WalkDir = -1;
				RunVel = FVector2D::ZeroVector;
				SetState(ENMState::Strike, ENMSet::Rerun);
				PlayAnim(Next->AttackerMontage.Get(), false, S >= 0xC0 ? 1 : 3);
				RerunHandler();
				LastAction = FString::Printf(TEXT("strike: %s"), *Next->MoveName);
				UE_LOG(LogNMWrestler, Log, TEXT("%s: chain to slot 0x%03X %s (strike)"), *Row.DisplayName, S, *Next->MoveName);
				return;
			}
			CommitAnimEnd();
			Opponent->CommitAnimEnd();
			bReversalTried = bReversalArmed = Opponent->bReversalTried = Opponent->bReversalArmed = false;
			bCounterMove = false;
			Opponent->bCounterMove = false;
			bInExit = false;
			if (S >= 0xB4 && S <= 0xCB && Next->Grapple == ENMGrapple::StrikeCounter)
			{
				if (S == 0xB4 && IsSpecial())
				{
					if (const FNMMoveRow* Sp = FindMoveBySlot(0xB5))
					{
						Next = Sp;
					}
				}
				StartStrikeCounter(Opponent, *Next);
				return;
			}
			FNMMoveRow Failed;
			if (!(S >= 0xB4 && S <= 0xCB) && !(S >= 0x6C && S <= 0x7B) && FailedLift(*Next, S >= 0x49 && S <= 0x50, Failed))
			{
				Next = &Failed;
			}
			CurMove = *Next;
			PairAnim = Next->AttackerMontage;
			PairBlend = 1;
			SetState(ENMState::MoveAttacker, ENMSet::Pair);
			Opponent->ReceiveMove(this, *Next, NextUpdate(Opponent), false, ENMSet::Pair);
			Opponent->PairBlend = 1;
			UE_LOG(LogNMWrestler, Log, TEXT("%s: chain to slot 0x%03X %s"), *Row.DisplayName, S, *Next->MoveName);
			return;
		}
	}
	if (AnimAtLastFrame())
	{
		const int32 P = CommitAnimEnd();
		// A grapple move counts at its attacker's end; not the exits of a hold, pin or carry, the top grab, the shove pair or
		// the Tree of Woe.
		if (!bInExit && !bTopGrab && !bShovePair && !CurMove.MoveName.StartsWith(TEXT("Tree of Woe")))
		{
			NMTally::CountHit(this, Opponent, 0);
		}
		if (bApronGrapple || bApronAttack)
		{
			int32 Code = 0;
			if (NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code) && Code >= 1 && Code <= 3)
			{
				Location = PendingHeight = Code == 2 ? ENMLocation::Floor : Code == 3 ? ENMLocation::Apron : ENMLocation::Ring;
				bHeightPending = true;
			}
		}
		// The plain grapple ends take no posture map: a lying attacker gets straight up. A hold's exit maps the posture when its loop
		// says so or the hold was interrupted.
		if (bInExit && CurMove.Continuation == 1 && HealthForRolls() < 49.f)
		{
			ChangeSpirit(3.f, false);
		}
		const bool bMap = bInExit && CurMove.Continuation == 1 && ((CurMove.Part2Flags & 2) || (HoldBits & 0x10));
		if (P >= 0) ApplyPosture(P, bMap);
		else if (CurMove.bEndFromData) { ApplyPosture(CurMove.AttackerEnd == ENMEndState::DownFaceUp ? 20 : CurMove.AttackerEnd == ENMEndState::DownFaceDown ? 21 : 1, bMap); }
		else SettleFromPose(bMap);
	}
}

void ANMWrestler::GrabConnects(ANMWrestler* V)
{
	if (!V)
	{
		return;
	}
	if (V->State == ENMState::Taunt)
	{
		V->ChangeSpirit(-10.f, true);
	}
	V->ReleaseHeld(0);
}

void ANMWrestler::ReceiveLockup(ANMWrestler* Attacker, bool bBack, float AttackerTargetFacing)
{
	bBackGrapple = bBack;
	bStrongGrapple = Attacker->bStrongGrapple;
	bCornerGrapple = Attacker->bCornerGrapple;
	bApronGrapple = Attacker->bApronGrapple;
	bApronAttack = Attacker->bApronAttack;
	bGrappleVictimDummy = true;
	ReleaseHeld(0);
	LockTargetFacing = bBack ? AttackerTargetFacing : FRotator::NormalizeAxis(AttackerTargetFacing + 180.f);
	bReversalTried = false;
	bReversalArmed = false;
	WalkDir = -1;
	SetState(ENMState::Grappled, ENMSet::Pair);
}

void ANMWrestler::StepGrappled(const FNMPadFrame& Pad)
{
	++LockB2;
	if (StateFrame == 0)
	{
		if (bApronGrapple || bApronAttack)
		{
			const int32 NFrames = FMath::Max(1, Config->LockupSlideFrames);
			if (bApronGrapple)
			{
				const FVector2D P = PelvisWorld();
				const FVector2D N = ANMRopes::Outward(TransitSide);
				PrevGround += (P - N * (FVector2D::DotProduct(P, N) - NM::Ring().ApronLine)) - Ground;
				Ground = P - N * (FVector2D::DotProduct(P, N) - NM::Ring().ApronLine);
				LockTargetFacing = DirYaw(-N);
				ApronSlide = FVector2D::ZeroVector;
				PlayAnim(NMAnim(0x2E92), false, 2);
			}
			else
			{
				const FVector2D Target = Opponent->Ground + YawDir(Opponent->Facing) * 82.5f;
				const FVector2D P = PelvisWorld();
				PrevGround += P - Ground;
				Ground = P;
				ApronSlide = (Target - Ground) / float(NFrames);
				LockTargetFacing = FRotator::NormalizeAxis(Opponent->Facing + 180.f);
				PlayAnim(NMAnim(0x2E96), false, 2);
			}
			FacingStep = FMath::FindDeltaAngleDegrees(Facing, LockTargetFacing) / float(NFrames);
		}
		else
		{
		if (!bCornerGrapple || bBackGrapple)
		{
			const FVector2D MyPelvis = PosedPelvis;
			PrevGround += MyPelvis - Ground;
			Ground = MyPelvis;
		}
		PlayAnim(bSimulGrab ? NMAnim(0x2EA2) : bCornerGrapple ? NMAnim(bBackGrapple ? 0x2E8E : 0x2E8A)
			: (Opponent ? Opponent.Get() : this)->BaseAnim(bBackGrapple ? "LockupBackVictim" : "LockupFrontVictim"), false, 2);
		FacingStep = FMath::FindDeltaAngleDegrees(Facing, LockTargetFacing) / float(FMath::Max(1, Config->LockupSlideFrames));
		}
	}
	if (StateFrame < Config->LockupSlideFrames)
	{
		Facing = FRotator::NormalizeAxis(Facing + FacingStep);
		if (bApronAttack)
		{
			Ground += ApronSlide;
		}
	}
	else if (StateFrame == Config->LockupSlideFrames)
	{
		Facing = LockTargetFacing;
	}
	if (bSimulGrab && StateFrame >= Config->LockupSlideFrames && Opponent && AnimAtLastFrame()
		&& ShownFrame >= AnimLengthFrames(CurAnim) - 1)
	{
		ANMWrestler* A = Opponent;
		if (!A || A->State != ENMState::Lockup || A->Opponent != this)
		{
			// The man who locked me up, whatever my target says (a third man's hit may have turned it): the swap is with him.
			for (ANMWrestler* B : Bodies)
			{
				if (B && B != this && B->State == ENMState::Lockup && B->Opponent == this)
				{
					A = B;
					break;
				}
			}
			if (!A || A->State != ENMState::Lockup)
			{
				ToIdle();
				return;
			}
			Opponent = A;
		}
		CommitAnimEnd();
		PlayAnim(NMAnim(0x2E85), false, 1);
		const bool bStrong = A->bStrongGrapple;
		bSimulGrab = A->bSimulGrab = false;
		bSimulDone = A->bSimulDone = false;
		bGrappleVictimDummy = false;
		bBackGrapple = A->bBackGrapple = true;
		bStrongGrapple = A->bStrongGrapple = bStrong;
		bCornerGrapple = A->bCornerGrapple = false;
		bReversalTried = bReversalArmed = A->bReversalTried = A->bReversalArmed = false;
		bSpecialAtAttempt = bStickSpecial = false;
		HoldTimer = bStrong ? 210 : 150;
		DirHoldUpdates = 0;
		bDirLatched = false;
		ChangePosCount = 0;
		LockTargetFacing = Facing;
		SetState(ENMState::GrappleHold, ENMSet::Pair);
		StateFrame = 100;
		A->bGrappleVictimDummy = true;
		A->SetState(ENMState::Grappled, ENMSet::Pair);
		A->StateFrame = 100;
		LastAction = TEXT("reversed the lock-up: from behind");
		A->LastAction = TEXT("lock-up reversed");
		return;
	}
	// One reversal try, the first press of A / B / L / R; none while the attacker has SPECIAL and I do not.
	if (!bReversalTried && Opponent && (IsSpecial() || !Opponent->IsSpecial()))
	{
		const int32 Press = Row.WeightClass == ENMWeightClass::Heavy ? MaskABLR : Pad.Pressed;
		if (Press & MaskABLR)
		{
			bReversalTried = true;
			bReversalArmed = ReversalRoll(1, Opponent);
			LastAction = bReversalArmed ? TEXT("reversal ready") : TEXT("reversal failed");
		}
	}
	const bool bAttackerHolding = Opponent && (Opponent->State == ENMState::Lockup || Opponent->State == ENMState::GrappleHold
		|| Opponent->State == ENMState::GrappleDecode || Opponent->State == ENMState::ChangePosition
		|| Opponent->State == ENMState::MoveAttacker);
	if (!bAttackerHolding)
	{
		ToIdle();
	}
}

void ANMWrestler::ReceiveMove(ANMWrestler* Attacker, const FNMMoveRow& Move, int32 StartUpdate, bool bAsCounter, ENMSet How)
{
	CurMove = Move;
	bCounterMove = bAsCounter;
	bInExit = false;
	PairBlend = -1;
	PairAnim = bAsCounter ? Move.ReversalReceiverMontage : Move.ReceiverMontage;
	VictimStartUpdate = StartUpdate;
	bVictimAnimStarted = false;
	bPastContact = false;
	bCounterPending = false;
	const bool bStrongMove = Move.Grapple == ENMGrapple::Strong || Move.Grapple == ENMGrapple::BackStrong;
	PendingDamage = (Move.Damage > 0.f || Move.DefIndex != 0) ? Move.Damage : (bStrongMove ? 25.f : 15.f);
	SetState(ENMState::MoveVictim, How);
}

void ANMWrestler::StepMoveVictim()
{
	if (Location == ENMLocation::Table && Notes.Events.ContainsByPredicate([](const TPair<ENMEvent, int32>& E) { return E.Key == ENMEvent::Contact; }))
	{
		TryBreakTable();
	}
	if (bCounterPending)
	{
		// The attacker's reversal frame passed: my counter anim, pelvis anchored, facings unchanged, the pair swapped,
		// the move's damage dropped.
		bCounterPending = false;
		bCounterMove = true;
		bInExit = false;
		PairAnim = CurMove.ReversalAttackerMontage;
		PairBlend = 1;
		PendingDamage = 0.f;
		PlayAnim(PairAnim.Get(), false, 1);
		SetState(ENMState::MoveAttacker, ENMSet::Pair);
		StateFrame = 1;
		LastAction = FString::Printf(TEXT("reversed! (%s)"), *CurMove.CounterName);
		UE_LOG(LogNMWrestler, Log, TEXT("%s reverses %s (%s / %s)"), *Row.DisplayName, *CurMove.MoveName,
			*GetNameSafe(CurMove.ReversalAttackerMontage), *GetNameSafe(CurMove.ReversalReceiverMontage));
		return;
	}
	if (!bVictimAnimStarted)
	{
		if (CurrentUpdate >= VictimStartUpdate)
		{
			if (bSeatOnStart)
			{
				bSeatOnStart = false;
				Ground = PrevGround = SeatGround;
				Facing = PrevFacing = SeatFacing;
			}
			if (!PairAnim.Get())
			{
				UE_LOG(LogNMWrestler, Error, TEXT("%s: victim anim %s of %s is missing (bake it): falling back to a reaction"),
					*Row.DisplayName, *GetNameSafe(PairAnim), *CurMove.MoveName);
			}
			// Placed victims: the base snaps under the last shown pelvis (before the new anim), then slides to the target over 6 updates.
			FVector2D SlideTarget = FVector2D::ZeroVector;
			float SlideFacing = Facing;
			bool bSlide = false;
			if (bCatchSlide && Opponent)
			{
				SlideTarget = Opponent->PosedPelvis + YawDir(Opponent->Facing) * 80.f;
				SlideFacing = Opponent->Facing + 180.f;
				bSlide = true;
			}
			else if (bRunGrappleSlide && Opponent)
			{
				// The record's victim offset from the attacker's base, turned by his facing (NM local +x is YawDir(facing - 90) in
				// drawn space); facing him from the front, his facing from behind.
				SlideTarget = Opponent->Ground + YawDir(Opponent->Facing) * CurMove.VictimOffset.X
					+ YawDir(Opponent->Facing + (NM::DrawSpace() ? -90.f : 90.f)) * CurMove.VictimOffset.Y;
				SlideFacing = Opponent->Facing + (bBackGrapple ? 0.f : 180.f);
				bSlide = true;
			}
			else if (bCounterSlide && Opponent)
			{
				SlideTarget = Opponent->Ground + YawDir(Opponent->Facing) * CurMove.CounterDistance;
				SlideFacing = Opponent->Facing + 180.f;
				bSlide = true;
			}
			else if (bTopGrab && !bTopGrabIdle)
			{
				// Not idle on top: the slide onto the post
				SlideTarget = TopGrabVictimTarget(SlideFacing);
				bSlide = true;
			}
			bCatchSlide = bRunGrappleSlide = bCounterSlide = false;
			if (bSlide)
			{
				const FVector2D MyPelvis = PosedPelvis;
				PrevGround += MyPelvis - Ground;
				Ground = MyPelvis;
			}
			PlayAnim(PairAnim.Get() ? PairAnim.Get() : BaseAnim("HitHeavy"), false, PairBlend >= 0 ? PairBlend : ((bBackGrapple || bCornerGrapple) ? 1 : 3));
			bVictimAnimStarted = true;
			bVictimLastSeen = false;
			if (bSlide)
			{
				BeginPairSlide(SlideTarget, SlideFacing, 6, !bTopGrab);
			}
		}
		return;
	}
	StepPairSlide();
	// A multi-part move's victim waits on its last frame for the attacker to start the hold part.
	const int32 ChainSlot = (Opponent && Opponent->CurMove.NextSlot == CurMove.NextSlot) ? CurMove.NextSlot : 0;
	const bool bPairChain = ChainSlot > 0 && !(ChainSlot == 0xBA || ChainSlot == 0xBC || ChainSlot == 0xBE || (ChainSlot >= 0xC0 && ChainSlot <= 0xC6 && !(ChainSlot & 1)));
	if ((CurMove.Continuation || bPairChain) && !bInExit
		&& Opponent && Opponent->State == ENMState::MoveAttacker)
	{
		return;
	}
	// k1 hands off one update after its last frame
	if (AnimAtLastFrame())
	{
		if (!bVictimLastSeen)
		{
			bVictimLastSeen = true;
			return;
		}
		if (PendingDamage > 0.f && Opponent)
		{
			ApplyHit(Opponent, CurMove, false);
			PendingDamage = 0.f;
		}
		const int32 P = CommitAnimEnd();
		if (bApronGrapple || bApronAttack)
		{
			int32 Code = 0;
			if (NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code) && Code >= 1 && Code <= 3)
			{
				Location = PendingHeight = Code == 2 ? ENMLocation::Floor : Code == 3 ? ENMLocation::Apron : ENMLocation::Ring;
				bHeightPending = true;
			}
		}
		// After the posture a KO / bleed replaces the posture state, whose first step never ran.
		{
			const int32 EndP = P >= 0 ? P : CurMove.bEndFromData ? (CurMove.VictimEnd == ENMEndState::DownFaceUp ? 20
				: CurMove.VictimEnd == ENMEndState::DownFaceDown ? 21 : CurMove.VictimEnd == ENMEndState::Dazed ? 3 : 1) : 1;
			const FNMMoveRow& KORec = Opponent ? Opponent->CurMove : CurMove;
			// A hold's exit always rolls, unless the victim is lost and not yet seen.
			const bool bHoldExit = bInExit && CurMove.Continuation == 1;
			const bool bPlain56 = !bTopGrab && !bCounterMove && CurMove.Grapple != ENMGrapple::GroundGrapple && CurMove.Grapple != ENMGrapple::RunCatch
				&& CurMove.Grapple != ENMGrapple::StrikeCounter && CurMove.Grapple != ENMGrapple::RunGrapple;
			const bool bIronSubmit = bHoldExit && (MatchRuleWord() & NMRule::IronMan) && (HoldBits & 0x408) == 0x408;
			const bool bRoll = !bIronSubmit && (bHoldExit ? (LossFlags & 3) != 1 : !(bPlain56 && (KORec.RecordFlags & 0x80000)));
			if (Opponent && bRoll && TryKnockOut(Opponent, KORec, 2, EndP))
			{
				return;
			}
		}
		// A hold's exit in the ring or on the apron, not a submission: the full get-up with no down time; else lying with the down timer.
		// An uncounted Iron Man submission adds the LOSING IT! down time.
		if (bInExit && CurMove.Continuation == 1 && P >= 0)
		{
			const bool bIronFall = (MatchRuleWord() & NMRule::IronMan) && (HoldBits & 0x408) == 0x408;
			if (bIronFall || ((Location == ENMLocation::Ring || Location == ENMLocation::Apron) && !(CurMove.Part2Flags & 4)
				&& !(LossFlags & 1) && !(HoldBits & 8)))
			{
				bRise8A10 = true;
				SetState(ENMState::Recover);
				return;
			}
			if ((HoldBits & 0x408) == 8)
			{
				bHeavyDown = true;
			}
		}
		if (P >= 0) ApplyPosture(P, true);
		else if (CurMove.bEndFromData) { ApplyPosture(CurMove.VictimEnd == ENMEndState::DownFaceUp ? 20 : CurMove.VictimEnd == ENMEndState::DownFaceDown ? 21 : CurMove.VictimEnd == ENMEndState::Dazed ? 3 : 1, true); }
		else SettleFromPose(true);
	}
}

void ANMWrestler::ReceiveBreak()
{
	SetState(ENMState::GrappleBreak, ENMSet::Same);
}

void ANMWrestler::ReceiveChangePosition()
{
	SetState(ENMState::ChangePosition, ENMSet::Same);
}

int32 ANMWrestler::ConditionLevel() const
{
	const float H = HealthForRolls();
	return H >= 128.f ? 0 : H >= 64.f ? 1 : H >= 32.f ? 2 : 3;
}

void ANMWrestler::ReceiveHit(ANMWrestler* Attacker, const FNMMoveRow& Strike)
{
	if (!Attacker || (!bThrownHit && !CanStrike(Attacker, Strike)))
	{
		return;
	}
	if (IsRefKneeling())
	{
		return;
	}
	if (bRumblePending || State == ENMState::Entry)
	{
		return;
	}
	// A busy body is no candidate, and a pin or hold member takes nothing, before anything is written.
	// So a third man's kick does not pull a man out of his hold, a whip, a pin or a move's placement.
	// (a man guarding on the apron is busy but always a candidate: his state decides below)
	if (!IsWallStuck() && !IsApronGuard() && ((F80 & 1) || ((F80 & 0xC0) && !(F80 & 0x200))))
	{
		return;
	}
	if (Attacker != this)
	{
		CreditSlot = Attacker->Slot;
	}
	if (Bodies.Num() > 2 && Attacker != this && Attacker != Opponent && Attacker->PartnerBody() != this)
	{
		Opponent = Attacker;
	}
	const auto Tally = [this, Attacker]() { NMTally::CountHit(Attacker, this, (bThrownHit || Attacker->bWeaponSwing) ? 2 : 0); };
	if (IsWallStuck())
	{
		Tally();
		WallStuckHit(Attacker, Strike);
		return;
	}
	if (State == ENMState::Ladder && bOnLadder)
	{
		Tally();
		ReceiveLadderHit(Attacker, Strike);
		return;
	}
	if (IsOnCage())
	{
		// On a caged victim: only the leg grab does anything; every other blow at a climber is spent (but still counted).
		Tally();
		return;
	}
	if (Location == ENMLocation::Apron)
	{
		if (State == ENMState::Apron && (ApronBusy > 0 || ApronStep == 3))
		{
			return;
		}
		if (IsApronGuard())
		{
			// state 9: a strike or swing from inside the ring is spent on his guard, a running one too unless it is an attack on a cornered
			// man (0xC8, 0xCA, 0xCC); one from the floor or the apron goes through (func_80121330 @0x80121714: flags & 0x360B, attacker 82 & 1)
			const bool bGuarded = Attacker->bWeaponSwing || Strike.Grapple == ENMGrapple::StrikeWeak || Strike.Grapple == ENMGrapple::StrikeStrong
				|| Strike.Grapple == ENMGrapple::StrikeCombo || Strike.Grapple == ENMGrapple::CornerStrike
				|| (Strike.Grapple == ENMGrapple::Running && Strike.Slot != 0xC8 && Strike.Slot != 0xCA && Strike.Slot != 0xCC);
			if (bGuarded && !bThrownHit && Attacker->Location == ENMLocation::Ring)
			{
				UE_LOG(LogNMWrestler, Log, TEXT("%s guards %s's strike on the apron"), *Row.DisplayName, *Attacker->Row.DisplayName);
				return;
			}
		}
		else if (!IsStrikeTarget())
		{
			return;
		}
		Tally();
		ReleaseHeld(0);
		int32 F = 0x400;
		if (Attacker->bWeaponSwing) F = (!bThrownHit && Attacker->WeaponSwingKind == 2 && Attacker->Location != ENMLocation::Floor) ? 0x800 : 0x400;
		else if (Strike.Grapple == ENMGrapple::StrikeWeak || Strike.Grapple == ENMGrapple::CornerStrike) F = FMath::RandRange(1, 1000) <= 700 ? 0x200 : 0x400;
		else if (Strike.Grapple == ENMGrapple::ApronStrike) F = FMath::RandRange(1, 1000) <= 800 ? 0x200 : 0x400;
		else if (Strike.Grapple == ENMGrapple::Running) F = Attacker->Location == ENMLocation::Floor ? 0x400 : 0x800;
		WeaponHitEffects(Attacker);
		ApplyHit(Attacker, Strike);
		if (F & 0x200)
		{
			StartApronRecoil();
			LastAction = TEXT("hit on the apron");
			return;
		}
		StartApronKnockOff(F);
		return;
	}
	if (State == ENMState::RopeStagger)
	{
		// Only the hang loop is a target; a weak strike sends him over 10 % of the time, anything stronger always.
		if (RopeStep != 1)
		{
			return;
		}
	}
	// The weak kick from the apron takes him off the ropes and gives the ordinary reaction.
	if (State == ENMState::RopeStagger && (Strike.Slot != 0xDA || Strike.Grapple != ENMGrapple::ApronStrike || Attacker->bWeaponSwing))
	{
		Tally();
		HitFlags70 = (Strike.Grapple == ENMGrapple::StrikeStrong || Strike.Grapple == ENMGrapple::StrikeCombo) ? 2
			: (Strike.Grapple == ENMGrapple::Running && Strike.Slot >= 0xC0 && Strike.Slot <= 0xC6) ? 8 : 0;
		if (!bThrownHit)
		{
			if (TryKnockOut(Attacker, Strike, 0))
			{
				Attacker->BreakWeaponOnKnockOut(this);
				Attacker->HitsTaken = 0;
				ReleaseHeld(0);
				return;
			}
			HitsTaken = FMath::Min(HitsTaken + 1, 4);
			CalmFrames = 60;
		}
		Attacker->HitsTaken = 0;
		const bool bWeakTap = (Strike.Grapple == ENMGrapple::StrikeWeak || Strike.Grapple == ENMGrapple::CornerStrike) && !Attacker->bWeaponSwing;
		ReleaseHeld(0);
		WeaponHitEffects(Attacker);
		if (bWeakTap && !(FMath::RandRange(1, 1000) <= 100 * HangCount))
		{
			ApplyHit(Attacker, Strike);
			PlayAnim(NMAnim(0x2F76), false, 2);
			RopeStep = 3;
			LastAction = TEXT("hit on the ropes");
			return;
		}
		StartOverTop(true, false, RopeSide);
		return;
	}
	if (State == ENMState::TreeOfWoe)
	{
		if (CornerStep != 0)
		{
			return;
		}
		Tally();
		ReleaseHeld(0);
		WeaponHitEffects(Attacker);
		ApplyHit(Attacker, Strike);
		// The running attack always drops him; only the tap rolls.
		const bool bFall = Strike.Grapple != ENMGrapple::CornerStrike || Attacker->bWeaponSwing || CornerRollFalls();
		PlayAnim(NMAnim(bFall ? 0x2F30 : 0x2F2F), false, 2);
		CornerStep = 2;
		LastAction = bFall ? TEXT("falls off the turnbuckle") : TEXT("hit in the tree of woe");
		return;
	}
	if (State == ENMState::OverTop || State == ENMState::RingTransit || State == ENMState::Apron)
	{
		return;
	}
	if (State == ENMState::CornerDazed && IsCornerEC1())
	{
		// In the corner daze: the target filter comes first, and the recovery and reaction anims are busy on every frame.
		if (!IsStrikeTarget())
		{
			return;
		}
		Tally();
		const float ToVictim = DirYaw(Ground - Attacker->Ground);
		const float AttackYaw = FRotator::NormalizeAxis(Attacker->Facing + 0.5f * FMath::FindDeltaAngleDegrees(Attacker->Facing, ToVictim));
		bHitFromBehind = FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, AttackYaw)) < 90.f;
		WeaponHitEffects(Attacker);
		const bool bCornerSwing = Attacker->bWeaponSwing;
		const bool bRunAttack = Strike.Grapple == ENMGrapple::Running && !bCornerSwing;
		const bool bCornerTap = Strike.Grapple == ENMGrapple::CornerStrike && !bCornerSwing;
		HitFlags70 = (Strike.Grapple == ENMGrapple::StrikeStrong || Strike.Grapple == ENMGrapple::StrikeCombo) ? 2
			: (bRunAttack && Strike.Slot >= 0xC0 && Strike.Slot <= 0xC6) ? 8 : 0;
		if (!bThrownHit && TryKnockOut(Attacker, Strike, 0))
		{
			Attacker->BreakWeaponOnKnockOut(this);
			Attacker->HitsTaken = 0;
			ReleaseHeld(0);
			return;
		}
		if (bRunAttack && (Strike.Slot == 0xC8 || Strike.Slot == 0xCA))
		{
			// The running attack instead: the long daze, which skips its world collision and the ring exits, then the standing daze.
			if (!bThrownHit)
			{
				HitsTaken = FMath::Min(HitsTaken + 1, 4);
			}
			Attacker->HitsTaken = 0;
			CalmFrames = 60;
			ReleaseHeld(0);
			ApplyHit(Attacker, Strike);
			HitOutcome = 1;
			bKnockedDown = false;
			bDownReact = false;
			bHitRunning = true;
			WalkDir = -1;
			SetState(ENMState::HitReact);
			PlayAnim(NMAnim(0x2F1C + (bHitFromBehind ? 1 : 0)), false, 3);
			LastAction = TEXT("long daze out of the corner");
			return;
		}
		if (!bThrownHit)
		{
			HitsTaken = FMath::Min(HitsTaken + 1, 4);
			CalmFrames = 60;
		}
		Attacker->HitsTaken = 0;
		ReleaseHeld(0);
		ApplyHit(Attacker, Strike);
		WalkDir = -1;
		if (!bCornerTap)
		{
			const bool bBoot = Strike.Grapple == ENMGrapple::StrikeCounter && Strike.Slot == 0xCF && !bCornerSwing;
			bKnockedDown = false;
			bDownReact = false;
			bHitRunning = bRunAttack;
			if (bBoot && FMath::RandRange(0, 999) <= 500)
			{
				HitOutcome = 1;
				bHitRunning = true;
				SetState(ENMState::HitReact);
				PlayAnim(NMAnim(0x30FD + (bHitFromBehind ? 1 : 0)), false, 3);
				LastAction = TEXT("dazed in the corner by the boot");
				return;
			}
			HitOutcome = 0;
			SetState(ENMState::HitReact);
			PlayAnim(NMAnim(0x2F20 + ((bHitFromBehind && !bBoot) ? 1 : 0)), false, 3);
			LastAction = TEXT("knocked out of the corner");
			return;
		}
		const bool bFall = CornerRollFalls();
		PlayAnim(NMAnim((bFall ? 0x2F20 : 0x2F1E) + (bHitFromBehind ? 1 : 0)), false, 2);
		CornerStep = 6;
		LastAction = bFall ? TEXT("knocked out of the corner") : TEXT("hit in the corner");
		return;
	}
	// -NMCounterAll=1: counters every strike that lands on a standing wrestler, as a timed block would.
	static const bool bCounterAll = FParse::Param(FCommandLine::Get(), TEXT("NMCounterAll")) || FCString::Strstr(FCommandLine::Get(), TEXT("NMCounterAll=1")) != nullptr;
	if (bCounterAll && (State == ENMState::Idle || State == ENMState::Walk || State == ENMState::Block) && TimedCounter(Attacker, Strike))
	{
		return;
	}
	if ((State == ENMState::Hunched || State == ENMState::Dazed || (State == ENMState::HitReact && HitOutcome == 1 && !bDownReact))
		&& !bThrownHit && StruggleCounter(2) && (IsFacedAwayFrom(Attacker) ? TrySidestep(Attacker, Strike) : TimedCounter(Attacker, Strike)))
	{
		return;
	}
	// An object swing is only ever caught by a timed block.
	if (State == ENMState::Block && (!Attacker->bWeaponSwing || (BlockStep == 1 && BlockTimer < 3)))
	{
		BlockStrike(Attacker, Strike);
		if (State != ENMState::Block || BlockStep != 99)
		{
			return;
		}
		BlockStep = 0;
	}
	const bool bCrawlOpen = State == ENMState::Down && DownStep == 6 && !(F80 & 0xD);
	if (State == ENMState::MoveAttacker || State == ENMState::MoveVictim || (State == ENMState::Down && !bCrawlOpen) || State == ENMState::GetUp
		|| State == ENMState::HoldAttacker || State == ENMState::HoldVictim || State == ENMState::Turnbuckle || State == ENMState::Dive
		|| State == ENMState::Lockup || State == ENMState::GrappleHold || State == ENMState::Grappled
		// Fight for NY's wall stick: its hit clip has no busy window and no stuck flag yet, so a strike in it is an ordinary hit.
		|| State == ENMState::FloorPair || State == ENMState::RunEntry
		|| (State == ENMState::HitReact && bDownReact) || !IsStrikeTarget())
	{
		return;
	}
	Tally();
	// Attack direction = attacker facing + half the turn to the victim; behind within 90 deg of it. A caged attacker faces
	// his wall, so his facing is taken turned 180 degrees.
	const float ToVictim = DirYaw(Ground - Attacker->Ground);
	const float AttFacing = Attacker->IsOnCage() ? FRotator::NormalizeAxis(Attacker->Facing + 180.f) : Attacker->Facing;
	const float AttackYaw = FRotator::NormalizeAxis(AttFacing + 0.5f * FMath::FindDeltaAngleDegrees(AttFacing, ToVictim));
	bHitFromBehind = FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, AttackYaw)) < 90.f;

	// A weapon is always a strong hit, never a flinch.
	const bool bWeapon = Attacker->bWeaponSwing;
	// A corner strike at a victim who is not in the corner becomes a weak hit. The table strike is in none of the strong masks.
	const bool bTableHit = Attacker->bTableStrike && Attacker->State == ENMState::Strike;
	const bool bApronKick = Strike.Grapple == ENMGrapple::ApronStrike && !bWeapon;
	const bool bStrong = (!(Strike.Grapple == ENMGrapple::StrikeWeak || Strike.Grapple == ENMGrapple::CornerStrike) || bWeapon) && !bTableHit && !bApronKick;
	const int32 Level = ConditionLevel();
	int32 W0 = 900;
	int32 W1 = -1;
	if (bApronKick && Strike.Slot == 0xDB)
	{
		W0 = WrestlerT().ApronKick[Level];
	}
	else if (bTableHit || bApronKick || (Strike.Grapple == ENMGrapple::CrouchStrike && !bWeapon))
	{
		// The table strike's, the weak apron kick's and the crouch strike's rolls are by the victim's state, not by health.
		W0 = IsRunFlag() ? 200 : State == ENMState::Dazed ? 400 : State == ENMState::Hunched ? 200 : 900;
	}
	else if (State == ENMState::Hunched)
	{
		const bool bStrongMask = bWeapon || Strike.Grapple == ENMGrapple::StrikeStrong || Strike.Grapple == ENMGrapple::StrikeCombo;
		if (Strike.Grapple == ENMGrapple::StrikeCounter && Strike.Slot == 0xCD && !bWeapon) W0 = 0;
		else if (bStrongMask) W0 = WrestlerT().HunchStrong[Level];
		else if (!bStrong) { W0 = WrestlerT().HunchWeak[Level][0]; W1 = WrestlerT().HunchWeak[Level][1]; }
		else W0 = 200;
	}
	else if (Strike.Grapple == ENMGrapple::StrikeCounter && Strike.Slot == 0xCD && !bWeapon)
	{
		W0 = 300;
	}
	else if (Strike.Grapple == ENMGrapple::StrikeCounter && Strike.Slot == 0xCF && !bWeapon)
	{
		W0 = 500;
	}
	else if (IsRunFlag())
	{
		const bool bStrongMask = bWeapon || Strike.Grapple == ENMGrapple::StrikeStrong || Strike.Grapple == ENMGrapple::StrikeCombo;
		W0 = bStrongMask ? WrestlerT().MidStrong[Level] : !bStrong ? WrestlerT().MidWeak[Level] : 200;
	}
	else if (State == ENMState::Dazed)
	{
		W0 = bStrong ? WrestlerT().DazedStrong[Level] : WrestlerT().DazedWeak[Level];
	}
	else if (bStrong)
	{
		W0 = Config->StrongHitW0.IsValidIndex(Level) ? Config->StrongHitW0[Level] : 900;
	}
	else
	{
		const int32 Idx = FMath::Clamp(HitsTaken, 0, 3) * 4 + Level;
		W0 = Config->WeakHitW0.IsValidIndex(Idx) ? Config->WeakHitW0[Idx] : 900;
	}
	static int32 ForcedHitRoll = -2;
	if (ForcedHitRoll == -2 && !FParse::Value(FCommandLine::Get(), TEXT("NMHitRoll="), ForcedHitRoll))
	{
		ForcedHitRoll = -1;   // -NMHitRoll=<0..999> replaces the outcome roll
	}
	const int32 OutcomeRoll = ForcedHitRoll >= 0 ? ForcedHitRoll : FMath::RandRange(0, 999);
	HitOutcome = (OutcomeRoll <= W0 ? 0 : (W1 >= 0 && OutcomeRoll > W0 + W1) ? 2 : 1) + (bStrong ? 1 : 0);
	WeaponHitEffects(Attacker);
	if (bWeapon && Strike.Grapple == ENMGrapple::Running && !bThrownHit)
	{
		HitOutcome = 2;
	}
	const int32 Behind = bHitFromBehind ? 1 : 0;
	int32 FixedReact = 0;
	if (!bWeapon && !bThrownHit)
	{
		if (Strike.Grapple == ENMGrapple::Running)
		{
			HitOutcome = 2;
			FixedReact = Strike.Slot == 0xCC ? 0 : (Behind && Strike.RunHitBehind) ? Strike.RunHitBehind
				: (!Behind && Strike.RunHitFront) ? Strike.RunHitFront : 0x3154 + Strike.HitReact;
		}
		else if ((Strike.Grapple == ENMGrapple::StrikeStrong || Strike.Grapple == ENMGrapple::StrikeCombo) && Strike.HitReact != 0)
		{
			HitOutcome = 2;
			FixedReact = 0x3134 + 2 * Strike.HitReact + Behind;
		}
		else if (Strike.HitHeight == 4 && !(Strike.Grapple == ENMGrapple::StrikeCounter && Strike.Slot == 0xCF))
		{
			HitOutcome = 0;
			FixedReact = 0x311F + Behind;
		}
	}
	if (Attacker)
	{
		Attacker->bStrikeDucked = false;
	}
	// A knock-out / bleeding replaces the reaction, and the blow's damage is never applied.
	HitFlags70 = (Strike.Grapple == ENMGrapple::StrikeStrong || Strike.Grapple == ENMGrapple::StrikeCombo) ? 2
		: (Strike.Grapple == ENMGrapple::Running && Strike.Slot >= 0xC0 && Strike.Slot <= 0xC6) ? 8 : 0;
	if (!bThrownHit)
	{
		const bool bWasTaunting = State == ENMState::Taunt;
		if (TryKnockOut(Attacker, Strike, 0))
		{
			Attacker->BreakWeaponOnKnockOut(this);
			if (bWasTaunting)
			{
				ChangeSpirit(-10.f, true);
			}
			Attacker->HitsTaken = 0;
			ReleaseHeld(0);
			return;
		}
	}
	if (!bThrownHit)
	{
		HitsTaken = FMath::Min(HitsTaken + 1, 4);
		CalmFrames = 60;
	}
	Attacker->HitsTaken = 0;
	ReleaseHeld(0);
	bHitRunning = Strike.Grapple == ENMGrapple::Running;
	if (State == ENMState::Taunt)
	{
		ChangeSpirit(-10.f, true);
	}
	ApplyHit(Attacker, Strike);

	// No knockback is written: the reaction anim moves him.
	bKnockedDown = HitOutcome == 2;
	WalkDir = -1;
	SetState(ENMState::HitReact);
	const bool bHeightOk = Strike.HitHeight >= 0 && Strike.HitHeight <= 6;
	const int32 HC = bHeightOk ? WrestlerT().HeightClass[Strike.HitHeight] : 3;
	const int32 ReactId = FixedReact ? FixedReact
		: HitOutcome == 0 ? (bHeightOk ? WrestlerT().Flinch[Strike.HitHeight] : 0x30F3) + Behind
		: HitOutcome == 1 ? WrestlerT().DazeOf[HC] + Behind
		: WrestlerT().DownOf[HC] + Behind + (Condition < 100.f ? 0xE : 0);
	UAnimMontage* React = NMAnim(ReactId);
	if (!React)
	{
		UE_LOG(LogNMWrestler, Error, TEXT("%s: no reaction anim A_%04X (%s) - bake it"), *Row.DisplayName, ReactId, *Strike.MoveName);
	}
	if (bWeapon)
	{
		// Weapon records have hit height 0. Not NM's rule: from behind the running swing gives the standing swing's knock-down from behind,
		// where NM plays the front one.
		React = Strike.Grapple == ENMGrapple::Running
			? (bHitFromBehind && !bThrownHit ? NMAnim((Condition < 100.f ? 0x3123 : 0x3115) + 1) : NMAnim(0x3155))
			: HitOutcome == 1 ? NMAnim(bHitFromBehind ? 0x30FE : 0x30FD)
			: NMAnim((Condition < 100.f ? 0x3123 : 0x3115) + (bHitFromBehind ? 1 : 0));
		if (bThrownHit)
		{
			const int32 H = ThrownHeight == 0 ? 0 : ThrownHeight == 2 ? 1 : 2;
			React = NMAnim((HitOutcome == 1 ? WrestlerT().Daze[H] : WrestlerT().Down[H] + (Condition < 100.f ? 0xE : 0)) + (bHitFromBehind ? 1 : 0));
		}
	}
	if (!React)
	{
		React = BaseAnim(HitOutcome == 0 ? "HitLight" : "HitHeavy");
	}
	PlayAnim(React ? React : BaseAnim("Idle"), false, 3);
	static const TCHAR* Names[] = { TEXT("flinch"), TEXT("dazed"), TEXT("knocked down") };
	LastAction = FString::Printf(TEXT("%s%s %s"), Names[HitOutcome], bHitFromBehind ? TEXT(" (from behind)") : TEXT(""), React ? *React->GetName() : TEXT("-"));
}

void ANMWrestler::WeaponHitEffects(ANMWrestler* Attacker)
{
	if (!Attacker || !Attacker->bWeaponSwing)
	{
		return;
	}
	if (Attacker->HeldObject && !bThrownHit)
	{
		Attacker->WeaponSwingLanded(this);
	}
	Attacker->OnWeaponFoul(this);
}

void ANMWrestler::StartDazed()
{
	SetState(ENMState::Dazed);
	DazedStep = 0;
	LastAction = TEXT("dazed");
	if (Row.GameplayStyle == ENMGameplayStyle::DefJam)
	{
		UAnimMontage* Own = BaseAnim(TEXT("DazedLoop"));
		if (Own && Own != NMAnim(0x3113))
		{
			DazedStep = 2;
			PlayAnim(Own, false, 3);
			return;
		}
	}
	PlayAnim(NMAnim(0x3112), false, 1);
}

UAnimMontage* ANMWrestler::NMAnim(int32 Id)
{
	return ResolveAnim(FName(*FString::Printf(TEXT("A_%04X"), Id)));
}

const FNMMoveRow* ANMWrestler::FindMoveBySlot(int32 MoveSlot) const
{
	const int32* I = MoveSlotIndex.Find(MoveSlot);
	return I ? &MoveTable[*I] : nullptr;
}

int32 ANMWrestler::DownTime() const
{
	const int32 BE = FMath::RoundToInt(LastDamage);
	if (IsSpecial())
	{
		return 0;
	}
	// A down from the opponent's special move counts CE - 2 instead of CE.
	const bool bOppSpecialMove = Opponent && (Opponent->CurMove.Slot == 0x46 || Opponent->CurMove.Slot == 0x51);
	int32 T = 3 * BE + 180 - (FMath::RoundToInt(HealthForRolls()) + FMath::RoundToInt(Spirit)) / 2 - 80 * (bOppSpecialMove ? DownCount - 2 : DownCount);
	if (Location == ENMLocation::Floor && IsTagKind())
	{
		T = int32(double(T) * 1.5);
	}
	if (Location == ENMLocation::Apron)
	{
		T = int32(double(T) * 0.65);
	}
	return FMath::Max(T, 0);
}

int32 ANMWrestler::MashTick(const FNMPadFrame& Pad)
{
	if (MashCooldown < 2)
	{
		++MashCooldown;
		return 0;
	}
	if (!(Pad.Pressed & (int32(ENMButton::A) | int32(ENMButton::B) | int32(ENMButton::R) | int32(ENMButton::L))))
	{
		return 0;
	}
	MashCooldown = 0;
	if (++MashCount < 4)
	{
		return 2;
	}
	MashCount = 0;
	return 1;
}

void ANMWrestler::ReturnToLying(int32 Posture)
{
	// Back into the lying state past its first step: the count, the timer, the mashing and the slow get-up roll belong to a real knock-down.
	if (Posture >= 20 && Posture <= 47)
	{
		DownPosture = Posture;
		bDownFaceUp = (DownPosture & 1) == 0;
	}
	WalkDir = -1;
	SetState(ENMState::Down);
	DownStep = 2;
	PlayLyingLoop();
}

void ANMWrestler::PlayLyingLoop()
{
	int32 Loop = LyingAnimOf(DownPosture);
	if (DownPosture == 46) Loop = 0x30E8;
	if (DownPosture == 47) Loop = 0x30E9;
	UAnimMontage* Anim = NMAnim(Loop);
	PlayAnim(Anim ? Anim : NMAnim(LyingAnimOf(bDownFaceUp ? 20 : 21)), true, 1);
}

void ANMWrestler::GoDown(int32 Posture)
{
	DownPosture = (Posture >= 20 && Posture <= 47) ? Posture : 46;
	bDownFaceUp = (DownPosture & 1) == 0;
	WalkDir = -1;
	++DownCount;
	if (bHeavyDown)
	{
		LastDamage = 180.f;
	}
	DownTimer = DownTime();
	static const int32 ProbeDownMin = [] { int32 N = 0; FParse::Value(FCommandLine::Get(), TEXT("NMDownMin="), N); return N; }();
	DownTimer = FMath::Max(DownTimer, ProbeDownMin);   // -NMDownMin=<updates> keeps a downed wrestler down that long
	MashCount = 0;
	MashCooldown = 2;
	SetState(ENMState::Down);
	DownStep = 2;
	if (bFreezeRequest)
	{
		bFreezeRequest = false;
		bDownFrozen = true;
		bCrawlAlternate = true;
	}
	// The slow get-up roll, never at SPECIAL, frozen, after the decision, sitting or KO'd. The successes alternate.
	const ANMReferee* Ref = Referee();
	const bool bSittingUp = DownPosture == 44 || DownPosture == 45;
	if (!bDownFrozen && !(Ref && Ref->InputsLocked()) && !bSittingUp && !bHeavyDown && !IsSpecial())
	{
		const int32 Tens = (100 - FMath::RoundToInt(Spirit)) / 40;
		const int32 P = int32(float(Tens) / (HealthForRolls() >= 128.f ? 32.f : 16.f) * 1000.f);
		if (P > 0 && FMath::RandRange(0, 999) <= P)
		{
			bCrawlRequest = !bCrawlAlternate;
			bCrawlAlternate = !bCrawlAlternate;
		}
	}
	PlayLyingLoop();
	LastAction = FString::Printf(TEXT("down (%d upd)"), DownTimer);
}

void ANMWrestler::StepDown(const FNMPadFrame& Pad)
{
	if (DownStep >= 4)
	{
		if (DownStep == 4)
		{
			const int32 P = CommitAnimEnd();
			if (P >= 20 && P <= 47)
			{
				DownPosture = P;
				bDownFaceUp = (P & 1) == 0;
			}
			DownStep = 5;
		}
		else if (DownStep == 5)
		{
			PlayAnim(NMAnim(bDownFaceUp ? 0x2F82 : 0x2F83), false, 6);
			LastAction = TEXT("crawling to his knees");
			DownStep = 6;
		}
		else if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
	if (DownStep == 2)
	{
		if (bCrawlRequest)
		{
			bCrawlRequest = false;
			DownStep = 4;
			return;
		}
		if (DownPosture == 46 || DownPosture == 47)
		{
			PlayAnim(NMAnim(LyingAnimOf(DownPosture == 46 ? 20 : 21)), true, 6);
		}
		DownStep = 3;
		return;
	}
	if (RumbleDown())
	{
		return;
	}
	if (Opponent && Opponent->State == ENMState::Taunt && Opponent->bTauntPause)
	{
		return;
	}
	if (bDownFrozen)
	{
		const bool bOppRunning = Opponent && ((Opponent->State == ENMState::Run && Opponent->RunStep != 3) || Opponent->State == ENMState::Ropes);
		if (!bOppRunning)
		{
			bDownFrozen = false;
		}
		return;
	}
	DownTimer -= 1;
	if (MashTick(Pad) == 1)
	{
		DownTimer -= 1;
	}
	if (bRollingAway)
	{
		if (AnimAtLastFrame())
		{
			bRollingAway = false;
			const int32 P = CommitAnimEnd();
			GoDown(P >= 20 && P <= 47 ? P : DownPosture);
		}
		return;
	}
	if (DownTimer < 0)
	{
		if (AnalogDeflected(Pad))
		{
			DownTimer = 0;
			return;
		}
		if (Opponent && Opponent->State == ENMState::Dive && Opponent->bDiveLying && Opponent->DiveStep == 2 && !Opponent->bDiveOutOfRange)
		{
			Opponent->bDiveEscape = true;
			DownTimer = 0;
			return;
		}
		StartGetUp(true);
	}
}

FVector2D ANMWrestler::LyingBodyPoint(const FVector2D& From) const
{
	FVector2D Centre;
	ShapeRadius(FVector2D(1.f, 0.f), Centre);
	if (!Mesh->GetSkeletalMeshAsset())
	{
		return Centre;
	}
	auto Bone = [this](const TCHAR* Name)
	{
		const FName N(Name);
		const FVector L = NM::DrawnToGame(FVector(Mesh->GetBoneIndex(N) != INDEX_NONE ? Mesh->GetBoneLocation(N) : Mesh->GetBoneLocation(*FString(Name).Replace(TEXT("."), TEXT("_")))));
		return FVector2D(L.X, L.Y);
	};
	const FVector2D Head = Bone(TEXT("head")), Feet = (Bone(TEXT("foot.L")) + Bone(TEXT("foot.R"))) * 0.5f;
	const FVector2D Seg = Head - Feet;
	const float T = Seg.SizeSquared() > 1.f ? FMath::Clamp(FVector2D::DotProduct(From - Feet, Seg) / Seg.SizeSquared(), 0.f, 1.f) : 0.5f;
	return Feet + Seg * T;
}

bool ANMWrestler::TryGroundStrike()
{
	if (!Opponent || !(Opponent->F80 & 8) || !SameArea())
	{
		return false;
	}
	const FVector2D Me = PelvisWorld();
	FVector2D Centre;
	float Radius = 0.f;
	Opponent->LyingEllipse(Me, Centre, Radius);
	if (FVector2D::Distance(Me, Centre) >= 120.f + Radius || FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, DirYaw(Centre - Me))) >= NM::AngleToDeg(0x155))
	{
		return false;
	}
	if (HeldObject)
	{
		return TryWeaponStrike(3, true);
	}
	const int32 P = Opponent->DownPosture;
	const int32 GroundSlot = P == 44 ? 0xD5 : P == 45 ? 0xD6 : ((P & 1) ? 0xD2 : 0xD1);
	const FNMMoveRow* GroundRow = FindMoveBySlot(GroundSlot);
	UAnimMontage* Anim = GroundRow ? GroundRow->AttackerMontage.Get() : nullptr;
	if (!Anim)
	{
		return false;
	}
	CurMove = *GroundRow;
	bHitDone = false;
	bGroundStrike = true;
	WalkDir = -1;
	SetState(ENMState::Strike);
	PlayAnim(Anim, false, 3);
	int32 First = 0, Last = 0;
	if (NMNotifies::FindWindow(Anim, ENMWindow::Active, First, Last))
	{
		Opponent->DownTimer += Last;
	}
	LastAction = FString::Printf(TEXT("ground: %s"), *GroundRow->MoveName);
	return true;
}

void ANMWrestler::ReceiveGroundHit(ANMWrestler* Attacker, int32 AttackerFramesLeft, const FNMMoveRow& Hit)
{
	if (Bodies.Num() > 2 && Attacker && Attacker != this && Attacker != Opponent && Attacker->PartnerBody() != this)
	{
		Opponent = Attacker;
	}
	if (Attacker && Attacker != this)
	{
		CreditSlot = Attacker->Slot;
	}
	const float Dmg = ApplyHit(Attacker, Hit);
	SpecialHitDamage += Dmg;
	++SpecialHits;
	DownTimer -= FMath::Max(0, 30 - AttackerFramesLeft);
	bDownReact = true;
	SetState(ENMState::HitReact);
	LastAction = TEXT("hit while down");
	const int32 Cur = CurAnimId();
	if ((Cur >= 0x324D && Cur <= 0x3264) || StyleLoops.Contains(CurAnim))
	{
		PlayDownHitAnim(Attacker, Hit.Slot);
		return;
	}
	CommitAnimEnd();
	int32 P0 = -1;
	NMNotifies::FindEvent(CurAnim, ENMEvent::Posture, P0);
	if (P0 >= 20 && P0 <= 47)
	{
		PlayNM(LyingAnimOf(P0), 1);
	}
	bDownHitStep1 = true;
	DownHitSlot = Hit.Slot;
}

void ANMWrestler::PlayDownHitAnim(ANMWrestler* Attacker, int32 HitSlot)
{
	int32 Anim;
	bStayedUp = false;
	bDownHitStep1 = false;
	if (DownPosture == 44 || DownPosture == 45)
	{
		// Sitting / all fours: only the bare-handed ground strike rolls to stay up, by the hits taken; else knocked flat. +1 when the
		// attacker's pelvis is behind him.
		const bool bState61 = Attacker && Attacker->State == ENMState::Strike && !Attacker->bWeaponSwing
			&& (HitSlot == 0xD1 || HitSlot == 0xD2 || HitSlot == 0xD5 || HitSlot == 0xD6);
		if (bState61 && SpecialHits < 5)
		{
			const int32 P = SpecialHitDamage <= 3.f ? 900 : SpecialHitDamage <= 6.f ? 500 : SpecialHitDamage <= 9.f ? 200 : 0;
			bStayedUp = FMath::RandRange(0, 999) < P;
		}
		if (!bStayedUp)
		{
			SpecialHitDamage = 0.f;
			SpecialHits = 0;
		}
		const bool bOther = Attacker && FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, DirYaw(Attacker->PelvisWorld() - PelvisWorld()))) > 90.f;
		Anim = (bStayedUp ? (DownPosture == 44 ? 0x2FBA : 0x2FD3) : (DownPosture == 44 ? 0x2FAC : 0x2FC5)) + (bOther ? 1 : 0);
	}
	else
	{
		SpecialHitDamage = 0.f;
		SpecialHits = 0;
		const int32 K = LastDamage >= 31.f ? 2 : LastDamage >= 11.f ? 1 : 0;
		Anim = ((DownPosture & 1) ? 0x3268 : 0x3265) + K;
	}
	PlayAnim(NMAnim(Anim), false, 6);
}

void ANMWrestler::ResolveBodies(ANMWrestler* A, ANMWrestler* B, const UNMEngineConfig* Config)
{
	// No Mercy has no global ring clamp: each state runs its own world collision.
}

void ANMWrestler::UpdatePresentation(float Alpha, float DeltaSeconds)
{
	if (bReplayPose)
	{
		return;
	}
	NM::FRingScope RingScope(Ring);
	// PrevGround is saved before either wrestler updates, so a ring-collision push is spread over the update like any other move.
	const FVector2D G = FMath::Lerp(PrevGround, Ground, Alpha);
	const float Z = FMath::Lerp(PrevBaseZ, BaseZ(), Alpha) + CageDrawnOffset();
	const float Yaw = PrevFacing + FMath::FindDeltaAngleDegrees(PrevFacing, Facing) * Alpha;
	// Presented in NM's drawn space: (-x, y, z), the root turned by -(facing + 180).
	FTransform NewActor = DrawnActorTransform(G, Z, Yaw);
	if (State != ENMState::Ladder || !bOnLadder)
	{
		LadderLeanQ = PrevLadderLeanQ = FQuat::Identity;
	}
	else
	{
		const FQuat Lean = FQuat::Slerp(PrevLadderLeanQ, LadderLeanQ, Alpha);
		if (!Lean.IsIdentity(1.e-4f))
		{
			NewActor.SetRotation((NM::Frame().bIdentity ? Lean : NM::Frame().Quat() * Lean * NM::Frame().Quat().Inverse()) * NewActor.GetRotation());
		}
	}
	if (bBlendCorrectionPending && AnimInst)
	{
		// The actor is still where the outgoing pose was shown: carry that pose into the new placement.
		bBlendCorrectionPending = false;
		const FTransform Rel = Mesh->GetRelativeTransform();
		AnimInst->SetBlendFromCorrection(Rel * GetActorTransform() * NewActor.Inverse() * Rel.Inverse());
	}
	SetActorLocationAndRotation(NewActor.GetLocation(), NewActor.GetRotation());

	if (AnimInst && CurAnim)
	{
		const int32 Len = AnimLengthFrames(CurAnim);
		float Frame = float(ShownFrame) + Alpha;
		// A non-looping anim holds its last frame; a loop glides from its last frame toward frame 0 like every other frame pair.
		const float Wrap = (bAnimLoop && Len > 1 && Frame > float(Len - 1)) ? FMath::Clamp(Frame - float(Len - 1), 0.f, 1.f) : 0.f;
		Frame = FMath::Min(Frame, float(Len - 1));
		AnimInst->SetTime(Frame / NM::FrameRate, Wrap, bLoopWrapAnchored);
		// The look yaw is a game-space turn; NM's head record shows it mirrored in the drawn model, toward the opponent on screen.
		AnimInst->SetHeadLook(bLookEnabled, FMath::Lerp(PrevLookPitch, LookPitch, Alpha), NM::GameToDrawnTurn(FMath::Lerp(PrevLookYaw, LookYaw, Alpha)));
		AnimInst->TickBlend(DeltaSeconds);
	}
}

FTransform ANMWrestler::DrawnActorTransform(const FVector2D& G, float Z, float GameYaw)
{
	return FTransform(FRotator(0.f, NM::GameToDrawnYaw(GameYaw), 0.f), NM::GameToDrawn(FVector(G.X, G.Y, Z)));
}

namespace
{
	/** Shadowed joints: bone, end bone (the part's far end), width, factor. The game uses the part mesh's centroid and bounds instead. */
	struct FNMShadowDef { const TCHAR* Bone; const TCHAR* End; float Width; float Factor; int32 Type; };
	const FNMShadowDef ShadowDefs[] = {
		{ TEXT("abdomen"), TEXT("neck"), 28.f, 1.87f, 4 },
		{ TEXT("head"), nullptr, 14.f, 1.87f, 2 },
		{ TEXT("thigh.L"), TEXT("shin.L"), 17.f, 1.45f, 2 }, { TEXT("thigh.R"), TEXT("shin.R"), 17.f, 1.45f, 2 },
		{ TEXT("shin.L"), TEXT("foot.L"), 16.f, 2.1f, 2 }, { TEXT("shin.R"), TEXT("foot.R"), 16.f, 2.1f, 2 },
		{ TEXT("foot.L"), nullptr, 13.f, 1.87f, 3 }, { TEXT("foot.R"), nullptr, 13.f, 1.87f, 3 },
		{ TEXT("upper_arm.L"), TEXT("forearm.L"), 14.f, 2.0f, 2 }, { TEXT("upper_arm.R"), TEXT("forearm.R"), 14.f, 2.0f, 2 },
		{ TEXT("forearm.L"), TEXT("hand.L"), 12.f, 1.85f, 2 }, { TEXT("forearm.R"), TEXT("hand.R"), 12.f, 1.85f, 2 },
		{ TEXT("hand.L"), TEXT("fingers.L"), 11.f, 1.87f, 2 }, { TEXT("hand.R"), TEXT("fingers.R"), 11.f, 1.87f, 2 },
	};
}

void ANMWrestler::CreateShadows()
{
	UStaticMesh* Quad = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, NMPaths::ShadowMaterial);
	if (!Quad || !Mat || ShadowParts.Num())
	{
		return;
	}
	for (int32 i = 0; i < UE_ARRAY_COUNT(ShadowDefs); ++i)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("Shadow_%s"), ShadowDefs[i].Bone));
		C->SetStaticMesh(Quad);
		C->SetMaterial(0, Mat);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->SetUsingAbsoluteScale(true);
		C->SetupAttachment(Root);
		C->RegisterComponent();
		ShadowParts.Add(C);
	}
}

void ANMWrestler::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	NM::FRingScope RingScope(Ring);
	// -NMLogPose: logs the rendered body every frame.
	static const bool bLogPose = FParse::Param(FCommandLine::Get(), TEXT("NMLogPose"));
	if (bLogPose && Mesh->GetSkeletalMeshAsset())
	{
		// Logged in game space, comparable with the logic's own lines.
		const FVector P = NM::DrawnToGame(FVector(Mesh->GetBoneLocation(TEXT("pelvis")))), H = NM::DrawnToGame(FVector(Mesh->GetBoneLocation(TEXT("head"))));
		float Low = TNumericLimits<float>::Max(), Reach = 0.f;
		FVector LowAt = FVector::ZeroVector;
		for (int32 B = 0; B < Mesh->GetNumBones(); ++B)
		{
			const FVector J = NM::Frame().WorldToLocal(FVector(Mesh->GetBoneLocation(Mesh->GetBoneName(B))));
			if (Mesh->GetBoneName(B) != TEXT("root"))
			{
				if (J.Z < Low)
				{
					Low = float(J.Z);
					LowAt = J;
				}
				Reach = FMath::Max(Reach, float(FMath::Max(FMath::Abs(J.X), FMath::Abs(J.Y))));
			}
		}
		// seen: frames since the mesh was last drawn (a gap = culled). REPLAY: the body shows a replay record, not the logic pose.
		// hips: the game-space yaw of the rendered hip line, the body's real orientation.
		FVector TL, TR;
		const float Hips = NM::BoneGame(Mesh, TEXT("thigh.L"), TL) && NM::BoneGame(Mesh, TEXT("thigh.R"), TR)
			? DirYaw(FVector2D(TL.X - TR.X, TL.Y - TR.Y)) : 0.f;
		UE_LOG(LogNMWrestler, Log, TEXT("NMPOSE %s u%d f%d %s yaw %.1f pelvis %.1f %.1f %.1f head %.1f %.1f %.1f seen %.3f low %.1f reach %.1f hips %.1f %s%s lowat %.1f %.1f"), *Row.DisplayName,
			CurrentUpdate, AnimFrame, *GetAnimName().ToString(), NM::DrawnToGameYaw(GetActorRotation().Yaw), P.X, P.Y, P.Z, H.X, H.Y, H.Z,
			GetWorld()->GetTimeSeconds() - Mesh->GetLastRenderTimeOnScreen(), Low, Reach, Hips, *UEnum::GetValueAsString(State),
			bReplayPose ? TEXT(" REPLAY") : bReplayPoseEnded ? TEXT(" REPLAY-END") : TEXT(""), LowAt.X, LowAt.Y);
		if (!bReplayPose)
		{
			bReplayPoseEnded = false;
		}
	}
}

void ANMWrestler::UpdateShadows()
{
	if (!ShadowParts.Num() || !Mesh->GetSkeletalMeshAsset())
	{
		return;
	}
	auto Bone = [this](const TCHAR* Name)
	{
		// glTF "thigh.L" may arrive as "thigh_L"
		const FName N(Name);
		return Mesh->GetBoneIndex(N) != INDEX_NONE ? Mesh->GetBoneLocation(N) : Mesh->GetBoneLocation(*FString(Name).Replace(TEXT("."), TEXT("_")));
	};
	NM::FRingScope RingScope(Ring);
	const float Z = BaseZ() + NM::Frame().Origin.Z + 0.3f;
	for (int32 i = 0; i < ShadowParts.Num(); ++i)
	{
		const FNMShadowDef& D = ShadowDefs[i];
		const FVector J = Bone(D.Bone);
		FVector O = J, E = J;
		if (D.End)
		{
			E = Bone(D.End);
			O = (J + E) * 0.5f;
		}
		else if (D.Type == 2)
		{
			const FVector Up = (J - Bone(TEXT("neck"))).GetSafeNormal();
			O = J + Up * 3.f;
			E = J + Up * 17.f;
		}
		const FVector2D OE(E.X - O.X, E.Y - O.Y);
		const float S = FMath::Max(FMath::TruncToFloat(OE.Size() * D.Factor), D.Width);
		const float Yaw = OE.IsNearlyZero() ? 0.f : FMath::RadiansToDegrees(FMath::Atan2(OE.Y, OE.X));
		UStaticMeshComponent* C = ShadowParts[i];
		C->SetWorldLocationAndRotation(FVector(O.X, O.Y, Z), FRotator(0.f, Yaw, 0.f));
		C->SetWorldScale3D(FVector(S / 64.f, D.Width / 64.f, 1.f));
	}
}

FVector2D ANMWrestler::PelvisWorld() const
{
	return Ground + LocalToWorld(PelvisGround(CurAnim, float(AnimFrame) / NM::FrameRate), Facing);
}

bool ANMWrestler::IsLyingShape() const
{
	return (F80 & 8) != 0 || (State == ENMState::Down && (DownStep < 4 || DownStep > 6)) || (State == ENMState::GetUp && GetUpPhase == 0) || (State == ENMState::HitReact && bDownReact)
		|| State == ENMState::GroundVictim || State == ENMState::RolledOver
		|| State == ENMState::Grappled
		|| State == ENMState::MoveVictim || State == ENMState::HoldVictim
		|| State == ENMState::DoubleTeamLead || State == ENMState::DoubleTeamJoin || State == ENMState::DoubleTeamVictim;
}

void ANMWrestler::BodySpan(FVector2D& Centre, FVector2D& Axis, float& HalfLen) const
{
	// func_8012E578: the longest of four pairs of joint spans, feet or hands to pelvis or head, on the pose of the last update
	if (SpanUpdate != CurrentUpdate)
	{
		SpanUpdate = CurrentUpdate;
		static const int32 Joints[6] = { 1, 5, 8, 9, 15, 17 };
		FVector2D J[6];
		for (int32 i = 0; i < 6; ++i)
		{
			FVector P;
			J[i] = PosedJoint(Joints[i], P) ? FVector2D(P) - BeginGround : PelvisWorld() - Ground;
		}
		const FVector2D &Pelvis = J[0], &Head = J[1], &FootL = J[2], &HandL = J[3], &FootR = J[4], &HandR = J[5];
		FVector2D S1 = Head - FootR, S2 = Head - FootL;
		FVector2D From = (FootL + FootR) * 0.5f;
		if (S1.Size() + S2.Size() <= (Pelvis - FootR).Size() + (Pelvis - FootL).Size())
		{
			S1 = Pelvis - FootR;
			S2 = Pelvis - FootL;
		}
		auto Longer = [&](const FVector2D& A, const FVector2D& B)
		{
			if (A.Size() + B.Size() > S1.Size() + S2.Size())
			{
				S1 = A;
				S2 = B;
				From = (HandL + HandR) * 0.5f;
			}
		};
		Longer(FootR - HandR, FootL - HandL);
		Longer(Head - HandR, Head - HandL);
		SpanHalf = FMath::Max(29.7f, float(S1.Size() + S2.Size()) * 0.25f);
		const float Yaw2 = DirYaw(S2);
		SpanAxis = YawDir(FRotator::NormalizeAxis(Yaw2 + 0.5f * FMath::FindDeltaAngleDegrees(Yaw2, DirYaw(S1))));
		SpanCentre = From + SpanAxis * SpanHalf;
	}
	Centre = SpanCentre + Ground;
	Axis = SpanAxis;
	HalfLen = SpanHalf;
}

float ANMWrestler::ShapeRadius(const FVector2D& Dir, FVector2D& OutCentre) const
{
	// Standing: a circle of 33 on the pelvis. Lying or held: an ellipse of half-width 36 along the foot-to-head span.
	OutCentre = PelvisWorld();
	if (!IsLyingShape() || !Mesh->GetSkeletalMeshAsset())
	{
		return 33.f;
	}
	FVector2D Axis;
	float HalfLen = 0.f;
	constexpr float HalfWid = 36.f;
	BodySpan(OutCentre, Axis, HalfLen);
	if (Axis.IsNearlyZero())
	{
		return HalfWid;
	}
	const float A = FVector2D::DotProduct(Dir, Axis), B = FVector2D::DotProduct(Dir, FVector2D(-Axis.Y, Axis.X));
	return 1.f / FMath::Sqrt(A * A / (HalfLen * HalfLen) + B * B / (HalfWid * HalfWid));
}

bool ANMWrestler::IsStrikeTarget() const
{
	const int32 F = FMath::Max(AnimFrame, 1);
	int32 First = 0, Last = -1;
	if (NMNotifies::FindWindow(CurAnim, ENMWindow::Invulnerable, First, Last) && F >= First && F <= Last)
	{
		return false;
	}
	int32 DownFrom = 255;
	return !(NMNotifies::FindEvent(CurAnim, ENMEvent::DownFrame, DownFrom) && F >= DownFrom);
}

float ANMWrestler::PushDivisor() const
{
	if (!Opponent)
	{
		return 0.f;
	}
	bool bGroundHandled = false;
	const float GroundDiv = GroundPushDivisor(bGroundHandled);
	if (bGroundHandled)
	{
		return GroundDiv;
	}
	switch (State)
	{
	case ENMState::GrappleStart:
		return bTauntLatch && bStrikeLatch ? 0.f : 4.f;
	case ENMState::Idle: case ENMState::Walk: case ENMState::Block:
	case ENMState::Dazed: case ENMState::GrappleBreak:
		return 4.f;
	case ENMState::Stomp:
		return 0.f;
	case ENMState::OverTop:
		return (TransitStep == 3 && AnimFrame >= 22) || TransitStep == 4 ? 8.f : 0.f;
	case ENMState::Taunt:
		// A taunter is pushed out of a lying body on these steps only.
		return TauntStep == 1 || TauntStep == 3 || TauntStep == 7 ? 4.f : 0.f;
	case ENMState::HitReact:
		return bDownReact ? 0.f : 4.f;
	case ENMState::Down: case ENMState::Recover:
		return 0.f;
	case ENMState::CornerDazed:
		return CornerStep == 4 ? 4.f : 0.f;
	case ENMState::GetUp:
		return GetUpPhase == 0 ? 8.f : 4.f;
	case ENMState::Run:
		if (RunStep == 4)
		{
			// A lying contact is hurdled, not pushed.
			return (Opponent->State == ENMState::Down || Opponent->IsLyingShape()) ? 0.f : 4.f;
		}
		if (RunStep == 5)
		{
			return 12.f;
		}
		return (RunStep == 3 || RunStep == 23 || RunStep == 6 || RunStep == 13) ? 4.f : 0.f;
	case ENMState::RunEntry:
		if (EntryKind == 9)
		{
			// A lying contact is not pushed until frame 14.
			return (Opponent->State == ENMState::Down || Opponent->IsLyingShape()) ? (AnimFrame >= 14 ? 8.f : 0.f) : 4.f;
		}
		return 0.f;
	case ENMState::Apron:
		return ApronStep <= 2 ? 4.f : 0.f;
	case ENMState::Bump:
		return 4.f;
	case ENMState::Hunched:
		return 4.f;
	case ENMState::PickUp:
		return Opponent->State != ENMState::PickedUp && (PickStep == 3 || PickStep == 4 || PickStep == 5 || PickStep == 7) ? 4.f : 0.f;
	case ENMState::PickedUp:
		return Opponent->State != ENMState::PickUp && (PickStep == 2 || PickStep == 3 || PickStep == 4 || PickStep == 6) ? 4.f : 0.f;
	case ENMState::CornerPull:
		return PullAnimId != 0x2F2D && Opponent->State != ENMState::CornerPulled && PullStep == 1 ? 4.f : 0.f;
	case ENMState::CornerPulled:
		return Opponent->State != ENMState::CornerPull && PullStep == 1 ? 4.f : 0.f;
	case ENMState::CatchAttempt:
		return 2.f;
	case ENMState::CounterStance:
		return 0.f;
	case ENMState::Evade:
	{
		int32 D3 = 0, D4 = -1;
		return (NMNotifies::FindWindow(CurAnim, ENMWindow::Active, D3, D4) && AnimFrame > D4) ? 4.f : 0.f;
	}
	case ENMState::Strike:
	{
		if (CurMove.Grapple == ENMGrapple::StrikeCounter && CurMove.Slot == 0xCD && !bWeaponSwing)
		{
			return 4.f;
		}
		if (bCornerBoot)
		{
			return 0.f;
		}
		int32 D3 = 0, D4 = -1;
		NMNotifies::FindWindow(CurAnim, ENMWindow::Active, D3, D4);
		if (bGroundStrike)
		{
			const bool bLying = Opponent->IsLyingShape();
			if (bLying && AnimFrame < D4 && (Opponent->F80 & 0x10) && !bWeaponSwing)
			{
				return 4.f;   // a sitting body or one on all fours pushes him off at once
			}
			return bLying ? (AnimFrame > D4 ? 8.f : 0.f) : 4.f;
		}
		return (CurMove.Grapple == ENMGrapple::StrikeWeak || CurMove.Grapple == ENMGrapple::CrouchStrike || AnimFrame <= D4) ? 2.f : 4.f;
	}
	case ENMState::Dive:
		if (bRopeOutside && !bRopeOutsideDive)
		{
			return 4.f;
		}
		if (bApronRunDive || bSpringboard || bApronDiveIn || bRingDive || (bRopeOutside && DiveStep >= 3))
		{
			int32 F = 0, L = -1;
			if (!NMNotifies::FindWindow(CurAnim, ENMWindow::Active, F, L) || AnimFrame <= L)
			{
				return 0.f;
			}
			const int32 Nf = FMath::Max(1, AnimLengthFrames(CurAnim));
			return 8.f * float(FMath::Max(0, Nf - AnimFrame)) / float(FMath::Max(1, Nf - L)) + 6.f;
		}
		if (DiveStep >= 3)
		{
			const int32 Nf = FMath::Max(1, AnimLengthFrames(CurAnim));
			return 8.f * float(FMath::Max(0, Nf - AnimFrame)) / float(Nf) + 6.f;
		}
		return 0.f;
	case ENMState::MoveAttacker: case ENMState::MoveVictim:
	{
		if (bTopGrab)
		{
			return 0.f;
		}
		if (bShovePair && State == ENMState::MoveAttacker)
		{
			return 0.f;
		}
		// No push while the partner is in the paired state, up to this anim's pair-push frame.
		const ENMState O = Opponent->State;
		const bool bPartnerPaired = O == ENMState::MoveAttacker || O == ENMState::MoveVictim || O == ENMState::Grappled;
		int32 Limit = 255;
		NMNotifies::FindEvent(CurAnim, ENMEvent::PairPush, Limit);
		return (bPartnerPaired && AnimFrame <= Limit) ? 0.f : 4.f;
	}
	default:
		return 0.f;
	}
}

void ANMWrestler::LadderPush(float Divisor)
{
	// An upright resting ladder pushes like a body circle of radius 60, for a wrestler near its ground height and not on the apron.
	ANMObject* L = Props ? Props->GetLadder() : nullptr;
	if (!L || L->GetHolder() || (L->GetFlags() & (0x0104 | ANMObject::FlagTopple)) != 0x0104 || Location == ENMLocation::Apron || bOnLadder)
	{
		return;
	}
	const FVector LP = L->GetObjectLocation();
	if (FMath::Abs((LP.Z - 126.f) - BaseZ()) >= 150.f)
	{
		return;
	}
	const FVector2D Between = FVector2D(LP) - PelvisWorld();
	const FVector2D Dir = Between.IsNearlyZero() ? YawDir(Facing) : Between.GetSafeNormal();
	FVector2D MeC;
	const float R = ShapeRadius(Dir, MeC) + 60.f;
	const float Overlap = R - FVector2D::Distance(MeC, FVector2D(LP));
	if (Overlap <= 0.f)
	{
		return;
	}
	LadderTouched = L;
	BodyTouch = 106;
	const FVector2D Away = FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, DirYaw(Dir))) <= 45.f ? -YawDir(Facing) : -Dir;
	float Amount = Overlap / Divisor;
	if (Amount >= 15.f)
	{
		Amount = 7.5f;
	}
	Ground += Away * Amount;
}

void ANMWrestler::BodyPush(float Divisor)
{
	if (Divisor > 0.f)
	{
		LadderPush(Divisor);
	}
	if (Bodies.Num() > 2 && Divisor > 0.f)
	{
		BodyPushAll(Divisor);
		return;
	}
	PushAgainst(Opponent, Divisor);
}

void ANMWrestler::PushAgainst(ANMWrestler* Other, float Divisor)
{
	if (!Other || Divisor <= 0.f || Location != Other->Location)
	{
		return;
	}
	auto Airborne = [](const ANMWrestler* W)
	{
		int32 First = 0, Last = -1;
		return W->State == ENMState::Dive && W->DiveStep >= 2 && NMNotifies::FindWindow(W->CurAnim, ENMWindow::Active, First, Last)
			&& W->AnimFrame < First;
	};
	if (Airborne(Other))
	{
		return;
	}
	FVector2D MeC, OtherC;
	const FVector2D Between = (Other->PelvisWorld() - PelvisWorld());
	const FVector2D Dir = Between.IsNearlyZero() ? YawDir(Facing) : Between.GetSafeNormal();
	const float R = ShapeRadius(Dir, MeC) + Other->ShapeRadius(-Dir, OtherC) + (Other->IsLyingShape() ? 20.f : 0.f);
	const float Overlap = R - FVector2D::Distance(MeC, OtherC);
	if (Overlap <= 0.f)
	{
		return;
	}
	BodyTouch = Other->Slot;
	const FVector2D Away = FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, DirYaw(Dir))) <= 45.f ? -YawDir(Facing) : -Dir;
	float Amount = Overlap / Divisor;
	if (Amount >= 15.f)
	{
		Amount = 7.5f;
	}
	Ground += Away * Amount;
}

void ANMWrestler::StartHoldPart()
{
	if (CurMove.Continuation == 2)
	{
		StartPinPart();
		return;
	}
	HoldBits = 0;
	bCarry = Opponent->bCarry = bCarryPart1;
	bCarryPart1 = Opponent->bCarryPart1 = false;
	SetState(ENMState::HoldAttacker, ENMSet::PairRerun);
	PlayAnim(CurMove.LoopAttackerMontage.Get(), true, bCarry ? 3 : 1);
	Opponent->EnterHoldVictim(this);
	LastAction = FString::Printf(TEXT("%s (%s)"), *CurMove.MoveName, CurMove.Continuation == 2 ? TEXT("pin") : TEXT("hold"));
}

void ANMWrestler::EnterHoldVictim(ANMWrestler* Attacker)
{
	if (PendingDamage > 0.f)
	{
		ApplyHit(Attacker, CurMove, false);
		PendingDamage = 0.f;
	}
	SetState(ENMState::HoldVictim, ENMSet::PairRerun);
	HoldTick = 0;
	PlayAnim(CurMove.LoopReceiverMontage.Get(), true, bCarry ? 3 : 1);
	EscapeTimer = IsSpecial() ? 60 : FMath::Max(0, (300 + FMath::RoundToInt(Attacker->Spirit) / 2 - (FMath::RoundToInt(Condition) + FMath::RoundToInt(Spirit) / 4)) / 2);
	if (CurMove.Continuation == 2)
	{
		EscapeTimer = FMath::Max(EscapeTimer, 15);
	}
	MashCount = 0;
	MashCooldown = 2;
	LastAction = FString::Printf(TEXT("held (%d upd)"), EscapeTimer);
}

void ANMWrestler::StepHoldVictim(const FNMPadFrame& Pad, float CameraYawDeg)
{
	if (bTos)
	{
		StepTestOfStrength(Pad);
		return;
	}
	BreakTableAtDamageFrame();
	if (CurMove.Continuation == 2)
	{
		StepPinVictim(Pad);
		return;
	}
	if (bCarry)
	{
		StepCarryVictim();
		return;
	}
	EscapeTimer -= 1;
	if (MashTick(Pad) == 1)
	{
		EscapeTimer -= 1;
	}
	if (EscapeTimer < 0 && AnalogDeflected(Pad))
	{
		EscapeTimer = 0;
	}
	ANMWrestler* Att = Opponent;
	if (!Att || CurMove.Continuation != 1)
	{
		return;
	}
	if (++HoldTick >= 31)
	{
		HoldTick = 0;
		FNMMoveRow Tick;
		Tick.Damage = CurMove.HoldDamage;
		Tick.SpiritAttacker = CurMove.HoldSpiritAttacker;
		Tick.SpiritVictim = CurMove.HoldSpiritVictim;
		Tick.OffencePart = CurMove.HoldOffencePart;
		Tick.DefencePart = CurMove.HoldDefencePart;
		Tick.PartDamage = CurMove.HoldPartDamage;
		if (Tick.Damage > 0.f || Tick.PartDamage.Num())
		{
			ApplyHit(Att, Tick, false);
		}
		const int32 Part = FMath::Clamp(CurMove.HoldDefencePart, 0, 4);
		if (CurMove.bSubmission && !Att->bHoldStick && (Att->HoldBits & 0x1F) == 0 && Spirit < 91.f && BodyPart[Part] <= 0.f)
		{
			Att->HoldBits |= 8;
			if (SubmissionCounts(Att))
			{
				Att->HoldBits |= 0x400;
			}
			LastAction = TEXT("submits!");
		}
	}
	// Rope crawl: any press drags the pair toward the nearest rope, only with the attacker in the ring; a hold outside would
	// drift toward the barricade.
	constexpr int32 CrawlMask = MaskABLR | int32(ENMButton::CUp) | int32(ENMButton::CDown) | int32(ENMButton::CLeft) | int32(ENMButton::CRight);
	if (CurMove.bRopeCrawl && (MatchRuleWord() & 0x2) && Att->Location == ENMLocation::Ring && (Pad.Pressed & CrawlMask) && (Att->HoldBits & 0x1F) == 0)
	{
		const FVector2D P = Ground;
		const FVector2D Dir = FMath::Abs(P.X) >= FMath::Abs(P.Y) ? FVector2D(P.X < 0.f ? -1.f : 1.f, 0.f) : FVector2D(0.f, P.Y < 0.f ? -1.f : 1.f);
		Ground += Dir * 2.5f;
		Att->Ground += Dir * 2.5f;
		// Right or left held turns the hold about 1 degree, the held man swinging round his attacker (func_80137B6C).
		const int32 Bits = DPadBits(Pad, CameraYawDeg);
		const float Turn = (Bits & 0x200) ? NM::AngleToDeg(0xB) : (Bits & 0x100) ? -NM::AngleToDeg(0xB) : 0.f;
		if (Turn != 0.f)
		{
			Facing = FRotator::NormalizeAxis(Facing + Turn);
			Att->Facing = FRotator::NormalizeAxis(Att->Facing + Turn);
			Ground = Att->Ground + (Ground - Att->Ground).GetRotated(Turn);
		}
	}
}

void ANMWrestler::StepHoldAttacker(const FNMPadFrame& Pad)
{
	if (bTos)
	{
		StepTestOfStrength(Pad);
		return;
	}
	BreakTableAtDamageFrame();
	if (CurMove.Continuation == 2)
	{
		StepPinAttacker(Pad);
		return;
	}
	if (!Opponent || Opponent->State != ENMState::HoldVictim)
	{
		bCarry = false;
		ToIdle();
		return;
	}
	if (bCarry)
	{
		StepCarryAttacker();
		return;
	}
	bHoldStick = AnalogDeflected(Pad);
	if ((HoldBits & 0x1F) == 0 && (Pad.WasPressed(ENMButton::R) || MatchNoCount()))
	{
		HoldBits |= 1;
	}
	if ((HoldBits & 0x1F) == 0 && Opponent->EscapeTimer < 0)
	{
		HoldBits |= 2;
	}
	if (CurMove.bRopeBreak && (HoldBits & 0x1F) == 0 && HoldRopeBreakAllowed())
	{
		TArray<FVector2D> J;
		Opponent->JointsAtFrame(Opponent->CurAnim, Opponent->AnimFrame, J);
		for (const FVector2D& P : J)
		{
			if (FMath::Abs(P.X) > NM::Ring().RopePlane || FMath::Abs(P.Y) > NM::Ring().RopePlane)
			{
				if (GuestRefMatch())
				{
					HoldBits |= 0x200;
					break;
				}
				HoldBits |= 4;
				Opponent->LastAction = TEXT("rope break!");
				OnHoldRopeBreak();
				break;
			}
		}
	}
	if (HoldBits & 8)
	{
		HoldBits = 8 | (HoldBits & 0x400);
	}
	if (HoldBits && (AnimAtLastFrame() || (HoldBits & 0x10)))
	{
		StartHoldExit(HoldBits);
	}
}

void ANMWrestler::StartHoldExit(int32 Bits)
{
	const bool bWin = (Bits & 8) != 0, bInterrupted = (Bits & 0x10) != 0;
	const TObjectPtr<UAnimMontage> A = bInterrupted ? CurMove.InterruptAttackerMontage : bWin ? CurMove.WinAttackerMontage : CurMove.ExitAttackerMontage;
	const TObjectPtr<UAnimMontage> V = bInterrupted ? CurMove.InterruptReceiverMontage : bWin ? CurMove.WinReceiverMontage : CurMove.ExitReceiverMontage;
	const int32 Blend = CurMove.Continuation == 2 ? 6 : 0;
	bInExit = true;
	PairAnim = A;
	PairBlend = Blend;
	SetState(ENMState::MoveAttacker, ENMSet::Same);
	ANMWrestler* V2 = Opponent;
	V2->CurMove = CurMove;
	V2->bInExit = true;
	V2->bCounterMove = false;
	V2->PairAnim = V;
	V2->PairBlend = Blend;
	V2->VictimStartUpdate = CurrentUpdate + 1;
	V2->bVictimAnimStarted = false;
	V2->bPastContact = false;
	V2->PendingDamage = CurMove.Damage > 0.f ? CurMove.Damage : 15.f;
	V2->SetState(ENMState::MoveVictim, ENMSet::Same);
	LastAction = (Bits & 8) ? (CurMove.Continuation == 2 ? TEXT("pinfall!") : TEXT("SUBMISSION!")) : (Bits & 1) ? TEXT("hold: release")
		: (Bits & 2) ? TEXT("hold: escaped") : (Bits & 4) ? TEXT("rope break") : TEXT("hold end");
	V2->HoldBits = Bits;
	V2->bSubmitCounts = (Bits & 8) && (Bits & 0x400);
}

namespace
{
	/** Anim joint k (1..19) to bone. */
	const TCHAR* JointBone[20] = { nullptr, TEXT("pelvis"), TEXT("abdomen"), TEXT("chest"), TEXT("neck"), TEXT("head"),
		TEXT("shin.L"), TEXT("thigh.L"), TEXT("foot.L"), TEXT("hand.L"), TEXT("fingers.L"), TEXT("forearm.L"), TEXT("upper_arm.L"),
		TEXT("shin.R"), TEXT("thigh.R"), TEXT("foot.R"), TEXT("forearm.R"), TEXT("hand.R"), TEXT("fingers.R"), TEXT("upper_arm.R") };
	constexpr uint32 MaskWhole = 0xFFFFE, MaskPelvis = 0x2, MaskStrike = 0x60CE;

	/** A collision plane: N points into the allowed side, D = dot(C, N) - Offset (inside positive); Along = half length. */
	struct FRingFaceDir { FVector2D N; int32 Axis; };
	const FRingFaceDir RingFaces[4] = { { FVector2D(-1.f, 0.f), 0x100 }, { FVector2D(1.f, 0.f), 0x200 }, { FVector2D(0.f, -1.f), 0x400 }, { FVector2D(0.f, 1.f), 0x800 } };
}

bool ANMWrestler::TryTestOfStrength()
{
	// VPW2: two grapples meeting in each other's contact window, not from behind, both healthy, both in or both out, once a match each.
	ANMWrestler* V = Opponent;
	if (!V || V->State != ENMState::GrappleAttempt || bApronGrab || bTosUsed || V->bTosUsed || IsBehindOpponent()
		|| Row.FighterType == ENMFighterType::Shoot || V->Row.FighterType == ENMFighterType::Shoot
		|| Location != V->Location || (Location != ENMLocation::Ring && Location != ENMLocation::Floor)
		|| Condition < 151.f || V->Condition < 151.f || !FindMoveBySlot(0x99) || !V->FindMoveBySlot(0x99))
	{
		return false;
	}
	int32 First = 0, Last = 0;
	if (!NMNotifies::FindWindow(V->CurAnim, ENMWindow::Active, First, Last) || V->AnimFrame < First - 2 || V->AnimFrame > Last)
	{
		return false;
	}
	bTosUsed = true;
	bSimulGrab = V->bSimulGrab = false;
	bBackGrapple = V->bBackGrapple = false;
	const FVector2D MyPelvis = PosedPelvis, VPelvis = V->PosedPelvis;
	TosHeading = DirYaw(VPelvis - MyPelvis);
	V->TosHeading = FRotator::NormalizeAxis(TosHeading + 180.f);
	PrevGround += MyPelvis - Ground;
	Ground = MyPelvis;
	V->PrevGround += VPelvis - V->Ground;
	V->Ground = VPelvis;
	TosSlide = (VPelvis + YawDir(TosHeading + 180.f) * 80.f - Ground) / 10.f;
	V->TosSlide = FVector2D::ZeroVector;
	TosTurn = FMath::FindDeltaAngleDegrees(Facing, TosHeading) / 10.f;
	V->TosTurn = FMath::FindDeltaAngleDegrees(V->Facing, V->TosHeading) / 10.f;
	for (ANMWrestler* W : { this, V })
	{
		W->CurMove = FNMMoveRow();
		W->bTos = true;
		W->TosStep = W->TosTimer = W->TosBits = W->TosScore = 0;
		W->HoldBits = 0;
		W->bInExit = false;
	}
	bTosPrimary = true;
	V->bTosPrimary = false;
	SetState(ENMState::HoldAttacker, ENMSet::Pair);
	V->SetState(ENMState::HoldVictim, ENMSet::Pair);
	LastAction = V->LastAction = TEXT("test of strength");
	UE_LOG(LogNMWrestler, Log, TEXT("NMTOS start: primary %s, secondary %s"), *Row.DisplayName, *V->Row.DisplayName);
	return true;
}

void ANMWrestler::StepTestOfStrength(const FNMPadFrame& Pad)
{
	ANMWrestler* O = Opponent;
	if (!O || !O->bTos)
	{
		bTos = false;
		ToIdle();
		return;
	}
	const auto Play = [this](int32 Id)
	{
		PendingTurn = 0.f;
		PlayAnim(NMAnim(Id), false, 1);
	};
	const bool bPress = (Pad.Pressed & MaskABLR) != 0;
	switch (TosStep)
	{
	case 0:
		PendingTurn = 0.f;
		PlayAnim(NMAnim(bTosPrimary ? 0x2EA9 : 0x2EAA), false, 2);
		TosTimer = 0;
		TosStep = 1;
	case 1:
		if (bTosPrimary ? TosTimer >= 10 : TosTimer + 1 > 10)
		{
			Facing = TosHeading;
			TosStep = 2;
			return;
		}
		++TosTimer;
		Ground += TosSlide;
		Facing = FRotator::NormalizeAxis(Facing + TosTurn);
		return;
	case 2:
		if (AnimA2() > 0)
		{
			return;
		}
		Play(bTosPrimary ? 0x2EAB : 0x2EAC);
		TosScore = 0;
		TosTimer = 30;
		TosStep = 3;
		return;
	case 3:
		TosScore += bPress ? 1 : 0;
		if (bTosPrimary)
		{
			if (--TosTimer < 0)
			{
				TosBits |= 1;
			}
			if (AnimA2() > 0)
			{
				return;
			}
			if (!(TosBits & 1))
			{
				Play(CurAnimId());
				return;
			}
			TosBits |= 2;
			ANMWrestler* Low = Spirit < O->Spirit ? this : O;
			if (Low->Row.FighterType != ENMFighterType::Combo)
			{
				TosBits |= 4;
				if (Low == this)
				{
					TosBits |= 8;
				}
			}
			if (TosBits & 4)
			{
				Play((TosBits & 8) ? 0x2EAE : 0x2EAD);
				TosStep = 4;
			}
			else
			{
				TosStep = 5;
			}
			return;
		}
		if (O->TosBits & 2)
		{
			if (O->TosBits & 4)
			{
				Play((O->TosBits & 8) ? 0x2EAD : 0x2EAE);
				TosStep = 4;
			}
			else
			{
				TosStep = 5;
			}
			return;
		}
		if (AnimA2() <= 0)
		{
			Play(CurAnimId());
		}
		return;
	case 4:
		TosScore += bPress ? 1 : 0;
		if (AnimA2() <= 0)
		{
			TosStep = 5;
		}
		return;
	default:
		break;
	}
	if (!bTosPrimary || O->TosStep < 5)
	{
		return;
	}
	ANMWrestler* Win = TosScore >= O->TosScore ? this : O;
	ANMWrestler* Lose = Win == this ? O : this;
	const FNMMoveRow* Result = Win->FindMoveBySlot(0x99);
	UE_LOG(LogNMWrestler, Log, TEXT("NMTOS result: %s %d, %s %d: %s wins with %s"), *Row.DisplayName, TosScore, *O->Row.DisplayName, O->TosScore,
		*Win->Row.DisplayName, Result ? *Result->MoveName : TEXT("?"));
	bTos = O->bTos = false;
	PendingTurn = O->PendingTurn = 0.f;
	Win->StartPairMove(Lose, *Result, 1, 1, 0.f, false);
}

void ANMWrestler::BeginCarry()
{
	const FVector2D F = YawDir(Facing);
	const float Plane = NM::Ring().RopePlane;
	const float TX = FMath::IsNearlyZero(F.X) ? BIG_NUMBER : (FMath::Sign(F.X) * Plane - Ground.X) / F.X;
	const float TY = FMath::IsNearlyZero(F.Y) ? BIG_NUMBER : (FMath::Sign(F.Y) * Plane - Ground.Y) / F.Y;
	const FVector2D Ahead = TX < TY ? FVector2D(FMath::Sign(F.X), 0.f) : FVector2D(0.f, FMath::Sign(F.Y));
	CarryYaw = DirYaw(Ahead);
	CarryDir = (CurMove.RecordFlags & 0x20000) ? -Ahead : Ahead;
	CarryRopeBit = 0;
	for (const FRingFaceDir& Face : RingFaces)
	{
		if (FVector2D::DotProduct(Face.N, CarryDir) < -0.5f)
		{
			CarryRopeBit = Face.Axis;
		}
	}
	CarryDist = FVector2D::Distance(Ground, Opponent->Ground);
	bCarry = Opponent->bCarry = false;
	bCarryPart1 = Opponent->bCarryPart1 = true;
	Opponent->CarryDir = CarryDir;
	Opponent->CarryRopeBit = CarryRopeBit;
	PairBlend = Opponent->PairBlend = 2;
}

void ANMWrestler::StepCarryTurn()
{
	if (bCounterMove || !Opponent || Opponent->State != ENMState::MoveVictim || Opponent->bCounterPending)
	{
		bCarryPart1 = false;
		if (Opponent)
		{
			Opponent->bCarryPart1 = false;
		}
		return;
	}
	Facing = FRotator::NormalizeAxis(Facing + CarryTurnStep);
	Opponent->Facing = FRotator::NormalizeAxis(Facing + 180.f);
	Opponent->Ground = Ground + YawDir(Facing) * CarryDist;
}

void ANMWrestler::StepCarryAttacker()
{
	const FVector2D Step = CarryDir * ((CurMove.RecordFlags & 0x10000) ? 12.f : 3.f);
	Ground += Step;
	Opponent->Ground += Step;
	if (WorldCollide(1.f, MaskPelvis, 0, Opponent, false) & CarryRopeBit)
	{
		HoldBits |= 1;
	}
	if (!(HoldBits & 1))
	{
		return;
	}
	ANMWrestler* V = Opponent;
	bCarry = V->bCarry = false;
	StartHoldExit(1);
	PairBlend = V->PairBlend = 3;
	V->PendingDamage = CurMove.HoldDamage;
	// The exit plays in the update the rope bit is seen; the victim sees it in its own next handler run.
	PlayAnim(PairAnim.Get(), false, 3);
	StateFrame = 1;
	V->VictimStartUpdate = NextUpdate(V);
	LastAction = TEXT("carry: the rope");
}

void ANMWrestler::StepCarryVictim()
{
	// Only the attacker's handler moves the pair and starts the exit.
	const int32 Touched = WorldCollide(1.f, MaskPelvis, 0, Opponent, false);
	if (Opponent && (CurMove.RecordFlags & 0x40000) && (Touched & CarryRopeBit))
	{
		Opponent->HoldBits |= 1;
	}
}

float ANMWrestler::BaseZ() const
{
	const float Mat = NM::Ring().MatZ;
	const float Floor = 0.f;
	const ANMAnnounceTable* OnTable = HeightLevel == ENMLocation::Table ? TableUnderMe() : nullptr;
	return (HeightLevel == ENMLocation::Floor ? Floor : HeightLevel == ENMLocation::Table ? Floor + (OnTable ? OnTable->GetStandHeight() : 100.f) : Mat)
		+ BaseZOffset;
}

bool ANMWrestler::SameArea() const
{
	return Opponent && ((Location == ENMLocation::Ring) == (Opponent->Location == ENMLocation::Ring));
}

int32 ANMWrestler::OutsideCollide(float Div, uint32 JointMask)
{
	return WorldCollide(Div, JointMask, 0, nullptr, false);
}

int32 ANMWrestler::WorldCollide(float Div, uint32 JointMask, int32 AxisMask, ANMWrestler* DragPartner, bool bDragCutoff)
{
	if (!Mesh->GetSkeletalMeshAsset() || Div <= 0.f)
	{
		return 0;
	}
	if (NM::GWorldCollisionOff)
	{
		return 0;
	}
	// The pose is sampled from the logic anim frame at the current base, never the rendered pose, which lags.
	TArray<FVector2D> Sampled;
	JointsAtFrame(CurAnim, AnimFrame, Sampled, true);
	auto Joint = [&Sampled, this](int32 K)
	{
		return Sampled.IsValidIndex(K) ? Sampled[K] : PelvisWorld();
	};
	const FVector2D P = PelvisWorld();
	FBox2D Box(P, P);
	if (JointMask & 2)
	{
		Box += P - FVector2D(30.f, 30.f);
		Box += P + FVector2D(30.f, 30.f);
	}
	for (int32 K = 2; K <= 19; ++K)
	{
		if (JointMask & (1u << K))
		{
			Box += Joint(K);
		}
	}
	FVector2D C = Box.GetCenter();
	float R = FMath::Max(Box.GetExtent().X, Box.GetExtent().Y);
	if (State == ENMState::HoldVictim && CurMove.Continuation == 1)
	{
		R = 30.f;
	}
	if (Location == ENMLocation::Table)
	{
		R = 30.f;
	}
	if (Location == ENMLocation::Apron && FaceOverride.Num() == 0)
	{
		return 0;
	}
	TArray<FNMFace> SegFaces;
	if (FaceOverride.Num() > 0)
	{
		SegFaces = FaceOverride;
	}
	else if (Location == ENMLocation::Floor && Props)
	{
		SegFaces = Props->GetFloorFaces();
	}
	else if (Location == ENMLocation::Table && TableUnderMe())
	{
		TableUnderMe()->GatherTopFaces(SegFaces);
	}
	else
	{
		const float RingPlane = NM::Ring().RopePlane;
		for (const FRingFaceDir& RF : RingFaces)
		{
			FNMFace F;
			const FVector2D T(-RF.N.Y, RF.N.X);
			F.N = RF.N;
			F.A = RF.N * -RingPlane - T * RingPlane;
			F.B = RF.N * -RingPlane + T * RingPlane;
			F.Axis = RF.Axis;
			F.Id = 1 + ANMRopes::SideFacing(-RF.N);
			SegFaces.Add(F);
		}
	}
	const int32 NumFaces = SegFaces.Num();
	FVector2D Push = FVector2D::ZeroVector;
	int32 Flags = 0, First = -1;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		int32 Best = -1;
		float BestPen = TNumericLimits<float>::Max();
		for (int32 F = 0; F < NumFaces; ++F)
		{
			if (F == First)
			{
				continue;
			}
			const FNMFace& Face = SegFaces[F];
			const FVector2D AB = Face.B - Face.A;
			const float Len = FMath::Max(1.f, float(AB.Size()));
			const float Along = FVector2D::DotProduct(C - Face.A, AB) / Len;
			const float D = FVector2D::DotProduct(C - Face.A, Face.N);
			if (-R < D && D < R && Along >= -0.98f * R && Along <= Len + 0.98f * R)
			{
				const float Pen = R - D;
				if (Pen < BestPen)
				{
					BestPen = Pen;
					Best = F;
				}
			}
		}
		if (Best < 0)
		{
			break;
		}
		Push += SegFaces[Best].N * BestPen;
		C += SegFaces[Best].N * BestPen;
		Flags |= SegFaces[Best].Axis;
		if (Pass == 0)
		{
			LastFace = SegFaces[Best];
			bHasLastFace = true;
		}
		First = Best;
	}
	if (First < 0)
	{
		return 0;
	}
	if (!Flags)
	{
		Flags = 0xF00;
	}
	const int32 Axis = AxisMask ? AxisMask : 0xF00;
	Push.X = (Flags & Axis & 0x300) ? Push.X / Div : 0.f;
	Push.Y = (Flags & Axis & 0xC00) ? Push.Y / Div : 0.f;
	static const bool bLogCollide = FParse::Param(FCommandLine::Get(), TEXT("NMLogCollide"));   // -NMLogCollide: logs every world-collision push
	if (bLogCollide)
	{
		UE_LOG(LogNMWrestler, Log, TEXT("NMWC %d w%d %s:%d box (%.0f,%.0f) r %.0f face %d n (%.1f,%.1f) push (%.1f,%.1f) div %.0f drag %d base (%.0f,%.0f)"), CurrentUpdate, Slot,
			CurAnim ? *CurAnim->GetName() : TEXT("-"), AnimFrame, Box.GetCenter().X, Box.GetCenter().Y, R, LastFace.Id, LastFace.N.X, LastFace.N.Y, Push.X, Push.Y, Div,
			DragPartner ? 1 : 0, Ground.X, Ground.Y);
	}
	Ground += Push;
	if (DragPartner)
	{
		int32 Cutoff = 255;
		NMNotifies::FindEvent(CurAnim, ENMEvent::PairPush, Cutoff);
		if (!bDragCutoff || AnimFrame <= Cutoff)
		{
			DragPartner->Ground += Push;
		}
	}
	return Flags;
}

void ANMWrestler::StateWorldCollide()
{
	ANMWrestler* Partner = Opponent;
	// The partner is dragged only while in the move's partner state: a victim a third man has taken is no longer dragged.
	const auto Paired = [this](const ANMWrestler* P)
	{
		if (!P)
		{
			return false;
		}
		const ENMState S = P->State;
		switch (State)
		{
		case ENMState::MoveAttacker: return S == ENMState::MoveVictim || S == ENMState::Grappled;
		case ENMState::MoveVictim:   return S == ENMState::MoveAttacker;
		case ENMState::HoldAttacker: return S == ENMState::HoldVictim;
		case ENMState::HoldVictim:   return S == ENMState::HoldAttacker;
		case ENMState::GrappleBreak: return S == ENMState::GrappleBreak;
		default:                     return true;
		}
	};
	if (bTopGrab && (State == ENMState::MoveAttacker || State == ENMState::MoveVictim))
	{
		return;
	}
	if (bWallMove && (State == ENMState::MoveAttacker || State == ENMState::MoveVictim))
	{
		return;
	}
	if ((bCornerGrapple || bApronGrapple || bApronAttack) && (State == ENMState::Lockup || State == ENMState::GrappleHold || State == ENMState::GrappleDecode
		|| State == ENMState::GrappleBreak || State == ENMState::Grappled || State == ENMState::MoveAttacker
		|| State == ENMState::MoveVictim || State == ENMState::HoldAttacker || State == ENMState::HoldVictim))
	{
		return;
	}
	switch (State)
	{
	case ENMState::Taunt:
		if (TauntStep == 1 || TauntStep == 3 || TauntStep == 7)
		{
			WorldCollide(4.f, MaskWhole, 0, nullptr, false);
		}
		break;
	case ENMState::GrappleStart:
		if (bTauntLatch)
		{
			if (!bStrikeLatch)
			{
				WorldCollide(4.f, MaskWhole, 0, nullptr, false);
			}
			break;
		}
		[[fallthrough]];
	case ENMState::Idle: case ENMState::Walk: case ENMState::Block: case ENMState::GrappleAttempt:
		if (!bReachUnder)
		{
			const int32 Touched = WorldCollide(1.f, MaskPelvis, 0, nullptr, false);
			if (State == ENMState::Idle || State == ENMState::Walk)
			{
				CollideBits = Touched;
			}
		}
		break;
	case ENMState::Evade: case ENMState::Bump:
		WorldCollide(2.f, MaskWhole, 0, nullptr, false);
		break;
	case ENMState::CounterStance:
		WorldCollide(2.f, MaskPelvis, 0, nullptr, false);
		break;
	case ENMState::OverTop:
		if ((TransitStep == 3 && AnimFrame >= 22) || TransitStep == 4)
		{
			WorldCollide(2.f, MaskWhole, 0, nullptr, false);
		}
		if (!bFromHang && TransitStep == 1)
		{
			// Only the ropes perpendicular to the crossed one push; the crossed rope is ignored.
			WorldCollide(2.f, MaskWhole, (TransitSide & 1) ? 0xC00 : 0x300, nullptr, false);
		}
		break;
	case ENMState::RingTransit:
			// Rope crossings collide against their own face override only, never the crossed rope. A climb started by the post is eased off
			// it here, so the settle has nothing left to snap.
			if (TransitStep >= 2 && FaceOverride.Num() > 0)
		{
			if (bTransitIn)
			{
				WorldCollide(TransitStep == 2 ? 4.f : 8.f, MaskWhole, 0, nullptr, false);
			}
			else
			{
				WorldCollide(TransitStep == 2 ? 8.f : 4.f, TransitStep == 2 ? MaskWhole : MaskPelvis, 0, nullptr, false);
			}
		}
		break;
	case ENMState::ObjectAction:
		// The put down, pick up, throw and catch states collide the whole body every update; the others only walk into place.
		switch (ObjAction)
		{
		case EObjAction::PutDown: case EObjAction::PickUp: case EObjAction::PickSteps: case EObjAction::Throw: case EObjAction::Catch:
		case EObjAction::StandLadder:
			WorldCollide(4.f, MaskWhole, 0, nullptr, false);
			break;
		case EObjAction::TableUp: case EObjAction::TableDown:
			if (ObjStep == 1 && FaceOverride.Num() > 0)
			{
				WorldCollide(ObjAction == EObjAction::TableUp ? 8.f : 4.f, ObjAction == EObjAction::TableUp ? MaskWhole : MaskPelvis, 0, nullptr, false);
			}
			break;
		default:
			break;
		}
		break;
	case ENMState::Strike:
		if (bSlideDive)
		{
			break;
		}
		if (bCornerBoot)
		{
			break;
		}
		WorldCollide(2.f, MaskStrike, 0, nullptr, false);
		break;
	case ENMState::HitReact:
		if (HitOutcome == 1 && !bDownReact && !bKnockedDown)
		{
			// The daze reaction: ring exits only in the ring; on the floor the barricade, skirt and steps only push. The long daze out of
			// the corner skips both.
			if (bHitRunning)
			{
				break;
			}
			const int32 Touched = WorldCollide(2.f, 0x4082u, 0, nullptr, false);
			if (Touched && AnimFrame < 11 && Location == ENMLocation::Ring && TryDazeRingExit(Touched))
			{
				break;
			}
			if (Touched && bHasLastFace && (LastFace.Flags & 0x400))
			{
				const float Cos = float(FVector2D::DotProduct(YawDir(Facing), LastFace.N));
				if (FMath::Abs(Cos) > 0.70710677f)
				{
					StartWallSlam(LastFace, Cos < 0.f);
				}
			}
			break;
		}
		{
			const int32 Touched = WorldCollide(bDownReact ? 4.f : 2.f, MaskWhole, 0, nullptr, false);
			if (!bDownReact && Touched && AnimFrame < 5 && (bKnockedDown || bHitRunning) && Location == ENMLocation::Ring && !IsCageMatch())
			{
				static const int32 FaceSide[4][2] = { { 0x100, 1 }, { 0x200, 3 }, { 0x400, 0 }, { 0x800, 2 } };
				for (const auto& F : FaceSide)
				{
					const float E = FMath::Abs(FMath::FindDeltaAngleDegrees(DirYaw(ANMRopes::Outward(F[1])), Facing));
					if ((Touched & F[0]) && (bHitFromBehind ? E < 20.f : E >= 160.f))
					{
						StartOverTop(false, bHitFromBehind, F[1]);
						break;
					}
				}
			}
		}
		break;
	case ENMState::RopeStagger:
		break;
	case ENMState::CornerDazed:
		if (CornerStep == 3)
		{
			WorldCollide(2.f, MaskPelvis, 0, nullptr, false);
		}
		break;
	case ENMState::Dazed: case ENMState::GetUp:
		WorldCollide(2.f, MaskWhole, 0, nullptr, false);
		break;
	case ENMState::CatchAttempt:
		WorldCollide(1.f, MaskPelvis, 0, nullptr, false);
		break;
	case ENMState::GroundGrapple: case ENMState::GroundVictim: case ENMState::RollOver: case ENMState::RolledOver:
	case ENMState::HunchTurn: case ENMState::HunchTurned:
	case ENMState::PickUp: case ENMState::PickedUp: case ENMState::Hunched:
		break;
	case ENMState::CornerPull: case ENMState::CornerPulled:
		break;
	case ENMState::DoubleTeamLead: case ENMState::DoubleTeamJoin: case ENMState::DoubleTeamVictim:
		break;
	case ENMState::Whip: case ENMState::Whipped:
		// The whip: the pelvis circle, the whole penetration at once, the partner always dragged; the entry collides nowhere.
		// The whole body would let the release carry the pelvis past a near rope.
		{
			const ANMWrestler* Whipper = State == ENMState::Whip ? this : Partner;
			if (WhipEntryUpdate == CurrentUpdate || (Whipper && Whipper->bWhipCorner))
			{
				break;
			}
			if (WhipStep == 6 || WhipStep == 7)
			{
				WorldCollide(1.f, MaskPelvis, 0, Partner, true);
			}
			else if (State == ENMState::Whipped && WhipStep == 2 && Whipper && Whipper->WhipAnimId == 0x2ED3)
			{
				WorldCollide(4.f, MaskWhole, 0, Partner, false);
			}
			else
			{
				WorldCollide(1.f, MaskPelvis, 0, Partner, false);
			}
		}
		break;
	case ENMState::Down:
		if (DownStep == 6)
		{
			WorldCollide(2.f, MaskWhole, 0, nullptr, false);
		}
		else if (DownStep < 4)
		{
			WorldCollide(4.f, MaskWhole, 0, nullptr, false);
		}
		break;
	case ENMState::Lockup:
		// On each align update only; the snap update and the simultaneous-grab wait have none.
		if (StateFrame < Config->LockupSlideFrames && HoldDraggable())
		{
			WorldCollide(16.f, MaskWhole, 0, Partner, false);
		}
		break;
	case ENMState::GrappleHold:
		// Only the hold's drag collides, once the D-pad latch is set; the rope / apron shuffle collides in StepGrappleHold.
		if (HoldDraggable() && bDirLatched)
		{
			CollideBits = WorldCollide(4.f, MaskWhole, 0, Partner, false);
		}
		break;
	case ENMState::GrappleDecode:
		break;
	case ENMState::ChangePosition:
		if (StateFrame > 0)
		{
			WorldCollide(1.f, MaskPelvis, 0, Partner, true);
		}
		break;
	case ENMState::Grappled:
		if (StateFrame > Config->LockupSlideFrames && !bSimulGrab && Partner && Partner->HoldDraggable())
		{
			CollideBits = WorldCollide(4.f, MaskWhole, 0, Partner, false);
		}
		break;
	case ENMState::GrappleBreak:
		WorldCollide(1.f, MaskPelvis, 0, Paired(Partner) ? Partner : nullptr, true);
		break;
	case ENMState::MoveAttacker: case ENMState::MoveVictim: case ENMState::HoldAttacker: case ENMState::HoldVictim:
		if ((State == ENMState::HoldAttacker || State == ENMState::HoldVictim) && CurMove.Continuation == 2)
		{
			break;
		}
		if (bCarry)
		{
			break;
		}
		if (bCarryPart1)
		{
			WorldCollide(1.f, MaskPelvis, 0, Partner, false);
			break;
		}
		if (bShovePair)
		{
			WorldCollide(1.f, MaskPelvis, 0, nullptr, false);
			break;
		}
		{
			const int32 Touched = WorldCollide((State == ENMState::MoveAttacker || State == ENMState::MoveVictim) && CurMove.Grapple == ENMGrapple::RunCatch ? 2.f : 4.f,
				MaskWhole, 0, Paired(Partner) ? Partner : nullptr, true);
			if ((State == ENMState::HoldAttacker || State == ENMState::HoldVictim) && !bInExit && !(CurMove.Part2Flags & 0x400000))
			{
				CollideBits = Touched;
			}
		}
		break;
	case ENMState::Dive:
	{
		int32 First = 0, Last = -1;
		if (!bApronRunDive && !bSpringboard && !bRopeOutside && !bApronDiveIn && !bRingDive && DiveStep >= 2 && (!NMNotifies::FindWindow(CurAnim, ENMWindow::Active, First, Last) || AnimFrame > Last
			|| (bDiveOutside && AnimFrame >= First)))
		{
			WorldCollide(4.f, MaskWhole, 0, nullptr, false);
		}
		break;
	}
	default:
		break;
	}
}

void ANMWrestler::UpdateHeadLook()
{
	PrevLookPitch = LookPitch;
	PrevLookYaw = LookYaw;
	bLookEnabled = Opponent && Mesh->GetSkeletalMeshAsset() && (State == ENMState::Idle || State == ENMState::Walk || State == ENMState::Block
		|| (State == ENMState::Turnbuckle && TurnStep == 2)
		|| (State == ENMState::PickUp && PickStep <= 2));
	if (!bLookEnabled)
	{
		LookPitch = LookYaw = PrevLookPitch = PrevLookYaw = 0.f;
		return;
	}
	const FVector Me = NM::BoneGame(Mesh, TEXT("head")), Him = NM::BoneGame(Opponent->Mesh, TEXT("head"));
	const FVector D = Him - Me;
	const float Horizontal = FVector2D(D.X, D.Y).Size();
	const float PitchTarget = FMath::RadiansToDegrees(FMath::Atan2(D.Z, 1.25f * Horizontal));
	const float YawTarget = FMath::FindDeltaAngleDegrees(Facing, FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)));
	auto Step = [](float& Look, float Target, float Rate, float Max)
	{
		Look += FMath::Clamp(Target, -Rate, Rate);
		if (FMath::Abs(Target) < FMath::Abs(Look))
		{
			Look = Target;
		}
		Look = FMath::Clamp(Look, -Max, Max);
	};
	Step(LookPitch, PitchTarget, 4.f, 30.f);
	Step(LookYaw, YawTarget, 8.f, 67.5f);
	if (GetAnimName() != FName(TEXT("A_2F3C")))
	{
		LookYaw = 0.f;
	}
}

namespace
{
	FVector2D PostOf(int32 C) { return NM::Ring().Posts[C & 3]; }
	float YawOf(const FVector2D& D) { return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); }
	float IntoRingYaw(int32 C) { return YawOf(-PostOf(C)); }
	float FacePostYaw(int32 C) { return YawOf(PostOf(C)); }
	const int32 DiveLimbJoints[22][6] = { {0}, {1, 2, 7, 14}, {2, 1, 3}, {3, 2, 5}, {5, 3}, {5, 3}, {8, 6, 7}, {8, 6, 7}, {8, 6, 7},
		{9, 11, 12}, {9, 11, 12}, {9, 11, 12}, {9, 11, 12}, {15, 13, 14}, {15, 13, 14}, {15, 13, 14}, {17, 16, 19}, {17, 16, 19},
		{17, 16, 19}, {17, 16, 19}, {17, 16, 19, 9, 11, 12}, {8, 6, 7, 15, 13, 14} };
}

void ANMWrestler::StartTopGrab()
{
	ANMWrestler* V = Opponent;
	const int32 C = V->Corner;
	const bool bFacesRing = FMath::Abs(FMath::FindDeltaAngleDegrees(V->Facing, IntoRingYaw(C))) < 90.f;
	const FNMMoveRow* Move = FindMoveBySlot(bFacesRing ? 0x8D : 0x8E);
	if (!Move || !Move->AttackerMontage.Get() || !Move->ReceiverMontage.Get())
	{
		UE_LOG(LogNMWrestler, Error, TEXT("%s: turnbuckle grab slot 0x%02X or its anims are missing (bake A_3D68..A_3D6D and import the data)"),
			*Row.DisplayName, bFacesRing ? 0x8D : 0x8E);
		return;
	}
	const bool bIdle = (V->F4Bits & 2) != 0;
	V->ReleaseHeld(0);
	V->bReversalArmed = false;
	StartPairMove(V, *Move, 2, bIdle ? 3 : 2, 0.f, false, ENMSet::Pair);
	Corner = C;
	bSnapBaseOnStart = true;
	bTopGrab = V->bTopGrab = true;
	bTopGrabIdle = V->bTopGrabIdle = bIdle;
	bTopGrabBack = V->bTopGrabBack = !bFacesRing;
	LastAction = TEXT("grabs him off the turnbuckle");
	UE_LOG(LogNMWrestler, Log, TEXT("%s: turnbuckle grab pair 0x88 / 0x89 corner %d slot 0x%02X victim F4 %02X F80 %04X (%s)"),
		*Row.DisplayName, C, Move->Slot, V->F4Bits, V->F80, bIdle ? TEXT("idle on top") : TEXT("slide"));
}

void ANMWrestler::BeginTopGrabAttacker()
{
	const FVector2D Post = PostOf(Corner);
	BeginPairSlide(Post + (-Post).GetSafeNormal() * 91.92f, FacePostYaw(Corner), 10);
}

FVector2D ANMWrestler::TopGrabVictimTarget(float& OutFacing) const
{
	const FVector2D Post = PostOf(Corner);
	const float M = NM::Ring().RopePlane + (bTopGrabBack ? -0.85f : 0.85f);
	OutFacing = bTopGrabBack ? FacePostYaw(Corner) : IntoRingYaw(Corner);
	return FVector2D(FMath::Sign(Post.X) * M, FMath::Sign(Post.Y) * M);
}

bool ANMWrestler::IsDiveLyingTarget() const
{
	// A wrestler getting up counts as standing; a pin is lying, a hold lying unless its record says otherwise.
	if (State == ENMState::HoldAttacker || State == ENMState::HoldVictim)
	{
		return bCoverPin || !(CurMove.Part2Flags & 0x800000);
	}
	// All of a knock-out but coming round. NM's fall back reads as standing, so its standing dive would fly over a body lying there.
	if (State == ENMState::KnockedOut && KOStep != 7)
	{
		return true;
	}
	return (F80 & 8) != 0;
}

bool ANMWrestler::DiveSlotLying(int32 Slot)
{
	// The slot gives the dive its kind, whatever the target is doing: a standing-target dive at a body lying on the apron flies over
	// him and lands on its feet.
	return Slot == 0x105 || Slot == 0x106 || Slot == 0x108;
}

const FNMMoveRow* ANMWrestler::PickDiveRow() const
{
	if (!Opponent)
	{
		return nullptr;
	}
	const bool bLying = Opponent->IsDiveLyingTarget();
	if (Opponent->State == ENMState::Turnbuckle || Opponent->State == ENMState::Dive)
	{
		return nullptr;
	}
	if (IsCageMatch() && (Opponent->IsOnCage() || Opponent->Location != ENMLocation::Ring))
	{
		return nullptr;
	}
	if (Opponent->State == ENMState::BackCarried && Opponent->BackStep < 3)
	{
		const int32 Doomsday = Opponent->Location == ENMLocation::Ring ? 0x117 : (Opponent->Location == ENMLocation::Floor || Opponent->Location == ENMLocation::Table) ? 0x118 : 0;
		if (const FNMMoveRow* D = Doomsday ? FindMoveBySlot(Doomsday) : nullptr)
		{
			return D;
		}
	}
	if (Opponent->Location != ENMLocation::Ring && !MayGoToFloor())
	{
		return nullptr;
	}
	if (Opponent->Location == ENMLocation::Apron)
	{
		return FindMoveBySlot(0x107);
	}
	if (Opponent->Location == ENMLocation::Floor)
	{
		return FindMoveBySlot(bLying ? 0x108 : 0x107);
	}
	if (IsSpecial())
	{
		if (const FNMMoveRow* Special = FindMoveBySlot(bLying ? 0x106 : 0x101))
		{
			return Special;
		}
	}
	return FindMoveBySlot(bLying ? 0x105 : 0x100);
}

bool ANMWrestler::TryClimb(const FNMPadFrame& Pad, float CameraYawDeg)
{
	const FVector2D In = StickToWorld(Pad.Stick, CameraYawDeg);
	if (In.Size() < Config->StickThreshold || !PickDiveRow())
	{
		return false;
	}
	for (int32 C = 0; C < 4; ++C)
	{
		if (FVector2D::Distance(Ground, PostOf(C)) <= 56.57f
			&& FMath::Abs(FMath::FindDeltaAngleDegrees(YawOf(In), FacePostYaw(C))) <= 22.5f
			&& CornerFree(C))
		{
			StartClimb(C);
			return true;
		}
	}
	return false;
}

bool ANMWrestler::CornerFree(int32 C) const
{
	TArray<const ANMWrestler*, TInlineAllocator<NM::MaxBodies>> Ws = { this, Opponent.Get() };
	for (const ANMWrestler* B : Bodies)
	{
		if (B && B->bInMatch && !Ws.Contains(B))
		{
			Ws.Add(B);
		}
	}
	for (const ANMWrestler* W : Ws)
	{
		if (!W || W->Corner != C)
		{
			continue;
		}
		if ((W->State == ENMState::CornerDazed && W->CornerStep <= 2) || W->State == ENMState::Turnbuckle)
		{
			return false;
		}
	}
	return true;
}

void ANMWrestler::StartApronClimb(int32 InCorner, bool bMinus, bool bFromRun)
{
	StartClimb(InCorner);
	bApronClimb = true;
	bApronClimbMinus = bMinus;
	bApronClimbFast = bFromRun;
	RunVel = FVector2D::ZeroVector;
	LastAction = bFromRun ? TEXT("climbing from the apron run") : TEXT("climbing from the apron");
}

void ANMWrestler::StartClimb(int32 InCorner)
{
	bApronClimb = false;
	ReleaseHeld(0);
	Corner = InCorner;
	const FNMMoveRow* DiveSlot = PickDiveRow();
	bBackwardDive = DiveSlot && (DiveSlot->RecordFlags & 8);
	SetState(ENMState::Turnbuckle);
	TurnStep = 0;
	RerunHandler();
	WalkDir = -1;
	LastAction = TEXT("climbing");
}

UAnimMontage* ANMWrestler::ClimbDownAnim()
{
	if (bApronClimb)
	{
		return NMAnim(bApronClimbMinus ? 0x2F42 : 0x2F41);
	}
	return NMAnim(bBackwardDive ? 0x2F3A : 0x2F39);
}

void ANMWrestler::StepTurnbuckle(const FNMPadFrame& Pad)
{
	switch (TurnStep)
	{
	case 0:
	{
		if (bApronClimb)
		{
			ClimbSlideLeft = 0;
			bClimbDownQueued = bClimbTaunt = false;
			PlayAnim(NMAnim((bApronClimbMinus ? 0x2F3D : 0x2F3E) + (bApronClimbFast ? 2 : 0)), false, 3);
			TurnStep = 1;
			return;
		}
		const FVector2D Pelvis = PelvisWorld();
		PrevGround += Pelvis - Ground;
		Ground = Pelvis;
		const FVector2D Target = PostOf(Corner) + FVector2D(-FMath::Sign(PostOf(Corner).X), -FMath::Sign(PostOf(Corner).Y)) * (NM::Ring().CornerStand / UE_SQRT_2);
		ClimbSlideLeft = 8;
		bClimbDownQueued = bClimbTaunt = false;
		ClimbVel = (Target - Ground) / 8.f;
		ClimbTurn = FMath::FindDeltaAngleDegrees(Facing, FacePostYaw(Corner)) / 8.f;
		UAnimMontage* Climb = NMAnim(0x2F34 + (bBackwardDive ? 0 : 2) + (Row.ClimbStyle == ENMClimbStyle::Jump ? 1 : 0));
		PlayAnim(Climb, false, 2);
		if (Opponent && Opponent->State == ENMState::Down)
		{
			Opponent->DownTimer += AnimLengthFrames(Climb);
		}
		TurnStep = 1;
		[[fallthrough]];
	}
	case 1:
		if (ClimbSlideLeft > 0)
		{
			Ground += ClimbVel;
			Vel288 = ClimbVel;
			Facing = FRotator::NormalizeAxis(Facing + ClimbTurn);
			--ClimbSlideLeft;
		}
		else
		{
			F4Bits |= 1;
		}
		if (Pad.WasPressed(ENMButton::R))
		{
			// R while climbing requests the climb-down at the top. Only R: C-up on top is the tag in a tag match.
			bClimbDownQueued = true;
		}
		bClimbTaunt |= AnalogDeflected(Pad);
		if (AnimAtLastFrame() && bClimbDownQueued)
		{
			AnchorBody();
			Facing = PrevFacing = (bBackwardDive && !bApronClimb) ? FacePostYaw(Corner) : IntoRingYaw(Corner);
			PlayAnim(ClimbDownAnim(), false, 1);
			TurnStep = 3;
			LastAction = TEXT("climbs down");
			return;
		}
		if (AnimAtLastFrame())
		{
			AnchorBody();
			Facing = PrevFacing = (bBackwardDive && !bApronClimb) ? FacePostYaw(Corner) : IntoRingYaw(Corner);
			PlayAnim(NMAnim(0x2F3C), true, 1);
			TurnStep = 2;
			HoldTop = 0;
			LastAction = TEXT("on the top rope");
		}
		return;
	case 2:
	{
		F4Bits |= 2;
		if (Pad.WasPressed(ENMButton::R))
		{
			PlayAnim(ClimbDownAnim(), false, 1);
			TurnStep = 3;
			LastAction = TEXT("climbs down");
			return;
		}
		if ((bClimbTaunt || Pad.WasPressed(ENMButton::Taunt)) && HoldTop < 150)
		{
			bClimbTaunt = false;
			if (const FNMMoveRow* T = FindMoveBySlot(0xE9))
			{
				TauntRow = *T;
				CurMove = *T;
				UAnimMontage* TopTaunt = T->AttackerMontage.Get();
				ActivateSpecial(AnimLengthFrames(TopTaunt));
				if (Opponent && Opponent->State == ENMState::Down)
				{
					Opponent->DownTimer += AnimLengthFrames(TopTaunt);
				}
				PlayAnim(TopTaunt, false, 1);
				TurnStep = 4;
				LastAction = FString::Printf(TEXT("taunt: %s"), *T->MoveName);
				return;
			}
		}
		if (TagTopInput(Pad, 0.f))
		{
			return;
		}
		const bool bHold = Pad.IsHeld(ENMButton::A) || Pad.IsHeld(ENMButton::B) || Pad.IsHeld(ENMButton::CDown);
		if (bHold && HoldTop < 150)
		{
			++HoldTop;
			return;
		}
		// A tag match: a man not allowed out of his corner whose target is in the ring climbs down instead of diving.
		if (IsTagMatch() && !TagAllowedOut() && Opponent && Opponent->Location == ENMLocation::Ring)
		{
			PlayAnim(ClimbDownAnim(), false, 1);
			TurnStep = 3;
			LastAction = TEXT("climbs down (not allowed in)");
			return;
		}
		const FNMMoveRow* DiveSlot = PickDiveRow();
		if (!DiveSlot)
		{
			PlayAnim(ClimbDownAnim(), false, 1);
			TurnStep = 3;
			return;
		}
		DiveRow = *DiveSlot;
		bDiveLying = DiveSlotLying(DiveRow.Slot);
		SetState(ENMState::Dive);
		DiveStep = 0;
		RerunHandler();
		return;
	}
	case 4:
		F4Bits |= 8;
		++HoldTop;
		bClimbDownQueued |= Pad.WasPressed(ENMButton::R);
		if (AnimAtLastFrame())
		{
			ChangeSpirit(TauntRow.SpiritAttacker, true);
			if (Opponent)
			{
				Opponent->ChangeSpirit(TauntRow.SpiritVictim, true);
			}
			if (bClimbDownQueued)
			{
				PlayAnim(ClimbDownAnim(), false, 1);
				TurnStep = 3;
				LastAction = TEXT("climbs down");
				return;
			}
			PlayAnim(NMAnim(0x2F3C), true, 1);
			TurnStep = 2;
		}
		return;
	default:
		F4Bits |= 4;
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
}

FVector2D ANMWrestler::DiveLimbGround() const
{
	TArray<FVector2D> J;
	JointsAtFrame(CurAnim, AnimFrame - 1, J, true);
	auto At = [&J, this](int32 K) { return J.IsValidIndex(K) ? J[K] : PelvisWorld(); };
	if (DiveRow.DiveLimb == 20) return (At(9) + At(17)) * 0.5f;
	if (DiveRow.DiveLimb == 21) return (At(8) + At(15)) * 0.5f;
	return At(FMath::Clamp(DiveRow.DiveLimb, 1, 19));
}

FVector ANMWrestler::DiveLimbPoint() const
{
	auto J = [this](int32 K)
	{
		static const TCHAR* Names[20] = { nullptr, TEXT("pelvis"), TEXT("abdomen"), TEXT("chest"), TEXT("neck"), TEXT("head"),
			TEXT("shin.L"), TEXT("thigh.L"), TEXT("foot.L"), TEXT("hand.L"), TEXT("fingers.L"), TEXT("forearm.L"), TEXT("upper_arm.L"),
			TEXT("shin.R"), TEXT("thigh.R"), TEXT("foot.R"), TEXT("forearm.R"), TEXT("hand.R"), TEXT("fingers.R"), TEXT("upper_arm.R") };
		return NM::BoneGame(Mesh, Names[FMath::Clamp(K, 1, 19)]);
	};
	if (DiveRow.DiveLimb == 20) return (J(9) + J(17)) * 0.5f;
	if (DiveRow.DiveLimb == 21) return (J(8) + J(15)) * 0.5f;
	return J(DiveRow.DiveLimb);
}

bool ANMWrestler::DiveHitsStanding() const
{
	if (!Opponent || FVector2D::Distance(Ground, Opponent->Ground) > 460.f)
	{
		return false;
	}
	const ENMState S = Opponent->State;
	if ((Opponent->F80 & 0xD) || S == ENMState::Down || S == ENMState::GetUp || S == ENMState::Turnbuckle || S == ENMState::Dive)
	{
		return false;
	}
	return DiveContact();
}

TArray<int32> ANMWrestler::StrikeJoints() const
{
	if (CurMove.HitJoints.Num() > 0)
	{
		return CurMove.HitJoints;
	}
	return { 9, 17, 8, 15 };
}

bool ANMWrestler::PosedBone(const TCHAR* Bone, FTransform& Out) const
{
	if (!bPosedValid || !PosedAnim)
	{
		return ANMObject::LogicBoneWorld(this, ShownFrame, Bone, Out);
	}
	return ANMObject::LogicBonePose(this, PosedAnim, float(PosedFrame) / NM::FrameRate, DrawnActorTransform(PosedGround, BeginBaseZ, PosedFacing), Bone, Out);
}

bool ANMWrestler::PosedJoint(int32 G, FVector& Out) const
{
	static const TCHAR* const Names[20] = { nullptr, TEXT("pelvis"), TEXT("abdomen"), TEXT("chest"), TEXT("neck"), TEXT("head"),
		TEXT("shin.L"), TEXT("thigh.L"), TEXT("foot.L"), TEXT("hand.L"), TEXT("fingers.L"), TEXT("forearm.L"), TEXT("upper_arm.L"),
		TEXT("shin.R"), TEXT("thigh.R"), TEXT("foot.R"), TEXT("forearm.R"), TEXT("hand.R"), TEXT("fingers.R"), TEXT("upper_arm.R") };
	FTransform J;
	if (G < 1 || G > 19 || !PosedBone(Names[G], J))
	{
		return false;
	}
	Out = NM::DrawnToGame(J.GetLocation());
	return true;
}

bool ANMWrestler::StrikeJoint(int32 G, FVector& Out, float& Radius) const
{
	if (!PosedJoint(G, Out))
	{
		return false;
	}
	Radius = Row.JointRadii.IsValidIndex(G) ? Row.JointRadii[G] : 0.f;
	return true;
}

bool ANMWrestler::IsApronGuard() const
{
	return State == ENMState::Apron && ApronStep == 5;
}

bool ANMWrestler::IsStrikeCandidate(const ANMWrestler* B) const
{
	// func_80120D98, modes 1 / 3 (0x1B off the table): not busy, elevated or down, and in reach of my area
	if (!B || B == this || !B->bInMatch || B->IsHidden())
	{
		return false;
	}
	if (bTableStrike)
	{
		return B->Location == ENMLocation::Floor && !(B->F80 & 0xD);
	}
	if (B->IsApronGuard())
	{
		return true;
	}
	if (B->IsOnLadder() && (!B->IsStrikeTarget() || B->IsLadderToppling()))
	{
		return false;
	}
	const bool bWallStuck = B->IsWallStuck() && !bWeaponSwing && CurMove.Grapple != ENMGrapple::Running;
	return B->CanStrike(this, CurMove) && (!(B->F80 & 0xD) || bWallStuck);
}

void ANMWrestler::LogHitTest(int32 Mode, const TArray<int32>& G, float Gap, bool bHit) const
{
	// -NMLogStrike: everything a hit test read, in game space (x, height, z), so the original's own routine can be run on it
	static const bool bLogStrike = FParse::Param(FCommandLine::Get(), TEXT("NMLogStrike"));
	if (!bLogStrike || !Opponent)
	{
		return;
	}
	FString S;
	for (const ANMWrestler* W : { this, static_cast<const ANMWrestler*>(Opponent) })
	{
		for (int32 K = 1; K < 20; ++K)
		{
			FVector J = FVector::ZeroVector;
			W->PosedJoint(K, J);
			S += FString::Printf(TEXT(" %.4f,%.4f,%.4f,%.4f"), J.X, J.Z, J.Y, W->Row.JointRadii.IsValidIndex(K) ? W->Row.JointRadii[K] : 0.f);
		}
	}
	UE_LOG(LogNMWrestler, Log, TEXT("NMSTRIKE u%d slot 0x%X %s f%d joints %d %d %d gap %.2f hit %d mode %d |%s"), CurrentUpdate, Mode == 1 ? CurMove.Slot : DiveRow.Slot,
		*GetNameSafe(CurAnim), AnimFrame, G.IsValidIndex(0) ? G[0] : 0, G.IsValidIndex(1) ? G[1] : 0, G.IsValidIndex(2) ? G[2] : 0, Gap, bHit ? 1 : 0, Mode, *S);
}

bool ANMWrestler::StrikeContact() const
{
	// func_8012069C case 0x80120AF4
	auto Radius = [](const ANMWrestler* W, int32 K) { return W->Row.JointRadii.IsValidIndex(K) ? W->Row.JointRadii[K] : 0.f; };
	FVector His[20], MyPelvis;
	float Low = TNumericLimits<float>::Max();
	if (!Opponent || !PosedJoint(1, MyPelvis))
	{
		return false;
	}
	for (int32 K = 1; K < 20; ++K)
	{
		if (!Opponent->PosedJoint(K, His[K]))
		{
			return false;
		}
		Low = FMath::Min(Low, float(His[K].Z));
	}
	const float Gap = FVector2D::Distance(FVector2D(MyPelvis), FVector2D(His[1]));
	bool bHit = false;
	int32 HitG = 0, HitT = 0;
	float HitD = 0.f, HitR = 0.f;
	for (int32 G : StrikeJoints())
	{
		FVector Mine;
		if (Gap > 460.f || bHit || !PosedJoint(G, Mine) || Mine.Z < Low || Mine.Z > Low + 180.f)
		{
			continue;
		}
		for (int32 T : { 5, 1 })
		{
			const float D = FVector2D::Distance(FVector2D(Mine), FVector2D(His[T]));
			if (D <= Radius(this, G) + Radius(Opponent, T))
			{
				bHit = true;
				HitG = G;
				HitT = T;
				HitD = D;
				HitR = Radius(this, G) + Radius(Opponent, T);
				break;
			}
		}
	}
	LogHitTest(1, StrikeJoints(), Gap, bHit);
	if (bHit)
	{
		UE_LOG(LogNMWrestler, Log, TEXT("NMHIT %s strike 0x%X: joint %d on joint %d, xz %.1f <= %.1f, frame %d, pelvis gap %.1f"), *Row.DisplayName, CurMove.Slot, HitG, HitT, HitD,
			HitR, AnimFrame, Gap);
	}
	return bHit;
}

bool ANMWrestler::DiveContact() const
{
	if (!Opponent || !Opponent->Mesh || !Mesh)
	{
		return false;
	}
	// -NMOldHitRadii: the older, smaller part radii
	static const bool bOldR = FParse::Param(FCommandLine::Get(), TEXT("NMOldHitRadii"));
	auto RadiusOf = [](const ANMWrestler* W, int32 K) { return (bOldR || !W->Row.JointRadii.IsValidIndex(K)) ? WrestlerT().OldR[K] : W->Row.JointRadii[K]; };
	auto Joint = [](const ANMWrestler* W, int32 K)
	{
		FVector J = FVector::ZeroVector;
		W->PosedJoint(K, J);
		return J;
	};
	const FVector VicPelvis = Joint(Opponent, 1), VicHead = Joint(Opponent, 5);
	if (FVector2D::Distance(FVector2D(Joint(this, 1)), FVector2D(VicPelvis)) > 460.f)
	{
		return false;
	}
	float Low = VicPelvis.Z;
	for (int32 K = 1; K < 20; ++K)
	{
		Low = FMath::Min(Low, Joint(Opponent, K).Z);
	}
	const float High = Low + 180.f;
	TArray<int32, TInlineAllocator<3>> Groups;
	for (int32 G : DiveRow.DiveLimbGroups)
	{
		Groups.Add(G);
	}
	if (Groups.Num() == 0)
	{
		Groups.Add(DiveRow.DiveLimb);
	}
	float BestMargin = -1e6f;
	for (int32 G : Groups)
	{
		if (G <= 0 || G > 21)
		{
			continue;
		}
		for (int32 K : DiveLimbJoints[G])
		{
			if (K <= 0)
			{
				break;
			}
			const FVector L = Joint(this, K);
			if (L.Z < Low || L.Z > High)
			{
				continue;
			}
			const float DH = FVector2D::Distance(FVector2D(L), FVector2D(VicHead)), DP = FVector2D::Distance(FVector2D(L), FVector2D(VicPelvis));
			const float MH = RadiusOf(this, K) + RadiusOf(Opponent, 5), MP = RadiusOf(this, K) + RadiusOf(Opponent, 1);
			BestMargin = FMath::Max(BestMargin, FMath::Max(MH - DH, MP - DP));
			if (DH <= MH || DP <= MP)
			{
				UE_LOG(LogNMWrestler, Log, TEXT("NMHITD %s dive contact: joint %d, head %.1f <= %.1f or pelvis %.1f <= %.1f, u%d"), *Row.DisplayName, K, DH, MH, DP, MP, CurrentUpdate);
				LogHitTest(13, DiveRow.DiveLimbGroups, FVector2D::Distance(FVector2D(VicPelvis), FVector2D(Joint(this, 1))), true);
				return true;
			}
		}
	}
	UE_LOG(LogNMWrestler, Log, TEXT("NMHITD %s dive no contact: best margin %.1f, pelvis gap %.1f, u%d"), *Row.DisplayName, BestMargin, FVector2D::Distance(FVector2D(VicPelvis), FVector2D(Joint(this, 1))), CurrentUpdate);
	LogHitTest(13, DiveRow.DiveLimbGroups, FVector2D::Distance(FVector2D(VicPelvis), FVector2D(Joint(this, 1))), false);
	return false;
}

void ANMWrestler::StartDiveEscape(const FNMMoveRow& Dive)
{
	bRollingAway = true;
	const int32 Id = (DownPosture & 1) ? 0x2F4C : (Dive.RecordFlags & 0x10) ? 0x2F4A : 0x2F4B;
	PlayAnim(NMAnim(Id), false, 6);
	LastAction = Id == 0x2F4A ? TEXT("knees up") : TEXT("rolls away");
}

bool ANMWrestler::TryApronRunDive(const FNMPadFrame& Pad)
{
	if (MatchRuleWord() & NMRule::InstantRingOut)
	{
		return false;
	}
	// On the apron, the opponent outside, A held: the wrestler having the slot stands in for NM's own flag.
	if (!Opponent || !Pad.IsHeld(ENMButton::A) || Location != ENMLocation::Apron
		|| !(Opponent->Location == ENMLocation::Floor || Opponent->Location == ENMLocation::Table))
	{
		return false;
	}
	const FNMMoveRow* Row2 = FindMoveBySlot(0x110);
	UAnimMontage* K0 = Row2 ? Row2->AttackerMontage.Get() : nullptr;
	if (!K0)
	{
		return false;
	}
	DiveRow = *Row2;
	CurMove = *Row2;
	bDiveHit = bDiveLying = bDiveCrash = bDiveOutside = false;
	DiveTravelLeft = 0;
	ApronDiveTurnLeft = 0;
	RunVel = FVector2D::ZeroVector;
	SetState(ENMState::Dive);
	bApronRunDive = true;
	DiveStep = 20;
	PlayAnim(K0, false, 3);
	LastAction = FString::Printf(TEXT("apron run dive: %s"), *DiveRow.MoveName);
	return true;
}

void ANMWrestler::StepApronRunDive()
{
	int32 WFirst = 0, WLast = -1, AFirst = 0, ALast = -1;
	const bool bWin = NMNotifies::FindWindow(CurAnim, ENMWindow::Secondary, WFirst, WLast);
	const bool bAct = NMNotifies::FindWindow(CurAnim, ENMWindow::Active, AFirst, ALast);
	if (DiveStep == 20 && !bDiveHit && Opponent)
	{
		// Hits are tested only in the active window.
		const bool bTest = bAct && AnimFrame >= AFirst && AnimFrame <= ALast;
		const bool bDownOnly = AnimFrame == ALast && !(DiveRow.RecordFlags & 0x100);
		if (bTest)
		{
			FindBodyHit(9, [this, bDownOnly]()
			{
				if (bDownOnly ? ((Opponent->F80 & 8) && DiveContact()) : DiveHitsStanding())
				{
					if (Opponent->CounterDive(this))
					{
						return true;
					}
					bDiveHit = true;
					DiveStep = 21;
					NMTally::CountHit(this, HitKeepTarget ? HitKeepTarget.Get() : Opponent.Get(), 0);
					Opponent->ReceiveDiveHit(this, DiveRow);
				}
				return bDiveHit;
			});
		}
	}
	if (bWin && AnimFrame == WFirst && Opponent)
	{
		static const TCHAR* Names[6] = { nullptr, TEXT("pelvis"), TEXT("abdomen"), TEXT("chest"), TEXT("neck"), TEXT("head") };
		const FVector2D Me = PelvisWorld();
		const FVector2D T = FVector2D(NM::BoneGame(Opponent->Mesh, Names[FMath::Clamp(DiveRow.DiveAimJoint, 1, 5)]));
		const int32 C = bApronRunMinus ? (TransitSide + 3) & 3 : (TransitSide & 3);
		static const int32 D1F8[4] = { 0x200, 0x600, -0x600, -0x200 };
		const float CA = FMath::DegreesToRadians(NM::AngleToDeg(D1F8[C]));
		// The corner diagonal 60 beyond the ring's own skirt; a constant put the point inside a bigger ring's skirt.
		const float Diag = (NM::Ring().SkirtPlane + 60.f) * UE_SQRT_2;
		const FVector2D FloorPoint(Diag * FMath::Sin(CA), Diag * FMath::Cos(CA));
		auto ToA = [](const FVector2D& Dv) { return NM::DegToAngle(90.f - FMath::RadiansToDegrees(FMath::Atan2(Dv.Y, Dv.X))); };
		auto Wrap = [](int32 A) { A &= 0xFFF; return A >= 0x800 ? A - 0x1000 : A; };
		const int32 WedgeBase = ToA(FloorPoint - Me);
		int32 Aim = ToA(T - Me);
		const int32 D = Wrap(WedgeBase - Aim);
		if (!bApronRunMinus)
		{
			Aim = D < 0 ? WedgeBase : (D > 0x200 ? WedgeBase - 0x200 : Aim);
		}
		else
		{
			Aim = D > 0 ? WedgeBase : (D < -0x200 ? WedgeBase + 0x200 : Aim);
		}
		const float AimYaw = FRotator::NormalizeAxis(90.f - NM::AngleToDeg(Wrap(Aim)));
		const float Dist = FMath::Clamp(float(FVector2D::Distance(T, Me)), 100.f, 2.f * DiveRow.DiveRange * JumpScale());
		DiveLanding = Me + YawDir(AimYaw) * Dist;
		DiveFace = AimYaw;
		Location = ENMLocation::Floor;
		DiveTravelLeft = FMath::Max(1, WLast - WFirst + 1);
		ApronDiveTurnLeft = 6;
	}
	if (bWin && AnimFrame >= WFirst && AnimFrame <= WLast)
	{
		if (ApronDiveTurnLeft > 0)
		{
			const FVector2D P = PelvisWorld();
			const float Turn = FMath::FindDeltaAngleDegrees(Facing, DiveFace) / float(ApronDiveTurnLeft);
			const FVector2D Rel = Ground - P;
			const float R = FMath::DegreesToRadians(Turn);
			const FVector2D Rot(Rel.X * FMath::Cos(R) - Rel.Y * FMath::Sin(R), Rel.X * FMath::Sin(R) + Rel.Y * FMath::Cos(R));
			Ground = P + Rot;
			Facing = FRotator::NormalizeAxis(Facing + Turn);
			--ApronDiveTurnLeft;
		}
		if (DiveTravelLeft > 0)
		{
			Ground += (DiveLanding - DiveLimbGround()) / float(DiveTravelLeft);
			--DiveTravelLeft;
		}
	}
	if (bAct && AnimFrame >= ALast)
	{
		Location = ENMLocation::Floor;
		WorldCollide(4.f, MaskWhole, 0, nullptr, false);
	}
	if (!AnimAtLastFrame())
	{
		return;
	}
	bApronRunDive = false;
	if (!bDiveHit)
	{
		ChangeSpirit(DiveRow.DiveSpiritOnMiss, false);
		const int32 P = CommitAnimEnd();
		if (P >= 20 && P <= 47)
		{
			LoseHealth(25.f);
		}
		ApplyPosture(P, false);
		return;
	}
	ApplyPosture(CommitAnimEnd(), false);
}

namespace
{
	const TCHAR* const DiveAimNames[6] = { nullptr, TEXT("pelvis"), TEXT("abdomen"), TEXT("chest"), TEXT("neck"), TEXT("head") };
}

bool ANMWrestler::TrySpringboard(const FNMPadFrame& Pad)
{
	if (bWhipped || bCornerRun || (bNoInputRun && RopeHits == 0) || !Opponent || Location != ENMLocation::Ring
		|| Opponent->Location != ENMLocation::Ring || !Pad.WasPressed(ENMButton::A))
	{
		return false;
	}
	const FNMMoveRow* Row2 = FindMoveBySlot(0x116);
	if (!Row2 || !Row2->AttackerMontage.Get())
	{
		return false;
	}
	const float C = FVector2D::DotProduct(PelvisWorld(), ANMRopes::Outward(RunSide));
	const float Plane = NM::Ring().RopePlane;
	if (C < Plane - 100.f || C >= Plane - 50.f)
	{
		return false;
	}
	ReleaseHeld(0);
	DiveRow = *Row2;
	CurMove = *Row2;
	bDiveHit = bDiveLying = bDiveCrash = bDiveOutside = false;
	DiveTravelLeft = 0;
	ApronDiveTurnLeft = 0;
	SetState(ENMState::Dive, ENMSet::Next);
	bSpringboard = true;
	DiveStep = 0;
	LastAction = FString::Printf(TEXT("springboard: %s"), *DiveRow.MoveName);
	return true;
}

void ANMWrestler::StepSpringboard()
{
	const FVector2D N = ANMRopes::Outward(RunSide);
	const float Stop = NM::Ring().RopePlane - 50.f;
	if (DiveStep == 0)
	{
		if (RunMove(false) || State != ENMState::Dive)
		{
			return;
		}
		const float C = FVector2D::DotProduct(PelvisWorld(), N);
		if (C < Stop)
		{
			return;
		}
		Ground -= N * (C - Stop);
		RunVel = FVector2D::ZeroVector;
		PlayAnim(DiveRow.AttackerMontage.Get(), false, 1);
		DiveStep = 1;
		return;
	}
	StepDiveFlight(DirYaw(-N), 100.f, false);
}

void ANMWrestler::StepDiveFlight(TOptional<float> InwardYaw, float MinDistance, bool bDownOnly)
{
	const bool bToFloor = !InwardYaw.IsSet();
	int32 WFirst = 0, WLast = -1, AFirst = 0, ALast = -1;
	const bool bWin = NMNotifies::FindWindow(CurAnim, ENMWindow::Secondary, WFirst, WLast);
	const bool bAct = NMNotifies::FindWindow(CurAnim, ENMWindow::Active, AFirst, ALast);
	if (DiveStep == 1 && Opponent && bAct && AnimFrame >= AFirst && AnimFrame <= ALast)
	{
		// Standing targets, but at the last active frame a down one only; a diver in the ring takes no floor or cage target. The dives
		// for a lying man reach him on the last active frame alone, the one off a table only ever a standing man.
		const bool bLast = AnimFrame == ALast;
		const bool bLying = !bToFloor && bLast && (bDownOnly || !(DiveRow.RecordFlags & 0x100));
		const bool bNobody = bDownOnly && !bLast;
		FindBodyHit(bToFloor ? 0x1C : bDownOnly ? 6 : 9, [this, bLying, bNobody, bToFloor]()
		{
			if (!bNobody && Opponent->Location == (bToFloor ? ENMLocation::Floor : ENMLocation::Ring) && (bLying ? ((Opponent->F80 & 8) && DiveContact()) : DiveHitsStanding()))
			{
				if (Opponent->CounterDive(this))
				{
					return true;
				}
				bDiveHit = true;
				DiveStep = 2;
				NMTally::CountHit(this, HitKeepTarget ? HitKeepTarget.Get() : Opponent.Get(), 0);
				Opponent->ReceiveDiveHit(this, DiveRow);
			}
			return bDiveHit;
		});
	}
	if (bWin && AnimFrame == WFirst && Opponent)
	{
		const FVector2D Me = PelvisWorld();
		const FVector2D T = FVector2D(NM::BoneGame(Opponent->Mesh, DiveAimNames[FMath::Clamp(DiveRow.DiveAimJoint, 1, 5)]));
		const float Limit = NM::AngleToDeg(0xE3);
		const float ToHim = DirYaw(T - Me);
		const float Aim = bToFloor ? ToHim : FRotator::NormalizeAxis(InwardYaw.GetValue()
			+ FMath::Clamp(FMath::FindDeltaAngleDegrees(InwardYaw.GetValue(), ToHim), -Limit, Limit));
		const float Dist = FMath::Max(MinDistance, FMath::Min(float(FVector2D::Distance(T, Me)), 2.f * DiveRow.DiveRange * JumpScale()));
		DiveLanding = Me + YawDir(Aim) * Dist;
		DiveFace = bToFloor ? Aim : FRotator::NormalizeAxis(Aim + 180.f);
		if (bToFloor)
		{
			Location = ENMLocation::Floor;
		}
		DiveTravelLeft = FMath::Max(1, WLast - WFirst + 1);
		ApronDiveTurnLeft = 6;
	}
	if (bWin)
	{
		StepDiveTravel(WFirst, WLast);
	}
	if (bAct && AnimFrame >= ALast)
	{
		WorldCollide(4.f, MaskWhole, 0, nullptr, false);
	}
	if (!AnimAtLastFrame())
	{
		return;
	}
	bSpringboard = bRingDive = false;
	if (!bDiveHit)
	{
		ChangeSpirit(DiveRow.DiveSpiritOnMiss, false);
	}
	const int32 P = CommitAnimEnd();
	if (bToFloor)
	{
		PendingHeight = Location;
		bHeightPending = true;
	}
	if (!bDiveHit && P >= 20 && P <= 47)
	{
		LoseHealth(25.f);
	}
	ApplyPosture(P, false);
}

void ANMWrestler::StepDiveTravel(int32 WFirst, int32 WLast)
{
	if (AnimFrame < WFirst || AnimFrame > WLast)
	{
		return;
	}
	if (ApronDiveTurnLeft > 0)
	{
		const FVector2D P = PelvisWorld();
		const float Turn = FMath::FindDeltaAngleDegrees(Facing, DiveFace) / float(ApronDiveTurnLeft);
		const FVector2D Rel = Ground - P;
		const float R = FMath::DegreesToRadians(Turn);
		Ground = P + FVector2D(Rel.X * FMath::Cos(R) - Rel.Y * FMath::Sin(R), Rel.X * FMath::Sin(R) + Rel.Y * FMath::Cos(R));
		Facing = FRotator::NormalizeAxis(Facing + Turn);
		--ApronDiveTurnLeft;
	}
	if (DiveTravelLeft > 0)
	{
		Ground += (DiveLanding - DiveLimbGround()) / float(DiveTravelLeft);
		--DiveTravelLeft;
	}
}

void ANMWrestler::StartRingDive(const FNMMoveRow& Dive, const FVector2D& Target, float Yaw, float InwardYaw)
{
	ReleaseHeld(0);
	DiveRow = Dive;
	CurMove = Dive;
	bDiveHit = bDiveLying = bDiveCrash = bDiveOutside = false;
	DiveTravelLeft = 0;
	ApronDiveTurnLeft = 0;
	WalkDir = -1;
	SetState(ENMState::Dive);
	bRingDive = true;
	RingDiveInward = InwardYaw;
	DiveStep = 1;
	PlayAnim(DiveRow.AttackerMontage.Get(), false, 3);
	int32 First = 0, Last = -1;
	if (Opponent && (Opponent->F80 & 8) && NMNotifies::FindWindow(CurAnim, ENMWindow::Active, First, Last))
	{
		Opponent->DownTimer += First / 2;
	}
	const FVector2D Pelvis = PelvisWorld();
	PrevGround += Pelvis - Ground;
	Ground = Pelvis;
	RopePlaceLeft = 7;
	RopePlaceVel = (Target - Ground) / 7.f;
	RopePlaceTurn = FMath::FindDeltaAngleDegrees(Facing, Yaw) / 7.f;
	LastAction = FString::Printf(TEXT("dive: %s"), *DiveRow.MoveName);
}

void ANMWrestler::StepRingDive()
{
	// func_8013B34C, func_8013B538
	if (RopePlaceLeft > 0)
	{
		Ground += RopePlaceVel;
		Vel288 = RopePlaceVel;
		Facing = FRotator::NormalizeAxis(Facing + RopePlaceTurn);
		--RopePlaceLeft;
	}
	const bool bToFloor = DiveRow.Slot != 0x10D && DiveRow.Slot != 0x10E;
	StepDiveFlight(bToFloor ? TOptional<float>() : TOptional<float>(RingDiveInward), DiveRow.Slot == 0x10D ? 100.f : 60.f, !bToFloor);
}

bool ANMWrestler::TryCornerDive(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// func_8013E280
	const FVector2D In = StickToWorld(Pad.Stick, CameraYawDeg);
	const FNMMoveRow* Dive = FindMoveBySlot(0x10E);
	if (!Dive || !Dive->AttackerMontage.Get() || !Opponent || Opponent->Location != ENMLocation::Ring || !(Opponent->F80 & 8)
		|| In.Size() < Config->StickThreshold)
	{
		return false;
	}
	for (int32 C = 0; C < 4; ++C)
	{
		if (FVector2D::Distance(Ground, PostOf(C)) <= 56.57f && FMath::Abs(FMath::FindDeltaAngleDegrees(YawOf(In), FacePostYaw(C))) <= 22.5f && CornerFree(C))
		{
			Corner = C;
			const FVector2D Post = PostOf(C);
			StartRingDive(*Dive, Post - FVector2D(FMath::Sign(Post.X), FMath::Sign(Post.Y)) * (NM::Ring().CornerStand / UE_SQRT_2), FacePostYaw(C), IntoRingYaw(C));
			return true;
		}
	}
	return false;
}

int32 ANMWrestler::RopeSideHeld(const FNMPadFrame& Pad, float CameraYawDeg) const
{
	// NM collides the walk before its rope tests; here collision runs after the handler, so the touch is read here: the walk's pelvis
	// circle at a rope plane with the stick pushing into it.
	const FVector2D In = StickToWorld(Pad.Stick, CameraYawDeg);
	const float Plane = NM::Ring().RopePlane;
	int32 Side = -1;
	if (In.Size() >= Config->StickThreshold)
	{
		for (int32 S = 0; S < 4; ++S)
		{
			const FVector2D Out = ANMRopes::Outward(S);
			const float Reach = FMath::Max(FVector2D::DotProduct(Ground, Out), FVector2D::DotProduct(PelvisWorld(), Out));
			if (Reach >= Plane - 32.f && FVector2D::DotProduct(In.GetSafeNormal(), Out) > 0.5f)
			{
				Side = S;
			}
		}
	}
	return Side;
}

bool ANMWrestler::TryRopeMoonsault(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// func_8013D630
	const FNMMoveRow* Dive = FindMoveBySlot(0x10D);
	if (!Pad.WasPressed(ENMButton::A) || !Dive || !Dive->AttackerMontage.Get() || !Opponent || Opponent->Location != ENMLocation::Ring || !(Opponent->F80 & 8))
	{
		return false;
	}
	for (int32 C = 0; C < 4; ++C)
	{
		if (FVector2D::Distance(Ground, PostOf(C)) <= 56.57f)
		{
			return false;
		}
	}
	const int32 Side = RopeSideHeld(Pad, CameraYawDeg);
	if (Side < 0)
	{
		return false;
	}
	const FVector2D Out = ANMRopes::Outward(Side), P = PelvisWorld();
	RunSide = Side;
	StartRingDive(*Dive, P - Out * (FVector2D::DotProduct(P, Out) - (NM::Ring().RopePlane - 50.f)), DirYaw(Out), DirYaw(-Out));
	return true;
}

bool ANMWrestler::TryTableDive(const FNMPadFrame& Pad, float CameraYawDeg)
{
	if (!Pad.WasPressed(ENMButton::A) || !Opponent || Opponent->Location != ENMLocation::Floor || (MatchRuleWord() & NMRule::InstantRingOut))
	{
		return false;
	}
	const FVector2D In = StickToWorld(Pad.Stick, CameraYawDeg);
	FNMFace Edge;
	if (In.Size() < Config->StickThreshold || !ProbeSphere(FVector2D::ZeroVector, 32.f, Edge) || FVector2D::DotProduct(In.GetSafeNormal(), Edge.N) > -0.7071f
		|| FVector2D::DotProduct(YawDir(YawToOpponent()), Edge.N) >= -0.1736f)
	{
		return false;
	}
	const FNMMoveRow* Rec = Props ? Props->GenericRecord(0x4B) : nullptr;
	if (!Rec || !NMAnim(0x330D))
	{
		return false;
	}
	FNMMoveRow Dive = *Rec;
	Dive.AttackerMontage = NMAnim(0x330D);
	StartRingDive(Dive, PelvisWorld(), Facing, 0.f);
	RopePlaceLeft = 0;
	LastAction = TEXT("dives off the table");
	return true;
}

bool ANMWrestler::TryApronDiveIn(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// An A press at the apron's inner wall with the D-pad held into it (on the apron the circle rides the wall);
	// a tag match's illegal man may not dive in unless allowed out of his corner.
	if (!Pad.WasPressed(ENMButton::A) || !Opponent || Location != ENMLocation::Apron || Opponent->Location != ENMLocation::Ring || !TagAllowedOut())
	{
		return false;
	}
	const FVector2D In = StickToWorld(Pad.Stick, CameraYawDeg);
	if (In.Size() < Config->StickThreshold || FVector2D::DotProduct(In.GetSafeNormal(), -ANMRopes::Outward(TransitSide & 3)) < 0.7071f)
	{
		return false;
	}
	// The slot by whether the opponent is down, pinned or held; the slot must be the wrestler's.
	const bool bDown = (Opponent->F80 & 8) != 0;
	int32 DiveSlot = 0;
	if (Opponent->State == ENMState::BackCarried)
	{
		DiveSlot = Opponent->BackStep < 3 ? 0x119 : 0x111;
	}
	else if (Opponent->State == ENMState::HoldVictim || Opponent->State == ENMState::HoldAttacker)
	{
		DiveSlot = (!Opponent->bCoverPin && (Opponent->CurMove.Part2Flags & 0x800000)) ? 0x111 : 0x112;
	}
	else if (IsSpecial() && !bDown && FindMoveBySlot(0x113))
	{
		DiveSlot = 0x113;
	}
	else
	{
		DiveSlot = bDown ? 0x112 : 0x111;
	}
	const FNMMoveRow* Row2 = FindMoveBySlot(DiveSlot);
	if (!Row2 || !Row2->AttackerMontage.Get())
	{
		return false;
	}
	ReleaseHeld(0);
	DiveRow = *Row2;
	CurMove = *Row2;
	bDiveHit = bDiveLying = bDiveCrash = bDiveOutside = false;
	DiveTravelLeft = 0;
	ApronDiveTurnLeft = 0;
	WalkDir = -1;
	SetState(ENMState::Dive);
	bApronDiveIn = true;
	DiveStep = 1;
	PlayAnim(DiveRow.AttackerMontage.Get(), false, 3);
	LastAction = FString::Printf(TEXT("off the apron into the ring: %s"), *DiveRow.MoveName);
	return true;
}

void ANMWrestler::StepApronDiveIn()
{
	int32 WFirst = 0, WLast = -1, AFirst = 0, ALast = -1;
	const bool bWin = NMNotifies::FindWindow(CurAnim, ENMWindow::Secondary, WFirst, WLast);
	const bool bAct = NMNotifies::FindWindow(CurAnim, ENMWindow::Active, AFirst, ALast);
	const bool bLyingSlot = DiveRow.Slot == 0x112;
	if (DiveStep == 1 && Opponent && bAct && AnimFrame >= AFirst && AnimFrame <= ALast)
	{
		const bool bLastActive = AnimFrame == ALast;
		FindBodyHit(DiveRow.Slot == 0x119 ? 0x10 : bLyingSlot ? 0xB : 0xA, [this, bLyingSlot, bLastActive]()
		{
			const bool bHeld = Opponent->State == ENMState::HoldVictim || Opponent->State == ENMState::HoldAttacker;
			const bool bHit = DiveRow.Slot == 0x119 ? (Opponent->State == ENMState::BackCarried && DiveContact())
				: bLyingSlot ? (bLastActive && ((Opponent->F80 & 8) || bHeld) && DiveContact()) : DiveHitsStanding();
			if (bHit && Opponent->CounterDive(this))
			{
				return true;
			}
			if (bHit)
			{
				bDiveHit = true;
				DiveStep = 2;
				if (bLyingSlot && !bHeld)
				{
					Opponent->ReceiveGroundHit(this, 30, DiveRow);
				}
				else
				{
					Opponent->ReceiveDiveHit(this, DiveRow);
				}
			}
			return bDiveHit;
		});
	}
	if (bWin && AnimFrame == WFirst && Opponent)
	{
		const FVector2D Me = PelvisWorld();
		const FVector2D T = FVector2D(NM::BoneGame(Opponent->Mesh, DiveAimNames[FMath::Clamp(DiveRow.DiveAimJoint, 1, 5)]));
		const float Limit = NM::AngleToDeg(0x155);
		const float Aim = FRotator::NormalizeAxis(Facing + FMath::Clamp(FMath::FindDeltaAngleDegrees(Facing, DirYaw(T - Me)), -Limit, Limit));
		const float Dist = FMath::Max(100.f, FMath::Min(float(FVector2D::Distance(T, Me)), 2.f * DiveRow.DiveRange * JumpScale()));
		DiveLanding = Me + YawDir(Aim) * Dist;
		DiveFace = Aim;
		Location = ENMLocation::Ring;
		DiveTravelLeft = FMath::Max(1, WLast - WFirst + 1);
		ApronDiveTurnLeft = 6;
	}
	if (bWin)
	{
		StepDiveTravel(WFirst, WLast);
	}
	if (bAct && AnimFrame >= ALast)
	{
		WorldCollide(4.f, MaskWhole, 0, nullptr, false);
	}
	if (!AnimAtLastFrame())
	{
		return;
	}
	bApronDiveIn = false;
	if (!bDiveHit)
	{
		ChangeSpirit(DiveRow.DiveSpiritOnMiss, false);
	}
	const int32 P = CommitAnimEnd();
	int32 Code = 0;
	if (NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code) && Code >= 1 && Code <= 3)
	{
		Location = Code == 2 ? ENMLocation::Floor : Code == 3 ? ENMLocation::Apron : ENMLocation::Ring;
	}
	PendingHeight = Location;
	bHeightPending = true;
	if (!bDiveHit && P >= 20 && P <= 47)
	{
		LoseHealth(25.f);
	}
	ApplyPosture(P, false);
}

bool ANMWrestler::TryRopeOutside(const FNMPadFrame& Pad, float CameraYawDeg)
{
	if (MatchRuleWord() & NMRule::InstantRingOut)
	{
		return false;
	}
	if (!Pad.WasPressed(ENMButton::A) || !Opponent || Location != ENMLocation::Ring
		|| !(Opponent->Location == ENMLocation::Floor || Opponent->Location == ENMLocation::Table))
	{
		return false;
	}
	const float Plane = NM::Ring().RopePlane;
	const int32 Side = RopeSideHeld(Pad, CameraYawDeg);
	if (Side < 0)
	{
		return false;
	}
	LastFace = FNMFace();
	LastFace.N = -ANMRopes::Outward(Side);
	LastFace.A = ANMRopes::Outward(Side) * Plane - ANMRopes::AlongAxis(Side) * Plane;
	LastFace.B = ANMRopes::Outward(Side) * Plane + ANMRopes::AlongAxis(Side) * Plane;
	LastFace.Id = 1 + Side;
	bHasLastFace = true;
	const FNMMoveRow* Row2 = FindMoveBySlot(0x10C);
	const bool bDive = Row2 && Row2->AttackerMontage.Get() && NMAnim(0x2F47);
	if (!bDive && !NMAnim(0x2F48))
	{
		return false;
	}
	ReleaseHeld(0);
	if (bDive)
	{
		DiveRow = *Row2;
		CurMove = *Row2;
	}
	bDiveHit = bDiveLying = bDiveCrash = bDiveOutside = false;
	WalkDir = -1;
	SetState(ENMState::Dive, ENMSet::Rerun);
	bRopeOutside = true;
	bRopeOutsideDive = bDive;
	DiveStep = 0;
	LastAction = bDive ? FString::Printf(TEXT("over the top rope: %s"), *DiveRow.MoveName) : FString(TEXT("on the ropes"));
	return true;
}

bool ANMWrestler::TryApronDiveOut(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// The apron dive: an A press at the apron's outer edge with the D-pad held toward it; on the apron the circle always rides the
	// outer edge, so the D-pad decides.
	if (!Pad.WasPressed(ENMButton::A) || !Opponent || Location != ENMLocation::Apron
		|| !(Opponent->Location == ENMLocation::Floor || Opponent->Location == ENMLocation::Table))
	{
		return false;
	}
	if (MatchRuleWord() & NMRule::InstantRingOut)
	{
		return false;
	}
	const FNMMoveRow* Row2 = FindMoveBySlot(0x10F);
	if (!Row2 || !Row2->AttackerMontage.Get())
	{
		return false;
	}
	const FVector2D In = StickToWorld(Pad.Stick, CameraYawDeg);
	if (In.Size() < Config->StickThreshold || FVector2D::DotProduct(In.GetSafeNormal(), ANMRopes::Outward(TransitSide & 3)) < 0.7071f)
	{
		return false;
	}
	// Then as the rope dive's aim, to the floor and not steered.
	ReleaseHeld(0);
	DiveRow = *Row2;
	CurMove = *Row2;
	bDiveHit = bDiveLying = bDiveCrash = bDiveOutside = false;
	WalkDir = -1;
	SetState(ENMState::Dive);
	bRopeOutside = bRopeOutsideDive = true;
	DiveStep = 3;
	PlayAnim(DiveRow.AttackerMontage.Get(), false, 3);
	LastAction = FString::Printf(TEXT("off the apron: %s"), *DiveRow.MoveName);
	return true;
}

void ANMWrestler::StepRopeOutside()
{
	const FString K0Name = GetNameSafe(DiveRow.AttackerMontage.Get());
	const bool bOwnStepUp = bRopeOutsideDive && K0Name.StartsWith(TEXT("A_")) && FParse::HexNumber(*K0Name.Mid(2)) >= 0xC000;
	switch (DiveStep)
	{
	case 0:
	{
		UAnimMontage* First = (bRopeOutsideDive && !bOwnStepUp) ? NMAnim(0x2F47) : BaseAnim(WalkFields[WalkIndex(FMath::FindDeltaAngleDegrees(Facing, 90.f))]);
		PlayAnim(First, false, 2);
		const float Inside = FVector2D::DotProduct(PelvisWorld() - LastFace.A, LastFace.N);
		RopePlaceVel = LastFace.N * ((47.f - Inside) / 7.f);
		RopePlaceTurn = FMath::FindDeltaAngleDegrees(Facing, DirYaw(-LastFace.N)) / 7.f;
		RopePlaceLeft = 7;
		DiveStep = 1;
	}
		[[fallthrough]];
	case 1:
		Ground += RopePlaceVel;
		Vel288 = RopePlaceVel;
		Facing = FRotator::NormalizeAxis(Facing + RopePlaceTurn);
		if (--RopePlaceLeft >= 1)
		{
			return;
		}
		if (!bRopeOutsideDive)
		{
			PlayAnim(NMAnim(0x2F48), false, 2);
			DiveStep = 5;
			return;
		}
		DiveStep = 2;
		return;
	case 2:
		if (!bOwnStepUp && !AnimAtLastFrame())
		{
			return;
		}
		PlayAnim(DiveRow.AttackerMontage.Get(), false, 1);
		DiveStep = 3;
		return;
	case 3:
	case 4:
	{
		int32 WFirst = 0, WLast = -1, AFirst = 0, ALast = -1;
		const bool bWin = NMNotifies::FindWindow(CurAnim, ENMWindow::Secondary, WFirst, WLast);
		const bool bAct = NMNotifies::FindWindow(CurAnim, ENMWindow::Active, AFirst, ALast);
		if (bWin && AnimFrame == WFirst)
		{
			Location = ENMLocation::Floor;
		}
		// A ring diver takes no floor target, so the test starts once he is on the floor.
		if (DiveStep == 3 && Opponent && bAct && AnimFrame >= AFirst && AnimFrame <= ALast && Location == ENMLocation::Floor)
		{
			const bool bDownOnly = AnimFrame == ALast && !(DiveRow.RecordFlags & 0x100);
			FindBodyHit(5, [this, bDownOnly]()
			{
				if (Opponent->Location == ENMLocation::Floor && (bDownOnly ? ((Opponent->F80 & 8) && DiveContact()) : DiveHitsStanding()))
				{
					if (Opponent->CounterDive(this))
					{
						return true;
					}
					bDiveHit = true;
					DiveStep = 4;
					NMTally::CountHit(this, HitKeepTarget ? HitKeepTarget.Get() : Opponent.Get(), 0);
					Opponent->ReceiveDiveHit(this, DiveRow);
				}
				return bDiveHit;
			});
		}
		if (bAct && AnimFrame >= ALast)
		{
			WorldCollide(4.f, MaskWhole, 0, nullptr, false);
		}
		if (!AnimAtLastFrame())
		{
			return;
		}
		bRopeOutside = bRopeOutsideDive = false;
		if (!bDiveHit)
		{
			ChangeSpirit(DiveRow.DiveSpiritOnMiss, false);
		}
		const int32 P = CommitAnimEnd();
		int32 Code = 0;
		if (NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code) && Code >= 1 && Code <= 3)
		{
			Location = Code == 2 ? ENMLocation::Floor : Code == 3 ? ENMLocation::Apron : ENMLocation::Ring;
		}
		PendingHeight = Location;
		bHeightPending = true;
		if (!bDiveHit && P >= 20 && P <= 47)
		{
			LoseHealth(25.f);
		}
		ApplyPosture(P, false);
		return;
	}
	default:
		// The gesture: only the two ropes across the touched one collide, so the touched rope doesn't push him off it.
		if (!AnimAtLastFrame())
		{
			return;
		}
		bRopeOutside = false;
		ChangeSpirit(5.f, false);
		ApplyPosture(CommitAnimEnd(), false);
		return;
	}
}

void ANMWrestler::StepDive()
{
	BreakTableAtDamageFrame();
	if (bApronRunDive)
	{
		StepApronRunDive();
		return;
	}
	if (bSpringboard)
	{
		StepSpringboard();
		return;
	}
	if (bRingDive)
	{
		StepRingDive();
		return;
	}
	if (bRopeOutside)
	{
		StepRopeOutside();
		return;
	}
	if (bApronDiveIn)
	{
		StepApronDiveIn();
		return;
	}
	if (bDiveOutside && DiveStep >= 2 && DiveTravelLeft <= 0 && BaseZOffset != 0.f)
	{
		HeightLevel = ENMLocation::Floor;
		BaseZOffset = 0.f;
		BaseZStep = 0.f;
	}
	switch (DiveStep)
	{
	case 0:
	{
		static const TCHAR* Names[6] = { nullptr, TEXT("pelvis"), TEXT("abdomen"), TEXT("chest"), TEXT("neck"), TEXT("head") };
		const FVector T = NM::BoneGame(Opponent->Mesh, Names[FMath::Clamp(DiveRow.DiveAimJoint, 1, 5)]);
		const FVector2D ToT = FVector2D(T) - Ground;
		float Dist = FMath::Clamp(ToT.Size(), bDiveFromLadder ? 120.f : 60.f, FMath::Max(bDiveFromLadder ? 120.f : 60.f, 2.f * DiveRow.DiveRange * JumpScale()));
		bDiveOutOfRange = 2.f * DiveRow.DiveRange * JumpScale() <= ToT.Size();
		bDiveEscape = false;
		bDiveOutside = Opponent->Location != ENMLocation::Ring;
		const float In = bDiveOutside ? FacePostYaw(Corner) : IntoRingYaw(Corner);
		const float Limit = bDiveOutside ? 109.7f : 40.f;
		float Angle = FRotator::NormalizeAxis(In + FMath::Clamp(FMath::FindDeltaAngleDegrees(In, YawOf(ToT)), -Limit, Limit));
		if (bDiveFromLadder)
		{
			Angle = ToT.IsNearlyZero() ? Facing : YawOf(ToT);
			const bool bFromRing = Location == ENMLocation::Ring;
			FVector2D Land = Ground + YawDir(Angle) * Dist;
			const float Reach = FMath::Max(FMath::Abs(Land.X), FMath::Abs(Land.Y)), Own = FMath::Max(FMath::Abs(Ground.X), FMath::Abs(Ground.Y));
			bool bToFloor = !bFromRing;
			if (Reach > 280.f) { bToFloor = true; }
			else if (Reach <= 230.f) { bToFloor = false; }
			else
			{
				Dist = FMath::Max(0.f, Dist - 50.f);
				bToFloor = bFromRing ? Own > 280.f : !(Own < 280.f);
			}
			// The base comes down to the landing level over the flight, measured before 0x2F3B's height anchor lowers it.
			LadderDiveDrop = BaseZ() - ((bToFloor ? 0.f : NM::Ring().MatZ) + 23.7f);
			LadderDiveToFloor = bToFloor;
			bDiveOutside = false;
			Location = bToFloor ? ENMLocation::Floor : ENMLocation::Ring;
		}
		else if (bDiveOutside)
		{
			Location = ENMLocation::Floor;
		}
		else
		{
			Location = ENMLocation::Ring;
		}
		DiveLanding = Ground + YawDir(Angle) * Dist;
		DiveFace = FRotator::NormalizeAxis(Angle + ((DiveRow.RecordFlags & 8) ? 180.f : 0.f));
		bDiveHit = bDiveCrash = false;
		PlayAnim(NMAnim(0x2F3B), false, bDiveFromLadder ? 9 : 1);
		DiveStep = 1;
		LastAction = FString::Printf(TEXT("dive: %s"), *DiveRow.MoveName);
		[[fallthrough]];
	}
	case 1:
		TurnToward(DiveFace, 11.95f);
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, DiveFace)) < 0.5f)
		{
			Facing = DiveFace;
			// The ladder start's own blend is replaced by 0x2F3B's in the same update.
			PlayAnim(DiveRow.AttackerMontage.Get(), false, 1);
			int32 First = 0, Last = -1;
			DiveTravelLeft = NMNotifies::FindWindow(CurAnim, ENMWindow::Secondary, First, Last) ? FMath::Max(1, Last - First + 1) : 1;
			BaseZStep = bDiveOutside ? -90.f / float(DiveTravelLeft) : 0.f;
			if (bDiveFromLadder)
			{
				BaseZStep = -LadderDiveDrop / float(DiveTravelLeft);
			}
			DiveStep = 2;
		}
		return;
	case 2:
	{
		// Over the travel window the body is steered so the limb point reaches the landing point.
		if (Notes.In(ENMWindow::Secondary) && DiveTravelLeft > 0)
		{
			Ground += (DiveLanding - DiveLimbGround()) / float(DiveTravelLeft);
			BaseZOffset += BaseZStep;
			--DiveTravelLeft;
		}
		int32 First = 0, Last = -1;
		const bool bWindow = NMNotifies::FindWindow(CurAnim, ENMWindow::Active, First, Last);
		DiveAtLadder();
		if (Notes.In(ENMWindow::Secondary))
		{
			ReleaseDiveLadderSlot();
		}
		if (!bDiveHit && !bDiveLying && Notes.In(ENMWindow::Active))
		{
			FindBodyHit(0xD, [this]()
			{
				if (!DiveHitsStanding())
				{
					return false;
				}
				if (Opponent->CounterDive(this))
				{
					return true;
				}
				bDiveHit = true;
				if (Opponent->State == ENMState::RopeStagger)
				{
					Opponent->StartOverTop(true, false, Opponent->RopeSide);
				}
				else if (Opponent->Location == ENMLocation::Apron)
				{
					// no damage from the dive itself, only from the landing
					Opponent->CreditSlot = Slot;
					Opponent->StartApronKnockOff(0x800);
				}
				else
				{
					Opponent->ReceiveDiveHit(this, DiveRow);
				}
				return true;
			});
		}
		if (!bDiveHit && bDiveLying && bWindow && AnimFrame == Last)
		{
			// At the top of the jump only a down target counts. A flagged victim is still lying here and is found as usual. With more than
			// two, the body found stays the target until he is landed on.
			FindBodyHit(0xE, [this]()
			{
				bDiveHit = (Opponent->F80 & 9) == 8 && !Opponent->bRollingAway && DiveContact();
				return bDiveHit;
			}, 0, true);
		}
		if (!AnimAtLastFrame())
		{
			return;
		}
		if (bDiveFromLadder)
		{
			bDiveFromLadder = false;
			HeightLevel = LadderDiveToFloor ? ENMLocation::Floor : ENMLocation::Ring;
			BaseZOffset = 0.f;
			BaseZStep = 0.f;
			PrevBaseZ = BaseZ();
		}
		if (!bDiveLying)
		{
			if (!bDiveHit)
			{
				ChangeSpirit(DiveRow.DiveSpiritOnMiss, false);
			}
			const int32 P = CommitAnimEnd();
			if (bDiveHit)
			{
				NMTally::CountHit(this, Opponent, 0);
			}
			if (!bDiveHit && P >= 20 && P <= 47)
			{
				LoseHealth(FMath::TruncToFloat(25.f * LadderDiveScale));
			}
			ApplyPosture(P, false);
			return;
		}
		CommitAnimEnd();
		bDiveCrash = false;
		if (bDiveHit && bDiveEscape && Opponent->State == ENMState::Down)
		{
			const bool bKnees = !(Opponent->DownPosture & 1) && (DiveRow.RecordFlags & 0x10);
			Opponent->StartDiveEscape(DiveRow);
			bDiveCrash = !bKnees;
			PlayAnim((bKnees ? DiveRow.ExitReceiverMontage : DiveRow.ExitAttackerMontage).Get(), false, 1);
			LastAction = bKnees ? TEXT("dive onto the knees") : TEXT("missed dive (rolled away)");
		}
		else if (bDiveHit)
		{
			const float AimOff = FMath::Abs(FMath::FindDeltaAngleDegrees(Opponent->Facing, DiveFace));
			const bool bPinPose = !bDiveOutOfRange && !(Opponent->DownPosture & 1) && AimOff >= 60.f && AimOff < 120.f;
			if ((DiveRow.RecordFlags & 0x200) && bPinPose && TryDivePin(DiveRow))
			{
				EndBodyHit(true);
				NMTally::CountHit(this, Opponent, 0);
				return;
			}
			const TObjectPtr<UAnimMontage> K = (DiveRow.RecordFlags & 0x200) && !bPinPose && DiveRow.WinAttackerMontage != nullptr
				? DiveRow.WinAttackerMontage : DiveRow.ReceiverMontage;
			PlayAnim(K.Get(), false, 1);
			Opponent->ReceiveGroundHit(this, 30, DiveRow);
		}
		else
		{
			bDiveCrash = true;
			PlayAnim(DiveRow.ExitAttackerMontage.Get(), false, 1);
			LastAction = TEXT("missed dive");
		}
		EndBodyHit(false);
		DiveStep = 3;
		return;
	}
	default:
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			if (bDiveHit && !bDiveCrash && !bDiveEscape)
			{
				NMTally::CountHit(this, Opponent, 0);
			}
			if (bDiveCrash)
			{
				ChangeSpirit(DiveRow.DiveSpiritOnMiss, false);
				if (P >= 20 && P <= 47)
				{
					LoseHealth(FMath::TruncToFloat(25.f * LadderDiveScale));
				}
			}
			else if (bDiveEscape && CurAnim == DiveRow.ExitReceiverMontage.Get())
			{
				LoseHealth(FMath::TruncToFloat(30.f * LadderDiveScale));
			}
			ApplyPosture(P, false);
		}
		return;
	}
}

void ANMWrestler::ReceiveDiveHit(ANMWrestler* Attacker, const FNMMoveRow& Dive)
{
	// A victim lying down takes the hit while down. A dive that finds a man in a pin or hold breaks it up: both leave
	// through the interrupted exit, with nothing else happening to either. A dive on a man held up on shoulders hits him or the holder.
	if (State == ENMState::BackCarried && BackStep == 2 && Opponent && Opponent->State == ENMState::BackCarry && Opponent->BackStep == 2)
	{
		Opponent->Back9C |= 0x10;
		Opponent->bBackHitBehind = FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, FRotator::NormalizeAxis(Attacker->Facing
			+ 0.5f * FMath::FindDeltaAngleDegrees(Attacker->Facing, DirYaw(Ground - Attacker->Ground))))) < 90.f;
		BackHitter = Attacker;
		BackHitRecord = Dive;
		UE_LOG(LogNMWrestler, Log, TEXT("%s's dive hits %s, held up by %s"), *Attacker->Row.DisplayName, *Row.DisplayName, *Opponent->Row.DisplayName);
		return;
	}
	if (State == ENMState::BackCarry && BackStep == 2)
	{
		Back9C |= 4;
		BackHitter = Attacker;
		BackHitRecord = Dive;
		UE_LOG(LogNMWrestler, Log, TEXT("%s's dive hits %s, who holds a man up"), *Attacker->Row.DisplayName, *Row.DisplayName);
		return;
	}
	if (State == ENMState::HoldAttacker || State == ENMState::HoldVictim)
	{
		ANMWrestler* Att = State == ENMState::HoldAttacker ? this : Opponent.Get();
		if (Att && Att->State == ENMState::HoldAttacker)
		{
			Att->HoldBits |= 0x10;
			UE_LOG(LogNMWrestler, Log, TEXT("%s's dive breaks up %s's %s"), *Attacker->Row.DisplayName, *Att->Row.DisplayName,
				Att->CurMove.Continuation == 2 ? TEXT("cover") : TEXT("hold"));
		}
		return;
	}
	ReleaseHeld(0);
	CreditSlot = Attacker->Slot;
	if (Attacker->PartnerBody() != this)
	{
		Opponent = Attacker;
	}
	if (State == ENMState::Ladder && bOnLadder)
	{
		LadderHitBits = 3;
		LadderHitBy = Attacker;
		LadderHitRecord = Dive;
		LadderPrevState = LadderState;
		StartLadderState(0xB2);
		return;
	}
	if (F80 & 8)
	{
		ReceiveGroundHit(Attacker, 30, Dive);
		return;
	}
	if (State == ENMState::Taunt)
	{
		ChangeSpirit(-10.f, true);
	}
	HitFlags70 = 0;
	const float DiverFacing = Attacker->GetCageState() == 0xCF ? FRotator::NormalizeAxis(Attacker->Facing + 180.f) : Attacker->Facing;
	bHitFromBehind = FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, FRotator::NormalizeAxis(DiverFacing
		+ 0.5f * FMath::FindDeltaAngleDegrees(DiverFacing, DirYaw(Ground - Attacker->Ground))))) < 90.f;
	if (TryKnockOut(Attacker, Dive, 0))
	{
		return;
	}
	ApplyHit(Attacker, Dive);
	const float AttackYaw = FRotator::NormalizeAxis(DiverFacing
		+ 0.5f * FMath::FindDeltaAngleDegrees(DiverFacing, DirYaw(Ground - Attacker->Ground)));
	const bool bFromBehind = FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, AttackYaw)) < 90.f;
	bHitFromBehind = bFromBehind;
	bHitRunning = false;
	if (State == ENMState::TreeOfWoe)
	{
		PlayAnim(NMAnim(0x2F30), false, 3);
		CornerStep = 2;
		LastAction = TEXT("knocked off the turnbuckle by the dive");
		return;
	}
	if (State == ENMState::CornerDazed && IsCornerEC1())
	{
		const bool bFacesPost = bCornerBack;
		WalkDir = -1;
		bDownReact = false;
		bKnockedDown = false;
		HitOutcome = 0;
		SetState(ENMState::HitReact);
		PlayAnim(NMAnim(0x2F20 + (bFacesPost ? 1 : 0)), false, 3);
		LastAction = TEXT("knocked out of the corner by the dive");
		return;
	}
	const bool bSlide = Dive.Slot == 0x109 || Dive.Slot == 0x10A;
	if (!bSlide && Location == ENMLocation::Ring && FMath::RandRange(0, 999) <= 100)
	{
		WalkDir = -1;
		bDownReact = false;
		bKnockedDown = false;
		HitOutcome = 1;
		SetState(ENMState::HitReact);
		PlayAnim(NMAnim(0x30FD + (bFromBehind ? 1 : 0)), false, 3);
		LastAction = TEXT("dazed by the dive");
		return;
	}
	const bool bBehind = bFromBehind;
	WalkDir = -1;
	bDownReact = false;
	bKnockedDown = true;
	HitOutcome = 2;
	SetState(ENMState::HitReact);
	PlayAnim(NMAnim(((bSlide || (Dive.RecordFlags & 0x40)) ? 0x3152 : 0x3115) + (bBehind ? 1 : 0)), false, 3);
	LastAction = TEXT("hit by the dive");
}

int32 ANMWrestler::GetDisplayedSpirit() const
{
	if (IsSpecial())
	{
		return 100;
	}
	const int32 V = FMath::RoundToInt(Spirit);
	if (V >= 100) return 99;
	if (V <= 0) return IsDanger() ? 0 : 1;
	return V;
}

void ANMWrestler::ChangeSpirit(float Delta, bool bFromHit)
{
	if (SpiritFlags & (Location == ENMLocation::Cage ? 5 : 7))
	{
		return;
	}
	const float Old = Spirit;
	Spirit += Delta;
	if (SideRole == 1 && Spirit > 99.f)
	{
		Spirit = 99.f;
	}
	if (Spirit >= 100.f)
	{
		Spirit = 100.f;
		SpiritFlags |= 2;
		SpiritTimer = 600;
	}
	else if (Spirit <= 0.f)
	{
		Spirit = 0.f;
		SpiritFlags |= 1;
		SpiritTimer = 300;
	}
	if (bFromHit && Spirit != Old)
	{
		SpiritFlashDir = Spirit > Old ? 1 : -1;
		SpiritFlashLeft = 6;
	}
}

void ANMWrestler::SetDebugInstantFinisher(bool bOn)
{
	if (bDebugFinisher && !bOn && IsSpecial())
	{
		SpiritTimer = 1;
	}
	bDebugFinisher = bOn;
}

void ANMWrestler::SetDebugDamage(int32 Option)
{
	if (bDebugDamaged)
	{
		FMemory::Memcpy(BodyPart, DebugPartsBefore, sizeof(BodyPart));
		bDebugDamaged = false;
	}
	if (Option >= 1 && Option <= 5)
	{
		FMemory::Memcpy(DebugPartsBefore, BodyPart, sizeof(BodyPart));
		bDebugDamaged = true;
		TiredPart = int8(FMath::Min(Option - 1, 3));
		BodyPart[TiredPart] = FMath::Min(BodyPart[TiredPart], Option == 5 ? 9.f : 14.f);
	}
}

void ANMWrestler::IronManFallReset()
{
	Condition = FMath::Max(Condition, 60.f);
	Spirit = 50.f;
	SpiritTimer = 120;
	SpiritFlags = 0;
}

void ANMWrestler::StepSpiritTimer()
{
	if (bDebugFinisher)
	{
		SpiritFlags = 4;
		SpiritTimer = 600;
		bSpiritEnded = true;
		return;
	}
	// Every handler call, so a re-run pass ticks it again.
	if (SpiritFlags & 7)
	{
		if (--SpiritTimer <= 0)
		{
			Spirit = (SpiritFlags & 1) ? 40.f : (SpiritFlags & 2) ? 70.f : 60.f;
			SpiritFlags = 0;
			SpiritTimer = 120;
			DriftTimer = 120;
		}
		bSpiritEnded = true;
	}
}

void ANMWrestler::StepSpirit()
{
	if (!bSpiritEnded && !(SpiritFlags & 7) && State == ENMState::Idle && --DriftTimer <= 0)
	{
		DriftTimer = 120;
		if (Spirit >= 51.f) Spirit -= 1.f;
		else if (Spirit <= 30.f) Spirit += 3.f;
		else if (Spirit < 50.f) Spirit += 2.f;
	}
	// Health comes back only while idle (on the cage too), up to the shrinking max health.
	if ((State == ENMState::Idle || (State == ENMState::Cage && CageState == 1)) && --RegenTimer <= 0)
	{
		RegenTimer = bBleedingFlag ? 90 : 60;
		Condition = FMath::Min(MaxHealth, Condition + float(bBleedingFlag ? Row.RegenBleeding : Row.Regen));
	}
	if (SpiritFlashLeft > 0)
	{
		--SpiritFlashLeft;
	}
}

float ANMWrestler::ComputeDamage(const ANMWrestler* Attacker, const FNMMoveRow& Hit) const
{
	float Dmg = Hit.Damage;
	if (Hit.ComboAfterDef != 0 && LastDefTaken == Hit.ComboAfterDef)
	{
		Dmg = Hit.ComboDamage;
	}
	const int32 B = FMath::Clamp(Hit.OffencePart, 0, 4), C = FMath::Clamp(Hit.DefencePart, 0, 4);
	const float PartHealth = Attacker->IsSpecial() ? 50.f : Attacker->BodyPart[B];
	const int32 Off = Attacker->Row.Offence.IsValidIndex(B) ? Attacker->Row.Offence[B] : 2;
	const int32 Def = Row.Defence.IsValidIndex(C) ? Row.Defence[C] : 2;
	const float BaseDmg = FMath::Max(0.f, FMath::TruncToFloat((PartHealth + 50.f) * Dmg * 0.01f));
	const float Part = FMath::Max(0.f, FMath::TruncToFloat(float(Off - Def) * Dmg / 10.f));
	const float Spir = Dmg != 0.f ? FMath::Max(0.f, FMath::TruncToFloat((Attacker->Spirit - Spirit) / 20.f)) : 0.f;
	float Total = BaseDmg + Part + Spir;
	if (Attacker->IsSpecial())
	{
		Total = FMath::TruncToFloat(Total * 1.2f);
	}
	return Total;
}

bool ANMWrestler::BoneLocal(const TCHAR* Bone, int32 Frame, FVector& Out) const
{
	FTransform J;
	if (!CurAnim || !ANMObject::LogicBoneWorld(this, Frame, Bone, J))
	{
		return false;
	}
	Out = DrawnActorTransform(Ground, BaseZ(), Facing).InverseTransformPositionNoScale(J.GetLocation());
	return true;
}

bool ANMWrestler::BoneLocalAt(const TCHAR* Bone, float Seconds, FVector& Out) const
{
	FTransform J;
	if (!CurAnim || !ANMObject::LogicBoneWorldAt(this, Seconds, Bone, J))
	{
		return false;
	}
	Out = DrawnActorTransform(Ground, BaseZ(), Facing).InverseTransformPositionNoScale(J.GetLocation());
	return true;
}

bool ANMWrestler::BoneTravel(const TCHAR* Bone, int32 FromFrame, int32 ToFrame, FVector& Out) const
{
	FVector A, B;
	if (!BoneLocal(Bone, FromFrame, A) || !BoneLocal(Bone, ToFrame, B))
	{
		return false;
	}
	Out = B - A;
	return true;
}

float ANMWrestler::ApplyHit(ANMWrestler* Attacker, const FNMMoveRow& Hit, bool bBlow)
{
	if (!Attacker)
	{
		return 0.f;
	}
	if (Hit.Damage > 0.f)
	{
		LastBlowDamage = Hit.Damage;
	}
	if (bBlow && Hit.Damage > 0.f && !(Hit.RecordFlags & 0x08000000))
	{
		const ANMMatchGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
		if (UNMBloodSweat* BloodSweat = GM ? GM->GetBloodSweat() : nullptr)
		{
			BloodSweat->OnBlow(this, Attacker, Hit.Damage, true);
		}
	}
	const float Dmg = ComputeDamage(Attacker, Hit);
	RecordDamage(Dmg, Hit);
	bComboHit = Hit.ComboAfterDef != 0 && LastDefTaken == Hit.ComboAfterDef;
	if (!(Hit.RecordFlags & 0x08000000))
	{
		LoseHealth(Dmg);
		MaxHealth = FMath::Max(64.f, MaxHealth - FMath::Max(Hit.Damage > 0.f ? 1.f : 0.f, FMath::TruncToFloat(Dmg / 4.f)));
	}
	for (int32 I = 0; I < 5 && I < Hit.PartDamage.Num(); ++I)
	{
		float PartHit = Hit.PartDamage[I];
		if (PartHit != 0.f && State == ENMState::HoldVictim && CurMove.Continuation != 2 && Attacker)
		{
			PartHit += WrestlerT().SubmissionDelta[FMath::Clamp(Attacker->Row.SubmissionSkill, 0, 2)][FMath::Clamp(Row.SubmissionSkill, 0, 2)];
		}
		BodyPart[I] = FMath::Max(0.f, BodyPart[I] - PartHit);
	}
	const int32 TargetPart = FMath::Clamp(Hit.DefencePart, 0, 4);
	if (TargetPart != 4)
	{
		float Lowest = 50.f;
		for (int32 K = 0; K < 4; ++K)
		{
			Lowest = FMath::Min(Lowest, BodyPart[K]);
		}
		if (BodyPart[TargetPart] <= Lowest && TiredPart != TargetPart)
		{
			TiredPart = int8(TargetPart);
			UE_LOG(LogNMWrestler, Log, TEXT("%s: now holds part %d (health %.0f)"), *Row.DisplayName, TargetPart, BodyPart[TargetPart]);
		}
	}
	LastDamage = Dmg;
	LastDefTaken = Hit.DefIndex;
	if (SpiritFlags & 6)
	{
		SpiritTimer -= 60;
	}
	float AttSpirit = Hit.SpiritAttacker + (Attacker->Condition < 49.f ? 3.f : 0.f);
	if (Attacker->bBleedingFlag)
	{
		AttSpirit = FMath::Max(0.f, AttSpirit + WrestlerT().BloodySpirit[FMath::Clamp(Attacker->Row.BloodySpirit, 0, 2)]);
	}
	Attacker->ChangeSpirit(AttSpirit, true);
	ChangeSpirit(Hit.SpiritVictim + (bBleedingFlag ? WrestlerT().BloodySpirit[FMath::Clamp(Row.BloodySpirit, 0, 2)] : 0.f), true);
	return Dmg;
}

void ANMWrestler::StartTaunt(const FNMPadFrame& Pad)
{
	// The raw stick angle, never camera-rotated, in 90-degree sectors; no deflection reads as up.
	const FVector2D S = Pad.Analog;
	const float A = S.Size() >= Config->StickThreshold ? FMath::RadiansToDegrees(FMath::Atan2(S.X, S.Y)) : 0.f;
	const int32 Class = FMath::FloorToInt((A + 405.f) / 90.f) & 3;
	WalkDir = -1;
	bSpecialTaunt = false;
	const float StickAngle = A;
	if (HeldObject)
	{
		UAnimMontage* Anim = NMAnim(0x30DE + FMath::Max(0, HeldClass()));
		if (!Anim)
		{
			return;
		}
		const FNMMoveRow* Rec = Props ? Props->GenericRecord(0x69) : nullptr;
		TauntRow = Rec ? *Rec : FNMMoveRow();
		if (!Rec)
		{
			TauntRow.SpiritAttacker = 4.f;
			TauntRow.SpiritVictim = -2.f;
		}
		TauntRow.MoveName = TEXT("held taunt");
		SetState(ENMState::Taunt);
		bHeldTaunt = true;
		bTauntNoMock = true;
		TauntStickAngle = StickAngle;
		TauntStep = 1;
		PlayAnim(Anim, false, 3);
		const bool bActivate = IsSpiritFull();
		if (bActivate)
		{
			ActivateSpecial(AnimLengthFrames(Anim));
		}
		LastAction = bSpecialTaunt ? TEXT("SPECIAL! (held taunt)") : TEXT("taunt with the object");
		return;
	}
	if (Class == 2)
	{
		SetState(ENMState::Taunt);
		TauntStep = 7;
		PlayAnim(NMAnim(0x2F88), false, 3);
		LastAction = TEXT("taunt (down)");
		return;
	}
	const bool bActivate = IsSpiritFull();
	const int32 TauntSlot = (bActivate || IsSpecial()) ? 0xE6 : Class == 1 ? 0xE5 : Class == 3 ? 0xE4 : 0xE3;
	TauntStep = 1;
	if (BeginTaunt(TauntSlot, 3, bActivate))
	{
		TauntStickAngle = StickAngle;
		bTauntPause = TauntSlot == 0xE6;
		bTauntNoMock = bActivate;
	}
}

void ANMWrestler::TryMockTaunt(const FNMPadFrame& Pad)
{
	if (bTauntNoMock || TauntStep != 1 || AnimFrame >= 7 || !Opponent || !AnalogDeflected(Pad))
	{
		return;
	}
	const float Now = FMath::RadiansToDegrees(FMath::Atan2(Pad.Analog.X, Pad.Analog.Y));
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(TauntStickAngle, Now)) <= NM::AngleToDeg(0x600))
	{
		return;
	}
	const FNMMoveRow* T = Opponent->FindMoveBySlot(Opponent->IsSpecial() ? 0xE6 : WrestlerT().Pick[FMath::RandRange(0, 3)]);
	UAnimMontage* Anim = T ? T->AttackerMontage.Get() : nullptr;
	if (Anim)
	{
		TauntRow = *T;
		CurMove = *T;
		PlayAnim(Anim, false, 3);
		bTauntNoMock = true;
		LastAction = FString::Printf(TEXT("mock taunt: %s"), *T->MoveName);
	}
}

void ANMWrestler::TauntForceOpponentCrawl()
{
	int32 Chance = 300;
	FParse::Value(FCommandLine::Get(), TEXT("NMTauntCrawl="), Chance);   // -NMTauntCrawl=<per mille>
	if (Opponent && SameArea() && (Opponent->F80 & 8) && !(Opponent->F80 & 0x11) && Chance > 0 && FMath::RandRange(0, 999) <= Chance)
	{
		Opponent->StartCrawlToKnees();
	}
}

void ANMWrestler::StartCrawlToKnees()
{
	SetState(ENMState::Down);
	WalkDir = -1;
	DownStep = 4;
	LastAction = TEXT("crawling to his knees");
}

bool ANMWrestler::BeginTaunt(int32 TauntSlot, int32 Blend, bool bActivate)
{
	const ANMWrestler* TauntOwner = this;
	if (const ANMWrestler* Mate = PartnerBody(); Mate && Mate->SideRole != 1 && Mate->State == ENMState::Taunt && Mate->TauntRow.Slot == TauntSlot
		&& Mate->AnimFrame < 10 && Location != ENMLocation::Apron && Mate->FindMoveBySlot(TauntSlot))
	{
		TauntOwner = Mate;
		UE_LOG(LogNMWrestler, Log, TEXT("%s: team taunt with %s (slot 0x%X)"), *Row.DisplayName, *Mate->Row.DisplayName, TauntSlot);
	}
	const FNMMoveRow* T = TauntOwner->FindMoveBySlot(TauntSlot);
	UAnimMontage* Anim = T ? T->AttackerMontage.Get() : nullptr;
	if (!Anim)
	{
		ToIdle();
		return false;
	}
	TauntRow = *T;
	CurMove = *T;
	if (State != ENMState::Taunt)
	{
		SetState(ENMState::Taunt);
	}
	PlayAnim(Anim, false, Blend);
	if (bActivate)
	{
		ActivateSpecial(AnimLengthFrames(Anim));
	}
	LastAction = bSpecialTaunt ? TEXT("SPECIAL!") : FString::Printf(TEXT("taunt: %s"), *T->MoveName);
	return true;
}

void ANMWrestler::ActivateSpecial(int32 TauntFrames)
{
	if (!IsSpiritFull())
	{
		return;
	}
	SpiritFlags = 4;
	SpiritTimer = 600;
	bSpecialTaunt = true;
	if (Opponent)
	{
		if (Opponent->State == ENMState::Down)
		{
			Opponent->DownTimer += TauntFrames;
		}
		Opponent->DownCount = 0;
	}
}

bool ANMWrestler::TryCornerTaunt(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// Near a post with the input on that post's exact diagonal: the corner taunt (the object taunt while holding one).
	// Any stick deflection arms it; NM never reads its direction here.
	const FVector2D In = StickToWorld(Pad.Stick, CameraYawDeg);
	if (In.Size() < Config->StickThreshold)
	{
		return false;
	}
	for (int32 C = 0; C < 4; ++C)
	{
		if (FVector2D::Distance(Ground, PostOf(C)) <= 56.57f)
		{
			if (FMath::Abs(FMath::FindDeltaAngleDegrees(YawOf(In), FacePostYaw(C))) > 22.5f || !CornerFree(C))
			{
				return false;
			}
			if (HeldObject)
			{
				StartTaunt(Pad);
				return true;
			}
			StartCornerTaunt(C);
			return State == ENMState::Taunt;
		}
	}
	return false;
}

void ANMWrestler::StartCornerTaunt(int32 InCorner)
{
	const FNMMoveRow* T = FindMoveBySlot(0xE8);
	UAnimMontage* Anim = T ? T->AttackerMontage.Get() : nullptr;
	if (!Anim)
	{
		return;
	}
	Corner = InCorner;
	const FVector2D Pelvis = PelvisWorld();
	PrevGround += Pelvis - Ground;
	Ground = Pelvis;
	const FVector2D Target = PostOf(Corner) - FVector2D(FMath::Sign(PostOf(Corner).X), FMath::Sign(PostOf(Corner).Y)) * (NM::Ring().CornerStand / UE_SQRT_2);
	ClimbSlideLeft = 8;
	ClimbVel = (Target - Ground) / 8.f;
	int32 Rec20 = T->RecordFlags;
	FParse::Value(FCommandLine::Get(), TEXT("NMCornerTauntRec20="), Rec20);   // -NMCornerTauntRec20=<flags>
	const float TauntYaw = (Rec20 & 0x18) ? IntoRingYaw(Corner) : FacePostYaw(Corner);
	ClimbTurn = FMath::FindDeltaAngleDegrees(Facing, TauntYaw) / 8.f;
	TauntRow = *T;
	CurMove = *T;
	bSpecialTaunt = false;
	WalkDir = -1;
	SetState(ENMState::Taunt);
	TauntStep = 10;
	PlayAnim(Anim, false, 2);
	const bool bWasFull = IsSpiritFull();
	ActivateSpecial(AnimLengthFrames(Anim));
	if (!bWasFull && Opponent && Opponent->State == ENMState::Down)
	{
		Opponent->DownTimer += AnimLengthFrames(Anim);
	}
	LastAction = bSpecialTaunt ? TEXT("SPECIAL! (corner)") : FString::Printf(TEXT("taunt: %s"), *T->MoveName);
}

void ANMWrestler::StepTaunt(const FNMPadFrame& Pad, float CameraYawDeg)
{
	if (TauntStep == 11)
	{
		StepApronTaunt(Pad, CameraYawDeg);
		return;
	}
	if (TauntStep == 2)
	{
		TauntStep = 3;
		BeginTaunt(0xE7, 1, IsSpiritFull());
		return;
	}
	if (TauntStep == 7)
	{
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			TauntStep = 3;
			BeginTaunt(0xE7, 1, IsSpiritFull());
		}
		return;
	}
	if (TauntStep == 10)
	{
		if (ClimbSlideLeft > 0)
		{
			Ground += ClimbVel;
			Vel288 = ClimbVel;
			Facing = FRotator::NormalizeAxis(Facing + ClimbTurn);
			--ClimbSlideLeft;
		}
	}
	else
	{
		if (TauntStep == 1)
		{
			TryMockTaunt(Pad);
		}
		if (TryIdleActions(Pad, CameraYawDeg, true, TauntStep == 3))
		{
			return;
		}
	}
	if (!AnimAtLastFrame())
	{
		return;
	}
	if (TauntStep != 10 && !bHeldTaunt && !bTauntPart2 && (TauntRow.RecordFlags & 0x1000000))
	{
		CommitAnimEnd();
		bTauntPart2 = true;
		bTauntNoMock = true;
		PlayNM(CurAnimId() + 1, 1);
		return;
	}
	const bool bOutside = Location != ENMLocation::Ring && Location != ENMLocation::Apron;
	if (TauntStep == 10 || !(bOutside && Opponent && (Opponent->Location == ENMLocation::Ring || Opponent->Location == ENMLocation::Apron)))
	{
		ChangeSpirit(TauntRow.SpiritAttacker + (Condition < 49.f ? 3.f : 0.f), true);
		if (Opponent)
		{
			Opponent->ChangeSpirit(TauntRow.SpiritVictim, true);
		}
	}
	if (TauntStep == 3 || (TauntStep == 1 && !bTauntPause))
	{
		TauntForceOpponentCrawl();
	}
	const int32 P = CommitAnimEnd();
	if (TauntStep == 3)
	{
		SetState(ENMState::Recover);
		return;
	}
	ApplyPosture(P, false);
}

void ANMWrestler::StartBlock()
{
	SetState(ENMState::Block);
	WalkDir = -1;
	BlockStep = 1;
	BlockTimer = 0;
	PlayAnim(BaseAnim("Block") ? BaseAnim("Block") : BaseAnim("Idle"), true, 3);
	LastAction = TEXT("block");
}

void ANMWrestler::StepBlock(const FNMPadFrame& Pad)
{
	switch (BlockStep)
	{
	case 1:
		TurnToward(YawToOpponent(), 30.f);
		BlockTimer = FMath::Min(BlockTimer + 1, 100);
		if (BlockTimer >= 5 && !Pad.IsHeld(ENMButton::R))
		{
			PlayAnim(BaseAnim("Idle"), true, 3);
			BlockTimer = 100;
			BlockStep = 2;
		}
		return;
	case 2:
		TurnToward(YawToOpponent(), 30.f);
		if (++BlockTimer >= 106)
		{
			ToIdle(false);
		}
		return;
	case 3:
		if (AnimAtLastFrame())
		{
			if (bBlockHitSpirit)
			{
				ChangeSpirit(1.f + (Condition < 49.f ? 3.f : 0.f), true);
			}
			bBlockHitSpirit = false;
			PlayAnim(BaseAnim("Block") ? BaseAnim("Block") : BaseAnim("Idle"), true, 3);
			BlockStep = 1;
			BlockTimer = 100;
		}
		return;
	case 8:
	case 9:
		F80 |= 1;
		if (BlockStep == 9)
		{
			WorldCollide(1.f, MaskWhole, 0, nullptr, false);
		}
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	case 5:
		StepWeaponBlock();
		return;
	case 6:
		StepApronYank();
		return;
	case 7:
		StepTableYank();
		return;
	case 4:
	{
		ANMWrestler* K = Opponent;
		if (!K || K->State != ENMState::LegCaught)
		{
			ToIdle();
			return;
		}
		switch (LegStep)
		{
		case 0:
		{
			const FVector2D MyPelvis = PosedPelvis;
			const float Toward = DirYaw(K->PosedPelvis - MyPelvis);
			PrevGround += MyPelvis - Ground;
			Ground = MyPelvis;
			PlayAnim(NMAnim(0x2E70), false, 2);
			BeginPairSlide(Ground, Toward, 6);
			LegStep = 1;
			if (CatchSlideLeft > 0)
			{
				return;
			}
			break;
		}
		case 1:
			if (!StepPairSlide())
			{
				return;
			}
			break;
		case 2:
			if (LegFlags & 0x10)
			{
				LegSlot = 0xB9;
			}
			else if (PressedNow & (int32(ENMButton::A) | int32(ENMButton::B)))
			{
				LegSlot = (PressedNow & int32(ENMButton::A)) ? 0xB7 : 0xB8;
			}
			else
			{
				if (--CatchTimer < 0 && !(LegFlags & 4))
				{
					LegFlags |= 4;
					LastAction = TEXT("let go of the leg");
				}
				return;
			}
			if (const FNMMoveRow* Counter = FindMoveBySlot(LegSlot))
			{
				LegFlags |= 2;
				CurMove = *Counter;
				LegStep = 3;
				LastAction = Counter->MoveName;
			}
			else
			{
				UE_LOG(LogNMWrestler, Error, TEXT("%s: leg catch counter slot 0x%02X missing"), *Row.DisplayName, LegSlot);
				LegFlags |= 4;
			}
			return;
		case 3:
		{
			PairAnim = CurMove.AttackerMontage;
			PairBlend = 2;
			bInExit = false;
			bCounterMove = false;
			bBackGrapple = false;
			PlayAnim(PairAnim.Get(), false, 2);
			SetState(ENMState::MoveAttacker, ENMSet::Same);
			StateFrame = 1;
			OnMoveStarted.Broadcast(this, CurMove);
			UE_LOG(LogNMWrestler, Log, TEXT("%s: %s (slot 0x%03X, %s / %s)"), *Row.DisplayName, *CurMove.MoveName, CurMove.Slot,
				*GetNameSafe(CurMove.AttackerMontage), *GetNameSafe(CurMove.ReceiverMontage));
			return;
		}
		default:
			return;
		}
		if (IsSpecial())
		{
			LegFlags |= 0x10;
		}
		else
		{
			CatchTimer = K->IsSpecial() ? 30 : 90;
		}
		LegStep = 2;
		return;
	}
	default:
		ToIdle();
		return;
	}
}

void ANMWrestler::BlockStrike(ANMWrestler* Attacker, const FNMMoveRow& Strike)
{
	const float ToVictim = DirYaw(Ground - Attacker->Ground);
	const float AttackYaw = FRotator::NormalizeAxis(Attacker->Facing + 0.5f * FMath::FindDeltaAngleDegrees(Attacker->Facing, ToVictim));
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, AttackYaw)) < 90.f)
	{
		BlockStep = 99;
		return;
	}
	if (BlockStep == 3 || BlockStep == 4 || BlockStep >= 8)
	{
		return;
	}
	if (BlockStep == 1 && BlockTimer < 3 && TimedCounter(Attacker, Strike))
	{
		return;
	}
	if (Attacker->bWeaponSwing)
	{
		BlockStep = 99;
		return;
	}
	BlockStep = 3;
	bBlockHitSpirit = true;
	PlayAnim(BaseAnim("BlockHit") ? BaseAnim("BlockHit") : BaseAnim("Block"), false, 1);
	LastAction = TEXT("blocked");
}

bool ANMWrestler::IsFacedAwayFrom(const ANMWrestler* From) const
{
	const float FromFacing = (From->IsOnCage() || From->GetCageState() == 0xCF) ? FRotator::NormalizeAxis(From->Facing + 180.f) : From->Facing;
	const float Along = FRotator::NormalizeAxis(FromFacing + 0.5f * FMath::FindDeltaAngleDegrees(FromFacing, DirYaw(Ground - From->Ground)));
	return FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, Along)) < 90.f;
}

void ANMWrestler::StartSidestep(ANMWrestler* From)
{
	// state 0x68: he steps aside on his own, the attacker is left alone
	SetState(ENMState::Block);
	BlockStep = 9;
	WalkDir = -1;
	PlayAnim(NMAnim(0x2E6F), false, 3);
	OnAnimEvent.Broadcast(this, ENMEvent::Sound, 0x15);
	LastAction = TEXT("sidestepped");
	UE_LOG(LogNMWrestler, Log, TEXT("%s sidesteps %s from behind"), *Row.DisplayName, *From->Row.DisplayName);
}

bool ANMWrestler::TrySidestep(ANMWrestler* Attacker, const FNMMoveRow& Strike)
{
	// func_8012201C, the hit from behind
	if (!bThrownHit)
	{
		if (Attacker->PartnerBody() == this)
		{
			return false;
		}
		const bool bAnywhere = (Strike.Slot == 0xDB && Strike.Grapple == ENMGrapple::ApronStrike) || (Attacker->bTableStrike && Attacker->State == ENMState::Strike)
			|| Attacker->GetCageState() == 0xCC;
		const bool bInArea = Attacker->bWeaponSwing || Strike.Grapple == ENMGrapple::Running || Strike.Grapple == ENMGrapple::StrikeWeak
			|| Strike.Grapple == ENMGrapple::StrikeStrong || Strike.Grapple == ENMGrapple::StrikeCombo;
		if (!bAnywhere && !(bInArea && Attacker->Location == Location))
		{
			return false;
		}
	}
	StartSidestep(Attacker);
	return true;
}

bool ANMWrestler::CounterDive(ANMWrestler* Diver)
{
	// func_8013A1A4: a dive read in time counts as a miss
	if (Diver->PartnerBody() == this)
	{
		return false;
	}
	if (IsFacedAwayFrom(Diver))
	{
		if (!StruggleCounter(2))
		{
			return false;
		}
		StartSidestep(Diver);
		return true;
	}
	if (!(State == ENMState::Block && BlockStep == 1 && BlockTimer < 3) && !StruggleCounter(2))
	{
		return false;
	}
	Opponent = Diver;
	Diver->Opponent = this;
	if (Diver->HitKeepTarget)
	{
		Diver->HitKeepTarget = this;
	}
	SetState(ENMState::Block);
	BlockStep = 8;
	WalkDir = -1;
	PlayAnim(NMAnim(0x2F49), false, 3);
	OnAnimEvent.Broadcast(this, ENMEvent::Sound, 0x15);
	LastAction = TEXT("countered the dive");
	UE_LOG(LogNMWrestler, Log, TEXT("%s counters %s's dive"), *Row.DisplayName, *Diver->Row.DisplayName);
	return true;
}

bool ANMWrestler::TimedCounter(ANMWrestler* Attacker, const FNMMoveRow& Strike)
{
	if (Attacker && !bThrownHit && Attacker->PartnerBody() == this)
	{
		return false;
	}
	if (Attacker && Attacker->GetCageState() == 0xCC && Location == ENMLocation::Ring)
	{
		OnAnimEvent.Broadcast(this, ENMEvent::Sound, 0x116);
		StartCagePull(Attacker);
		return true;
	}
	const int32 S = Strike.Slot;
	if (S >= 0xAC && S <= 0xAF && !Strike.bReversible && Strike.ReversalAttackerMontage && Strike.ReversalReceiverMontage)
	{
		FNMMoveRow Counter = Strike;
		Counter.MoveName = Strike.CounterName.IsEmpty() ? Strike.MoveName + TEXT(" (counter)") : Strike.CounterName;
		Counter.Grapple = ENMGrapple::StrikeCounter;
		Counter.AttackerMontage = Strike.ReversalAttackerMontage;
		Counter.ReceiverMontage = Strike.ReversalReceiverMontage;
		Counter.ReversalAttackerMontage = nullptr;
		Counter.ReversalReceiverMontage = nullptr;
		Counter.Damage = 0.f;
		Counter.ComboDamage = 0.f;
		Counter.PartDamage.Reset();
		Counter.Continuation = 0;
		Counter.NextSlot = 0;
		Counter.CounterSlot = 0;
		Counter.RecordFlags &= ~0x1E00;
		Counter.bEndFromData = true;
		Counter.CounterDistance = 0.f;
		Counter.SpiritAttacker = 5.f;
		Counter.SpiritVictim = -7.f;
		StartStrikeCounter(Attacker, Counter);
		return true;
	}
	if (S == 0xAE || S == 0xAF)
	{
		StartLegCatch(Attacker);
		OnAnimEvent.Broadcast(this, ENMEvent::Sound, 0x15);
		return true;
	}
	if (S == 0xDB && Attacker->Location == ENMLocation::Apron && NMAnim(0x2E72) && Attacker->NMAnim(0x2E73))
	{
		StartApronYank(Attacker);
		OnAnimEvent.Broadcast(this, ENMEvent::Sound, 0x15);
		return true;
	}
	if (S == 0x49 && Attacker->bTableStrike && Attacker->State == ENMState::Strike)
	{
		StartTableYank(Attacker);
		OnAnimEvent.Broadcast(this, ENMEvent::Sound, 0x15);
		return true;
	}
	if (Attacker->bWeaponSwing && (S == 0x6B || S == 0x6C || S == 0x6D))
	{
		StartWeaponBlock(Attacker, S == 0x6C);
		OnAnimEvent.Broadcast(this, ENMEvent::Sound, 0x15);
		return true;
	}
	if (S == 0xAC || S == 0xAD)
	{
		if (const FNMMoveRow* Counter = FindMoveBySlot(IsSpecial() ? 0xB5 : 0xB4))
		{
			StartStrikeCounter(Attacker, *Counter);
			return true;
		}
	}
	const bool bCounterable = S == 0xBA || S == 0xBC || S == 0xBE || (S >= 0xC0 && S <= 0xCA && !(S & 1));
	if (bCounterable && SameArea())
	{
		if (const FNMMoveRow* Counter = Attacker->FindMoveBySlot(S + 1))
		{
			StartStrikeCounter(Attacker, *Counter);
			return true;
		}
	}
	return false;
}

void ANMWrestler::StartWeaponBlock(ANMWrestler* Striker, bool bHoldSwing)
{
	SetState(ENMState::Block, ENMSet::Pair);
	BlockStep = 5;
	LegStep = 0;
	WeaponBlockAnim = 0x308B + 8 * FMath::Max(0, Striker->HeldClass()) + (bHoldSwing ? 4 : 0);
	WalkDir = -1;
	Striker->WalkDir = -1;
	Striker->RunVel = FVector2D::ZeroVector;
	Striker->bWeaponSwing = false;
	Striker->SetState(ENMState::LegCaught, ENMSet::Pair);
	Striker->LegStep = 10;
	LastAction = TEXT("blocked the swing");
	Striker->LastAction = TEXT("swing blocked");
}

void ANMWrestler::StartApronYank(ANMWrestler* Striker)
{
	SetState(ENMState::Block, ENMSet::Pair);
	BlockStep = 6;
	LegStep = 0;
	WalkDir = -1;
	Striker->WalkDir = -1;
	Striker->RunVel = FVector2D::ZeroVector;
	Striker->SetState(ENMState::LegCaught, ENMSet::Pair);
	Striker->LegStep = 20;
	LastAction = TEXT("pulled him off the apron");
	Striker->LastAction = TEXT("yanked off the apron");
}

void ANMWrestler::StepApronYank()
{
	ANMWrestler* S = Opponent;
	if (LegStep == 0)
	{
		if (!S)
		{
			ToIdle();
			return;
		}
		const float In = DirYaw(-ANMRopes::Outward(S->TransitSide));
		const FVector2D MyPelvis = PosedPelvis + (Ground - BeginGround);
		PrevGround += MyPelvis - Ground;
		Ground = MyPelvis;
		PlayAnim(NMAnim(0x2E72), false, 2);
		BeginPairSlide(S->PosedPelvis - YawDir(In) * 50.f, In, 6);
		LegStep = 1;
		return;
	}
	StepPairSlide();
	if (AnimAtLastFrame())
	{
		ApplyPosture(CommitAnimEnd(), false);
	}
}

void ANMWrestler::StartTableYank(ANMWrestler* Striker)
{
	SetState(ENMState::Block, ENMSet::Pair);
	BlockStep = 7;
	LegStep = 0;
	WalkDir = -1;
	Striker->WalkDir = -1;
	Striker->RunVel = FVector2D::ZeroVector;
	Striker->bTableStrike = false;
	Striker->SetState(ENMState::LegCaught, ENMSet::Pair);
	Striker->LegStep = 30;
	LastAction = TEXT("pulled him off the table");
	Striker->LastAction = TEXT("pulled off the table");
}

void ANMWrestler::StepTableYank()
{
	ANMWrestler* S = Opponent;
	if (LegStep == 0)
	{
		if (!S)
		{
			ToIdle();
			return;
		}
		const FVector2D MyPelvis = PosedPelvis + (Ground - BeginGround);
		PrevGround += MyPelvis - Ground;
		Ground = MyPelvis;
		PlayAnim(NMAnim(0x330E), false, 3);
		S->bTableYanked = true;
		BeginPairSlide(S->PosedPelvis + YawDir(S->Facing) * 90.f, S->Facing + 180.f, 6);
		LegStep = 1;
		return;
	}
	StepPairSlide();
	if (AnimAtLastFrame())
	{
		ApplyPosture(CommitAnimEnd(), false);
	}
}

void ANMWrestler::StepWeaponBlock()
{
	ANMWrestler* S = Opponent;
	if (!S || !(S->State == ENMState::LegCaught && S->LegStep >= 10))
	{
		if (LegStep < 2)
		{
			ToIdle();
			return;
		}
	}
	switch (LegStep)
	{
	case 0:
	{
		const FVector2D MyPelvis = PosedPelvis + (Ground - BeginGround);
		PrevGround += MyPelvis - Ground;
		Ground = MyPelvis;
		PlayAnim(NMAnim(WeaponBlockAnim), false, 2);
		BeginPairSlide(S->PosedPelvis + YawDir(S->Facing) * 100.f, S->Facing + 180.f, 6);
		LegStep = 1;
		return;
	}
	case 1:
		StepPairSlide();
		if (AnimAtLastFrame() && ShownFrame >= AnimLengthFrames(CurAnim) - 1)
		{
			if (ANMObject* O = S ? S->HeldObject.Get() : nullptr)
			{
				S->HeldObject = nullptr;
				TakeObject(O);
			}
			PlayAnim(NMAnim(WeaponBlockAnim + 2), false, 0);
			LegStep = 2;
		}
		return;
	default:
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
}

void ANMWrestler::StepLegCaught(const FNMPadFrame& Pad)
{
	if (LegStep >= 30)
	{
		if (LegStep == 30)
		{
			PlayAnim(NMAnim(0x330F), false, 3);
			if (bTableYanked)
			{
				Location = ENMLocation::Floor;
			}
			LegStep = 31;
			return;
		}
		if (AnimAtLastFrame())
		{
			if (Props && Opponent)
			{
				if (const FNMMoveRow* Rec = Props->GenericRecord(0x50))
				{
					ApplyHit(Opponent, *Rec);
				}
			}
			const int32 P = CommitAnimEnd();
			int32 Code = 0;
			if (NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code) && Code >= 1 && Code <= 3)
			{
				Location = PendingHeight = Code == 2 ? ENMLocation::Floor : Code == 3 ? ENMLocation::Apron : ENMLocation::Ring;
				bHeightPending = true;
			}
			else if (bTableYanked)
			{
				Location = PendingHeight = ENMLocation::Floor;
				bHeightPending = true;
			}
			bTableYanked = false;
			ApplyPosture(P, true);
		}
		return;
	}
	if (LegStep >= 20)
	{
		if (LegStep == 20)
		{
			Vel288 = FVector2D::ZeroVector;
			PlayAnim(NMAnim(0x2E73), false, 6);
			BeginPairSlide(Ground, DirYaw(-ANMRopes::Outward(TransitSide)), 6);
			LegStep = 21;
			return;
		}
		StepPairSlide();
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			int32 Code = 0;
			if (NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code) && Code >= 1 && Code <= 3)
			{
				Location = PendingHeight = Code == 2 ? ENMLocation::Floor : Code == 3 ? ENMLocation::Apron : ENMLocation::Ring;
				bHeightPending = true;
			}
			ApplyPosture(P, true);
		}
		return;
	}
	if (LegStep >= 10)
	{
		ANMWrestler* B = Opponent;
		if (LegStep == 10)
		{
			if (!B || B->State != ENMState::Block || B->BlockStep != 5)
			{
				ToIdle();
				return;
			}
			const FVector2D MyPelvis = PosedPelvis + (Ground - BeginGround);
			PrevGround += MyPelvis - Ground;
			Ground = MyPelvis;
			PlayAnim(NMAnim(B->WeaponBlockAnim - 1), false, 2);
			LegStep = 11;
		}
		else if (LegStep == 11)
		{
			if (AnimAtLastFrame() && ShownFrame >= AnimLengthFrames(CurAnim) - 1)
			{
				PlayAnim(NMAnim(B ? B->WeaponBlockAnim + 1 : 0x308C), false, 0);
				LegStep = 12;
			}
		}
		else if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), true);
		}
		return;
	}
	ANMWrestler* C = Opponent;
	if (!C || !((C->State == ENMState::Block && C->BlockStep == 4) || (C->State == ENMState::MoveAttacker && LegStep == 3)))
	{
		ToIdle();
		return;
	}
	switch (LegStep)
	{
	case 0:
	{
		const FVector2D MyPelvis = PosedPelvis;
		const float Away = DirYaw(MyPelvis - C->Ground);
		PrevGround += MyPelvis - Ground;
		Ground = MyPelvis;
		PlayAnim(NMAnim(0x2E71), false, 2);
		BeginPairSlide(C->Ground + YawDir(Away) * 100.f, Away + 180.f, 6);
		LegStep = (CatchSlideLeft > 0) ? 1 : 2;
		return;
	}
	case 1:
		if (StepPairSlide())
		{
			LegStep = 2;
		}
		return;
	case 2:
	{
		const int32 AB = HeldNow & (int32(ENMButton::A) | int32(ENMButton::B));
		if ((C->LegFlags & 2) && !(C->LegFlags & 0x10) && AB && AB != (int32(ENMButton::A) | int32(ENMButton::B)))
		{
			if (((AB & int32(ENMButton::A)) && C->LegSlot == 0xB7) || ((AB & int32(ENMButton::B)) && C->LegSlot == 0xB8))
			{
				LegFlags |= 8;
			}
		}
		if ((C->LegFlags & 4) || (LegFlags & 8))
		{
			const FNMMoveRow* Escape = FindMoveBySlot(0xB6);
			if (!Escape)
			{
				UE_LOG(LogNMWrestler, Warning, TEXT("%s: leg catch escape slot 0xB6 is not exported"), *Row.DisplayName);
				LegFlags &= ~8;
				if (C->LegFlags & 4)
				{
					C->ToIdle();
					ToIdle();
					return;
				}
				if (C->LegFlags & 2)
				{
					LegStep = 3;
				}
				return;
			}
			const int32 Kept = C->LegFlags;
			SetState(ENMState::Block, ENMSet::Pair);
			BlockStep = 4;
			LegStep = 3;
			LegSlot = 0xB6;
			LegFlags = 2;
			CurMove = *Escape;
			C->SetState(ENMState::LegCaught, ENMSet::Pair);
			C->LegStep = 3;
			C->LegFlags = Kept;
			LastAction = Escape->MoveName;
			C->LastAction = TEXT("leg catch reversed");
			return;
		}
		if (C->LegFlags & 2)
		{
			LegStep = 3;
		}
		return;
	}
	case 3:
	{
		if (C->State != ENMState::MoveAttacker && !(C->State == ENMState::Block && C->LegStep == 3))
		{
			return;
		}
		ReceiveMove(C, C->CurMove, CurrentUpdate, false, ENMSet::Same);
		PairBlend = 2;
		PlayAnim(PairAnim.Get(), false, 2);
		bVictimAnimStarted = true;
		bVictimLastSeen = false;
		StateFrame = 1;
		return;
	}
	default:
		return;
	}
}

void ANMWrestler::StartLegCatch(ANMWrestler* Kicker)
{
	SetState(ENMState::Block, ENMSet::Pair);
	BlockStep = 4;
	LegStep = 0;
	LegFlags = 0;
	LegSlot = 0;
	CatchTimer = 0;
	WalkDir = -1;
	Kicker->WalkDir = -1;
	Kicker->RunVel = FVector2D::ZeroVector;
	Kicker->SetState(ENMState::LegCaught, ENMSet::Pair);
	Kicker->LegStep = 0;
	Kicker->LegFlags = 0;
	Kicker->LastAction = TEXT("leg caught");
	LastAction = TEXT("leg catch");
}

void ANMWrestler::StartStrikeCounter(ANMWrestler* Striker, const FNMMoveRow& Counter)
{
	StartPairMove(Striker, Counter, 2, 2, 0.f, false);
	bSnapBaseOnStart = true;
	Striker->bCounterSlide = true;
	Striker->RunVel = FVector2D::ZeroVector;
	LastAction = FString::Printf(TEXT("counter: %s"), *Counter.MoveName);
	OnAnimEvent.Broadcast(this, ENMEvent::Sound, 0x15);
}

void ANMWrestler::StartImmediateCounter(ANMWrestler* Rev, const FNMMoveRow& Move, const TCHAR* What, int32 MyBlend, int32 RevBlend)
{
	// The reversal swaps the pair at once; nobody is placed, both pelvises stay where the lock-up left them.
	// The reverser sees it in his own handler: the same update when his slot runs after mine, else the next.
	Rev->bReversalArmed = false;
	bLeaderClear = RevBlend == 1;
	CurMove = Move;
	CurMove.Continuation = 0;
	PairAnim = Move.ReceiverMontage;
	PairBlend = MyBlend;
	PendingDamage = (Move.Damage > 0.f || Move.DefIndex != 0) ? Move.Damage : 10.f;
	SetState(ENMState::MoveVictim, ENMSet::Next);
	bVictimAnimStarted = true;
	bVictimLastSeen = false;
	bPastContact = false;
	bInExit = false;
	bCounterMove = false;
	PlayAnim(PairAnim.Get(), false, MyBlend);
	Rev->CurMove = CurMove;
	Rev->PairAnim = Move.AttackerMontage;
	Rev->PairBlend = RevBlend;
	Rev->bCounterMove = true;
	Rev->bInExit = false;
	Rev->SetState(ENMState::MoveAttacker, ENMSet::Next);
	if (Rev->RunsAfter(this))
	{
		Rev->PlayAnim(Rev->PairAnim.Get(), false, RevBlend);
		Rev->StateFrame = 1;
	}
	Rev->LastAction = FString::Printf(TEXT("%s (%s)"), What, *Move.MoveName);
	LastAction = What;
	UE_LOG(LogNMWrestler, Log, TEXT("%s: %s %s (slot 0x%03X, %s / %s)"), *Rev->GetDisplayName(), What, *Move.MoveName, Move.Slot,
		*GetNameSafe(Move.AttackerMontage), *GetNameSafe(Move.ReceiverMontage));
}

void ANMWrestler::StartPairMove(ANMWrestler* Victim, const FNMMoveRow& Move, int32 AttackerBlend, int32 VictimBlend, float Distance, bool bKeepAnim, ENMSet How)
{
	// The victim starts in the same update if his slot comes after the attacker's, else one later.
	CurMove = Move;
	PairAnim = Move.AttackerMontage;
	PairBlend = AttackerBlend;
	bInExit = false;
	bCounterMove = false;
	bBackGrapple = false;
	WalkDir = -1;
	SetState(ENMState::MoveAttacker, How);
	if (bKeepAnim)
	{
		StateFrame = 1;
		LastAction = Move.MoveName;
		OnMoveStarted.Broadcast(this, CurMove);
	}
	Victim->bBackGrapple = false;
	Victim->WalkDir = -1;
	Victim->ReceiveMove(this, Move, NextUpdate(Victim), false, How);
	Victim->PairBlend = VictimBlend;
	if (Distance > 0.f)
	{
		Victim->bSeatOnStart = true;
		Victim->SeatGround = Ground + YawDir(Facing) * Distance;
		Victim->SeatFacing = FRotator::NormalizeAxis(Facing + 180.f);
	}
}

namespace
{
	/** D_8014D238: whip direction index (0 = +z / D-pad up, 2 = +x, odd = the corners) -> port yaw. */
	float WhipYaw(int32 Dir) { return 90.f - 45.f * float(Dir); }
}

int32 ANMWrestler::PickWhipDir(const FNMPadFrame& Pad, float CameraYawDeg) const
{
	const float Behind = Facing + 180.f;
	const FVector2D MyPelvis = PelvisWorld();
	int32 S4 = 0, S6 = 1;
	float Best4 = 1000.f, Best6 = 1000.f;
	for (int32 I = 0; I < 8; ++I)
	{
		const float D = FMath::Abs(FMath::FindDeltaAngleDegrees((I & 1) ? DirYaw(PostOf(I >> 1) - MyPelvis) : WhipYaw(I), Behind));
		if ((I & 1) && D < Best6) { Best6 = D; S6 = I; }
		if (!(I & 1) && D < Best4) { Best4 = D; S4 = I; }
	}
	int32 Dir = S4;
	const FVector2D In = StickToWorld(Pad.Stick, CameraYawDeg);
	if (In.Size() >= Config->StickThreshold)
	{
		Dir = ((FMath::RoundToInt((90.f - DirYaw(In)) / 45.f) % 8) + 8) % 8;
	}
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(WhipYaw(Dir), Facing)) < 67.5f)
	{
		Dir = (Dir & 1) ? S6 : S4;
	}
	return Dir;
}

void ANMWrestler::StartWhip(const FNMPadFrame& Pad, float CameraYawDeg)
{
	ANMWrestler* V = Opponent;
	bWhipCorner = bCornerGrapple;
	bWhipNoAbility = !Row.bIrishWhipAbility;
	bWhipRefused = !V->Row.bIrishWhipAbility &&!(bSpecialAtAttempt && !V->IsSpecial());
	// -NMWhipNoAbility[=N], -NMWhipRefused[=N]: only the N-th whip of the match (1-based); no value = every whip.
	static int32 WhipCount = 0;
	++WhipCount;
	auto Forced = [](const TCHAR* Name)
	{
		int32 N = 0;
		return FParse::Value(FCommandLine::Get(), Name, N) ? N == WhipCount : FParse::Param(FCommandLine::Get(), *FString(Name).LeftChop(1));
	};
	bWhipNoAbility |= Forced(TEXT("NMWhipNoAbility="));
	bWhipRefused |= Forced(TEXT("NMWhipRefused="));
	WhipDir = bWhipCorner ? 2 * ((V->Corner + 2) & 3) + 1 : PickWhipDir(Pad, CameraYawDeg);
	if (TryShortWhip(WhipDir))
	{
		return;
	}
	if (bCageWhip && IsCageMatch() && (!(WhipDir & 1) || Location != ENMLocation::Ring))
	{
		StartCageRun(V, WhipDir / 2);
		return;
	}
	WhipDist = FVector2D::Distance(Ground, V->Ground);
	V->bWhipped = !bWhipRefused;
	V->bRopeHoldA = false;
	V->CornerFlip = 0;
	V->bCornerTryUsed = V->bRanUnder = V->bRunUnderActive = false;
	V->RunUnders = 0;
	V->bStrongWhip = bStrongGrapple;
	// An odd direction is a corner run only from inside the ring; anywhere else it is a run along that diagonal.
	V->bCornerRun = (WhipDir & 1) != 0 && Location == ENMLocation::Ring;
	V->RunSide = WhipDir / 2;
	V->bNoInputRun = false;
	WhipRate = FMath::FindDeltaAngleDegrees(Facing + 180.f, WhipYaw(WhipDir)) / 29.f;
	// Neither runs again this update; both step 0s are the next update's first runs.
	SetState(ENMState::Whip, ENMSet::Pair);
	V->WalkDir = -1;
	V->SetState(ENMState::Whipped, ENMSet::Pair);
	V->bWhipCorner = V->bWhipNoAbility = V->bWhipRefused = false;
	WhipStep = 0;
	V->WhipStep = 0;
	if (LegacyLoop())
	{
		StepWhip();
		V->StepWhipped();
	}
	WhipEntryUpdate = CurrentUpdate;
	V->WhipEntryUpdate = V->CurrentUpdate;
	LastAction = bWhipRefused ? FString(TEXT("Irish whip refused"))
		: FString::Printf(TEXT("Irish whip -> %s %d%s"), V->bCornerRun ? TEXT("corner") : TEXT("rope"), V->RunSide, bWhipCorner ? TEXT(" (from the corner)") : TEXT(""));
}

void ANMWrestler::WhipPlacePair()
{
	// A fixed offset from the victim's shown pelvis, not a pelvis anchor; the next anims start with blend 0.
	ANMWrestler* V = Opponent;
	const FVector2D VictimPelvis = V->PosedPelvis + (V->Ground - V->BeginGround);
	V->Ground = V->PrevGround = VictimPelvis + YawDir(V->Facing) * 27.77f + YawDir(V->Facing + (NM::DrawSpace() ? -90.f : 90.f)) * 1.43f;
	Ground = PrevGround = V->Ground + YawDir(V->Facing) * 73.5f;
}

void ANMWrestler::StepWhip()
{
	ANMWrestler* V = Opponent;
	if (!V || V->State != ENMState::Whipped)
	{
		if (WhipStep != 2 && WhipStep != 7)
		{
			ToIdle();
			return;
		}
	}
	switch (WhipStep)
	{
	case 0:
		WhipAnimId = bWhipRefused ? (bWhipCorner ? 0x2ED9 : 0x2ED5) : (bWhipCorner ? 0x2ED7 : 0x2ECD);
		PlayAnim(NMAnim(WhipAnimId), false, 2);
		WhipStep = bWhipRefused ? 7 : 1;
		WhipEntryUpdate = CurrentUpdate;
		return;
	case 1:
		if (!bWhipNoAbility)
		{
			if (V->bCornerRun)
			{
				const int32 Left = FMath::Max(1, AnimLengthFrames(CurAnim) - 1 - AnimFrame);
				WhipRate = FMath::FindDeltaAngleDegrees(V->Facing, DirYaw(PostOf(V->RunSide) - V->Ground)) / float(Left);
			}
			Facing = FRotator::NormalizeAxis(Facing + WhipRate);
			V->Facing = FRotator::NormalizeAxis(V->Facing + WhipRate);
			Ground = V->Ground + YawDir(V->Facing) * WhipDist;
		}
		if (!AnimAtLastFrame() || ShownFrame < AnimLengthFrames(CurAnim) - 1)
		{
			return;
		}
		if (bWhipCorner)
		{
			WhipPlacePair();
		}
		if (V->bReversalArmed)
		{
			V->bReversalArmed = false;
			bWhipped = true;
			bStrongWhip = V->bStrongWhip;
			bCornerRun = V->bCornerRun;
			RunSide = V->RunSide;
			// The new runner starts as a fresh whipped runner: nothing from his own last run carries into this one.
			bRopeHoldA = false;
			CornerFlip = 0;
			bCornerTryUsed = bRanUnder = bRunUnderActive = false;
			RunUnders = 0;
			bNoInputRun = false;
			V->bWhipped = false;
			V->bWhipCorner = bWhipCorner;
			V->bWhipNoAbility = V->bWhipRefused = false;
			V->SetState(ENMState::Whip, ENMSet::Pair);
			V->WhipStep = 3;
			V->WhipAnimId = 0x2ED1;
			V->PlayAnim(V->NMAnim(0x2ED1), false, 0);
			V->LastAction = TEXT("whip reversed!");
			SetState(ENMState::Whipped, ENMSet::Pair);
			WhipStep = 3;
			PlayAnim(NMAnim(0x2ED2), false, 0);
			return;
		}
		WhipAnimId = bWhipNoAbility ? 0x2ED3 : 0x2ECF;
		PlayAnim(NMAnim(WhipAnimId), false, 0);
		WhipStep = 2;
		V->WhipStep = 2;
		V->PlayAnim(V->NMAnim(WhipAnimId + 1), false, 0);
		return;
	case 3:
		if (AnimAtLastFrame() && ShownFrame >= AnimLengthFrames(CurAnim) - 1 && V)
		{
			ChangeSpirit(7.f, true);
			V->ChangeSpirit(-3.f, true);
			for (ANMWrestler* W : { this, V })
			{
				W->Facing = W->PrevFacing = FRotator::NormalizeAxis(W->Facing + 180.f);
			}
			WhipPlacePair();
			WhipAnimId = 0x2ECF;
			if (V->bWhipNoAbility && Props)
			{
				if (const FNMMoveRow* R = Props->GenericRecord(5))
				{
					ApplyHit(this, *R);
				}
				WhipAnimId = 0x2ED3;
			}
			PlayAnim(NMAnim(WhipAnimId), false, 0);
			WhipStep = 2;
			V->WhipStep = 2;
			V->PlayAnim(V->NMAnim(WhipAnimId + 1), false, 0);
		}
		return;
	default:
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
}

void ANMWrestler::StepWhipped()
{
	ANMWrestler* W = Opponent;
	if (WhipStep == 0)
	{
		PlayAnim(NMAnim((W ? W->WhipAnimId : 0x2ECD) + 1), false, 2);
		WhipStep = (W && W->bWhipRefused) ? 6 : 1;
		WhipEntryUpdate = CurrentUpdate;
		return;
	}
	if (WhipStep == 6)
	{
		if (AnimAtLastFrame())
		{
			if (W && Props)
			{
				if (const FNMMoveRow* R = Props->GenericRecord(6))
				{
					ApplyHit(W, *R);
				}
			}
			ApplyPosture(CommitAnimEnd(), true);
		}
		return;
	}
	if (WhipStep != 2)
	{
		if (!W || W->State != ENMState::Whip)
		{
			bWhipped = false;
			ToIdle();
		}
		return;
	}
	if (W && W->WhipAnimId == 0x2ED3)
	{
		if (AnimAtLastFrame())
		{
			bWhipped = false;
			if (Props)
			{
				if (const FNMMoveRow* R = Props->GenericRecord(5))
				{
					ApplyHit(W, *R);
				}
			}
			ApplyPosture(CommitAnimEnd(), true);
		}
		return;
	}
	if (!AnimAtLastFrame())
	{
		return;
	}
	if (!(W && W->bWhipCorner))
	{
		WorldCollide(1.f, MaskPelvis, 0, W, false);
	}
	CommitAnimEnd();
	const float RunFacing = FRotator::NormalizeAxis(Facing + PendingTurn);
	SetState(ENMState::Run);
	RunStep = 2;
	RopeHits = 0;
	RunVel = YawDir(RunFacing) * RunSpeed();
	bStickWasActive = true;
	LastAction = TEXT("whipped");
	RerunHandler();
}


void ANMWrestler::StartCornerDaze(int32 C, bool bBack)
{
	Corner = C;
	bCornerBack = bBack;
	bWhipped = false;
	RunVel = FVector2D::ZeroVector;
	WalkDir = -1;
	SetState(ENMState::CornerDazed);
	RerunHandler();
	CornerStep = 0;
	// The base jumps to the corner point. A re-base, not a move: PrevGround goes along so the actor doesn't glide
	// across the update, and the blend correction carries the shown pose into the new placement.
	const FVector2D CornerBase = CornerBaseOf(Corner, bBack);
	PrevGround += CornerBase - Ground;
	Ground = CornerBase;
	PlayAnim(NMAnim(bBack ? 0x2F13 : 0x2F12), false, 2);
	LastAction = TEXT("into the corner");
}

FVector2D ANMWrestler::CornerBaseOf(int32 C, bool bBack) const
{
	// Kept as distances inside this ring's post, so a larger ring's corner is met where its turnbuckle is.
	return CornerInset(C, bBack ? 34.f : 25.f);
}

FVector2D ANMWrestler::CornerInset(int32 C, float Inset) const
{
	const FVector2D P = PostOf(C);
	return FVector2D(FMath::Sign(P.X) * (FMath::Abs(P.X) - Inset), FMath::Sign(P.Y) * (FMath::Abs(P.Y) - Inset));
}

bool ANMWrestler::IsCornerEC1() const
{
	if (State != ENMState::CornerDazed)
	{
		return false;
	}
	if (CornerStep == 6)
	{
		const FName A = CurAnim ? CurAnim->GetFName() : NAME_None;
		return A == TEXT("A_2F1E") || A == TEXT("A_2F1F");
	}
	return CornerStep >= 1 && CornerStep <= 3;
}

bool ANMWrestler::CornerRollFalls() const
{
	const int32 P = FMath::Min(1000, 100 * CornerEntries);
	static int32 Forced = -2;
	if (Forced == -2 && !FParse::Value(FCommandLine::Get(), TEXT("NMCornerRoll="), Forced))
	{
		Forced = -1;   // -NMCornerRoll=<0..999> replaces the roll
	}
	return P > 0 && (Forced >= 0 ? Forced : FMath::RandRange(0, 999)) <= P;
}

bool ANMWrestler::TryDazeRingExit(int32 TouchedFaces)
{
	static const int32 FaceSide[4][2] = { { 0x100, 1 }, { 0x200, 3 }, { 0x400, 0 }, { 0x800, 2 } };
	for (const auto& F : FaceSide)
	{
		if (!(TouchedFaces & F[0]))
		{
			continue;
		}
		const FVector2D Inward = -ANMRopes::Outward(F[1]);
		if (AnimFrame >= 5 && FMath::RandRange(0, 999) < 800 && FVector2D::DotProduct(YawDir(Facing), Inward) > 0.9397f)
		{
			StartRopeStagger(F[1]);
			return true;
		}
		const float E = FMath::Abs(FMath::FindDeltaAngleDegrees(DirYaw(-Inward), Facing));
		if ((bHitFromBehind ? E < 20.f : E >= 160.f) && !IsCageMatch())
		{
			StartOverTop(false, bHitFromBehind, F[1]);
			return true;
		}
	}
	const FVector2D Pelvis = PelvisWorld();
	for (int32 C = 0; C < 4; ++C)
	{
		if (FVector2D::Distance(Pelvis, PostOf(C)) > 43.84f)
		{
			continue;
		}
		if (CornerFree(C))
		{
			const float A = FMath::Abs(FMath::FindDeltaAngleDegrees(IntoRingYaw(C), Facing));
			if (A < 67.5f || A > 112.5f)
			{
				bStrongWhip = false;
				StartCornerDaze(C, A > 112.5f);
				return true;
			}
		}
		break;
	}
	return false;
}

void ANMWrestler::StartRopeStagger(int32 Side)
{
	// Over 7 updates the base moves to 30 cm inside the touched rope plane, turning his back to the ropes.
	RopeSide = Side;
	const FVector2D N = ANMRopes::Outward(Side);
	const FVector2D Pelvis = PelvisWorld();
	PrevGround += Pelvis - Ground;
	Ground = Pelvis;
	const FVector2D Target = Ground - N * (FVector2D::DotProduct(Ground, N) - (NM::Ring().RopePlane - 30.f));
	ClimbSlideLeft = 7;
	ClimbVel = (Target - Ground) / 7.f;
	ClimbTurn = FMath::FindDeltaAngleDegrees(Facing, DirYaw(-N)) / 7.f;
	WalkDir = -1;
	bKnockedDown = false;
	SetState(ENMState::RopeStagger);
	RerunHandler();
	RopeStep = 0;
	PlayAnim(NMAnim(0x2F73), false, 2);
	LastAction = TEXT("into the ropes");
}

void ANMWrestler::StepRopeStagger(const FNMPadFrame& Pad)
{
	switch (RopeStep)
	{
	case 0:
		if (ClimbSlideLeft > 0)
		{
			Ground += ClimbVel;
			Vel288 = ClimbVel;
			Facing = FRotator::NormalizeAxis(Facing + ClimbTurn);
			--ClimbSlideLeft;
		}
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			DownTimer = DazeTime();
			MashCount = 0;
			MashCooldown = 2;
			PlayAnim(NMAnim(0x2F74), true, 3);
			HangCount = 1;
			RopeStep = 1;
		}
		return;
	case 1:
		DownTimer -= 1 + (MashTick(Pad) == 1 ? 1 : 0);
		if (DownTimer < 0)
		{
			if (AnalogDeflected(Pad))
			{
				DownTimer = 0;
				return;
			}
			PlayAnim(NMAnim(0x2F75), false, 3);
			RopeStep = 2;
		}
		return;
	case 3:
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			PlayAnim(NMAnim(0x2F74), true, 3);
			++HangCount;
			RopeStep = 1;
		}
		return;
	default:
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
}

void ANMWrestler::StartCornerCrash()
{
	StartCornerDaze(RunSide, false);
	LastAction = TEXT("into the turnbuckle");
}

void ANMWrestler::StepCornerDazed(const FNMPadFrame& Pad)
{
	switch (CornerStep)
	{
	case 0:
	{
		const float Target = bCornerBack ? FacePostYaw(Corner) : IntoRingYaw(Corner);
		TurnToward(Target, NM::AngleToDeg(0x155));
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, Target)) < 0.01f)
		{
			const bool bLong = bStrongWhip && !bCornerBack;
			bStrongWhip = false;
			PlayAnim(NMAnim(bLong ? 0x2F1C : (bCornerBack ? 0x2F15 : 0x2F14)), false, 2);
			CornerStep = bLong ? 4 : 1;
		}
		return;
	}
	case 6:
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			if (P == 7 || P == 8)
			{
				EnterCornerPosture(P, true);
			}
			else
			{
				ApplyPosture(P, true);
			}
		}
		return;
	case 4:
	case 5:
		if (CornerStep == 5)
		{
			TurnToward(FacePostYaw(Corner), NM::AngleToDeg(0x155));
		}
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	case 1:
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			FNMMoveRow Rec;
			Rec.Damage = 7.f;
			Rec.SpiritVictim = 3.f;
			Rec.OffencePart = 1;
			Rec.DefencePart = 1;
			if (Opponent && LastDamage >= 0.f)
			{
				ApplyHit(Opponent, Rec);
			}
			DownTimer = DazeTime();
			MashCount = 0;
			MashCooldown = 2;
			CornerEntries = 1;
			{
				const FVector2D CornerBase = CornerBaseOf(Corner, bCornerBack);
				bRebaseAnchorSet = false;
				PrevGround += CornerBase - Ground;
				Ground = CornerBase;
				Facing = PrevFacing = bCornerBack ? FacePostYaw(Corner) : IntoRingYaw(Corner);
				PendingTurn = 0.f;
			}
			PlayAnim(NMAnim(bCornerBack ? 0x2F19 : 0x2F18), true, 0);
			CornerStep = 2;
			LastAction = FString::Printf(TEXT("dazed in the corner (%d upd)"), DownTimer);
		}
		return;
	case 2:
		DownTimer -= 1 + (MashTick(Pad) == 1 ? 1 : 0);
		if (DownTimer < 0 && AnalogDeflected(Pad))
		{
			DownTimer = 0;
		}
		if (DownTimer < 0)
		{
			PlayAnim(NMAnim(bCornerBack ? 0x2F1B : 0x2F1A), false, 0);
			CornerStep = 3;
		}
		return;
	default:
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			ApplyPosture(P == 7 || P == 8 ? 1 : P, false);
		}
		return;
	}
}

bool ANMWrestler::IsRunFlag() const
{
	// Set in every step of the run, the stop, hop, duck and rope rebound included; not the forced-run lead-in nor the run-under.
	return (State == ENMState::Run && (RunStep <= 6 || (RunStep >= 20 && RunStep <= 23))) || State == ENMState::Ropes;
}

bool ANMWrestler::TouchesOpponent() const
{
	return Touches(Opponent);
}

bool ANMWrestler::Touches(const ANMWrestler* Other) const
{
	if (!Other || Other == this || Location != Other->Location)
	{
		return false;
	}
	FVector2D MeC, OtherC;
	const FVector2D Between = Other->PelvisWorld() - PelvisWorld();
	const FVector2D Dir = Between.IsNearlyZero() ? YawDir(Facing) : Between.GetSafeNormal();
	const float R = ShapeRadius(Dir, MeC) + Other->ShapeRadius(-Dir, OtherC) + (Other->IsLyingShape() ? 20.f : 0.f);
	return R > FVector2D::Distance(MeC, OtherC);
}

const ANMWrestler* ANMWrestler::FirstBodyTouched() const
{
	if (Bodies.Num() <= 2)
	{
		return Touches(Opponent) ? Opponent : nullptr;
	}
	for (const ANMWrestler* B : Bodies)
	{
		if (B && B != this && B->bInMatch && !B->IsHidden() && Touches(B))
		{
			return B;
		}
	}
	return nullptr;
}

bool ANMWrestler::IsRunnerAtMe(float MinFacingDiff) const
{
	return Opponent && Opponent->IsRunFlag() && FMath::Abs(FMath::FindDeltaAngleDegrees(Opponent->Facing, Facing)) > MinFacingDiff;
}

bool ANMWrestler::IsGroundStrikeTarget() const
{
	// Down and not busy or elevated.
	return (F80 & 8) != 0 && !(F80 & 5);
}

void ANMWrestler::StartCatch(int32 InSlot)
{
	const FNMMoveRow* Catch = FindMoveBySlot(InSlot);
	UAnimMontage* Anim = Catch ? Catch->AttackerMontage.Get() : nullptr;
	if (!Anim)
	{
		ToIdle();
		return;
	}
	CurMove = *Catch;
	CatchSlot = InSlot;
	WalkDir = -1;
	RunVel = FVector2D::ZeroVector;
	SetState(ENMState::CatchAttempt);
	PlayAnim(Anim, false, 3);
	LastAction = FString::Printf(TEXT("catch: %s"), *Catch->MoveName);
}

void ANMWrestler::StepCatchAttempt()
{
	// A catch never turns. Inside the reach anim's active window a runner within 90 of my pelvis and in front
	// of me is caught (refused when I am behind him); with a double catch, the trio.
	int32 First = 0, Last = -1;
	const bool bWindow = NMNotifies::FindWindow(CurAnim, ENMWindow::Active, First, Last) ? Notes.In(ENMWindow::Active)
		: (CurMove.HitFrame > 0 && AnimFrame >= CurMove.HitFrame && AnimFrame <= FMath::Max(CurMove.HitFrame, CurMove.HitFrameEnd));
	ANMWrestler* const Target = Opponent;
	ANMWrestler* V = Opponent;
	if (bRunGrapple)
	{
		// The running grapple decides on the first body one of the row's limbs reaches: refused means no connect this update and no
		// other body tried. A miss hurts nobody.
		ANMWrestler* Found = bWindow ? RunGrappleReach() : nullptr;
		const bool bWoeOk = !Found || Found->State != ENMState::TreeOfWoe
			|| (Found->CornerStep == 0 && Location == ENMLocation::Ring && Found->Location == ENMLocation::Ring);
		if (Found && !(Found->CanBeGrabbed(this) && bWoeOk && !Found->IsTopGrabTarget()))
		{
			UE_LOG(LogNMWrestler, Log, TEXT("%s's running grapple reaches %s but he is refused: state %s step %d, anim %s f%d, 80 0x%X"), *Row.DisplayName,
				*Found->Row.DisplayName, *UEnum::GetValueAsString(Found->State), Found->CornerStep, Found->CurAnim ? *Found->CurAnim->GetName() : TEXT("-"),
				Found->AnimFrame, Found->F80);
		}
		if (Found && Found->CanBeGrabbed(this) && bWoeOk && !Found->IsTopGrabTarget())
		{
			if (Found != Opponent)
			{
				UE_LOG(LogNMWrestler, Log, TEXT("%s: the running grapple finds %s, not its target %s"), *Row.DisplayName, *Found->Row.DisplayName,
					Opponent ? *Opponent->Row.DisplayName : TEXT("nobody"));
			}
			Opponent = V = Found;
			GrabConnects(V);
			if (V->State == ENMState::TreeOfWoe)
			{
				StartCornerPull(true);
				return;
			}
			if (V->State == ENMState::CounterStance && V->StanceTimer <= 4)
			{
				if (const FNMMoveRow* Throw = V->FindMoveBySlot(0x5B))
				{
					V->StartPairMove(this, *Throw, 3, 2, 0.f, false);
					bCatchSlide = true;
					V->LastAction = FString::Printf(TEXT("caught the runner: %s"), *Throw->MoveName);
					return;
				}
			}
			// A man on the apron is locked up across the ropes, with the first weak move there forced.
			if (V->Location == ENMLocation::Apron && Location == ENMLocation::Ring)
			{
				bStrongGrapple = false;
				bApronGrapple = true;
				bApronAttack = bCornerGrapple = bBackGrapple = false;
				LockTargetFacing = DirYaw(V->PelvisWorld() - PelvisWorld());
				bGrappleVictimDummy = false;
				bSpecialAtAttempt = bStickSpecial = false;
				SetState(ENMState::Lockup, ENMSet::Pair);
				bRunApronForce = true;
				V->ReceiveLockup(this, false, LockTargetFacing);
				LastAction = TEXT("running grapple across the ropes");
				return;
			}
			// A victim dazed in the corner gets the corner lock-up and the forced corner move instead.
			if (V->State == ENMState::CornerDazed && (V->CornerStep == 2 || V->CornerStep == 3) && Location == ENMLocation::Ring && V->Location == ENMLocation::Ring)
			{
				bStrongGrapple = false;
				bApronGrapple = bApronAttack = false;
				bCornerGrapple = true;
				Corner = V->Corner;
				bBackGrapple = V->bCornerBack;
				LockTargetFacing = bBackGrapple ? V->Facing : FRotator::NormalizeAxis(V->Facing + 180.f);
				bGrappleVictimDummy = false;
				bSpecialAtAttempt = bStickSpecial = false;
				SetState(ENMState::Lockup, ENMSet::Pair);
				bRunCornerForce = true;
				V->ReceiveLockup(this, bBackGrapple, LockTargetFacing);
				UE_LOG(LogNMWrestler, Log, TEXT("NMGRAB %s's running grapple locks up %s in the corner (%s): the forced corner move"), *Row.DisplayName,
					*V->Row.DisplayName, bBackGrapple ? TEXT("from behind") : TEXT("in front"));
				LastAction = TEXT("running grapple into the corner");
				return;
			}
			if (const FNMMoveRow* Pair = FindMoveBySlot(0x1000 | CatchSlot))
			{
				const bool bBehindNow = IsBehindOpponent();
				FNMMoveRow P2 = *Pair;
				if (bBehindNow != (CatchSlot == 0x69))
				{
					P2.AttackerMontage = Pair->ReversalAttackerMontage;
					P2.ReceiverMontage = Pair->ReversalReceiverMontage;
				}
				P2.ReversalAttackerMontage = P2.ReversalReceiverMontage = nullptr;
				P2.bReversible = false;
				StartPairMove(V, P2, 2, 2, 0.f, false);
				bBackGrapple = V->bBackGrapple = bBehindNow;
				bSnapBaseOnStart = true;
				V->bRunGrappleSlide = true;
			}
			else
			{
				StartPairMove(V, CurMove, 3, 2, bBackGrapple ? Config->LockupBackDistance : Config->LockupFrontDistance, true);
			}
			return;
		}
	}
	else if (ANMWrestler* Runner = bWindow ? CatchReach() : nullptr)
	{
		Opponent = V = Runner;
		if (IsBehindOpponent())
		{
			Opponent = V = Target;
		}
		else if (bDoubleCatch)
		{
			ANMWrestler* P = CatchPartner;
			if (P && P->State == ENMState::CatchAttempt && P->bDoubleCatch && P->CatchPartner == this)
			{
				GrabConnects(V);
				V->RunVel = FVector2D::ZeroVector;
				bTeamBehind = P->bTeamBehind = false;
				StartDoubleTeam(this, P, V, 0x1000, true);
				return;
			}
		}
		else
		{
			const FNMMoveRow* Throw = FindMoveBySlot(CatchSlot + 1);
			if (!Throw)
			{
				UE_LOG(LogNMWrestler, Warning, TEXT("%s: catch slot 0x%03X has no slot + 1 row (re-export the moveset)"), *Row.DisplayName, CatchSlot);
				Throw = &CurMove;
			}
			GrabConnects(V);
			V->RunVel = FVector2D::ZeroVector;
			StartPairMove(V, *Throw, 3, 2, 0.f, false);
			V->bCatchSlide = true;
			LastAction = FString::Printf(TEXT("caught: %s"), *Throw->MoveName);
			return;
		}
	}
	if (AnimAtLastFrame())
	{
		const int32 P = CommitAnimEnd();
		ApplyPosture(P >= 0 ? P : 1, false);
		LastAction = bRunGrapple ? TEXT("running grapple whiff") : TEXT("catch whiff");
	}
}

ANMWrestler* ANMWrestler::CatchReach() const
{
	// Every present runner, the target first; the first in front of me within reach is the one.
	const FVector2D Me = PelvisWorld();
	for (ANMWrestler* B : OtherBodies())
	{
		if (B->IsRunFlag() && B->IsStrikeTarget() && !(B->F80 & 0xC3) && B->Location != ENMLocation::Apron && B->Location == Location
			&& FVector2D::Distance(Me, B->PelvisWorld()) <= 90.f
			&& FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, DirYaw(B->PelvisWorld() - Me))) < NM::AngleToDeg(0xE3))
		{
			return B;
		}
	}
	return nullptr;
}

ANMWrestler* ANMWrestler::RunGrappleReach() const
{
	// Every other present body, the target first. A hit when one of the record's limbs is within the two radii of his
	// pelvis (xz only, no height test). The first body in reach is the one.
	TArray<ANMWrestler*, TInlineAllocator<NM::MaxBodies>> List;
	if (Bodies.Num() > 2)
	{
		for (ANMWrestler* B : Bodies)
		{
			if (!B || B == this || !B->bInMatch || B->IsHidden() || B->IsOnLadder())
			{
				continue;
			}
			if (((B->F80 & 3) && B->State != ENMState::Grappled) || (Location == ENMLocation::Ring ? B->Location == ENMLocation::Floor : B->Location != Location))
			{
				continue;
			}
			List.Add(B);
		}
		if (const int32 T = List.Find(Opponent); T > 0)
		{
			List.Swap(0, T);
		}
	}
	else if (Opponent && !(Opponent->F80 & 3) && (Location == ENMLocation::Ring ? Opponent->Location != ENMLocation::Floor : Opponent->Location == Location))
	{
		List.Add(Opponent);
	}
	if (CurMove.HitJoints.Num() == 0)
	{
		return Opponent && List.Contains(Opponent) && TryConnect() ? Opponent : nullptr;
	}
	for (ANMWrestler* B : List)
	{
		FVector HisPelvis;
		float RPelvis = 0.f;
		if (!B->StrikeJoint(1, HisPelvis, RPelvis))
		{
			continue;
		}
		static const bool bLogReach = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
		for (const int32 J : CurMove.HitJoints)
		{
			FVector Mine;
			float RJ = 0.f;
			if (!StrikeJoint(J, Mine, RJ))
			{
				continue;
			}
			const float D = FVector2D::Distance(FVector2D(Mine), FVector2D(HisPelvis));
			if (bLogReach)
			{
				UE_LOG(LogNMWrestler, Log, TEXT("%s running grapple reach on %s frame %d: joint %d %.1f <= %.1f"), *Row.DisplayName, *B->Row.DisplayName, AnimFrame, J, D, RJ + RPelvis);
			}
			if (D <= RJ + RPelvis)
			{
				return B;
			}
		}
	}
	return nullptr;
}

void ANMWrestler::StartSlotStrike(const FNMMoveRow& Move)
{
	UAnimMontage* Anim = Move.AttackerMontage.Get();
	if (!Anim)
	{
		return;
	}
	CurMove = Move;
	bHitDone = false;
	bGroundStrike = false;
	WalkDir = -1;
	RunVel = FVector2D::ZeroVector;
	SetState(ENMState::Strike);
	PlayAnim(Anim, false, Move.Grapple == ENMGrapple::Running ? 1 : 3);
	LastAction = FString::Printf(TEXT("strike: %s"), *Move.MoveName);
}

bool ANMWrestler::TryRunAttack(const FNMPadFrame& Pad)
{
	if (bWhipped)
	{
		return false;
	}
	if (Location == ENMLocation::Ring && Opponent && (Opponent->Location == ENMLocation::Floor || Opponent->Location == ENMLocation::Table)
		&& !(MatchRuleWord() & NMRule::InstantRingOut) && MayGoToFloor())
	{
		// func_80110410
		const bool bA = Pad.IsHeld(ENMButton::A);
		const bool bNoPad = bNoInputRun && RopeHits == 0;
		const FNMMoveRow* Slide = bA ? FindMoveBySlot(bNoPad ? 0x109 : 0x10A) : nullptr;
		const FNMMoveRow* Fake = !Slide && !bNoPad && !bCornerRun && (bA || AnalogDeflected(Pad)) ? FindMoveBySlot(0x10B) : nullptr;
		if (const FNMMoveRow* Use = Slide ? Slide : Fake)
		{
			const FVector2D P = PelvisWorld(), Dir = YawDir(Facing);
			float Ahead = TNumericLimits<float>::Max();
			int32 Side = RunSide;
			for (int32 S = 0; S < 4; ++S)
			{
				const float Dn = FVector2D::DotProduct(Dir, ANMRopes::Outward(S));
				const float D = Dn > KINDA_SMALL_NUMBER ? (NM::Ring().RopePlane - FVector2D::DotProduct(P, ANMRopes::Outward(S))) / Dn : Ahead;
				if (D < Ahead)
				{
					Ahead = D;
					Side = S;
				}
			}
			const float Reach = Slide && (Use->RecordFlags & 0x20) ? 390.f : 180.f;
			if (Use->AttackerMontage.Get() && Ahead <= Reach && Reach - Ahead <= 12.f)
			{
				ReleaseHeld(0);
				RunSide = Side;
				CurMove = *Use;
				DiveRow = *Use;
				bSlideDive = true;
				bHitDone = false;
				bGroundStrike = false;
				RunVel = FVector2D::ZeroVector;
				SetState(ENMState::Strike);
				PlayAnim(Use->AttackerMontage.Get(), false, 1);
				LastAction = FString::Printf(TEXT("%s: %s"), Slide ? TEXT("dive outside") : TEXT("fake dive"), *Use->MoveName);
				return true;
			}
		}
	}
	if (TrySpringboard(Pad))
	{
		return true;
	}
	if (Pad.IsHeld(ENMButton::R) && Location != ENMLocation::Apron)
	{
		if (const FNMMoveRow* Roll = FindMoveBySlot(0xD0))
		{
			ReleaseHeld(0);
			StartSlotStrike(*Roll);
			bHitDone = true;
			LastAction = TEXT("running roll");
			return true;
		}
	}
	if (Pad.IsHeld(ENMButton::L) && NMAnim(0x2E4A) && (RunStep == 1 || RunStep == 2))
	{
		ReleaseHeld(0);
		PlayAnim(NMAnim(0x2E4A), false, 3);
		RunStep = 6;
		LastAction = TEXT("running duck");
		return true;
	}
	if (!Pad.IsHeld(ENMButton::B))
	{
		// A held: the running grapple, front or behind chosen at the start. A held object does not stop it; the run loop drops it.
		if (Pad.IsHeld(ENMButton::A) && (Buffered & int32(ENMButton::A)) && Opponent)
		{
			const bool bBehind = IsBehindOpponent();
			const FNMMoveRow* Grab = FindMoveBySlot(bBehind ? 0x69 : 0x68);
			UAnimMontage* Reach = Grab ? Grab->AttackerMontage.Get() : nullptr;
			// The slot's k0 when the two share an area and the target is not dazed in the corner, in the Tree of Woe or
			// hung on the rope.
			const bool bEC19 = Opponent->IsCornerEC1()
				|| (Opponent->State == ENMState::TreeOfWoe && (Opponent->CornerStep == 0 || (Opponent->CornerStep == 2 && Opponent->CurAnim == Opponent->NMAnim(0x2F2F))))
				|| (Opponent->State == ENMState::RopeStagger && Opponent->RopeStep == 1);
			if (Reach && (!SameArea() || bEC19) && NMAnim(0x2E80))
			{
				Reach = NMAnim(0x2E80);
			}
			if (Reach)
			{
				ReleaseHeld(0);
				CurMove = *Grab;
				CatchSlot = Grab->Slot;
				bBackGrapple = bBehind;
				bStrongGrapple = false;
				WalkDir = -1;
				RunVel = FVector2D::ZeroVector;
				SetState(ENMState::CatchAttempt);
				bRunGrapple = true;
				PlayAnim(Reach, false, 3);
				LastAction = FString::Printf(TEXT("running grapple: %s"), *Grab->MoveName);
				return true;
			}
		}
		return false;
	}
	bWeaponKick = Pad.Stick.Size() >= Config->StickThreshold;
	if (HeldObject && TryWeaponStrike(2, false))
	{
		return true;
	}
	int32 S = bNoInputRun ? 0xC0 : 0xC4;
	if (Opponent && Location == ENMLocation::Ring && Opponent->Location == ENMLocation::Ring)
	{
		const bool bWoe = Opponent->State == ENMState::TreeOfWoe
			&& (Opponent->CornerStep == 0 || (Opponent->CornerStep == 2 && Opponent->CurAnim && Opponent->CurAnim == Opponent->NMAnim(0x2F2F)));
		if (Opponent->State == ENMState::CornerDazed || (Opponent->IsRunFlag() && Opponent->bWhipped && Opponent->bCornerRun))
		{
			S = 0xC8;
		}
		else if (bWoe)
		{
			S = 0xCC;
		}
	}
	if (S != 0xCC && Pad.IsHeld(ENMButton::A))
	{
		S += 2;
	}
	const FNMMoveRow* Attack = FindMoveBySlot(S);
	if (!Attack)
	{
		return false;
	}
	StartSlotStrike(*Attack);
	return true;
}

void ANMWrestler::StartBump(bool bBehind)
{
	RunVel = FVector2D::ZeroVector;
	WalkDir = -1;
	bHitFromBehind = bBehind;
	bDownReact = false;
	bHitRunning = false;
	if (Location != ENMLocation::Apron && !bBehind)
	{
		const int32 R = FMath::RandRange(0, 999);
		if (R < 300)
		{
			const bool bDown = R < 150;
			HitOutcome = bDown ? 2 : 1;
			bKnockedDown = bDown;
			SetState(ENMState::HitReact);
			PlayAnim(NMAnim(bDown ? (HealthForRolls() < 100.f ? 0x3123 : 0x3115) : 0x30FD), false, 3);
			LastAction = bDown ? TEXT("bump: knocked down") : TEXT("bump: dazed");
			return;
		}
	}
	SetState(ENMState::Bump, ENMSet::Next);
	const int32 Anim = Location == ENMLocation::Apron ? 0x326B : (bBehind || Row.WeightClass == ENMWeightClass::Light) ? 0x2E55 : 0x2E54;
	PlayAnim(NMAnim(Anim) ? NMAnim(Anim) : BaseAnim("RunStop"), false, 3);
	LastAction = TEXT("bump");
}

void ANMWrestler::StartEvade(const FNMPadFrame& Pad)
{
	const ENMWhipEvasionMove EvadeMove = Row.WhipEvasionMove;
	const bool bLeap = EvadeMove == ENMWhipEvasionMove::Either ? PadDir(Pad) != ENMDir::None : EvadeMove == ENMWhipEvasionMove::Leapfrog;
	UAnimMontage* Anim = NMAnim(bLeap ? 0x2EC8 : 0x2EC7);
	if (!Anim)
	{
		return;
	}
	WalkDir = -1;
	SetState(ENMState::Evade);
	PlayAnim(Anim, false, 3);
	LastAction = bLeap ? TEXT("leapfrog") : TEXT("drop down");
}

void ANMWrestler::StepEvade()
{
	int32 First = 0, Last = -1;
	const bool bWindow = NMNotifies::FindWindow(CurAnim, ENMWindow::Active, First, Last);
	bEvadeActive = bWindow ? Notes.In(ENMWindow::Active) : (AnimFrame >= 7 && AnimFrame <= (CurAnim == NMAnim(0x2EC8) ? 19 : 21));
	if (bEvadeActive)
	{
		for (ANMWrestler* B : OtherBodies())
		{
			if (B->State == ENMState::Run && B->RunStep == 2 && Touches(B))
			{
				B->StartRunUnder();
			}
		}
	}
	if (AnimAtLastFrame())
	{
		ApplyPosture(CommitAnimEnd(), false);
	}
}

void ANMWrestler::StartRunUnder()
{
	ReleaseHeld(0);
	SetState(ENMState::RunUnder);
	RerunHandler();
	bWhipped = bRanUnder = bRunUnderActive = bEvadePassed = true;
	PlayAnim(NMAnim(0x2ECA) ? NMAnim(0x2ECA) : BaseAnim("Run"), false, 2);
	ChangeSpirit(-2.f, true);
	LastAction = TEXT("runs under");
}

void ANMWrestler::StepRunUnder()
{
	if (RunMove(true) || State != ENMState::RunUnder)
	{
		return;
	}
	if (AnimAtLastFrame())
	{
		if (RunUnders <= 0)
		{
			RopeHits = 0;
		}
		else
		{
			bRanUnder = false;
		}
		++RunUnders;
		SetState(ENMState::Run);
		RunStep = 2;
		PlayAnim(BaseAnim("Run"), true, 1);
	}
}

void ANMWrestler::StartCounterStance()
{
	UAnimMontage* Anim = NMAnim(Row.FighterType == ENMFighterType::ProWrestler ? 0x2E65 : 0x2E66);
	if (!Anim)
	{
		return;
	}
	WalkDir = -1;
	SetState(ENMState::CounterStance);
	StanceTimer = 0;
	PlayAnim(Anim, false, 3);
	LastAction = TEXT("counter stance");
}

void ANMWrestler::StepCounterStance()
{
	++StanceTimer;
	if (AnimAtLastFrame())
	{
		ApplyPosture(CommitAnimEnd(), false);
	}
}

void ANMWrestler::StartCornerFlip(int32 C, bool bBoot)
{
	Corner = C;
	RunSide = C;
	bCornerBack = false;
	RunVel = FVector2D::ZeroVector;
	WalkDir = -1;
	Ground = FVector2D(FMath::Sign(CornerPost[C].X) * (NM::Ring().RopePlane - 25.f), FMath::Sign(CornerPost[C].Y) * (NM::Ring().RopePlane - 25.f));
	if (bBoot)
	{
		const FNMMoveRow* Boot = FindMoveBySlot(0xCF);
		if (UAnimMontage* Anim = Boot ? Boot->AttackerMontage.Get() : nullptr)
		{
			CurMove = *Boot;
			bHitDone = false;
			bGroundStrike = false;
			SetState(ENMState::Strike);
			bCornerBoot = true;
			CornerBootYaw = (Boot->RecordFlags & 0x100000) ? FacePostYaw(C) : IntoRingYaw(C);
			PlayAnim(Anim, false, 2);
			LastAction = FString::Printf(TEXT("corner flip: %s"), *Boot->MoveName);
			return;
		}
	}
	SetState(ENMState::CornerDazed);
	CornerStep = 5;
	PlayAnim(NMAnim(0x2F17), false, 0);
	LastAction = TEXT("corner flip");
}

void ANMWrestler::PathBegin(const FVector2D& Target)
{
	// func_80132374: a uniform quadratic B-spline round the opponent's base that leaves the base and ends on the target,
	// at about 6 units per update.
	static const float ArcFactor[20] = { 0.95f, 0.94751f, 0.94f, 0.92754f, 0.9103f, 0.88871f, 0.86265f, 0.83266f, 0.79916f,
		0.76297f, 0.72404f, 0.68337f, 0.64176f, 0.60018f, 0.56016f, 0.52246f, 0.48943f, 0.46405f, 0.4525f, 0.f };
	const FVector2D O = Opponent ? Opponent->Ground : Ground;
	const FVector2D A = Ground - O, B = Target - O;
	const float R = (float(A.Size()) + float(B.Size())) * 0.5f;
	const float YB = DirYaw(B);
	const float Mid = YB + FMath::FindDeltaAngleDegrees(YB, DirYaw(A)) * 0.5f;
	PathP[1] = O + YawDir(Mid) * R;
	PathP[0] = Ground * 2.f - PathP[1];
	PathP[2] = Target * 2.f - PathP[1];
	const float D1 = float(FVector2D::Distance(Ground, PathP[1])), D2 = float(FVector2D::Distance(Target, PathP[1]));
	const int32 Bend = FMath::TruncToInt(FMath::Abs(FMath::FindDeltaAngleDegrees(DirYaw(PathP[1] - Ground), DirYaw(Target - PathP[1])))
		* (4096.f / 360.f));
	const float Length = (D1 + D2) * ArcFactor[FMath::Clamp(Bend / 113, 0, 19)] / 6.f;
	PathDT = Length > KINDA_SMALL_NUMBER ? 1.f / Length : 1.f;
	PathT = 0.f;
}

bool ANMWrestler::PathAdvance()
{
	if (PathT >= 1.f)
	{
		PathT = 1.f;
	}
	const float U = 1.f - PathT;
	Ground = PathP[0] * (U * U * 0.5f) + PathP[1] * (U * PathT + 0.5f) + PathP[2] * (PathT * PathT * 0.5f);
	if (PathT >= 1.f)
	{
		return true;
	}
	PathT += PathDT;
	return false;
}

int32 ANMWrestler::PathCollide(float Div, uint32 JointMask)
{
	// The push is added to the control points, so the next path step starts from the pushed base.
	const FVector2D Before = Ground;
	const int32 Flags = WorldCollide(Div, JointMask, 0, Opponent, false);
	const FVector2D Push = Ground - Before;
	for (FVector2D& P : PathP)
	{
		P += Push;
	}
	return Flags;
}

bool ANMWrestler::TryPickUp()
{
	if (!Opponent || Location == ENMLocation::Apron)
	{
		return false;
	}
	// NM reads the flags, not the state: a move victim past his anim's down frame is a target before he reaches the lying state.
	if ((Opponent->F80 & 9) == 8 && Location == Opponent->Location)
	{
		const FVector2D Me = PelvisWorld();
		FVector2D Centre;
		float Radius = 0.f;
		Opponent->LyingEllipse(Me, Centre, Radius);
		if (FVector2D::Distance(Me, Centre) < 100.f + Radius)
		{
			StartPickUp();
			return true;
		}
	}
	if (Location == ENMLocation::Ring && Opponent->Location == ENMLocation::Ring && DistanceToOpponent() < 120.f)
	{
		if (Opponent->State == ENMState::CornerDazed && (Opponent->CornerStep == 2 || Opponent->CornerStep == 3))
		{
			StartCornerPull(false);
			return true;
		}
		if (Opponent->State == ENMState::TreeOfWoe && Opponent->CornerStep == 0)
		{
			StartCornerPull(true);
			return true;
		}
	}
	return false;
}

void ANMWrestler::StartPickUp()
{
	ANMWrestler* V = Opponent;
	SetState(ENMState::PickUp, ENMSet::Pair);
	PickStep = LegacyLoop() ? 1 : 0;
	PickFlags = 0;
	PickIndex = 0;
	PickAnimId = 0;
	WalkDir = -1;
	if (LegacyLoop())
	{
		UAnimMontage* Walk = BaseAnim(WalkFields[WalkIndex(FMath::FindDeltaAngleDegrees(Facing, 90.f))]);
		PlayAnim(Walk ? Walk : BaseAnim("Idle"), true, 3);
	}
	V->SetState(ENMState::PickedUp, ENMSet::Pair);
	V->PickStep = 0;
	V->EscapeSlot = 0;
	V->WalkDir = -1;
	LastAction = TEXT("pick up");
	V->LastAction = TEXT("being picked up");
}

void ANMWrestler::StepPickUp(const FNMPadFrame& Pad)
{
	ANMWrestler* V = Opponent;
	if (!V || (PickStep <= 4 && V->State != ENMState::PickedUp))
	{
		SetState(ENMState::Recover);
		return;
	}
	auto PlayNext = [this](int32 Blend)
	{
		PickAnimId = PickAnims[FMath::Clamp(PickIndex++, 0, 4)];
		UAnimMontage* Seq = NMAnim(PickAnimId);
		if (!Seq)
		{
			UE_LOG(LogNMWrestler, Error, TEXT("%s: pick-up anim A_%04X is missing (bake it)"), *Row.DisplayName, PickAnimId);
		}
		PlayAnim(Seq, false, Blend);
	};
	switch (PickStep)
	{
	case 0:
	{
		UAnimMontage* Walk = BaseAnim(WalkFields[WalkIndex(FMath::FindDeltaAngleDegrees(Facing, 90.f))]);
		PlayAnim(Walk ? Walk : BaseAnim("Idle"), true, 3);
		PickStep = 1;
		return;
	}
	case 1:
	{
		// Square to his body at 80 from his pelvis, on the side I'm on. NM re-seats the victim one update before this step reads him;
		// the port's pass order can reach here first, so settle him now.
		if (V->PickStep == 0)
		{
			V->SettleLyingLoop();
		}
		const int32 P = V->DownPosture;
		const bool bSpecialLying = P == 44 || P == 45, bFaceDown = (P & 1) != 0;
		const FVector2D VP = V->PelvisWorld();
		// Local x is the anim model's +x as NM draws it: with it the grab's hands meet the victim's head.
		const float XSign = NM::DrawSpace() ? -1.f : 1.f;
		const FVector2D ModelX = YawDir(V->Facing + 90.f * XSign);
		const bool bSide1 = FVector2D::DotProduct(PelvisWorld() - VP, ModelX) >= 0.f;
		const float LX = bSide1 ? 80.f : -80.f;
		const float LZ = bSpecialLying ? (bFaceDown ? 9.f : 0.f) : (bFaceDown ? -9.f : 9.f);
		const FVector2D Target = VP + YawDir(V->Facing) * LZ + ModelX * LX;
		PickFacingTarget = FRotator::NormalizeAxis(V->Facing + (bSide1 ? -90.f : 90.f) * XSign);
		const int32 RowIdx = (bSide1 ? 1 : 0) + (bFaceDown ? 2 : 0);
		for (int32 I = 0; I < 5; ++I)
		{
			PickAnims[I] = bSpecialLying ? (I < 3 ? WrestlerT().Seated[RowIdx][I] : 0) : WrestlerT().Flat[RowIdx][I];
		}
		PickIndex = 0;
		PathBegin(Target);
		PickStep = 2;
	}
		[[fallthrough]];
	case 2:
	{
		PathCollide(2.f, MaskPelvis);
		const bool bPathDone = PathAdvance();
		const float Left = FMath::FindDeltaAngleDegrees(Facing, PickFacingTarget);
		const bool bTurned = FMath::Abs(Left) < NM::AngleToDeg(0x38);
		Facing = bTurned ? PickFacingTarget : FRotator::NormalizeAxis(Facing + FMath::Sign(Left) * NM::AngleToDeg(0x38));
		if (!bPathDone || !bTurned)
		{
			return;
		}
		const bool bSpecialLying = V->DownPosture == 44 || V->DownPosture == 45;
		PickStep = bSpecialLying ? 4 : 3;
		PickFlags |= bSpecialLying ? 8 : 0;
		PlayNext(2);
		PickFlags |= 1;
		return;
	}
	case 3:
		WorldCollide(2.f, MaskPelvis, 0, V->State == ENMState::PickedUp ? V : nullptr, true);
		if (!AnimAtLastFrame())
		{
			return;
		}
		if (Pad.IsHeld(ENMButton::R))
		{
			PickStep = 4;
		}
		else
		{
			PickStep = 7;
			PickIndex = 4;
			PickFlags |= 4;
		}
		PlayNext(0);
		return;
	case 4:
		WorldCollide(2.f, MaskPelvis, 0, V->State == ENMState::PickedUp ? V : nullptr, true);
		if (!AnimAtLastFrame())
		{
			return;
		}
		if (PickFlags & 2)
		{
			if (V->DownPosture & 1)
			{
				PickFlags |= 0x10;
			}
			++PickIndex;
		}
		PlayNext(0);
		PickStep = 5;
		return;
	case 5:
	{
		WorldCollide(2.f, MaskPelvis, 0, V->State == ENMState::PickedUp ? V : nullptr, true);
		if (!AnimAtLastFrame())
		{
			return;
		}
		const int32 P = CommitAnimEnd();
		if (PickFlags & 0x10)
		{
			PickAnimId = 0x2E85;
			PlayAnim(NMAnim(0x2E85), false, 1);
			PickStep = 6;
			return;
		}
		if (PickFlags & 2)
		{
			ApplyPosture(P, false);
			LastAction = TEXT("pick-up reversed");
			return;
		}
		SetState(ENMState::Recover);
		LastAction = TEXT("picked him up");
		return;
	}
	case 6:
		return;
	case 7:
		WorldCollide(2.f, MaskPelvis, 0, V->State == ENMState::PickedUp ? V : nullptr, true);
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
			LastAction = TEXT("dropped him");
		}
		return;
	default:
		return;
	}
}

void ANMWrestler::StepPickedUp()
{
	ANMWrestler* A = Opponent;
	auto BackDown = [this](int32 P)
	{
		ReturnToLying(P);
		LastAction = FString::Printf(TEXT("down (%d upd)"), DownTimer);
	};
	if (!A || (PickStep <= 3 && A->State != ENMState::PickUp))
	{
		// The pair broke before the lift; the attacker may already have finished, since the victim runs up to an update behind.
		BackDown(DownPosture);
		return;
	}
	auto PlayHis = [this, A](int32 Blend)
	{
		UAnimMontage* Seq = NMAnim(A->PickAnimId + 1);
		if (!Seq)
		{
			UE_LOG(LogNMWrestler, Error, TEXT("%s: pick-up victim anim A_%04X is missing (bake it)"), *Row.DisplayName, A->PickAnimId + 1);
		}
		PlayAnim(Seq, false, Blend);
	};
	switch (PickStep)
	{
	case 0:
		SettleLyingLoop();
		PickStep = 1;
		[[fallthrough]];
	case 1:
	{
		if (!(A->PickFlags & 1))
		{
			return;
		}
		PlayHis(6);
		if ((IsSpecial() || !A->IsSpecial()) && HealthForRolls() <= 128.f)
		{
			const int32 P = Spirit >= 100.f ? 600 : Spirit >= 80.f ? 400 : Spirit >= 60.f ? 300 : Spirit >= 40.f ? 200 : 100;
			static float Forced = -1.f;
			if (Forced < 0.f && !FParse::Value(FCommandLine::Get(), TEXT("NMPickRoll="), Forced))
			{
				Forced = 2.f;   // -NMPickRoll=1 forces the reversal, 0 never
			}
			if (Forced <= 1.f ? FMath::FRand() < Forced : FMath::RandRange(0, 999) <= P)
			{
				A->PickFlags |= 2;
			}
		}
		PickStep = (A->PickFlags & 8) ? 3 : 2;
		return;
	}
	case 2:
		WorldCollide(2.f, MaskPelvis, 0, A->State == ENMState::PickUp ? A : nullptr, true);
		if (!AnimAtLastFrame())
		{
			return;
		}
		PlayHis(0);
		PickStep = (A->PickFlags & 4) ? 6 : 3;
		return;
	case 3:
		WorldCollide(2.f, MaskPelvis, 0, A->State == ENMState::PickUp ? A : nullptr, true);
		if (!AnimAtLastFrame())
		{
			return;
		}
		PlayHis(0);
		if (A->PickFlags & 0x10)
		{
			EscapeSlot = FMath::RandRange(0, 999) <= 750 ? 0x54 : 0x55;
			int32 Forced = 0;   // -NMPickEscape=84 | 85
			if (FParse::Value(FCommandLine::Get(), TEXT("NMPickEscape="), Forced) && (Forced == 0x54 || Forced == 0x55))
			{
				EscapeSlot = Forced;
			}
		}
		PickStep = 4;
		return;
	case 4:
	{
		WorldCollide(2.f, MaskPelvis, 0, A->State == ENMState::PickUp ? A : nullptr, true);
		if (!AnimAtLastFrame())
		{
			return;
		}
		const int32 P = CommitAnimEnd();
		if (A->PickFlags & 0x10)
		{
			PendingTurn = 0.f;
			Facing = PrevFacing = A->Facing;
			PlayAnim(NMAnim(0x2E86), false, 1);
			PickStep = 5;
			return;
		}
		if (A->PickFlags & 2)
		{
			SetState(ENMState::Recover);
			LastAction = TEXT("reversed the pick-up");
			return;
		}
		ApplyPosture(P, true);
		return;
	}
	case 5:
	{
		const FNMMoveRow* Esc = FindMoveBySlot(EscapeSlot);
		UAnimMontage* K0 = Esc ? Esc->AttackerMontage.Get() : nullptr;
		if (!K0)
		{
			UE_LOG(LogNMWrestler, Error, TEXT("%s: escape slot 0x%02X has no anim: standing both up"), *Row.DisplayName, EscapeSlot);
			SetState(ENMState::Recover);
			A->SetState(ENMState::Recover);
			return;
		}
		FNMMoveRow M = *Esc;
		M.Continuation = 0;
		PlayAnim(K0, false, 1);
		StartPairMove(A, M, 1, 1, 0.f, true);
		return;
	}
	case 6:
	{
		WorldCollide(2.f, MaskPelvis, 0, A->State == ENMState::PickUp ? A : nullptr, true);
		if (AnimAtLastFrame())
		{
			BackDown(CommitAnimEnd());
		}
		return;
	}
	default:
		return;
	}
}

void ANMWrestler::StartHunched()
{
	// The down / corner timer left keeps counting (a stale negative = up at once).
	SetState(ENMState::Hunched);
	WalkDir = -1;
	HunchStep = 1;
	bHunchBusy = true;
	PlayAnim(NMAnim(0x310C), true, 1);
	LastAction = FString::Printf(TEXT("hunched (%d upd)"), FMath::Max(DownTimer, 0));
}

void ANMWrestler::StepHunched(const FNMPadFrame& Pad, float CameraYawDeg)
{
	bHunchBusy = false;
	WorldCollide(2.f, MaskPelvis, 0, nullptr, false);
	if (HunchStep == 1)
	{
		if (Pad.Stick.Size() >= Config->StickThreshold)
		{
			const FVector2D Move = StickToWorld(Pad.Stick, CameraYawDeg);
			Ground += WalkVelocity(Move) * 0.125f;
		}
		WorldCollide(1.f, MaskPelvis, 0, nullptr, false);
		DownTimer -= 1;
		if (MashTick(Pad) == 1)
		{
			DownTimer -= 1;
		}
		if (DownTimer < 0)
		{
			if (AnalogDeflected(Pad))
			{
				DownTimer = 0;
				return;
			}
			PlayAnim(NMAnim(0x310D), false, 3);
			HunchStep = 2;
		}
		return;
	}
	if (AnimAtLastFrame())
	{
		ApplyPosture(CommitAnimEnd(), false);
	}
}

void ANMWrestler::StartCornerPull(bool bTree)
{
	ANMWrestler* V = Opponent;
	const bool bBack = !bTree && V->bCornerBack;
	PullAnimId = bTree ? 0x2F2D : bBack ? 0x2F24 : 0x2F22;
	bPullBack = bBack;
	SetState(ENMState::CornerPull, ENMSet::Pair);
	WalkDir = -1;
	PullStep = 0;
	if (LegacyLoop())
	{
		StepCornerPull();
	}
	V->SetState(ENMState::CornerPulled, ENMSet::Pair);
	V->PullStep = 0;
	V->WalkDir = -1;
	LastAction = bTree ? TEXT("pulls him off the turnbuckle") : TEXT("pulls him out of the corner");
}

bool ANMWrestler::TryCornerTurn()
{
	// pair 0x3C / 0x3D: a man dazed in the corner is turned round in it
	ANMWrestler* V = Opponent;
	if (!V || Location != ENMLocation::Ring || V->Location != ENMLocation::Ring || !V->IsCornerEC1() || V->CornerStep == 3
		|| FVector2D::Distance(PelvisWorld(), V->PelvisWorld()) >= 120.f)
	{
		return false;
	}
	const bool bFacesPost = V->bCornerBack;
	ReleaseHeld(0);
	PullAnimId = bFacesPost ? 0x2F28 : 0x2F26;
	bPullBack = bFacesPost;
	SetState(ENMState::CornerPull, ENMSet::Pair);
	WalkDir = -1;
	PullStep = 0;
	V->SetState(ENMState::CornerPulled, ENMSet::Pair);
	V->PullStep = 0;
	V->WalkDir = -1;
	LastAction = TEXT("turns him round in the corner");
	return true;
}

void ANMWrestler::StepCornerPull()
{
	if (PullStep == 0 && Opponent)
	{
		ANMWrestler* V = Opponent;
		const FVector2D Pelvis = (bPosedValid && !LegacyLoop()) ? PosedPelvis + (Ground - BeginGround) : PelvisWorld();
		PrevGround += Pelvis - Ground;
		Ground = Pelvis;
		const FVector2D Target = V->Ground + YawDir(V->Facing) * (bPullBack ? -40.f : 40.f);

		const float FaceTo = bPullBack ? V->Facing : V->Facing + 180.f;
		PullSlideLeft = 12;
		PullSlideStep = (Target - Ground) / 12.f;
		PullSlideTurn = FMath::FindDeltaAngleDegrees(Facing, FaceTo) / 12.f;
		PullStep = 1;
		PlayAnim(NMAnim(PullAnimId), false, 2);
	}
	if (PullSlideLeft > 0)
	{
		Ground += PullSlideStep;
		Vel288 = PullSlideStep;
		Facing = FRotator::NormalizeAxis(Facing + PullSlideTurn);
		--PullSlideLeft;
	}
	if (AnimAtLastFrame())
	{
		ApplyPosture(CommitAnimEnd(), false);
	}
}

void ANMWrestler::StepCornerPulled()
{
	if (PullStep == 0)
	{
		const int32 Id = (Opponent ? Opponent->PullAnimId : 0x2F22) + 1;
		UAnimMontage* Seq = NMAnim(Id);
		if (!Seq)
		{
			UE_LOG(LogNMWrestler, Error, TEXT("%s: corner pull victim anim A_%04X is missing (bake it)"), *Row.DisplayName, Id);
		}
		PlayAnim(Seq, false, 2);
		PullStep = 1;
		return;
	}
	if (AnimAtLastFrame())
	{
		ApplyPosture(CommitAnimEnd(), true);
	}
}

void ANMWrestler::JointsAtFrame(const UAnimMontage* Seq, int32 Frame, TArray<FVector2D>& Out, bool bIndexed, TArray<float>* OutHeights) const
{
	if (!Seq || !Seq->GetSkeleton())
	{
		return;
	}
	if (bIndexed)
	{
		Out.Init(PelvisWorld(), 20);
		if (OutHeights)
		{
			OutHeights->Init(0.f, 20);
		}
	}
	const FReferenceSkeleton& Ref = Seq->GetSkeleton()->GetReferenceSkeleton();
	const FAnimExtractContext Ctx(double(FMath::Max(0, Frame)) / NM::FrameRate);
	TMap<int32, FTransform> Cs;
	TFunction<FTransform(int32)> Component = [&](int32 B) -> FTransform
	{
		if (const FTransform* Found = Cs.Find(B))
		{
			return *Found;
		}
		const int32 P = Ref.GetParentIndex(B);
		if (P == INDEX_NONE)
		{
			Cs.Add(B, FTransform::Identity);
			return FTransform::Identity;
		}
		FTransform L;
		NMMontages::Source(Seq)->GetBoneTransform(L, FSkeletonPoseBoneIndex(B), Ctx, false);
		const FTransform R = L * Component(P);
		Cs.Add(B, R);
		return R;
	};
	for (int32 K = 1; K <= 19; ++K)
	{
		int32 B = Ref.FindBoneIndex(FName(JointBone[K]));
		if (B == INDEX_NONE)
		{
			B = Ref.FindBoneIndex(FName(*FString(JointBone[K]).Replace(TEXT("."), TEXT("_"))));
		}
		if (B != INDEX_NONE)
		{
			const FVector Local = NM::AnimLocalToGame(Mesh->GetRelativeRotation().RotateVector(Component(B).GetLocation()));
			const FVector2D W = Ground + LocalToWorld(FVector2D(Local.X, -Local.Y), Facing);
			if (bIndexed)
			{
				Out[K] = W;
				if (OutHeights)
				{
					(*OutHeights)[K] = float(Local.Z);
				}
			}
			else
			{
				Out.Add(W);
				if (OutHeights)
				{
					OutHeights->Add(float(Local.Z));
				}
			}
		}
	}
}

bool ANMWrestler::WhipSpecialRoll() const
{
	const int32 P = Spirit >= 100.f ? 1000 : Spirit >= 81.f ? 500 : Spirit >= 61.f ? 333 : Spirit >= 31.f ? 250 : Spirit >= 11.f ? 200 : 125;
	static float Forced = -1.f;
	if (Forced < 0.f && !FParse::Value(FCommandLine::Get(), TEXT("NMWhipRoll="), Forced))
	{
		Forced = 2.f;
	}
	return Forced <= 1.f ? FMath::FRand() < Forced : FMath::RandRange(0, 999) < P;
}

void ANMWrestler::StartVictory()
{
	if (GetHeldObject())
	{
		UE_LOG(LogTemp, Log, TEXT("NMWIN %s lets go of what he holds before his victory taunt"), *Row.DisplayName);
		ReleaseHeld(0);
	}
	TauntStep = 20;
	VictoryTimer = 0;
	bVictoryStance = false;
	if (Row.VictoryPoses.Num() >= 4)
	{
		int32 Pick = 3;
		if (!IsSpecial())
		{
			const int32 Loss = FMath::FloorToInt(LastHealthLoss);
			Pick = Loss >= 22 ? 2 : Loss >= 15 ? 1 : Condition >= 128.f ? 0 : Condition >= 64.f ? 1 : 2;
		}
		if (UAnimMontage* Pose = ResolveAnim(Row.VictoryPoses[Pick]))
		{
			TauntRow = FNMMoveRow();
			TauntRow.Slot = 0xEB;
			TauntRow.MoveName = TEXT("Victory pose");
			TauntRow.AttackerMontage = Pose;
			CurMove = TauntRow;
			if (State != ENMState::Taunt)
			{
				SetState(ENMState::Taunt);
			}
			PlayAnim(Pose, false, 3);
			bVictoryPart2Done = true;
			LastAction = TEXT("WINNER");
			UE_LOG(LogTemp, Log, TEXT("NMWIN %s: Revenge's victory pose %d (%s; last loss %.0f, health %.0f%s)"), *Row.DisplayName, Pick,
				*GetNameSafe(Pose), LastHealthLoss, Condition, IsSpecial() ? TEXT(", SPECIAL") : TEXT(""));
			return;
		}
	}
	BeginTaunt(0xEB, 3, false);
	// -NMVictoryMove<n>=0x3912 gives the victory slot a two-part taunt.
	FString DevVictoryMove;
	if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMVictoryMove%d="), Slot + 1), DevVictoryMove)
		&& FCString::Strtoi(*DevVictoryMove, nullptr, 0) == 0x3912)
	{
		if (UAnimMontage* A = NMAnim(0x442A))
		{
			TauntRow.AttackerMontage = A;
			TauntRow.RecordFlags = 0x1002000;
			TauntRow.MoveId = 0x3912;
			PlayAnim(A, false, 3);
		}
	}
	bVictoryPart2Done = !(TauntRow.RecordFlags & 0x1000000);
	if (const ANMReferee* VicRef = Referee())
	{
		bVictoryPart2Done |= VicRef->GetVictoryType() == ENMVictoryType::VPW2;
	}
	LastAction = TEXT("WINNER");
}

void ANMWrestler::LoseHealth(float Amount)
{
	LastHealthLoss = FMath::Abs(Amount);
	Condition = FMath::Max(0.f, Condition - Amount);
	AfterHealthChange();
}

int32 ANMWrestler::DazeTime() const
{
	if (IsSpecial())
	{
		return 0;
	}
	// -NMDazeMin=<updates>: a floor on the daze time.
	static const int32 ProbeDazeMin = [] { int32 N = 0; FParse::Value(FCommandLine::Get(), TEXT("NMDazeMin="), N); return N; }();
	return FMath::Max(ProbeDazeMin, 100 - (FMath::TruncToInt(Spirit) / 2 + FMath::TruncToInt(Condition) / 4));
}

void ANMWrestler::EnterCornerPosture(int32 Posture, bool bKeepTimer)
{
	bCornerBack = Posture == 8;
	const FVector2D CornerBase = CornerBaseOf(Corner, bCornerBack);
	SetState(ENMState::CornerDazed);
	CornerStep = 2;
	if (!bKeepTimer)
	{
		DownTimer = DazeTime();
		MashCount = 0;
		MashCooldown = 2;
	}
	++CornerEntries;
	bRebaseAnchorSet = false;
	PrevGround += CornerBase - Ground;
	Ground = CornerBase;
	Facing = PrevFacing = bCornerBack ? FacePostYaw(Corner) : IntoRingYaw(Corner);
	PendingTurn = 0.f;
	PlayAnim(NMAnim(bCornerBack ? 0x2F19 : 0x2F18), true, 0);
	LastAction = FString::Printf(TEXT("dazed in the corner (%d upd)"), DownTimer);
}

void ANMWrestler::StartTreeOfWoe()
{
	const int32 T = IsSpecial() ? 0 : FMath::Max(0, 100 - (FMath::TruncToInt(Spirit) / 2 + FMath::TruncToInt(Condition) / 4));
	DownTimer = T * (bStrongGrapple ? 8 : 4);
	MashCount = 0;
	MashCooldown = 2;
	CornerEntries = 0;
	const FVector2D CornerBase = CornerInset(Corner, 21.f);
	SetState(ENMState::TreeOfWoe);
	RerunHandler();
	CornerStep = 0;
	++CornerEntries;
	bRebaseAnchorSet = false;
	PrevGround += CornerBase - Ground;
	Ground = CornerBase;
	Facing = PrevFacing = IntoRingYaw(Corner);
	PendingTurn = 0.f;
	PlayAnim(NMAnim(0x2F2C), true, 0);
	LastAction = FString::Printf(TEXT("tree of woe (%d upd)"), DownTimer);
}

void ANMWrestler::StepTreeOfWoe(const FNMPadFrame& Pad)
{
	switch (CornerStep)
	{
	case 0:
		DownTimer -= 1 + (MashTick(Pad) == 1 ? 1 : 0);
		if (DownTimer < 0 && AnalogDeflected(Pad))
		{
			DownTimer = 0;
		}
		if (DownTimer < 0)
		{
			PlayAnim(NMAnim(0x2F31), false, 2);
			CornerStep = 1;
		}
		return;
	case 2:
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			if (P == 10)
			{
				const FVector2D CornerBase = CornerInset(Corner, 21.f);
				bRebaseAnchorSet = false;
				PrevGround += CornerBase - Ground;
				Ground = CornerBase;
				Facing = PrevFacing = IntoRingYaw(Corner);
				PendingTurn = 0.f;
				PlayAnim(NMAnim(0x2F2C), true, 0);
				++CornerEntries;
				CornerStep = 0;
			}
			else
			{
				ApplyPosture(P, true);
			}
		}
		return;
	default:
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
}

namespace
{
	ENMLocation LocationOf(int32 Code)
	{
		return Code == 2 ? ENMLocation::Floor : Code == 3 ? ENMLocation::Apron : ENMLocation::Ring;
	}
}

void ANMWrestler::StartOverTop(bool bHang, bool bBehind, int32 Side)
{
	bFromHang = bHang;
	TransitSide = Side;
	WalkDir = -1;
	bKnockedDown = false;
	SetState(ENMState::OverTop);
	if (bHang)
	{
		// With the cage rule he falls forward into the ring instead, the location unchanged.
		PlayAnim(NMAnim(IsCageMatch() ? 0x2F78 : 0x2F77), false, 2);
		TransitStep = 2;
		LastAction = TEXT("over the top rope!");
		return;
	}
	const FVector2D N = ANMRopes::Outward(Side);
	const FVector2D Pelvis = PelvisWorld();
	PrevGround += Pelvis - Ground;
	Ground = Pelvis;
	const FVector2D Target = Ground - N * (FVector2D::DotProduct(Ground, N) - (NM::Ring().RopePlane - 55.f));
	ClimbSlideLeft = 6;
	ClimbVel = (Target - Ground) / 6.f;
	ClimbTurn = FMath::FindDeltaAngleDegrees(Facing, DirYaw(bBehind ? N : -N)) / 6.f;
	int32 FloorChance = 200;
	FParse::Value(FCommandLine::Get(), TEXT("NMOverTopFloor="), FloorChance);   // -NMOverTopFloor=<per mille>
	const bool bFloor = FMath::RandRange(1, 1000) <= FloorChance;
	PlayAnim(NMAnim(bFloor ? (bBehind ? 0x2F6F : 0x2F70) : (bBehind ? 0x2F71 : 0x2F72)), false, 2);
	TransitStep = 1;
	LastAction = bFloor ? TEXT("over the top to the floor!") : TEXT("over the top onto the apron!");
}

void ANMWrestler::StepOverTop()
{
	if ((TransitStep == 1 || TransitStep == 3) && ClimbSlideLeft > 0)
	{
		Ground += ClimbVel;
		Vel288 = ClimbVel;
		Facing = FRotator::NormalizeAxis(Facing + ClimbTurn);
		--ClimbSlideLeft;
	}
	if (!AnimAtLastFrame())
	{
		return;
	}
	if (TransitStep == 4)
	{
		ApplyPosture(CommitAnimEnd(), false);
		return;
	}
	const int32 P = CommitAnimEnd();
	int32 Code = 0;
	if (NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code))
	{
		Location = PendingHeight = LocationOf(Code);
			bHeightPending = true;
	}
	// Landing on the floor and the apron knock-offs cost no health, only down time.
	const bool bApron = Location == ENMLocation::Apron;
	int32 RecIndex = bApron ? 0x12 : 0x11;
	if (TransitStep == 3)
	{
		const FName Id = CurAnim ? CurAnim->GetFName() : NAME_None;
		RecIndex = Id == FName(TEXT("A_326C")) ? 0x17 : Id == FName(TEXT("A_326D")) ? 0x18 : 0x11;
	}
	const FNMMoveRow* Rec = Props ? Props->GenericRecord(RecIndex) : nullptr;
	if (Opponent && Rec)
	{
		ApplyHit(Opponent, *Rec);
	}
	if (Location == ENMLocation::Floor && HealthForRolls() < 25.f && MayCrawlUp())
	{
		if (P >= 20 && P <= 47)
		{
			DownPosture = P;
			bDownFaceUp = (P & 1) == 0;
			PostureF80(P);
		}
		PlayAnim(NMAnim(bDownFaceUp ? 0x2F82 : 0x2F83), false, 1);
		TransitStep = 4;
		LastAction = TEXT("crawling to his knees");
		return;
	}
	ApplyPosture(P >= 0 ? P : (bApron ? 4 : 21), true);
}

namespace
{
	// Only the middles of the ring skirt can be climbed, not the corner pieces. Measured from the rope plane, so a resized ring keeps them.
	bool OnSkirtMiddle(int32 Side, const FVector2D& Pelvis)
	{
		const float Across = (Side & 1) ? Pelvis.Y : Pelvis.X;
		const float P = NM::Ring().RopePlane;
		return Side < 2 ? (Across > -P && Across < P - 11.f) : (Across > -(P - 11.f) && Across < P);
	}
}

bool ANMWrestler::TryRingTransit(const FNMPadFrame& Pad, float CameraYawDeg)
{
	const FVector2D In = StickToWorld(Pad.Stick, CameraYawDeg);
	if (In.Size() < Config->StickThreshold)
	{
		return false;
	}
	const FVector2D Pelvis = PelvisWorld();
	for (int32 S = 0; S < 4; ++S)
	{
		const FVector2D N = ANMRopes::Outward(S);
		const float Out = FVector2D::DotProduct(Pelvis, N);
		const float Along = FVector2D::DotProduct(Pelvis, ANMRopes::AlongAxis(S));
		if (Location == ENMLocation::Ring && !IsCageMatch() && Out >= NM::Ring().RopePlane - 30.f - 12.f && FMath::Abs(Along) < NM::Ring().RopePlane
			&& FVector2D::DotProduct(In.GetSafeNormal(), N) > 0.7071f)
		{
			StartRingExit(S);
			return true;
		}
		// Only a man allowed in the ring may start the climb.
		if (Location == ENMLocation::Floor && Out >= NM::Ring().SkirtPlane && Out <= NM::Ring().SkirtPlane + 30.f + 12.f && OnSkirtMiddle(S, Pelvis)
			&& FVector2D::DotProduct(In.GetSafeNormal(), -N) > 0.7071f && MayEnterRing())
		{
			StartClimbFromFloor(S);
			return true;
		}
	}
	return false;
}

void ANMWrestler::StartClimbFromFloor(int32 Side)
{
	const FVector2D Pelvis = PelvisWorld();
	const FVector2D N = ANMRopes::Outward(Side & 3);
	const float Out = FVector2D::DotProduct(Pelvis, N);
	bTransitIn = true;
	TransitSide = Side & 3;
	Location = ENMLocation::Apron;
	SetState(ENMState::RingTransit);
	TransitStep = 0;
	RerunHandler();
	PrevGround += Pelvis - Ground;
	Ground = Pelvis;
	const FVector2D Target = Ground - N * (Out - (NM::Ring().SkirtPlane + 55.f));
	ClimbSlideLeft = 6;
	ClimbVel = (Target - Ground) / 6.f;
	ClimbTurn = FMath::FindDeltaAngleDegrees(Facing, DirYaw(-N)) / 6.f;
	PlayAnim(BaseAnim("Idle"), true, 0);
	LastAction = TEXT("climbing in");
}

void ANMWrestler::StartRingExit(int32 Side)
{
	const FVector2D Pelvis = PelvisWorld();
	const FVector2D N = ANMRopes::Outward(Side & 3);
	const float Out = FVector2D::DotProduct(Pelvis, N);
	bTransitIn = false;
	TransitSide = Side & 3;
	if (HeldObject && !MayGoToFloor())
	{
		ReleaseHeld(0);
	}
	SetState(ENMState::RingTransit);
	TransitStep = 0;
	RerunHandler();
	PrevGround += Pelvis - Ground;
	Ground = Pelvis;
	const FVector2D Target = Ground - N * (Out - (NM::Ring().RopePlane - 55.f));
	ClimbSlideLeft = 6;
	ClimbVel = (Target - Ground) / 6.f;
	ClimbTurn = FMath::FindDeltaAngleDegrees(Facing, DirYaw(N)) / 6.f;
	PlayAnim(BaseAnim("Idle"), true, 2);
	LastAction = IsLost() ? TEXT("eliminated: leaving the ring") : TEXT("leaving the ring");
}

int32 ANMWrestler::RingExitAnim() const
{
	// func_8011E748
	const ENMRingEntry E = Row.RingEntry;
	if (E == ENMRingEntry::OverTheTop) { return 0x2F53; }
	if (E == ENMRingEntry::Women) { return 0x2F61; }
	return HealthForRolls() >= 128.f && (E == ENMRingEntry::Jump || E == ENMRingEntry::LeapFrog) ? 0x2F50 : 0x2F4D;
}

int32 ANMWrestler::ApronEntryAnim() const
{
	// func_8011EBC0 step 0
	const ENMRingEntry E = Row.RingEntry;
	if (E == ENMRingEntry::OverTheTop) { return 0x2F5C; }
	if (E == ENMRingEntry::Women) { return 0x2F5F; }
	if (HealthForRolls() < 128.f) { return 0x2F5A; }
	return E == ENMRingEntry::Jump ? 0x2F5B : E == ENMRingEntry::LeapFrog ? 0x2F5D : E == ENMRingEntry::FlipOver ? 0x2F5E : 0x2F5A;
}

void ANMWrestler::StepRingTransit(const FNMPadFrame& Pad)
{
	auto Finish = [this]()
	{
		const int32 P = CommitAnimEnd();
		int32 Code = 0;
		if (NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code))
		{
			Location = PendingHeight = LocationOf(Code);
			bHeightPending = true;
		}
		else if (bTransitSteps)
		{
			PendingHeight = Location;
			bHeightPending = true;
		}
		FaceOverride.Reset();
		ApplyPosture(P >= 0 ? P : 1, false);
	};
	switch (TransitStep)
	{
	case 0:
		if (ClimbSlideLeft > 0)
		{
			Ground += ClimbVel;
			Vel288 = ClimbVel;
			Facing = FRotator::NormalizeAxis(Facing + ClimbTurn);
			--ClimbSlideLeft;
		}
		if (ClimbSlideLeft <= 0)
		{
			SetCrossingOverride(TransitSide, (NM::Ring().RopePlane - 32.f));
			if (HeldObject)
			{
				const int32 C = FMath::Max(0, HeldClass());
				if (bTransitIn)
				{
					Location = ENMLocation::Ring;
				}
				PlayAnim(NMAnim((bTransitIn ? 0x30B6 : 0x30BA) + C), false, 2);
				TransitStep = 3;
				LastAction = bTransitIn ? TEXT("climbing in with it") : TEXT("climbing out with it");
				return;
			}
			TransitAnimId = bTransitIn ? (Row.RingEntry == ENMRingEntry::Women ? 0x2F64 : 0x2F57) : RingExitAnim();
			PlayAnim(NMAnim(TransitAnimId), false, 2);
			TransitStep = 2;
		}
		return;
	case 2:
		if (AnimAtLastFrame())
		{
			// The second half goes on in the first one's frame: no turn is taken in between.
			const bool bOn = bTransitIn ? (Pad.IsHeld(ENMButton::CUp) && MayEnterRing()) : ((Pad.IsHeld(ENMButton::CUp) || (IsLost() && (RumbleMatch() || TripleLostLeaves()))) && MayGoToFloor());
			if (bTransitIn && bOn)
			{
				Location = ENMLocation::Ring;
			}
			PlayAnim(NMAnim(TransitAnimId + (!bOn ? 1 : bTransitIn && Row.RingEntry == ENMRingEntry::OverTheTop ? -1 : 2)), false, 0);
			TransitStep = 3;
		}
		return;
	default:
		if (AnimAtLastFrame())
		{
			Finish();
		}
		return;
	}
}

void ANMWrestler::SettleOnApron(bool bHunch)
{
	const FVector2D P = PelvisWorld();
	TransitSide = ANMRopes::SideFacing(P);
	const FVector2D N = ANMRopes::Outward(TransitSide);
	const FVector2D ApronBase = P - N * (FVector2D::DotProduct(P, N) - NM::Ring().ApronLine);
	bRebaseAnchorSet = false;
	PendingTurn = 0.f;
	PrevGround = Ground = ApronBase;
	Facing = PrevFacing = DirYaw(-N);
	SetState(ENMState::Apron);
	ApronBusy = 2;
	ApronPostPush = 0;
	WalkDir = -1;
	if (bHunch)
	{
		// The time left keeps counting, normally none: over the top he gets straight up.
		ApronStep = 0;
		MashCount = 0;
		MashCooldown = 2;
	}
	else
	{
		ApronStep = 2;
	}
	PlayAnim(NMAnim(bHunch ? 0x310E : 0x2DE1), true, 0);
	LastAction = bHunch ? TEXT("hunched on the apron") : TEXT("on the apron");
}

void ANMWrestler::ApronCollide()
{
	// The r 30 circle at base + 10 keeps the base on the 265 line and within +-178.
	const FVector2D N = ANMRopes::Outward(TransitSide), A = ANMRopes::AlongAxis(TransitSide);
	const float Along = FMath::Clamp(float(FVector2D::DotProduct(Ground, A)), -NM::Ring().ApronAlongMax, NM::Ring().ApronAlongMax);
	Ground = N * NM::Ring().ApronLine + A * Along;
}

bool ANMWrestler::CanStrike(const ANMWrestler* Attacker, const FNMMoveRow& Strike) const
{
	// A ring attacker reaches the ring and the apron; a floor attacker the floor and the apron. Each apron strike
	// reaches one place only.
	if (Attacker->Location == ENMLocation::Apron)
	{
		if (Strike.Slot == 0xDA) return Location == ENMLocation::Ring;
		if (Strike.Slot == 0xDB) return Location == ENMLocation::Floor;
		return Location == ENMLocation::Apron;
	}
	if (Attacker->Location == ENMLocation::Ring)
	{
		return Location == ENMLocation::Ring || Location == ENMLocation::Apron;
	}
	if (Attacker->Location == ENMLocation::Cage)
	{
		return Location == ENMLocation::Ring;
	}
	return Location != ENMLocation::Ring;
}

void ANMWrestler::StartApronKnockOff(int32 ReactFlags)
{
	const FVector2D P = PelvisWorld();
	TransitSide = ANMRopes::SideFacing(P);
	const FVector2D N = ANMRopes::Outward(TransitSide);
	PrevGround += (P - N * (FVector2D::DotProduct(P, N) - NM::Ring().ApronLine)) - Ground;
	Ground = P - N * (FVector2D::DotProduct(P, N) - NM::Ring().ApronLine);
	Facing = DirYaw(-N);
	Location = ENMLocation::Floor;
	bFromHang = false;
	WalkDir = -1;
	SetState(ENMState::OverTop);
	TransitStep = 3;
	int32 Anim = 0x326C;
	if (ReactFlags & 0x1000)
	{
		Anim = 0x326F;
	}
	else if ((ReactFlags & 0x800) && (TransitSide != 0 || FMath::Abs(P.X) >= 140.f))
	{
		Anim = 0x326D;
	}
	ClimbSlideLeft = 0;
	if (Anim == 0x326D && Props)
	{
		// NM's barricade bounce is root motion made for NM's gap. The wall behind him is traced along the push and the gap made up
		// over the first 14 frames, so he meets whatever wall is there; none within reach -> the plain fall.
		constexpr float NMGap = 265.f, MaxExtra = 250.f, MinExtra = -60.f;
		constexpr int32 ImpactFrame = 14;
		float Best = NMGap + MaxExtra;
		for (const FNMFace& F : Props->GetFloorFaces())
		{
			if (FVector2D::DotProduct(F.N, N) > -0.5f)
			{
				continue;
			}
			const FVector2D E = F.B - F.A, W = F.A - Ground;
			const float Den = float(N.X * E.Y - N.Y * E.X);
			if (FMath::Abs(Den) < 1e-4f)
			{
				continue;
			}
			const float T = float(W.X * E.Y - W.Y * E.X) / Den, U = float(W.X * N.Y - W.Y * N.X) / Den;
			if (T > 0.f && T < Best && U >= 0.f && U <= 1.f)
			{
				Best = T;
			}
		}
		if (Best >= NMGap + MaxExtra)
		{
			Anim = 0x326C;
		}
		else
		{
			const float Extra = FMath::Max(MinExtra, Best - NMGap);
			ClimbVel = N * (Extra / float(ImpactFrame));
			ClimbTurn = 0.f;
			ClimbSlideLeft = ImpactFrame;
			UE_LOG(LogTemp, Log, TEXT("NMAPRONOFF %s: wall %.0f out from the apron line, %+.0f over NM's gap"), *GetDisplayName(), Best, Extra);
		}
	}
	PlayAnim(NMAnim(Anim), false, 2);
	LastAction = TEXT("knocked off the apron");
}

void ANMWrestler::StartApronGuard()
{
	ApronStep = 5;
	PlayAnim(NMAnim(0x2E64), false, 2);
	LastAction = TEXT("guard on the apron");
}

bool ANMWrestler::TryStepsDown(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// func_8013DA8C: at the end of the apron by the steps, on the side or its corner diagonal
	static const int32 Exact[2][3] = { { 0x800, 0x900, 0x100 }, { 0x400, 0x600, 0x200 } };
	const int32 Side = TransitSide & 3, Index = Side >> 1;
	const ANMRingSteps* S = Props ? Props->GetSteps(Index) : nullptr;
	const float Along = float(FVector2D::DotProduct(Ground, ANMRopes::AlongAxis(Side))) * ((Side & 1) ? -1.f : 1.f);
	const int32 D = DPadBits(Pad, CameraYawDeg) & 0xF00;
	if (!S || !S->IsIntact() || !S->IsAgainstRing() || Props->StepsInUse(Index) || Along <= NM::Ring().ApronAlongMax - 3.f || !MayGoToFloor()
		|| (D != Exact[Index][0] && D != Exact[Index][1] && D != Exact[Index][2]) || !NMAnim(0x2E33) || !NMAnim(0x2E34))
	{
		return false;
	}
	bTransitIn = false;
	SetState(ENMState::RingTransit);
	Location = ENMLocation::Floor;
	bTransitSteps = true;
	ObjStepsIndex = Index;
	TransitStep = 3;
	PlayAnim(NMAnim((Side & 1) ? 0x2E33 : 0x2E34), false, 2);
	LastAction = TEXT("down the steps");
	return true;
}

void ANMWrestler::StepApron(const FNMPadFrame& Pad, float CameraYawDeg)
{
	if (ApronBusy > 0)
	{
		--ApronBusy;
	}
	switch (ApronStep)
	{
	case 0:
		ApronCollide();
		DownTimer -= 1 + (MashTick(Pad) == 1 ? 1 : 0);
		if (DownTimer < 0)
		{
			if (AnalogDeflected(Pad))
			{
				DownTimer = 0;
				return;
			}
			PlayAnim(NMAnim(0x310F), false, 0);
			ApronStep = 1;
		}
		return;
	case 5:
		// state 9 (func_800E638C)
		ApronCollide();
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			ApronStep = 2;
			PlayAnim(NMAnim(0x2DE1), true, 2);
		}
		return;
	case 1:
	case 3:
	case 4:
		if (ApronStep != 3)
		{
			ApronCollide();
		}
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			ApplyPosture(P >= 0 && P != 4 ? P : 1, false);
		}
		return;
	default:
		break;
	}
	if (TryTargetSwitch(Pad))
	{
		return;
	}
	if (SideBodyApronIdle())
	{
		return;
	}
	if (RumbleApronIdle())
	{
		return;
	}
	if (TagWinnerClimbIn())
	{
		return;
	}
	if (TagOutOfPlace())
	{
		return;
	}
	if (TagApronInput(Pad, CameraYawDeg))
	{
		return;
	}
	if (Pad.WasPressed(ENMButton::CUp) && TryStepsDown(Pad, CameraYawDeg))
	{
		return;
	}
	if (Pad.WasPressed(ENMButton::CUp))
	{
		static const int32 InwardBits[4] = { 0x400, 0x200, 0x800, 0x100 }, OutBits[4] = { 0x800, 0x100, 0x400, 0x200 };
		const int32 D = DPadBits(Pad, CameraYawDeg);
		if (D & (InwardBits[TransitSide & 3] | OutBits[TransitSide & 3]))
		{
			const float Toward = (D & InwardBits[TransitSide & 3]) ? 1.f : -1.f;
			// Refused where he may not go.
			if (Toward > 0.f ? MayEnterRing() : MayGoToFloor())
			{
				bTransitIn = Toward > 0.f;
				if (bTransitIn)
				{
					Location = ENMLocation::Ring;
				}
				SetState(ENMState::RingTransit);
				TransitStep = 3;
				PlayAnim(NMAnim(bTransitIn ? ApronEntryAnim() : 0x2F60), false, 2);
				LastAction = bTransitIn ? TEXT("climbing in") : TEXT("down to the floor");
				return;
			}
		}
	}
	if (Pad.WasPressed(ENMButton::CDown) && PickDiveRow() && NMAnim(0x2F3D) && NMAnim(0x2F3E))
	{
		static const int32 DBD0[4] = { 0x200, 0x800, 0x100, 0x400 }, DBD8[4] = { 0x100, 0x400, 0x200, 0x800 };
		const int32 Side = TransitSide & 3;
		const float Al = float(FVector2D::DotProduct(Ground, ANMRopes::AlongAxis(Side)));
		const int32 Bits = DPadBits(Pad, CameraYawDeg);
		if (FMath::Abs(Al) >= NM::Ring().ApronAlongMax - 0.01f && (Bits & (Al < 0.f ? DBD0[Side] : DBD8[Side])))
		{
			const bool bMinus = Al < 0.f;
			const int32 C = bMinus ? (Side + 3) & 3 : Side;
			if (CornerFree(C))
			{
				StartApronClimb(C, bMinus, false);
				return;
			}
		}
	}
	if (TryApronDiveOut(Pad, CameraYawDeg) || TryApronDiveIn(Pad, CameraYawDeg))
	{
		return;
	}
	if (Pad.IsHeld(ENMButton::CDown) && NMAnim(0x2E3D) && NMAnim(0x2E3E) && NMAnim(0x2E43) && NMAnim(0x2E44) && NMAnim(0x2E48) && NMAnim(0x2E49))
	{
		SetState(ENMState::Run);
		RunStep = 20;
		RerunHandler();
		return;
	}
	if (Pad.IsHeld(ENMButton::R) && NMAnim(0x2E64))
	{
		StartApronGuard();
		return;
	}
	if (Pad.IsHeld(ENMButton::A) && Opponent && Opponent->Location == ENMLocation::Ring)
	{
		bApronGrab = true;
		SetState(ENMState::GrappleStart);
		LatchUpdates = 1;
		bGrappleVictimDummy = false;
		LastAction = TEXT("apron grab...");
		return;
	}
	if (Pad.IsHeld(ENMButton::B) && Opponent)
	{
		static const int32 TowardRingBits[4] = { 0x400, 0x200, 0x800, 0x100 }, OutwardBits[4] = { 0x800, 0x100, 0x400, 0x200 };
		const int32 D = DPadBits(Pad, CameraYawDeg);
		int32 S = 0;
		if (D & TowardRingBits[TransitSide & 3]) S = 0xDA;
		else if (D & OutwardBits[TransitSide & 3]) S = 0xDB;
		else if (Opponent->Location == ENMLocation::Ring) S = 0xDA;
		else if (Opponent->Location == ENMLocation::Floor || Opponent->Location == ENMLocation::Table) S = 0xDB;
		else if (Opponent->Location == ENMLocation::Apron)
		{
			const int32 A12 = NM::DegToAngle(90.f - Facing) - NM::DegToAngle(90.f - YawToOpponent());
			const int32 W = (A12 & 0xFFF) > 0x800 ? (A12 & 0xFFF) - 0x1000 : (A12 & 0xFFF);
			S = W < 1 ? 0xDD : 0xDC;
		}
		if (S)
		{
			if (const FNMMoveRow* Kick = FindMoveBySlot(S))
			{
				StartSlotStrike(*Kick);
				return;
			}
		}
	}
	if (Pad.IsHeld(ENMButton::L) && NMAnim(0x2E64))
	{
		StartApronGuard();
		return;
	}
	if (Pad.WasPressed(ENMButton::Taunt) && StartApronTaunt())
	{
		return;
	}
	// 3.0 per held axis, no class speed or diagonal scale.
	const FVector2D In = StickToWorld(Pad.Stick, CameraYawDeg);
	const FVector2D A = ANMRopes::AlongAxis(TransitSide);
	FVector2D V = FVector2D::ZeroVector;
	if (In.Size() >= Config->StickThreshold)
	{
		const FVector2D U = In.GetSafeNormal();
		V.X = FMath::Abs(U.X) > 0.38f ? FMath::Sign(U.X) * 3.f : 0.f;
		V.Y = FMath::Abs(U.Y) > 0.38f ? FMath::Sign(U.Y) * 3.f : 0.f;
	}
	const float AlongMove = FVector2D::DotProduct(V, A);
	const float Before = FVector2D::DotProduct(Ground, A);
	Ground += V;
	{
		auto DBit = [](const FVector2D& Dir) { return FMath::Abs(Dir.X) > 0.5f ? (Dir.X > 0.f ? 0x100 : 0x200) : (Dir.Y > 0.f ? 0x800 : 0x400); };
		const FVector2D N = ANMRopes::Outward(TransitSide);
		const float Out = float(FVector2D::DotProduct(Ground, N)) - NM::Ring().ApronLine, Al = float(FVector2D::DotProduct(Ground, A));
		int32 Bits = 0;
		if (FMath::Abs(Out) > 0.01f) Bits |= DBit(Out > 0.f ? N : -N);
		if (FMath::Abs(Al) > NM::Ring().ApronAlongMax + 0.01f) Bits |= DBit(Al > 0.f ? A : -A);
		CollideBits = Bits;
	}
	ApronCollide();
	const bool bAlong = FMath::Abs(AlongMove) > 0.1f;
	UAnimMontage* Want = NMAnim(bAlong ? 0x2E12 : 0x2DE1);
	if (Want && CurAnim != Want)
	{
		PlayAnim(Want, true, 2);
	}
	const float After = FVector2D::DotProduct(Ground, A);
	const bool bAtEnd = bAlong && FMath::Abs(After) >= NM::Ring().ApronAlongMax - 0.01f && FMath::Abs(After - Before) < 0.01f && FMath::Sign(AlongMove) == FMath::Sign(After);
	ApronPostPush = bAtEnd ? ApronPostPush + 1 : 0;
	if (ApronPostPush >= 9)
	{
		ApronPostPush = 0;
		PlayAnim(NMAnim(AlongMove < 0.f ? 0x2E13 : 0x2E14), false, 0);
		ApronStep = 3;
		LastAction = TEXT("around the post");
	}
}

void ANMWrestler::StartApronRecoil()
{
	const FVector2D P = PelvisWorld();
	TransitSide = ANMRopes::SideFacing(P);
	const FVector2D N = ANMRopes::Outward(TransitSide);
	PrevGround += (P - N * (FVector2D::DotProduct(P, N) - NM::Ring().ApronLine)) - Ground;
	Ground = P - N * (FVector2D::DotProduct(P, N) - NM::Ring().ApronLine);
	Facing = DirYaw(-N);
	RunVel = FVector2D::ZeroVector;
	if (State != ENMState::Apron)
	{
		SetState(ENMState::Apron);
	}
	PlayAnim(NMAnim(0x326B), false, 2);
	ApronStep = 4;
}

void ANMWrestler::StartApronRunStop()
{
	RunStep = 23;
	RunVel = FVector2D::ZeroVector;
	PlayAnim(NMAnim(bApronRunMinus ? 0x2E48 : 0x2E49), false, 0);
	LastAction = TEXT("apron run stop");
}

bool ANMWrestler::ApronRunMove(bool bCanStop)
{
	// On the apron: contacts only with another apron wrestler; a face met against the run stops it.
	Ground += RunVel;
	Vel288 = RunVel;
	if (ANMWrestler* const Body = RunContact(); Body && Body->Location == ENMLocation::Apron)
	{
		if (Body->IsRunFlag())
		{
			ReleaseHeld(0);
			Body->ReleaseHeld(0);
			Body->StartApronKnockOff(0x400);
			StartApronKnockOff(0x400);
			return true;
		}
		const bool bHittable = Body->State == ENMState::Apron && Body->ApronBusy == 0
			&& (Body->ApronStep == 0 || Body->ApronStep == 2 || Body->ApronStep == 5);
		if (bHittable)
		{
			Body->StartApronKnockOff(0x400);
			StartApronRecoil();
			LastAction = TEXT("ran into him on the apron");
			return true;
		}
		if (!bCanStop)
		{
			RunVel = FVector2D::ZeroVector;
			bApronRunStopAfterStart = true;
		}
	}
	const FVector2D A = ANMRopes::AlongAxis(TransitSide);
	const float Al = float(FVector2D::DotProduct(Ground, A));
	ApronCollide();
	if (bCanStop && FMath::Abs(Al) > NM::Ring().ApronAlongMax && FVector2D::DotProduct(RunVel.GetSafeNormal(), A * -FMath::Sign(Al)) < -0.0349f)
	{
		if (bCDownHeld && PickDiveRow() && NMAnim(0x2F3F) && NMAnim(0x2F40))
		{
			const bool bMinus = Al < 0.f;
			const int32 C = bMinus ? (TransitSide + 3) & 3 : (TransitSide & 3);
			if (CornerFree(C))
			{
				StartApronClimb(C, bMinus, true);
				return true;
			}
		}
		StartApronRunStop();
		return true;
	}
	return false;
}

void ANMWrestler::StepApronRun(const FNMPadFrame& Pad, float CameraYawDeg)
{
	const bool bStickActive = Pad.Stick.Size() >= Config->StickThreshold;
	const bool bDirPressed = (bStickActive && !bStickWasActive)
		|| (Pad.Pressed & (int32(ENMButton::DUp) | int32(ENMButton::DDown) | int32(ENMButton::DLeft) | int32(ENMButton::DRight)));
	bStickWasActive = bStickActive;
	switch (RunStep)
	{
	case 20:
	{
		static const int32 DBD0[4] = { 0x200, 0x800, 0x100, 0x400 }, DBD8[4] = { 0x100, 0x400, 0x200, 0x800 };
		const int32 Side = TransitSide & 3;
		const int32 Bits = DPadBits(Pad, CameraYawDeg) & 0xF00;
		int32 Along = 0;
		if (Bits)
		{
			Along = (Bits & DBD0[Side]) ? 1 : (Bits & DBD8[Side]) ? 2 : 0;
		}
		else
		{
			const int32 D = (NM::DegToAngle(90.f - DirYaw(-ANMRopes::Outward(Side))) - NM::DegToAngle(90.f - (Opponent ? YawToOpponent() : Facing))) & 0xFFF;
			Along = (D >= 0x800) ? 1 : 2;
		}
		bApronRunMinus = Along == 1;
		const int32 To = Along == 1 ? (Side + 3) & 3 : (Side + 1) & 3;
		const FVector2D Dir = ANMRopes::Outward(To);
		RunVel = Dir * 12.f;
		bool bRefused = Along == 0;
		if (!bRefused && Opponent && Opponent->Location == ENMLocation::Apron)
		{
			bRefused = FVector2D::Distance(PelvisWorld() + RunVel, Opponent->PelvisWorld()) < 66.f;
		}
		if (!bRefused && FMath::Abs(float(FVector2D::DotProduct(Ground + RunVel, ANMRopes::AlongAxis(Side)))) > NM::Ring().ApronAlongMax)
		{
			bRefused = true;
		}
		if (bRefused)
		{
			RunVel = FVector2D::ZeroVector;
			if (CurAnim != NMAnim(0x2E12) && CurAnim != NMAnim(0x2DE1))
			{
				PlayAnim(NMAnim(0x2DE1), true, 2);
			}
			SetState(ENMState::Apron, ENMSet::Next);
			ApronStep = 2;
			return;
		}
		RunTarget = DirYaw(Dir);
		bApronRunStopAfterStart = false;
		PlayAnim(NMAnim(bApronRunMinus ? 0x2E3D : 0x2E3E), false, 2);
		bStickWasActive = bStickActive;
		RunStep = 21;
		LastAction = TEXT("apron run");
		ApronRunMove(false);
		return;
	}
	case 21:
		if (AnimAtLastFrame())
		{
			Facing = PrevFacing = RunTarget;
			PlayAnim(NMAnim(bApronRunMinus ? 0x2E43 : 0x2E44), true, 0);
			Ground += RunVel;
			Vel288 = RunVel;
			ApronCollide();
			RunStep = 22;
			if (bApronRunStopAfterStart)
			{
				RunStep = 23;
			}
			return;
		}
		ApronRunMove(false);
		return;
	case 22:
		// The running ground strike never happens on the apron.
		if (CurAnim != NMAnim(bApronRunMinus ? 0x2E43 : 0x2E44))
		{
			PlayAnim(NMAnim(bApronRunMinus ? 0x2E43 : 0x2E44), true, 0);
		}
		if (ApronRunMove(true))
		{
			return;
		}
		if (TryApronRunDive(Pad))
		{
			return;
		}
		if (bDirPressed)
		{
			RunStep = 23;
		}
		return;
	default:
		if (CurAnim != NMAnim(bApronRunMinus ? 0x2E48 : 0x2E49))
		{
			PlayAnim(NMAnim(bApronRunMinus ? 0x2E48 : 0x2E49), false, 0);
		}
		RunVel = FVector2D::ZeroVector;
		ApronCollide();
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
}

void ANMWrestler::StartForcedRun()
{
	SetState(ENMState::Run);
	RunStep = 10;
	RerunHandler();
	RunVel = FVector2D::ZeroVector;
	bWhipped = false;
	bCornerRun = false;
	bNoInputRun = false;
	WalkDir = -1;
	LastAction = TEXT("off the ropes");
}

void ANMWrestler::LyingEllipse(const FVector2D& From, FVector2D& Centre, float& Radius) const
{
	FVector2D Axis;
	float C = 0.f;
	constexpr float A = 36.f;
	BodySpan(Centre, Axis, C);
	const FVector2D D = (From - Centre).GetSafeNormal();
	const float CosT = FVector2D::DotProduct(D, Axis), SinT = FVector2D::CrossProduct(Axis, D);
	Radius = A * C / FMath::Max(1.f, FMath::Sqrt(FMath::Square(C * SinT) + FMath::Square(A * CosT)));
}

bool ANMWrestler::TryRunGroundStrike(const FNMPadFrame& Pad)
{
	if (!Opponent || !Pad.IsHeld(ENMButton::B) || !SameArea() || !(Opponent->F80 & 8))
	{
		return false;
	}
	FVector2D Centre;
	float R;
	const FVector2D Me = PelvisWorld();
	Opponent->LyingEllipse(Me, Centre, R);
	if (FVector2D::Distance(Me, Centre) >= R + 130.f || FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, DirYaw(Centre - Me))) >= 45.f)
	{
		return false;
	}
	if (HeldObject)
	{
		return TryWeaponStrike(4, true);
	}
	const int32 P = Opponent->DownPosture;
	const FNMMoveRow* Row2 = FindMoveBySlot(P == 44 ? 0xD7 : P == 45 ? 0xD8 : ((P & 1) ? 0xD4 : 0xD3));
	UAnimMontage* Anim = Row2 ? Row2->AttackerMontage.Get() : nullptr;
	if (!Anim)
	{
		return false;
	}
	CurMove = *Row2;
	bHitDone = false;
	bGroundStrike = true;
	RunVel = FVector2D::ZeroVector;
	SetState(ENMState::Strike);
	PlayAnim(Anim, false, 3);
	int32 First = 0, Last = 0;
	if (NMNotifies::FindWindow(Anim, ENMWindow::Active, First, Last))
	{
		Opponent->DownTimer += Last;
	}
	LastAction = FString::Printf(TEXT("running ground strike: %s"), *CurMove.MoveName);
	return true;
}

