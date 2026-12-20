#include "FX/NMBloodSweat.h"
#include "FX/NMMatchFxData.h"

#include "Match/NMMatchGameMode.h"
#include "Arena/NMRingActor.h"
#include "Wrestler/NMWrestler.h"
#include "Animation/AnimMontage.h"
#include "AnimationRuntime.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMBloodSweat, Log, All);

namespace
{
	// Amounts: 0 none, 1..3 sweat, 4..6 blood, 7..9 both; light / medium / heavy.
	const UNMBloodSweatData& BloodData() { return UNMBloodSweatData::Get(); }

	const FVector SweatOffset(0.0, 0.539, 1.682);
	const FVector BloodOffset(0.0, -0.348, 1.521);

	// (pitch from straight up, yaw off the facing), degrees
	struct FAim { float Pitch, Yaw; };
	FAim AimOf(int32 I) { const TArray<FNMSprayAim>& L = BloodData().Aims; return L.IsValidIndex(I) ? FAim{ L[I].Pitch, L[I].Yaw } : FAim{ 75.f, 0.f }; }

	constexpr float StainImageSide = 0.64f;
	constexpr float StainDelay = 10.f;
	// The game frees an emitter's slot 99 updates after its last emission.
	int32 SweatTicks(int32 I) { const TArray<int32>& L = BloodData().SweatUpdates; return L.IsValidIndex(I) ? L[I] : 0; }
	int32 BloodTicks(int32 I) { const TArray<int32>& L = BloodData().BloodUpdates; return L.IsValidIndex(I) ? L[I] : 0; }
	constexpr int32 EmitterLinger = 99;
	const FName CameraParam(TEXT("CameraPosition"));
	const FName SizeParam(TEXT("SizeScale"));

	UNMBloodSweat* SystemOf(UWorld* World)
	{
		const ANMMatchGameMode* GM = World ? World->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
		return GM ? GM->GetBloodSweat() : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs GSprayCmd(TEXT("NMDefJamSpray"),
		TEXT("NMDefJamSpray <slot> <direction 0 right, 1 left, 2 down, 3 up, 4 forward> [amount 1..9]: a Def Jam blood / sweat spray on a wrestler. No amount = the table's, from his health."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UNMBloodSweat* BS = SystemOf(World);
			const ANMMatchGameMode* GM = World ? World->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
			if (!BS || !GM || Args.Num() < 2)
			{
				return;
			}
			ANMWrestler* W = GM->GetWrestler(FCString::Atoi(*Args[0]));
			const ENMSprayDirection Dir = ENMSprayDirection(FMath::Clamp(FCString::Atoi(*Args[1]), 0, 4));
			if (!W)
			{
				return;
			}
			if (Args.Num() > 2)
			{
				BS->SprayAmount(W, Dir, FMath::Clamp(FCString::Atoi(*Args[2]), 1, 9));
			}
			else
			{
				BS->Spray(W, W->GetOpponent(), Dir, -1);
			}
		}));
}

int32 UNMBloodSweat::TierFor(float Health, float Tank)
{
	// The tank test comes last, so it wins.
	int32 Tier = Health < 0.75f ? 1 : 0;
	if (Tank < 0.5f)
	{
		Tier = 2;
	}
	return Tier;
}

int32 UNMBloodSweat::AmountForTier(int32 Tier, int32 Damage, int32 BloodType)
{
	const TArray<FNMBloodTier>& A = BloodData().Amounts;
	const int32 T = FMath::Clamp(Tier, 0, 2), Dm = FMath::Clamp(Damage / 10, 0, 4), Ty = FMath::Clamp(BloodType, 0, 3);
	return A.IsValidIndex(T) && A[T].ByDamage.IsValidIndex(Dm) && A[T].ByDamage[Dm].ByBloodType.IsValidIndex(Ty) ? A[T].ByDamage[Dm].ByBloodType[Ty] : 0;
}

int32 UNMBloodSweat::AmountFor(float Health, float Tank, int32 Damage, int32 BloodType)
{
	return AmountForTier(TierFor(Health, Tank), Damage, BloodType);
}

int32 UNMBloodSweat::SweatOnly(int32 Amount)
{
	return Amount >= 7 ? Amount - 6 : Amount >= 4 ? Amount - 3 : Amount;
}

