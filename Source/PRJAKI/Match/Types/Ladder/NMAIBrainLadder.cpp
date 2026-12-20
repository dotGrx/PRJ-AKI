// PRJ AKI - the CPU in a ladder match (Docs/NM_LadderMatch.md)

#include "AI/NMAIBrain.h"
#include "AI/NMAITuningData.h"

namespace
{
	// DA_AI_Tuning's Ladder Stand Noise and Ladder Attack Chance by level
	float LadderTune(const TArray<float>& L, int32 Level) { return L.Num() ? L[FMath::Clamp(Level, 0, L.Num() - 1)] : 0.f; }
	float Hyp(float X, float Z) { return FMath::Sqrt(X * X + Z * Z); }
}

void FNMAIBrain::LadderWalk(float DX, float DZ, float Thr)
{
	if (FMath::Abs(DX) > Thr) { Held |= DX < 0.f ? NMAIPad::DLeft : NMAIPad::DRight; }
	if (FMath::Abs(DZ) > Thr) { Held |= DZ < 0.f ? NMAIPad::DDown : NMAIPad::DUp; }
}

int32 FNMAIBrain::LadderBlocked() const
{
	if (Self.Blocker < 0 || Self.Blocker >= 100) { return 0; }
	return (Opp.F80 & 0x18) ? 1 : 2;
}

void FNMAIBrain::P85()
{
	// 0x85 func_8010C58C: fetch the ladder
	const int32 Need = Ladder.Region;
	const FVector2D D = Ladder.Pos - Self.Pelvis;
	switch (PStep)
	{
	case 0:
		V9C = 0; VA0 = 0.f;
		[[fallthrough]];
	case 1:
		if (SelfSit != 1 && SelfSit != 0x2A && SelfSit != 0x30 && SelfSit != 0x31) { S(0); return; }
		if (Ladder.Holder != -1) { S(0); return; }
		if (Self.State == 0x9E || Self.State == 0x9F) { VA0 += 1.f; }
		if (Hyp(D.X, D.Y) < 100.f && (Self.Loc & Need)) { PStep = 2; return; }
		LadderWalk(D.X, D.Y, 70.f);
		Press = NMAIPad::CUp;
		{
			const int32 B = LadderBlocked();
			if (B == 0) { return; }
			if (B == 2) { S(0); return; }
		}
		if (V9C != 0) { S(0); return; }
		if (VA0 > 40.f) { PStep = 3; return; }
		V9C = 1;
		Held |= NMAIPad::CDown;
		return;
	case 2:
		if (SelfSit != 1 || Ladder.Holder != -1) { S(0); return; }
		Press = Held = NMAIPad::CLeft;
		if (Chance(500)) { S(0); }
		return;
	case 3:
		if (OppSit != 0xF) { S(0); return; }
		if (TDist > BodyReach) { Held = DirToOpp(); return; }
		++PStep;
		return;
	case 4:
		Held = NMAIPad::R; ++PStep;
		return;
	default:
		if (Self.State != 0x38) { S(0); return; }
		if (Self.Step < 4) { Held = NMAIPad::R; }
		return;
	}
}

void FNMAIBrain::P86()
{
	// 0x86 func_8010C9D8: carry it to the centre and stand it
	if (PStep == 0)
	{
		VA0 = Noise(20.f, LadderTune(UNMAITuningData::Get().LadderStandNoise, FMath::Clamp(Level, 0, 4)));
		PStep = 1;
		return;
	}
	if (PStep == 1)
	{
		if (SelfSit != 1) { S(0); return; }
		const float A = float(Self.Facing) * 0.0015339808f;
		const float TX = -(Self.Pelvis.X + FMath::Sin(A) * 80.f), TZ = -(Self.Pelvis.Y + FMath::Cos(A) * 80.f);
		if (Hyp(TX, TZ) < VA0) { ++PStep; return; }
		LadderWalk(TX, TZ, 8.f);
		return;
	}
	if (SelfSit == 1) { Press = Held = NMAIPad::CLeft; }
	S(0);
	// S clears nothing of this update's pad: the press goes out with the plan's end
}

