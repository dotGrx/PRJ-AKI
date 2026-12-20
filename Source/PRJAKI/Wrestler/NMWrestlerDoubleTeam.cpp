// ANMWrestler: the double-team moves, three bodies (Docs/NM_DoubleTeam.md). States 0x83 leader, 0x84 joiner,
// 0x85 victim; none of the three reads the pad or a reversal.

#include "Wrestler/NMWrestler.h"
#include "Match/NMMatchTally.h"

#include "Wrestler/NMAnimNotifies.h"
#include "Animation/AnimMontage.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMDoubleTeam, Log, All);

namespace
{
	constexpr uint32 DTMaskWhole = 0xFFFFE;
	constexpr float DTDiv = 4.f;

	FVector2D DTYawDir(float Deg)
	{
		const float R = FMath::DegreesToRadians(Deg);
		return FVector2D(FMath::Cos(R), FMath::Sin(R));
	}

	const TCHAR* DTKindName(int32 Kind, bool bCatch)
	{
		return bCatch ? TEXT("double catch (0x61)") : Kind == 0x1000 ? TEXT("both in front (0xA3)") : Kind == 0x2000 ? TEXT("both behind (0xA4)")
			: TEXT("one in front, one behind (0xA5)");
	}
}

const FNMMoveRow* ANMWrestler::DoubleTeamRow(int32 Kind, bool bCatch) const
{
	// func_800EC698. An empty slot is the "(none)" placeholder, not imported: a row needs its three anims
	const FNMMoveRow* R = nullptr;
	if (bCatch)
	{
		const ANMWrestler* From = CatchOwner ? CatchOwner.Get() : this;
		R = From->FindMoveBySlot(CatchSlot + 1);
	}
	else
	{
		R = FindMoveBySlot(Kind == 0x1000 ? 0xA3 : Kind == 0x2000 ? 0xA4 : 0xA5);
	}
	return (R && R->AttackerMontage && R->ReceiverMontage && R->ThirdMontage) ? R : nullptr;
}

bool ANMWrestler::TryJoinDoubleTeam(ANMWrestler* V)
{
	// func_801269DC with a lock-up target: not the simultaneous-grab hold, a running grapple or an apron grab
	if (!V || V->State != ENMState::Grappled || V->bSimulGrab || bRunGrapple || bApronGrab)
	{
		return false;
	}
	ANMWrestler* L = V->Opponent;
	if (!L || L == this || L == V)
	{
		return false;
	}
	const ENMLocation Area = V->Location;
	if (Area == ENMLocation::Apron || L->Location != Area || Location != Area)
	{
		return false;
	}
	if (!L->HoldDraggable() || V->LockB2 >= 11)
	{
		return false;
	}
	// func_8012712C: the kind by who stands in front and who behind
	const bool bJBehind = IsBehindOpponent();
	const bool bLBehind = L->bBackGrapple;
	const int32 Kind = !bLBehind ? (!bJBehind ? 0x1000 : 0x4000) : (!bJBehind ? 0x4000 : 0x2000);
	if (!L->DoubleTeamRow(Kind, false))
	{
		// a leader whose moveset has no such move leaves the hold to its holder: no trio, and no second lock-up on the held man
		UE_LOG(LogNMDoubleTeam, Log, TEXT("NMDT %s's grab at %s (held by %s): %s's moveset has no %s with three anims - no double team"), *Row.DisplayName,
			*V->Row.DisplayName, *L->Row.DisplayName, *L->Row.DisplayName, DTKindName(Kind, false));
		return false;
	}
	bTeamBehind = bJBehind;
	L->bTeamBehind = bLBehind;
	// func_80127214: NM's angle grows the other way round from the port's yaw
	const bool bSide = FMath::FindDeltaAngleDegrees(L->Facing, Facing) < 0.f;
	L->bTeamSideB = bSide;
	bTeamSideB = !bSide;
	StartDoubleTeam(L, this, V, Kind, false);
	return true;
}

