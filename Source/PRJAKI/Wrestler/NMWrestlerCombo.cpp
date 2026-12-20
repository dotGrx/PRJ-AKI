// VPW2's grapple combo, which No Mercy dropped, and WCW/nWo Revenge's rules for it (Docs/PRJAKI_ShootFighting.md, Docs/VPW2_GrappleCombo.md).
// P strikes with B + D-pad or ends with an A finisher; S guesses each strike's direction to block or reverse it.

#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMMoveTuningData.h"
#include "Core/NMTableAsset.h"

#include "Wrestler/NMAnimNotifies.h"
#include "Arena/NMProps.h"
#include "Animation/AnimMontage.h"
#include "Misc/ScopeExit.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMCombo, Log, All);

namespace
{
	struct FComboTTables
	{
		int32 ComboGuessChance[6] = {};
	};
	/** UNMMoveTuningData in the shapes this file's code reads, made again when the asset changes (game thread only). */
	const FComboTTables& ComboT()
	{
		static TNMTableCache<FComboTTables> Cache;
		return Cache.Get([](FComboTTables& T)
		{
			const UNMMoveTuningData& D = UNMMoveTuningData::Get();
			(void)D;
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Clips = [](const TArray<TSoftObjectPtr<UAnimMontage>>& L, int32* Out, int32 N, int32 Less) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I].IsNull() ? 0 : NMMoveTuning::AnimId(L[I]) - Less; } };
			(void)Ints; (void)Floats; (void)Clips;
			Ints(D.ComboGuessChance, T.ComboGuessChance, 6);
		});
	}
}

namespace
{
	constexpr int32 ComboDirMask[5] = { 0, 0x800, 0x100, 0x400, 0x200 };    // D_80152DF0: none, up, right, down, left
	// Both sides are pushed against the ring every frame, the partner dragged by the same push.
	constexpr float ComboPushDiv = 2.f;
	constexpr uint32 ComboPushMask = 0xFFFFE;

	// Test switch: the defender's read of every guessable strike; -1 leaves it to -NMComboDefend.
	TAutoConsoleVariable<int32> CVarComboDefend(TEXT("nm.ComboDefend"), -1,
		TEXT("Probe: 1 = every guessable combo strike is read and blocked, 2 = read and reversed where VPW2 allows, 3 = never read, 0 = the pad decides, -1 = -NMComboDefend"));

	FVector2D CYawDir(float Deg)
	{
		const float R = FMath::DegreesToRadians(Deg);
		return FVector2D(FMath::Cos(R), FMath::Sin(R));
	}

	bool ComboRoll(int32 PerMille)
	{
		return PerMille > 0 && FMath::RandRange(0, 999) <= PerMille;
	}

	/** Test switch (nm.ComboDefend, else -NMComboDefend=block|reverse): 1 block, 2 reverse, 3 never, 0 the pad. */
	int32 ComboDefendProbe()
	{
		static const int32 DefendSwitch = []() { FString V; FParse::Value(FCommandLine::Get(), TEXT("NMComboDefend="), V); return V == TEXT("block") ? 1 : V == TEXT("reverse") ? 2 : 0; }();
		return CVarComboDefend.GetValueOnGameThread() >= 0 ? CVarComboDefend.GetValueOnGameThread() : DefendSwitch;
	}

	/** Revenge's finisher reversal chance by the defender's Spirit (D_800E3808). */
	int32 RevengeFinishReversalChance(int32 Spirit)
	{
		return Spirit >= 100 ? 500 : Spirit >= 81 ? 333 : Spirit >= 61 ? 250 : Spirit >= 31 ? 125 : Spirit >= 11 ? 62 : 31;
	}
}

bool ANMWrestler::CanStartCombo() const
{
	// B, not from behind, standing; a strong lock-up for a combo fighter, or any for a shoot fighter.
	return Row.Combo.IsSet() && !bBackGrapple && !bCornerGrapple && !bApronGrapple && !bApronAttack && Opponent
		&& (IsShootFighter() || ((Row.FighterType == ENMFighterType::Combo || IsRevengeCombo()) && bStrongGrapple))
		&& const_cast<ANMWrestler*>(this)->ResolveAnim(Row.Combo.EntryAttacker) != nullptr;
}

