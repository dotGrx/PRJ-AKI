// WCW/nWo Revenge's entrances in UNMEntrance (Docs/PRJAKI_Entrances.md), at Revenge's 20 updates a second.

#include "Entrance/NMEntrance.h"
#include "Entrance/NMEntranceAsset.h"
#include "Entrance/NMRevengeStage.h"

#include "Animation/AnimMontage.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Core/NMPaths.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "Match/NMMatchGameMode.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Wrestler/NMCharacterLight.h"
#include "Wrestler/NMWrestler.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMRevengeEntrance, Log, All);

namespace
{
	float RvFrames(const UAnimMontage* Anim)
	{
		return Anim ? FMath::Max(1.f, FMath::RoundToFloat(Anim->GetPlayLength() * 30.f) + 1.f) : 1.f;
	}

	/** func_800B5E18 */
	int32 RvAngle(int32 Dx, int32 Dz)
	{
		if (Dx == 0 && Dz == 0)
		{
			return -1;
		}
		if (Dx == 0)
		{
			return Dz < 1 ? 0x800 : 0;
		}
		if (Dz == 0)
		{
			return Dx < 0 ? 0xC00 : 0x400;
		}
		int32 V = int32(FMath::Atan(double(Dz) / double(Dx)) * -4096.0 / (2.0 * UE_DOUBLE_PI));
		V += Dx >= 0 ? 0x400 : -0x400;
		return V & 0xFFF;
	}

	/** func_800C2704 */
	int32 RvTurn(int32 Facing, int32 Target, int32 Step)
	{
		int32 A = Facing;
		if (A != Target)
		{
			if (((A - Target) & 0x800) == 0)
			{
				A -= Step;
				A = ((A - Target) & 0x800) != 0 ? Target : A;
			}
			else
			{
				A += Step;
				A = ((A - Target) & 0x800) == 0 ? Target : A;
			}
		}
		return A & 0xFFF;
	}

	/** func_800BC50C */
	int32 RingEndNode(int32 RingEnd)
	{
		static const int32 Node[20] = { 20, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 26, 23, 24, 25, 30, 27, 28, 29 };
		return RingEnd >= 12 && RingEnd < 32 ? Node[RingEnd - 12] : 20;
	}

	/** func_800BB994 */
	bool RunInRing(int32 Approach, int32 RingEnd)
	{
		const int32 Group = Approach / 4;
		const auto In = [RingEnd](std::initializer_list<int32> L) { for (int32 V : L) { if (V == RingEnd) { return true; } } return false; };
		return Group == 0 ? In({ 16, 20, 24, 25, 28, 29 }) : Group == 1 ? In({ 17, 21, 26, 27, 30, 31 }) : In({ 16, 20, 25, 27, 29, 31 });
	}

	constexpr int32 RvWalkSpeed = 4, RvRunSpeed = 12;
	constexpr int32 RvFollowEase = 64;
	constexpr float RvMat = 90.f;
}

void ANMEntranceEvents::RevengeLeadIn() { if (Entrance.IsValid()) { Entrance->EventRevengeLeadIn(); } }
void ANMEntranceEvents::RevengeLights() { if (Entrance.IsValid()) { Entrance->EventRevengeLights(); } }
void ANMEntranceEvents::RevengeFollow(ENMRevengeFollow Target, int32 Height, int32 Weight, int32 Step, int32 Ease) { if (Entrance.IsValid()) { Entrance->EventRevengeFollow(Target, Height, Weight, Step, Ease); } }
void ANMEntranceEvents::RevengeStage() { if (Entrance.IsValid()) { Entrance->EventRevengeStage(); } }
void ANMEntranceEvents::RevengeWalk() { if (Entrance.IsValid()) { Entrance->EventRevengeWalk(); } }
void ANMEntranceEvents::RevengeHold(int32 Progress, int32 Resume) { if (Entrance.IsValid()) { Entrance->EventRevengeHold(Progress, Resume); } }
void ANMEntranceEvents::RevengeProgress(int32 Progress, int32 Resume) { if (Entrance.IsValid()) { Entrance->EventRevengeProgress(Progress, Resume); } }
void ANMEntranceEvents::RevengePose(int32 HoldAt, int32 Resume) { if (Entrance.IsValid()) { Entrance->EventRevengePose(HoldAt, Resume); } }

int32 UNMEntrance::RvPick(uint32& Mask, int32 N)
{
	// func_800BBEB8
	if ((Mask & ((1u << N) - 1u)) == (1u << N) - 1u)
	{
		Mask = 0;
	}
	int32 R = FMath::RandRange(0, N - 1);
	while (Mask & (1u << R))
	{
		R = FMath::RandRange(0, N - 1);
	}
	Mask |= 1u << R;
	return R;
}

void UNMEntrance::EventRevengeLeadIn()
{
	const int32 R = RvPick(RvShotMask, 6);
	RvRequest(0, R + 1);
	UE_LOG(LogNMRevengeEntrance, Log, TEXT("NMENT RV lead-in %d at update %d"), R + 1, Updates);
}

void UNMEntrance::EventRevengeLights()
{
	const int32 Script = RvPick(RvLightMask, 5);
	StartRevengeStageFx();
	RvFx.StartPart(Script);
	UE_LOG(LogNMRevengeEntrance, Log, TEXT("NMENT RV light script %d at update %d"), Script, Updates);
}

void UNMEntrance::EventRevengeFollow(ENMRevengeFollow Target, int32 Height, int32 Weight, int32 Step, int32 Ease)
{
	RvTargetFrom = RvFollow != ENMRevengeFollow::Off ? RvTarget : FVector::ZeroVector;
	RvFollow = Target;
	RvHeight = float(Height);
	RvWeight = FMath::Clamp(Weight, 0, 256);
	RvWeightStep = Step;
	RvEase = RvEaseLeft = RvFollow != ENMRevengeFollow::Off && !RvTargetFrom.IsZero() ? Ease : 0;
	if (RvEase == 0)
	{
		RvTarget = RvFollowPoint();
	}
}

FTransform UNMEntrance::RvFrame() const
{
	return bRvWalk || !RvStage ? RingPlace : RvStage->GetActorTransform();
}

FTransform UNMEntrance::RvWalkerPlace(const FRvWalker& W) const
{
	// drawn at -x; drawn (x, y, z) is UE's (X, Z, Y)
	const FTransform Local(FRotator(0.f, 90.f + float(W.Facing) * 360.f / 4096.f, 0.f), FVector(-W.X, W.Z, W.Y));
	return Local * RvFrame();
}