int32 UNMBloodSweat::SlotOf(const ANMWrestler* W) const
{
	for (int32 I = 0; I < Wrestlers.Num(); ++I)
	{
		if (Wrestlers[I] == W)
		{
			return I;
		}
	}
	return INDEX_NONE;
}

void UNMBloodSweat::SetDebugState(int32 Slot, int32 State)
{
	if (Slot >= 0 && Slot < 2)
	{
		DebugState[Slot] = FMath::Clamp(State, 0, 3);
	}
}

void UNMBloodSweat::Setup(UWorld* InWorld, const TArray<ANMWrestler*>& InWrestlers, const TArray<TObjectPtr<ANMRingActor>>& Rings)
{
	World = InWorld;
	Wrestlers.Reset();
	for (ANMWrestler* W : InWrestlers)
	{
		Wrestlers.Add(W);
	}
	bEveryone = FParse::Param(FCommandLine::Get(), TEXT("NMDefJamBlood"));
	bSprayOnBlows = !FParse::Param(FCommandLine::Get(), TEXT("NMDefJamNotifiesOnly"));
	Blows.Reset();
	bFrameLogged[0] = bFrameLogged[1] = false;
	bStainAlways = FParse::Param(FCommandLine::Get(), TEXT("NMDefJamStainAlways"));

	for (int32 I = 0; I < 3; ++I)
	{
		const FString S = FString::Printf(TEXT("NS_DJ_Sweat%d"), I + 1), B = FString::Printf(TEXT("NS_DJ_Blood%d"), I + 1);
		const FString T = FString::Printf(TEXT("T_DJ_BloodStain%d"), I + 1);
		SweatSystems[I] = LoadObject<UNiagaraSystem>(nullptr, *NMPaths::Object(NMPaths::FightForNYBloodSweat, *S), nullptr, LOAD_NoWarn);
		BloodSystems[I] = LoadObject<UNiagaraSystem>(nullptr, *NMPaths::Object(NMPaths::FightForNYBloodSweat, *B), nullptr, LOAD_NoWarn);
		StainTextures[I] = LoadObject<UTexture2D>(nullptr, *NMPaths::Object(NMPaths::FightForNYBloodSweat, *T), nullptr, LOAD_NoWarn);
		FNMSplatImage::FromTexture(StainTextures[I], StainImages[I]);
	}

	Splats = NewObject<UNMSplatSystem>(this);
	Splats->Setup(InWorld);

	bool bAnyone = bEveryone;
	for (const ANMWrestler* W : InWrestlers)
	{
		bAnyone |= W && W->HasDefJamBloodSweat();
	}

	for (ANMRingActor* Ring : Rings)
	{
		if (!Ring)
		{
			continue;
		}
		TInlineComponentArray<UStaticMeshComponent*> Parts(Ring);
		for (UStaticMeshComponent* Part : Parts)
		{
			if (Part && !Part->IsA<UInstancedStaticMeshComponent>())
			{
				Splats->Register(Part, bAnyone && Part->GetFName() == TEXT("Mat"));
			}
		}
	}
	if (InWorld)
	{
		for (TActorIterator<AActor> It(InWorld); It; ++It)
		{
			if (It->IsA<ANMRingActor>() || It->IsA<ANMWrestler>() || It->IsHidden())
			{
				continue;
			}
			TInlineComponentArray<UStaticMeshComponent*> Parts(*It);
			for (UStaticMeshComponent* Part : Parts)
			{
				if (Part && !Part->IsA<UInstancedStaticMeshComponent>() && Part->Mobility != EComponentMobility::Movable)
				{
					Splats->Register(Part, false);
				}
			}
		}
	}

	UE_LOG(LogNMBloodSweat, Log, TEXT("NMDJBLOOD setup: %s, sweat fx %d/3, blood fx %d/3, stains %d/3"),
		bEveryone ? TEXT("everyone takes part (-NMDefJamBlood)") : bAnyone ? TEXT("on for a wrestler") : TEXT("off for both wrestlers"),
		int32(SweatSystems[0] != nullptr) + int32(SweatSystems[1] != nullptr) + int32(SweatSystems[2] != nullptr),
		int32(BloodSystems[0] != nullptr) + int32(BloodSystems[1] != nullptr) + int32(BloodSystems[2] != nullptr),
		int32(StainImages[0].IsValid()) + int32(StainImages[1].IsValid()) + int32(StainImages[2].IsValid()));
}

