// The backstage wrestler states. ENMState::Backstage keeps No Mercy's state in AreaState and its step in AreaStep:
// 0xD0 / 0xD1 the whip-backstage pair, 0xBE through a door, 0xC1 slammed into a wall. Docs/PRJAKI_Backstage.md

#include "Wrestler/NMWrestler.h"

#include "Wrestler/NMAnimNotifies.h"
#include "Backstage/NMBackstage.h"
#include "Backstage/NMBackstageMatch.h"
#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchRules.h"
#include "Arena/NMProps.h"
#include "Arena/NMRingActor.h"
#include "Arena/NMRopes.h"
#include "Animation/AnimMontage.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMBackstageW, Log, All);

namespace
{
	FVector2D AreaDir(float Deg)
	{
		return FVector2D(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg)));
	}
	/** D_8014D238 */
	float WhipDirYaw(int32 Dir)
	{
		return 90.f - 45.f * float(Dir);
	}
	constexpr uint32 MaskPelvis = 0x2, MaskBody = 0xFFFFE;

	UNMBackstageMatch* BackstageOf(const AActor* A)
	{
		const UWorld* World = A ? A->GetWorld() : nullptr;
		const ANMMatchGameMode* GM = World ? World->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
		return GM ? GM->GetBackstage() : nullptr;
	}
}

// func_8011C5AC with C-down

int32 ANMWrestler::BackstageProbe(const FNMPadFrame& Pad, float CameraYawDeg, FNMFace& OutDoor)
{
	if (IsCageMatch() || !Opponent || !Props)
	{
		return 0;
	}
	const int32 Dir = PickWhipDir(Pad, CameraYawDeg);
	const FVector2D V = AreaDir(WhipDirYaw(Dir));
	FNMFace F;
	if (!ProbeSegment(V * 100.f, F))
	{
		return 0;
	}
	if (FVector2D::DotProduct(AreaDir(Facing), F.N) <= -0.70710677f)
	{
		return 0;
	}
	// the locker table's chair faces are throw targets only once their chair is gone
	if ((F.Flags & NMFace::ThrowTarget) && !Props->IsThrowBlockedByChair(F))
	{
		return 1;
	}
	FNMFace G;
	if (Opponent->ProbeSegment(V * 200.f, G) && (G.Flags & NMFace::Backstage))
	{
		F = G;
	}
	if (!(F.Flags & NMFace::Backstage))
	{
		return 0;
	}
	const UNMBackstageMatch* B = BackstageOf(this);
	if (!Opponent->IsLegal() || Props->IsLadderMatch() || (B && B->AreDoorsClosed()))
	{
		return 0;
	}
	OutDoor = F;
	return 2;
}

bool ANMWrestler::TryBackstagePair(const FNMPadFrame& Pad, float CameraYawDeg)
{
	FNMFace Door;
	if (BackstageProbe(Pad, CameraYawDeg, Door) != 2)
	{
		return false;
	}
	ANMWrestler* V = Opponent;
	AreaDoor = Door;
	LastFace = Door;
	bHasLastFace = true;
	for (ANMWrestler* W : { this, V })
	{
		W->WalkDir = -1;
		W->RunVel = FVector2D::ZeroVector;
		W->AreaStep = 0;
		W->AreaTimer = 0;
		W->bAreaRunner = false;
	}
	AreaState = 0xD0;
	V->AreaState = 0xD1;
	SetState(ENMState::Backstage, ENMSet::Pair);
	V->SetState(ENMState::Backstage, ENMSet::Pair);
	LastAction = FString::Printf(TEXT("whip backstage through door 0x%X"), Door.Id);
	V->LastAction = TEXT("whipped backstage");
	UE_LOG(LogNMBackstageW, Log, TEXT("NMAREA pair 0xD0 / 0xD1: %s takes %s through door 0x%X"), *Row.DisplayName, *V->Row.DisplayName, Door.Id);
	return true;
}

void ANMWrestler::StepBackstageState(const FNMPadFrame& Pad)
{
	switch (AreaState)
	{
	case 0xD0: StepAreaPair(); break;
	case 0xD1: StepAreaPaired(); break;
	case 0xBE: StepAreaTransit(); break;
	case 0xC1: StepWallSlam(); break;
	default: ToIdle(); break;
	}
}