int32 UNMEntrance::RvProgress() const
{
	int32 P = 15;
	bool bAny = false;
	for (const FRvWalker& W : RvWalkers)
	{
		if (!W.bStander)
		{
			P = FMath::Min(P, W.Progress);
			bAny = true;
		}
	}
	return bAny ? P : 15;
}

UAnimMontage* UNMEntrance::RevengeClip(int32 Body, ERvAnim Anim, float& OutRate) const
{
	OutRate = 1.f;
	if (!Entrants.IsValidIndex(Body))
	{
		return nullptr;
	}
	const FEntrant& E = Entrants[Body];
	const UNMEntranceAsset* Own = E.Entrance ? E.Entrance : E.RvOwn;
	UAnimMontage* Shared = nullptr;
	if (RvWalks)
	{
		switch (Anim)
		{
		case ERvAnim::Stand: Shared = RvWalks->Stand; break;
		case ERvAnim::Walk: Shared = RvWalks->Walk; break;
		case ERvAnim::Run: Shared = RvWalks->Run; break;
		case ERvAnim::Climb: Shared = RvWalks->Climb; break;
		case ERvAnim::SlideIn: Shared = RvWalks->SlideIn; break;
		case ERvAnim::Ropes: Shared = RvWalks->Ropes; break;
		default: break;
		}
	}
	if (Shared)
	{
		const TObjectPtr<UAnimMontage>* Swap = Own ? Own->AnimSwaps.Find(Shared) : nullptr;
		return Swap && *Swap ? Swap->Get() : Shared;
	}
	UAnimMontage* Pose = Own ? (Anim == ERvAnim::StagePose ? Own->StagePose.Get() : Own->RingPose.Get()) : nullptr;
	if (Pose)
	{
		return Pose;
	}
	if (Wrestlers.IsValidIndex(Body))
	{
		UAnimMontage* Walk = nullptr, * Idle = nullptr, * CornerPose = nullptr, * Taunt = nullptr;
		float Speed = 0.f;
		int32 Tron = 0, Theme = 0;
		bool bVPW2 = false;
		Wrestlers[Body]->GetEntranceData(Walk, Idle, CornerPose, Taunt, Speed, Tron, Theme, bVPW2);
		UAnimMontage* GamePose = Anim == ERvAnim::StagePose && !E.bVPW2 ? Wrestlers[Body]->GetSlotMontage(0xE0) : CornerPose;
		return GamePose ? GamePose : Taunt ? Taunt : E.Taunt;
	}
	return E.Taunt;
}

void UNMEntrance::RvPlay(FRvWalker& W, ERvAnim Anim, int32 Blend)
{
	if (W.Anim == Anim || !Entrants.IsValidIndex(W.Body))
	{
		return;
	}
	W.Anim = Anim;
	float Rate = 1.f;
	UAnimMontage* Clip = RevengeClip(W.Body, Anim, Rate);
	FEntrant& E = Entrants[W.Body];
	const bool bLoop = Anim == ERvAnim::Stand || Anim == ERvAnim::Walk || Anim == ERvAnim::Run;
	if (Clip)
	{
		EntrantAnims.AddUnique(Clip);
		Play(E, Clip, bLoop, Blend);
		if (W.bCarry)
		{
			Wrestlers[W.Body]->CarryEntrancePose(W.Carry);
			W.bCarry = false;
			RefreshEntrancePose(W.Body);   // he moved after the mesh posed: pose him now, no one-frame pop
		}
		E.Rate = Rate;
		E.bSounds = Anim == ERvAnim::StagePose || Anim == ERvAnim::RingPose;
	}
	UE_CLOG(!Clip, LogNMRevengeEntrance, Error, TEXT("NMENT RV no clip for %s's anim %d (DA_RV_Walks, his entrance)"), *Wrestlers[W.Body]->GetDisplayName(), int32(Anim));
	if (bLog)
	{
		UE_LOG(LogNMRevengeEntrance, Log, TEXT("NMENT RV %s plays %s (%d) at update %d, progress %d"), *Wrestlers[W.Body]->GetDisplayName(), *GetNameSafe(Clip), int32(Anim), Updates, W.Progress);
	}
}

bool UNMEntrance::RvAnimEnded(const FRvWalker& W) const
{
	if (!Entrants.IsValidIndex(W.Body))
	{
		return true;
	}
	const FEntrant& E = Entrants[W.Body];
	return !E.Anim || (!E.bLoop && E.Frame >= RvFrames(E.Anim) - 1.f);
}

void UNMEntrance::RvPlaceFromBody(FRvWalker& W)
{
	if (!Wrestlers.IsValidIndex(W.Body))
	{
		return;
	}
	ANMWrestler* Body = Wrestlers[W.Body];
	const FTransform Before = Body->GetActorTransform();
	const FVector Local = RvFrame().InverseTransformPosition(Body->GetEntrancePelvis());
	W.X = -Local.X;
	W.Z = Local.Y;
	W.Y = bRvWalk && FMath::Abs(W.X) < 300.f && FMath::Abs(W.Z) < 300.f ? RvMat : 0.f;
	W.From = W.To = RvWalkerPlace(W);
	Body->SetActorTransform(W.To);
	W.Carry = Before;
	W.bCarry = true;
}

