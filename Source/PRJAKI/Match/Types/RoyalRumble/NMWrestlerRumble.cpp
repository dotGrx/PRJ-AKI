// The Royal Rumble's wrestler states (Docs/NM_RoyalRumble.md).

#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMWrestlerLog.h"
#include "Match/RunIns/NMRunIns.h"
#include "Match/NMMatchGameMode.h"

#include "Wrestler/NMAnimNotifies.h"
#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchRules.h"
#include "Match/NMReferee.h"
#include "Arena/NMRopes.h"
#include "Match/Types/RoyalRumble/NMRumble.h"
#include "Engine/World.h"
#include "EngineUtils.h"

DEFINE_LOG_CATEGORY(LogNMRumble);

namespace
{
	float YawOfDir(const FVector2D& D) { return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); }
	FVector2D DirOfYaw(float Deg) { return FVector2D(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg))); }

	/** func_8012EC28 */
	int32 QuadrantSide(const FVector2D& P)
	{
		int32 Best = 0;
		float BestOut = -1e9f;
		for (int32 S = 0; S < 4; ++S)
		{
			const float Out = FVector2D::DotProduct(P, ANMRopes::Outward(S));
			if (Out > BestOut)
			{
				BestOut = Out;
				Best = S;
			}
		}
		return Best;
	}
}

bool ANMWrestler::RumbleMatch() const
{
	const ANMReferee* R = Referee();
	return R && R->GetRules().IsRoyalRumble();
}

UNMRumble* ANMWrestler::Rumble() const
{
	const ANMMatchGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
	return GM ? GM->GetRumble() : nullptr;
}

bool ANMWrestler::MayGoToFloor() const
{
	// func_80120398
	return !bLegal || IsLost() || !(MatchRuleWord() & NMRule::InstantRingOut);
}

bool ANMWrestler::MayEnterRing() const
{
	// Only legal bodies and the referee may enter, so an eliminated man with no entrant left cannot come back.
	if (IsTagMatch() && TagPartner && !bGuestRef)
	{
		return bLegal || (Location == ENMLocation::Floor && State != ENMState::Run) || TagMayComeIn();
	}
	const ANMReferee* R = Referee();
	if (R && R->GetRules().IsTripleThreat())
	{
		return bLegal || bGuestRef;
	}
	return !RumbleMatch() || bLegal || bGuestRef;
}

bool ANMWrestler::MayCrawlUp() const
{
	// About to be recorded as out, so no get-up roll or crawl.
	if (RumbleMatch() && (MatchRuleWord() & NMRule::InstantRingOut) && bLegal && Location == ENMLocation::Floor)
	{
		return false;
	}
	return !(LossFlags & 0x41) || (LossFlags & 2) != 0;
}

void ANMWrestler::DevPutOnFloor()
{
	const int32 Side = QuadrantSide(PelvisWorld());
	Ground = PrevGround = ANMRopes::Outward(Side) * (NM::Ring().SkirtPlane + 60.f);
	Location = PendingHeight = HeightLevel = ENMLocation::Floor;
	bHeightPending = false;
	ToIdle(false);
	UE_LOG(LogNMRumble, Log, TEXT("NMRUMBLE probe: %s put on the floor (side %d)"), *Row.DisplayName, Side);
}

bool ANMWrestler::RumbleIdle(const FNMPadFrame& Pad, float CameraYawDeg, bool& bZeroPad)
{
	bZeroPad = false;
	if (!RumbleMatch())
	{
		if (IsLost() && Location == ENMLocation::Ring && TripleLostLeaves())
		{
			StartLostWalk();
			return true;
		}
		return false;
	}
	ANMReferee* Official = Referee();
	const bool bFighting = Official && Official->IsFighting();
	if (IsLost() && Location == ENMLocation::Ring)
	{
		StartLostWalk();
		return true;
	}
	if (bRumbleEntered)
	{
		bRumbleEntered = false;
		bool bAlone = true;
		for (const ANMWrestler* B : Bodies)
		{
			if (B && B != this && B->bInMatch && !(B->Location == ENMLocation::Floor && B->IsLost() && !B->bRumblePending && B->State != ENMState::Entry))
			{
				bAlone = false;
			}
		}
		if (bAlone && Official)
		{
			LossFlags |= 0x100;
			Official->RingBell();
			UE_LOG(LogNMRumble, Log, TEXT("NMRUMBLE %s finds nobody left: the match is his"), *Row.DisplayName);
			return true;
		}
	}
	if (bRumblePending)
	{
		bZeroPad = true;
	}
	// How he got there is not asked; the apron and the table are not the floor.
	if (bFighting && (MatchRuleWord() & NMRule::InstantRingOut) && Location == ENMLocation::Floor && !IsLost())
	{
		F80 |= 1;
		LossFlags |= 0x10;
		LastAction = TEXT("out of the ring");
		bZeroPad = true;
	}
	return false;
}

