// A single's second and run-in: roles, the run-in's entry (0xA3), the end of his job and the walk out (0xA4).

#include "Wrestler/NMWrestler.h"

#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchRules.h"
#include "Match/NMReferee.h"
#include "Arena/NMRopes.h"
#include "Match/RunIns/NMRunIns.h"
#include "Arena/NMArena.h"
#include "Arena/NMProps.h"
#include "Match/RunIns/NMRunInMarker.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMRunIn, Log, All);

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

	/** D_8014D218 */
	int32 RopeBitOf(int32 Side)
	{
		const FVector2D Out = ANMRopes::Outward(Side);
		return Out.X > 0.5f ? 0x100 : Out.X < -0.5f ? 0x200 : Out.Y > 0.5f ? 0x400 : 0x800;
	}

	UNMRunIns* RunInsOf(const ANMWrestler* W)
	{
		const ANMMatchGameMode* GM = W && W->GetWorld() ? W->GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
		return GM ? GM->GetRunIns() : nullptr;
	}
}

void ANMWrestler::SetSideRole(uint8 InRole)
{
	// built at the load, so his arrival loads nothing
	SideRole = InRole;
	bLegal = false;
	bRunInActive = false;
	bOffStage = InRole == 2;
	if (bOffStage)
	{
		SetInMatch(false);
		SetActorHiddenInGame(true);
	}
}

void ANMWrestler::StartRunIn()
{
	// func_8011D5D0
	bOffStage = false;
	SetInMatch(true);
	const ANMReferee* SideRef = Referee();
	const int32 SideMan = SideRef && SideRef->GetRules().IsHandicap() ? 2 : (Slot & 1);
	for (ANMWrestler* B : Bodies)
	{
		if (B && B->Slot == SideMan)
		{
			B->bRunInCame = true;
		}
	}
	SetState(ENMState::Entry);
	EntryStep = 0xD;
	EntryWait = 0;
	EntryTimer = 0;
	bEntryNameShown = true;
	LastAction = TEXT("runs in");
}

