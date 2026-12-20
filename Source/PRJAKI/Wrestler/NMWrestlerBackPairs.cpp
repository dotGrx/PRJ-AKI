// ANMWrestler: the C buttons of a hold from behind: C-up lifts and walks him, C-down drags him.

#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMMoveTuningData.h"
#include "Core/NMTableAsset.h"

#include "Arena/NMProps.h"
#include "Arena/NMRopes.h"
#include "Wrestler/NMAnimNotifies.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMBackPair, Log, All);

namespace
{
	struct FBackTTables
	{
		int16 T[4][10] = {};
	};
	/** UNMMoveTuningData in the shapes this file's code reads, made again when the asset changes (game thread only). */
	const FBackTTables& BackT()
	{
		static TNMTableCache<FBackTTables> Cache;
		return Cache.Get([](FBackTTables& T)
		{
			const UNMMoveTuningData& D = UNMMoveTuningData::Get();
			(void)D;
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Clips = [](const TArray<TSoftObjectPtr<UAnimMontage>>& L, int32* Out, int32 N, int32 Less) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I].IsNull() ? 0 : NMMoveTuning::AnimId(L[I]) - Less; } };
			(void)Ints; (void)Floats; (void)Clips;
			for (int32 R = 0; R < 4 && R < D.CarryRollChances.Num(); ++R) { for (int32 C = 0; C < 10 && C < D.CarryRollChances[R].Values.Num(); ++C) { T.T[R][C] = int16(D.CarryRollChances[R].Values[C]); } }
		});
	}
}

namespace
{
	constexpr uint32 BMaskWhole = 0xFFFFE, BMaskPelvis = 0x2;

	FVector2D BYawDir(float Deg)
	{
		const float R = FMath::DegreesToRadians(Deg);
		return FVector2D(FMath::Cos(R), FMath::Sin(R));
	}

	FVector2D DPadMove(int32 Bits, float Speed)
	{
		FVector2D V = FVector2D::ZeroVector;
		if (Bits & 0x800) V.Y = Speed;
		if (Bits & 0x100) V.X = Speed;
		if (Bits & 0x400) V.Y = -Speed;
		if (Bits & 0x200) V.X = -Speed;
		if (V.X != 0.f && V.Y != 0.f)
		{
			V *= 0.70710677f;
		}
		return V;
	}

	int32 CarryRollP(int32 MyBand, int32 HisBand, bool bMySpecial, float HisHealth)
	{
		if (bMySpecial)
		{
			return 1000;
		}
		const int32 D = HisBand - MyBand;
		const int32 Row = FMath::Clamp(D < 0 ? 0 : D + 1, 0, 3);
		for (int32 i = 0; i < 5; ++i)
		{
			if (HisHealth >= BackT().T[Row][i * 2])
			{
				return BackT().T[Row][i * 2 + 1];
			}
		}
		return BackT().T[Row][9];
	}
}

bool ANMWrestler::StartBackPair(bool bCUp)
{
	ANMWrestler* V = Opponent;
	if (!V || !NMAnim(bCUp ? 0x316B : 0x3161) || !V->NMAnim(bCUp ? 0x316C : 0x3162))
	{
		UE_LOG(LogNMBackPair, Warning, TEXT("%s: back grapple %s = pair %s - anims not baked: hold continues"), *Row.DisplayName,
			bCUp ? TEXT("C-up") : TEXT("C-down"), bCUp ? TEXT("0x81 / 0x82") : TEXT("0x7F / 0x80"));
		return false;
	}
	Back9C = V->Back9C = 0;
	BackStep = V->BackStep = 0;
	BackSlideLeft = V->BackSlideLeft = 0;
	bBackApron = V->bBackApron = false;
	if (!bCUp && bCornerGrapple)
	{
		BackSlideLeft = -1;
	}
	WalkDir = V->WalkDir = -1;
	SetState(bCUp ? ENMState::BackCarry : ENMState::BackDrag, ENMSet::Pair);
	V->SetState(bCUp ? ENMState::BackCarried : ENMState::BackDragged, ENMSet::Pair);
	LastAction = bCUp ? TEXT("back hold: lift (C-up)") : TEXT("back hold: drag (C-down)");
	V->LastAction = bCUp ? TEXT("held up from behind") : TEXT("dragged from behind");
	UE_LOG(LogNMBackPair, Log, TEXT("%s: back grapple %s -> pair %s"), *Row.DisplayName, bCUp ? TEXT("C-up") : TEXT("C-down"),
		bCUp ? TEXT("0x81 / 0x82") : TEXT("0x7F / 0x80"));
	return true;
}

