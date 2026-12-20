// ANMWrestler: VPW2's shoot fighting, which No Mercy dropped (Docs/PRJAKI_ShootFighting.md): the takedown, the climb-on
// and the mount. VPW2 file f = NM anim f + 0x1262; the notifies are VPW2's, since NM changed them.

#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMMoveTuningData.h"
#include "Core/NMTableAsset.h"

#include "Arena/NMProps.h"
#include "Match/NMReferee.h"
#include "Wrestler/NMAnimNotifies.h"
#include "Animation/AnimMontage.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMShoot, Log, All);

namespace
{
	struct FShootTTables
	{
		int32 ClimbOn[4] = {}, KnockOffChance[3] = {};
	};
	const FShootTTables& ShootT()
	{
		static TNMTableCache<FShootTTables> Cache;
		return Cache.Get([](FShootTTables& T)
		{
			const UNMMoveTuningData& D = UNMMoveTuningData::Get();
			(void)D;
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Clips = [](const TArray<TSoftObjectPtr<UAnimMontage>>& L, int32* Out, int32 N, int32 Less) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I].IsNull() ? 0 : NMMoveTuning::AnimId(L[I]) - Less; } };
			(void)Ints; (void)Floats; (void)Clips;
			Clips(D.ShootClimbOn, T.ClimbOn, 4, 0);
			Ints(D.ShootKnockOffChance, T.KnockOffChance, 3);
		});
	}
}

namespace
{
	constexpr int32 TakedownFront = 0x317F, TakedownBack = 0x31A2;
	constexpr int32 IdleFront = 0x3181, IdleBack = 0x31A4;
	constexpr int32 OffFront = 0x3183, OffBack = 0x31A6;
	constexpr int32 StrikeFront = 0x3185, StrikeBack = 0x31A8;
	constexpr int32 HitBackFront = 0x318F, HitBackBack = 0x31B0;
	constexpr int32 ToBack = 0x3193;
	constexpr int32 KOFront = 0x3195, KOBack = 0x31B4;
	constexpr int32 TauntFront = 0x3199, TauntBack = 0x31B8;
	constexpr int32 TauntTakeFront = 0x319D, TauntTakeBack = 0x31BC;
	constexpr int32 DirMask[5] = { 0, 0x800, 0x100, 0x400, 0x200 };
	constexpr uint32 ShootMaskWhole = 0xFFFFE;

	FVector2D SYawDir(float Deg)
	{
		const float R = FMath::DegreesToRadians(Deg);
		return FVector2D(FMath::Cos(R), FMath::Sin(R));
	}

	/** func3_801408D8: per mille, n >= 999 always. */
	bool ShootRoll(int32 PerMille)
	{
		return PerMille > 0 && FMath::RandRange(0, 999) <= PerMille;
	}

	/** 1 up, 2 right, 3 down, 4 left, 0 none. */
	int32 MountDirOf(int32 Bits)
	{
		return (Bits & 0x800) ? 1 : (Bits & 0x100) ? 2 : (Bits & 0x400) ? 3 : (Bits & 0x200) ? 4 : 0;
	}
}

const FNMMoveRow* ANMWrestler::MountRecord(int32 Index) const
{
	const FNMMoveRow* Rec = Props ? Props->NamedRecord(*FString::Printf(TEXT("VM_%02X"), Index)) : nullptr;
	if (!Rec)
	{
		UE_LOG(LogNMShoot, Warning, TEXT("NMSHOOT no record VM_%02X (run the data import)"), Index);
	}
	return Rec;
}

void ANMWrestler::MountPlay(int32 Id, int32 Blend)
{
	MountClip = Id;
	PlayNM(Id, Blend, true);
}

void ANMWrestler::StartShootTakedown()
{
	ANMWrestler* V = Opponent;
	// func3_8013A198
	bShootBack = V->bShootBack = IsBehindOpponent();
	ShootStep = V->ShootStep = 0;
	WalkDir = V->WalkDir = -1;
	SetState(ENMState::ShootTakedown, ENMSet::Pair);
	V->SetState(ENMState::ShootTakedownVictim, ENMSet::Pair);
	LastAction = bShootBack ? TEXT("shoot takedown (from behind)") : TEXT("shoot takedown");
	V->LastAction = TEXT("taken down");
	UE_LOG(LogNMShoot, Log, TEXT("NMSHOOT %s takes %s down (%s)"), *Row.DisplayName, *V->Row.DisplayName, bShootBack ? TEXT("rear") : TEXT("front"));
}

