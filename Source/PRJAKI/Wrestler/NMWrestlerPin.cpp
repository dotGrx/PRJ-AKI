// ANMWrestler: the official's side of the wrestler (Docs/NM_Referee.md): pins, the kick-out, submissions, DQs, post-match.

#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMMoveTuningData.h"
#include "Core/NMTableAsset.h"

#include "Match/NMReferee.h"
#include "Arena/NMArena.h"
#include "Match/NMMatchRules.h"
#include "Arena/NMProps.h"
#include "Wrestler/NMAnimNotifies.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMPin, Log, All);

namespace
{
	struct FPinTTables
	{
		FVector2D CoverSpot[4];
		int32 CoverFacing[4] = {};
	};
	/** UNMMoveTuningData in the shapes this file's code reads, made again when the asset changes (game thread only). */
	const FPinTTables& PinT()
	{
		static TNMTableCache<FPinTTables> Cache;
		return Cache.Get([](FPinTTables& T)
		{
			const UNMMoveTuningData& D = UNMMoveTuningData::Get();
			(void)D;
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Clips = [](const TArray<TSoftObjectPtr<UAnimMontage>>& L, int32* Out, int32 N, int32 Less) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I].IsNull() ? 0 : NMMoveTuning::AnimId(L[I]) - Less; } };
			(void)Ints; (void)Floats; (void)Clips;
			for (int32 I = 0; I < 4 && I < D.CoverSpots.Num(); ++I) { T.CoverSpot[I] = D.CoverSpots[I]; }
			Ints(D.CoverFacings, T.CoverFacing, 4);
		});
	}
}

namespace
{
	FVector2D PinYawDir(float Deg) { return FVector2D(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg))); }
	constexpr uint32 PinMaskWhole = 0xFFFFE;
	constexpr int32 PinMaskABLR = int32(ENMButton::A) | int32(ENMButton::B) | int32(ENMButton::L) | int32(ENMButton::R);

	/** the bake stores events at byte - 1, so the notify frame + 1 is returned: frame 0 must not read as none */
	int32 EffectFrame(const UAnimMontage* Seq, int32 Code)
	{
		if (!Seq)
		{
			return 0;
		}
		int32 Best = -1;
		for (const FAnimNotifyEvent& E : Seq->Notifies)
		{
			const UNMNotify_Event* N = Cast<UNMNotify_Event>(E.Notify);
			if (N && N->Event == ENMEvent::Effect && N->Value == Code)
			{
				const int32 F = FMath::RoundToInt(E.GetTriggerTime() * NM::FrameRate);
				Best = Best < 0 ? F : FMath::Min(Best, F);
			}
		}
		return Best < 0 ? 0 : Best + 1;
	}

}

ANMReferee* ANMWrestler::Referee() const
{
	return ANMReferee::Get(this);
}

uint32 ANMWrestler::MatchRuleWord() const
{
	if (const ANMReferee* R = Referee())
	{
		return R->GetRuleWord();
	}
	static const uint32 Default = FNMMatchRules::FromPreset(0).RuleWord();
	return Default;
}

bool ANMWrestler::MatchNoCount() const
{
	const ANMReferee* R = Referee();
	return R && R->NoCount();
}

void ANMWrestler::RecordDamage(float Dmg, const FNMMoveRow& Hit)
{
	const int32 Kind = (Hit.RecordFlags & 0x08000000) ? 2 : (State == ENMState::HoldVictim ? 1 : 0);
	const int32 Total = FMath::TruncToInt(Dmg);
	if (Kind == 0 && Total != 0)
	{
		DamageHist[DamageIdx][0] = uint8(DamageHist[DamageIdx][0] + 1);
		DamageHist[DamageIdx][1] = uint8(DamageHist[DamageIdx][1] + Total);
	}
}

void ANMWrestler::AdvanceDamageHistory()
{
	if (++DamageIdx >= 30)
	{
		DamageIdx = 0;
	}
	DamageHist[DamageIdx][0] = DamageHist[DamageIdx][1] = 0;
}