void ANMWrestler::StartDoubleTeam(ANMWrestler* L, ANMWrestler* J, ANMWrestler* V, int32 Kind, bool bCatch)
{
	for (ANMWrestler* X : { L, J, V })
	{
		X->TeamLeader = L;
		X->TeamJoiner = J;
		X->TeamVictim = V;
		X->TeamKind = Kind;
		X->bTeamCatch = bCatch;
		X->TeamStep = 0;
		X->TeamSlideCount = 0;
	}
	V->TeamSavedBase = V->Ground;
	L->Opponent = V;
	J->Opponent = V;
	V->Opponent = L;
	V->CreditSlot = L->Slot;
	L->SetState(ENMState::DoubleTeamLead, ENMSet::Next);
	J->SetState(ENMState::DoubleTeamJoin, ENMSet::Next);
	V->SetState(ENMState::DoubleTeamVictim, ENMSet::Next);
	L->bRanThisUpdate = J->bRanThisUpdate = V->bRanThisUpdate = true;
	L->bPairLeader = true;
	J->bPairLeader = V->bPairLeader = false;
	L->LastAction = FString::Printf(TEXT("double team: %s"), DTKindName(Kind, bCatch));
	J->LastAction = TEXT("double team: joins in");
	V->LastAction = TEXT("double teamed");
	UE_LOG(LogNMDoubleTeam, Log, TEXT("NMDT start %s: leader %s (slot %d, side %s%s), joiner %s (slot %d, side %s%s), victim %s (slot %d, B2 %d) at update %d"),
		DTKindName(Kind, bCatch), *L->Row.DisplayName, L->Slot, L->bTeamSideB ? TEXT("8000") : TEXT("10000"), L->bTeamBehind ? TEXT(", behind") : TEXT(""),
		*J->Row.DisplayName, J->Slot, J->bTeamSideB ? TEXT("8000") : TEXT("10000"), J->bTeamBehind ? TEXT(", behind") : TEXT(""), *V->Row.DisplayName, V->Slot,
		V->LockB2, J->CurrentUpdate);
}

FVector2D ANMWrestler::DoubleTeamPoint(const FVector2D& P, float VFacing) const
{
	// func_8012E374: z along his facing, x to the side; under the drawn-space render NM's local +x is the port's YawDir(facing - 90)
	return P + DTYawDir(VFacing) * TeamOffset.Y + DTYawDir(VFacing + (NM::DrawSpace() ? -90.f : 90.f)) * TeamOffset.X;
}

void ANMWrestler::DoubleTeamPlace(ANMWrestler* V)
{
	// func_8012A114 (each attacker's step 0)
	float X = 0.f, Z = 0.f;
	int32 A = 0;
	if (TeamKind == 0x1000)
	{
		Z = bTeamCatch ? 100.f : 80.f;
		X = bTeamSideB ? -50.f : 50.f;
		A = bTeamSideB ? 0x6AB : 0x955;
	}
	else if (TeamKind == 0x2000)
	{
		Z = -80.f;
		X = bTeamSideB ? 50.f : -50.f;
		A = bTeamSideB ? -0x155 : 0x155;
	}
	else
	{
		Z = bTeamBehind ? -80.f : 80.f;
		A = bTeamBehind ? 0 : 0x800;
	}
	TeamOffset = FVector2D(X, Z);
	const float VFacing = V ? V->Facing : Facing;
	TeamTargetFacing = FRotator::NormalizeAxis(VFacing - NM::AngleToDeg(A));
	const FVector2D T = DoubleTeamPoint(V ? V->PosedPelvis : PosedPelvis, VFacing);
	const FVector2D My = PosedPelvis + (Ground - BeginGround);
	PrevGround += My - Ground;
	Ground = My;
	TeamSlideVel = (T - Ground) / 10.f;
	const int32 D = FMath::RoundToInt(FMath::FindDeltaAngleDegrees(Facing, TeamTargetFacing) * (4096.f / 360.f));
	TeamTurn = float(D / 10) * (360.f / 4096.f);
	TeamSlideCount = 0;
}

bool ANMWrestler::DoubleTeamSlide(ANMWrestler* V)
{
	// func_8012A308
	if (TeamSlideCount > 9)
	{
		// the 11th call: put exactly on the spot from the victim's saved base, the posed joints moved with it
		Facing = TeamTargetFacing;
		Ground = DoubleTeamPoint(V ? V->TeamSavedBase : Ground, V ? V->Facing : Facing);
		return true;
	}
	Ground += TeamSlideVel;
	Vel288 = TeamSlideVel;
	Facing = FRotator::NormalizeAxis(Facing + TeamTurn);
	// the push moves me twice (NM passes me as p1 and p2)
	const FVector2D Before = Ground;
	WorldCollide(DTDiv, DTMaskWhole, 0, nullptr, false);
	const FVector2D Push = Ground - Before;
	if (!Push.IsZero())
	{
		Ground += Push;
		if (ANMWrestler* Other = State == ENMState::DoubleTeamLead ? TeamJoiner.Get() : TeamLeader.Get())
		{
			Other->Ground += Push;
		}
		if (V)
		{
			V->TeamSavedBase += Push;
		}
	}
	++TeamSlideCount;
	return false;
}

