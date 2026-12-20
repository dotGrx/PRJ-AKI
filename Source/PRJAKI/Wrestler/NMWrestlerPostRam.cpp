// ANMWrestler: the apron post ram (Docs/NM_Apron.md).

#include "Wrestler/NMWrestler.h"
#include "Match/NMMatchTally.h"

#include "Arena/NMRopes.h"
#include "Arena/NMProps.h"
#include "Wrestler/NMAnimNotifies.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMPostRam, Log, All);

namespace
{
	constexpr int32 AlongA0[4] = { 0x200, 0x800, 0x100, 0x400 };
	constexpr int32 AlongA8[4] = { 0x100, 0x400, 0x200, 0x800 };

	FVector2D TravelDir(int32 Bits)
	{
		if (Bits & 0x800) return FVector2D(0.f, 1.f);
		if (Bits & 0x100) return FVector2D(1.f, 0.f);
		if (Bits & 0x400) return FVector2D(0.f, -1.f);
		return FVector2D(-1.f, 0.f);
	}
}

void ANMWrestler::StartPostRam(int32 HeldBits)
{
	ANMWrestler* V = Opponent;
	if (!V)
	{
		return;
	}
	const bool bApron = bApronAttack;
	const ANMWrestler* ApronW = bApron ? this : V;
	const int32 CC = ANMRopes::SideFacing(ApronW->Ground);
	// func_8011BF68
	int32 Bits = HeldBits & (AlongA0[CC] | AlongA8[CC]);
	if (!(Bits & 0xF00))
	{
		switch (CC)
		{
		case 0: Bits = Ground.X >= 0.f ? 0x100 : 0x200; break;
		case 1: Bits = Ground.Y <= 0.f ? 0x400 : 0x800; break;
		case 2: Bits = Ground.X <= 0.f ? 0x200 : 0x100; break;
		default: Bits = Ground.Y < 0.f ? 0x400 : 0x800; break;
		}
	}
	bool bMirror = false;
	if (!bApron)
	{
		bMirror = !(AlongA0[CC] & Bits);
		Bits = bMirror ? AlongA8[CC] : AlongA0[CC];
	}
	else
	{
		bMirror = !(AlongA8[CC] & Bits);
		Bits = bMirror ? AlongA0[CC] : AlongA8[CC];
	}
	for (ANMWrestler* W : { this, V })
	{
		W->WalkDir = -1;
		W->RunVel = FVector2D::ZeroVector;
		W->bPostRamApron = bApron;
		W->PostRamSide = CC;
		W->PostRamDir = Bits;
		W->PostRam9C = 0;
	}
	PostRam9C = bMirror ? 1 : 0;
	SetState(ENMState::PostRam, ENMSet::Pair);
	V->SetState(ENMState::PostRammed, ENMSet::Pair);
	// step 0: the start anim (+8 mirrored); the base slides to the pelvis over the anim, pulled back to +-125 along the rope when already
	// beyond it in the travel direction; the facing kept
	PostRamAnim = (bApron ? 0x2EF8 : 0x2EE8) + (bMirror ? 8 : 0);
	PlayNM(PostRamAnim, 2);
	const FVector2D P = PelvisWorld();
	PrevGround += P - Ground;
	Ground = P;
	FVector2D T = P;
	const bool bAlongX = (CC & 1) == 0;
	FVector2D::FReal& Along = bAlongX ? T.X : T.Y;
	const int32 Minus = bAlongX ? 0x200 : 0x400, Plus = bAlongX ? 0x100 : 0x800;
	if ((Bits & Minus) && Along < -125.f) Along = -125.f;
	if ((Bits & Plus) && Along > 125.f) Along = 125.f;
	PostRamSlideLeft = FMath::Max(1, AnimLengthFrames(CurAnim) & 0xFF);
	PostRamVel = (T - P) / float(PostRamSlideLeft);
	PostRamStep = 1;
	V->PlayNM(PostRamAnim + 1, 3);
	V->PostRamStep = 1;
	LastAction = TEXT("post ram");
	V->LastAction = TEXT("post rammed");
	UE_LOG(LogNMPostRam, Log, TEXT("NMPOSTRAM %s -> %s: pair 0x%X, side %d, dir 0x%X%s"), *Row.DisplayName, *V->GetDisplayName(),
		bApron ? 0x13 : 0x11, CC, Bits, bMirror ? TEXT(" (mirrored)") : TEXT(""));
}