void ANMWrestler::StartCombo()
{
	ANMWrestler* V = Opponent;
	ShootStep = V->ShootStep = 0;
	ComboBits = V->ComboBits = 0;
	ComboLatched = 0;
	bComboEnder = bComboFinal = false;
	V->bComboFinishArmed = V->bComboFinishTried = false;
	ComboRevAlignLeft = V->ComboRevAlignLeft = 0;
	bExactChain = V->bExactChain = false;
	WalkDir = V->WalkDir = -1;
	SetState(ENMState::ComboAttacker, ENMSet::Pair);
	V->SetState(ENMState::ComboVictim, ENMSet::Pair);
	LastAction = TEXT("combo");
	V->LastAction = TEXT("in a combo");
	UE_LOG(LogNMCombo, Log, TEXT("NMCOMBO %s starts a combo on %s"), *Row.DisplayName, *V->Row.DisplayName);
}

void ANMWrestler::ComboLatch(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// func3_8010CA04: the buttons and the held D-pad are read at the selection.
	ComboLatchDir = DPadBits(Pad, CameraYawDeg) & 0xF00;
	if (bSpecialAtAttempt && AnalogDeflected(Pad) && FindMoveBySlot(0x46))
	{
		ComboLatched = 3;
	}
	else if (Pad.WasPressed(ENMButton::A) || Pad.WasPressed(ENMButton::B))
	{
		const bool bAB = (Pad.IsHeld(ENMButton::A) || Pad.WasPressed(ENMButton::A)) && (Pad.IsHeld(ENMButton::B) || Pad.WasPressed(ENMButton::B));
		ComboLatched = bSpecialAtAttempt && bAB ? 4 : Pad.WasPressed(ENMButton::A) ? 1 : 2;
	}
}

const FNMMoveRow* ANMWrestler::ComboFinishMove() const
{
	if (ComboSpecial == 2)
	{
		return Opponent ? Opponent->FindMoveBySlot(0x46) : nullptr;
	}
	return FindMoveBySlot(ComboSlot);
}

const FNMMoveRow* ANMWrestler::ComboReversalRecord(const ANMWrestler* Striker) const
{
	// The reversal is slot + 1 + class, the class from the reverser's style.
	const FNMComboStrike* S = Striker->Row.Combo.Strikes.FindByPredicate([Striker](const FNMComboStrike& X) { return X.Slot == Striker->ComboSlot; });
	if (!S || S->ReversalClass.Num() == 0 || !Props)
	{
		return nullptr;
	}
	const int32 Class = S->ReversalClass[FMath::Clamp(Row.CounterStyle, 0, S->ReversalClass.Num() - 1)];
	if (!S->ReversalRecords.IsValidIndex(Class) || S->ReversalRecords[Class].IsNone())
	{
		return nullptr;
	}
	return Props->NamedRecord(*S->ReversalRecords[Class].ToString());
}

void ANMWrestler::ComboEnd()
{
	const int32 P = CommitAnimEnd();
	ApplyPosture(P >= 0 ? P : 1, State == ENMState::ComboVictim);
}