void ANMWrestler::StartLostWalk()
{
	if (HeldObject)
	{
		ReleaseHeld(0);
	}
	SetState(ENMState::LostWalk);
	LostStep = 0;
	LastAction = TEXT("eliminated: leaving the ring");
	StepLostWalk();
}

void ANMWrestler::StepLostWalk()
{
	F80 |= 1;
	if (LostStep == 0)
	{
		LostSide = QuadrantSide(PelvisWorld());
		LostStep = 1;
		return;
	}
	const FVector2D N = ANMRopes::Outward(LostSide);
	TurnToward(YawOfDir(N), NM::AngleToDeg(0x155));
	StepWalk(FNMPadFrame(), 0.f, false, &N);
	if (WorldCollide(1.f, 0x2u, 0, nullptr, false) != 0)
	{
		StartRingExit(LostSide);
	}
}

bool ANMWrestler::RumbleApronIdle()
{
	if (!(RumbleMatch() || TripleLostLeaves()) || !IsLost() || !NMAnim(0x2F60))
	{
		return false;
	}
	bTransitIn = false;
	SetState(ENMState::RingTransit);
	TransitStep = 3;
	PlayAnim(NMAnim(0x2F60), false, 2);
	LastAction = TEXT("eliminated: down to the floor");
	return true;
}

bool ANMWrestler::TripleLostLeaves() const
{
	const ANMReferee* R = Referee();
	return R && R->GetRules().IsTripleThreat() && R->IsFighting();
}

bool ANMWrestler::RumbleDown()
{
	if (!RumbleMatch())
	{
		return false;
	}
	const ANMReferee* Official = Referee();
	if (Official && Official->IsFighting() && (MatchRuleWord() & NMRule::InstantRingOut) && Location == ENMLocation::Floor && !IsLost())
	{
		F80 |= 1;
		LossFlags |= 0x10;
		LastAction = TEXT("out of the ring");
		return true;
	}
	if (!IsLost())
	{
		return false;
	}
	if (Location == ENMLocation::Ring)
	{
		if (++LostWait >= 15 && NMAnim(0x2F67))
		{
			LostWait = 0;
			StartLostRoll();
		}
		return true;
	}
	return bRumblePending;
}

void ANMWrestler::StartLostRoll()
{
	LostSide = QuadrantSide(Ground);
	const float SideYaw = YawOfDir(ANMRopes::Outward(LostSide));
	// NM's angles run the other way round from the port's yaw (yaw = 90 - angle): its d is minus the port's
	const float D = -FMath::FindDeltaAngleDegrees(SideYaw, Facing);
	const bool bFaceDown = !bDownFaceUp;
	const int32 Anim = !bFaceDown ? (D > 0.f ? 0x2F69 : 0x2F67) : (D < 1.f ? 0x2F6A : 0x2F68);
	SetState(ENMState::LostRoll);
	LostStep = 1;
	LostAnim = Anim;
	PlayNM(Anim, 6);
	LastAction = TEXT("eliminated: rolls out");
	UE_LOG(LogNMRumble, Log, TEXT("NMRUMBLE %s rolls out of the ring (side %d, anim 0x%X)"), *Row.DisplayName, LostSide, Anim);
}

