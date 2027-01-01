// PRJ AKI - on the ladder (Docs/NM_LadderMatch.md)

#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMMoveTuningData.h"
#include "Core/NMTableAsset.h"

#include "Arena/NMProps.h"
#include "Match/NMReferee.h"
#include "Animation/AnimMontage.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMLadder, Log, All);

namespace
{
	struct FLadderTTables
	{
		float RungOut[6] = {}, RungAlong[6] = {};
		int32 FallRoll[6] = {};
	};
	const FLadderTTables& LadderT()
	{
		static TNMTableCache<FLadderTTables> Cache;
		return Cache.Get([](FLadderTTables& T)
		{
			const UNMMoveTuningData& D = UNMMoveTuningData::Get();
			(void)D;
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Clips = [](const TArray<TSoftObjectPtr<UAnimMontage>>& L, int32* Out, int32 N, int32 Less) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I].IsNull() ? 0 : NMMoveTuning::AnimId(L[I]) - Less; } };
			(void)Ints; (void)Floats; (void)Clips;
			Floats(D.LadderRungOut, T.RungOut, 6);
			Floats(D.LadderRungAlong, T.RungAlong, 6);
			Ints(D.LadderFallChance, T.FallRoll, 6);
		});
	}
}

namespace
{
	// D_80146A10: per level (0 mounting, 1..4 rungs, 5 the top), x out from the ladder and z along it
	constexpr uint32 MaskWholeBody = 0xFFFFE, MaskPelvisOnly = 0x2;
	float VecYaw(const FVector2D& D) { return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); }
}

FVector ANMWrestler::LadderSideNormal(const ANMObject* L, int32 Side)
{
	// func_80143B94: face 0 is the object's +y side, face 1 its -y; the object's y is the actor's Z
	const FVector N = NM::Mirror(L->GetLogicOrientation().RotateVector(FVector::ZAxisVector));
	return Side == 0 ? N : -N;
}

bool ANMWrestler::TryMountLadder(const FNMPadFrame& Pad)
{
	// func_8013F60C: last in the idle chain before the stick taunt
	if (!Pad.WasPressed(ENMButton::CUp) || (Location != ENMLocation::Ring && Location != ENMLocation::Floor))
	{
		return false;
	}
	ANMObject* L = LadderTouched.Get();
	if (!L || !L->IsLadder() || L->IsToppling())
	{
		return false;
	}
	FVector2D V = FVector2D(L->GetObjectLocation()) - PelvisWorld();
	if (V.IsNearlyZero())
	{
		return false;
	}
	V.Normalize();
	const float Cos140 = FMath::Cos(2.4434609f);
	int32 Side = -1;
	for (int32 S = 0; S < 2 && Side < 0; ++S)
	{
		const FVector2D N = FVector2D(LadderSideNormal(L, S)).GetSafeNormal();
		if (FVector2D::DotProduct(N, V) < Cos140 && L->Climber[S] == -1)
		{
			Side = S;
		}
	}
	if (Side < 0)
	{
		return false;
	}
	ReleaseHeld(0);
	LadderObj = L;
	LadderSide = Side;
	StartLadderState(0xAA);
	return true;
}