bool ANMWrestler::StartApronBackHold()
{
	ANMWrestler* V = Opponent;
	if (!V)
	{
		return false;
	}
	for (int32 Id = 0x315B; Id <= 0x3160; ++Id)
	{
		if (!(((Id & 1) ? this : V)->NMAnim(Id)))
		{
			UE_LOG(LogNMBackPair, Warning, TEXT("%s: apron grab from behind = pair 0x7F / 0x80 - anim 0x%04X not baked: the lock-up instead"), *Row.DisplayName, Id);
			return false;
		}
	}
	if (!StartBackPair(false))
	{
		return false;
	}
	bBackApron = V->bBackApron = true;
	BackSlideLeft = 0;
	LastAction = TEXT("apron grab from behind: the hold through the ropes");
	V->LastAction = TEXT("held through the ropes from behind");
	return true;
}

void ANMWrestler::BackPairEnd(int32 Flags)
{
	if (!AnimAtLastFrame())
	{
		return;
	}
	if ((Flags & 0x40) && Props && Opponent)
	{
		static const uint8 DB00[0x40] = { 0x0, 0x0, 0x0, 0x0, 0xb, 0x10, 0xc, 0x2, 0x6a, 0x6, 0x1c, 0xe, 0xf, 0xa, 0x1, 0x14, 0x15,
			0x16, 0x5, 0x7, 0x8, 0x9, 0x5d, 0x1d, 0x1e, 0x1b, 0x52, 0x53, 0x58, 0x20, 0x50, 0x5a, 0x5b, 0x31, 0x32, 0x33, 0x34, 0x40,
			0x3f, 0x0, 0x7, 0x7, 0x7, 0x7, 0x7, 0x7, 0x0, 0x0, 0x2e, 0x3f, 0x2e, 0x3f, 0x2e, 0x3f, 0x2e, 0x3f, 0x2e, 0x40, 0x2e, 0x41,
			0x2e, 0x42, 0x0, 0x0 };
		if (const FNMMoveRow* Rec = Props->GenericRecord(DB00[Flags & 0x3F]))
		{
			ApplyHit(Opponent, *Rec);
		}
	}
	const int32 P = CommitAnimEnd();
	ApplyPosture(P, (Flags & 0x200) != 0);
}