void ANMWrestler::StepAreaPair()
{
	// func_8011C9CC
	ANMWrestler* V = Opponent;
	switch (AreaStep)
	{
	case 0:
		PlayNM(0x2F08, 2);
		AreaPairDist = V ? float(FVector2D::Distance(Ground, V->Ground)) : 70.f;
		StartPlaneSlide(AreaDoor, 15, 0.f, 50.f);
		AreaStep = 1;
		[[fallthrough]];
	case 1:
		if (ClimbSlideLeft > 0)
		{
			Ground += ClimbVel;
			Vel288 = ClimbVel;
			Facing = FRotator::NormalizeAxis(Facing + ClimbTurn);
		}
		if (--ClimbSlideLeft < 1)
		{
			AreaStep = 2;
		}
		if (V)
		{
			V->Facing = FRotator::NormalizeAxis(Facing + 180.f);
			V->Ground = Ground + AreaDir(Facing) * AreaPairDist;
		}
		return;
	case 2:
		if (AnimFramesLeft() > 1)
		{
			return;
		}
		AreaVel = -AreaDoor.N * 9.f;
		if (V)
		{
			V->AreaVel = AreaVel;
		}
		AreaTimer = 10;
		AreaStep = 3;
		return;
	case 3:
		PlayNM(0x2F0A, 1);
		bAnimLoop = true;
		Ground += AreaVel;
		Vel288 = AreaVel;
		if (V)
		{
			V->Ground += AreaVel;
		}
		if (AreaTimer-- == 1)
		{
			UNMBackstageMatch* B = BackstageOf(this);
			if (!B || !B->RequestChange(this, V, AreaDoor))
			{
				UE_LOG(LogNMBackstageW, Warning, TEXT("NMAREA the door 0x%X leads nowhere loaded: the pair stops"), AreaDoor.Id);
				ToIdle();
				if (V)
				{
					V->ToIdle();
				}
			}
		}
		return;
	default:
		return;
	}
}

void ANMWrestler::StepAreaPaired()
{
	// func_8011CC08
	if (AreaStep == 0)
	{
		PlayNM(0x2F09, 2);
		if (AnimFramesLeft() < 2)
		{
			AreaStep = 1;
		}
		return;
	}
	PlayNM(0x2F0B, 1);
	bAnimLoop = true;
}

void ANMWrestler::StartAreaLeave(int32 HideTimer, bool bRunner)
{
	if (bRunner)
	{
		AreaVel = RunVel;
	}
	AreaState = 0xBE;
	AreaStep = 0;
	AreaTimer = HideTimer;
	bAreaRunner = bRunner;
	bWhipped = false;
	SetState(ENMState::Backstage, ENMSet::Same);
	LastAction = TEXT("through the door");
}

void ANMWrestler::PlaceAtArrival(const FVector2D& Spot, float FacingDeg, int32 OrderRole, const FVector2D& RecordZeroVel)
{
	// The posed pelvis and the re-base anchor move with the base: a placement, not a slide (an anim's re-base must not take him back)
	const FVector2D Shift = Spot - Ground;
	PosedPelvis += Shift;
	RebaseAnchor += Shift;
	Ground = PrevGround = BeginGround = Spot;
	Facing = PrevFacing = FacingDeg;
	Location = HeightLevel = PendingHeight = ENMLocation::Floor;
	bHeightPending = false;
	BaseZOffset = 0.f;
	FallVel = 0.f;
	CurTable = nullptr;
	FaceOverride.Reset();
	bHasLastFace = false;
	bWhipped = false;
	RunVel = FVector2D::ZeroVector;
	WalkDir = -1;
	ClimbSlideLeft = 0;
	HeldObject = nullptr;
	if (RingRopes)
	{
		RingRopes->ReleaseWrestler(this);
	}
	SetActorHiddenInGame(false);
	AreaStep = 0;
	switch (OrderRole & 0x700)
	{
	case 0x100:
		AreaState = 0xBE;
		AreaStep = 1;
		AreaTimer = 20;
		AreaVel = AreaDir(Facing) * RunSpeed();
		SetState(ENMState::Backstage, ENMSet::Same);
		if (CurAnim != BaseAnim("Run"))
		{
			PlayAnim(BaseAnim("Run"), true, 0);
		}
		LastAction = TEXT("runs in through the door");
		break;
	case 0x200:
		AreaState = 0xBE;
		AreaStep = 3;
		AreaTimer = 4;
		AreaVel = AreaDir(Facing) * 9.f;
		Facing = PrevFacing = FRotator::NormalizeAxis(Facing + 180.f);
		SetState(ENMState::Backstage, ENMSet::Same);
		PlayNM(0x2F0A, 0);
		bAnimLoop = true;
		LastAction = TEXT("backs in through the door");
		break;
	case 0x400:
		// the man taken: his velocity is wrestler 0's, not the walker's (No Mercy's quirk, kept)
		AreaState = 0xBE;
		AreaStep = 5;
		AreaTimer = 4;
		AreaVel = RecordZeroVel;
		SetState(ENMState::Backstage, ENMSet::Same);
		PlayNM(0x2F0B, 0);
		bAnimLoop = true;
		LastAction = TEXT("taken in through the door");
		break;
	default:
		ToIdle(false, ENMSet::Same);
		LastAction = TEXT("arrives");
		break;
	}
}