int32 ANMWrestler::RecentHitDamage() const
{
	int32 Hits = 0, Sum = 0;
	for (int32 I = 0; I < 30; ++I)
	{
		Hits += DamageHist[I][0];
		Sum += DamageHist[I][1];
	}
	return Hits ? Sum / Hits : 0;
}

int32 ANMWrestler::PinKickOutTime(const ANMWrestler* Att) const
{
	const int32 BE = FMath::TruncToInt(LastDamage);
	const int32 V = BE <= 15 ? 10 : BE <= 30 ? 15 : BE <= 45 ? 20 : 25;
	const int32 AttSpirit = Att ? FMath::TruncToInt(Att->Spirit) : 0;
	const int32 MySpirit = FMath::TruncToInt(Spirit);
	const int32 Health = FMath::TruncToInt(Condition);
	const int32 X = FMath::Max(0, RecentHitDamage() - 15);
	int32 B4 = AttSpirit / 5 + V + 95 + PinsTaken * 2 - (MySpirit / 3 + Health / 2) + X;
	if (B4 >= 90 && MySpirit >= 90)
	{
		B4 = 87;
	}
	return FMath::Max(0, B4);
}

int32 ANMWrestler::PinMashTick(const FNMPadFrame& Pad)
{
	if (MashCooldown < 2)
	{
		++MashCooldown;
		return 0;
	}
	if (!(Pad.Pressed & PinMaskABLR))
	{
		return 0;
	}
	MashCooldown = 0;
	++MashCount;
	const ANMReferee* R = Referee();
	const int32 C = R ? R->GetPinCount(Slot) : 0, T = R ? R->GetPinTicks(Slot) : 0;
	const int32 Need = C == 0 ? 2 : C == 1 ? 1 : C == 2 ? (T < 16 ? 0 : -1) : 4;
	if (MashCount < Need)
	{
		return 2;
	}
	MashCount = 0;
	return Need == 0 ? 3 : Need != -1 ? 1 : 4;
}

bool ANMWrestler::TryPin()
{
	if (!Opponent || Location == ENMLocation::Apron || Location != Opponent->Location || (Opponent->F80 & 9) != 8)
	{
		return false;
	}
	const FVector2D Me = PelvisWorld();
	FVector2D Centre;
	float Radius = 0.f;
	Opponent->LyingEllipse(Me, Centre, Radius);
	if (FVector2D::Distance(Me, Centre) >= 100.f + Radius)
	{
		return false;
	}
	if (Row.bMountInsteadOfPin && NMAnim(0x319E) && Opponent->NMAnim(0x319F))
	{
		return StartMountApproach();
	}
	ANMWrestler* V = Opponent;
	ReleaseHeld(0);
	SetState(ENMState::PinApproach, ENMSet::Pair);
	PinStep = 0;
	HoldBits = 0;
	WalkDir = -1;
	V->SetState(ENMState::PinCovered, ENMSet::Pair);
	V->PinStep = 0;
	V->HoldBits = 0;
	V->WalkDir = -1;
	LastAction = TEXT("pin");
	V->LastAction = TEXT("being covered");
	UE_LOG(LogNMPin, Log, TEXT("NMPIN %s covers %s (posture %d)"), *Row.DisplayName, *V->Row.DisplayName, V->DownPosture);
	StepPinApproach();
	return true;
}