void FNMAIBrain::P87()
{
	// 0x87 func_8010CC0C: go to the upright ladder and mount
	if (!Ladder.bUpright) { S(0); return; }
	const FVector2D D = Ladder.Pos - Self.Pelvis;
	const float Dist = Hyp(D.X, D.Y);
	switch (PStep)
	{
	case 0:
		VA0 = 0.f; PStep = 1;
		[[fallthrough]];
	case 1:
	{
		if (SelfSit != 1 && SelfSit != 0x2A) { S(0); return; }
		if (Self.State == 0x9E || Self.State == 0x9F) { VA0 += 1.f; }
		if (Dist > 150.f) { LadderWalk(D.X, D.Y, 5.f); }
		else if (Dist >= 140.f) { ++PStep; return; }
		else { LadderWalk(-D.X, -D.Y, 5.f); }
		const int32 B = LadderBlocked();
		if (B == 0) { return; }
		if (B == 2) { S(0); return; }
		if (VA0 > 40.f) { PStep = 5; return; }
		Held |= NMAIPad::CDown;
		return;
	}
	case 2:
		V9C = FVector2D::Distance(Self.Pelvis, Ladder.Pos + Ladder.N[0] * 100.f) < FVector2D::Distance(Self.Pelvis, Ladder.Pos + Ladder.N[1] * 100.f) ? 0 : 1;
		VA0 = 0.f; PStep = 3;
		[[fallthrough]];
	case 3:
	{
		if (SelfSit != 1 && SelfSit != 2 && SelfSit != 0x2A) { S(0); return; }
		if (V9C >= 2) { S(0); return; }
		const FVector2D T = Ladder.Pos + Ladder.N[V9C] * 100.f - Self.Pelvis;
		if (Hyp(T.X, T.Y) < 20.f) { VA0 = 0.f; V9C = 0; PStep = 4; return; }
		LadderWalk(T.X, T.Y, 5.f);
		const int32 B = LadderBlocked();
		if (B == 0) { return; }
		if (B == 2) { S(0); return; }
		if (VA0 > 40.f) { V9C = 0; PStep = 5; return; }
		Held |= NMAIPad::CDown;
		return;
	}
	case 4:
	{
		if (SelfSit != 1 && SelfSit != 0x2A) { S(0); return; }
		if (++V9C >= 31) { PStep = 5; V9C = 0; return; }
		Held |= (Ladder.Pos.X - Self.Base.X < 0.f) ? NMAIPad::DLeft : NMAIPad::DRight;
		Held |= (Ladder.Pos.Y - Self.Base.Y < 0.f) ? NMAIPad::DDown : NMAIPad::DUp;
		const int32 B = LadderBlocked();
		if (B == 2) { Press = NMAIPad::CUp; S(0); return; }
		if (B == 1)
		{
			if (VA0 > 40.f) { PStep = 5; V9C = 0; return; }
			Held |= NMAIPad::CDown;
		}
		Press = NMAIPad::CUp;
		return;
	}
	case 5:
		if (++V9C >= 31 || OppSit != 0xF) { S(0); return; }
		if (TDist > BodyReach) { Held = DirToOpp(); return; }
		++PStep;
		return;
	case 6:
		Held = NMAIPad::R; ++PStep;
		return;
	default:
		if (Self.State != 0x38) { S(0); return; }
		if (Self.Step < 4) { Held = NMAIPad::R; }
		return;
	}
}

void FNMAIBrain::P88()
{
	// 0x88 func_8010D57C: climbing
	if (Self.LadderLevel >= 5) { S(0); return; }
	Held = NMAIPad::DUp;
	// the opponent within 80, behind me, in the ring: half the time strike from the rung
	if (FVector2D::Distance(Opp.Pelvis, Self.Pelvis) < 80.f && !InFront(Opp, Self) && (Opp.Loc & 1) && Chance(500))
	{
		Held = NMAIPad::B;
	}
	const FNMAIW& OP = PartnerOfOpp();
	if (FVector2D::Distance(OP.Pelvis, Self.Pelvis) < 80.f && !InFront(OP, Self) && (OP.Loc & 1) && Chance(500))
	{
		Held = NMAIPad::B;
	}
}