void ANMWrestler::StepShootTakedown()
{
	ANMWrestler* V = Opponent;
	if (!V || V->State != ENMState::ShootTakedownVictim)
	{
		SetState(ENMState::Recover);
		return;
	}
	F80 |= 1;
	if (ShootStep == 0)
	{
		const FVector2D MyPelvis = PosedPelvis;
		PrevGround += MyPelvis - Ground;
		Ground = MyPelvis;
		MountPlay(bShootBack ? TakedownBack : TakedownFront, 2);
		ShootStep = 1;
		return;
	}
	// VPW2 has no pair push for the takedown: the mount's push keeps the pair off the ropes
	WorldCollide(4.f, ShootMaskWhole, 0, V, false);
	if (AnimAtLastFrame())
	{
		CommitAnimEnd();
		V->CommitAnimEnd();
		EnterMountPair(bShootBack);
	}
}

void ANMWrestler::StepShootTakedownVictim()
{
	ANMWrestler* A = Opponent;
	if (!A || A->State != ENMState::ShootTakedown)
	{
		if (State == ENMState::ShootTakedownVictim)
		{
			SetState(ENMState::Recover);
		}
		return;
	}
	F80 |= 1;
	if (ShootStep == 0)
	{
		const float XSign = NM::DrawSpace() ? -1.f : 1.f;
		const FVector2D ModelX = SYawDir(A->Facing + 90.f * XSign), ModelZ = SYawDir(A->Facing);
		const FVector2D Local = bShootBack ? FVector2D(5.f, 73.5f) : FVector2D(-5.f, 63.5f);
		const FVector2D Target = A->Ground + ModelX * Local.X + ModelZ * Local.Y;
		const float TargetFacing = bShootBack ? A->Facing : FRotator::NormalizeAxis(A->Facing + 180.f);
		const FVector2D MyPelvis = PosedPelvis;
		PrevGround += MyPelvis - Ground;
		Ground = MyPelvis;
		ShootSlide = (Target - Ground) / 6.f;
		ShootTurn = FMath::FindDeltaAngleDegrees(Facing, TargetFacing) / 6.f;
		ShootSlideLeft = 6;
		MountPlay((A->MountClip ? A->MountClip : (bShootBack ? TakedownBack : TakedownFront)) + 1, 2);
		ShootStep = 1;
		return;
	}
	if (ShootSlideLeft > 0)
	{
		Ground += ShootSlide;
		Facing = FRotator::NormalizeAxis(Facing + ShootTurn);
		--ShootSlideLeft;
	}
	WorldCollide(4.f, ShootMaskWhole, 0, A, false);
}

bool ANMWrestler::StartMountApproach()
{
	// func3_8014F3AC: the pin button's gates passed and params +0x30 & 0x4000
	ANMWrestler* V = Opponent;
	ReleaseHeld(0);
	ShootStep = V->ShootStep = 0;
	WalkDir = V->WalkDir = -1;
	Mount2BA = 0;
	SetState(ENMState::MountApproach, ENMSet::Pair);
	V->SetState(ENMState::MountApproached, ENMSet::Pair);
	LastAction = TEXT("mount: climbing on");
	V->LastAction = TEXT("being mounted");
	UE_LOG(LogNMShoot, Log, TEXT("NMSHOOT %s climbs onto %s (posture %d)"), *Row.DisplayName, *V->Row.DisplayName, V->DownPosture);
	StepMountApproach();
	return true;
}