void ANMWrestler::StepPinApproach()
{
	ANMWrestler* V = Opponent;
	if (!V || (PinStep <= 6 && V->State != ENMState::PinCovered))
	{
		SetState(ENMState::Recover);
		return;
	}
	const bool bFaceDown = (V->DownPosture & 1) != 0;
	switch (PinStep)
	{
	case 0:
	{
		UAnimMontage* Walk = BaseAnim(TEXT("WalkForward"));
		PlayAnim(Walk ? Walk : BaseAnim("Idle"), true, 3);
		PinStep = 1;
		return;
	}
	case 1:
	{
		// NM re-seats the victim one update before this; the port's pass order can reach here first, so settle him now
		if (V->PinStep == 0)
		{
			V->SettleLyingLoop();
		}
		const FVector2D Rel = PelvisWorld() - V->PelvisWorld();
		// the cover spot's sign in drawn space; the mirrored rule is kept only for -NMGameSpaceRender
		const float XSign = NM::DrawSpace() ? -1.f : 1.f;
		const FVector2D ModelX = PinYawDir(V->Facing + 90.f * XSign), ModelZ = PinYawDir(V->Facing);
		const float Len = FMath::Max(1e-3f, float(Rel.Size()));
		const float LX = float(FVector2D::DotProduct(Rel, ModelX)) / Len, LZ = float(FVector2D::DotProduct(Rel, ModelZ)) / Len;
		int32 Side;
		if (LZ > 0.70710678f) Side = 2;
		else if (LZ < -0.70710678f) Side = 0;
		else Side = LX >= 0.f ? 3 : 1;
		if (bFaceDown)
		{
			Side = (Side + 2) & 3;
		}
		PinSide = Side;
		const float Sign = bFaceDown ? -1.f : 1.f;
		const FVector2D Spot = V->Ground + ModelX * (PinT().CoverSpot[Side].X * Sign) + ModelZ * (PinT().CoverSpot[Side].Y * Sign);
		PinFacingTarget = FRotator::NormalizeAxis(V->Facing + NM::AngleToDeg(PinT().CoverFacing[Side]) * XSign + (bFaceDown ? 180.f : 0.f));
		PathBegin(Spot);
		PinStep = 2;
	}
		[[fallthrough]];
	case 2:
	{
		PathCollide(4.f, PinMaskWhole);
		const bool bPathDone = PathAdvance();
		const float Left = FMath::FindDeltaAngleDegrees(Facing, PinFacingTarget);
		const bool bTurned = FMath::Abs(Left) < NM::AngleToDeg(0x71);
		Facing = bTurned ? PinFacingTarget : FRotator::NormalizeAxis(Facing + FMath::Sign(Left) * NM::AngleToDeg(0x71));
		if (bPathDone && bTurned)
		{
			PlayAnim(NMAnim(0x2F88), false, 2);
			PinStep = 3;
		}
		return;
	}
	case 3:
		if (!AnimAtLastFrame())
		{
			return;
		}
		if (bFaceDown)
		{
			PlayAnim(NMAnim(0x3046 + PinSide * 2), false, 0);
			V->HoldBits |= 1;
			PinStep = 4;
			return;
		}
		PinStep = 5;
		[[fallthrough]];
	case 5:
		V->HoldBits |= 2;
		PinCoverAnim = 0x2FE0 + PinSide * 10;
		PlayAnim(NMAnim(PinCoverAnim), false, 0);
		PinStep = 6;
		return;
	case 4:
		if (AnimAtLastFrame())
		{
			PinStep = 5;
			V->HoldBits |= 2;
			PinCoverAnim = 0x2FE0 + PinSide * 10;
			PlayAnim(NMAnim(PinCoverAnim), false, 0);
			PinStep = 6;
		}
		return;
	case 6:
		WorldCollide(4.f, PinMaskWhole, 0, V, true);
		if (AnimLengthFrames(CurAnim) - AnimFrame <= 2)
		{
			V->HoldBits |= 4;
		}
		return;
	default:
		return;
	}
}

void ANMWrestler::StepPinCovered()
{
	BreakTableAtDamageFrame();
	ANMWrestler* A = Opponent;
	if (!A || A->State != ENMState::PinApproach)
	{
		GoDown(DownPosture);
		return;
	}
	switch (PinStep)
	{
	case 0:
		SettleLyingLoop();
		PinStep = 1;
		[[fallthrough]];
	case 1:
		if (HoldBits & 2)
		{
			PinStep = 3;
			break;
		}
		if (HoldBits & 1)
		{
			PlayAnim(NMAnim(0x3046 + A->PinSide * 2 + 1), false, 6);
			PinStep = 2;
		}
		return;
	case 2:
		if (!AnimAtLastFrame())
		{
			return;
		}
		{
			const int32 P = CommitAnimEnd();
			if (P >= 20 && P <= 47)
			{
				DownPosture = P;
				bDownFaceUp = (P & 1) == 0;
			}
		}
		PinStep = 3;
		break;
	default:
		break;
	}
	if (PinStep == 3)
	{
		if (!(HoldBits & 2))
		{
			return;
		}
		PlayAnim(NMAnim(A->PinCoverAnim + 1), false, (HoldBits & 1) ? 1 : 6);
		PinStep = 4;
		return;
	}
	if (PinStep == 4)
	{
		WorldCollide(4.f, PinMaskWhole, 0, A, true);
		if (HoldBits & 4)
		{
			A->StartCoverPinLoop(A->PinCoverAnim + 2);
		}
	}
}