void ANMWrestler::StepLostRoll()
{
	switch (LostStep)
	{
	case 1:
	{
		WorldCollide(2.f, 0xFFFFEu, 0, nullptr, false);
		if (!AnimAtLastFrame())
		{
			return;
		}
		if (bDownFaceUp)
		{
			Facing = FRotator::NormalizeAxis(Facing + 180.f);
		}
		CommitAnimEnd();
		// The roll is picked by the anim that just ended, not by the lying face.
		const bool bFirstPair = LostAnim == 0x2F67 || LostAnim == 0x2F68;
		const int32 Next = bFirstPair ? ((LostSide + 1) & 3) : ((LostSide + 3) & 3);
		const int32 Roll = bFirstPair ? 0x2F6B : 0x2F6C;
		PlayNM(Roll, 1);
		LostAnim = Roll;
		const float Frames = float(FMath::Max(1, AnimLengthFrames(CurAnim)));
		LostTurn = FMath::FindDeltaAngleDegrees(Facing, YawOfDir(ANMRopes::Outward(Next))) / Frames;
		const FVector2D N = ANMRopes::Outward(LostSide);
		const FVector2D Pelvis = PelvisWorld();
		LostVel = N * ((185.f - FVector2D::DotProduct(Pelvis, N)) / Frames);
		LostStep = 2;
		return;
	}
	case 2:
		Facing = FRotator::NormalizeAxis(Facing + LostTurn);
		Ground += LostVel;
		WorldCollide(2.f, 0xFFFFEu, 0, nullptr, false);
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			PlayNM(LostAnim + 2, 1);
			LostStep = 3;
		}
		return;
	default:
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			int32 Code = 0;
			Location = ENMLocation::Floor;
			if (NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code) && Code == 3)
			{
				Location = ENMLocation::Apron;
			}
			PendingHeight = Location;
			bHeightPending = true;
			ApplyPosture(P, false);
		}
		return;
	}
}

void ANMWrestler::StartEntry(bool bCountdown)
{
	bRumblePending = false;
	if (bRumbleRetiring)
	{
		WalkDir = -1;
		SetState(ENMState::Entry);
		EntryStep = 4;
		EntryWait = 0;
		EntryTimer = 0;
		bEntryNameShown = false;
		LastAction = TEXT("eliminated: taken away");
		return;
	}
	LossFlags &= ~1;
	WalkDir = -1;
	SetState(ENMState::Entry);
	EntryStep = bCountdown ? 0 : 4;
	EntryWait = 0;
	EntryTimer = 0;
	bEntryNameShown = false;
	LastAction = TEXT("his record waits for the next entrant");
}

void ANMWrestler::BeginAsEntrant(int32 InSlot, int32 InEntrantIndex, ANMWrestler* InTarget)
{
	Slot = InSlot;
	EntrantIndex = InEntrantIndex;
	Opponent = InTarget;
	bLegal = true;
	bInMatch = true;
	LossFlags = 0;
	bRumblePending = bRumbleEntered = false;
	CreditSlot = 0;
	Ground = PrevGround = FVector2D::ZeroVector;
	Location = ENMLocation::Floor;
	HeightLevel = ENMLocation::Floor;
	SetActorHiddenInGame(true);
	SetState(ENMState::Entry);
	EntryStep = 0xB;
	EntryWait = 17;
	EntryTimer = 0;
	bEntryNameShown = false;
	LastAction = TEXT("entering");
}

float ANMWrestler::EntryFloorHeight() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}
	const FVector Top = NM::GameToDrawn(FVector(Ground.X, Ground.Y, 400.f)), Bottom = NM::GameToDrawn(FVector(Ground.X, Ground.Y, -20.f));
	const FVector Floor = NM::GameToDrawn(FVector(Ground.X, Ground.Y, 0.f));
	FCollisionQueryParams Params(TEXT("NMEntryFloor"), true);
	for (TActorIterator<ANMWrestler> It(World); It; ++It)
	{
		Params.AddIgnoredActor(*It);
	}
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Top, Bottom, ECC_Visibility, Params))
	{
		return FMath::Max(0.f, float(Hit.ImpactPoint.Z - Floor.Z));
	}
	return 0.f;
}

void ANMWrestler::StartEntrySlide(int32 Side)
{
	// NM's aisle run comes in by the +z side; a run-in from an arena's marker by the side he reached.
	if (Side < 0)
	{
		Side = 0;
		for (int32 S = 0; S < 4; ++S)
		{
			if (ANMRopes::Outward(S).Y > 0.7f)
			{
				Side = S;
			}
		}
	}
	FNMFace Face;
	Face.N = ANMRopes::Outward(Side);
	const float Plane = NM::Ring().SkirtPlane;
	Face.A = Face.N * Plane - ANMRopes::AlongAxis(Side) * Plane;
	Face.B = Face.N * Plane + ANMRopes::AlongAxis(Side) * Plane;
	Face.Id = 1 + Side;
	RunVel = FVector2D::ZeroVector;
	BaseZOffset = 0.f;
	bEntrySliding = true;
	StartRunEntry(4, Face, Facing);
	Location = ENMLocation::Ring;
	LastAction = TEXT("slides into the ring");
}