void ANMWrestler::StepMountApproach()
{
	ANMWrestler* V = Opponent;
	if (!V || V->State != ENMState::MountApproached)
	{
		SetState(ENMState::Recover);
		return;
	}
	F80 |= 1;
	const bool bFaceDown = (V->DownPosture & 1) != 0;
	switch (ShootStep)
	{
	case 0:
	{
		UAnimMontage* Walk = BaseAnim(TEXT("WalkForward"));
		PlayAnim(Walk ? Walk : BaseAnim("Idle"), true, 3);
		ShootStep = 1;
		return;
	}
	case 1:
	{
		if (V->ShootStep == 0)
		{
			V->SettleLyingLoop();
		}
		const float XSign = NM::DrawSpace() ? -1.f : 1.f;
		const FVector2D ModelX = SYawDir(V->Facing + 90.f * XSign), ModelZ = SYawDir(V->Facing);
		const FVector2D BodyRoot = V->PelvisWorld();
		const FVector2D Rel = PelvisWorld() - BodyRoot;
		const int32 Side = FVector2D::DotProduct(Rel, ModelX) >= 0.f ? 1 : 0;
		const FVector2D Spot = BodyRoot + ModelX * (Side ? 90.f : -90.f) + ModelZ * (bFaceDown ? 5.f : -5.f);
		MountTargetFacing = FRotator::NormalizeAxis(V->Facing + NM::AngleToDeg(Side ? -0x400 : 0x400) * XSign);
		MountApproachIndex = Side + (bFaceDown ? 2 : 0);
		PathBegin(Spot);
		ShootStep = 2;
	}
		[[fallthrough]];
	case 2:
	{
		PathCollide(4.f, ShootMaskWhole);
		const bool bPathDone = PathAdvance();
		const float Left = FMath::FindDeltaAngleDegrees(Facing, MountTargetFacing);
		const bool bTurned = FMath::Abs(Left) < NM::AngleToDeg(0x38);
		Facing = bTurned ? MountTargetFacing : FRotator::NormalizeAxis(Facing + FMath::Sign(Left) * NM::AngleToDeg(0x38));
		if (bPathDone && bTurned)
		{
			MountPlay(ShootT().ClimbOn[MountApproachIndex & 3], 2);
			ShootStep = 3;
		}
		return;
	}
	case 3:
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			V->CommitAnimEnd();
			EnterMountPair(bFaceDown);
		}
		return;
	default:
		return;
	}
}

void ANMWrestler::StepMountApproached()
{
	ANMWrestler* A = Opponent;
	if (!A || A->State != ENMState::MountApproach)
	{
		if (State == ENMState::MountApproached)
		{
			GoDown(DownPosture);
		}
		return;
	}
	F80 |= 1;
	if (ShootStep == 0)
	{
		SettleLyingLoop();
		ShootStep = 1;
		return;
	}
	if (ShootStep == 1 && A->ShootStep == 3)
	{
		MountPlay(A->MountClip + 1, 6);
		ShootStep = 2;
	}
}

void ANMWrestler::EnterMountPair(bool bFaceDown)
{
	// func3_800F9138
	ANMWrestler* V = Opponent;
	bMountFaceDown = V->bMountFaceDown = bFaceDown;
	ShootStep = V->ShootStep = 0;
	Mount2BA = 0;
	V->Mount2BA = 0;
	V->DownPosture = bFaceDown ? 21 : 20;
	V->bDownFaceUp = !bFaceDown;
	SetState(ENMState::Mount, ENMSet::Pair);
	V->SetState(ENMState::Mounted, ENMSet::Pair);
	LastAction = bFaceDown ? TEXT("back mount") : TEXT("mount");
	V->LastAction = TEXT("mounted");
	UE_LOG(LogNMShoot, Log, TEXT("NMSHOOT %s mounts %s (%s)"), *Row.DisplayName, *V->Row.DisplayName, bFaceDown ? TEXT("face down") : TEXT("face up"));
}

void ANMWrestler::MountLatch(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// func3_8010C78C: a new A or B press latches, with the held D-pad's direction
	if ((Mount2BA & 4) || !(Pad.WasPressed(ENMButton::A) || Pad.WasPressed(ENMButton::B)))
	{
		return;
	}
	Mount2BA |= 4;
	MountDir = MountDirOf(DPadBits(Pad, CameraYawDeg) & 0xF00);
	if (Pad.WasPressed(ENMButton::A))
	{
		Mount2BA |= 8;
	}
}

void ANMWrestler::MountEnd(bool bPostureMap)
{
	const int32 P = CommitAnimEnd();
	ApplyPosture(P >= 0 ? P : (bPostureMap ? DownPosture : 1), bPostureMap);
}

