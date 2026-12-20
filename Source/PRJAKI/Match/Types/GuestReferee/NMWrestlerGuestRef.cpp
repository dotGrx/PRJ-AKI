// The guest referee: a third, never-legal wrestler whose C-left does the official's work. His states are No Mercy's
// 0xA6..0xA9. Docs/NM_GuestReferee.md

#include "Wrestler/NMWrestler.h"

#include "Wrestler/NMAnimNotifies.h"
#include "Arena/NMCrowd.h"
#include "FX/NMMatchFX.h"
#include "Match/NMMatchRules.h"
#include "Match/NMReferee.h"
#include "Wrestler/NMWrestlerLog.h"

DEFINE_LOG_CATEGORY(LogNMGuestRef);

bool ANMWrestler::GuestRefMatch() const
{
	const ANMReferee* R = Referee();
	return R && R->GetRules().IsGuestReferee();
}

namespace
{
	bool PairOf(ANMWrestler* T, ANMWrestler*& Att, ANMWrestler*& Vic)
	{
		if (!T || !T->GetOpponent())
		{
			return false;
		}
		if (T->GetFighterState() == ENMState::HoldAttacker && T->GetOpponent()->GetFighterState() == ENMState::HoldVictim)
		{
			Att = T;
			Vic = T->GetOpponent();
			return true;
		}
		if (T->GetFighterState() == ENMState::HoldVictim && T->GetOpponent()->GetFighterState() == ENMState::HoldAttacker)
		{
			Att = T->GetOpponent();
			Vic = T;
			return true;
		}
		return false;
	}
}

bool ANMWrestler::RefNear(ANMWrestler* Body, float Reach) const
{
	if (!Body)
	{
		return false;
	}
	const FVector2D Me = PelvisWorld();
	FVector2D Centre;
	float Radius = 0.f;
	Body->LyingEllipse(Me, Centre, Radius);
	return FVector2D::Distance(Me, Centre) < Reach + Radius;
}

void ANMWrestler::StartRefState(int32 NMState)
{
	ReleaseHeld(0);
	WalkDir = -1;
	SetState(ENMState::GuestRef);
	RefState = NMState;
	RefStep = 0;
	bRefBuffered = bRefNearFall = bRefSettled = false;
	bRefKneel = false;
	bRefKnockedOff = false;
	UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s: state 0x%X (target %s)"), *Row.DisplayName, NMState, Opponent ? *Opponent->Row.DisplayName : TEXT("none"));
	RerunHandler();
}

bool ANMWrestler::StartRefWatch()
{
	ANMWrestler* Att = nullptr;
	ANMWrestler* Vic = nullptr;
	if (!PairOf(Opponent, Att, Vic) || !(RefNear(Att, 200.f) || RefNear(Vic, 200.f)))
	{
		return false;
	}
	const uint32 Rules = MatchRuleWord();
	if (Location != ENMLocation::Ring && !(Rules & NMRule::FallsAnywhere))
	{
		return false;
	}
	if (!Att->IsLegal() || !Vic->IsLegal())
	{
		return false;
	}
	const bool bPin = Att->CurMove.Continuation == 2;
	if (!bPin)
	{
		if (((Rules & NMRule::Submission) && Att->CurMove.bSubmission) || (Att->HoldBits & 0x200))
		{
			StartRefState(0xA7);
			return true;
		}
		return false;
	}
	if ((Rules & NMRule::Pinfall) || (Att->HoldBits & 0x100))
	{
		StartRefState(0xA6);
		return true;
	}
	return false;
}