void ANMWrestler::StepBackDrag(const FNMPadFrame& Pad, float CameraYawDeg)
{
	ANMWrestler* V = Opponent;
	if (!V)
	{
		SetState(ENMState::Recover);
		return;
	}
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		switch (BackStep)
		{
		case 0:
			F80 |= 1;
			if (BackSlideLeft == -1)
			{
				const FVector2D Target = V->PosedPelvis - BYawDir(V->Facing) * 53.5f;
				const FVector2D MyPelvis = PosedPelvis;
				PrevGround += MyPelvis - Ground;
				Ground = MyPelvis;
				BackSlide = (Target - Ground) / 6.f;
				BackSlideLeft = 6;
			}
			PlayNM(bBackApron ? 0x315B : 0x3161, 2);
			BackStep = 1;
			[[fallthrough]];
		case 1:
			if (BackSlideLeft > 0)
			{
				Ground += BackSlide;
				--BackSlideLeft;
			}
			if (AnimA2() >= 1)
			{
				return;
			}
			BackDragDist = float(FVector2D::Distance(Ground, V->Ground));
			PlayNM(bBackApron ? 0x315D : 0x3163, 0);
			BackStep = 2;
			return;
		case 2:
		{
			if (!bBackApron)
			{
				F80 |= 0x240;
			}
			if (V->State != ENMState::BackDragged)
			{
				BackStep = 3;
				return;
			}
			if (bBackApron)
			{
				const FVector2D Before = Ground;
				const FVector2D AN = ANMRopes::Outward(TransitSide), AA = ANMRopes::AlongAxis(TransitSide);
				const int32 Held = DPadBits(Pad, CameraYawDeg) & 0xF00;
				const float Want = Held ? float(FVector2D::DotProduct(DPadMove(Held, 1.f), AA)) : 0.f;
				if (FMath::Abs(Want) > 0.5f)
				{
					Ground += AA * (Want > 0.f ? 1.5f : -1.5f);
				}
				const float Al = FMath::Clamp(float(FVector2D::DotProduct(Ground, AA)), -NM::Ring().ApronAlongMax, NM::Ring().ApronAlongMax);
				Ground = AN * float(FVector2D::DotProduct(Ground, AN)) + AA * Al;
				V->Ground += Ground - Before;
				if (Pad.WasPressed(ENMButton::R))
				{
					Back9C |= 1;
				}
				if (!(Back9C & 3))
				{
					return;
				}
				Back9C |= 4;
				BackStep = 3;
				continue;
			}
			const FVector2D Before = Ground;
			const int32 Dir = DPadBits(Pad, CameraYawDeg) & 0xF00;
			if (Dir)
			{
				Ground += DPadMove(Dir, 1.5f);
			}
			WorldCollide(4.f, BMaskWhole, 0, nullptr, false);
			V->Ground += Ground - Before;
			WorldCollide(2.f, BMaskPelvis, 0, V, false);
			int32 Turn = Pad.IsHeld(ENMButton::A) ? 0x22 : 0;
			if (Pad.IsHeld(ENMButton::B))
			{
				Turn = -0x22;
			}
			Facing = FRotator::NormalizeAxis(Facing - NM::AngleToDeg(Turn));
			V->Facing = Facing;
			Ground = V->Ground + BYawDir(V->Facing + 180.f) * BackDragDist;
			if (Pad.WasPressed(ENMButton::R))
			{
				Back9C |= 1;   // the referee stops the fight through its own states in the port
			}
			if (!(Back9C & 3))
			{
				return;
			}
			Back9C |= 4;
			BackStep = 3;
			continue;
		}
		case 3:
			PlayNM(bBackApron ? 0x315F : (V->State == ENMState::BackDragged && (Back9C & 1)) ? 0x3165 : 0x3167, 0);
			BackStep = 4;
			[[fallthrough]];
		case 4:
			F80 |= 1;
			WorldCollide(2.f, BMaskPelvis, 0, nullptr, false);
			BackPairEnd(0);
			return;
		default:
			return;
		}
	}
}

void ANMWrestler::StepBackDragged(const FNMPadFrame& Pad)
{
	ANMWrestler* A = Opponent;
	if (!A)
	{
		SetState(ENMState::Recover);
		return;
	}
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		switch (BackStep)
		{
		case 0:
			if (!A->bBackApron)
			{
				PlayNM(0x3162, 6);
				BackStep = 2;
				return;
			}
			{
				const FVector2D P = PosedPelvis;
				PrevGround += P - Ground;
				Ground = P;
				BackSlide = (A->Ground + BYawDir(A->Facing) * 73.f - Ground) / 6.f;
				BackTurn = FMath::FindDeltaAngleDegrees(Facing, A->Facing) / 6.f;
				BackSlideLeft = 6;
				PlayNM(A->CurAnimId() + 1, 2);
				BackStep = 1;
			}
			[[fallthrough]];
		case 1:
			if (BackSlideLeft > 0)
			{
				Ground += BackSlide;
				Facing = FRotator::NormalizeAxis(Facing + BackTurn);
			}
			if (--BackSlideLeft <= 0)
			{
				BackStep = 2;
			}
			return;
		case 2:
		{
			if (AnimA2() > 0)
			{
				return;
			}
			PlayNM(A->CurAnimId() + 1, 0);
			int32 T = 0;
			if (!IsSpecial())
			{
				T = FMath::Max(0, (FMath::RoundToInt(A->Spirit) / 2 + 200 - (FMath::RoundToInt(Spirit) / 4 + FMath::RoundToInt(Condition))) / 2);
			}
			if (A->bStrongGrapple)
			{
				T += T / 2;
			}
			EscapeTimer = T;
			MashCount = 0;
			MashCooldown = 2;
			BackStep = 3;
			return;
		}
		case 3:
			if (!A->bBackApron)
			{
				F80 |= 0x280;
			}
			if (A->State == ENMState::BackDrag)
			{
				if (A->Back9C & 4)
				{
					BackStep = 4;
					continue;
				}
				--EscapeTimer;
				if (MashTickN(Pad, 4) == 1)
				{
					--EscapeTimer;
				}
				if (EscapeTimer < 0)
				{
					if (AnalogDeflected(Pad))
					{
						EscapeTimer = 0;
					}
					else
					{
						A->Back9C |= 2;
						LastAction = TEXT("escaped the drag");
					}
				}
				if (!A->bBackApron)
				{
					WorldCollide(2.f, BMaskPelvis, 0, A, false);
				}
				return;
			}
			BackStep = 4;
			return;
		case 4:
			PlayNM(bBackApron ? 0x3160 : (A->State == ENMState::BackDrag && (A->Back9C & 1)) ? 0x3166 : 0x3168, 0);
			BackStep = 5;
			[[fallthrough]];
		case 5:
			F80 |= 1;
			WorldCollide(2.f, BMaskPelvis, 0, nullptr, false);
			BackPairEnd(0);
			return;
		default:
			return;
		}
	}
}