void ANMWrestler::DoubleTeamCollide(ANMWrestler* P2, ENMState S2, ANMWrestler* P3, ENMState S3)
{
	// func_8012CA7C: the partners count only in their trio states; with either the push drags both
	ANMWrestler* A = (P2 && P2->State == S2) ? P2 : nullptr;
	ANMWrestler* B = (P3 && P3->State == S3) ? P3 : nullptr;
	const FVector2D Before = Ground;
	WorldCollide(DTDiv, DTMaskWhole, 0, nullptr, false);
	const FVector2D Push = Ground - Before;
	if ((A || B) && !Push.IsZero())
	{
		int32 Cutoff = 255;
		NMNotifies::FindEvent(CurAnim, ENMEvent::PairPush, Cutoff);
		if (AnimFrame <= Cutoff)
		{
			if (A) { A->Ground += Push; }
			if (B) { B->Ground += Push; }
		}
	}
}

void ANMWrestler::StepDoubleTeamLead()
{
	// func_800EA574
	ANMWrestler* V = TeamVictim;
	ANMWrestler* J = TeamJoiner;
	switch (TeamStep)
	{
	case 0:
	{
		const FNMMoveRow* Move = DoubleTeamRow(TeamKind, bTeamCatch);
		if (!V || !Move)
		{
			UE_LOG(LogNMDoubleTeam, Error, TEXT("%s: double team without its victim or move: back to 0x30"), *Row.DisplayName);
			ApplyPosture(1, false);
			return;
		}
		if (PendingTurn != 0.f)
		{
			Facing = FRotator::NormalizeAxis(Facing + PendingTurn);
			PrevFacing = Facing;
			PendingTurn = 0.f;
		}
		DoubleTeamPlace(V);
		// func_800EC698: slot 0xA3 / 0xA4 / 0xA5 of my own moveset, or the catch slot + 1 from the moveset that loaded it
		CurMove = *Move;
		const bool bK1 = (TeamKind & 0x3000) ? bTeamSideB : bTeamBehind;
		PlayAnim(bK1 ? Move->ReceiverMontage.Get() : Move->AttackerMontage.Get(), false, 2);
		NMTally::CountHit(this, V, 0);
		TeamStep = 1;
		UE_LOG(LogNMDoubleTeam, Log, TEXT("NMDT lead %s: %s k%d %s (%d f), from (%.1f,%.1f) to offset (%.0f,%.0f) of %s, facing %.1f -> %.1f"), *Row.DisplayName,
			*CurMove.MoveName, bK1 ? 1 : 0, *GetNameSafe(CurAnim), AnimLengthFrames(CurAnim), Ground.X, Ground.Y, TeamOffset.X, TeamOffset.Y, *V->Row.DisplayName, Facing, TeamTargetFacing);
	}
		[[fallthrough]];
	case 1:
		if (DoubleTeamSlide(V))
		{
			TeamStep = 2;
			UE_LOG(LogNMDoubleTeam, Log, TEXT("NMDT lead %s snapped at (%.1f,%.1f) facing %.1f, update %d"), *Row.DisplayName, Ground.X, Ground.Y, Facing, CurrentUpdate);
		}
		return;
	case 2:
		DoubleTeamCollide(V, ENMState::DoubleTeamVictim, J, ENMState::DoubleTeamJoin);
		BreakTableAtDamageFrame();
		if (AnimA2() <= 1)
		{
			const int32 P = CommitAnimEnd();
			bPairLeader = false;
			UE_LOG(LogNMDoubleTeam, Log, TEXT("NMDT lead %s ends (posture %d) at update %d"), *Row.DisplayName, P, CurrentUpdate);
			ApplyPosture(P >= 0 ? P : 1, false);
		}
		return;
	default:
		return;
	}
}