bool ANMWrestler::TryGuestRefCLeft(const FNMPadFrame& Pad)
{
	// func_8013EE00: the tests in No Mercy's order; the first that fires wins
	if (!bGuestRef || !Pad.IsHeld(ENMButton::CLeft))
	{
		return false;
	}
	ANMReferee* Official = Referee();
	if (!Official || !Official->IsFighting())
	{
		return false;
	}
	// 1: every other legal body has passed out
	{
		int32 Legal = 0, Out = 0;
		for (ANMWrestler* B : Bodies)
		{
			if (B && B != this && B->IsLegal())
			{
				++Legal;
				Out += B->bHeavyDown ? 1 : 0;
			}
		}
		if (Legal > 0 && Out == Legal)
		{
			for (ANMWrestler* B : Bodies)
			{
				if (B && B != this && B->IsLegal())
				{
					B->AddLossFlags(0x200);
				}
			}
			UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s stops the match: nobody can go on"), *Row.DisplayName);
			StartRefState(0xA9);
			return true;
		}
	}
	ANMWrestler* T = Opponent;
	const bool bSame = T && SameArea();
	// 3: the stoppage; it does not need the TKO rule
	if (bSame && T->bHeavyDown && T->IsLegal() && RefNear(T, 200.f))
	{
		T->AddLossFlags(0x200);
		UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s stops the match for %s"), *Row.DisplayName, *T->Row.DisplayName);
		StartRefState(0xA9);
		return true;
	}
	// 4: a pin to count or a hold to watch
	if (bSame && StartRefWatch())
	{
		return true;
	}
	// 6: a pending foul: the fouler is disqualified
	if (T)
	{
		ANMWrestler* TT = T->Opponent;
		if ((T->Pending8C | (TT ? TT->Pending8C : 0)) & 0x3000)
		{
			ANMWrestler* Fouler = (T->Pending8C & 0x1000) ? T : (TT && (TT->Pending8C & 0x1000)) ? TT : nullptr;
			if (Fouler)
			{
				Fouler->AddLossFlags(0x400);
				Official->RingBell();
				UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s disqualifies %s"), *Row.DisplayName, *Fouler->Row.DisplayName);
			}
			StartRefState(0xA9);
			return true;
		}
	}
	// 7: one count-out count
	if ((Pad.Pressed & int32(ENMButton::CLeft)) && Official->IsCountOutOn() && Location == ENMLocation::Ring && T && T->IsLegal()
		&& (T->Location == ENMLocation::Floor || T->Location == ENMLocation::Table))
	{
		StartRefState(0xA8);
		return true;
	}
	// 8: a gesture
	if ((Location == ENMLocation::Ring || Location == ENMLocation::Floor) && (Pad.Pressed & int32(ENMButton::CLeft)))
	{
		RefGesture = Pad.IsHeld(ENMButton::DUp) || Pad.Stick.Y >= 0.5f ? 1 : Pad.IsHeld(ENMButton::DDown) || Pad.Stick.Y <= -0.5f ? 2
			: (Pad.IsHeld(ENMButton::DLeft) || Pad.IsHeld(ENMButton::DRight) || FMath::Abs(Pad.Stick.X) >= 0.5f) ? 3 : 0;
		StartRefState(0x1B);
		return true;
	}
	return false;
}

void ANMWrestler::StartRefSignal()
{
	if (bGuestRef && NMAnim(0x329F))
	{
		StartRefState(0x1B);
		RefGesture = 1;
		RefStep = 1;
		PlayNM(0x329F, 2);
	}
}

void ANMWrestler::RefEnd()
{
	bRefKneel = false;
	ApplyPosture(CommitAnimEnd(), false);
}