void ANMWrestler::StartCoverPinLoop(int32 LoopAnim)
{
	ANMWrestler* V = Opponent;
	CurMove = FNMMoveRow();
	CurMove.MoveName = TEXT("Pin");
	CurMove.Continuation = 2;
	CurMove.Slot = -1;
	bCoverPin = true;
	PinLoopAnim = LoopAnim;
	HoldBits = 0;
	bInExit = false;
	SetState(ENMState::HoldAttacker, ENMSet::Pair);
	V->CurMove = CurMove;
	V->bCoverPin = true;
	V->PinLoopAnim = LoopAnim;
	V->HoldBits = 0;
	V->SetState(ENMState::HoldVictim, ENMSet::Pair);
	if (LegacyLoop())
	{
		PinStep = 1;
		PlayAnim(NMAnim(LoopAnim), true, 0);
		V->EnterPinVictim(this, false, ENMSet::Same);
	}
	else
	{
		PinStep = 1;
		bPinStep0 = true;
		V->PinStep = 1;
		V->bPinStep0 = true;
	}
	LastAction = TEXT("pin (cover)");
}

void ANMWrestler::StartPinPart()
{
	bCoverPin = false;
	PinLoopAnim = 0;
	HoldBits = 0;
	PinStep = 1;
	SetState(ENMState::HoldAttacker, ENMSet::PairRerun);
	PlayAnim(CurMove.LoopAttackerMontage.Get(), true, 1);
	Opponent->bCoverPin = false;
	Opponent->EnterPinVictim(this, false, ENMSet::PairRerun);
	RerunHandler();
	Opponent->RerunHandler();
	LastAction = FString::Printf(TEXT("%s (pin)"), *CurMove.MoveName);

}

UAnimMontage* ANMWrestler::PinAnim(int32 K, bool bVictimHalf)
{
	if (bCoverPin)
	{
		return NMAnim(PinLoopAnim + 2 * K + (bVictimHalf ? 1 : 0));
	}
	const FNMMoveRow& M = CurMove;
	const TObjectPtr<UAnimMontage> N = K == 0 ? (bVictimHalf ? M.LoopReceiverMontage : M.LoopAttackerMontage)
		: K == 1 ? (bVictimHalf ? M.ExitReceiverMontage : M.ExitAttackerMontage)
		: K == 2 ? (bVictimHalf ? M.WinReceiverMontage : M.WinAttackerMontage)
		: (bVictimHalf ? M.InterruptReceiverMontage : M.InterruptAttackerMontage);
	return N.Get();
}

void ANMWrestler::EnterPinVictim(ANMWrestler* Att, bool bFromDive, ENMSet How)
{
	if (PendingDamage > 0.f)
	{
		ApplyHit(Att, CurMove, false);
		PendingDamage = 0.f;
	}
	CurMove = Att->CurMove;
	bCoverPin = Att->bCoverPin;
	PinLoopAnim = Att->PinLoopAnim;
	HoldBits = 0;
	SetState(ENMState::HoldVictim, How);
	PlayAnim(PinAnim(0, true), true, 1);
	PinTick = 0;
	EscapeTimer = PinKickOutTime(Att);
	++PinsTaken;
	const uint32 Rules = MatchRuleWord();
	if ((Rules & NMRule::Pinfall) && ((Rules & NMRule::FallsAnywhere) || Location == ENMLocation::Ring) && IsLegal() && Att->IsLegal())
	{
		bPinFlag = true;
	}
	EscapeTimer = FMath::Max(EscapeTimer, 15);
	MashCount = 0;
	MashCooldown = 2;
	PinStep = 1;
	LastAction = FString::Printf(TEXT("pinned (kick-out %d upd)"), EscapeTimer);
	UE_LOG(LogNMPin, Log, TEXT("NMPIN %s pinned by %s (%s): kick-out timer %d, pin flag %d, pins taken %d"), *Row.DisplayName,
		*Att->Row.DisplayName, *CurMove.MoveName, EscapeTimer, bPinFlag ? 1 : 0, PinsTaken);
}