void ANMWrestler::StartLadderState(int32 NMState)
{
	LadderState = NMState;
	LadderStep = 0;
	WalkDir = -1;
	RunVel = FVector2D::ZeroVector;
	SetState(ENMState::Ladder);
	ANMObject* L = LadderObj.Get();
	switch (NMState)
	{
	case 0xAA:
	{
		// step 0: the side is taken at once
		UAnimMontage* Walk = BaseAnim("WalkForward");
		PlayAnim(Walk ? Walk : NMAnim(0x32A7), true, 3);
		LadderLevel = 0;
		LadderAttachLevel = -1;
		if (L)
		{
			L->Climber[LadderSide] = Slot;
			const FVector2D N = FVector2D(LadderSideNormal(L, LadderSide)).GetSafeNormal();
			PathBegin(FVector2D(L->GetObjectLocation()) + N * 80.f);
			LadderTurnYaw = VecYaw(-N);
		}
		LastAction = TEXT("to the ladder");
		break;
	}
	case 0xAB:
		bOnLadder = bLadderTop = false;
		if (L)
		{
			L->Climber[LadderSide] = -1;
		}
		PlayAnim(NMAnim(0x32A8), false, 6);
		LastAction = TEXT("steps off the ladder");
		break;
	case 0xAC: PlayAnim(NMAnim(0x32A9), false, 6); LastAction = TEXT("up a rung"); break;
	case 0xAD: PlayAnim(NMAnim(0x32AA), false, 6); LastAction = TEXT("down a rung"); break;
	case 0xAF: PlayAnim(NMAnim(0x32BB), false, 6); LastAction = TEXT("up to the top of the ladder"); break;
	case 0xB0: PlayAnim(NMAnim(0x32BC), false, 6); LastAction = TEXT("down from the top of the ladder"); break;
	case 0xAE:
	case 0xB1:
		// func_8012A648
		PlayAnim(NMAnim(NMState == 0xB1 ? 0x32BD : 0x32AB), true, 0);
		LadderHold = 0;
		LadderStep = 1;
		LastAction = NMState == 0xB1 ? TEXT("at the top of the ladder") : FString::Printf(TEXT("on the ladder (rung %d)"), LadderLevel);
		// runs in the update that set the state, then attaches to the rung just reached
		if (bOnLadder)
		{
			AttachToLadder();
		}
		break;
	case 0xB6:
		// step 0: the ladder wobbles and the side is given back
		PlayAnim(NMAnim(0x32AC), false, 9);
		if (L)
		{
			L->KnockLadder(1, FVector2D::ZeroVector);
			L->Climber[LadderSide] = -1;
		}
		bOnLadder = bLadderTop = false;
		LastAction = TEXT("jumps off the ladder");
		break;
	case 0xBD:
		LastAction = TEXT("reaches for the prize");
		break;
	case 0xB2:
		LastAction = TEXT("hit on the ladder");
		break;
	case 0xB3:
	case 0xB5:
		StartLadderFall(NMState);
		break;
	case 0xB7:
	case 0xB9:
	{
		int32 U = 0;
		if (NMState == 0xB9)
		{
			const float D = Opponent ? FMath::FindDeltaAngleDegrees(Facing, YawToOpponent()) : 0.f;
			U = (FMath::Abs(D) >= NM::AngleToDeg(0x756) || FMath::Abs(D) < NM::AngleToDeg(0xAA)) ? 2 : D >= 0.f ? 1 : 0;
		}
		if (const FNMMoveRow* Rec = Props ? Props->GenericRecord(NMState == 0xB7 ? 0x57 : (0x54 | U)) : nullptr)
		{
			CurMove = *Rec;
		}
		bHitDone = false;
		PlayAnim(NMAnim(NMState == 0xB7 ? 0x32C0 : 0x32AF + U), false, 6);
		LastAction = NMState == 0xB7 ? TEXT("punches from the top of the ladder") : TEXT("strikes from the ladder");
		break;
	}
	case 0x4C:
		// R at the top: the block
		PlayAnim(NMAnim(0x32BE), true, 6);
		LadderHold = 0;
		LadderStep = 5;
		LastAction = TEXT("blocks at the top of the ladder");
		break;
	case 0xBA:
		PlayAnim(NMAnim(0x32C1), false, 6);
		LastAction = TEXT("counters at the top of the ladder");
		break;
	case 0xB8:
	{
		// step 0: any other wrestler diving or reaching -> back to the top's idle
		const bool bBusy = Opponent && Opponent->State == ENMState::Ladder && (Opponent->LadderState == 0xB8 || Opponent->LadderState == 0xBD);
		const FNMMoveRow* M = bBusy ? nullptr : PickDiveRow();
		if (!M)
		{
			LadderState = 0xB1;
			PlayAnim(NMAnim(0x32BD), true, 0);
			LadderHold = 0;
			LadderStep = 1;
			break;
		}
		LadderDiveSlot = M->Slot;
		PlayAnim(NMAnim(0x32C4), false, 6);
		LastAction = TEXT("readies a dive off the ladder");
		break;
	}
	case 0xBB:
		PlayAnim(NMAnim(0x32C2), false, 6);
		LastAction = TEXT("countered at the top of the ladder");
		break;
	default:
		break;
	}
}

bool ANMWrestler::AttachToLadder()
{
	// func_8012A400: first in every on-ladder state
	ANMObject* L = LadderObj.Get();
	if (!bOnLadder || !L)
	{
		return false;
	}
	// the base: out from my side and along the ladder, taken from the orientation it draws
	const FVector Out = LadderSideNormal(L, LadderSide);
	const FVector Along = NM::Mirror(L->GetLogicOrientation().RotateVector(FVector::YAxisVector));
	const int32 Level = FMath::Clamp(LadderLevel, 0, 5);
	const FVector P = L->GetObjectLocation() + Out * LadderT().RungOut[Level] + Along * LadderT().RungAlong[Level];
	Ground = FVector2D(P);
	BaseZOffset = 0.f;
	BaseZOffset = P.Z - BaseZ();
	if (LadderAttachLevel != Level)
	{
		LadderAttachLevel = Level;
		PrevGround = Ground;
		PrevBaseZ = BaseZ();
	}
	// facing: at the ladder, against my side's normal
	const FVector2D N = FVector2D(Out);
	if (!N.IsNearlyZero())
	{
		Facing = VecYaw(-N);
	}
	// the lean he takes from the ladder (0xBC picks its landing by it)
	LadderLeanQ = L->LadderTilt();
	LadderRoll = LadderSide ? -L->GetA54() : L->GetA54();
	LadderPitch = ((((-L->GetA50() - 0x400) & 0xFFF) ^ 0x800) - 0x800) * (LadderSide ? -1 : 1);
	if (L->GetFlags() & 0x0008)
	{
		// the ladder is down and falling: state 0xBC
		LadderFallVel = -20.f;
		LadderState = 0xBC;
		LadderStep = 0;
		LastAction = TEXT("falls with the ladder");
		return true;
	}
	return false;
}