bool UNMBloodSweat::TakesPart(const ANMWrestler* W) const
{
	return W && (bEveryone || W->HasDefJamBloodSweat() || GetDebugState(SlotOf(W)) > 0);
}

void UNMBloodSweat::OnNotify(ANMWrestler* Source, const FNMSprayNote& Note)
{
	if (!Source)
	{
		return;
	}
	ANMWrestler* Victim = Note.Target == ENMSprayTarget::Self ? Source : Source->GetOpponent();
	const ANMWrestler* Attacker = Note.Target == ENMSprayTarget::Self ? Source->GetOpponent() : Source;
	Spray(Victim, Attacker, Note.Direction, Note.Damage);
}

void UNMBloodSweat::OnBlow(ANMWrestler* Victim, const ANMWrestler* Attacker, float RecordDamage, bool bFromHit)
{
	if (!bSprayOnBlows || !TakesPart(Victim))
	{
		return;
	}
	for (const FBlow& B : Blows)
	{
		if (B.Victim == Victim && !B.bAimed)
		{
			return;
		}
	}
	FBlow& B = Blows.AddDefaulted_GetRef();
	B.Victim = Victim;
	B.Attacker = Attacker;
	B.Damage = FMath::RoundToInt(RecordDamage * DamageScale);
	B.bFromHit = bFromHit;
}

ENMSprayDirection UNMBloodSweat::DirectionFor(float HeadHeight, const FVector& Long, const FVector& Short)
{
	if (HeadHeight < 45.f)
	{
		return ENMSprayDirection::Down;
	}
	if (FMath::Abs(Long.Y) > 7.5f && FMath::Abs(Long.Y) > FMath::Abs(Long.Z))
	{
		return Long.Y > 0.f ? ENMSprayDirection::Right : ENMSprayDirection::Left;
	}
	if (Short.X < -10.f)
	{
		return ENMSprayDirection::Down;
	}
	return ENMSprayDirection::Forward;
}

void UNMBloodSweat::StepBlows()
{
	for (int32 I = 0; I < Blows.Num(); ++I)
	{
		FBlow& B = Blows[I];
		ANMWrestler* V = B.Victim.Get();
		if (!V || B.Wait-- > 0)
		{
			if (!V)
			{
				Blows.RemoveAt(I--);
			}
			continue;
		}
		if (!B.bAimed)
		{
			B.bAimed = true;
			const ANMWrestler* A = B.Attacker.Get();
			if (NMNotifies::HasSprays(V->GetCurAnim(), ENMSprayTarget::Self) || (A && A != V && NMNotifies::HasSprays(A->GetCurAnim(), ENMSprayTarget::Opponent)))
			{
				UE_LOG(LogNMBloodSweat, Log, TEXT("NMDJBLOOD %s: a blow on %s, which carries its own sprays: none added"), *V->GetDisplayName(), *GetNameSafe(V->GetCurAnim()));
				Blows.RemoveAt(I--);
				continue;
			}
			const int32 F = V->GetShownFrame();
			const float T = float(F) / NM::FrameRate;
			FVector At = FVector::ZeroVector, Early = FVector::ZeroVector, Before = FVector::ZeroVector, After = FVector::ZeroVector;
			const bool bHead = V->BoneLocalAt(TEXT("head"), T, At) && V->BoneLocalAt(TEXT("head"), T - 0.1f, Early)
				&& V->BoneLocalAt(TEXT("head"), T - 0.05f, Before) && V->BoneLocalAt(TEXT("head"), T + 0.05f, After);
			const FVector Long = After - Early, Short = After - Before;
			B.Direction = bHead ? DirectionFor(float(At.Z), Long, Short) : ENMSprayDirection::Forward;
			B.More = B.bFromHit && V->IsInHitReaction() ? 1 : 0;
			const int32 Who = SlotOf(V);
			FVector Hand;
			if (Who >= 0 && Who < 2 && !bFrameLogged[Who] && V->BoneLocal(TEXT("hand.R"), F, Hand))
			{
				bFrameLogged[Who] = true;
				UE_LOG(LogNMBloodSweat, Log, TEXT("NMDJBLOOD %s: frame check on %s frame %d: his right hand is %.0f cm to his right, %.0f ahead, %.0f up"),
					*V->GetDisplayName(), *GetNameSafe(V->GetCurAnim()), F, Hand.Y, Hand.X, Hand.Z);
			}
			static const TCHAR* const Names[5] = { TEXT("right"), TEXT("left"), TEXT("down"), TEXT("up"), TEXT("forward") };
			UE_LOG(LogNMBloodSweat, Log, TEXT("NMDJBLOOD %s: a blow of %d on %s frame %d: head %.0f cm up, travel %.0f ahead, %.0f to his right, %.0f up (%.0f ahead in the short window) -> %s%s"),
				*V->GetDisplayName(), B.Damage, *GetNameSafe(V->GetCurAnim()), F, At.Z, Long.X, Long.Y, Long.Z, Short.X, Names[int32(B.Direction)],
				B.More ? TEXT(", twice") : TEXT(""));
		}
		Spray(V, B.Attacker.Get(), B.Direction, B.Damage);
		if (B.More-- > 0)
		{
			B.Wait = 0;
			continue;
		}
		Blows.RemoveAt(I--);
	}
}