void ANMWrestler::StepBackCarry(const FNMPadFrame& Pad, float CameraYawDeg)
{
	ANMWrestler* V = Opponent;
	if (!V)
	{
		SetState(ENMState::Recover);
		return;
	}
	switch (BackStep)
	{
	case 0:
	{
		// dev switch -NMCarryRoll=<0..1> forces the lift roll
		float Forced = -1.f;
		const bool bForced = FParse::Value(FCommandLine::Get(), TEXT("NMCarryRoll="), Forced);
		const int32 P = CarryRollP(ReversalParam() / 3, V->ReversalParam() / 3, IsSpecial(), V->HealthForRolls());
		const bool bOk = bForced ? FMath::FRand() < Forced : (P > 0 && FMath::RandRange(0, 999) <= FMath::Min(P, 1000));
		if (bOk)
		{
			PlayNM(0x316B, 3);
			BackStep = 1;
		}
		else
		{
			Back9C |= 8;
			PlayNM(0x3179, 3);
			BackStep = 6;
			LastAction = TEXT("lift failed");
		}
		return;
	}
	case 1:
		WorldCollide(4.f, BMaskWhole, 0, V, true);
		if (AnimA2() > 0)
		{
			return;
		}
		PlayNM(0x316D, 1);
		Back9C &= ~0x14;
		BackStep = 2;
		return;
	case 2:
	{
		F80 |= 0x140;
		if ((Back9C & 1) || Pad.WasPressed(ENMButton::R))
		{
			Back9C |= 1;
			PlayNM(0x316F, 1);
			BackStep = 3;
			return;
		}
		if (Back9C & 0x10)
		{
			PlayNM(bBackHitBehind ? 0x3177 : 0x3175, 1);
			BackStep = 4;
			LastAction = TEXT("the man he held is hit");
			return;
		}
		if (Back9C & 4)
		{
			PlayNM(0x3171, 1);
			BackStep = 5;
			LastAction = TEXT("hit while holding a man up");
			return;
		}
		if (Back9C & 2)
		{
			// the victim got out: the counter plays at once, the pair swapped
			if (const FNMMoveRow* Rev = V->FindMoveBySlot(0xA8))
			{
				StartImmediateCounter(V, *Rev, TEXT("escaped the lift"), 1, 1);
			}
			return;
		}
		const FVector2D Before = Ground;
		const int32 Dir = DPadBits(Pad, CameraYawDeg) & 0xF00;
		if (Dir)
		{
			Ground += DPadMove(Dir, 1.5f);
		}
		WorldCollide(4.f, BMaskWhole, 0, nullptr, false);
		WorldCollide(1.f, BMaskPelvis, 0, nullptr, false);
		V->Ground += Ground - Before;
		V->WorldCollide(1.f, BMaskPelvis, 0, this, false);
		int32 Turn = Pad.IsHeld(ENMButton::A) ? 0x22 : 0;
		if (Pad.IsHeld(ENMButton::B))
		{
			Turn -= 0x22;
		}
		Facing = FRotator::NormalizeAxis(Facing - NM::AngleToDeg(Turn));
		V->Facing = FRotator::NormalizeAxis(V->Facing - NM::AngleToDeg(Turn));
		return;
	}
	case 3:
		GroundPairCollide(4.f, BMaskWhole, 4.f, ENMState::BackCarried);
		BackPairEnd(0);
		return;
	case 4:
		WorldCollide(2.f, BMaskWhole, 0, nullptr, false);
		BackPairEnd(0);
		return;
	case 5:
		GroundPairCollide(4.f, BMaskWhole, 4.f, ENMState::BackCarried);
		if (AnimAtLastFrame() && BackHitter)
		{
			CreditSlot = BackHitter->Slot;
			ApplyHit(BackHitter, BackHitRecord);
			BackHitter = nullptr;
		}
		BackPairEnd(0x200);
		return;
	case 6:
		GroundPairCollide(4.f, BMaskWhole, 4.f, ENMState::BackCarried);
		BackPairEnd(0x259);
		return;
	default:
		return;
	}
}