void ANMWrestler::LeaveLadder()
{
	if (ANMObject* L = LadderObj.Get())
	{
		if (L->Climber[LadderSide] == Slot)
		{
			L->Climber[LadderSide] = -1;
		}
	}
	bOnLadder = bLadderTop = false;
}

void ANMWrestler::LadderToGround()
{
	BaseZOffset = 0.f;
	FallVel = 0.f;
	PrevBaseZ = BaseZ();
	LadderAttachLevel = -1;
}

bool ANMWrestler::LadderFallLanded(bool bFoot) const
{
	const float G = (BaseZ() - BaseZOffset) + 10.f;
	if (!bFoot)
	{
		return PosedPelvisZ <= G;
	}
	// the right foot of the pose shown after the last update
	FTransform J;
	if (!ANMObject::LogicBoneWorld(this, ShownFrame, TEXT("foot.R"), J))
	{
		return BaseZOffset <= 10.f;
	}
	return float(NM::DrawnToGame(J.GetLocation()).Z) - (BaseZ() - BeginBaseZ) <= G;
}

void ANMWrestler::ReleaseDiveLadderSlot()
{
	if (!bDiveLadderSlot)
	{
		return;
	}
	bDiveLadderSlot = false;
	if (ANMObject* L = LadderObj.Get())
	{
		if (L->Climber[LadderSide] == Slot)
		{
			L->Climber[LadderSide] = -1;
		}
	}
}

bool ANMWrestler::IsLadderToppling() const
{
	const ANMObject* L = LadderObj.Get();
	return bOnLadder && L && L->IsToppling();
}

void ANMWrestler::StepLadderState(const FNMPadFrame& Pad)
{
	ANMObject* L = LadderObj.Get();
	if (!L)
	{
		LeaveLadder();
		LadderToGround();
		ApplyPosture(1, false);
		return;
	}
	const bool bUp = Pad.Stick.Y >= Config->StickThreshold, bDown = Pad.Stick.Y <= -Config->StickThreshold;
	// after any on-ladder anim ends: the top's idle at the top, else a rung's
	const auto ToIdle = [this]() { StartLadderState(LadderLevel == 5 ? 0xB1 : 0xAE); };
	switch (LadderState)
	{
	case 0xAA:
	{
		if (LadderStep == 0)
		{
			const bool bThere = PathAdvance();
			TurnToward(LadderTurnYaw, NM::AngleToDeg(0xE3));
			const bool bTurned = FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, LadderTurnYaw)) < 0.5f;
			if (bThere && bTurned)
			{
				if (L->IsToppling())
				{
					LeaveLadder();
					ApplyPosture(1, false);
					return;
				}
				PlayAnim(NMAnim(0x32A7), false, 2);
				LadderStep = 2;
			}
			// func_8012C928: the ladder follows my collision push
			const FVector2D Old = Ground;
			WorldCollide(8.f, MaskPelvisOnly, 0, nullptr, false);
			L->NudgeLadder(Ground - Old);
			return;
		}
		// step 2: the same push and the attachment; at the anim's end the first rung
		bOnLadder = true;
		const FVector2D Old = Ground;
		WorldCollide(8.f, MaskPelvisOnly, 0, nullptr, false);
		L->NudgeLadder(Ground - Old);
		if (AttachToLadder())
		{
			return;
		}
		if (AnimAtLastFrame())
		{
			LadderLevel = 1;
			ToIdle();
		}
		return;
	}
	case 0xAB:
		WorldCollide(4.f, MaskPelvisOnly, 0, nullptr, false);
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			LadderToGround();
			ApplyPosture(P >= 0 && P != 4 ? P : 1, false);
		}
		return;
	case 0xAC:
	case 0xAD:
	case 0xAF:
	case 0xB0:
		if (AttachToLadder())
		{
			return;
		}
		if (AnimAtLastFrame())
		{
			LadderLevel += (LadderState == 0xAC || LadderState == 0xAF) ? 1 : -1;
			bLadderTop = LadderState == 0xAF;
			ToIdle();
		}
		return;
	case 0xAE:
	case 0xB1:
	{
		if (AttachToLadder())
		{
			return;
		}
		if (L->IsToppling())
		{
			return;
		}
		// every test reads the held word
		if (bDown && (Pad.IsHeld(ENMButton::CUp) || Pad.IsHeld(ENMButton::CDown)))
		{
			StartLadderState(0xB6);
			return;
		}
		LadderHold = (bUp || bDown) ? LadderHold + 1 : 0;
		if (LadderState == 0xB1)
		{
			if (bUp && LadderHold >= 16)
			{
				StartLadderState(0xBD);
			}
			else if (bDown && LadderHold >= 16)
			{
				StartLadderState(0xB0);
			}
			else if (Pad.IsHeld(ENMButton::A))
			{
				StartLadderState(0xB8);
			}
			else if (Pad.IsHeld(ENMButton::B))
			{
				StartLadderState(0xB7);
			}
			else if (Pad.IsHeld(ENMButton::R))
			{
				StartLadderState(0x4C);
			}
			return;
		}
		if (Pad.IsHeld(ENMButton::B))
		{
			StartLadderState(0xB9);
		}
		else if (bUp)
		{
			StartLadderState(LadderLevel > 3 ? 0xAF : 0xAC);
		}
		else if (bDown && LadderHold >= 16)
		{
			StartLadderState(LadderLevel > 1 ? 0xAD : 0xAB);
		}
		return;
	}
	case 0xB6:
		if (LadderStep == 0)
		{
			if (AnimFramesLeft() <= 1)
			{
				LadderFallVel = -20.f;
				CommitAnimEnd();
				PlayAnim(NMAnim(0x32AD), true, 9);
				LadderStep = 2;
			}
			return;
		}
		if (LadderStep == 2)
		{
			// step 2: fall until the right foot, as last posed, reaches the ground
			WorldCollide(4.f, MaskWholeBody, 0, nullptr, false);
			BaseZOffset += LadderFallVel;
			LadderFallVel -= 3.f;
			if (LadderFallLanded(true))
			{
				LadderToGround();
				PlayAnim(NMAnim(0x32AE), false, 1);
				LadderStep = 3;
			}
			return;
		}
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			ApplyPosture(P >= 0 && P != 4 ? P : 1, false);
		}
		return;
	case 0xBD:
		StepLadderReach(Pad, bDown);
		return;
	default:
		StepLadderFight(Pad);
		return;
	}
}

