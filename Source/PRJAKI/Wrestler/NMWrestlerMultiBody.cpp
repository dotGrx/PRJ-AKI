// Rules for matches of more than two bodies: targets, the hit search, the body push and the stomp.

#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMWrestlerLog.h"

#include "Wrestler/NMAnimNotifies.h"
#include "Match/NMMatchRules.h"
#include "Match/NMReferee.h"
#include "Match/NMMatchTally.h"

ANMWrestler* ANMWrestler::Acting = nullptr;

void ANMWrestler::LinkPair()
{
	// func_800EB824
	if (Bodies.Num() <= 2 || !Acting)
	{
		return;
	}
	if (this == Acting)
	{
		if (Opponent && Opponent->Opponent != this)
		{
			UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW pair: %s (acting) takes %s, who targeted %s"), *Row.DisplayName, *Opponent->Row.DisplayName,
				Opponent->Opponent ? *Opponent->Opponent->Row.DisplayName : TEXT("nobody"));
			Opponent->Opponent = this;
		}
	}
	else if (Opponent != Acting)
	{
		UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW pair: %s (slot %d) is taken by %s (slot %d); he targeted slot %d"), *Row.DisplayName, Slot, *Acting->Row.DisplayName, Acting->Slot,
			Opponent ? Opponent->Slot : -1);
		Opponent = Acting;
	}
}

bool ANMWrestler::TryTargetSwitch(const FNMPadFrame& Pad)
{
	// func_800EC484: C-right picks the nearest other body; the referee counts.
	if (Bodies.Num() <= 2 || !(Pad.Pressed & int32(ENMButton::CRight)))
	{
		return false;
	}
	ANMWrestler* Best = nullptr;
	float BestD = TNumericLimits<float>::Max();
	const FVector2D Me = PelvisWorld();
	const int32 Prefer = SwitchPreferSlot;
	SwitchPreferSlot = -1;
	if (Prefer >= 0)
	{
		for (ANMWrestler* B : Bodies)
		{
			if (B && B != this && B != Opponent && B->bInMatch && B->Slot == Prefer)
			{
				Opponent = B;
				UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s targets %s"), *Row.DisplayName, *B->Row.DisplayName);
				return true;
			}
		}
	}
	for (ANMWrestler* B : Bodies)
	{
		if (!B || B == this || B == Opponent || !B->bInMatch || B == PartnerBody() || B->IsOffStage())
		{
			continue;   // A single's second or run-in and his side's man never pick each other.
		}
		const float D = FVector2D::Distance(Me, B->PelvisWorld());
		if (D < BestD)
		{
			BestD = D;
			Best = B;
		}
	}
	if (!Best)
	{
		return false;
	}
	Opponent = Best;
	UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s targets %s"), *Row.DisplayName, *Best->Row.DisplayName);
	return true;
}

bool ANMWrestler::HitCandidate(int32 Mode, const ANMWrestler* B, int32 MyArea) const
{
	// func_80120D98
	(void)Mode;
	(void)MyArea;
	return B && B != this && B->bInMatch && !B->IsHidden() && !(B->F80 & 1);
}

bool ANMWrestler::FindBodyHit(int32 Mode, TFunctionRef<bool()> Test, int32 MyArea, bool bKeepFound)
{
	// A dive does not change its diver's target, so the target is put back.
	if (Opponent && Test())
	{
		return true;
	}
	if (Bodies.Num() <= 2 || !Opponent)
	{
		return false;
	}
	HitKeepTarget = Opponent;
	bool bHit = false;
	for (ANMWrestler* B : Bodies)
	{
		if (B == HitKeepTarget || !HitCandidate(Mode, B, MyArea))
		{
			continue;
		}
		Opponent = B;
		if (Test())
		{
			bHit = true;
			UE_LOG(LogNMRumble, Log, TEXT("NMHIT %s's dive (mode %d) lands on %s, not on its target %s"), *Row.DisplayName, Mode, *B->Row.DisplayName, *HitKeepTarget->Row.DisplayName);
			break;
		}
	}
	if (!(bHit && bKeepFound))
	{
		EndBodyHit(false);
	}
	return bHit;
}

void ANMWrestler::EndBodyHit(bool bPairStarted)
{
	if (HitKeepTarget && !bPairStarted)
	{
		Opponent = HitKeepTarget;
	}
	HitKeepTarget = nullptr;
}

