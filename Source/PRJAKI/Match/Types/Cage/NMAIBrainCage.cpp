// The CPU in a steel cage match: the faces' tests and the cage plans 0x79..0x84 the BT_NM_Cage* trees pick.
// The cage tables are indexed by the wrestler's params bytes, not by the difficulty: that enters through the skill and the perception noise.

#include "AI/NMAIBrain.h"

namespace
{
	const uint16 DWall[4] = { 0x800, 0x100, 0x400, 0x200 };

	int32 Lv5(uint8 V) { return FMath::Clamp<int32>(int8(V), 0, 4); }
	int32 Lv4(uint8 V) { return FMath::Clamp<int32>(int8(V), 0, 3); }
	/** A perceived value as NM keeps it: s16 of the truncated noise. */
	int32 Perc(float V) { return int32(int16(FMath::TruncToInt(V))); }
	/** (s16)(int)(float(table) x factor), in single precision as NM computes it. */
	int32 Scaled(int16 V, float F) { return int32(int16(FMath::TruncToInt(float(V) * F))); }

	uint16 LineUp(int32 Side, const FVector2D& Pelvis)
	{
		if (Side == 1 || Side == 3)
		{
			return uint16(Pelvis.Y > 180.f ? NMAIPad::DDown : (Pelvis.Y < -180.f ? NMAIPad::DUp : 0));
		}
		return uint16(Pelvis.X > 180.f ? NMAIPad::DLeft : (Pelvis.X < -180.f ? NMAIPad::DRight : 0));
	}
}

FString FNMAIBrain::CageLine() const
{
	return FString::Printf(TEXT("cage sides %d/%d vs %d/%d face %X/%X dy %d sp %d osit %X ostate %X"), Self.Side60, Self.Side64, Opp.Side60, Opp.Side64,
		Self.LastFaceDir, Self.LastFaceFlags, FMath::TruncToInt(HeightP), Perc(SelfSpiritP), OppSit, Opp.State);
}

bool FNMAIBrain::CageTopFace(const FNMAIW& W)
{
	return (W.LastFaceDir & 0x800) && (W.LastFaceFlags & 8);
}

bool FNMAIBrain::CageBottomFace(const FNMAIW& W)
{
	// a rope face carries flag 4 too, so after climbing on from the -z rope this stays true until a climb box face is touched, as in NM
	return (W.LastFaceDir & 0x400) && (W.LastFaceFlags & 4);
}

bool FNMAIBrain::CageShakeOn() const
{
	if (!(Opp.Loc & 0x400))
	{
		return false;
	}
	if (Opp.State == 0xC6)
	{
		return Perc(SelfSpiritP) <= 0x32;
	}
	return Opp.State != 0xC7;
}

void FNMAIBrain::P79()
{
	switch (PStep)
	{
	case 0:
		Press = NMAIPad::CDown;
		Held = DWall[Opp.Side64 & 3] | NMAIPad::CDown;
		++PStep;
		return;
	case 1:
		if (Self.State == 4) { PStep = 2; return; }
		if (Self.State == 3)
		{
			if (Plan == 0x79) { Press = Held = NMAIPad::CUp; }
			if (Plan == 0x7A) { Press = Held = NMAIPad::CRight; }
			return;
		}
		if (Self.State == 0x6E) { return; }
		S(0);
		return;
	case 2:
		if (Self.State == 3) { Press = NMAIPad::DAll; return; }
		if (Self.State == 4) { return; }
		S(0);
		return;
	default:
		return;
	}
}

void FNMAIBrain::P7B()
{
	if (PStep == 0)
	{
		if (Self.State != 1) { S(0); return; }
		const uint16 D = LineUp(Opp.Side64 & 3, Self.Pelvis);
		if (D) { Held = D; return; }
		++PStep;
		return;
	}
	if (PStep != 1)
	{
		return;
	}
	if (Self.State == 1)
	{
		Press = NMAIPad::CRight;
		Held = DWall[Opp.Side64 & 3] | NMAIPad::CRight;
		return;
	}
	if (Self.State == 0xC8)
	{
		return;
	}
	S(0);
}

void FNMAIBrain::P7C()
{
	switch (PStep)
	{
	case 0:
		// the CPU never moves sideways on the wall
		Sav10 = Self.Side64 == 2 ? (Ang64 < 1 ? 0x100 : 0x200) : (Ang64 < 1 ? 0x200 : 0x100);
		T18 = Rand1000() & 0xC;
		++PStep;
		return;
	case 1:
		if (--T18 > 0 && Self.State == 1)
		{
			if (Plan == 0x7D)
			{
				if (!CageBottomFace(Self)) { Held = NMAIPad::DDown; return; }
			}
			else if (Plan == 0x7C)
			{
				if (!CageTopFace(Self)) { Held = NMAIPad::DUp; return; }
			}
			else if (Plan != 0x7E)
			{
				return;
			}
		}
		S(0);
		return;
	case 2:
		S(0);
		return;
	case 3:
		if (Self.State == 2 || Self.State == 0x30) { return; }
		S(0);
		return;
	default:
		return;
	}
}

void FNMAIBrain::P7F()
{
	switch (PStep)
	{
	case 0:
		if (Plan == 0x81)
		{
			Sav10 = NMAIPad::DUp;
			PStep = 2;
			return;
		}
		if (Plan != 0x7F && Plan != 0x80)
		{
			return;
		}
		if (Self.EE & 2)
		{
			S(0x32);
			return;
		}
		Sav10 = DWall[(Plan == 0x80 ? Opp.Side64 : Q42) & 3];
		PStep = 1;
		return;
	case 1:
	{
		int32 Side = 0;
		if (Plan == 0x7F) { Side = Q42; }
		else if (Plan == 0x80) { Side = Opp.Side64; }
		else { S(0); return; }
		if (Self.State != 1) { S(0); return; }
		const uint16 D = LineUp(Side & 3, Self.Pelvis);
		if (D) { Held = D; return; }
		++PStep;
		return;
	}
	case 2:
		if (Self.State == 1)
		{
			Press = NMAIPad::CUp;
			Held = Sav10;
			return;
		}
		S(0);
		return;
	default:
		return;
	}
}

void FNMAIBrain::P82()
{
	if (Self.State == 1)
	{
		Press = NMAIPad::CUp;
		Held = NMAIPad::DDown;
	}
	else if (Self.State != 0x6F)
	{
		S(0);
	}
}

void FNMAIBrain::P83()
{
	if (PStep == 0)
	{
		if (HeightP < 40.f)
		{
			Held = NMAIPad::R;
			++PStep;
		}
		return;
	}
	if (PStep == 1 && Self.State != 0x4C)
	{
		S(0);
	}
}

void FNMAIBrain::P84()
{
	if (PStep == 0)
	{
		Held = NMAIPad::B;
		++PStep;
		return;
	}
	if (PStep == 1 && Self.State != 0xCC)
	{
		S(0);
	}
}