void ANMWrestler::FinishEntry()
{
	bEntrySliding = false;
	BaseZOffset = 0.f;
	if (IsRunIn())
	{
		if (const ANMMatchGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr)
		{
			if (UNMRunIns* RI = GM->GetRunIns())
			{
				RI->ReleaseLock(Slot);
			}
		}
		UE_LOG(LogNMRumble, Log, TEXT("NMRUNIN %s (slot %d) is in at (%.0f, %.0f)"), *Row.DisplayName, Slot, Ground.X, Ground.Y);
		return;
	}
	if (UNMRumble* R = Rumble())
	{
		R->RequestTheme(-1);
		R->SetFreeze(false);
		R->ReleaseLock(Slot);
	}
	bRumbleEntered = true;
	UE_LOG(LogNMRumble, Log, TEXT("NMRUMBLE %s is in (slot %d) at (%.0f, %.0f)"), *Row.DisplayName, Slot, Ground.X, Ground.Y);
}

void ANMWrestler::EntryCamera()
{
	UNMRumble* R = Rumble();
	const ANMReferee* Official = Referee();
	if (!R)
	{
		return;
	}
	if (EntryStep >= 8)
	{
		R->SetFreeze(true);
	}
	if (Official && !Official->IsMatchOver() && EntryStep >= 7)
	{
		R->SetCameraWord(((Slot + 1) << 8) | (EntryStep >= 0xD ? 0x21 : 0x24));
	}
}