void ANMWrestler::StepLadderReach(const FNMPadFrame& Pad, bool bDown)
{
	// func_8012BA50 (state 0xBD)
	ANMObject* L = LadderObj.Get();
	if (LadderStep < 5 && AttachToLadder())
	{
		return;
	}
	switch (LadderStep)
	{
	case 0:
		// any other wrestler diving off a ladder -> back to the top's idle
		if (Opponent && Opponent->State == ENMState::Ladder && Opponent->LadderState == 0xB8)
		{
			StartLadderState(0xB1);
			return;
		}
		PlayAnim(NMAnim(0x32C5), false, 6);
		LadderStep = 1;
		[[fallthrough]];
	case 1:
		// the presses needed = 40 - spirit / 5
		if (AnimFramesLeft() < 2)
		{
			LadderHold = 0;
			LadderPresses = 40 - FMath::TruncToInt(Spirit) / 5;
			const bool bUnder = FVector2D(L->GetObjectLocation()).Size() < 30.f;
			LadderStep = bUnder ? 3 : 2;
			PlayAnim(NMAnim(bUnder ? 0x32C6 : 0x32C9), bUnder, bUnder ? 0 : 6);
			UE_LOG(LogNMLadder, Log, TEXT("NMLADDER %s reaches: ladder %.1f from the ring's centre -> %s, %d presses to go"), *Row.DisplayName,
				FVector2D(L->GetObjectLocation()).Size(), bUnder ? TEXT("under the prize") : TEXT("out of reach"), LadderPresses + 1);
		}
		return;
	case 2:
		// out of reach, or gave up; at its end the top's idle
		if (AnimAtLastFrame())
		{
			StartLadderState(0xB1);
		}
		return;
	case 3:
		// at most one press an update on an A / B / L / R edge; no timer, no decay
		if (L->IsToppling())
		{
			return;
		}
		if (LossFlags & 0x801)
		{
			PlayAnim(NMAnim(0x32C9), false, 6);
			LadderStep = 2;
			return;
		}
		if (LadderPresses < 0)
		{
			PlayAnim(NMAnim(0x32C7), false, 6);
			LadderStep = 4;
			LastAction = TEXT("has the prize!");
			return;
		}
		if (Pad.WasPressed(ENMButton::A) || Pad.WasPressed(ENMButton::B) || Pad.WasPressed(ENMButton::L) || Pad.WasPressed(ENMButton::R))
		{
			--LadderPresses;
		}
		if (!bDown)
		{
			LadderHold = 0;
			return;
		}
		if (++LadderHold >= 16)
		{
			PlayAnim(NMAnim(0x32C9), false, 6);
			LadderStep = 2;
		}
		return;
	case 4:
		if (L->IsToppling())
		{
			return;
		}
		if ((LossFlags & 0x801) || (Opponent && (Opponent->LossFlags & 0x801)))
		{
			PlayAnim(NMAnim(0x32C9), false, 6);
			LadderStep = 2;
			return;
		}
		if (AnimFramesLeft() < 2)
		{
			// THE WIN: my current target takes the ladder loss flag
			if (Opponent)
			{
				Opponent->AddLossFlags(0x800);
				// the reacher is credited: with more than two bodies only his current target loses
				Opponent->CreditSlot = Slot;
			}
			bOnLadder = bLadderTop = false;
			L->Climber[LadderSide] = -1;
			L->KnockLadder(1, FVector2D::ZeroVector);
			if (Props && Props->GetPrize())
			{
				TakeObject(Props->GetPrize());
			}
			PlayAnim(NMAnim(0x32C8), false, 0);
			LadderStep = 5;
			UE_LOG(LogNMLadder, Log, TEXT("NMLADDER %s takes the prize"), *Row.DisplayName);
		}
		return;
	default:
		// step 5: the YOU GOT IT! banner just before the end
		if (AnimFramesLeft() == 1)
		{
			if (ANMReferee* Ref = Referee())
			{
				Ref->YouGotIt();
			}
		}
		if (AnimAtLastFrame())
		{
			ReleaseHeld(1);
			const int32 P = CommitAnimEnd();
			LadderToGround();
			ApplyPosture(P >= 0 && P != 4 ? P : 1, false);
		}
		return;
	}
}