bool UNMBloodSweat::Spray(ANMWrestler* Victim, const ANMWrestler* Attacker, ENMSprayDirection Direction, int32 Damage)
{
	if (!TakesPart(Victim))
	{
		return false;
	}
	// Condition is the health and MaxHealth, which hits wear down, is the tank; full is ConditionMax.
	const float Full = FMath::Max(1.f, Victim->GetFullHealth());
	const float Health = Victim->GetCondition() / Full;
	const float Tank = Victim->GetMaxHealth() / Full;
	if (Damage < 0)
	{
		Damage = Attacker ? FMath::RoundToInt(Attacker->GetCurMoveDamage() * DamageScale) : 0;
	}
	// Not the game's rule: blood only sprays from a wrestler who is bleeding; one who is not sweats instead.
	const bool bBleeding = Victim->IsBleeding();
	const int32 Forced = GetDebugState(SlotOf(Victim));
	const int32 Tier = Forced > 0 ? Forced - 1 : FMath::Max(TierFor(Health, Tank), bBleeding ? 1 : 0);
	const int32 TableAmount = AmountForTier(Tier, Damage, Victim->GetDefJamBloodType());
	const int32 Amount = bBleeding ? TableAmount : SweatOnly(TableAmount);
	UE_LOG(LogNMBloodSweat, Log, TEXT("NMDJBLOOD %s: health %.2f tank %.2f %s -> tier %d%s, damage %d type %d -> amount %d%s, direction %d"),
		*Victim->GetDisplayName(), Health, Tank, bBleeding ? TEXT("bleeding") : TEXT("not bleeding"), Tier, Forced > 0 ? TEXT(" (debug menu)") : TEXT(""),
		Damage, Victim->GetDefJamBloodType(), Amount, Amount != TableAmount ? *FString::Printf(TEXT(" (the table's %d, as sweat)"), TableAmount) : TEXT(""), int32(Direction));
	return Amount > 0 && SprayAmount(Victim, Direction, Amount);
}

void UNMBloodSweat::TakeMade(TArray<FNMSprayMade>& Out)
{
	Out = MoveTemp(Made);
	Made.Reset();
}

void UNMBloodSweat::ReplaySpray(const FNMSprayMade& M, float TimeScale)
{
	if (Wrestlers.IsValidIndex(M.Who) && Wrestlers[M.Who])
	{
		SprayAmount(Wrestlers[M.Who], M.Direction, M.Amount, TimeScale, true);
	}
}