bool ANMWrestler::MountStartMove(bool bReversal)
{
	// own slot 0xFC / 0xFE, or reversed, the bottom's 0xFD / 0xFF
	ANMWrestler* V = Opponent;
	ANMWrestler* Att = bReversal ? V : this;
	ANMWrestler* Vic = bReversal ? this : V;
	const int32 MoveSlot = (bMountFaceDown ? 0xFE : 0xFC) + (bReversal ? 1 : 0);
	const FNMMoveRow* Move = Att->FindMoveBySlot(MoveSlot);
	if (!Move || !Move->AttackerMontage)
	{
		UE_LOG(LogNMShoot, Warning, TEXT("NMSHOOT %s has no mounted move in slot 0x%X"), *Att->Row.DisplayName, MoveSlot);
		return false;
	}
	Att->CurMove = *Move;
	Att->PairAnim = Move->AttackerMontage;
	Att->PairBlend = 6;
	Att->bInExit = false;
	Att->bCounterMove = false;
	Att->SetState(ENMState::MoveAttacker, ENMSet::Next);
	Vic->ReceiveMove(Att, *Move, Att->NextUpdate(Vic), false);
	Vic->PairBlend = 6;
	Att->LastAction = FString::Printf(TEXT("mount: %s"), *Move->MoveName);
	UE_LOG(LogNMShoot, Log, TEXT("NMSHOOT %s: %s (slot 0x%X)%s"), *Att->Row.DisplayName, *Move->MoveName, MoveSlot, bReversal ? TEXT(" - reversal") : TEXT(""));
	return true;
}

void ANMWrestler::StepMount(const FNMPadFrame& Pad, float CameraYawDeg)
{
	ANMWrestler* V = Opponent;
	if (!V || V->State != ENMState::Mounted)
	{
		SetState(ENMState::Recover);
		return;
	}
	F80 |= 1;
	WorldCollide(4.f, ShootMaskWhole, 0, V, false);
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		switch (ShootStep)
		{
		case 0:
			MountLanded = MountConsec = MountDirs = 0;
			V->MountBlocks = 0;
			[[fallthrough]];
		case 1:
			MountPlay(bMountFaceDown ? IdleBack : IdleFront, (Mount2BA & 1) ? 6 : 1);
			MountTimer = IsSpecial() ? 90 : 60;
			ShootStep = 2;
			return;
		case 2:
		{
			Mount2BA |= 1;
			if (--MountTimer < 0)
			{
				Mount2BA |= 0x2C;
				ShootStep = 7;
				continue;
			}
			if ((Mount2BA & 0x1000) && (MatchRuleWord() & NMRule::RopeBreak) && Location == ENMLocation::Ring && !(Mount2BA & 2))
			{
				Mount2BA |= 2;
				V->OnHoldRopeBreak();
			}
			if (Pad.WasPressed(ENMButton::R) || (Mount2BA & 2))
			{
				Mount2BA |= 2;
				MountPlay(bMountFaceDown ? OffBack : OffFront, 6);
				LastAction = TEXT("mount: off");
				ShootStep = 3;
				return;
			}
			MountLatch(Pad, CameraYawDeg);
			if (Mount2BA & 4)
			{
				if (Mount2BA & 8)
				{
					// A: the bottom's reversal roll, 1000 / (landed + 8 - blocks)
					if (ShootRoll(1000 / FMath::Max(1, MountLanded + 8 - V->MountBlocks)))
					{
						Mount2BA |= 0x20;
					}
					ShootStep = 7;
					continue;
				}
				MountRec = (bMountFaceDown ? 54 : 45) + MountDir;
				MountPlay((bMountFaceDown ? StrikeBack : StrikeFront) + 2 * MountDir, 6);
				LastAction = FString::Printf(TEXT("mount: strike %d"), MountDir);
				ShootStep = 4;
				return;
			}
			if (AnalogDeflected(Pad))
			{
				const int32 Q = (FMath::RoundToInt(FMath::RadiansToDegrees(FMath::Atan2(Pad.Analog.X, Pad.Analog.Y)) / 90.f) % 4 + 4) % 4;
				Mount2BA |= 0x200;
				MountDir = Q + 1;
				MountRec = 53;
				MountPlay((bMountFaceDown ? TauntBack : TauntFront) + Q, 6);
				LastAction = TEXT("mount: taunt");
				ShootStep = 4;
			}
			return;
		}
		case 3:
			if (AnimAtLastFrame())
			{
				MountEnd(false);
			}
			return;
		case 4:
		{
			int32 First = 0, Last = 0;
			const bool bWin = NMNotifies::FindWindow(CurAnim, ENMWindow::Active, First, Last);
			Mount2BA &= ~0x100;
			if (bWin && AnimFrame == First)
			{
				Mount2BA |= 0x100;
			}
			if (!bWin || AnimFrame > Last)
			{
				MountLatch(Pad, CameraYawDeg);
			}
			if (!AnimAtLastFrame())
			{
				return;
			}
			if (const FNMMoveRow* Rec = MountRecord(MountRec))
			{
				V->ApplyHit(this, *Rec);
			}
			if (Mount2BA & 0x60)
			{
				Mount2BA &= ~0x200;
				const bool bOff = (Mount2BA & 0x40) != 0;
				MountRec = (bMountFaceDown ? 59 : 50) + (bOff ? 1 : 0);
				MountPlay((bMountFaceDown ? HitBackBack : HitBackFront) + (bOff ? 2 : 0), 6);
				if (bOff)
				{
					V->Mount2BA |= 0x40;
				}
				MountConsec = 0;
				MountDirs = 0;
				ShootStep = 5;
				return;
			}
			if (Mount2BA & 0x200)
			{
				Mount2BA &= ~0x200;
				ShootStep = 1;
				continue;
			}
			++MountLanded;
			MountDirs |= 1 << MountDir;
			int32 Directions = 0;
			for (int32 D = 0; D < 5; ++D)
			{
				Directions += (MountDirs >> D) & 1;
			}
			// the strike KO: 4 directions, head <= 5.0, a 50 % roll, the give-up rule
			if (Directions >= 4 && V->PartHealth(0) <= 5.f && ShootRoll(500) && V->SubmissionCounts(this))
			{
				Mount2BA |= 0x400;
				MountPlay(bMountFaceDown ? KOBack : KOFront, 6);
				LastAction = TEXT("mount: strike KO");
				ShootStep = 9;
				return;
			}
			if (++MountConsec < 10 || bMountFaceDown)
			{
				ShootStep = 1;
				continue;
			}
			Mount2BA |= 0x80;
			MountPlay(ToBack, 6);
			MountDirs = 0;
			LastAction = TEXT("mount: to the back");
			ShootStep = 6;
			return;
		}
		case 5:
			if (!AnimAtLastFrame())
			{
				return;
			}
			if (const FNMMoveRow* Rec = MountRecord(MountRec))
			{
				ApplyHit(V, *Rec);
			}
			if (Mount2BA & 0x40)
			{
				MountEnd(true);
				return;
			}
			Mount2BA &= ~0x60;
			ShootStep = 1;
			continue;
		case 6:
			if (!AnimAtLastFrame())
			{
				return;
			}
			Mount2BA &= ~0x80;
			CommitAnimEnd();
			bMountFaceDown = V->bMountFaceDown = true;
			V->DownPosture = 21;
			V->bDownFaceUp = false;
			MountPlay(IdleBack, 1);
			if (const FNMMoveRow* Rec = MountRecord(52))
			{
				V->ApplyHit(this, *Rec);
			}
			ShootStep = 1;
			continue;
		case 7:
			if (!MountStartMove((Mount2BA & 0x20) != 0))
			{
				Mount2BA &= ~0x2C;
				ShootStep = 1;
				continue;
			}
			return;
		case 9:
			if (AnimAtLastFrame())
			{
				MountEnd(false);
			}
			return;
		default:
			return;
		}
	}
}