void ANMWrestler::StepComboAttacker(const FNMPadFrame& Pad, float CameraYawDeg)
{
	ANMWrestler* V = Opponent;
	if (!V || V->State != ENMState::ComboVictim)
	{
		if (!V || !AnimAtLastFrame())
		{
			if (!V)
			{
				SetState(ENMState::Recover);
			}
			return;
		}
		ComboEnd();
		return;
	}
	F80 |= 1;
	// The port pushes after the move, not before it, so the approach never shows a frame through the ropes.
	ON_SCOPE_EXIT
	{
		if (State == ENMState::ComboAttacker && Opponent && Opponent->State == ENMState::ComboVictim)
		{
			WorldCollide(ComboPushDiv, ComboPushMask, 0, Opponent, false);
		}
	};
	const FNMComboData& C = Row.Combo;
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		switch (ShootStep)
		{
		case 0:
			ComboCount = IsSpecial() ? 10 : 6;
			PlayAnim(ResolveAnim(C.EntryAttacker), false, 3);
			ShootStep = 1;
			return;
		case 1:
			if (AnimAtLastFrame())
			{
				ShootStep = 2;
				continue;
			}
			return;
		case 2:
			PlayAnim(ResolveAnim(C.IdleAttacker), false, 3);
			ShootStep = 3;
			[[fallthrough]];
		case 3:
		{
			if (ComboBits & 1)
			{
				ComboBits &= ~1;
				ShootStep = 4;
				continue;
			}
			ComboLatched = 0;
			ComboLatch(Pad, CameraYawDeg);
			if (ComboLatched)
			{
				ShootStep = 4;
				continue;
			}
			if (AnimAtLastFrame())
			{
				LastAction = TEXT("combo: timed out");
				V->ShootStep = 3;
				ComboEnd();
			}
			return;
		}
		case 4:
		{
			const int32 D = ComboLatchDir;
			ComboSpecial = 0;
			if (ComboLatched == 3 || ComboLatched == 4 || ComboLatched == 1)
			{
				ComboSpecial = ComboLatched == 3 ? 1 : ComboLatched == 4 ? 2 : 0;
				// Revenge: left and right count as none.
				const int32 Side = C.Rules == ENMComboRules::Revenge ? 0 : (D & 0x300);
				ComboSlot = ComboSpecial ? 0x46 : (D & 0x800) ? 35 : (D & 0x400) ? 40 : Side ? 30 : 25;
				ComboCode = (D & 0x800) ? 1 : (D & 0x400) ? 3 : Side ? 2 : 0;
				if (!ComboFinishMove())
				{
					V->ShootStep = 3;
					ComboEnd();
					return;
				}
				const FVector2D Target = V->PelvisWorld() + CYawDir(V->Facing) * 130.f;
				const FVector2D MyPelvis = PosedPelvis;
				PrevGround += MyPelvis - Ground;
				Ground = MyPelvis;
				ComboStep = (Target - Ground) / 6.f;
				ComboTurn = FMath::FindDeltaAngleDegrees(Facing, V->Facing + 180.f) / 6.f;
				ComboAlignLeft = 6;
				PlayAnim(ResolveAnim(C.FinishAttacker), false, 2);
				--ComboCount;
				LastAction = FString::Printf(TEXT("combo: finisher (slot %d%s)"), ComboSlot, ComboSpecial == 1 ? TEXT(", SPECIAL") : ComboSpecial == 2 ? TEXT(", stolen SPECIAL") : TEXT(""));
				V->ShootStep = 7;
				ShootStep = 6;
				return;
			}
			ComboSlot = 45;
			ComboCode = 0;
			if (C.Rules == ENMComboRules::Revenge)
			{
				// Checked in order, so right > left > down > up.
				if (D & 0x800) { ComboSlot = 50; ComboCode = 1; }
				if (D & 0x400) { ComboSlot = 55; ComboCode = 3; }
				if (D & 0x200) { ComboSlot = 60; ComboCode = 4; }
				if (D & 0x100) { ComboSlot = 65; ComboCode = 2; }
			}
			else
			{
				if (D & 0x800) { ComboSlot = 50; ComboCode = 1; }
				if (D & 0x100) { ComboSlot = 65; ComboCode = 2; }
				if (D & 0x400) { ComboSlot = 55; ComboCode = 3; }
				if (D & 0x200) { ComboSlot = 60; ComboCode = 4; }
			}
			const FNMComboStrike* S = C.Strikes.FindByPredicate([this](const FNMComboStrike& X) { return X.Slot == ComboSlot; });
			const FNMMoveRow* Strike = FindMoveBySlot(ComboSlot);
			if (!S || !Strike)
			{
				V->ShootStep = 3;
				ComboEnd();
				return;
			}
			bComboEnder = (S->Flags & 0x80000) != 0;
			bComboFinal = !bComboEnder && ComboCount == 1;
			const FVector2D MyPelvis = PosedPelvis;
			PrevGround += MyPelvis - Ground;
			Ground = MyPelvis;
			PlayAnim(bComboFinal ? ResolveAnim(S->FinalAttackerAnim) : Strike->AttackerMontage.Get(), false, 2);
			--ComboCount;
			LastAction = FString::Printf(TEXT("combo: strike %d%s (%d left)"), ComboCode, bComboFinal ? TEXT(" last") : TEXT(""), ComboCount);
			V->ComboBits &= ~2;
			V->ShootStep = 4;
			ShootStep = 5;
			return;
		}
		case 5:
		{
			// Steps my base, not my pelvis, toward the target 130 in front of his pelvis, arriving on the contact-end frame.
			// A lunging strike carries the pelvis 40..50 ahead of the base.
			int32 First = 0, Last = 0;
			if (!NMNotifies::FindWindow(CurAnim, ENMWindow::Active, First, Last))
			{
				First = Last = FMath::Max(1, AnimLengthFrames(CurAnim) / 2);
			}
			const FVector2D Target = V->PelvisWorld() + CYawDir(V->Facing) * 130.f;
			if (AnimFrame <= Last)
			{
				const int32 Left = FMath::Max(1, Last - AnimFrame + 1);
				Ground += (Target - Ground) / float(Left);
				Facing = FRotator::NormalizeAxis(Facing + FMath::FindDeltaAngleDegrees(Facing, V->Facing + 180.f) / float(Left));
			}
			if (AnimFrame >= First && AnimFrame <= Last)
			{
				LogComboContact(V, Target, AnimFrame == First, AnimFrame == Last);
			}
			if (AnimFrame == Last)
			{
				V->ComboBits |= 4;
			}
			if (AnimFrame >= AnimLengthFrames(CurAnim) - 4 && !(ComboBits & 1))
			{
				ComboLatched = 0;
				ComboLatch(Pad, CameraYawDeg);
				if (ComboLatched)
				{
					ComboBits |= 1;
				}
			}
			if (!AnimAtLastFrame())
			{
				return;
			}
			if (ComboCount != 0 && !bComboEnder)
			{
				ShootStep = 2;
				continue;
			}
			ComboEnd();
			return;
		}
		case 6:
		{
			if (ComboAlignLeft > 0)
			{
				Ground += ComboStep;
				Facing = FRotator::NormalizeAxis(Facing + ComboTurn);
				--ComboAlignLeft;
			}
			if (!AnimAtLastFrame())
			{
				return;
			}
			const FNMMoveRow* Move = ComboFinishMove();
			if (!Move)
			{
				V->ShootStep = 3;
				ComboEnd();
				return;
			}
			CommitAnimEnd();
			V->CommitAnimEnd();
			CurMove = *Move;
			if (ComboSpecial)
			{
				CurMove.bReversible = false;
			}
			PairAnim = Move->AttackerMontage;
			PairBlend = 1;
			bInExit = false;
			bCounterMove = false;
			const bool bArmed = V->bComboFinishArmed;
			SetState(ENMState::MoveAttacker, ENMSet::Next);
			V->ReceiveMove(this, *Move, NextUpdate(V), false);
			V->PairBlend = 1;
			V->bReversalArmed = bArmed && CurMove.bReversible;
			LastAction = FString::Printf(TEXT("combo finisher: %s%s"), ComboSpecial == 2 ? TEXT("stolen ") : ComboSpecial ? TEXT("SPECIAL ") : TEXT(""), *Move->MoveName);
			UE_LOG(LogNMCombo, Log, TEXT("NMCOMBO %s finishes with %s (slot %d)%s"), *Row.DisplayName, *Move->MoveName, ComboSlot,
				V->bReversalArmed ? TEXT(" - reversal armed") : TEXT(""));
			return;
		}
		default:
			return;
		}
	}
}