void ANMWrestler::StepPostRam()
{
	ANMWrestler* V = Opponent;
	switch (PostRamStep)
	{
	case 1:
		// func_801356A4
		if (PostRamSlideLeft > 0)
		{
			Ground += PostRamVel;
			Vel288 = PostRamVel;
			if (V)
			{
				V->Ground += PostRamVel;
			}
		}
		--PostRamSlideLeft;
		if (AnimA2() > 0)
		{
			return;
		}
		PendingTurn = 0.f;
		Facing = FRotator::NormalizeAxis(Facing + ((PostRam9C & 1) ? -90.f : 90.f));
		PlayNM(PostRamAnim + 2, 1);
		PostRamVel = TravelDir(PostRamDir) * 8.f;
		PostRamStep = 2;
		return;
	case 2:
	{
		Ground += PostRamVel;
		Vel288 = PostRamVel;
		if (V)
		{
			V->Ground += PostRamVel;
		}
		const FVector2D P = PelvisWorld();
		const bool bAlongX = (PostRamSide & 1) == 0;
		const float Along = bAlongX ? P.X : P.Y;
		const int32 Minus = bAlongX ? 0x200 : 0x400, Plus = bAlongX ? 0x100 : 0x800;
		if (((PostRamDir & Minus) && Along < -125.f) || ((PostRamDir & Plus) && Along > 125.f))
		{
			PostRam9C |= 2;
		}
		if (!(PostRam9C & 2) && !(PostRam9C & 4))
		{
			return;
		}
		if ((PostRam9C & 2) && V && V->bReversalArmed)
		{
			PostRam9C = (PostRam9C & ~2) | 4;
		}
		if (PostRam9C & 2)
		{
			PlayNM(CurAnimId() + 2, 3);
			PostRamStep = 3;
			LastAction = TEXT("post ram!");
		}
		else
		{
			PlayNM(CurAnimId() + 4, 3);
			PostRamStep = 4;
			LastAction = TEXT("post ram stopped");
		}
		return;
	}
	case 3:
		if (AnimA2() > 1)
		{
			return;
		}
		CommitAnimEnd();
		NMTally::CountHit(this, Opponent, 0);
		bPairLeader = false;
		bLeaderClear = true;
		SetState(ENMState::Recover);
		return;
	case 4:
		if (AnimA2() > 1)
		{
			return;
		}
		{
			const int32 P = CommitAnimEnd();
			bPairLeader = false;
			bLeaderClear = true;
			ApplyPosture(P >= 0 ? P : 1, true);
		}
		return;
	default:
		return;
	}
}

void ANMWrestler::StepPostRammed()
{
	ANMWrestler* A = Opponent;
	switch (PostRamStep)
	{
	case 1:
		if (AnimA2() > 0 || !A)
		{
			return;
		}
		Facing = FRotator::NormalizeAxis(Facing + ((A->PostRam9C & 1) ? 90.f : -90.f));
		PlayNM(A->CurAnimId() + 1, 1);
		PostRamStep = 2;
		return;
	case 2:
		if (!A)
		{
			return;
		}
		if (A->PostRam9C & 2)
		{
			PlayNM(A->CurAnimId() + 1, 3);
			PostRamStep = 3;
		}
		else if (A->PostRam9C & 4)
		{
			PlayNM(A->CurAnimId() + 1, 3);
			PostRamStep = 4;
		}
		return;
	case 3:
	{
		if (AnimA2() > 1)
		{
			return;
		}
		const int32 P = CommitAnimEnd();
		int32 Code = 0;
		if (NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code) && Code >= 1 && Code <= 3)
		{
			Location = PendingHeight = Code == 2 ? ENMLocation::Floor : Code == 3 ? ENMLocation::Apron : ENMLocation::Ring;
			bHeightPending = true;
		}
		const FNMMoveRow* R = Props ? Props->GenericRecord(bPostRamApron ? 0x1E : 0x1D) : nullptr;
		if (R && A)
		{
			ApplyHit(A, *R);
		}
		bPairLeader = false;
		bLeaderClear = true;
		if (R && A && TryKnockOut(A, *R, 2, P >= 0 ? P : 1))
		{
			return;
		}
		ApplyPosture(P >= 0 ? P : 1, true);
		return;
	}
	case 4:
		if (AnimA2() > 1)
		{
			return;
		}
		CommitAnimEnd();
		bPairLeader = false;
		bLeaderClear = true;
		SetState(ENMState::Recover);
		return;
	default:
		return;
	}
}