void ANMWrestler::PinPairPush(int32 StepMask, ENMState PartnerPaired)
{
	if ((StepMask & (1 << PinStep)) && Opponent && Opponent->State != PartnerPaired)
	{
		BodyPush(4.f);
	}
}

void ANMWrestler::StepPinAttacker(const FNMPadFrame& Pad)
{
	ANMWrestler* V = Opponent;
	if (!V)
	{
		ToIdle();
		return;
	}
	if (bPinStep0)
	{
		bPinStep0 = false;
		PlayAnim(NMAnim(PinLoopAnim), true, 0);
	}
	PinPairPush(0x0E, ENMState::HoldVictim);
	WorldCollide(4.f, PinMaskWhole, 0, V, true);
	if (PinStep == 3)
	{
		StepDivePinAttacker();
		return;
	}
	if (PinStep == 1)
	{
		if (V->State != ENMState::HoldVictim)
		{
			SetState(ENMState::Recover);
			return;
		}
		if (HoldBits & 0x80)
		{
			if ((V->LossFlags & 1) && !(V->LossFlags & 2))
			{
				HoldBits = 8;
				V->HoldBits = 0;
			}
			if ((HoldBits & 0x1F) == 0 && (Pad.WasPressed(ENMButton::R) || MatchNoCount()))
			{
				HoldBits |= 1;
				V->HoldBits |= 0x40;
			}
		}
		HoldBits |= 0x80;
		if ((AnimAtLastFrame() || (HoldBits & 0x13)) && (HoldBits & 0x1F))
		{
			HoldBits |= 0x20;
			const int32 K = (HoldBits & 0x10) ? 3 : (HoldBits & 8) ? 2 : 1;
			PlayAnim(PinAnim(K, false), false, 6);
			PinStep = 2;
			LastAction = K == 2 ? TEXT("pinfall!") : K == 3 ? TEXT("pin interrupted") : (HoldBits & 4) ? TEXT("pin: rope break")
				: (HoldBits & 2) ? TEXT("pin: kick-out") : TEXT("pin: release");
			UE_LOG(LogNMPin, Log, TEXT("NMPIN %s exits the pin (9C 0x%X, %s)"), *Row.DisplayName, HoldBits, *GetAnimName().ToString());
		}
		return;
	}
	const int32 BellFrame = EffectFrame(CurAnim, 2);
	if (BellFrame > 0 && AnimFrame == BellFrame)
	{
		if (ANMReferee* R = Referee())
		{
			R->RingBell(0x8);
		}
	}
	if (AnimAtLastFrame())
	{
		const int32 P = CommitAnimEnd();
		const bool bInterrupted = (HoldBits & 0x10) != 0;
		HoldBits = 0;
		bCoverPin = false;
		ApplyPosture(P, bInterrupted);
	}
}