bool UNMBloodSweat::SprayAmount(ANMWrestler* Victim, ENMSprayDirection Direction, int32 Amount, float TimeScale, bool bReplay)
{
	if (!Victim || Amount <= 0 || Amount > 9)
	{
		return false;
	}
	FSlot* Slot = nullptr;
	for (FSlot& S : Slots)
	{
		if (!S.bUsed)
		{
			Slot = &S;
			break;
		}
	}
	if (!Slot)
	{
		UE_LOG(LogNMBloodSweat, Log, TEXT("NMDJBLOOD %s: no spray, all 8 slots are busy"), *Victim->GetDisplayName());
		return false;
	}

	*Slot = FSlot();
	Slot->bUsed = true;
	Slot->Who = Victim;
	Slot->Direction = Direction;
	Slot->Sweat = Amount <= 3 ? Amount : Amount >= 7 ? Amount - 6 : 0;
	Slot->Blood = Amount >= 7 ? Amount - 6 : Amount >= 4 ? Amount - 3 : 0;

	FTransform Head;
	const bool bHead = HeadTransform(Victim, Head);
	const FAnchor& Anchor = AnchorOf(Victim);
	const FRotator Aim = SprayRotation(Victim, Direction);
	const FVector Camera = CameraPosition();
	auto SpawnFx = [&](UNiagaraSystem* System, const FVector& Local, float Size) -> UNiagaraComponent*
	{
		if (!System || !bHead || !World)
		{
			return nullptr;
		}
		UNiagaraComponent* Fx = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, Head.TransformPositionNoScale(Local), Aim, FVector::OneVector, true, false,
			ENCPoolMethod::None, true);
		if (Fx)
		{
			Fx->SetVariableVec3(CameraParam, Camera);
			Fx->SetVariableFloat(SizeParam, Size);
			if (TimeScale > 0.f && TimeScale != 1.f)
			{
				Fx->SetCustomTimeDilation(TimeScale);
			}
			Fx->Activate(true);
		}
		return Fx;
	};
	int32 Ticks = 0;
	if (Slot->Sweat)
	{
		Slot->SweatFx = SpawnFx(SweatSystems[Slot->Sweat - 1], Anchor.SweatLocal, SweatSize);
		Ticks = FMath::Max(Ticks, SweatTicks(Slot->Sweat - 1));
	}
	Slot->HeldFor = (FMath::Max(Ticks, Slot->Blood ? BloodTicks(Slot->Blood - 1) : 0) + EmitterLinger + 1) / 2;
	if (TimeScale > 0.f && TimeScale < 1.f)
	{
		Slot->HeldFor = FMath::CeilToInt(float(Slot->HeldFor) / TimeScale);
	}
	if (Slot->Blood)
	{
		Slot->BloodFx = SpawnFx(BloodSystems[Slot->Blood - 1], Anchor.BloodLocal, 1.f);
		if (!bReplay && (bStainAlways || (FMath::Rand() & 3) == 0))
		{
			Slot->StainTimer = StainDelay;
		}
	}
	if (!bWarnedNoFx && ((Slot->Sweat && !SweatSystems[Slot->Sweat - 1]) || (Slot->Blood && !BloodSystems[Slot->Blood - 1])))
	{
		bWarnedNoFx = true;
		UE_LOG(LogNMBloodSweat, Warning, TEXT("NMDJBLOOD the Niagara systems /Game/DefJam/FightForNY/FX/BloodSweat/NS_DJ_* are not built (UnrealEditor-Cmd PRJAKI.uproject -run=NMNiagara -mode=build): no particles, the stains still land"));
	}
	UE_LOG(LogNMBloodSweat, Log, TEXT("NMDJBLOOD %s on %s: sweat %d blood %d, direction %d, stain %s"), bReplay ? TEXT("replayed spray") : TEXT("spray"),
		*Victim->GetDisplayName(), Slot->Sweat, Slot->Blood, int32(Direction), Slot->StainTimer >= 0.f ? TEXT("armed") : TEXT("no"));
	if (!bReplay)
	{
		FNMSprayMade& M = Made.AddDefaulted_GetRef();
		M.Who = SlotOf(Victim);
		M.Direction = Direction;
		M.Amount = Amount;
	}
	return true;
}

void UNMBloodSweat::Step()
{
	StepBlows();
	for (FSlot& Slot : Slots)
	{
		if (!Slot.bUsed)
		{
			continue;
		}
		++Slot.Age;
		if (Slot.StainTimer > 0.f)
		{
			Slot.StainTimer -= 2.f;
			if (Slot.StainTimer <= 0.f)
			{
				Slot.StainTimer = -1.f;
				DropStain(Slot);
			}
		}
		const bool bSweatDone = !Slot.SweatFx.IsValid() || Slot.SweatFx->IsComplete();
		const bool bBloodDone = !Slot.BloodFx.IsValid() || Slot.BloodFx->IsComplete();
		if (bSweatDone && bBloodDone && Slot.StainTimer < 0.f && Slot.Age >= Slot.HeldFor)
		{
			Slot = FSlot();
		}
	}
}

void UNMBloodSweat::UpdatePresentation()
{
	for (FSlot& Slot : Slots)
	{
		if (Slot.bUsed)
		{
			PlaceSlot(Slot);
		}
	}
	if (Splats)
	{
		Splats->UpdatePresentation();
	}
}