void ANMWrestler::StepComboVictim(const FNMPadFrame& Pad, float CameraYawDeg)
{
	ANMWrestler* A = Opponent;
	if (!A || A->State != ENMState::ComboAttacker)
	{
		if (State == ENMState::ComboVictim && (!A || AnimAtLastFrame() || ShootStep < 4))
		{
			ComboEnd();
		}
		return;
	}
	F80 |= 1;
	WorldCollide(ComboPushDiv, ComboPushMask, 0, A, false);
	const FNMComboData& C = A->Row.Combo;
	switch (ShootStep)
	{
	case 0:
		PlayAnim(ResolveAnim(C.EntryVictim), false, 3);
		ComboGuesses = 0;
		ShootStep = 1;
		return;
	case 1:
		if (AnimAtLastFrame())
		{
			PlayAnim(ResolveAnim(C.IdleVictim), true, 3);
			ShootStep = 2;
		}
		return;
	case 2:
		return;
	case 3:
		ComboEnd();
		return;
	case 4:
	{
		// The guess is read on the frame before the strike's contact.
		const FNMComboStrike* S = C.Strikes.FindByPredicate([A](const FNMComboStrike& X) { return X.Slot == A->ComboSlot; });
		int32 First = 0, Last = 0;
		if (!NMNotifies::FindWindow(A->CurAnim, ENMWindow::Active, First, Last))
		{
			First = Last = FMath::Max(1, A->AnimLengthFrames(A->CurAnim) / 2);
		}
		const int32 Flags = S ? (A->bComboFinal ? S->FinalFlags : S->Flags) : 0;
		const int32 DefendProbe = ComboDefendProbe();
		if (C.Rules == ENMComboRules::Revenge)
		{
			// Revenge: a new R on either of the 2 frames before impact, and against a SPECIAL only on a 250 per mille roll.
			if ((A->AnimFrame == Last - 2 || A->AnimFrame == Last - 1) && (Flags & 1) && !(ComboBits & 2) && DefendProbe != 3
				&& (DefendProbe || (Pad.WasPressed(ENMButton::R) && (!A->HadSpecialAtGrab() || ComboRoll(250)))))
			{
				bComboReverse = A->ComboCount == 0 && !A->bComboEnder && DefendProbe != 1 && ComboReversalRecord(A) != nullptr;
				ComboBits |= 2;
				LastAction = bComboReverse ? TEXT("combo: reversed the last hit") : TEXT("combo: blocked");
			}
		}
		else if (A->AnimFrame == First - 1 && (Flags & 1) && !(ComboBits & 2) && DefendProbe != 3
			&& (DefendProbe || (DPadBits(Pad, CameraYawDeg) & 0xF00) == ComboDirMask[FMath::Clamp(A->ComboCode, 0, 4)]))
		{
			++ComboGuesses;
			bool bReverse = false;
			if (A->ComboCount != 0)
			{
				const bool bBlockOnly = A->bComboEnder || (A->IsSpecial() && !IsSpecial());
				bReverse = !bBlockOnly && (DefendProbe ? DefendProbe == 2 : ComboRoll(ComboT().ComboGuessChance[FMath::Min(ComboGuesses, 5)]));
			}
			else
			{
				bReverse = !A->bComboEnder && DefendProbe != 1;
			}
			// With no reversal record, it is a block.
			bComboReverse = bReverse && ComboReversalRecord(A) != nullptr;
			ComboBits |= 2;
			LastAction = bComboReverse ? TEXT("combo: read it (reversal)") : TEXT("combo: blocked");
		}
		if (!(ComboBits & 4))
		{
			return;
		}
		ComboBits &= ~4;
		if ((ComboBits & 2) && bComboReverse)
		{
			StartComboReversal(A);
			return;
		}
		if (ComboBits & 2)
		{
			PlayAnim(S ? ResolveAnim(S->BlockAnim) : nullptr, false, 1);
			if (const FNMMoveRow* Rec = S && !S->BlockRecord.IsNone() && Props ? Props->NamedRecord(*S->BlockRecord.ToString()) : nullptr)
			{
				A->ApplyHit(this, *Rec);
			}
		}
		else if (const FNMMoveRow* Strike = A->FindMoveBySlot(A->ComboSlot))
		{
			const FNMMoveRow* Final = A->bComboFinal && S && !S->FinalRecord.IsNone() && Props ? Props->NamedRecord(*S->FinalRecord.ToString()) : nullptr;
			if (Final)
			{
				ApplyHit(A, *Final);
			}
			else
			{
				ApplyHit(A, *Strike);
			}
			if (TryKnockOut(A, *Strike, 0))
			{
				return;
			}
			PlayAnim(A->bComboFinal && S ? ResolveAnim(S->FinalVictimAnim) : Strike->ReceiverMontage.Get(), false, 1);
		}
		ShootStep = 5;
		return;
	}
	case 5:
		if (!AnimAtLastFrame())
		{
			return;
		}
		if (A->ComboCount != 0 && !A->bComboEnder)
		{
			PlayAnim(ResolveAnim(C.IdleVictim), true, 3);
			ShootStep = 2;
			return;
		}
		ComboEnd();
		return;
	case 7:
		PlayAnim(ResolveAnim(C.FinishVictim), false, 3);
		bComboFinishTried = bComboFinishArmed = false;
		ShootStep = 8;
		[[fallthrough]];
	case 8:
	{
		if (C.Rules == ENMComboRules::Revenge)
		{
			// Revenge: one try per lead-in; chance by my Spirit, doubled when my weight band is above his.
			const int32 Probe = ComboDefendProbe();
			const bool bPress = Probe == 2 || (Probe != 3 && (Pad.WasPressed(ENMButton::A) || Pad.WasPressed(ENMButton::B)
				|| Pad.WasPressed(ENMButton::L) || Pad.WasPressed(ENMButton::R)));
			if (bComboFinishTried || !bPress)
			{
				return;
			}
			bComboFinishTried = true;
			const FNMMoveRow* Move = A->ComboFinishMove();
			if (Move && Move->bReversible && !A->ComboSpecial && (!A->IsSpecial() || IsSpecial()))
			{
				const int32 Chance = RevengeFinishReversalChance(FMath::FloorToInt(Spirit)) * (Row.WeightBand > A->Row.WeightBand ? 2 : 1);
				bComboFinishArmed = Probe == 2 || ComboRoll(FMath::Min(Chance, 1000));
			}
			return;
		}
		bComboFinishArmed = false;
		const FNMMoveRow* Move = A->ComboFinishMove();
		if (Move && Move->bReversible && !A->ComboSpecial && (!A->IsSpecial() || IsSpecial()))
		{
			if (Row.WeightClass == ENMWeightClass::Heavy)
			{
				// A heavyweight decides alone: 800 - 10 per point of Spirit he has over me.
				bComboFinishArmed = ComboRoll(FMath::Clamp(800 - 10 * FMath::Max(0, FMath::FloorToInt(A->Spirit) - FMath::FloorToInt(Spirit)), 0, 1000));
				return;
			}
			int32 Held = DPadBits(Pad, CameraYawDeg) & 0xF00;
			if (Held & 0x200)
			{
				Held = (Held & ~0x200) | 0x100;
			}
			bComboFinishArmed = Held == ComboDirMask[FMath::Clamp(A->ComboCode, 0, 4)] && ComboRoll(500);
		}
		return;
	}
	default:
		return;
	}
}