void ANMWrestler::StepDoubleTeamJoin()
{
	// func_800EA6E4: the leader's move, k by my own side
	ANMWrestler* V = TeamVictim;
	ANMWrestler* L = TeamLeader;
	switch (TeamStep)
	{
	case 0:
	{
		UAnimMontage* Anim = nullptr;
		const bool bK1 = (TeamKind & 0x3000) ? bTeamSideB : bTeamBehind;
		if (L)
		{
			Anim = bK1 ? L->CurMove.ReceiverMontage.Get() : L->CurMove.AttackerMontage.Get();
		}
		if (!V || !Anim)
		{
			UE_LOG(LogNMDoubleTeam, Error, TEXT("%s: double team without its victim or the leader's move: back to 0x30"), *Row.DisplayName);
			ApplyPosture(1, false);
			return;
		}
		if (PendingTurn != 0.f)
		{
			Facing = FRotator::NormalizeAxis(Facing + PendingTurn);
			PrevFacing = Facing;
			PendingTurn = 0.f;
		}
		DoubleTeamPlace(V);
		PlayAnim(Anim, false, 2);
		NMTally::CountHit(this, V, 0);
		TeamStep = 1;
		UE_LOG(LogNMDoubleTeam, Log, TEXT("NMDT join %s: k%d %s (%d f), from (%.1f,%.1f) to offset (%.0f,%.0f), facing %.1f -> %.1f"), *Row.DisplayName, bK1 ? 1 : 0,
			*GetNameSafe(CurAnim), AnimLengthFrames(CurAnim), Ground.X, Ground.Y, TeamOffset.X, TeamOffset.Y, Facing, TeamTargetFacing);
	}
		[[fallthrough]];
	case 1:
		if (DoubleTeamSlide(V))
		{
			TeamStep = 2;
			UE_LOG(LogNMDoubleTeam, Log, TEXT("NMDT join %s snapped at (%.1f,%.1f) facing %.1f, update %d"), *Row.DisplayName, Ground.X, Ground.Y, Facing, CurrentUpdate);
		}
		return;
	case 2:
		DoubleTeamCollide(V, ENMState::DoubleTeamVictim, L, ENMState::DoubleTeamLead);
		BreakTableAtDamageFrame();
		if (AnimA2() <= 1)
		{
			const int32 P = CommitAnimEnd();
			bPairLeader = false;
			ApplyPosture(P >= 0 ? P : 1, false);
			const float Gain = L ? L->CurMove.SpiritAttacker : 0.f;
			ChangeSpirit(Gain, true);
			UE_LOG(LogNMDoubleTeam, Log, TEXT("NMDT join %s ends (posture %d), spirit %+.0f -> %.0f, update %d"), *Row.DisplayName, P, Gain, Spirit, CurrentUpdate);
		}
		return;
	default:
		return;
	}
}

void ANMWrestler::StepDoubleTeamVictim()
{
	// func_800EA814
	ANMWrestler* L = TeamLeader;
	ANMWrestler* J = TeamJoiner;
	switch (TeamStep)
	{
	case 0:
	{
		UAnimMontage* K2 = L ? L->CurMove.ThirdMontage.Get() : nullptr;
		if (!K2)
		{
			UE_LOG(LogNMDoubleTeam, Error, TEXT("%s: double teamed without the leader's k2: back to 0x30"), *Row.DisplayName);
			ApplyPosture(1, true);
			return;
		}
		const FVector2D P = PosedPelvis + (Ground - BeginGround);
		PrevGround += P - Ground;
		Ground = P;
		PlayAnim(K2, false, 0);
		TeamSavedBase = Ground;
		TeamStep = 1;
		UE_LOG(LogNMDoubleTeam, Log, TEXT("NMDT victim %s: k2 %s (%d f) at (%.1f,%.1f) facing %.1f, update %d"), *Row.DisplayName, *GetNameSafe(CurAnim), AnimLengthFrames(CurAnim), Ground.X, Ground.Y,
			Facing, CurrentUpdate);
		return;
	}
	case 1:
	{
		DoubleTeamCollide(L, ENMState::DoubleTeamLead, J, ENMState::DoubleTeamJoin);
		BreakTableAtDamageFrame();
		if (AnimA2() > 1)
		{
			return;
		}
		// func_8012F660(ctl, 0x7A00)
		const float Before = Condition;
		if (L)
		{
			ApplyHit(L, L->CurMove, false);
		}
		const int32 P = CommitAnimEnd();
		bPairLeader = false;
		UE_LOG(LogNMDoubleTeam, Log, TEXT("NMDT victim %s ends (posture %d): %s's %s, health %.0f -> %.0f, update %d"), *Row.DisplayName, P,
			L ? *L->Row.DisplayName : TEXT("-"), L ? *L->CurMove.MoveName : TEXT("-"), Before, Condition, CurrentUpdate);
		if (L && TryKnockOut(L, L->CurMove, 2, P))
		{
			return;
		}
		ApplyPosture(P >= 0 ? P : 20, true);
		return;
	}
	default:
		return;
	}
}