void ANMWrestler::MountCrawl(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// func3_80148360
	ANMWrestler* T = Opponent;
	constexpr int32 Crawl = int32(ENMButton::A) | int32(ENMButton::B) | int32(ENMButton::L) | int32(ENMButton::R) | 0xF;
	if ((Pad.Pressed & Crawl) && T->Location == ENMLocation::Ring)
	{
		float Step = 2.5f * (GetBodyPart(0) + GetBodyPart(1)) * 0.01f;
		if (T->IsSpecial())
		{
			Step *= 0.25f;
		}
		const FVector2D P = Ground;
		const FVector2D D = FMath::Abs(P.X) >= FMath::Abs(P.Y) ? FVector2D(FMath::Sign(P.X), 0.f) : FVector2D(0.f, FMath::Sign(P.Y));
		Ground += D * Step;
		T->Ground += D * Step;
	}
	bMountRoped = WorldCollide(4.f, ShootMaskWhole, 0, T, false) != 0;
	if (bMountRoped)
	{
		T->Mount2BA |= 0x1000;
	}
}

void ANMWrestler::StepMounted(const FNMPadFrame& Pad, float CameraYawDeg)
{
	ANMWrestler* T = Opponent;
	const bool bTopGone = !T || T->State != ENMState::Mount;
	if (bTopGone && ShootStep != 8)
	{
		if (State == ENMState::Mounted && (ShootStep == 2 || ShootStep == 4) && !AnimAtLastFrame())
		{
			return;
		}
		if (State == ENMState::Mounted)
		{
			MountEnd(true);
		}
		return;
	}
	F80 |= 1;
	if (!bTopGone)
	{
		MountCrawl(Pad, CameraYawDeg);
	}
	switch (ShootStep)
	{
	case 0:
		MountPlay((T->MountClip ? T->MountClip : (bMountFaceDown ? IdleBack : IdleFront)) + 1, (T->Mount2BA & 1) ? 6 : 1);
		ShootStep = 1;
		return;
	case 1:
		if (T->Mount2BA & 2)
		{
			MountPlay(T->MountClip + 1, 6);
			ShootStep = 2;
			return;
		}
		if ((T->Mount2BA & 4) && !(T->Mount2BA & 8))
		{
			T->Mount2BA &= ~4;
			MountPlay(T->MountClip + 1, 6);
			ShootStep = 3;
			return;
		}
		if (T->Mount2BA & 0x200)
		{
			T->Mount2BA &= ~0x800;
			MountPlay(bMountFaceDown ? TauntTakeBack : TauntTakeFront, 6);
			ShootStep = 3;
			bTauntStickHeld = AnalogDeflected(Pad);
		}
		return;
	case 2:
		if (AnimAtLastFrame())
		{
			MountEnd(true);
		}
		return;
	case 3:
	{
		// a strike is blocked by holding exactly its direction
		if ((T->Mount2BA & 0x200) && AnalogDeflected(Pad) != bTauntStickHeld)
		{
			T->Mount2BA |= 0x800;
			bTauntStickHeld = AnalogDeflected(Pad);
		}
		if (T->Mount2BA & 0x100)
		{
			if (T->Mount2BA & 0x200)
			{
				if (T->Mount2BA & 0x800)
				{
					T->Mount2BA |= 0x60;
				}
			}
			else if ((DPadBits(Pad, CameraYawDeg) & 0xF00) == DirMask[FMath::Clamp(T->MountDir, 0, 4)])
			{
				T->Mount2BA |= 0x20;
				if (bMountFaceDown || ShootRoll(ShootT().KnockOffChance[FMath::Min(MountBlocks, 2)]))
				{
					T->Mount2BA |= 0x40;
				}
				++MountBlocks;
				LastAction = (T->Mount2BA & 0x40) ? TEXT("mount: blocked, knocked him off") : TEXT("mount: blocked");
			}
		}
		if (!AnimAtLastFrame())
		{
			return;
		}
		if (T->Mount2BA & 0x4E0)
		{
			MountPlay(T->MountClip + 1, 6);
			ShootStep = (T->Mount2BA & 0x80) ? 5 : (T->Mount2BA & 0x400) ? 8 : 4;
			return;
		}
		ShootStep = 0;
		return;
	}
	case 4:
		if (Mount2BA & 0x40)
		{
			if (AnimAtLastFrame())
			{
				MountEnd(true);
			}
			return;
		}
		if (AnimAtLastFrame())
		{
			ShootStep = 0;
		}
		return;
	case 5:
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			bMountFaceDown = true;
			MountPlay(IdleBack + 1, 1);
			ShootStep = 0;
		}
		return;
	case 8:
	{
		const int32 F = [this]()
		{
			int32 Best = -1;
			for (const FAnimNotifyEvent& E : CurAnim ? CurAnim->Notifies : TArray<FAnimNotifyEvent>())
			{
				const UNMNotify_Event* N = Cast<UNMNotify_Event>(E.Notify);
				if (N && N->Event == ENMEvent::Effect && N->Value == 2)
				{
					const int32 Fr = FMath::RoundToInt(E.GetTriggerTime() * NM::FrameRate) + 1;
					Best = Best < 0 ? Fr : FMath::Min(Best, Fr);
				}
			}
			return Best;
		}();
		if (((F > 0 && AnimFrame == F) || AnimAtLastFrame()) && !(LossFlags & 0x21))
		{
			LossFlags |= 0x20;
			if (ANMReferee* R = Referee())
			{
				R->RingBell(0x20);
			}
			UE_LOG(LogNMShoot, Log, TEXT("NMSHOOT %s is knocked out in the mount (frame %d)"), *Row.DisplayName, AnimFrame);
		}
		if (AnimAtLastFrame())
		{
			MountEnd(true);
		}
		return;
	}
	default:
		return;
	}
}