void FNMAIBrain::P8A()
{
	// 0x8A func_8010D70C: at the top
	if (PStep == 0) { Sav10 = 0; PStep = 1; }
	if (PStep == 1)
	{
		if (Opp.bLadderTop)
		{
			// he is at the top too: block his punch at its active frame, or punch him
			if (OppSit == 8 && Chance(Skill))
			{
				const int32 N = StrikeDelay();
				if (N != 0) { T18 = N; PStep = 2; return; }
			}
			if (Chance(Skill / 15)) { Held = NMAIPad::B; return; }
		}
		Held = NMAIPad::DUp;
		// func_80107584
		const float F = (SelfHealthP <= 64.f ? 0.75f : SelfHealthP <= 128.f ? 0.65f : 0.55f) + float((FMath::TruncToInt(SelfSpiritP) * 16) / 100 - 8) * 0.01f;
		if (Chance(FMath::TruncToInt(float(Skill) * F))) { Press = NMAIPad::A | NMAIPad::B | NMAIPad::L | NMAIPad::R; }
		if (Self.State == 0xBD && Self.Step > 0) { Sav10 = NMAIPad::A; }
		if (Self.State == 0xB1) { Held |= Sav10; }
		return;
	}
	if (--T18 > 0) { return; }
	Held = NMAIPad::R;
	PStep = 0;
}

void FNMAIBrain::P8B()
{
	// 0x8B func_8010D93C: attack the ladder with the opponent on it
	const FVector2D D = Ladder.Pos - Self.Pelvis;
	const float Dist = Hyp(D.X, D.Y);
	switch (PStep)
	{
	case 0:
		V9C = Dist < 200.f ? (Chance(FMath::TruncToInt(LadderTune(UNMAITuningData::Get().LadderAttackChance, FMath::Clamp(Level, 0, 4)) * 10.f)) ? 1 : 0) : 1;
		PStep = V9C ? 2 : 1;
		Sav10 = StrikePad(2, 2, nullptr);
		T18 = 60;
		return;
	case 1:
	{
		if (SelfSit != 1 && SelfSit != 0x30 && SelfSit != 0x31) { S(0); return; }
		if (Ladder.Holder != -1) { S(0); return; }
		if (Dist < 120.f) { S(9); return; }
		LadderWalk(D.X, D.Y, 70.f);
		const int32 B = LadderBlocked();
		if (B == 1) { Held |= NMAIPad::CDown; }
		else if (B == 2) { S(0); }
		return;
	}
	case 2:
	{
		if (--T18 < 0) { Held = NMAIPad::CDown; PStep = 3; return; }
		if (SelfSit != 1 || Ladder.Holder != -1) { S(0); return; }
		if (Dist > 200.f) { Held = NMAIPad::CDown; ++PStep; return; }
		Held |= Self.Base.X < 0.f ? NMAIPad::DLeft : NMAIPad::DRight;
		Held |= Self.Base.Y < 0.f ? NMAIPad::DDown : NMAIPad::DUp;
		const int32 B = LadderBlocked();
		if (B == 1) { Held |= NMAIPad::CDown; }
		else if (B == 2) { S(0); }
		return;
	}
	default:
		if (SelfSit == 4) { S(0x77); return; }
		if (SelfSit == 2)
		{
			if (Self.Step != 2) { return; }
			if (PDist < 170.f && Chance(Skill) && (OppSit == 8 || OppSit == 0xB)) { Held = NMAIPad::L; return; }
			Held = Press = Sav10;
			return;
		}
		if (SelfSit == 5 || SelfSit == 8) { return; }
		S(0);
		return;
	}
}