bool ANMWrestler::DoubleTeamOff()
{
	// -NMNoDoubleTeam
	static const bool bOff = FParse::Param(FCommandLine::Get(), TEXT("NMNoDoubleTeam"));
	return bOff;
}

bool ANMWrestler::TryDoubleCatch()
{
	if (DoubleTeamOff())
	{
		return false;
	}
	// func_801260A4: O = my target, running, no object in hand
	ANMWrestler* O = Opponent;
	if (bStrikeLatch || !O || !O->IsRunFlag() || O->HeldObject || Bodies.Num() <= 2)
	{
		return false;
	}
	int32 N = 0;
	bool bMe = false;
	ANMWrestler* Other = nullptr;
	for (ANMWrestler* B : Bodies)
	{
		if (!B || B == O || B->Opponent != O || !B->bInMatch)
		{
			continue;
		}
		if (O->Location == ENMLocation::Apron || B->Location != O->Location)
		{
			continue;
		}
		if (B->State != ENMState::GrappleStart || B->bStrikeLatch)
		{
			continue;
		}
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(O->Facing, B->Facing)) <= NM::AngleToDeg(0x600))
		{
			continue;
		}
		if (FVector2D::Distance(Ground, B->Ground) >= 180.f)
		{
			continue;
		}
		++N;
		if (B == this)
		{
			bMe = true;
		}
		else
		{
			Other = B;
		}
	}
	if (!bMe || N < 2 || !Other)
	{
		return false;
	}
	// the earlier presser leads; both load slot 0x60 from HIS moveset
	ANMWrestler* Lead = GrappleStartD0 < Other->GrappleStartD0 ? Other : this;
	ANMWrestler* Sec = Lead == this ? Other : this;
	const FNMMoveRow* Reach = Lead->FindMoveBySlot(0x60);
	const FNMMoveRow* Throw = Lead->FindMoveBySlot(0x61);
	if (!Reach || !Reach->AttackerMontage || !Reach->ReceiverMontage || !Throw || !Throw->AttackerMontage || !Throw->ReceiverMontage || !Throw->ThirdMontage)
	{
		static TSet<FString> Said;
		if (!Said.Contains(Lead->Row.DisplayName))
		{
			Said.Add(Lead->Row.DisplayName);
			UE_LOG(LogNMDoubleTeam, Log, TEXT("NMDT %s and %s at the runner %s: %s's moveset has no slot 0x60 / 0x61 with its anims - no double catch"),
				*Lead->Row.DisplayName, *Sec->Row.DisplayName, *O->Row.DisplayName, *Lead->Row.DisplayName);
		}
		return false;
	}
	const bool bSide = FMath::FindDeltaAngleDegrees(Lead->Facing, Sec->Facing) < 0.f;
	Lead->bTeamSideB = bSide;
	Sec->bTeamSideB = !bSide;
	for (ANMWrestler* X : { Lead, Sec })
	{
		X->bDoubleCatch = true;
		X->CatchPartner = X == Lead ? Sec : Lead;
		X->CatchOwner = Lead;
		X->CatchSlot = 0x60;
		X->CurMove = *Reach;
		X->WalkDir = -1;
		X->RunVel = FVector2D::ZeroVector;
		X->bTeamBehind = false;
		X->SetState(ENMState::CatchAttempt, ENMSet::Same);
		X->PlayAnim(X->bTeamSideB ? Reach->ReceiverMontage.Get() : Reach->AttackerMontage.Get(), false, 3);
		X->LastAction = FString::Printf(TEXT("double catch: %s"), *Reach->MoveName);
	}
	UE_LOG(LogNMDoubleTeam, Log, TEXT("NMDT double catch at %s: %s (D0 %d, side %s) and %s (D0 %d, side %s), update %d"), *O->Row.DisplayName, *Lead->Row.DisplayName,
		Lead->GrappleStartD0, Lead->bTeamSideB ? TEXT("8000") : TEXT("10000"), *Sec->Row.DisplayName, Sec->GrappleStartD0, Sec->bTeamSideB ? TEXT("8000") : TEXT("10000"),
		CurrentUpdate);
	return true;
}