void ANMWrestler::StepAreaTransit()
{
	// func_800EB0DC
	switch (AreaStep)
	{
	case 0:
	{
		Ground += AreaVel;
		Vel288 = AreaVel;
		if (--AreaTimer < 0 && !IsHidden())
		{
			SetActorHiddenInGame(true);
		}
		// a runner leaving a ring: steered up the aisle, kept within the aisle's walls
		if (bAreaRunner && !NM::InArea())
		{
			TurnToward(90.f, NM::AngleToDeg(0x38));
			AreaVel = AreaDir(Facing) * RunSpeed();
			FaceOverride.Reset();
			for (const float S : { 1.f, -1.f })
			{
				FNMFace W;
				W.A = FVector2D(140.f * S, 500.f);
				W.B = FVector2D(140.f * S, 2000.f);
				W.N = FVector2D(-S, 0.f);
				W.Axis = S > 0.f ? 0x100 : 0x200;
				W.Id = 0x0A;
				FaceOverride.Add(W);
			}
			WorldCollide(1.f, MaskPelvis, 0, nullptr, false);
		}
		return;
	}
	case 1:
		if (CurAnim != BaseAnim("Run"))
		{
			PlayAnim(BaseAnim("Run"), true, 0);
		}
		Ground += AreaVel;
		Vel288 = AreaVel;
		WorldCollide(1.f, MaskBody, 0, nullptr, false);
		if (--AreaTimer < 0)
		{
			AreaStep = 2;
		}
		return;
	case 2:
		if (CurAnim != BaseAnim("RunStop"))
		{
			PlayAnim(BaseAnim("RunStop") ? BaseAnim("RunStop") : BaseAnim("Idle"), false, 1);
		}
		WorldCollide(2.f, MaskBody, 0, nullptr, false);
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	case 3:
		PlayNM(0x2F0A, 0);
		Ground += AreaVel;
		Vel288 = AreaVel;
		if (--AreaTimer < 0)
		{
			AreaStep = 4;
		}
		return;
	case 4:
		PlayNM(0x2F10, 2);
		bAnimLoop = false;
		WorldCollide(2.f, MaskBody, 0, nullptr, false);
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	case 5:
		PlayNM(0x2F0B, 0);
		Ground += AreaVel;
		Vel288 = AreaVel;
		if (--AreaTimer < 0)
		{
			AreaStep = 6;
		}
		return;
	case 6:
		PlayNM(0x2F11, 2);
		bAnimLoop = false;
		WorldCollide(2.f, MaskBody, 0, nullptr, false);
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), true);
		}
		return;
	default:
		return;
	}
}

void ANMWrestler::SnapAfterArrival()
{
	bBlendCorrectionPending = false;
	PrevGround = Ground;
	PrevFacing = Facing;
	PrevBaseZ = BaseZ();
	UpdatePresentation(1.f, 0.f);
}

void ANMWrestler::DevPlaceAt(const FVector2D& At, float FacingDeg)
{
	PlaceAtArrival(At, FacingDeg, 0, FVector2D::ZeroVector);
	// in the arena, a spot inside the ropes stands him on the mat
	if (!NM::InArea() && FMath::Abs(At.X) < NM::Ring().RopePlane && FMath::Abs(At.Y) < NM::Ring().RopePlane)
	{
		Location = HeightLevel = PendingHeight = ENMLocation::Ring;
	}
	SnapAfterArrival();
	UE_LOG(LogNMBackstageW, Log, TEXT("NMPLACE %s at (%.0f, %.0f) facing %.0f, venue %d"), *Row.DisplayName, At.X, At.Y, FacingDeg, NM::Venue());
}

bool ANMWrestler::PlaceEntryInArea()
{
	if (!NM::InArea() || !Props)
	{
		return false;
	}
	for (ANMDoor* D : Props->GetDoors())
	{
		if (D && D->bRunInEntry)
		{
			FVector2D At;
			float F = 0.f;
			D->GetArrival(At, F, 30.f);
			Ground = PrevGround = At;
			Facing = PrevFacing = F;
			FaceOverride.Reset();
			UE_LOG(LogNMBackstageW, Log, TEXT("NMAREA entry: %s comes in by %s at (%.0f, %.0f)"), *Row.DisplayName, *D->GetName(), At.X, At.Y);
			return true;
		}
	}
	UE_LOG(LogNMBackstageW, Warning, TEXT("NMAREA entry: venue %d has no run-in door: %s comes in at the aisle's place"), NM::Venue(), *Row.DisplayName);
	return false;
}