void ANMWrestler::StepPinVictim(const FNMPadFrame& Pad)
{
	ANMWrestler* A = Opponent;
	if (!A)
	{
		ToIdle();
		return;
	}
	if (bPinStep0)
	{
		bPinStep0 = false;
		EnterPinVictim(A, false, ENMSet::Same);
	}
	PinPairPush(0x16, ENMState::HoldAttacker);
	const int32 Touch = WorldCollide(4.f, PinMaskWhole, 0, A, true);
	if (PinStep == 3)
	{
		PlayAnim(NMAnim(0x3265), false, 1);
		ApplyHit(A, A->PinDiveRow);
		PinStep = 4;
		return;
	}
	if (PinStep == 4)
	{
		const float Off = FMath::FindDeltaAngleDegrees(A->Facing, Facing) < 0.f ? -90.f : 90.f;
		TurnToward(FRotator::NormalizeAxis(A->Facing + Off), NM::AngleToDeg(0x16));
		if (AnimAtLastFrame() && A->PinStep != 3)
		{
			EnterPinVictim(A, true);
		}
		return;
	}
	if (PinStep == 1)
	{
		if (A->State != ENMState::HoldAttacker)
		{
			bPinFlag = false;
			GoDown(DownPosture);
			return;
		}
		const int32 M = PinMashTick(Pad);
		EscapeTimer -= M == 1 ? 1 : M == 3 ? 2 : M == 4 ? 3 : 0;
		EscapeTimer -= 1;
		if (EscapeTimer < 0)
		{
			if (AnalogDeflected(Pad))
			{
				EscapeTimer = 0;
			}
			if (EscapeTimer < 0 && (A->HoldBits & 0x1F) == 0)
			{
				A->HoldBits |= 2;
				if (const FNMMoveRow* Rec = Props ? Props->GenericRecord(0x13) : nullptr)
				{
					A->ChangeSpirit(Rec->SpiritAttacker + (A->Condition < 49.f ? 3.f : 0.f), true);
					ChangeSpirit(Rec->SpiritVictim, true);
				}
				LastAction = TEXT("kicks out!");
			}
		}
		if (!bCoverPin && ++PinTick > 30)
		{
			FNMMoveRow Tick;
			Tick.Damage = CurMove.HoldDamage;
			Tick.SpiritAttacker = CurMove.HoldSpiritAttacker;
			Tick.SpiritVictim = CurMove.HoldSpiritVictim;
			Tick.OffencePart = CurMove.HoldOffencePart;
			Tick.DefencePart = CurMove.HoldDefencePart;
			Tick.PartDamage = CurMove.HoldPartDamage;
			ApplyHit(A, Tick, false);
			PinTick = 0;
		}
		const uint32 Rules = MatchRuleWord();
		if (Touch && (A->HoldBits & 0x1F) == 0 && (Rules & NMRule::RopeBreak) && Location == ENMLocation::Ring)
		{
			if (GuestRefMatch())
			{
				A->HoldBits |= 0x100;
			}
			else
			{
				A->HoldBits |= 4;
				LastAction = TEXT("rope break!");
				if (IsLegal() && A->IsLegal())
				{
					if (ANMReferee* R = Referee())
					{
						R->HudRopeBreak();
					}
				}
			}
		}
		if (A->HoldBits & 0x1F)
		{
			bPinFlag = false;
		}
		if (A->HoldBits & 0x20)
		{
			const int32 K = (A->HoldBits & 0x10) ? 3 : (A->HoldBits & 8) ? 2 : 1;
			PlayAnim(PinAnim(K, true), false, 6);
			PinStep = 2;
		}
		return;
	}
	if (!AnimAtLastFrame())
	{
		return;
	}
	const int32 P = CommitAnimEnd();
	const bool bLost = (LossFlags & 1) != 0;
	// Iron Man: always straight up, and the loss bits cleared (the fall was scored; the match goes on)
	const bool bIron = (MatchRuleWord() & NMRule::IronMan) != 0;
	if (bIron)
	{
		LossFlags &= ~3;
	}
	const bool bStand = bIron || (bCoverPin ? !bLost
		: (!bLost && (Location == ENMLocation::Ring || Location == ENMLocation::Apron) && !(CurMove.Part2Flags & 4) && !(HoldBits & 0x40)));
	bPinFlag = false;
	HoldBits = 0;
	bCoverPin = false;
	if (bStand)
	{
		bRise8A10 = true;
		SetState(ENMState::Recover);
	}
	else
	{
		ApplyPosture(P, true);
	}
}