void ANMWrestler::StepRunInEntry()
{
	// func_8011D848
	UNMRunIns* RI = RunInsOf(this);
	if (RI && !RI->TakeLock(Slot))
	{
		return;
	}
	switch (EntryStep)
	{
	case 0xD:
	{
		SetActorHiddenInGame(false);
		ChangeSpirit(100.f, false);
		if (IsSpiritFull())
		{
			SpiritFlags = 4;
			SpiritTimer = 600;
		}
		bRunInActive = true;
		EntryMarker = ANMRunInMarker::For(GetWorld(), Slot & 1);
		EntrySide = -1;
		EntryWait = 0;
		FVector2D Dir(0.f, -1.f);
		if (const ANMRunInMarker* M = EntryMarker.Get())
		{
			const FVector2D Start = NM::DrawnToGame(FVector2D(M->GetActorLocation()));
			const FVector2D Ahead = NM::DrawnToGame(FVector2D(M->GetActorLocation() + M->GetActorForwardVector() * 100.f));
			Ground = PrevGround = Start;
			Dir = (M->bAimAtRing ? -Start : Ahead - Start).GetSafeNormal();
		}
		else
		{
			const UNMArenaData* Arena = ANMWorldSettings::ArenaOf(this);
			Ground = PrevGround = FVector2D(0.f, Arena ? Arena->RumbleEntryDistance : 2450.f);
		}
		Facing = PrevFacing = YawOfDir(Dir);
		PlaceEntryInArea();
		Location = ENMLocation::Floor;
		HeightLevel = ENMLocation::Floor;
		BaseZOffset = EntryFloorHeight();
		PrevBaseZ = BaseZ();
		// a Revenge run-in may carry a weapon (Runs In With It) and keeps it in hand
		if (Props && !HeldObject)
		{
			const int32 Carried = Props->RunInObjectFor(this);
			if (Carried >= 0)
			{
				TakeObject(Props->SpawnObject(Carried, this));
				UE_LOG(LogNMRunIn, Log, TEXT("NMRUNIN %s (slot %d) brings type %d, %s"), *Row.DisplayName, Slot, Carried,
					HeldObject ? *HeldObject->GetRow().WeaponName : TEXT("nothing"));
			}
		}
		PlayAnim(BaseAnim("Run"), true, 0);
		RunVel = DirOfYaw(Facing) * (RunSpeed() * 1.25f);
		EntryTimer = 0;
		EntryStep = 0xE;
		LastAction = TEXT("running in");
		UE_LOG(LogNMRunIn, Log, TEXT("NMRUNIN %s (slot %d) runs in from (%.0f, %.0f)%s at %.2f an update, spirit %.0f%s"), *Row.DisplayName, Slot, Ground.X, Ground.Y,
			EntryMarker.IsValid() ? TEXT(" (the arena's marker)") : TEXT(""), RunVel.Size(), Spirit, IsSpecial() ? TEXT(", SPECIAL") : TEXT(""));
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
		if (const ANMRunInMarker* M = EntryMarker.Get())
		{
			// a skirt's middle is his way in; anything else sends him round to a clear apron side
			int32 Side = -1;
			const FVector2D Dir = RunVel.GetSafeNormal();
			const int32 Ahead = RunInPathAhead(Ground, Dir, M->LookAhead, Side);
			if (Ahead == 2 && EntryWait < 2)
			{
				RunVel = FVector2D::ZeroVector;
				PlayAnim(BaseAnim("RunStop") ? BaseAnim("RunStop") : BaseAnim("Idle"), false, 3);
				EntryStep = 0x11;
				LastAction = TEXT("stops short of something");
				UE_LOG(LogNMRunIn, Log, TEXT("NMRUNIN %s stops at (%.0f, %.0f): something other than an apron ahead"), *Row.DisplayName, Ground.X, Ground.Y);
				return;
			}
			if (Ahead == 1)
			{
				EntrySide = Side;
			}
			if (EntrySide >= 0 && FVector2D::DotProduct(Ground, ANMRopes::Outward(EntrySide)) < NM::Ring().SkirtPlane + 40.f)
			{
				UE_LOG(LogNMRunIn, Log, TEXT("NMRUNIN %s slides in by side %d at (%.0f, %.0f)"), *Row.DisplayName, EntrySide, Ground.X, Ground.Y);
				StartEntrySlide(EntrySide);
			}
			return;
		}
		if (Ground.Y < 320.f)
		{
			StartEntrySlide();
		}
		return;
	}
	case 0x11:
		BaseZOffset = EntryFloorHeight();
		if (AnimAtLastFrame())
		{
			EntrySide = RunInApproach(Ground, EntryApproach);
			++EntryWait;
			PlayAnim(BaseAnim("Walk") ? BaseAnim("Walk") : BaseAnim("Idle"), true, 3);
			EntryStep = 0x12;
			LastAction = TEXT("goes round to the apron");
			UE_LOG(LogNMRunIn, Log, TEXT("NMRUNIN %s goes round to side %d's apron, (%.0f, %.0f)"), *Row.DisplayName, EntrySide, EntryApproach.X, EntryApproach.Y);
		}
		return;
	case 0x12:
	{
		const FVector2D To = EntryApproach - Ground;
		const float Step = WalkSpeed(false);
		BaseZOffset = EntryFloorHeight();
		if (To.Size() <= Step)
		{
			Ground = EntryApproach;
			PlayAnim(BaseAnim("Idle"), true, 3);
			EntryStep = 0x13;
			return;
		}
		TurnToward(YawOfDir(To), NM::AngleToDeg(0x155));
		Ground += DirOfYaw(Facing) * Step;
		return;
	}
	case 0x13:
	{
		const float Want = YawOfDir(-ANMRopes::Outward(EntrySide));
		TurnToward(Want, NM::AngleToDeg(0x155));
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, Want)) < 1.f)
		{
			Facing = Want;
			PlayAnim(BaseAnim("Run"), true, 3);
			RunVel = DirOfYaw(Facing) * (RunSpeed() * 1.25f);
			EntryStep = 0xF;
			LastAction = TEXT("running in");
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

int32 ANMWrestler::RunInPathAhead(const FVector2D& From, const FVector2D& Dir, float Reach, int32& OutSide) const
{
	// only faces turned toward him count
	if (!Props || Dir.IsNearlyZero())
	{
		return 0;
	}
	const FVector2D Lat(-Dir.Y, Dir.X);
	float Best = TNumericLimits<float>::Max();
	const FNMFace* Hit = nullptr;
	for (const float Off : { 0.f, -30.f, 30.f })
	{
		const FVector2D A = From + Lat * Off, D = Dir * Reach;
		for (const FNMFace& F : Props->GetFloorFaces())
		{
			if (FVector2D::DotProduct(F.N, Dir) >= 0.f)
			{
				continue;
			}
			const FVector2D E = F.B - F.A;
			const float Den = float(D.X * E.Y - D.Y * E.X);
			if (FMath::IsNearlyZero(Den))
			{
				continue;
			}
			const FVector2D W = F.A - A;
			const float T = float(W.X * E.Y - W.Y * E.X) / Den, U = float(W.X * D.Y - W.Y * D.X) / Den;
			if (T >= 0.f && T <= 1.f && U >= 0.f && U <= 1.f && T < Best)
			{
				Best = T;
				Hit = &F;
			}
		}
	}
	if (!Hit)
	{
		return 0;
	}
	if ((Hit->Flags & NMFace::RunEntry) && Hit->Id >= 0x2D && Hit->Id <= 0x30)
	{
		OutSide = Hit->Id - 0x2D;
		return 1;
	}
	return 2;
}

int32 ANMWrestler::RunInApproach(const FVector2D& P, FVector2D& OutPoint) const
{
	const ANMRunInMarker* M = EntryMarker.Get();
	const float Out = M ? M->ApproachOut : 150.f;
	const float Clear = NM::Ring().RopePlane - 40.f, Sk = NM::Ring().SkirtPlane;
	int32 BestSide = 0, BestClearSide = -1;
	float BestD = TNumericLimits<float>::Max(), BestClearD = TNumericLimits<float>::Max();
	FVector2D BestPoint = FVector2D::ZeroVector, BestClearPoint = FVector2D::ZeroVector;
	for (int32 S = 0; S < 4; ++S)
	{
		const FVector2D N = ANMRopes::Outward(S), Al = ANMRopes::AlongAxis(S);
		const FVector2D Pt = N * (Sk + Out) + Al * FMath::Clamp(float(FVector2D::DotProduct(P, Al)), -Clear, Clear);
		const float D = float(FVector2D::Distance(P, Pt));
		if (D < BestD)
		{
			BestD = D;
			BestSide = S;
			BestPoint = Pt;
		}
		int32 InSide = -1, Dummy = -1;
		const bool bWalkClear = D < 1.f || RunInPathAhead(P, (Pt - P).GetSafeNormal(), D, Dummy) != 2;
		const bool bRunClear = RunInPathAhead(Pt, -N, Out + 20.f, InSide) == 1 && InSide == S;
		if (bWalkClear && bRunClear && D < BestClearD)
		{
			BestClearD = D;
			BestClearSide = S;
			BestClearPoint = Pt;
		}
	}
	OutPoint = BestClearSide >= 0 ? BestClearPoint : BestPoint;
	return BestClearSide >= 0 ? BestClearSide : BestSide;
}

void ANMWrestler::StepRunInJob()
{
	// func_8011D7EC. A player's run-in job never ends
	const ANMReferee* JobRef = SideRole == 2 && bRunInActive ? Referee() : nullptr;
	const ANMMatchGameMode* JobGM = JobRef && JobRef->GetRules().IsStory() && GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
	if (SideRole == 2 && bRunInActive && MaxHealth < 249.f && (!JobGM || JobGM->IsBodyCpu(this)))
	{
		bRunInActive = false;
		UE_LOG(LogNMRunIn, Log, TEXT("NMRUNIN %s (slot %d): his job is done (maximum health %.0f)"), *Row.DisplayName, Slot, MaxHealth);
	}
}

void ANMWrestler::AfterHealthChange()
{
	// func_8011CD60
	ANMReferee* Official = Referee();
	if (Condition > 0.f || Slot < 0 || Slot > 1 || !Official || RumbleMatch() || !(uint32(Official->GetRules().MatchFlags) & NMMatchType::Single))
	{
		return;
	}
	if (Official->GetRules().IsStory())
	{
		const int32 Once = 0x100 << Slot;
		if (Official->GetInterferencePending() & Once)
		{
			return;
		}
		const bool bWant = FMath::RandRange(0, 999) <= 250;
		if (bWant)
		{
			Official->AddInterference(0x10 << Slot);
		}
		Official->AddInterference(Once);
		UE_LOG(LogNMRunIn, Log, TEXT("NMRUNIN %s is at 0 health: the story's one roll (250) %s"), *Row.DisplayName, bWant ? TEXT("wants his side's run-in") : TEXT("failed"));
		return;
	}
	if (FMath::RandRange(0, 999) <= 500)
	{
		if (!(Official->GetInterferencePending() & (0x10 << Slot)))
		{
			UE_LOG(LogNMRunIn, Log, TEXT("NMRUNIN %s is at 0 health: his side wants its run-in"), *Row.DisplayName);
		}
		Official->AddInterference(0x10 << Slot);
	}
}

ANMWrestler* ANMWrestler::PartnerBody() const
{
	// func_80115000
	if (TagPartner)
	{
		return TagPartner;
	}
	if (SideRole == 0 && !(bLegal && Slot >= 0 && Slot < 2))
	{
		return nullptr;
	}
	const int32 Want = SideRole != 0 ? (Slot & 1) : (Slot | 2);
	for (ANMWrestler* B : Bodies)
	{
		if (B && B != this && B->Slot == Want && (B->SideRole != 0) == (SideRole == 0))
		{
			return B;
		}
	}
	return nullptr;
}

bool ANMWrestler::MayStayInRing() const
{
	// func_801203D0
	if (SideRole == 0 || bLegal || bGuestRef)
	{
		return true;
	}
	int32 N = 0;
	for (const ANMWrestler* B : Bodies)
	{
		if (!B || !B->bInMatch || B->bOffStage)
		{
			continue;
		}
		if (B->bLegal)
		{
			N += B->Location == ENMLocation::Floor ? 1 : 0;
		}
		else if (B->SideRole == 2)
		{
			N += B->bRunInActive ? 1 : 0;
		}
	}
	const bool bPinOrHold = (F96 & 0xC0) != 0;
	if (SideRole == 1)
	{
		return bPinOrHold || N != 0;
	}
	return bRunInActive || bPinOrHold || N != 0;
}

bool ANMWrestler::SideBodyIdle()
{
	// func_800E5EB8
	if (SideRole == 0 || Location != ENMLocation::Ring || MayStayInRing())
	{
		return false;
	}
	if (HeldObject)
	{
		ReleaseHeld(0);
	}
	SetState(ENMState::LeaveRing);
	LeaveStep = 0;
	LastAction = TEXT("leaves the ring");
	UE_LOG(LogNMRunIn, Log, TEXT("NMRUNIN %s (slot %d) may not stay in the ring: out"), *Row.DisplayName, Slot);
	StepLeaveRing();
	return true;
}

bool ANMWrestler::SideBodyApronIdle()
{
	if (SideRole == 0 || Location != ENMLocation::Apron || MayStayInRing() || !NMAnim(0x2F60))
	{
		return false;
	}
	bTransitIn = false;
	SetState(ENMState::RingTransit);
	TransitStep = 3;
	PlayAnim(NMAnim(0x2F60), false, 2);
	LastAction = TEXT("down from the apron");
	return true;
}

void ANMWrestler::StepLeaveRing()
{
	// func_8011F470
	if (LeaveStep == 0)
	{
		LeaveSide = QuadrantSide(PelvisWorld());
		LeaveStep = 1;
		return;
	}
	const FVector2D N = ANMRopes::Outward(LeaveSide);
	TurnToward(YawOfDir(N), NM::AngleToDeg(0x155));
	StepWalk(FNMPadFrame(), 0.f, false, &N);
	if (WorldCollide(1.f, 0x2u, 0, nullptr, false) & RopeBitOf(LeaveSide))
	{
		StartRingExit(LeaveSide);
	}
}