void UNMBloodSweat::Reset()
{
	Blows.Reset();
	Made.Reset();
	for (FSlot& Slot : Slots)
	{
		if (Slot.SweatFx.IsValid())
		{
			Slot.SweatFx->DestroyComponent();
		}
		if (Slot.BloodFx.IsValid())
		{
			Slot.BloodFx->DestroyComponent();
		}
		Slot = FSlot();
	}
	if (Splats)
	{
		Splats->ClearAll();
	}
}

const UNMBloodSweat::FAnchor& UNMBloodSweat::AnchorOf(const ANMWrestler* W)
{
	FAnchor& A = Anchors.FindOrAdd(W);
	if (A.bValid)
	{
		return A;
	}
	A.bValid = true;
	const USkeletalMeshComponent* Mesh = W ? W->GetBodyMesh() : nullptr;
	const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (!Asset)
	{
		return A;
	}
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	const int32 Bone = Ref.FindBoneIndex(TEXT("head"));
	if (Bone == INDEX_NONE)
	{
		return A;
	}
	A.HeadBone = TEXT("head");
	const FTransform RefHead = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bone);
	const FTransform MeshRel = Mesh->GetRelativeTransform();
	// This rig is bound facing away from the way its animations stand it, so the facing is read off the reference pose's shoulders;
	// without them a half turn is assumed.
	FVector Ahead = -MeshRel.InverseTransformVectorNoScale(FVector::ForwardVector);
	FVector Left = -MeshRel.InverseTransformVectorNoScale(-FVector::RightVector);
	const FVector Up = FVector::UpVector;
	auto Find = [&Ref](const TCHAR* Name)
	{
		const int32 Index = Ref.FindBoneIndex(Name);
		return Index != INDEX_NONE ? Index : Ref.FindBoneIndex(FName(*FString(Name).Replace(TEXT("."), TEXT("_"))));
	};
	const int32 ArmL = Find(TEXT("upper_arm.L")), ArmR = Find(TEXT("upper_arm.R"));
	if (ArmL != INDEX_NONE && ArmR != INDEX_NONE)
	{
		FVector Across = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, ArmL).GetLocation() - FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, ArmR).GetLocation();
		Across.Z = 0.0;
		if (Across.Normalize())
		{
			Left = Across;
			Ahead = FVector::CrossProduct(Up, Left);
		}
	}
	UE_LOG(LogNMBloodSweat, Log, TEXT("NMDJBLOOD %s: reference pose faces (%.2f, %.2f) in the mesh%s, head joint at (%.1f, %.1f, %.1f)"), *W->GetDisplayName(), Ahead.X, Ahead.Y,
		ArmL != INDEX_NONE && ArmR != INDEX_NONE ? TEXT("") : TEXT(" (assumed: no shoulder bones)"), RefHead.GetLocation().X, RefHead.GetLocation().Y, RefHead.GetLocation().Z);
	auto ToHead = [&](const FVector& O)
	{
		const FVector Component = (Left * O.X + Up * O.Y + Ahead * O.Z) * UnitCm;
		return RefHead.InverseTransformVectorNoScale(Component);
	};
	A.SweatLocal = ToHead(SweatOffset);
	A.BloodLocal = ToHead(BloodOffset);
	return A;
}

bool UNMBloodSweat::HeadTransform(const ANMWrestler* W, FTransform& Out) const
{
	const USkeletalMeshComponent* Mesh = W ? W->GetBodyMesh() : nullptr;
	if (!Mesh)
	{
		return false;
	}
	const int32 Bone = Mesh->GetBoneIndex(TEXT("head"));
	if (Bone == INDEX_NONE)
	{
		Out = FTransform(W->GetActorRotation(), W->GetActorLocation() + FVector(0.0, 0.0, 160.0));
		return true;
	}
	Out = Mesh->GetBoneTransform(Bone);
	Out.SetScale3D(FVector::OneVector);
	return true;
}