void ANMWrestler::StartComboReversal(ANMWrestler* A)
{
	const FNMMoveRow* Rev = ComboReversalRecord(A);
	if (!Rev)
	{
		return;
	}
	const int32 Code = Rev->NextSlot;
	UE_LOG(LogNMCombo, Log, TEXT("NMCOMBO %s reverses %s's strike %d: %s (follow-up 0x%02X)"), *Row.DisplayName, *A->Row.DisplayName, A->ComboSlot,
		*Rev->MoveName, Code);
	if (A->Row.Combo.Rules == ENMComboRules::Revenge)
	{
		CommitAnimEnd();
		A->CommitAnimEnd();
		const int32 Blend = Code > 0 ? 2 : 1;
		A->StartImmediateCounter(this, *Rev, TEXT("combo reversed!"), Blend, Blend);
		A->bLeaderClear = true;
		A->PendingDamage = Rev->Damage;
		bExactChain = Code > 0;
		if (Code > 0)
		{
			// Re-anchored first, then steps the base: 100 for a strike counter, 53.5 from behind, 73.5 a front grapple.
			const FVector2D MyPelvis = PosedPelvis;
			PrevGround += MyPelvis - Ground;
			Ground = MyPelvis;
			const float Sep = Code >= 0xAC ? 100.f : Code >= 0x49 ? 53.5f : 73.5f;
			const FVector2D Target = A->PelvisWorld() + CYawDir(A->Facing) * Sep;
			ComboRevStep = (Target - Ground) / 6.f;
			ComboRevTurn = FMath::FindDeltaAngleDegrees(Facing, A->Facing + 180.f) / 6.f;
			ComboRevAlignLeft = 6;
		}
		return;
	}
	if ((Code >= 0xB4 && Code <= 0xB9) || (Code >= 0xBB && Code <= 0xCB && (Code & 1)))
	{
		int32 CounterSlot = Code;
		ANMWrestler* SlotOwner = Code >= 0xBB ? A : this;
		if (Code == 0xB4 && IsSpecial() && FindMoveBySlot(0xB5))
		{
			CounterSlot = 0xB5;
		}
		else if (Code == 0xB7 || Code == 0xB8)
		{
			CounterSlot = 0xB7 + FMath::RandRange(0, 1);
		}
		if (const FNMMoveRow* Counter = SlotOwner->FindMoveBySlot(CounterSlot))
		{
			CommitAnimEnd();
			A->CommitAnimEnd();
			StartStrikeCounter(A, *Counter);
			LastAction = FString::Printf(TEXT("combo reversed: %s"), *Counter->MoveName);
			return;
		}
		UE_LOG(LogNMCombo, Warning, TEXT("NMCOMBO %s has no slot 0x%02X for the combo reversal: the reversal pair alone"), *SlotOwner->Row.DisplayName, CounterSlot);
	}
	CommitAnimEnd();
	A->CommitAnimEnd();
	A->StartImmediateCounter(this, *Rev, TEXT("combo reversed!"), 1, 1);
	A->PendingDamage = Rev->Damage;
	if (Code > 0 && !(Code >= 0xBA && !(Code & 1)))
	{
		CurMove.NextSlot = 0;
	}
}
void ANMWrestler::StepComboReversalAlign()
{
	if (ComboRevAlignLeft <= 0)
	{
		return;
	}
	if (State != ENMState::MoveAttacker && State != ENMState::ComboVictim)
	{
		ComboRevAlignLeft = 0;
		return;
	}
	Ground += ComboRevStep;
	Facing = FRotator::NormalizeAxis(Facing + ComboRevTurn);
	--ComboRevAlignLeft;
}