int32 UNMEntrance::RvPathStep(FRvWalker& W)
{
	// func_800C2704: one update of a walker on his path. Returns how far he went
	if (!RvWalks || W.Path < 0)
	{
		return 0;
	}
	const TArray<FNMRevengePath>& Paths = bRvWalk ? RvWalks->RingPaths : RvWalks->StagePaths;
	const int32 Index = bRvWalk ? W.Path : (RvStage && RvStage->Stage ? RvStage->Stage->WalkLayout : 0) * 4 + W.Path;
	if (!Paths.IsValidIndex(Index) || Paths[Index].Points.Num() == 0)
	{
		return 0;
	}
	const TArray<FNMRevengePathPoint>& Pts = Paths[Index].Points;
	const int32 Speed = W.Anim == ERvAnim::Run ? RvRunSpeed : RvWalkSpeed;
	if (W.Point == 0)
	{
		W.X = float(Pts[0].X);
		W.Y = 0.f;
		W.Z = float(Pts[0].Z);
		W.Facing = Pts[0].Facing & 0xF00;
		W.Point = 1;
		if (Pts.IsValidIndex(1))
		{
			const int32 Dir = RvAngle(int32(float(Pts[1].X) - W.X), int32(float(Pts[1].Z) - W.Z));
			W.Facing = Dir >= 0 ? Dir : W.Facing;
		}
		return 0;
	}
	if (!Pts.IsValidIndex(W.Point))
	{
		return 0;
	}
	const FNMRevengePathPoint& Pt = Pts[W.Point];
	const int32 Fp = Pt.Code * 4;
	if (W.Progress < Fp && W.Progress >= Fp - 3)
	{
		return 0;
	}
	const int32 Dx = int32(float(Pt.X) - W.X), Dz = int32(float(Pt.Z) - W.Z);
	const int32 Dir = RvAngle(Dx, Dz);
	int32 Moved = 0, Heading = W.Facing;
	bool bArrived = false;
	if (Dir < 0)
	{
		bArrived = true;
	}
	else
	{
		W.Facing = RvTurn(W.Facing, Dir, 0x40);
		Moved = int32(FMath::Sqrt(float(Dx * Dx + Dz * Dz)));
		bArrived = Moved < Speed;
		Moved = FMath::Min(Moved, Speed);
		const int32 Sum = Dir + W.Facing;
		Heading = (Sum + (Sum < 0 ? 1 : 0)) / 2;   // rounded toward zero, as the game
	}
	const float H = FMath::DegreesToRadians(float(Heading) * 360.f / 4096.f);
	W.X += float(Moved) * FMath::Sin(H);
	W.Z += float(Moved) * FMath::Cos(H);
	if (bArrived)
	{
		if (Pt.bTurnFirst)
		{
			if (W.Anim == ERvAnim::Run)
			{
				RvPlay(W, ERvAnim::Walk);
			}
			const int32 Target = Pt.Facing & 0xF00;
			W.Facing = RvTurn(W.Facing, Target, 0x80);
			bArrived = W.Facing == Target;
		}
		if (bArrived)
		{
			if (W.Progress >= Fp)
			{
				++W.Point;
			}
			else if (W.Progress < Fp - 3)
			{
				W.Progress = Fp - 3;
			}
		}
	}
	return Moved;
}

void UNMEntrance::RvJump(FRvWalker& W, int32 N)
{
	// func_800C2370: on to the point after the first one whose code x 4 reaches n, facing the one after it
	if (!RvWalks || !RvWalks->RingPaths.IsValidIndex(W.Path))
	{
		return;
	}
	const TArray<FNMRevengePathPoint>& Pts = RvWalks->RingPaths[W.Path].Points;
	int32 K = 0;
	while (Pts.IsValidIndex(K) && Pts[K].Code * 4 < (N & 0xFC))
	{
		++K;
	}
	if (!Pts.IsValidIndex(K + 1))
	{
		return;
	}
	W.X = float(Pts[K + 1].X);
	W.Z = float(Pts[K + 1].Z);
	W.Point = K + 2;
	if (Pts.IsValidIndex(K + 2))
	{
		const int32 Dir = RvAngle(Pts[K + 2].X - Pts[K + 1].X, Pts[K + 2].Z - Pts[K + 1].Z);
		W.Facing = Dir >= 0 ? Dir : W.Facing;
	}
	W.From = RvWalkerPlace(W);
}

void UNMEntrance::EventRevengeStage()
{
	// func_800BBEB8, even states: the stage walk
	bRvWalk = false;
	RvWalkers.Reset();
	RvHoldProgress = RvPoseHoldAt = -1;
	bRvPosing = false;
	bRvPyroFired = false;
	RvAfterPose = 0;
	const int32 With = RevengeCompanionOf(Who);
	const bool bTag = With >= 0 && Entrants[With].SecondOf < 0;
	const int32 Bodies[2] = { Who, With };
	for (int32 K = 0; K < 2; ++K)
	{
		if (Bodies[K] < 0)
		{
			continue;
		}
		FRvWalker& W = RvWalkers.AddDefaulted_GetRef();
		W.Body = Bodies[K];
		W.Path = With < 0 ? 0 : K == 0 ? 1 : bTag ? 2 : 3;
		W.bManager = K == 1 && !bTag;
		Entrants[W.Body].bShown = true;
		Wrestlers[W.Body]->SetActorHiddenInGame(false);
		RvPlay(W, ERvAnim::Walk, 0);
		RvPathStep(W);
		W.Y = RvGround(W);
		W.From = W.To = RvWalkerPlace(W);
		Wrestlers[W.Body]->SetActorTransform(W.To);
	}
	UE_LOG(LogNMRevengeEntrance, Log, TEXT("NMENT RV stage: %d walking, layout %d"), RvWalkers.Num(), RvStage && RvStage->Stage ? RvStage->Stage->WalkLayout : -1);
}

int32 UNMEntrance::RevengeCompanionOf(int32 Body) const
{
	if (!Entrants.IsValidIndex(Body))
	{
		return -1;
	}
	if (GM && GM->MatchRules.IsTag() && (Body & 1) == 0 && Entrants.IsValidIndex(Body + 1) && Entrants[Body + 1].SecondOf < 0)
	{
		return Body + 1;
	}
	return Entrants[Body].Second;
}