bool ANMWrestler::TryDivePin(const FNMMoveRow& Dive)
{
	ANMWrestler* V = Opponent;
	if (!V)
	{
		return false;
	}
	PinDiveRow = Dive;
	PlayAnim(Dive.ReceiverMontage.Get(), false, 1);
	CurMove = FNMMoveRow();
	CurMove.MoveName = Dive.MoveName;
	CurMove.Continuation = 2;
	CurMove.Slot = Dive.Slot;
	CurMove.RecordFlags = Dive.RecordFlags;
	bCoverPin = true;
	PinLoopAnim = 0;
	HoldBits = 0;
	PinStep = 3;
	bInExit = false;
	SetState(ENMState::HoldAttacker, ENMSet::Next);
	V->CurMove = CurMove;
	V->bCoverPin = true;
	V->HoldBits = 0;
	V->PinStep = 3;
	V->SetState(ENMState::HoldVictim, ENMSet::Next);
	LastAction = FString::Printf(TEXT("%s (pin)"), *Dive.MoveName);
	UE_LOG(LogNMPin, Log, TEXT("NMPIN %s: %s pin on %s"), *Row.DisplayName, *Dive.MoveName, *V->Row.DisplayName);
	return true;
}

void ANMWrestler::StepDivePinAttacker()
{
	ANMWrestler* V = Opponent;
	TArray<FVector2D> Mine, His;
	JointsAtFrame(CurAnim, AnimFrame, Mine, true);
	V->JointsAtFrame(V->CurAnim, V->AnimFrame, His, true);
	if (Mine.Num() > 2 && His.Num() > 2)
	{
		Ground += His[2] - Mine[2];
	}
	if (!AnimAtLastFrame())
	{
		return;
	}
	CommitAnimEnd();
	if (PinDiveRow.RecordFlags & 0x100000)
	{
		PendingTurn += 180.f;
	}
	const bool bSide1 = FMath::FindDeltaAngleDegrees(Facing + PendingTurn, V->Facing) < 0.f;
	PinLoopAnim = bSide1 ? 0x2FEC : 0x300A;
	PlayAnim(NMAnim(PinLoopAnim), true, 1);
	V->PinLoopAnim = PinLoopAnim;
	HoldBits = 0;
	PinStep = 1;
}

bool ANMWrestler::SubmissionCounts(const ANMWrestler* Att) const
{
	const uint32 Rules = MatchRuleWord();
	return (Rules & NMRule::Submission) && ((Rules & NMRule::FallsAnywhere) || Location == ENMLocation::Ring) && IsLegal()
		&& Att && Att->IsLegal() && !GuestRefMatch();
}

bool ANMWrestler::HoldRopeBreakAllowed() const
{
	const uint32 Rules = MatchRuleWord();
	return (Rules & NMRule::RopeBreak) && !(CurMove.Part2Flags & 0x400000) && Opponent && Opponent->Location == ENMLocation::Ring;
}

void ANMWrestler::OnHoldRopeBreak()
{
	if (Opponent && IsLegal() && Opponent->IsLegal())
	{
		if (ANMReferee* R = Referee())
		{
			R->HudRopeBreak();
		}
	}
}

void ANMWrestler::OnWeaponFoul(ANMWrestler* Victim)
{
	if (!Victim || Victim == this || !(MatchRuleWord() & NMRule::DQ) || Location != ENMLocation::Ring || !IsLegal() || !Victim->IsLegal()
		|| Victim == PartnerBody())
	{
		return;
	}
	FoulWinner = Victim->Slot;
	if (GuestRefMatch())
	{
		// a guest referee: no bell, no decision until he calls it
		Pending8C |= 0x1000;
		Victim->Pending8C |= 0x2000;
		UE_LOG(LogNMPin, Log, TEXT("NMPIN %s: weapon foul in the ring, waiting for the guest referee"), *Row.DisplayName);
		return;
	}
	LossFlags |= 0x400;
	if (ANMReferee* R = Referee())
	{
		R->RingBell();
	}
	UE_LOG(LogNMPin, Log, TEXT("NMPIN %s: weapon foul in the ring (DQ)"), *Row.DisplayName);
}