// fights on the ladder

namespace
{
	// D_8014631C: the fall roll's rung value (per cent), levels 0..5
	FVector2D YawDirL(float Deg) { return FVector2D(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg))); }
}

void ANMWrestler::ReceiveLadderHit(ANMWrestler* Attacker, const FNMMoveRow& Strike)
{
	// func_80121330 landing on a wrestler on the ladder
	if (LadderState == 0xB2 || LadderState == 0xB3 || LadderState == 0xB5 || LadderState == 0xBC || (LadderState == 0xBD && LadderStep >= 5))
	{
		return;
	}
	const bool bLadderStrike = Attacker->State == ENMState::Ladder;
	if (LadderState == 0x4C && Strike.Grapple != ENMGrapple::ApronStrike && !Attacker->bWeaponSwing)
	{
		// the block at the top (the apron's hits cannot be blocked there). func_8012201C
		if (LadderHold < 3 && bLadderStrike && Attacker->LadderState == 0xB7)
		{
			StartLadderState(0xBA);
			Attacker->StartLadderState(0xBB);
			return;
		}
		LadderState = 0x4D;
		LadderStep = 4;
		PlayAnim(NMAnim(0x32BF), false, 6);
		LastAction = TEXT("blocks at the top of the ladder");
		return;
	}
	// bit 1 unless a weak or apron strike
	const bool bWeak = Strike.Grapple == ENMGrapple::StrikeWeak || Strike.Grapple == ENMGrapple::CornerStrike || Strike.Grapple == ENMGrapple::ApronStrike || bLadderStrike;
	LadderHitBits = bWeak ? 0 : 1;
	if (Strike.Grapple == ENMGrapple::Running || (Attacker->bWeaponSwing && Attacker->WeaponSwingKind == 1))
	{
		LadderHitBits |= 2;
	}
	LadderHitBy = Attacker;
	LadderHitRecord = Strike;
	LadderPrevState = LadderState;
	WeaponHitEffects(Attacker);
	StartLadderState(0xB2);
}

void ANMWrestler::StartLadderPull()
{
	// func_80126EEC: a victim on the ladder gives the pull-off pair
	ReleaseHeld(0);
	LadderObj = Opponent ? Opponent->LadderObj : nullptr;
	LadderState = 0xB4;
	LadderStep = 0;
	SetState(ENMState::Ladder);
	PlayAnim(NMAnim(Location == ENMLocation::Apron ? 0x32B7 : 0x32B6), false, Location == ENMLocation::Apron ? 2 : 3);
	LastAction = TEXT("pulls him off the ladder");
	if (Opponent)
	{
		Opponent->LadderHitBy = this;
		Opponent->StartLadderState(0xB5);
	}
}

void ANMWrestler::StartLadderFall(int32 NMState)
{
	// func_8012AF68: the ladder wobbles and the side is given back
	ANMObject* L = LadderObj.Get();
	if (L)
	{
		L->KnockLadder(1, FVector2D::ZeroVector);
		if (L->Climber[LadderSide] == Slot)
		{
			L->Climber[LadderSide] = -1;
		}
	}
	bOnLadder = bLadderTop = false;
	PlayAnim(NMAnim(NMState == 0xB5 ? 0x32B8 : 0x32B3), false, 9);
	LastAction = NMState == 0xB5 ? TEXT("pulled off the ladder") : TEXT("knocked off the ladder");
}