void UNMEntrance::EventRevengeWalk()
{
	// func_800BBEB8 + func_800BBAC8, odd states: the walk to the ring
	bRvWalk = true;
	RvWalkers.Reset();
	RvHoldProgress = RvPoseHoldAt = -1;
	bRvPosing = false;
	RvDirectorCut = -1;
	bRvRingShot = bRvPartnerShot = false;
	StopRevengeStageFx();
	NMCharacterLight::Reset(GM);
	const bool bTagMatch = GM && GM->MatchRules.IsTag();
	const int32 With = RevengeCompanionOf(Who);
	const bool bTag = With >= 0 && Entrants[With].SecondOf < 0;
	RvSide = bTagMatch ? ((Who & 2) ? 1 : 0) : (Who & 1);
	const UNMEntranceAsset* Lead = Entrants[Who].Entrance;
	const bool bRun = Lead && Lead->bRuns;
	const auto RingEndBits = [this](int32 Body) -> int32
	{
		const UNMEntranceAsset* A = Entrants.IsValidIndex(Body) ? Entrants[Body].Entrance : nullptr;
		return !A ? 0 : A->RingEnd == ENMRevengeRingEnd::CornerFacingOut ? 0x200 : A->RingEnd == ENMRevengeRingEnd::CornerFacingIn ? 0x400 : 0;
	};
	const int32 Offset = bRun ? 8 : RvSide == 0 ? 4 : 0;
	const int32 Bodies[2] = { Who, With };
	for (int32 K = 0; K < 2; ++K)
	{
		if (Bodies[K] < 0)
		{
			continue;
		}
		FRvWalker& W = RvWalkers.AddDefaulted_GetRef();
		W.Body = Bodies[K];
		W.bManager = K == 1 && !bTag;
		W.Path = (With < 0 ? 0 : K == 0 ? 1 : bTag ? 2 : 3) + Offset;
		const int32 Mine = RingEndBits(W.Body), Other = RingEndBits(Bodies[1 - K]);
		if (!bTag)
		{
			W.RingEnd = (Mine == 0x200 ? 16 : Mine == 0x400 ? 20 : 12) + RvSide;
		}
		else if (Mine == 0 && Other == 0)
		{
			W.RingEnd = K == 0 ? 14 : 15;
		}
		else if (Mine != 0 && Other != 0)
		{
			const bool bOut = RingEndBits(Who) == 0x200;
			W.RingEnd = K == 0 ? (bOut ? 19 : 23) : (bOut ? 18 : 22);
		}
		else
		{
			W.RingEnd = (Mine == 0x200 ? 16 : Mine == 0x400 ? 20 : 12) + RvSide;
		}
		W.bRunInRing = RunInRing(W.Path, W.RingEnd);
		Entrants[W.Body].bShown = true;
		Wrestlers[W.Body]->SetActorHiddenInGame(false);
		RvPlay(W, bRun ? ERvAnim::Run : ERvAnim::Walk, 0);
		RvPathStep(W);
		W.From = W.To = RvWalkerPlace(W);
		Wrestlers[W.Body]->SetActorTransform(W.To);
	}
	PlaceRevengeStanders();
	UE_LOG(LogNMRevengeEntrance, Log, TEXT("NMENT RV walk: side %d, paths %d / %d, ring ends %d / %d, %s"), RvSide, RvWalkers[0].Path,
		RvWalkers.IsValidIndex(1) ? RvWalkers[1].Path : -1, RvWalkers[0].RingEnd, RvWalkers.IsValidIndex(1) ? RvWalkers[1].RingEnd : -1, bRun ? TEXT("running") : TEXT("walking"));
}

void UNMEntrance::PlaceRevengeStanders()
{
	if (!RvWalks)
	{
		return;
	}
	const bool bManagers = Entrants.ContainsByPredicate([](const FEntrant& E) { return E.SecondOf >= 0; });
	for (int32 I = 0; I < Entrants.Num() && I < Who; ++I)
	{
		if (Entrants[I].SecondOf >= 0)
		{
			continue;
		}
		const int32 Code = Entrants.Num() > 4 || (GM && GM->GetRumble()) ? FMath::Min(I + 6, 9) : bManagers ? I : I + 2;
		const int32 Spots[2] = { Code, Entrants[I].Second >= 0 ? 10 : -1 };
		const int32 Bodies[2] = { I, Entrants[I].Second };
		for (int32 K = 0; K < 2; ++K)
		{
			if (Bodies[K] < 0 || !RvWalks->StandSpots.IsValidIndex(Spots[K]))
			{
				continue;
			}
			const FNMRevengeStandSpot& S = RvWalks->StandSpots[Spots[K]];
			FRvWalker& W = RvWalkers.AddDefaulted_GetRef();
			W.Body = Bodies[K];
			W.bStander = true;
			W.Progress = 15;
			W.X = float(S.X);
			W.Z = float(S.Z);
			W.Y = FMath::Abs(W.X) < 300.f && FMath::Abs(W.Z) < 300.f ? RvMat : 0.f;
			W.Facing = S.Facing & 0xFFF;
			Entrants[W.Body].bShown = true;
			Wrestlers[W.Body]->SetActorHiddenInGame(false);
			RvPlay(W, ERvAnim::Stand, 0);
			W.From = W.To = RvWalkerPlace(W);
			Wrestlers[W.Body]->SetActorTransform(W.To);
		}
	}
}

void UNMEntrance::StepRevengeWalkScript(int32 I)
{
	// func_800C3BF8
	FRvWalker& W = RvWalkers[I];
	if (W.bStander)
	{
		return;
	}
	if (!bRvWalk)
	{
		if (!bRvPosing)
		{
			RvPathStep(W);
			RvPlay(W, (W.Progress >= 1 && W.Progress < 4) || (W.Progress >= 5) ? ERvAnim::Stand : ERvAnim::Walk);
		}
		return;
	}
	const bool bRunPath = W.Path >= 8 && W.Path < 12;
	switch (W.Progress)
	{
	case 1:
	case 5:
		RvPlay(W, ERvAnim::Stand);
		break;
	case 0:
	case 2: case 3: case 4:
	case 6: case 7: case 8:
		RvPlay(W, bRunPath ? ERvAnim::Run : ERvAnim::Walk);
		RvPathStep(W);
		break;
	case 9:
		if (W.bManager || (W.Path & 3) == 3)
		{
			RvPlay(W, ERvAnim::Stand);
			W.Progress = 15;
		}
		else if (bRunPath)
		{
			RvPlay(W, ERvAnim::SlideIn);
			W.Progress += 2;
		}
		else
		{
			RvPlay(W, ERvAnim::Climb);
			W.Progress += 1;
		}
		break;
	case 10:
		if (RvAnimEnded(W))
		{
			RvPlaceFromBody(W);
			RvPlay(W, ERvAnim::Ropes);
			W.Progress += 1;
		}
		break;
	case 11:
		if (RvAnimEnded(W))
		{
			RvPlaceFromBody(W);
			W.Path = W.RingEnd;
			W.Point = 1;
			RvPlay(W, W.bRunInRing ? ERvAnim::Run : ERvAnim::Walk);
			W.Progress += 1;
		}
		break;
	case 12:
		RvPathStep(W);
		break;
	case 13:
		if (I == 1)
		{
			if (RvWalkers[0].Progress < 15)
			{
				RvPlay(W, ERvAnim::Stand);
				break;
			}
		}
		else if (RvCurveRunning())
		{
			RvPlay(W, ERvAnim::Stand);
			break;
		}
		RvPlay(W, ERvAnim::RingPose);
		W.Progress += 1;
		break;
	case 14:
		if (RvAnimEnded(W))
		{
			RvPlaceFromBody(W);
			RvPlay(W, ERvAnim::Stand);
			W.Progress += 1;
		}
		break;
	default:
		break;
	}
}