void ANMWrestler::BodyPushAll(float Divisor)
{
	ANMWrestler* const Keep = Opponent;
	for (ANMWrestler* B : Bodies)
	{
		if (B && B != this && B->bInMatch && !B->IsHidden())
		{
			PushAgainst(B, Divisor);
		}
	}
	Opponent = Keep;
}

bool ANMWrestler::TryStomp(bool bRun)
{
	// No rule, legal or weapon test.
	ANMWrestler* T = Opponent;
	if (!T || !SameArea() || !(T->IsRefKneeling() || (T->GetF80() & 0x240) == 0x40))
	{
		return false;
	}
	const FVector2D Me = PelvisWorld();
	FVector2D Centre;
	float Radius = 0.f;
	T->LyingEllipse(Me, Centre, Radius);
	if (FVector2D::Distance(Me, Centre) >= (bRun ? 180.f : 120.f) + Radius
		|| FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, FMath::RadiansToDegrees(FMath::Atan2(Centre.Y - Me.Y, Centre.X - Me.X)))) >= NM::AngleToDeg(0x200))
	{
		return false;
	}
	// Looked up before the state changes.
	UAnimMontage* Anim = nullptr;
	if (HeldObject)
	{
		Anim = NMAnim(0x30CE + 5 * FMath::Max(0, HeldClass()));
	}
	else
	{
		if (const FNMMoveRow* StompRow = FindMoveBySlot(bRun ? 0xDF : 0xDE))
		{
			Anim = StompRow->AttackerMontage.Get();
			CurMove = *StompRow;
		}
		if (UAnimMontage* Own = BaseAnim(bRun ? TEXT("StompRun") : TEXT("Stomp")))
		{
			Anim = Own;
		}
	}
	if (!Anim)
	{
		return false;
	}
	WalkDir = -1;
	RunVel = FVector2D::ZeroVector;
	bStompRun = bRun;
	StompStep = 1;
	SetState(ENMState::Stomp);
	PlayAnim(Anim, false, 3);
	LastAction = FString::Printf(TEXT("stomp at %s"), *T->Row.DisplayName);
	UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s: state 0x%X, the stomp at %s (%s)"), *Row.DisplayName, bRun ? 0x2A : 0x29, *T->Row.DisplayName, *GetNameSafe(Anim));
	return true;
}

void ANMWrestler::StepStomp()
{
	// No distance, height or facing test; it only sets a flag.
	if (StompStep == 1 && Notes.In(ENMWindow::Active))
	{
		const bool bAtReferee = Opponent && Opponent->bGuestRef;
		TArray<ANMWrestler*> Candidates;
		if (Opponent)
		{
			Candidates.Add(Opponent);
		}
		for (ANMWrestler* B : Bodies)
		{
			if (B && B != this && B != Opponent)
			{
				Candidates.Add(B);
			}
		}
		for (ANMWrestler* B : Candidates)
		{
			const uint16 F = B->GetF80();
			if (bAtReferee)
			{
				// When the first candidate is not a kneeling referee, the hit is spent on nothing.
				if (F & 0xD)
				{
					continue;
				}
				if (B->IsRefKneeling())
				{
					NMTally::CountHit(this, Opponent, 0);
					B->bRefKnockedOff = true;
					UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s's stomp lands on the kneeling %s"), *Row.DisplayName, *B->Row.DisplayName);
				}
			}
			else
			{
				if ((F & 0x205) || !(F & 0x100) || !B->bInMatch || B->IsHidden())
				{
					continue;
				}
				NMTally::CountHit(this, Opponent, 0);   // Counted against my target, not the body found.
				ANMWrestler* Att = (F & 0x40) ? B : B->Opponent.Get();
				if (Att && Att->State == ENMState::HoldAttacker)
				{
					Att->HoldBits |= 0x10;
					UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s's stomp breaks up %s's %s"), *Row.DisplayName, *Att->Row.DisplayName,
						Att->CurMove.Continuation == 2 ? TEXT("cover") : TEXT("hold"));
				}
				else if (Att && Att == B && Att->State == ENMState::BackCarry && Att->BackStep == 2)
				{
					Att->Back9C |= 4;
					Att->BackHitter = this;
					Att->BackHitRecord = CurMove;
					UE_LOG(LogNMGuestRef, Log, TEXT("NMREFW %s's stomp hits %s, who holds a man up"), *Row.DisplayName, *Att->Row.DisplayName);
				}
			}
			StompStep = 2;
			break;
		}
	}
	WorldCollide(2.f, 0x60CEu, 0, nullptr, false);
	if (AnimAtLastFrame())
	{
		ApplyPosture(CommitAnimEnd(), false);
	}
}