void ANMWrestler::StepGuestRef(const FNMPadFrame& Pad)
{
	ANMReferee* Official = Referee();
	const bool bCLeft = (Pad.Pressed & int32(ENMButton::CLeft)) != 0;
	const bool bOther = !bCLeft && ((Pad.Pressed & 0xEF3F & ~int32(ENMButton::CLeft)) != 0 || Pad.Stick.Size() >= Config->StickThreshold);
	const float Turn = NM::AngleToDeg(0xE3);
	ANMWrestler* Att = nullptr;
	ANMWrestler* Vic = nullptr;
	const bool bPair = PairOf(Opponent, Att, Vic);
	// the stomp knocks him off his count; the pin itself goes on, and his count restarts when he kneels again
	if (bRefKnockedOff && (RefState == 0xA6 || RefState == 0xA7) && RefStep != 40)
	{
		PlayNM(RefState == 0xA6 ? 0x3288 : RefBase + 4, 3);
		RefStep = 40;
		LastAction = TEXT("knocked off his count");
		UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s is knocked off his count"), *Row.DisplayName);
	}
	static const bool bProbeKneel = FParse::Param(FCommandLine::Get(), TEXT("NMRefKneelHold"));   // -NMRefKneelHold: he stays down in the wait though the pin is over
	switch (RefState)
	{
	case 0xA6:
	{
		WorldCollide(4.f, 0xFFFFEu, 0, nullptr, false);
		bRefKneel = true;
		const bool bPin = bPair && Att->CurMove.Continuation == 2;
		if (bPin)
		{
			RefVic = Vic;
		}
		const bool bPinOver = (!bPin || (Att->HoldBits & 0x1F) != 0) && !(bProbeKneel && RefStep == 3);
		const bool bBreak = bPin && (Att->HoldBits & 0x100) != 0;
		switch (RefStep)
		{
		case 40:
			if (AnimAtLastFrame()) { RefEnd(); }
			return;
		case 0:
			RefCount = 0;
			PlayNM(0x2F88, 3);
			RefStep = 1;
			return;
		case 1:
			TurnToward(YawToOpponent(), Turn);
			if (bBreak) { RefStep = 20; return; }
			if (AnimAtLastFrame()) { PlayNM(0x3285, 3); RefStep = 2; }
			return;
		case 2:
			TurnToward(YawToOpponent(), Turn);
			if (bBreak) { RefStep = 20; return; }
			if (AnimAtLastFrame()) { PlayAnim(NMAnim(0x3286), true, 3); RefStep = 3; }
			return;
		case 3:
			// a C-left press (or one buffered during the last slap) is one count
			TurnToward(YawToOpponent(), Turn);
			if (bCLeft || bRefBuffered)
			{
				bRefBuffered = false;
				if (RefCount >= 2) { PlayNM(0x328A, 3); RefStep = 5; }
				else { PlayNM(0x3289, 3, true); RefStep = 4; }
				return;
			}
			if (bOther || bPinOver)
			{
				bRefNearFall = false;
				RefStep = 30;
			}
			return;
		case 4:
			if (bPinOver)
			{
				bRefNearFall = false;
				RefStep = 30;
				return;
			}
			if (AnimFrame == 5 && !bRefCounted)
			{
				bRefCounted = true;
				++RefCount;
				if (Official)
				{
					Official->GuestPinCount(Vic, RefCount);
				}
				UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s counts %d on %s"), *Row.DisplayName, RefCount, *Vic->Row.DisplayName);
			}
			if (AnimFrame >= 5 && bCLeft)
			{
				bRefBuffered = true;
			}
			if (AnimAtLastFrame())
			{
				bRefCounted = false;
				PlayAnim(NMAnim(0x3286), true, 3);
				RefStep = 3;
			}
			return;
		case 5:
			// the wind-up for the third, 0x328A (3 f): a kick-out here is the near fall
			if (bPinOver)
			{
				bRefNearFall = true;
				RefStep = 30;
				return;
			}
			if (AnimAtLastFrame()) { PlayNM(0x328B, 3); RefStep = 6; bRefCounted = false; }
			return;
		case 6:
			// the third slap and the call, 0x328B (58 f): at frame 5 the three lands, with no test of the pin
			if (AnimFrame == 5 && !bRefCounted)
			{
				bRefCounted = true;
				RefCount = 3;
				if (bPair)
				{
					if (Official)
					{
						Official->GuestPinCount(Vic, 3);
					}
					Vic->AddLossFlags(8);
					UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s counts 3 on %s"), *Row.DisplayName, *Vic->Row.DisplayName);
				}
			}
			if (AnimAtLastFrame()) { bRefCounted = false; RefEnd(); }
			return;
		case 20:
			PlayNM(0x329C, 3);
			if (bPin)
			{
				Att->HoldBits = (Att->HoldBits & ~0x100) | 4;
				if (Official && Att->IsLegal() && Vic->IsLegal())
				{
					Official->HudRopeBreak();
				}
			}
			RefStep = 21;
			return;
		case 21:
			TurnToward(YawToOpponent(), Turn);
			if (AnimAtLastFrame()) { RefEnd(); }
			return;
		case 30:
			PlayNM(bRefNearFall ? 0x328C : 0x3287, 3);
			RefStep = 31;
			return;
		default:
			if (bRefNearFall && AnimFrame == 1 && Official)
			{
				bRefNearFall = false;
				Official->GuestCountTwo(RefVic);
			}
			if (AnimAtLastFrame()) { RefEnd(); }
			return;
		}
	}
	case 0xA7:
	{
		const bool bHold = bPair && Att->CurMove.Continuation != 2;
		const bool bHoldOver = !bHold || (Att->HoldBits & 0x3F) != 0;
		const bool bBreak = bHold && (Att->HoldBits & 0x200) != 0;
		switch (RefStep)
		{
		case 40:
			WorldCollide(4.f, 0xFFFFEu, 0, nullptr, false);
			if (AnimAtLastFrame()) { RefEnd(); }
			return;
		case 0:
			RefCount = 0;
			RefBase = (bHold && (Att->CurMove.Part2Flags & 0x800000)) ? 0x3294 : 0x328D;
			bRefKneel = RefBase == 0x328D;
			if (bBreak) { RefStep = 20; return; }
			if (bRefKneel)
			{
				PlayNM(0x2F88, 3);
				RefStep = 1;
				return;
			}
			RefStep = 1;
			[[fallthrough]];
		case 1:
			if (bBreak) { RefStep = 20; return; }
			if (!bRefKneel || AnimAtLastFrame())
			{
				PlayNM(RefBase, 3);
				RefDist = DistanceToOpponent();
				RefStep = 2;
			}
			return;
		case 2:
			if (bBreak) { RefStep = 20; return; }
			if (AnimAtLastFrame()) { PlayAnim(NMAnim(RefBase + 1), true, 3); bRefSettled = true; RefStep = 3; }
			return;
		case 3:
			if (bCLeft)
			{
				if (bBreak) { RefStep = 20; return; }
				PlayNM(RefBase + (RefCount < 2 ? 5 : 6), 3, true);
				RefStep = RefCount < 2 ? 4 : 5;
				bRefCounted = false;
				return;
			}
			if (bOther || bHoldOver)
			{
				PlayNM(RefBase + 3, 3);
				RefStep = 31;
				return;
			}
			if (RefDist < DistanceToOpponent())
			{
				Ground += FVector2D(FMath::Cos(FMath::DegreesToRadians(YawToOpponent())), FMath::Sin(FMath::DegreesToRadians(YawToOpponent()))) * 0.25f;
			}
			WorldCollide(4.f, 0xFFFFEu, 0, nullptr, false);
			return;
		case 4:
			if (bHoldOver)
			{
				PlayNM(RefBase + 3, 3);
				RefStep = 31;
				return;
			}
			if (AnimAtLastFrame())
			{
				++RefCount;
				UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s asks %s (%d)"), *Row.DisplayName, *Vic->Row.DisplayName, RefCount);
				PlayAnim(NMAnim(RefBase + 1), true, 3);
				RefStep = 3;
			}
			return;
		case 5:
			// he calls it, base + 6: at frame 1 the same as the automatic tick would have written
			if (AnimFrame == 1 && !bRefCounted && bHold)
			{
				bRefCounted = true;
				Att->HoldBits = 0x408;
				UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s calls the submission: %s gives up"), *Row.DisplayName, *Vic->Row.DisplayName);
			}
			if (AnimAtLastFrame()) { bRefCounted = false; RefEnd(); }
			return;
		case 20:
			PlayNM(bRefSettled ? RefBase + 2 : (bRefKneel ? 0x328F : 0x3296), 3);
			if (bHold)
			{
				Att->HoldBits = (Att->HoldBits & ~0x200) | 4;
				if (Official && Att->IsLegal() && Vic->IsLegal())
				{
					Official->HudRopeBreak();
				}
			}
			RefStep = 21;
			return;
		case 21:
			TurnToward(YawToOpponent(), Turn);
			if (AnimAtLastFrame()) { RefEnd(); }
			return;
		default:
			if (AnimAtLastFrame()) { RefEnd(); }
			return;
		}
	}
	case 0xA8:
		// one press, one number, and only from idle
		WorldCollide(1.f, 0x2u, 0, nullptr, false);
		if (RefStep == 0)
		{
			PlayNM(0x329B, 3);
			if (Official)
			{
				Official->GuestCountOut();
			}
			RefStep = 1;
			return;
		}
		if (RefStep == 1)
		{
			TurnToward(YawToOpponent(), Turn);
			if (AnimAtLastFrame())
			{
				if (Official && Official->IsMatchOver() && NMAnim(0x329D))
				{
					PlayNM(0x329D, 3);
					RefStep = 2;
					return;
				}
				RefEnd();
			}
			return;
		}
		if (AnimAtLastFrame()) { RefEnd(); }
		return;
	case 0xA9:
		WorldCollide(1.f, 0x2u, 0, nullptr, false);
		if (RefStep == 0)
		{
			PlayNM(0x329D, 3);
			RefStep = 1;
			return;
		}
		if (AnimAtLastFrame()) { RefEnd(); }
		return;
	default:
		WorldCollide(1.f, 0x2u, 0, nullptr, false);
		if (RefStep == 0)
		{
			PlayNM(0x329E + FMath::Clamp(RefGesture, 0, 3), 3);
			RefStep = 1;
			return;
		}
		if (AnimAtLastFrame()) { RefEnd(); }
		return;
	}
}