void UNMEntrance::StepRevengeWalkers()
{
	for (FRvWalker& W : RvWalkers)
	{
		W.From = W.To;
	}
	if (bRvWalk)
	{
		StepRevengeDirector();   // the director first, so a curve asked now isn't running yet
	}
	for (int32 I = 0; I < RvWalkers.Num(); ++I)
	{
		StepRevengeWalkScript(I);
	}
	StepRevengePoses();
	for (FRvWalker& W : RvWalkers)
	{
		if (!bRvWalk)
		{
			W.Y = RvGround(W);
		}
		W.To = RvWalkerPlace(W);
	}
	if (bLog && Updates % 10 == 0 && RvWalkers.Num() > 0)
	{
		const FRvWalker& W = RvWalkers[0];
		UE_LOG(LogNMRevengeEntrance, Log, TEXT("NMENT RV u%d %s walker 0 at %.1f %.1f %.1f facing %d point %d progress %d anim %d frame %.0f"), Updates, bRvWalk ? TEXT("walk") : TEXT("stage"),
			W.X, W.Y, W.Z, W.Facing, W.Point, W.Progress, int32(W.Anim), Entrants.IsValidIndex(W.Body) ? Entrants[W.Body].Frame : -1.f);
	}
}

void UNMEntrance::PresentRevengeWalkers(float Alpha)
{
	static const bool bLogFeet = FParse::Param(FCommandLine::Get(), TEXT("NMEntFeet"));
	for (const FRvWalker& W : RvWalkers)
	{
		if (Wrestlers.IsValidIndex(W.Body))
		{
			FTransform T;
			T.Blend(W.From, W.To, Alpha);
			Wrestlers[W.Body]->SetActorTransform(T);
			if (bLogFeet)
			{
				LogRevengeFeet(W);
			}
		}
	}
}

float UNMEntrance::RvGround(const FRvWalker& W) const
{
	static const bool bNoGround = FParse::Param(FCommandLine::Get(), TEXT("NMRvNoGround"));   // -NMRvNoGround
	return bNoGround && !bRvWalk ? 0.f : RvFloorUnder(W);
}

float UNMEntrance::RvFloorUnder(const FRvWalker& W) const
{
	// he stands on the set's surface: Revenge's walker y is 0 on a tilted set
	if (bRvWalk || !RvStage || !RvStage->Stage)
	{
		return W.Y;
	}
	const FTransform Frame = RvFrame();
	const FVector At = Frame.TransformPosition(FVector(-W.X, W.Z, 0.f));
	const FVector Up = Frame.GetRotation().GetUpVector();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(NMRevengeGround), true);
	float Best = -1.e9f;
	for (const TWeakObjectPtr<AActor>& A : SetActors)
	{
		if (!A.IsValid())
		{
			continue;
		}
		TInlineComponentArray<UStaticMeshComponent*> Pieces(A.Get());
		for (UStaticMeshComponent* Piece : Pieces)
		{
			FHitResult Hit;
			if (Piece && Piece->LineTraceComponent(Hit, At + Up * 80.f, At - Up * 80.f, Query))
			{
				Best = FMath::Max(Best, float(Frame.InverseTransformPosition(Hit.ImpactPoint).Z));
			}
		}
	}
	if (Best > -1.e8f)
	{
		return Best;
	}
	const UNMRevengeStageData* D = RvStage->Stage;
	const double Dx = -W.X - D->Offset.X, Dz = W.Z - D->Offset.Z;
	const double Det = D->RowX.X * D->RowZ.Z - D->RowZ.X * D->RowX.Z;
	if (FMath::Abs(Det) < 1.e-9)
	{
		return 0.f;
	}
	const double Rx = (Dx * D->RowZ.Z - D->RowZ.X * Dz) / Det, Rz = (D->RowX.X * Dz - Dx * D->RowX.Z) / Det;
	return float(Rx * D->RowX.Y + Rz * D->RowZ.Y + D->Offset.Y);
}

void UNMEntrance::LogRevengeFeet(const FRvWalker& W) const
{
	// -NMEntFeet
	const USkeletalMeshComponent* Mesh = Wrestlers[W.Body]->FindComponentByClass<USkeletalMeshComponent>();
	if (!Mesh || !Entrants.IsValidIndex(W.Body))
	{
		return;
	}
	const FTransform Frame = RvFrame();
	float Low = 1.e9f;
	FVector LowAt = FVector::ZeroVector;
	static const FName Feet[4] = { TEXT("foot.L"), TEXT("foot.R"), TEXT("foot_L"), TEXT("foot_R") };
	for (const FName& Name : Feet)
	{
		if (Mesh->GetBoneIndex(Name) == INDEX_NONE)
		{
			continue;
		}
		const FVector J = Frame.InverseTransformPosition(Mesh->GetBoneLocation(Name));
		if (J.Z < Low)
		{
			Low = float(J.Z);
			LowAt = J;
		}
	}
	float Floor = 0.f;
	if (bRvWalk)
	{
		Floor = FMath::Abs(LowAt.X) <= 280.f && FMath::Abs(LowAt.Y) <= 280.f ? RvMat : 0.f;
	}
	else
	{
		FRvWalker At = W;
		At.X = -float(LowAt.X);
		At.Z = float(LowAt.Y);
		Floor = RvFloorUnder(At);
	}
	UE_LOG(LogNMRevengeEntrance, Log, TEXT("NMENTFOOT %s u%d %s progress %d anim %s foot %.1f floor %.1f above %.1f at %.0f %.0f"), *Wrestlers[W.Body]->GetDisplayName(), Updates,
		bRvWalk ? TEXT("walk") : TEXT("stage"), W.Progress, *GetNameSafe(Entrants[W.Body].Anim), Low, Floor, Low - Floor, LowAt.X, LowAt.Y);
}