void ANMWrestler::StepBackCarried(const FNMPadFrame& Pad)
{
	ANMWrestler* A = Opponent;
	if (!A)
	{
		SetState(ENMState::Recover);
		return;
	}
	switch (BackStep)
	{
	case 0:
		if (A->Back9C & 8)
		{
			PlayNM(0x317A, 3);
			BackStep = 6;
			return;
		}
		PlayNM(0x316C, 3);
		BackStep = 1;
		return;
	case 1:
		if (AnimA2() > 0)
		{
			return;
		}
		PlayNM(0x316E, 1);
		EscapeTimer = IsSpecial() ? 0 : FMath::Max(0, (FMath::RoundToInt(A->Spirit) / 2 + 300
			- (FMath::RoundToInt(Spirit) / 4 + FMath::RoundToInt(Condition))) / 2);
		MashCount = 0;
		MashCooldown = 2;
		BackStep = 2;
		return;
	case 2:
	{
		F80 |= 0x180;
		WorldCollide(4.f, BMaskWhole, 0, A, true);
		if (A->Back9C & 1)
		{
			PlayNM(0x3170, 1);
			BackStep = 3;
			return;
		}
		if (A->Back9C & 0x10)
		{
			PlayNM(A->bBackHitBehind ? 0x3178 : 0x3176, 1);
			BackStep = 4;
			return;
		}
		if (A->Back9C & 4)
		{
			PlayNM(0x3172, 1);
			BackStep = 5;
			return;
		}
		if (A->Back9C & 2)
		{
			return;
		}
		--EscapeTimer;
		if (MashTickN(Pad, 4) == 1)
		{
			--EscapeTimer;
		}
		if (EscapeTimer >= 0)
		{
			return;
		}
		if (AnalogDeflected(Pad))
		{
			EscapeTimer = 0;
			return;
		}
		if (FindMoveBySlot(0xA8))
		{
			A->Back9C |= 2;
			LastAction = TEXT("escaped the lift");
			return;
		}
		UE_LOG(LogNMBackPair, Error, TEXT("%s: escaped the 0x81 lift but slot 0xA8 is not exported: he lets go instead"), *Row.DisplayName);
		A->Back9C |= 1;
		return;
	}
	case 3: case 5: case 6:
		GroundPairCollide(4.f, BMaskWhole, 4.f, ENMState::BackCarry);
		BackPairEnd(0);
		return;
	case 4:
		WorldCollide(2.f, BMaskWhole, 0, nullptr, false);
		if (AnimAtLastFrame() && BackHitter)
		{
			Opponent = BackHitter;
			CreditSlot = BackHitter->Slot;
			ApplyHit(BackHitter, BackHitRecord);
			BackHitter = nullptr;
		}
		BackPairEnd(0x200);
		return;
	default:
		return;
	}
}