void ANMWrestler::StepLadderFight(const FNMPadFrame& Pad)
{
	ANMObject* L = LadderObj.Get();
	const auto ToIdle = [this]() { StartLadderState(LadderLevel == 5 ? 0xB1 : 0xAE); };
	const auto SelfRecord = [this](int32 Index, ANMWrestler* By)
	{
		if (const FNMMoveRow* Rec = Props ? Props->GenericRecord(Index) : nullptr)
		{
			ApplyHit(By ? By : this, *Rec);
		}
	};
	const auto Land = [this]()
	{
		// fall until the pelvis, as last posed, reaches the ground
		BaseZOffset += LadderFallVel;
		LadderFallVel -= 3.f;
		if (LadderFallLanded(false))
		{
			LadderToGround();
			return true;
		}
		return false;
	};
	switch (LadderState)
	{
	case 0xB2:
		if (AttachToLadder())
		{
			return;
		}
		if (LadderStep == 0)
		{
			ANMWrestler* By = LadderHitBy.Get();
			if (!(LadderHitBits & 4) && By)
			{
				ApplyHit(By, LadderHitRecord);
			}
			if (L)
			{
				L->KnockLadder((LadderHitBits & 2) ? 2 : 1, YawDirL(Facing));
			}
			// func_801128C8: the roll by rung and the two spirits, clamped
			const int32 OppSpirit = By ? FMath::TruncToInt(By->Spirit) : 50;
			const int32 P = FMath::Clamp((LadderT().FallRoll[FMath::Clamp(LadderLevel, 0, 5)] + OppSpirit / 5 - FMath::TruncToInt(Spirit) / 5) * 10, 0, 1000);
			const bool bFalls = (LadderHitBits & 1) || FMath::RandRange(0, 999) < P || LadderPrevState == 0xBD;
			UE_LOG(LogNMLadder, Log, TEXT("NMLADDER %s hit on rung %d (bits %d, fall chance %d per mille, was 0x%X): %s"), *Row.DisplayName, LadderLevel, LadderHitBits, P,
				LadderPrevState, bFalls ? TEXT("falls") : TEXT("hangs on"));
			if (bFalls)
			{
				StartLadderState(0xB3);
				return;
			}
			PlayAnim(NMAnim(LadderLevel == 5 ? 0x32C3 : 0x32B2), false, 6);
			LadderStep = 1;
			LastAction = TEXT("hangs on to the ladder");
			return;
		}
		if (AnimAtLastFrame())
		{
			ToIdle();
		}
		return;
	case 0xB3:
	case 0xB5:
	{
		const int32 First = LadderState == 0xB5 ? 0x32B8 : 0x32B3;
		if (LadderStep == 0)
		{
			if (AnimFramesLeft() <= 1)
			{
				LadderFallVel = -20.f;
				PlayAnim(NMAnim(First + 1), true, 9);
				LadderStep = 2;
			}
			return;
		}
		if (LadderStep == 2)
		{
			WorldCollide(4.f, MaskWholeBody, 0, nullptr, false);
			if (Land())
			{
				PlayAnim(NMAnim(First + 2), false, 1);
				LadderStep = 3;
			}
			return;
		}
		WorldCollide(4.f, MaskWholeBody, 0, nullptr, false);
		if (AnimAtLastFrame())
		{
			// the generic record on himself, then the posture -> state rule
			SelfRecord(LadderState == 0xB5 ? 0x53 : 0x52, LadderHitBy.Get() ? LadderHitBy.Get() : Opponent.Get());
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
	case 0xB4:
		WorldCollide(4.f, MaskWholeBody, 0, nullptr, false);
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	case 0xBC:
		// func_8012B86C: falling with the ladder
		if (LadderStep == 0)
		{
			if (Land())
			{
				bOnLadder = bLadderTop = false;
				if (L && L->Climber[LadderSide] == Slot)
				{
					L->Climber[LadderSide] = -1;
				}
				// the landing by the lean taken from the ladder
				const int32 U = FMath::Abs(LadderRoll) <= 0x200 ? (LadderPitch > 0 ? 3 : 1) : (LadderRoll < 1 ? 2 : 0);
				PlayAnim(NMAnim(0x32CA + U), false, 1);
				SelfRecord(0x51, this);
				LadderStep = 2;
				LastAction = TEXT("crashes down with the ladder");
			}
			return;
		}
		WorldCollide(4.f, MaskWholeBody, 0, nullptr, false);
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	case 0xB8:
		if (AttachToLadder())
		{
			return;
		}
		if (AnimFramesLeft() < 2)
		{
			// step 1: a toppling ladder takes him down with it
			if (L && L->IsToppling())
			{
				return;
			}
			const FNMMoveRow* M = PickDiveRow();
			if (!M)
			{
				M = FindMoveBySlot(LadderDiveSlot);
			}
			if (!M)
			{
				ToIdle();
				return;
			}
			DiveRow = *M;
			DiveRow.Damage *= 1.25f;
			bDiveLying = DiveSlotLying(DiveRow.Slot);
			bDiveFromLadder = true;
			// the side is given back in the flight frames (StepDive releases it)
			bDiveLadderSlot = L && L->Climber[LadderSide] == Slot;
			bOnLadder = bLadderTop = false;
			bApronRunDive = bSpringboard = bRopeOutside = bApronDiveIn = false;
			SetState(ENMState::Dive);
			LadderDiveScale = 1.25f;
			DiveStep = 0;
			RerunHandler();
		}
		return;
	case 0xB7:
	case 0xB9:
		// the punch at the top / the strike from a rung
		if (AttachToLadder())
		{
			return;
		}
		if (!bHitDone && Opponent && Notes.In(ENMWindow::Active) && LadderStrikeReaches())
		{
			bHitDone = true;
			Opponent->ReceiveHit(this, CurMove);
		}
		if (AnimAtLastFrame())
		{
			ToIdle();
		}
		return;
	case 0x4C:
		if (AttachToLadder())
		{
			return;
		}
		if (LadderStep <= 6)
		{
			LadderHold = FMath::Min(LadderHold + 1, 100);
			if (LadderHold > 5 && (!Pad.IsHeld(ENMButton::R) || (LossFlags & 5) || (L && L->IsToppling())))
			{
				PlayAnim(NMAnim(0x32BD), true, 6);
				LadderHold = 100;
				LadderStep = 7;
				LadderCount = 0;
			}
			return;
		}
		if (++LadderCount >= 6)
		{
			ToIdle();
		}
		return;
	case 0x4D:
		// blocked a hit at the top: a spirit record on himself, back to the block
		if (AttachToLadder())
		{
			return;
		}
		if (AnimAtLastFrame())
		{
			SelfRecord(3, this);
			LadderState = 0x4C;
			LadderStep = 6;
			LadderHold = 100;
			PlayAnim(NMAnim(0x32BE), true, 6);
		}
		return;
	case 0xBA:
		// the counter: at its end he punches back
		if (AttachToLadder())
		{
			return;
		}
		if (AnimAtLastFrame())
		{
			StartLadderState(0xB7);
		}
		return;
	case 0xBB:
		// countered: at its end the generic record
		if (AttachToLadder())
		{
			return;
		}
		if (AnimAtLastFrame())
		{
			SelfRecord(0x58, Opponent.Get());
			ToIdle();
		}
		return;
	default:
		if (!AttachToLadder())
		{
			ToIdle();
		}
		return;
	}
}

bool ANMWrestler::LadderStrikeReaches() const
{
	// func_8012069C: both modes use the strikes' own joint test against his head / pelvis
	return Opponent && Opponent->IsStrikeTarget() && StrikeContact();
}

bool ANMWrestler::StrikeLadder()
{
	ANMObject* L = Props ? Props->GetLadder() : nullptr;
	if (!L || L->GetHolder() || (L->GetFlags() & (0x0104 | ANMObject::FlagTopple)) != 0x0104 || !CurAnim || !Notes.In(ENMWindow::Active))
	{
		return false;
	}
	const FVector LP = L->GetObjectLocation();
	if (FMath::Abs(LP.Z - BaseZ()) >= 150.f)
	{
		return false;
	}
	bool bReach = false;
	if (bWeaponSwing)
	{
		FVector2D Centre;
		float R = 0.f, Y = 0.f;
		bReach = HeldObject && HeldObject->HitCircle(PosedPelvis, Centre, R, Y)
			&& FVector2D::Distance(Centre, FVector2D(LP)) <= R + 60.f && Y >= LP.Z - 126.f && Y <= LP.Z + 126.f;
	}
	else
	{
		for (int32 G : StrikeJoints())
		{
			FVector Mine;
			float R = 0.f;
			if (StrikeJoint(G, Mine, R) && FVector2D::Distance(FVector2D(Mine), FVector2D(LP)) <= R + 60.f && Mine.Z >= LP.Z - 126.f && Mine.Z <= LP.Z + 126.f)
			{
				bReach = true;
				break;
			}
		}
	}
	if (!bReach)
	{
		return false;
	}
	int32 Kind = CurMove.Grapple == ENMGrapple::Running ? 4 : 5;
	if (CurMove.Grapple == ENMGrapple::StrikeStrong || CurMove.Grapple == ENMGrapple::StrikeCombo || CurMove.Grapple == ENMGrapple::CrouchStrike)
	{
		Kind = 6;
	}
	if (bWeaponSwing)
	{
		Kind = WeaponSwingKind == 2 ? 4 : WeaponSwingKind == 1 ? 8 : 7;
		if (HeldObject)
		{
			HeldObject->PlaySound(this, 0);
		}
	}
	const FVector2D To = FVector2D(LP) - PelvisWorld();
	L->KnockLadder(Kind, To.IsNearlyZero() ? YawDirL(Facing) : To.GetSafeNormal());
	L->PlaySound(this, 3);
	UE_LOG(LogNMLadder, Log, TEXT("NMLADDER %s strikes the ladder (kind %d)"), *Row.DisplayName, Kind);
	return true;
}

void ANMWrestler::DiveAtLadder()
{
	// kind 3: always topples, along the dive; not by a dive that started from a ladder
	ANMObject* L = Props ? Props->GetLadder() : nullptr;
	if (bDiveFromLadder || !L || L->GetHolder() || (L->GetFlags() & (0x0104 | ANMObject::FlagTopple)) != 0x0104 || !CurAnim || !Notes.In(ENMWindow::Active))
	{
		return;
	}
	if (LadderStruckAnim.Get() == CurAnim && AnimFrame >= LadderStruckFrame)
	{
		return;
	}
	const FVector LP = L->GetObjectLocation();
	const FVector Limb = DiveLimbPoint();
	if (FVector2D::Distance(FVector2D(Limb), FVector2D(LP)) > 60.f || FMath::Abs(Limb.Z - LP.Z) > 150.f)
	{
		return;
	}
	LadderStruckAnim = CurAnim;
	LadderStruckFrame = AnimFrame;
	L->KnockLadder(3, YawDirL(DiveFace));
	L->PlaySound(this, 4);
	UE_LOG(LogNMLadder, Log, TEXT("NMLADDER %s dives into the ladder"), *Row.DisplayName);
}

ANMObject* ANMWrestler::LadderBodyTouched() const
{
	ANMObject* L = Props ? Props->GetLadder() : nullptr;
	if (!L || L->GetHolder() || (L->GetFlags() & (0x0104 | ANMObject::FlagTopple)) != 0x0104 || Location == ENMLocation::Apron || bOnLadder)
	{
		return nullptr;
	}
	const FVector LP = L->GetObjectLocation();
	if (FMath::Abs((LP.Z - 126.f) - BaseZ()) >= 150.f)
	{
		return nullptr;
	}
	const FVector2D Between = FVector2D(LP) - PelvisWorld();
	const FVector2D Dir = Between.IsNearlyZero() ? YawDirL(Facing) : Between.GetSafeNormal();
	FVector2D MeC;
	const float R = ShapeRadius(Dir, MeC) + 60.f;
	return R > FVector2D::Distance(MeC, FVector2D(LP)) ? L : nullptr;
}

void ANMWrestler::LadderRunCrash(int32 DownChance)
{
	// func_801112F0
	if (const FNMMoveRow* Rec = Props ? Props->GenericRecord(0x5C) : nullptr)
	{
		ApplyHit(this, *Rec);
	}
	const bool bDown = FMath::RandRange(0, 999) < DownChance;
	bWhipped = bStrongWhip = false;
	RunVel = FVector2D::ZeroVector;
	WalkDir = -1;
	bHitFromBehind = false;
	bHitRunning = false;
	bDownReact = false;
	bKnockedDown = false;
	HitOutcome = bDown ? 2 : 1;
	SetState(ENMState::HitReact);
	PlayAnim(NMAnim(bDown ? 0x3244 : 0x3243) ? NMAnim(bDown ? 0x3244 : 0x3243) : NMAnim(bDown ? 0x3115 : 0x30FD), false, 3);
	if (bHasLastFace)
	{
		PlaySurfaceImpact(LastFace);
	}
	LastAction = bDown ? TEXT("crashes into the ladder: down") : TEXT("crashes into the ladder: dazed");
}

bool ANMWrestler::RunIntoLadder()
{
	// a whipped runner into a climber knocks him off
	if (Opponent && TouchesOpponent())
	{
		if (bWhipped && Opponent->State == ENMState::Ladder && Opponent->bOnLadder && !Opponent->IsRunFlag())
		{
			const bool bStrong = bStrongWhip;
			UE_LOG(LogNMLadder, Log, TEXT("NMLADDER %s is whipped into %s on the ladder (%s)"), *Row.DisplayName, *Opponent->Row.DisplayName, bStrong ? TEXT("strong") : TEXT("weak"));
			LadderRunCrash();
			Opponent->LadderHitBy = this;
			Opponent->LadderPrevState = Opponent->LadderState;
			Opponent->StartLadderState(0xB2);
			Opponent->LadderHitBits = bStrong ? 7 : 5;
			return true;
		}
		return false;
	}
	ANMObject* L = LadderBodyTouched();
	if (!L)
	{
		return false;
	}
	if (!bWhipped)
	{
		// a wobble and the run stop
		UE_LOG(LogNMLadder, Log, TEXT("NMLADDER %s runs into the ladder"), *Row.DisplayName);
		L->KnockLadder(0, FVector2D::ZeroVector);
		StartRunStop();
		return true;
	}
	const bool bStrong = bStrongWhip;
	const FVector2D To = FVector2D(L->GetObjectLocation()) - PelvisWorld();
	UE_LOG(LogNMLadder, Log, TEXT("NMLADDER %s is whipped into the ladder (%s)"), *Row.DisplayName, bStrong ? TEXT("strong") : TEXT("weak"));
	LadderRunCrash();
	L->KnockLadder(bStrong ? 11 : 10, To.IsNearlyZero() ? YawDirL(Facing) : To.GetSafeNormal());
	return true;
}

void ANMWrestler::DevWhipRun(float Yaw, bool bStrong)
{
	// the end of the whipped victim's run: the run stop at the run speed
	Facing = Yaw;
	bWhipped = true;
	bStrongWhip = bStrong;
	bCornerRun = false;
	bNoInputRun = false;
	SetState(ENMState::Run);
	RunStep = 2;
	RopeHits = 0;
	RunVel = YawDirL(Facing) * RunSpeed();
	bStickWasActive = true;
	LastAction = TEXT("whipped (probe)");
	RerunHandler();
}