void UNMEntrance::StepRevengeDirector()
{
	// func_800BC50C
	if (RvWalkers.Num() == 0)
	{
		return;
	}
	FRvWalker& Lead = RvWalkers[0];
	if ((Lead.Progress == 1 || Lead.Progress == 5) && !(Lead.Path >= 8 && Lead.Path < 12))
	{
		const int32 To = Lead.Progress + 3;
		for (FRvWalker& Wk : RvWalkers)
		{
			if (!Wk.bStander && Wk.Progress <= To && Wk.Progress < 9)
			{
				Wk.Progress = To;
				if (!(Wk.Path >= 8 && Wk.Path < 12))
				{
					RvJump(Wk, To);
				}
			}
		}
	}
	const int32 P = RvProgress();
	const FRvWalker& L = RvWalkers[0];
	if (P < 11)
	{
		const int32 Z = int32(L.Z);
		const int32 Cut = Z >= 600 ? (RvSide == 0 ? 12 : 11) : Z >= 300 ? (RvSide == 0 ? 16 : 17) : (RvSide == 0 ? 13 : 14);
		RvRequest(Cut, Cut);
	}
	else if (P < 12)
	{
		RvRequest(RvSide == 0 ? 18 : 19, RvSide == 0 ? 18 : 19);
	}
	else if (P < 13)
	{
		RvRequest(15, 15);
	}
	else if (!bRvRingShot)
	{
		bRvRingShot = true;
		RvRequest(0, RingEndNode(L.RingEnd));
		EventRevengeFollow(ENMRevengeFollow::Walker, 140, 256, 0, RvFollowEase);
	}
	if (RvWalkers.IsValidIndex(1) && !RvWalkers[1].bStander && !RvWalkers[1].bManager && RvWalkers[1].Progress >= 14 && !bRvPartnerShot)
	{
		bRvPartnerShot = true;
		const int32 A = RingEndNode(L.RingEnd), B = RingEndNode(RvWalkers[1].RingEnd);
		if (A != B)
		{
			RvRequest(A, B);
			EventRevengeFollow(ENMRevengeFollow::Partner, 140, 256, 0, RvFollowEase);
		}
		else
		{
			EventRevengeFollow(ENMRevengeFollow::Between, 140, 256, 0, RvFollowEase);
		}
	}
}

bool UNMEntrance::RvCurveRunning() const
{
	return ShotSeq.Active() && ShotSeq.Length > 1 && ShotSeq.Time < double(ShotSeq.Length - 1);
}

void UNMEntrance::RvRequest(int32 From, int32 To)
{
	// func_800B807C
	if (From == To)
	{
		if (RvCamNode == To && !RvCurveRunning())
		{
			return;
		}
		if (RvCurveRunning())
		{
			return;
		}
		PendingShot = *FString::Printf(TEXT("Rv_%d"), To);
	}
	else
	{
		if (RvCurveRunning())
		{
			return;
		}
		PendingShot = *FString::Printf(TEXT("Rv_%d_%d"), From, To);
	}
	RvCamNode = To;
}

FVector UNMEntrance::RvFollowPoint() const
{
	// func_800BB6E8
	const auto At = [this](int32 K) -> FVector
	{
		return RvWalkers.IsValidIndex(K) ? RvWalkerPlace(RvWalkers[K]).GetLocation() + RvFrame().GetRotation().RotateVector(FVector(0.f, 0.f, RvHeight)) : FVector::ZeroVector;
	};
	const bool bTwo = RvWalkers.IsValidIndex(1) && !RvWalkers[1].bStander;
	switch (RvFollow)
	{
	case ENMRevengeFollow::Walker: return At(0);
	case ENMRevengeFollow::Partner: return bTwo ? At(1) : At(0);
	case ENMRevengeFollow::Between: return bTwo ? (At(0) + At(1)) * 0.5f : At(0);
	default: return FVector::ZeroVector;
	}
}

void UNMEntrance::StepRevengeAim()
{
	// func_800B83D0
	if (!Camera)
	{
		return;
	}
	const FVector Eye = Camera->GetActorLocation();
	const FVector Own = Camera->GetActorForwardVector();
	FQuat Rot = Camera->GetActorQuat();
	if (RvFollow != ENMRevengeFollow::Off && RvWalkers.Num() > 0)
	{
		const FVector Want = RvFollowPoint();
		if (RvEaseLeft > 0 && RvEase > 0)
		{
			--RvEaseLeft;
			RvTarget = FMath::Lerp(RvTargetFrom, Want, 1.f - float(RvEaseLeft) / float(RvEase));
		}
		else
		{
			RvTarget = Want;
		}
		const FRotator Exact = (RvTarget - Eye).Rotation();
		if (!bRvAngles)
		{
			RvPitch = Exact.Pitch;
			RvYaw = Exact.Yaw;
			bRvAngles = true;
		}
		RvYaw = Exact.Yaw + FMath::Clamp(FMath::FindDeltaAngleDegrees(Exact.Yaw, RvYaw), -1.f, 1.f);
		RvPitch = Exact.Pitch + FMath::Clamp(FMath::FindDeltaAngleDegrees(Exact.Pitch, RvPitch), -1.f, 1.f);
		const FVector Follow = FRotator(RvPitch, RvYaw, 0.f).Vector();
		const FVector Look = FMath::Lerp(Own * 500.f, Follow * 500.f, float(RvWeight) / 256.f);
		Rot = FRotationMatrix::MakeFromXZ(Look, Camera->GetActorUpVector()).ToQuat();
		RvWeight = FMath::Min(256, RvWeight + RvWeightStep);
	}
	PrevCamRot = bShotCut ? Rot : CamRot;
	CamRot = Rot;
	bShotCut = false;
}

void UNMEntrance::EventRevengeHold(int32 Progress, int32 Resume)
{
	RvHoldProgress = Progress;
	RvHoldResume = Resume;
}

void UNMEntrance::EventRevengeProgress(int32 Progress, int32 Resume)
{
	for (FRvWalker& W : RvWalkers)
	{
		if (!W.bStander)
		{
			W.Progress = Progress;
		}
	}
	if (MotionSeq.Active())
	{
		MotionSeq.Time = FMath::Max(MotionSeq.Time, double(Resume) - 1.0);
	}
}

int32 UNMEntrance::RevengeStyleOf(int32 Body) const
{
	const UNMEntranceAsset* A = Entrants.IsValidIndex(Body) ? Entrants[Body].Entrance : nullptr;
	return A ? int32(A->Pyro) : 0;
}