void ANMWrestler::StepEntry()
{
	if (IsRunIn())
	{
		StepRunInEntry();
		return;
	}
	UNMRumble* R = Rumble();
	const ANMReferee* Official = Referee();
	if (!R || !bInMatch || EntryStep == 0x20)
	{
		return;
	}
	if (bRumbleRetiring)
	{
		if (Official && Official->IsMatchOver())
		{
			return;
		}
		if (EntryStep == 4)
		{
			if (AnimAtLastFrame() || AnimFramesLeft() <= 0)
			{
				EntryStep = 6;
				EntryTimer = 0;
			}
		}
		else if (++EntryTimer >= 90)
		{
			UE_LOG(LogNMRumble, Log, TEXT("NMRUMBLE %s (slot %d) is taken away: the body leaves the match"), *Row.DisplayName, Slot);
			Retire();
			for (ANMWrestler* B : Bodies)
			{
				if (!B || B == this || B->Opponent != this)
				{
					continue;
				}
				ANMWrestler* Best = nullptr;
				float BestD = TNumericLimits<float>::Max();
				for (ANMWrestler* C : Bodies)
				{
					if (C && C != B && C != this && C->bInMatch)
					{
						const float D = FVector2D::Distance(B->PelvisWorld(), C->PelvisWorld());
						if (D < BestD)
						{
							BestD = D;
							Best = C;
						}
					}
				}
				if (Best)
				{
					B->Opponent = Best;
				}
			}
		}
		return;
	}
	if (Official && Official->IsMatchOver() && EntryStep < 8)
	{
		R->ReleaseLock(Slot);
		return;
	}
	if (!R->TakeLock(Slot))
	{
		LostFlags90 &= ~0x10;
		return;
	}
	EntryCamera();
	const ANMWrestler* Next = nullptr;
	if (const FNMRumbleEntrant* E = R->GetEntrant(NextEntrant))
	{
		Next = E->Actor.Get();
	}
	switch (EntryStep)
	{
	case 0:
		if (LostFlags90 & 0x10)
		{
			EntryWait = 0x55;
			EntryStep = 1;
			return;
		}
		EntryStep = 2;
		[[fallthrough]];
	case 2:
		R->ShowCountdown(10);
		EntryTimer = 0;
		EntryStep = 3;
		return;
	case 1:
		if (--EntryWait < 0)
		{
			EntryStep = 2;
		}
		return;
	case 3:
		if (++EntryTimer % 30 == 0)
		{
			const int32 N = EntryTimer / 30;
			R->ShowCountdown(10 - N);
			if (N >= 10)
			{
				EntryStep = 4;
			}
		}
		return;
	case 4:
		if (AnimAtLastFrame() || AnimFramesLeft() <= 0)
		{
			EntryStep = 5;
		}
		return;
	case 5:
	{
		UAnimMontage* A = nullptr; UAnimMontage* B = nullptr; UAnimMontage* C = nullptr; UAnimMontage* D = nullptr;
		float Speed = 0.f;
		int32 Tron = 0, Music = 0;
		bool bVPW2 = false;
		if (Next)
		{
			Next->GetEntranceData(A, B, C, D, Speed, Tron, Music, bVPW2);
		}
		EntryTimer = 0;
		if (Music > 0)
		{
			R->RequestTheme(Music);
			EntryStep = 6;
		}
		else
		{
			EntryStep = 7;
		}
		UE_LOG(LogNMRumble, Log, TEXT("NMRUMBLE slot %d: %s is next (entrant %d), theme %d"), Slot, Next ? *Next->Row.DisplayName : TEXT("?"), NextEntrant + 1, Music);
		return;
	}
	case 6:
		if (++EntryTimer >= 90)
		{
			EntryStep = 8;
		}
		return;
	case 7:
		R->CallName(Next);
		if (++EntryTimer >= 90)
		{
			bEntryNameShown = true;
			EntryStep = 8;
		}
		return;
	case 8:
		SetActorHiddenInGame(true);
		EntryStep = 9;
		return;
	case 9:
		EntryStep = 10;
		return;
	case 10:
		R->RequestSwap(Slot);
		EntryStep = 0x20;
		return;
	case 0xB:
		if (--EntryWait <= 0)
		{
			EntryStep = 0xC;
			// NM's model load holds this step for six updates; the body is already loaded.
			EntryWait = 6;
		}
		return;
	case 0xC:
		if (--EntryWait <= 0)
		{
			EntryStep = 0xD;
		}
		return;
	case 0xD:
	{
		R->HideCountdown();
		SetActorHiddenInGame(false);
		Ground = PrevGround = FVector2D(0.f, R->GetEntryZ());
		Facing = PrevFacing = YawOfDir(FVector2D(0.f, -1.f));
		PlaceEntryInArea();
		Location = ENMLocation::Floor;
		HeightLevel = ENMLocation::Floor;
		BaseZOffset = EntryFloorHeight();
		PrevBaseZ = BaseZ();
		PlayAnim(BaseAnim("Run"), true, 0);
		RunVel = DirOfYaw(Facing) * (RunSpeed() * 1.25f);
		EntryTimer = 0;
		EntryStep = 0xE;
		LastAction = TEXT("running to the ring");
		UE_LOG(LogNMRumble, Log, TEXT("NMRUMBLE %s runs in from (0, %.0f) at %.2f an update, stage height %.0f"), *Row.DisplayName, R->GetEntryZ(), RunVel.Size(), BaseZOffset);
		return;
	}
	case 0xE:
		Ground += RunVel;
		BaseZOffset = EntryFloorHeight();
		if (++EntryTimer >= 5)
		{
			EntryStep = 0xF;
		}
		return;
	case 0xF:
	{
		if (!bEntryNameShown && EntryTimer >= 5 && EntryTimer <= 0x5D)
		{
			R->CallName(this);
		}
		++EntryTimer;
		Ground += RunVel;
		BaseZOffset = EntryFloorHeight();
		if (NM::InArea())
		{
			StepEntryInArea();
			return;
		}
		if (!(MatchRuleWord() & NMRule::InstantRingOut))
		{
			BodyTouch = -1;
			BodyPush(4.f);
			if (BodyTouch != -1)
			{
				RunVel = FVector2D::ZeroVector;
				PlayAnim(BaseAnim("RunStop") ? BaseAnim("RunStop") : BaseAnim("Idle"), false, 3);
				EntryStep = 0x10;
				return;
			}
		}
		if (Ground.Y < 320.f)
		{
			StartEntrySlide();
		}
		return;
	}
	case 0x10:
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
			FinishEntry();
		}
		return;
	default:
		return;
	}
}

void ANMWrestler::Retire()
{
	// NM has one record a slot; here the old wrestler's actor leaves the match when the next entrant's takes the slot.
	bInMatch = false;
	bLegal = false;
	bRumblePending = false;
	bRumbleRetiring = false;
	if (HeldObject)
	{
		ReleaseHeld(0);
	}
	if (RingRopes)
	{
		RingRopes->ReleaseWrestler(this);
	}
	SetActorHiddenInGame(true);
	State = ENMState::Entry;
	EntryStep = 0x20;
}

bool ANMWrestler::AnimEndsOnFloor() const
{
	int32 Code = 0;
	return CurAnim && NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code) && Code == 2;
}