FRotator UNMBloodSweat::SprayRotation(const ANMWrestler* W, ENMSprayDirection Direction) const
{
	// Yaw is positive toward his left; the actor's +X is the drawn facing and +Y his right.
	const FAim Aim = AimOf(FMath::Clamp(int32(Direction), 0, 4));
	const FVector Ahead = W->GetActorForwardVector();
	const FVector Left = -W->GetActorRightVector();
	float SinYaw, CosYaw, SinPitch, CosPitch;
	FMath::SinCos(&SinYaw, &CosYaw, FMath::DegreesToRadians(Aim.Yaw));
	FMath::SinCos(&SinPitch, &CosPitch, FMath::DegreesToRadians(Aim.Pitch));
	const FVector Flat = Ahead * CosYaw + Left * SinYaw;
	const FVector Dir = FVector::UpVector * CosPitch + Flat * SinPitch;
	const FVector ZHint = FVector::UpVector * SinPitch - Flat * CosPitch;
	return FRotationMatrix::MakeFromXZ(Dir, ZHint).Rotator();
}

void UNMBloodSweat::PlaceSlot(FSlot& Slot)
{
	const ANMWrestler* W = Slot.Who.Get();
	FTransform Head;
	if (!W || !HeadTransform(W, Head))
	{
		return;
	}
	const FAnchor& Anchor = AnchorOf(W);
	const FRotator Aim = SprayRotation(W, Slot.Direction);
	const FVector Camera = CameraPosition();
	if (UNiagaraComponent* Fx = Slot.SweatFx.Get())
	{
		Fx->SetWorldLocationAndRotation(Head.TransformPositionNoScale(Anchor.SweatLocal), Aim);
		Fx->SetVariableVec3(CameraParam, Camera);
		Fx->SetVariableFloat(SizeParam, SweatSize);
	}
	if (UNiagaraComponent* Fx = Slot.BloodFx.Get())
	{
		Fx->SetWorldLocationAndRotation(Head.TransformPositionNoScale(Anchor.BloodLocal), Aim);
		Fx->SetVariableVec3(CameraParam, Camera);
	}
}

FVector UNMBloodSweat::CameraPosition() const
{
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (PC && PC->PlayerCameraManager)
	{
		return PC->PlayerCameraManager->GetCameraLocation();
	}
	return FVector(0.0, 0.0, 1000000.0);
}

void UNMBloodSweat::DropStain(const FSlot& Slot)
{
	const ANMWrestler* W = Slot.Who.Get();
	FTransform Head;
	if (!W || !Splats || Slot.Blood < 1 || Slot.Blood > 3 || !HeadTransform(W, Head))
	{
		return;
	}
	const FNMSplatImage& Image = StainImages[Slot.Blood - 1];
	if (!Image.IsValid())
	{
		return;
	}
	FNMSplatStamp Stamp;
	if (!Splats->FindSurfaceBelow(Head.GetLocation(), 600.f, Stamp.Location, Stamp.Normal))
	{
		UE_LOG(LogNMBloodSweat, Log, TEXT("NMDJBLOOD stain: nothing under %s's head"), *W->GetDisplayName());
		return;
	}
	const TArray<FNMStainKind>& Kinds = BloodData().Stains;
	if (!Kinds.IsValidIndex(Slot.Blood - 1))
	{
		return;
	}
	const FNMStainKind& K = Kinds[Slot.Blood - 1];
	const struct { float Size, SizeVar, Turn, TurnVar, Alpha, AlphaVar; } Def = { K.Size, K.SizeVariation, K.Turn, K.TurnVariation, K.Alpha, K.AlphaVariation };
	Stamp.Image = &Image;
	Stamp.Size = (Def.Size - Def.Size * Def.SizeVar * FMath::FRand()) * StainImageSide * UnitCm;
	Stamp.Rotation = Def.Turn - Def.Turn * Def.TurnVar * FMath::FRand();
	const int32 Alpha = FMath::Min(255, FMath::RoundToInt(Def.Alpha * 128.f));
	const int32 AlphaRange = FMath::Clamp(FMath::RoundToInt(Alpha * Def.AlphaVar), 0, 255);
	const int32 A = Alpha - (AlphaRange > 0 ? FMath::Rand() % AlphaRange : 0);
	Stamp.Opacity = float((A + 1) / 2) / 128.f;
	const int32 Changed = Splats->Stamp(Stamp);
	UE_LOG(LogNMBloodSweat, Log, TEXT("NMDJBLOOD stain %d under %s at (%.0f, %.0f, %.0f): %.0f cm, turned %.0f, opacity %.2f, %d texels"), Slot.Blood,
		*W->GetDisplayName(), Stamp.Location.X, Stamp.Location.Y, Stamp.Location.Z, Stamp.Size, Stamp.Rotation, Stamp.Opacity, Changed);
}