void ANMWrestler::LogComboContact(const ANMWrestler* V, const FVector2D& Target, bool bFirst, bool bLast)
{
	// -NMLog: NMCOMBOHIT at a strike's contact frame: base distance from the target, pelvis gap and nearest striking limb to his body.
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
	if (!bLog || !V)
	{
		return;
	}
	static const TCHAR* const Names[20] = { nullptr, TEXT("pelvis"), TEXT("abdomen"), TEXT("chest"), TEXT("neck"), TEXT("head"),
		TEXT("shin.L"), TEXT("thigh.L"), TEXT("foot.L"), TEXT("hand.L"), TEXT("fingers.L"), TEXT("forearm.L"), TEXT("upper_arm.L"),
		TEXT("shin.R"), TEXT("thigh.R"), TEXT("foot.R"), TEXT("forearm.R"), TEXT("hand.R"), TEXT("fingers.R"), TEXT("upper_arm.R") };
	static const int32 Limbs[] = { 9, 10, 11, 17, 18, 16, 8, 15, 6, 13, 7, 14, 5 };
	static const int32 Body[] = { 5, 4, 3, 2, 1, 7, 14, 6, 13, 8, 15 };
	float Best = TNumericLimits<float>::Max();
	int32 BestMine = 0, BestHis = 0;
	for (const int32 G : Limbs)
	{
		FTransform JM;
		if (!ANMObject::LogicBoneWorld(this, ShownFrame, Names[G], JM))
		{
			continue;
		}
		const FVector Mine = NM::DrawnToGame(JM.GetLocation());
		for (const int32 T : Body)
		{
			FTransform JH;
			if (!ANMObject::LogicBoneWorld(V, V->GetShownFrame(), Names[T], JH))
			{
				continue;
			}
			// No Mercy's own touch test: ground-plane distance less both joints' radii; a limb outside the body's height band adds its height gap.
			const FVector His = NM::DrawnToGame(JH.GetLocation());
			const float Ra = Row.JointRadii.IsValidIndex(G) ? Row.JointRadii[G] : 0.f;
			const float Rb = V->Row.JointRadii.IsValidIndex(T) ? V->Row.JointRadii[T] : 0.f;
			const float Dh = FMath::Max(0.f, FMath::Abs(float(Mine.Z - His.Z)) - (Ra + Rb));
			const float D = FMath::Sqrt(FMath::Square(FMath::Max(0.f, FVector2D::Distance(FVector2D(Mine), FVector2D(His)) - (Ra + Rb))) + FMath::Square(Dh));
			if (D < Best)
			{
				Best = D;
				BestMine = G;
				BestHis = T;
			}
		}
	}
	if (bFirst || Best < ComboReach)
	{
		ComboReach = BestMine ? Best : 9999.f;
		ComboReachMine = BestMine;
		ComboReachHis = BestHis;
		ComboReachFrame = AnimFrame;
	}
	if (!bLast)
	{
		return;
	}
	UE_LOG(LogNMCombo, Log, TEXT("NMCOMBOHIT %s slot %d code %d%s clip %s frame %d: base to target %.1f, pelvis gap %.1f, nearest %s to %s %.1f past touching (frame %d)"),
		*Row.DisplayName, ComboSlot, ComboCode, bComboFinal ? TEXT(" last") : TEXT(""), *GetNameSafe(CurAnim), AnimFrame,
		FVector2D::Distance(Ground, Target), FVector2D::Distance(PelvisWorld(), V->PelvisWorld()),
		ComboReachMine ? Names[ComboReachMine] : TEXT("-"), ComboReachHis ? Names[ComboReachHis] : TEXT("-"), ComboReachMine ? ComboReach : -1.f, ComboReachFrame);
}