void UNMEntrance::EventRevengePose(int32 HoldAt, int32 Resume)
{
	// func_800BD130's poses: the leader's trigger frame fires the style
	bRvPosing = true;
	RvPoseHoldAt = HoldAt;
	RvPoseResume = Resume;
	RvPoseUpdates = 0;
	bRvPyroFired = false;
	RvLeader = -1;
	for (int32 K = 0; K < RvWalkers.Num(); ++K)
	{
		const FRvWalker& W = RvWalkers[K];
		if (W.bStander || W.bManager)
		{
			continue;
		}
		if (RvLeader < 0)
		{
			RvLeader = K;
			continue;
		}
		const int32 Lb = RvWalkers[RvLeader].Body;
		const bool bLeadRandom = RevengeStyleOf(Lb) == int32(ENMRevengePyro::Random), bMineRandom = RevengeStyleOf(W.Body) == int32(ENMRevengePyro::Random);
		const int32 LeadFrame = Entrants[Lb].Entrance ? Entrants[Lb].Entrance->PyroFrame : 10, MyFrame = Entrants[W.Body].Entrance ? Entrants[W.Body].Entrance->PyroFrame : 10;
		if ((bLeadRandom && !bMineRandom) || (bLeadRandom == bMineRandom && MyFrame < LeadFrame))
		{
			RvLeader = K;
		}
	}
	RvLeaderFrameBefore = RvLeader >= 0 && Entrants.IsValidIndex(RvWalkers[RvLeader].Body) ? Entrants[RvWalkers[RvLeader].Body].Frame : 0.f;
	for (FRvWalker& W : RvWalkers)
	{
		if (!W.bStander)
		{
			RvPlay(W, ERvAnim::StagePose);
		}
	}
}

void UNMEntrance::StepRevengePoses()
{
	if (bRvWalk || !bRvPosing)
	{
		if (!bRvWalk && RvAfterPose > 0)
		{
			if (++RvAfterPose == 2)
			{
				for (FRvWalker& W : RvWalkers)
				{
					W.Progress = 4;
				}
				if (MotionSeq.Active())
				{
					MotionSeq.Time = FMath::Max(MotionSeq.Time, double(RvPoseResume) - 1.0);
				}
				RvAfterPose = 0;
			}
		}
		return;
	}
	if (!bRvPyroFired && RvWalkers.IsValidIndex(RvLeader))
	{
		const FRvWalker& L = RvWalkers[RvLeader];
		const float Frame = RvPoseUpdates == 0 ? RvLeaderFrameBefore : Entrants[L.Body].Frame - 1.f;
		const int32 Trigger = Entrants[L.Body].Entrance ? Entrants[L.Body].Entrance->PyroFrame : 10;
		if (Frame >= float(Trigger))
		{
			bRvPyroFired = true;
			int32 Style = RevengeStyleOf(L.Body);
			if (Style == int32(ENMRevengePyro::Random))
			{
				// func_800BB5A4: rand % 100: 0-9 style 1, 10-14 3, 15-24 4, 25-29 5, 30-39 6, 40-49 7, 50-59 8, 60-99 nothing (never 2)
				const int32 R = FMath::RandRange(0, 99);
				Style = R < 10 ? 1 : R < 15 ? 3 : R < 25 ? 4 : R < 30 ? 5 : R < 40 ? 6 : R < 50 ? 7 : R < 60 ? 8 : 0;
			}
			Style = Style == int32(ENMRevengePyro::None) ? 0 : Style;
			if (Style > 0)
			{
				RvFx.Fire(Style);
			}
			UE_LOG(LogNMRevengeEntrance, Log, TEXT("NMENT RV style %d at update %d (frame %.0f, trigger %d)"), Style, Updates, Frame, Trigger);
		}
	}
	++RvPoseUpdates;
	bool bAllDone = true;
	for (const FRvWalker& W : RvWalkers)
	{
		bAllDone &= W.bStander || W.Anim != ERvAnim::StagePose || RvAnimEnded(W);
	}
	if (bAllDone)
	{
		bRvPosing = false;
		for (FRvWalker& W : RvWalkers)
		{
			if (!W.bStander)
			{
				W.Progress = 3;
				W.Anim = ERvAnim::None;
				RvPlay(W, ERvAnim::Stand);
			}
		}
		RvAfterPose = 1;
		UE_LOG(LogNMRevengeEntrance, Log, TEXT("NMENT RV poses ended at update %d"), Updates);
	}
}

bool UNMEntrance::StepRevengeSkip(bool bStart, bool bB, bool bA)
{
	if (RvSkipLeft == 0 && (bStart || bB || bA))
	{
		RvSkipButton = bStart ? 2 : bB ? 1 : 0;
		RvSkipLeft = 16;
		EventFade(FLinearColor::Black, FadeLength > 0 ? FMath::Lerp(FadeFrom, FadeTo, FMath::Clamp(float(FadeUpdates) / FadeLength, 0.f, 1.f)) : 0.f, 1.f, 16);
	}
	if (RvSkipLeft > 0 && --RvSkipLeft == 0)
	{
		if (RvSkipButton == 2)
		{
			Finish();
			return true;
		}
		int32 Next = StepIndex + 1;
		if (RvSkipButton == 1 && Part == ENMEntrancePartKind::Stage && Steps.IsValidIndex(Next) && Steps[Next].Source->Kind == ENMEntrancePartKind::Ramp && Steps[Next].Who == Steps[StepIndex].Who)
		{
			++Next;
		}
		BeginStep(Next);
		return true;
	}
	return false;
}

void UNMEntrance::StartRevengeStageFx()
{
	if (!RvStage || !RvStage->Stage)
	{
		UE_LOG(LogNMRevengeEntrance, Error, TEXT("NMENT RV no stage in this map (ANMRevengeStage with its DA_RV_Stage_*: PRJAKI_ONLY=revengestages)"));
		return;
	}
	RvFx.Load(RvStage->Stage);
	RvQuads.Reset();
	bRvStageFx = true;
	RvScreenCounter = 0;
	if (RvStage->Stage->Screens.Num() > 0 && !RvCapture && Camera)
	{
		for (int32 I = 0; I < 3; ++I)
		{
			RvLive.Add(UKismetRenderingLibrary::CreateRenderTarget2D(GM, 480, 240, RTF_RGBA8));
		}
		RvCapture = NewObject<USceneCaptureComponent2D>(Camera);
		RvCapture->bCaptureEveryFrame = false;
		RvCapture->bCaptureOnMovement = false;
		RvCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		RvCapture->FOVAngle = FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(33.f * 0.5f)) * (4.f / 3.f)));
		RvCapture->SetUsingAbsoluteLocation(true);
		RvCapture->SetUsingAbsoluteRotation(true);
		RvCapture->RegisterComponent();
	}
}