void ANMWrestler::StepEntryInArea()
{
	BodyTouch = -1;
	BodyPush(4.f);
	const FVector2D Before = Ground;
	WorldCollide(1.f, MaskPelvis, 0, nullptr, false);
	const bool bWall = !(Ground - Before).IsNearlyZero();
	bool bOn = BodyTouch == -1 && !bWall;
	if (bOn && Opponent)
	{
		const FVector2D To = Opponent->GetGroundPos() - Ground;
		const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X))));
		bOn = To.Size() >= 400.f && Off < NM::AngleToDeg(0xAB);
	}
	if (bOn)
	{
		return;
	}
	RunVel = FVector2D::ZeroVector;
	PlayAnim(BaseAnim("RunStop") ? BaseAnim("RunStop") : BaseAnim("Idle"), false, 3);
	EntryStep = 0x10;
	LastAction = TEXT("came in by the door");
}

void ANMWrestler::RestartEntryAtArea(const FVector2D& DoorSpot, float DoorFacingDeg)
{
	if (State != ENMState::Entry)
	{
		return;
	}
	if (EntryStep < 0xF)
	{
		const float R = FMath::DegreesToRadians(DoorFacingDeg);
		Ground = PrevGround = DoorSpot - FVector2D(FMath::Cos(R), FMath::Sin(R)) * 200.f;
		Facing = PrevFacing = DoorFacingDeg;
		EntryStep = IsRunIn() ? 0xD : ((MatchRuleWord() & NMRule::TimeCount) ? 0 : 4);
		RunVel = FVector2D::ZeroVector;
		SetState(ENMState::Entry, ENMSet::Same);
		LastAction = TEXT("entry again (area change)");
		return;
	}
	FinishEntry();
	ToIdle(true, ENMSet::Same);
}

void ANMWrestler::StartWallSlam(const FNMFace& Face, bool bRun)
{
	AreaDoor = Face;
	bSlamRun = bRun;
	AreaState = 0xC1;
	AreaStep = 0;
	bWhipped = false;
	RunVel = FVector2D::ZeroVector;
	WalkDir = -1;
	SetState(ENMState::Backstage);
	RerunHandler();
	LastAction = bRun ? TEXT("slammed into the wall (front)") : TEXT("slammed into the wall (back)");
}

void ANMWrestler::StepWallSlam()
{
	BodyPush(4.f);
	if (AreaStep < 5)
	{
		WorldCollide(4.f, MaskPelvis, 0, nullptr, false);
	}
	else if (FaceOverride.Num() > 0)
	{
		WorldCollide(1.f, MaskPelvis, 0, nullptr, false);
	}
	else if (AnimFrame > 10)
	{
		WorldCollide(2.f, MaskPelvis, 0, nullptr, false);
	}
	switch (AreaStep)
	{
	case 0:
		SlamAnimBase = bSlamRun ? 0x32F5 : 0x32F4;
		PlayNM(SlamAnimBase, 3, true);
		AreaStep = 1;
		return;
	case 1:
	case 2:
		if (AnimFramesLeft() > 0)
		{
			return;
		}
		PlayNM(SlamAnimBase + 2 * AreaStep, 3, true);
		++AreaStep;
		return;
	case 3:
		if (AnimAtLastFrame())
		{
			AreaStep = 4;
		}
		return;
	case 4:
	{
		if (Opponent && Opponent->CurMove.Damage > 0.f && !bSlamRun)
		{
			ApplyHit(Opponent, Opponent->CurMove);
		}
		PlayNM((bSlamRun ? 0x32FD : 0x32FC), 3, true);
		AreaStep = 5;
		return;
	}
	case 5:
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			int32 Code = 0;
			if (NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code) && Code >= 1 && Code <= 3)
			{
				Location = Code == 2 ? ENMLocation::Floor : Code == 3 ? ENMLocation::Apron : ENMLocation::Ring;
				PendingHeight = Location;
				bHeightPending = true;
				if (Location == ENMLocation::Floor)
				{
					CurTable = nullptr;
				}
			}
			FaceOverride.Reset();
			ApplyPosture(P, true);
		}
		return;
	default:
		return;
	}
}