bool ANMWrestler::StepRefereeHooks(const FNMPadFrame& Pad)
{
	// dev switches: -NMTop<slot>=<corner 0..3> climbs that turnbuckle; -NMDown<slot>=<updates> lays him face up that long
	if (!bDevStartDone && Referee() && Referee()->IsFighting() && (State == ENMState::Idle || State == ENMState::Walk))
	{
		bDevStartDone = true;
		int32 V = -1;
		if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMDown%d="), Slot + 1), V) && V > 0)
		{
			int32 Posture = 20;   // -NMDownPosture<slot>=<20..47> (e.g. 21 face down)
			FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMDownPosture%d="), Slot + 1), Posture);
			GoDown(FMath::Clamp(Posture, 20, 47));
			DownTimer = V;
			UE_LOG(LogNMPin, Log, TEXT("NMPIN dev: %s lies down for %d"), *Row.DisplayName, V);
			return true;
		}
		V = -1;
		if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMHold%d="), Slot + 1), V) && V >= 0 && Props)
		{
			// -NMHold<slot>=<object type>: starts holding that object (4 = 2x4)
			TakeObject(Props->SpawnObject(V, this));
			UE_LOG(LogNMPin, Log, TEXT("NMPIN dev: %s holds object type %d"), *Row.DisplayName, V);
		}
		V = -1;
		if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMTop%d="), Slot + 1), V) && V >= 0 && V <= 3 && PickDiveRow())
		{
			const FVector2D* Posts = NM::Ring().Posts;
			Ground = PrevGround = Posts[V] * (1.f - 50.f / Posts[V].Size());
			StartClimb(V);
			UE_LOG(LogNMPin, Log, TEXT("NMPIN dev: %s climbs corner %d"), *Row.DisplayName, V);
			return true;
		}
	}
	if (bSubmitCounts && State == ENMState::MoveVictim && bInExit && bVictimAnimStarted && Opponent)
	{
		const int32 F = EffectFrame(Opponent->CurAnim, 2);
		if ((F > 0 && AnimFrame == F) || AnimAtLastFrame())
		{
			bSubmitCounts = false;
			if (MatchRuleWord() & NMRule::IronMan)
			{
				if (ANMReferee* R = Referee())
				{
					R->RingBell();
					BodyPart[FMath::Clamp(CurMove.HoldDefencePart, 0, 4)] = 5.f;
					R->CreditFall(this, Opponent->GetSlot());
				}
				UE_LOG(LogNMPin, Log, TEXT("NMPIN %s submits: an Iron Man fall (frame %d)"), *Row.DisplayName, AnimFrame);
			}
			else if (!(LossFlags & 0x21))
			{
				LossFlags |= 0x20;
				if (ANMReferee* R = Referee())
				{
					R->RingBell(0x20);
				}
				UE_LOG(LogNMPin, Log, TEXT("NMPIN %s submits (frame %d)"), *Row.DisplayName, AnimFrame);
			}
		}
	}
	if ((LossFlags & 1) && (State == ENMState::Idle || State == ENMState::Walk || State == ENMState::Down))
	{
		LossFlags |= 2;
	}
	ANMReferee* R = Referee();
	if (!R || !R->IsMatchOver())
	{
		return false;
	}
	const bool bWinner = (LossFlags & 4) != 0;
	if (State == ENMState::Taunt && TauntStep >= 20)
	{
		StepVictoryTaunt();
		return true;
	}
	switch (State)
	{
	case ENMState::Idle:
	case ENMState::Walk:
		if (bWinner && !bVictoryTaunted && R->GetVictoryType() == ENMVictoryType::DefJam)
		{
			bVictoryTaunted = true;
			R->WinnerStands(this);
			LastAction = TEXT("WINNER (Def Jam: free standing)");
			return false;
		}
		if (bWinner && !bVictoryTaunted)
		{
			bVictoryTaunted = true;
			StartVictory();
			R->SetWinnerCamera(true);
			return true;
		}
		return false;
	case ENMState::Down:
		if (bWinner)
		{
			StartGetUp(true);
		}
		return true;
	case ENMState::RopeStagger: case ENMState::CornerDazed: case ENMState::Hunched: case ENMState::TreeOfWoe:
		if (bWinner)
		{
			DownTimer = 0;
		}
		return false;
	default:
		return false;
	}
}