void UNMEntrance::StopRevengeStageFx()
{
	bRvStageFx = false;
	for (UNiagaraComponent* C : RvSprites)
	{
		if (C)
		{
			C->SetVisibility(false);
		}
	}
	for (UNiagaraComponent* C : RvScreenSprites)
	{
		if (C)
		{
			C->SetVisibility(false);
		}
	}
}

void UNMEntrance::StepRevengeStageFx()
{
	if (!bRvStageFx)
	{
		return;
	}
	int32 Sound = -1;
	Swap(RvPrevQuads, RvQuads);
	RvFx.Step(RvQuads, Sound);
	const UNMRevengeStageData* D = RvFx.GetData();
	USoundBase* S = !D ? nullptr : Sound == 0x420 ? D->BurstSound.Get() : Sound == 0x421 ? D->FlameSound.Get() : Sound == 0x422 ? D->LaunchSound.Get() : nullptr;
	if (S)
	{
		UGameplayStatics::PlaySound2D(GM, S);
	}
	// shown two updates on, as Revenge
	if (RvCapture && RvLive.Num() == 3 && Camera)
	{
		const UCameraComponent* View = Camera->GetCameraComponent();
		RvCapture->SetWorldLocationAndRotation(View->GetComponentLocation(), View->GetComponentQuat());
		RvCapture->TextureTarget = RvLive[RvScreenCounter % 3];
		RvCapture->CaptureScene();
	}
	++RvScreenCounter;
	if (RvStage)
	{
		NMCharacterLight::Set(GM, RvStage->GetActorLocation() + RvStage->GetActorQuat().RotateVector(FVector(0.f, 0.f, 1000.f)), float(RvFx.WalkerAmbient()) / 255.f);
	}
}

void UNMEntrance::PresentRevengeStageFx(float Alpha)
{
	if (!bRvStageFx || !RvStage || !Camera)
	{
		return;
	}
	const UNMRevengeStageData* D = RvFx.GetData();
	UNiagaraSystem* Sys = D ? D->Sprite.Get() : nullptr;
	if (!Sys)
	{
		return;
	}
	const FTransform Frame = RvStage->GetActorTransform();
	const FVector Normal = Frame.GetRotation().RotateVector(FVector(0.f, -1.f, 0.f));
	const FVector Up = Frame.GetRotation().RotateVector(FVector(0.f, 0.f, 1.f));
	NMRevengeSprites::Present(Camera, Sys, RvQuads, RvSprites, RvSpriteLooks,
		[&Frame](const FVector& P) { return Frame.TransformPosition(FVector(P.X, P.Z, P.Y)); }, Frame.GetScale3D().X, Normal, Up, &RvPrevQuads, Alpha);
	PresentRevengeScreens(Frame);
}

void UNMEntrance::PresentRevengeScreens(const FTransform& Frame)
{
	const UNMRevengeStageData* D = RvFx.GetData();
	if (!D || D->Screens.Num() == 0 || !D->ScreenLook || !D->Sprite)
	{
		return;
	}
	const int32 Cn = FMath::Max(0, RvScreenCounter - 1);
	UTextureRenderTarget2D* Live = RvLive.Num() == 3 && RvScreenCounter >= 3 ? RvLive[(RvScreenCounter - 3) % 3].Get() : nullptr;
	int32 K = 0;
	for (const FNMRevengeScreen& S : D->Screens)
	{
		for (int32 P = 0; P < S.Panels.Num(); ++P, ++K)
		{
			const FNMRevengeScreenPanel& Pn = S.Panels[P];
			int32 Set = 0;
			bool bLive = false;
			switch (D->ScreenProgram)
			{
			case ENMRevengeScreenProgram::Strips: bLive = ((Cn - P) & 0x100) != 0; break;
			case ENMRevengeScreenProgram::Quarters:
			{
				const int32 M = (Cn - 16 * P) & 0x180;
				bLive = M == 0x80 || M == 0x180;
				Set = M == 0x100 ? 1 : 0;
				break;
			}
			case ENMRevengeScreenProgram::Whole:
			case ENMRevengeScreenProgram::Quadrant: bLive = ((Cn + 64 * S.Delay) & 0x100) != 0; break;
			default: break;
			}
			UTexture* Picture = bLive ? static_cast<UTexture*>(Live) : Pn.Stills.IsValidIndex(Set) ? static_cast<UTexture*>(Pn.Stills[Set].Get()) : nullptr;
			const TArray<FVector>& Cs = bLive ? Pn.LiveCorners : Pn.Corners;
			while (RvScreenSprites.Num() <= K)
			{
				UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(D->ScreenLook, this);
				RvScreenSprites.Add(NMRevengeSprites::Make(Camera, D->Sprite, Mat));
				RvScreenMats.Add(Mat);
			}
			UNiagaraComponent* C = RvScreenSprites[K];
			if (!Picture || Cs.Num() < 4)
			{
				C->SetVisibility(false);
				continue;
			}
			FVector W[4];
			for (int32 I = 0; I < 4; ++I)
			{
				const FVector Dr = D->SetToScene(Cs[I]);
				W[I] = Frame.TransformPosition(FVector(Dr.X, Dr.Z, Dr.Y));
			}
			const FVector Across = W[1] - W[0], Down = W[2] - W[0];
			const FVector Up = (-Down).GetSafeNormal();
			const FVector Normal = FVector::CrossProduct(Across, Down).GetSafeNormal();
			UMaterialInstanceDynamic* M = RvScreenMats[K];
			M->SetTextureParameterValue(TEXT("Picture"), Picture);
			const FVector4 R = bLive ? Pn.LiveRect : FVector4(0.f, 0.f, 1.f, 1.f);
			M->SetVectorParameterValue(TEXT("Part"), FLinearColor(R.X, R.Y, R.Z, R.W));
			C->SetWorldLocation((W[0] + W[1] + W[2] + W[3]) * 0.25f);
			C->SetVariableVec2(TEXT("User.Size"), FVector2D(Across.Size(), Down.Size()));
			C->SetVariableFloat(TEXT("User.Roll"), 0.f);
			C->SetVariableFloat(TEXT("User.Frame"), 0.f);
			C->SetVariableLinearColor(TEXT("User.Env"), FLinearColor::White);
			C->SetVariableLinearColor(TEXT("User.Prim"), FLinearColor::White);
			C->SetVariableVec3(TEXT("User.Normal"), Normal);
			C->SetVariableVec3(TEXT("User.Up"), Up);
			C->SetVisibility(true);
		}
	}
}
