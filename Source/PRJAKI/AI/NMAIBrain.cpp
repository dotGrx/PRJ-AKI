// CPU core, 1:1 with WWF No Mercy's AI (Docs/NM_AI.md). Constants, per-mille chances, timers and tables are the game's.

#include "AI/NMAIBrain.h"
#include "AI/NMAIBrainPrivate.h"
#include "AI/Tree/NMAITree.h"
#include "AI/NMAITuningData.h"
#include "Misc/Parse.h"

namespace
{
	const uint16 DOct[8] = { 0x800, 0x900, 0x100, 0x500, 0x400, 0x600, 0x200, 0xA00 };   // D_8014D258
	const uint16 DOut[4] = { 0x800, 0x100, 0x400, 0x200 };    // D_8014D218
	const uint16 DIn[4] = { 0x400, 0x200, 0x800, 0x100 };     // D_8014D220
	const uint16 DPost[4] = { 0x900, 0x500, 0x600, 0xA00 };   // D_8014D228
	const uint16 DPostOpp[4] = { 0x600, 0xA00, 0x900, 0x500 };   // D_8014D230
	const int32 OctAng[8] = { 0, 0x200, 0x400, 0x600, 0x800, -0x600, -0x400, -0x200 };   // D_8014D238
	const int32 InwardAng[4] = { 0x800, -0x400, 0, 0x400 };   // D_8014D1E8
	const int32 OutwardAng[4] = { 0, 0x400, 0x800, -0x400 };  // D_8014D1D8
	const int32 PostAng[4] = { 0x200, 0x600, -0x600, -0x200 };   // D_8014D1F8
	/** In a backstage area NM's AI still reads the ROM's ring numbers; an empty ring would change its comparisons. */
	const NM::FRingDims& AIRing()
	{
		static const NM::FRingDims NMDims;
		return NM::InArea() ? NMDims : NM::Ring();
	}
	struct FRingPosts { const FVector2D& operator[](int32 C) const { return AIRing().Posts[C]; } } Posts;   // D_8014D1A8
	struct FPadSlot { int32 Slot; uint16 Pad; int8 Range; };
	struct FAITables
	{
		TArray<FPadSlot> Strikes[8], Grapples[9], WhipT, WhipTR, GroundPlan;
		TArray<int32> RunInClips;
	};
	/** The move lists in the shape the plans read (a missing list: one empty move, so a draw never divides by nothing). */
	const FAITables& AITables()
	{
		static TNMTableCache<FAITables> Cache;
		return Cache.Get([](FAITables& T)
		{
			const UNMAITuningData& D = UNMAITuningData::Get();
			auto Fill = [](const TArray<FNMAIPadMove>& From, TArray<FPadSlot>& To)
			{
				for (const FNMAIPadMove& M : From)
				{
					To.Add({ M.MoveSlot, uint16(M.Buttons), int8(M.Reach) });
				}
				if (To.Num() == 0)
				{
					To.Add({ 0, 0, -1 });
				}
			};
			for (int32 I = 0; I < 8; ++I)
			{
				Fill(D.Strikes.IsValidIndex(I) ? D.Strikes[I].Moves : TArray<FNMAIPadMove>(), T.Strikes[I]);
			}
			for (int32 I = 0; I < 9; ++I)
			{
				Fill(D.Grapples.IsValidIndex(I) ? D.Grapples[I].Moves : TArray<FNMAIPadMove>(), T.Grapples[I]);
			}
			for (const FNMAIFollowUp& F : D.WhipFollowUps) { T.WhipT.Add({ F.MoveSlot, uint16(F.Plan), -1 }); }
			for (const FNMAIFollowUp& F : D.WhipReboundFollowUps) { T.WhipTR.Add({ F.MoveSlot, uint16(F.Plan), -1 }); }
			while (T.WhipT.Num() < 8) { T.WhipT.Add({ 0, 0, -1 }); }
			while (T.WhipTR.Num() < 8) { T.WhipTR.Add({ 0, 0, -1 }); }
			for (const FNMAIFollowUp& F : D.GroundGrapplePlans) { T.GroundPlan.Add({ F.MoveSlot, uint16(F.Plan), -1 }); }
			while (T.GroundPlan.Num() < 12) { T.GroundPlan.Add({ 0, 0, -1 }); }
			for (const TSoftObjectPtr<UAnimMontage>& C : D.CornerTauntClips)
			{
				const FString Name = C.ToSoftObjectPath().GetAssetName();
				T.RunInClips.Add(Name.StartsWith(TEXT("A_")) ? FParse::HexNumber(*Name.Mid(2)) : -1);
			}
		});
	}
	template <class TItem>
	TItem At(const TArray<TItem>& L, int32 I) { return L.Num() ? L[FMath::Clamp(I, 0, L.Num() - 1)] : TItem(0); }
	struct FSlotListRef
	{
		const TArray<int32>& (*List)();
		int32 operator[](int32 I) const { return At(List(), I); }
		const int32* begin() const { return List().GetData(); }
		const int32* end() const { return List().GetData() + List().Num(); }
	};
	const FSlotListRef LyingSlots{ []() -> const TArray<int32>& { return UNMAITuningData::Get().LyingMoveSlots; } };
	const FSlotListRef GroundStrikes{ []() -> const TArray<int32>& { return UNMAITuningData::Get().GroundStrikeSlots; } };
	struct FPlanListRef
	{
		const FPadSlot& operator[](int32 I) const { const TArray<FPadSlot>& L = AITables().GroundPlan; return L[FMath::Clamp(I, 0, L.Num() - 1)]; }
		const FPadSlot* begin() const { return AITables().GroundPlan.GetData(); }
		const FPadSlot* end() const { return AITables().GroundPlan.GetData() + AITables().GroundPlan.Num(); }
	};
	const FPlanListRef GroundPlan;
	enum EGrapple { GFrontWeak, GFrontStrong, GFrontStrong9, GBackWeak, GBackStrong, GCornerWeak, GCornerStrong, GCornerBackWeak, GCornerBackStrong };
}

uint32 FNMAIBrain::Lcg()
{
	LcgState = LcgState * 0x5D588B65u + LcgInc;
	return LcgState;
}

int32 FNMAIBrain::Rand1000()
{
	// func_8012DFF4
	auto Draw = [this]()
	{
		uint32 V;
		do { V = (Lcg() & 0xFFFFF) / 1000; } while (V > 999);
		return int16(V);
	};
	PickState = PickState * 1103515245u + 12345u;
	const int32 I = (PickState >> 16) & 0x1F;
	const int16 R = Pool[I];
	Pool[I] = Draw();
	return R;
}

bool FNMAIBrain::Chance(int32 P)
{
	return P != 0 && Rand1000() <= P;   // func_8012E040: no RNG used for 0
}

float FNMAIBrain::Noise(float V, float K)
{
	// func_800FD6DC
	float Amp = V * (1.f - float(Skill) * 0.001f);
	if (V * K < Amp) { Amp = V * K; }
	const float R = float(double(V) + double(Amp) * 0.001 * double(Rand1000()) - double(Amp) * 0.5);
	return FMath::Max(0.f, R);
}

void FNMAIBrain::Init(int32 InSlot, int32 InLevel, const FNMAIProfile& InProf, uint32 Seed)
{
	Slot = InSlot;
	Prof = InProf;
	LcgState = Seed | 1; LcgInc = (Seed * 2654435761u) | 1; PickState = Seed ^ 0x9E3779B9u;
	for (int16& P : Pool) { uint32 V; do { V = (Lcg() & 0xFFFFF) / 1000; } while (V > 999); P = int16(V); }
	// func_800F01E0
	Level = InLevel == 5 ? 3 : (InLevel >= 6 ? 4 : FMath::Clamp(InLevel, 0, 4));
	const UNMAITuningData& Tune = UNMAITuningData::Get();
	Skill = FMath::Clamp((Prof.bRevengeRules ? At(Tune.RevengeSkillByLevel, At(Tune.RevengeLevelOf, Level)) : At(Tune.SkillByLevel, Level)) + Rand1000() % 40 - 20, 10, 990);
	RvLockChoice = RvLockCount = 0;
	bRvLockPending = RvLockHeldNext = false;
	// The second's provocation counter is drawn here for every record: rand % 8, the next draw after the skill's.
	Q5E = int16(Rand1000() % 8);
	Q44 = 0;
	Plan = 0; Flags80 = 0; Arg86 = 0;
	// In a Royal Rumble this runs again when an entrant takes the slot: he starts with nothing of the man before him.
	PStep = PCount = 0; Held = Press = 0; StickX = StickY = 0;
	SelfSit = OppSit = 0; Cat82 = 0; OppState56 = 0;
	T18 = 0; Sav10 = 0; Sav14 = 0; V9C = 0; VA0 = 0.f; VA4 = FVector2D::ZeroVector;
	RunTimer = 0; ApronTimer = 0;
	for (int16& H : History) { H = 0; }
}

int32 FNMAIBrain::Angle(const FVector2D& From, const FVector2D& To)
{
	const FVector2D D = To - From;
	const double A = FMath::Atan2(double(D.X), double(D.Y));   // NM: 0 = +z, 0x400 = +x
	return int32(FMath::RoundToInt(A * 4096.0 / (2.0 * PI))) & 0xFFF;
}

int32 FNMAIBrain::Wrap(int32 A)
{
	A &= 0xFFF;
	return A > 0x800 ? A - 0x1000 : A;
}

float FNMAIBrain::RopeDist(int32 Side, const FVector2D& P)
{
	switch (Side) { case 0: return AIRing().RopePlane - P.Y; case 1: return AIRing().RopePlane - P.X; case 2: return AIRing().RopePlane + P.Y; case 3: return AIRing().RopePlane + P.X; }
	return AIRing().RopePlane;
}

int32 FNMAIBrain::Quad(const FVector2D& P)
{
	if (P.X > 0.f) { return P.Y > 0.f ? 0 : 1; }
	return P.Y > 0.f ? 3 : 2;
}

bool FNMAIBrain::InFront(const FNMAIW& A, const FNMAIW& Bw) const
{
	// func_800FD694
	return FMath::Abs(Wrap(Angle(A.Pelvis, Bw.Pelvis) - Bw.Facing)) > 0x3FF;
}

uint16 FNMAIBrain::DirToOpp() const { return DOct[OctToOpp()]; }

void FNMAIBrain::S(int32 P)
{
	// func_800FCEB4
	Plan = P; PStep = 0; PCount = 0;
	Flags80 = (Flags80 & ~3) | 1;
	OppState56 = Opp.State;
}

void FNMAIBrain::Pick(const FRow* Rows)
{
	const int32 R = Rand1000();
	while (Rows->Thr != -1 && Rows->Thr < R) { ++Rows; }
	S(Rows->Plan);
}

bool FNMAIBrain::InHistory(int32 P, int32 N) const
{
	for (int32 i = 0; i < FMath::Min(N, 10); ++i) { if (History[i] == P) { return true; } }
	return false;
}

float FNMAIBrain::Reach(int32 I) const { return Prof.Reach[FMath::Clamp(I, 0, 16)]; }

float FNMAIBrain::EscapeFactor() const
{
	// func_80107584
	const float H = SelfHealthP;
	const float Base = H >= 0x81 ? 0.55f : (H >= 0x41 ? 0.65f : 0.75f);
	return Base + float((int32(SelfSpiritP) * 16) / 100 - 8) * 0.01f;
}

int32 FNMAIBrain::GrappleDelay()
{
	// func_801043B4
	return (Opp.State == 0x50 && Chance(Skill)) ? FMath::Max(0, Opp.ActiveStart - Opp.AFrame - 1) : 0;
}

int32 FNMAIBrain::StrikeDelay()
{
	// func_80104B2C
	return ((OppSit == 8 || OppSit == 0x19 || OppSit == 0x1A) && Chance(Skill)) ? FMath::Max(0, Opp.ActiveStart - Opp.AFrame) : 0;
}

void FNMAIBrain::StickTaunt()
{
	// func_8010A084
	int32 I = -1;
	if (Chance(400))
	{
		const TArray<int32>& TauntSlots = UNMAITuningData::Get().TauntSlots;
		for (int32 k = 0; k < 4 && k < TauntSlots.Num(); ++k) { if (Prof.Prefers(TauntSlots[k])) { I = k; break; } }
	}
	if (I == -1) { I = Rand1000() % 4; }
	static const int8 SX[4] = { 0, 0, 80, -80 }, SY[4] = { 80, -80, 0, 0 };
	StickX = SX[I]; StickY = SY[I];
}

FString FNMAIBrain::SitName(int32 Sit) { return FString::Printf(TEXT("%02X"), Sit); }
FString FNMAIBrain::PlanName() const { return FString::Printf(TEXT("plan %02X.%d"), Plan, PStep); }

namespace
{
	int32 SituationBase(const FNMAIW& W, bool bSelf, int32 Prev, uint8 Flags80);
	int32 Situation(const FNMAIW& W, bool bSelf, int32 Prev, uint8 Flags80)
	{
		// Every path of func_800FCBB0 ends at its tail: flag 0x20 -> 0x16, 0x40 -> 0x17.
		int32 R = SituationBase(W, bSelf, Prev, Flags80);
		if (W.F8C & 0x20) { R = 0x16; }
		if (W.F8C & 0x40) { R = 0x17; }
		return R;
	}
	int32 SituationBase(const FNMAIW& W, bool bSelf, int32 Prev, uint8 Flags80)
	{
		int32 R = W.State == 0x30 ? Prev : 0;
		switch (W.State)
		{
		case 1: case 2: case 0x81: return 1;
		case 3: case 0x1E:
			if (!W.bWhipped) { return 2; }
			if (!bSelf && W.bCornerRun) { return W.bStrongWhip ? 0x1F : 0x1E; }
			return 3;
		case 4: return W.bWhipped ? 3 : 4;
		case 6: return 5;
		case 7: case 8: case 0x1A: case 0x1F: case 0x20: case 0x21: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27:
		case 0x29: case 0x2A: case 0x2B: case 0x2C: case 0xB7: return 8;
		case 0x22: return (bSelf || W.Step >= 2) ? 8 : R;
		case 9: case 0x4C: case 0x4D: case 0x6B: return 0xE;
		case 0xA: return (W.F4 & 0xB) ? 0x19 : R;
		case 0x79: case 0x7A: case 0x7B: case 0x7C: case 0x7D: return 0x19;
		case 0xB: return 0x1C;
		case 0xC: return 0x1D;
		case 0x11: case 0x13: return 0x20;
		case 0x12: case 0x14: return 0x21;
		case 0x15: case 0x16: case 0x2D: return 0x2E;
		case 0x18: case 0x34: return 0x14;
		case 0x1B: case 0x1C: return 0x2B;
		case 0x1D: return 0x3A;
		case 0x28: case 0x61: return 9;
		case 0x2E: case 0x45: case 0x47: case 0x49: case 0x4B: case 0x53: case 0x54: return 7;
		case 0x31: return W.Step <= 3 ? 0xF : (W.Step <= 6 ? 0x13 : R);
		case 0x63: return 0xF;
		case 0x32: return 0x10;
		case 0x33: case 0x6D: return 0x12;
		case 0x35: return 0x11;
		case 0x36: return 0x35;
		case 0x38: return 0x36;
		case 0x3C: return 0x15;
		case 0x42: case 0x44: case 0x4A: return 0x38;
		case 0x46: case 0x48: return 0x39;
		case 0x4E: return 0x2F;
		case 0x4F: return 0x18;
		case 0x50:
			if (bSelf) { return 0xB; }
			if (W.Step <= 3) { return 1; }
			if (W.Step == 5) { return 0x11; }
			if (W.Step == 4 || W.Step == 7 || W.Step == 8) { return 0xB; }
			return R;
		case 0x51: return 0xD;
		case 0x52: return W.Step == 2 ? 6 : R;
		case 0x55: case 0x5D: case 0x5F: return 0x2C;
		case 0x56: case 0x5E: case 0x60: return 0x2D;
		case 0x5A: case 0x5C: return 0xC;
		case 0x62: return 0xA;
		case 0x69: return 0x22;
		case 0x6A: return 0x23;
		case 0x6E: case 0x9A: return 0x31;
		case 0x6F: case 0x9B: return 0x30;
		case 0x70: return ((Flags80 & 0x40) && (W.Loc & 2)) ? 0x29 : R;
		case 0xA3: return 0x34;
		case 0x71: case 0x72: case 0x75: case 0x76: case 0x77: case 0x78: return 0x1A;
		case 0x73: case 0x74: return 0x1B;
		case 0x7F: return 0x27;
		case 0x80: return 0x28;
		case 0x82: return 0x26;
		case 0x8A: return 0x32;
		case 0x97: return 0x33;
		case 0x9E: case 0x9F: return 0x2A;
		case 0xA5: return 0x37;
		case 0xC4: return 0x3C;
		case 0xC6: return 0x3B;
		case 0xC8: return 0x3D;
		default: return R;
		}
	}
}

void FNMAIBrain::SetInputs(const FNMAIW All[NM::MaxBodies], int32 InSelf)
{
	for (int32 i = 0; i < NM::MaxBodies; ++i) { W[i] = All[i]; }
	Self = W[Rec(InSelf)]; Opp = W[Rec(Self.OppIdx)];
}

void FNMAIBrain::PerceiveCore()
{
	Held = Press = 0; StickX = StickY = 0;
	TDist = Dist2(Self.Pelvis, Opp.Pelvis);
	Ang64 = Angle(Self.Pelvis, Opp.Pelvis);
	// func_800FD188
	SelfHealthP = Noise(Self.Health, 0.1f);
	OppHealthP = Noise(Opp.Health, 0.3f);
	SelfSpiritP = Noise(Self.Spirit, 0.1f);
	OppSpiritP = Noise(Opp.Spirit, 0.2f);
	PDist = Noise(TDist, 0.2f);
	HeightP = Noise(FMath::Abs(Self.PelvisY - Opp.PelvisY), 0.1f);
	for (int32 i = 0; i < 5; ++i) { Noise(Self.Parts[i], 0.1f); }   // unused by the singles deciders; keeps NM's RNG order
	switch (Opp.State)
	{
	case 0x18: case 0x31: case 0x32: case 0x34: OppTimerP = Noise(Opp.Timer, 0.3f); break;
	case 0x2E: OppTimerP = 60.f; break;
	default: OppTimerP = 0.f;
	}
	const uint16 SL = Self.Loc, OL = Opp.Loc;
	uint16 C = 0x100;
	if (SL & 1) { C = (OL & 1) ? 1 : ((OL & 0x400) ? 0x2000 : ((OL & 2) ? 2 : 4)); }
	else if (SL & 2) { C = (OL & 1) ? 8 : ((OL & 2) ? 0x10 : 0x20); }
	else if (SL & 4) { C = (OL & 1) ? 0x40 : ((OL & 2) ? 0x80 : 0x100); }
	else if (SL & 0x400) { C = (OL & 1) ? 0x4000 : ((OL & 0x400) ? 0x8000 : 0x100); }
	Cat82 = C;
	Flags80 &= ~0x10;
	if ((Prof.P34 & 0x2000) && ((Opp.P34 & 0x2000) || (Self.EE & 4))) { Flags80 |= 0x10; }
	// Rebuilt every update: 0x40 = a Royal Rumble under Count Out "Lose" (everything of the CPU that puts a man out hangs on it);
	// 0x20 = I am the tag's illegal man, the AI's only tag bit.
	Flags80 &= ~0x20;
	if ((Match.Kind & 0x2000) && !(Match.Rules & 0x40) && !Self.bLegal) { Flags80 |= 0x20; }
	Flags80 &= ~0x40;
	if ((Match.Kind & 0x4000) && (Match.Rules & 0x400)) { Flags80 |= 0x40; }

	SelfSit = Situation(Self, true, SelfSit, Flags80);
	OppSit = Situation(Opp, false, OppSit, Flags80);
	for (int32 i = 0; i < 4; ++i) { PostDist[i] = Dist2(Self.Pelvis, Posts[i]); }
	BodyReach = Opp.BodyReach;
	Q40 = Quad(Self.Pelvis); Q52 = Quad(Opp.Pelvis); Q42 = SideOf(Self.Pelvis); Q54 = SideOf(Opp.Pelvis);

	if (OppStateHist[0] != Opp.State) { FMemory::Memmove(OppStateHist + 1, OppStateHist, sizeof(int16) * 15); OppStateHist[0] = int16(Opp.State); }
}

void FNMAIBrain::TargetPress()
{
	// func_800F559C: replaces the press word; held is not touched.
	if (Self.State == 0xA) { if (!(Self.F4 & 2)) { return; } }
	else if (Self.State == 0x4F) { if (Self.Step != 2) { return; } }
	else if (Self.State != 1) { return; }
	Press = NMAIPad::CRight;
}

bool FNMAIBrain::LastTwo() const
{
	// func_800FCB5C: with more than four records the Royal Rumble asks this of the records present.
	if (!(Match.Kind & 0x4000))
	{
		int32 Lost = 0;
		for (int32 i = 0; i < NM::MaxBodies; ++i) { Lost += (W[i].W94 & 1) ? 1 : 0; }
		return !(Self.W94 & 1) && Lost == 2;
	}
	int32 Left = 0;
	for (int32 i = 0; i < NM::MaxBodies; ++i) { Left += W[i].bPresent && !(W[i].W94 & 1) ? 1 : 0; }
	return !(Self.W94 & 1) && Left == 2;
}

bool FNMAIBrain::SaveGate() const
{
	// func_800F5614
	if ((Match.Kind & 0x2000) && ((Match.Rules & 0x40) || !Self.bLegal)) { return true; }
	if (!(Match.Kind & 0x1000)) { return false; }
	if ((Self.E9 & 1) && RunInActive(true)) { return true; }
	if (Self.E9 & 2) { return (Self.F1 & 2) || RunInActive(true); }
	return false;
}

int32 FNMAIBrain::SaveReach(uint16 PLoc, int32 PQuad, int32 PSide) const
{
	// func_800F609C: 0 out of reach, 1 reachable, 2 both in the ring; 3 / 4 both on the floor, under falls count anywhere only.
	const uint16 U = Self.Loc & PLoc;
	if (U & 1) { return 2; }
	if (!(Match.Rules & 0x4000))
	{
		if (PLoc & 1) { return 1; }
		if (!(U & 4)) { return 0; }
		return (Q42 == PSide || Q40 == PQuad) ? 1 : 0;
	}
	if ((Self.Loc & 4) && (PLoc & 4))
	{
		if (Q42 == PSide) { return 3; }
		if (Q40 == PQuad) { return 4; }
	}
	return 1;
}

bool FNMAIBrain::ThirdDiver() const
{
	// func_800F9C9C
	for (int32 i = 0; i < NM::MaxBodies; ++i)
	{
		const FNMAIW& B = W[i];
		if (B.bPresent && B.Pidx != Self.Pidx && B.Pidx != Opp.Pidx && B.OppIdx == Self.OppIdx)
		{
			const int32 St = B.State;
			if (St == 0xA || St == 0x61 || St == 0x62 || (St >= 0x71 && St <= 0x77) || (St >= 0x79 && St <= 0x7B)) { return true; }
		}
	}
	return false;
}

bool FNMAIBrain::OppStyleIsAerial() const
{
	// func_800F64AC
	const uint8* P = Prof.Params;
	const int32 B = OppSit == 0xF ? (OppHealthP > 99.f ? P[0x1E] : P[0x1F]) : (OppHealthP > 99.f ? P[0x19] : P[0x1A]);
	return B == 2;
}

bool FNMAIBrain::SpringboardRoom(int32* OutSide, int32* OutFrames) const
{
	// func_800F8594
	const float V = Self.RunSpeed;
	const int32 Sd = (OctToOpp() / 2) ^ 2;
	const float D = RopeDist(Sd, Self.Pelvis);
	if (!(V * 7.f + 60.f < D)) { return false; }
	FVector2D Pt;
	switch (Sd) { case 0: Pt = FVector2D(Self.Pelvis.X, AIRing().RopePlane); break; case 1: Pt = FVector2D(AIRing().RopePlane, Self.Pelvis.Y); break;
		case 2: Pt = FVector2D(Self.Pelvis.X, -AIRing().RopePlane); break; default: Pt = FVector2D(-AIRing().RopePlane, Self.Pelvis.Y); break; }
	if (FMath::Abs(Wrap(Angle(Pt, Opp.Pelvis) - InwardAng[Sd])) >= 0xE3) { return false; }
	if (Dist2(Pt, Opp.Pelvis) >= Reach(13) + 50.f) { return false; }
	if (OutSide) { *OutSide = Sd; *OutFrames = int32((D - 60.f) / V); }
	return true;
}

bool FNMAIBrain::BackUpRoom(int32* OutSide, int32* OutFrames) const
{
	// func_800F847C
	const float V = Self.RunSpeed;
	const int32 Sd = (OctToOpp() / 2) ^ 2;
	const float D = RopeDist(Sd, Self.Pelvis);
	if (V * 7.f + 60.f < D && D < 250.f) { if (OutSide) { *OutSide = Sd; *OutFrames = int32(int8((D - 60.f) / V)); } return true; }
	return false;
}

uint16 FNMAIBrain::StrikePad(int32 Flags, int32 Type, int32* OutRange)
{
	// func_800FE7C8
	const TArrayView<const FPadSlot> E = AITables().Strikes[FMath::Clamp(Type, 0, 7)];
	const int32 N = E.Num();
	int32 I = 0;
	if (bFinisher || (Flags & 1))
	{
		I = -1;
		if (!bFinisher) { if (Chance(300)) { for (int32 k = 0; k < N; ++k) { if (Prof.Prefers(E[k].Slot)) { I = k; break; } } } }
		else { for (int32 k = 0; k < N; ++k) { if (E[k].Slot == Prof.Favourite) { I = k; break; } } }
		if (I == -1) { I = Rand1000() % N; }
	}
	if (Flags & 2)
	{
		I = 0;
		for (int32 k = 1; k < N; ++k)
		{
			if (E[k].Range == -1) { continue; }
			const int32 Sk = Prof.ReachFrames[E[k].Range], Si = E[I].Range >= 0 ? Prof.ReachFrames[E[I].Range] : 0;
			if (Sk < Si) { I = k; }
			if (Sk == (E[I].Range >= 0 ? Prof.ReachFrames[E[I].Range] : 0) && Chance(500)) { I = k; }
		}
	}
	if (OutRange) { *OutRange = E[I].Range; }
	return E[I].Pad;
}

void FNMAIBrain::RunApproach(float Trig, bool bCond, uint16 Act, std::initializer_list<int32> Wait, bool bEvadeL)
{
	if (SelfSit == 4) { S(0x77); return; }
	for (int32 WaitSit : Wait) { if (SelfSit == WaitSit) { return; } }
	if (SelfSit != 2) { S(0); return; }
	if (Self.Step != 2) { return; }
	if (PDist < 170.f && Chance(Skill) && (OppSit == 8 || OppSit == 0xB))
	{
		if (bEvadeL) { Held = NMAIPad::L; } else { Press = NMAIPad::DAll; }
		return;
	}
	if (TDist >= Trig) { return; }
	if (bCond) { Held = Act; return; }
	if (Chance(Skill))
	{
		const int32 R = Rand1000();
		if (R < 200) { Held = NMAIPad::R; return; }
		if (R < 600) { Held = NMAIPad::L; return; }
	}
	S(0x77);
}

int32 FNMAIBrain::WhipFollowUp(bool bRebound)
{
	// func_800FFE6C
	if (Self.EE & 4) { if (!bFinisher) { if (P3h() & 4) { return 0x12; } } else if (Prof.Favourite == 0x5E) { return 0x12; } }
	int32 N = 3;
	if (Cat82 & 1)
	{
		const float D = RopeDist((OctToOpp() / 2) ^ 2, Self.Pelvis);
		N = (Prof.P38 & 0x1800000) ? (D < 210.f ? 8 : 3) : (D < 210.f ? 7 : 3);
	}
	const FPadSlot* T = (bRebound ? AITables().WhipTR : AITables().WhipT).GetData();
	if (bFinisher) { for (int32 i = 0; i < N; ++i) { if (T[i].Slot == Prof.Favourite) { return T[i].Pad; } } }
	if (N == 8 && (Flags80 & 0x40) && Chance(850)) { return Chance(500) ? 0x69 : 0x6A; }
	if (Chance(400))
	{
		TArray<int32> L;
		for (int32 i = 0; i < N; ++i) { if (Prof.Prefers(T[i].Slot)) { L.Add(T[i].Pad); } }
		if (L.Num()) { return L[Rand1000() % L.Num()]; }
	}
	return T[Rand1000() % N].Pad;
}

void FNMAIBrain::WhipOthers(int32 Out[2]) const
{
	// func_80101EF0
	Out[0] = Out[1] = -1;
	int32 N = 0;
	for (int32 i = 0; i < NM::MaxBodies; ++i)
	{
		const FNMAIW& B = W[i];
		if (B.bPresent && B.Pidx != Self.Pidx && B.Pidx != Opp.Pidx && (Self.Loc & B.Loc & 0x7FF))
		{
			Out[N++] = Oct(Angle(Self.Pelvis, B.Pelvis));
			if (N == 2) { return; }
		}
	}
}

int32 FNMAIBrain::WhipRopeSide()
{
	// func_80101BDC
	int32 O[2];
	WhipOthers(O);
	const int32 Fo = Oct(Self.Facing);
	const TArray<FNMAIWhipSides>& Cand = UNMAITuningData::Get().WhipRopeSides;
	const TArray<int32>& Row = Cand.IsValidIndex(Fo) ? Cand[Fo].Sides : TArray<int32>();
	const int32 A = At(Row, 0), Bs = At(Row, 1), C = Row.Num() > 2 ? Row[2] : -1;
	const float Fa = RopeDist(A, Self.Pelvis), Fb = RopeDist(Bs, Self.Pelvis);
	const float Fc = C == -1 ? 230.f : 0.f;   // original quirk
	if (Fb < Fa && Fc < Fa && O[0] != A * 2 && O[1] != A * 2) { return A; }
	if (Fc < Fb && O[0] != Bs * 2 && O[1] != Bs * 2) { return Bs; }
	return C != -1 ? C : Rand1000() % 4;
}

int32 FNMAIBrain::WhipCorner()
{
	// func_80101E44
	int32 O[2];
	WhipOthers(O);
	const TArray<FNMAIWhipCorners>& Rows = UNMAITuningData::Get().WhipCorners;
	const int32 Octant = Oct(Self.Facing);
	const TArray<int32>& Row = Rows.IsValidIndex(Octant) ? Rows[Octant].Octants : TArray<int32>();
	for (int32 i = 0; i < 3 && i < Row.Num(); ++i)
	{
		const int32 C = Row[i];
		if (C != -1 && C != O[0] && C != O[1]) { return C; }
	}
	return (Rand1000() % 4) * 2;
}

bool FNMAIBrain::FinisherHold()
{
	// func_801011E4
	const int32 G = Self.Gfl, C = Prof.Class84;
	const bool bBehind = (G & 0x80) != 0;
	if (G & 0x600) { return false; }
	if ((C & 8) && !(Self.EE & 4)) { return false; }
	if (!(Cat82 & 1)) { return false; }
	auto ChgPos = [&]() { Press = Held = NMAIPad::L; PStep = 3; return true; };
	if (C & 0x1000)
	{
		if ((G & 0x180) || !(Flags80 & 0x10)) { return false; }
		if (C & 8) { if (!(Self.EE & 4)) { return false; } Sav10 = DOut[WhipRopeSide()] | 4; ++PStep; return true; }
		if ((C & 0x4000) ? !(G & 4) : (G & 4)) { return false; }
		if (!(C & 0xC00)) { Sav10 = DOut[WhipRopeSide()] | 4; ++PStep; return true; }
		S(0x78); return true;
	}
	if (C & 0x2000)
	{
		if (!(G & 0x100))
		{
			if ((G & 0x684) || !(Flags80 & 0x10)) { return false; }
			Sav10 = DPost[Rand1000() % 4] | 4; ++PStep; return true;
		}
		if (C & 8)
		{
			if ((G & 5) != 5) { return false; }
			if (Prof.Favourite == (bBehind ? 0x8A : 0x80)) { Sav14 = 0x50; ++PStep; return true; }
			return false;
		}
		S(0x1A); return true;
	}
	if (C & 8)
	{
		if ((G & 0x105) != 5) { return false; }
		int32 Tgt;
		if (!(C & 0x10)) { if (bBehind) { return ChgPos(); } Tgt = 0x46; }
		else { if (!bBehind) { return ChgPos(); } Tgt = 0x51; }
		if (Prof.Favourite == Tgt) { Sav14 = 0x50; ++PStep; return true; }
		return false;
	}
	if ((C & 0x4000) ? !(G & 4) : (G & 4)) { return false; }
	if (C & 0x10) { if (!bBehind) { return ChgPos(); } S(0x1A); return true; }
	if (bBehind) { return false; }
	S(0x1A);
	return true;
}

bool FNMAIBrain::RingOutThrow()
{
	// func_8010183C
	if ((Self.Gfl & 0x780)) { return false; }
	if (Match.Rules & 0x400) { return false; }
	const int32 P26 = FMath::Min<int32>(Prof.Params[0x26], 5);
	if (Cat82 & 1)
	{
		if (Self.Pelvis.Y > 510.f) { return false; }
		int32 Pr = 0;
		if (!Self.bLegal && !Opp.bLegal) { Pr = 1000; }
		else if (!bFinisher && Match.TimeOpt != 1) { Pr = At(UNMAITuningData::Get().TossOutChance, P26) + ((Match.Rules & 0x4000) ? 0x96 : 0); }
		if (Chance(Pr)) { S(0x66); return true; }
	}
	if (!(Cat82 & 0x100) || Match.Venue > 9 || (!Self.bLegal && !Opp.bLegal) || Self.Pelvis.Y > AIRing().FloorMaxZ) { return false; }
	const int32 Pr = (Match.Rules & 0x4000) ? At(UNMAITuningData::Get().TossInChance, P26) / 2 : At(UNMAITuningData::Get().TossInChance, P26);
	if (Chance(Pr) || bFinisher) { S(0x67); return true; }
	return false;
}

bool FNMAIBrain::PinMoveAt() const
{
	// func_80100850
	if (!(Opp.F80 & 8)) { return false; }
	const int32 D = FMath::Abs(Wrap(Ang64 - Opp.Facing));
	const bool bSp = (Opp.F80 & 0x10) != 0;
	const int32 K = !Opp.bFaceDown ? (D > 0x3FF ? (bSp ? 6 : 2) : (bSp ? 4 : 0)) : (D > 0x3FF ? (bSp ? 5 : 1) : (bSp ? 7 : 3));
	const int32 MoveSlot = At(UNMAITuningData::Get().LyingMoveSlots, K);
	return (Prof.Flags20(MoveSlot) & 0x200) != 0 || Prof.B1BSlots.Contains(MoveSlot);
}

void FNMAIBrain::RunPlan()
{
	switch (Plan)
	{
	case 0x01: P01(); break;   case 0x02: P02(); break;   case 0x03: P03(); break;
	case 0x04: case 0x05: P04(); break;
	case 0x06: P06(); break;   case 0x07: P07(); break;   case 0x08: P08(); break;   case 0x09: P09(); break;   case 0x0A: P0A(); break;
	case 0x0B: case 0x0C: P0B(); break;
	case 0x0D: case 0x0E: P0D(); break;
	case 0x0F: P0F(); break;
	case 0x10: case 0x11: case 0x12: P10(); break;
	case 0x13: P13(); break;   case 0x14: P14(); break;   case 0x15: P15(); break;   case 0x16: P16(); break;
	case 0x17: case 0x18: P17(); break;
	case 0x19: P19(); break;   case 0x1A: P1A(); break;
	case 0x1B: case 0x1C: S(0); break;
	case 0x1D: P1D(); break;   case 0x1E: P1E(); break;   case 0x1F: P1F(); break;   case 0x20: P20(); break;
	case 0x21: case 0x22: P21(); break;
	case 0x23: P23(); break;   case 0x24: P24(); break;   case 0x25: P25(); break;   case 0x26: P26(); break;
	case 0x27: P27(); break;   case 0x28: P28(); break;   case 0x29: P29(); break;   case 0x2A: P2A(); break;
	case 0x2B: P2B(); break;   case 0x2C: P2C(); break;   case 0x2D: P2D(); break;   case 0x2E: P2E(); break;
	case 0x2F: P2F(); break;   case 0x30: P30(); break;
	case 0x31: case 0x32: P31(); break;
	case 0x33: P33(); break;
	case 0x34: if (PStep == 0) { Held = NMAIPad::CLeft; PStep = 1; } else if (SelfSit != 0x35) { S(0); } break;
	case 0x35: P35(); break;   case 0x36: P36(); break;   case 0x37: P37(); break;   case 0x38: P38(); break;
	case 0x39: case 0x3A: P39(); break;
	case 0x3B: P3B(); break;   case 0x3E: P3E(); break;
	case 0x3C: P3C(); break;   case 0x3D: P3D(); break;
	case 0x3F: case 0x40: P3F(); break;
	case 0x41: case 0x42: P41(); break;
	case 0x43: P43(); break;   case 0x44: P44(); break;   case 0x45: P45(); break;   case 0x46: P46(); break;
	case 0x47: P47(); break;   case 0x48: P48(); break;
	case 0x49: case 0x4A: case 0x4B: case 0x4C: P49(); break;
	case 0x4D: case 0x4E: case 0x4F: case 0x50: case 0x51: P4D(); break;
	case 0x52: case 0x53: case 0x54: case 0x55: case 0x60: case 0x61: case 0x62: case 0x63: P52(); break;
	case 0x56: P56(); break;   case 0x57: P57(); break;   case 0x58: P58(); break;   case 0x59: P59(); break;
	case 0x5A: P5A(); break;   case 0x5B: P5B(); break;   case 0x5C: P5C(); break;   case 0x5E: P5E(); break;
	case 0x5F: P5F(); break;   case 0x64: P64(); break;   case 0x65: P65(); break;   case 0x66: P66(); break;
	case 0x67: P67(); break;   case 0x68: P68(); break;
	case 0x69: case 0x6A: case 0x6B: case 0x6C: case 0x6D: P69(); break;
	case 0x6E: P6E(); break;
	case 0x6F: case 0x70: P6F(); break;
	case 0x71: P71(); break;   case 0x72: P72(); break;   case 0x73: P73(); break;   case 0x74: P74(); break;   case 0x75: P75(); break;
	case 0x76: P76(); break;
	case 0x77: P77(); break;   case 0x78: P78(); break;
	case 0x79: case 0x7A: P79(); break;   case 0x7B: P7B(); break;
	case 0x7C: case 0x7D: case 0x7E: P7C(); break;
	case 0x7F: case 0x80: case 0x81: P7F(); break;
	case 0x82: P82(); break;   case 0x83: P83(); break;   case 0x84: P84(); break;
	case 0x85: P85(); break;   case 0x86: P86(); break;   case 0x87: P87(); break;   case 0x88: P88(); break;
	case 0x8A: P8A(); break;   case 0x8B: P8B(); break;
	case 0x8F: P8F(); break;
	case 0x90: P90(); break;
	case 0x91: P91(); break;
	default: S(0); break;     // 0x89 / 0x8C / 0x8E: NM's own empty handlers that nothing sets; 0x8D is never drawn
	}
}

void FNMAIBrain::P44()
{
	// 0x44 func_8010711C
	switch (PStep)
	{
	case 0:
		Held = NMAIPad::CDown;
		if (History[1] == 0x76) { Held = Sav10 | NMAIPad::CDown; }
		++PStep;
		return;
	case 1:
		switch (SelfSit)
		{
		case 2:
			if (Self.Step == 2 && PDist < 150.f) { Held = NMAIPad::B; return; }
			if (!Self.bDPadRun) { return; }
			if (0x800 - FMath::Abs(Wrap(Angle(Self.Pelvis, Opp.Pelvis) - Angle(Self.Pelvis, Partner().Pelvis))) > 0xE2) { return; }
			S(0x77);
			return;
		case 1:
			Sav10 = DOct[(OctToOpp() + 2) & 7];
			T18 = 20;
			++PStep;
			return;
		case 4: S(0x77); return;
		case 8: return;
		default: S(0); return;
		}
	case 2:
		if (Self.State == 1 && --T18 > 0) { Held = Sav10; return; }
		S(0);
		return;
	default:
		return;
	}
}

void FNMAIBrain::P47()
{
	// 0x47 func_8010761C
	if (Self.Pelvis.Y < 330.f) { S(0); }
	Held = NMAIPad::DDown;
}

void FNMAIBrain::P48()
{
	// 0x48 func_80107668
	uint16 D = 0;
	if (Self.Pidx == 2)
	{
		switch (Q42)
		{
		case 0: D = Self.Pelvis.X < -330.f ? NMAIPad::DDown : NMAIPad::DLeft; break;
		case 1: D = Self.Pelvis.Y < -330.f ? NMAIPad::DLeft : NMAIPad::DDown; break;
		case 2: D = NMAIPad::DLeft; if (Q40 == 2) { S(0); } break;
		case 3: D = NMAIPad::DDown; if (Q40 == 2) { S(0); } break;
		default: S(0); return;
		}
	}
	else
	{
		switch (Q42)
		{
		case 0: D = NMAIPad::DRight; if (Q40 == 0) { S(0); } break;
		case 1: D = NMAIPad::DUp; if (Q40 == 0) { S(0); } break;
		case 2: D = Self.Pelvis.X > 330.f ? NMAIPad::DUp : NMAIPad::DRight; break;
		case 3: D = Self.Pelvis.Y > 330.f ? NMAIPad::DRight : NMAIPad::DUp; break;
		default: S(0); return;
		}
	}
	Held = D;
}

void FNMAIBrain::P8F()
{
	// 0x8F func_8010E26C
	if (Opp.State == 3 || Opp.State == 4 || Opp.State == 0xC)
	{
		const FNMAIW& B = W[Rec((Match.Kind & 0x2000) ? Self.PartIdx : ((Match.Kind & 0x1000) ? (Self.Pidx ^ 2) : 0))];
		if (!B.bPresent || !(B.Loc & 1)) { return; }
		if (B.State != 0x50)
		{
			if (Dist2(Self.Pelvis, B.Pelvis) >= 180.f) { return; }
			Held = DOct[Oct(Angle(Self.Pelvis, B.Pelvis))];
			return;
		}
		if (TDist >= 160.f) { return; }
		S(1);
		return;
	}
	S(0);
}

void FNMAIBrain::P3C()
{
	// 0x3C func_80105BDC
	if (PStep == 0)
	{
		const bool bB = (Self.Pidx & 2) != 0;
		switch (Q42)
		{
		case 1: case 3: Sav10 = bB ? NMAIPad::DUp : NMAIPad::DDown; break;
		case 0: case 2: Sav10 = bB ? NMAIPad::DRight : NMAIPad::DLeft; break;
		default: Sav10 = 0; break;
		}
		T18 = Rand1000() % 18 + 25;
		PStep = 1;
		return;
	}
	if (PStep != 1) { return; }
	Held = Sav10;
	if (--T18 >= 0 && SelfSit == 1) { return; }
	S(0);
}

void FNMAIBrain::P3D()
{
	// 0x3D func_80105D14
	const FNMAIW& Pt = Partner();
	if (!Pt.bLegal && !Pt.bMayComeIn && (Pt.Loc & 2))
	{
		if (PStep == 0)
		{
			T18 = 32;
			Sav10 = DOct[Oct(Angle(Self.Pelvis, Pt.Pelvis))];
			PStep = 1;
			return;
		}
		if (PStep != 1) { return; }
		Held = Sav10;
		if (PDist < 160.f && Chance(Skill) && (OppSit == 8 || OppSit == 0xB) && Decision(TEXT("TagDefend"))) { return; }
		if (--T18 < 1) { PStep = 0; }
		else if (Dist2(Self.Pelvis, Pt.Pelvis) < 80.f)
		{
			if (Pt.State != 1 && Pt.State != 0x95) { S(0); return; }
			Press = NMAIPad::CUp;
		}
		if (Self.State == 1) { return; }
	}
	S(0);
}

void FNMAIBrain::P76()
{
	// 0x76 func_8010B544
	static const uint16 RunAlong[4] = { 0x200, 0x400, 0x100, 0x800 };
	const int32 Sd = Self.ApronSide;
	switch (PStep)
	{
	case 0:
	{
		Held = RunAlong[Sd] | NMAIPad::CDown;
		Sav10 = DIn[Sd];
		const FNMAIW& U = OppOfPartner();
		switch (Sd)
		{
		case 0: VA4 = FVector2D(U.Pelvis.X - 175.f, 265.f); break;
		case 1: VA4 = FVector2D(265.f, U.Pelvis.Y - 175.f); break;
		case 2: VA4 = FVector2D(U.Pelvis.X + 175.f, -265.f); break;
		default: VA4 = FVector2D(-265.f, U.Pelvis.Y + 175.f); break;
		}
		PStep = 1;
		return;
	}
	case 1:
		if (SelfSit != 2) { S(0); return; }
		if (Dist2(Self.Pelvis, VA4) < 50.f) { Press = NMAIPad::DAll; }
		T18 = 100;
		PStep = 2;
		return;
	case 2:
		switch (SelfSit)
		{
		case 2: if (Dist2(Self.Pelvis, VA4) < 50.f) { Press = NMAIPad::DAll; } return;
		case 0x30: PStep = 3; return;
		case 1:
			if (--T18 >= 0)
			{
				if (!Self.bMayComeIn) { return; }
				Press = NMAIPad::CUp;
				Held = Sav10;
				return;
			}
			S(0);
			return;
		default: S(0); return;
		}
	case 3:
		if (SelfSit != 1) { if (SelfSit != 0x30) { S(0); } return; }
		if (Opp.bLegal) { TargetPress(); return; }
		S(PDist > 170.f ? 0x44 : 0);
		return;
	default:
		return;
	}
}

void FNMAIBrain::P01()
{
	// 0x01 func_800FD98C
	if (PStep == 0) { Held = NMAIPad::A; PStep = 1; return; }
	if (SelfSit == 1)
	{
		int32 Pl = 0;
		if (PDist < 160.f && Chance(Skill))
		{
			if (OppSit == 8) { Pl = 0x2E; } else if (OppSit == 0xB) { Pl = Chance(750) ? 0x15 : 0x2B; }
		}
		S(Pl);
	}
	else if (SelfSit != 0xB) { S(0); }
}

void FNMAIBrain::P02()
{
	// 0x02 func_800FDA7C
	switch (PStep)
	{
	case 0:
		if (OppSit == 0x10)
		{
			if ((Cat82 & 0x101) && (Self.EE & 4))
			{
				if (InFront(Self, Opp)) { ++PStep; return; }
				if (!(P3h() & 2) && (P3h() & 1)) { S(0x64); Arg86 = 2; return; }
			}
			if ((Cat82 & 8) && !InFront(Self, Opp)) { S(0); return; }
		}
		else if (OppSit == 0x14)
		{
			if (!(Self.EE & 4)) { if (!bFinisher && Chance(150)) { S(0x5E); Arg86 = 2; return; } }
			else if (!Opp.bFaceDown) { if ((Prof.P3C & 0x600000) == 0x400000) { S(0x5E); Arg86 = 2; return; } }
			else if ((Prof.P3C & 0x600000) == 0x200000) { S(0x5E); Arg86 = 2; return; }
		}
		++PStep; break;
	case 1: Arg86 = 0; Held = NMAIPad::A; PStep = 2; break;
	default:
		if (Self.State == 1) { S(1); PStep = 1; return; }
		if (Self.State == 0x50) { Held = NMAIPad::A; return; }
		S(0);
	}
}

void FNMAIBrain::P03()
{
	// 0x03 func_800FDCD8
	if (PStep == 0)
	{
		if (OppSit == 0xF) { S(0); } else if (Cat82 & 0x101) { Held = NMAIPad::CDown; PStep = 1; } else { S(0); }
		return;
	}
	RunApproach(160.f, (Opp.F80 & 3) == 0 && OppSit != 0xF, NMAIPad::A, { 5, 0xB }, true);
}

void FNMAIBrain::P04()
{
	// 0x04 / 0x05 func_800FDEB8
	static const uint16 C54[4] = { 0x100, 0x400, 0x200, 0x800 }, C5C[4] = { 0x200, 0x400, 0x100, 0x800 };
	static const int32 C64[4] = { 1, 2, 3, 0 };
	switch (PStep)
	{
	case 0:
	{
		if ((Plan == 4 || Plan == 5) && (!(Prof.P38 & 0x1800000) || OppSit == 0xF)) { S(0); return; }
		const int32 Sd = Side4(Angle(Opp.Pelvis, Self.Pelvis));
		V9C = Sd;
		if (RopeDist(Sd, Opp.Pelvis) > 170.f) { T18 = 0; PStep = 2; return; }
		T18 = 15;
		uint16 D = RopeDist(C64[Sd], Opp.Pelvis) > 170.f ? C54[Sd] : C5C[Sd];
		if (D & Self.Touch) { T18 = 0x2D; D = C54[Sd ^ 2]; }
		Sav10 = D; PStep = 1; return;
	}
	case 1: if (SelfSit != 1) { S(0); } else if (--T18 > 0) { Held = Sav10; } else { PStep = 0; } return;
	case 2:
		if (SelfSit != 1) { S(0); return; }
		Sav10 = (V9C & 1) ? (Opp.Pelvis.Y < Self.Pelvis.Y ? 0x400 : 0x800) : (Opp.Pelvis.X < Self.Pelvis.X ? 0x200 : 0x100);
		++PStep; return;
	case 3:
	{
		if (SelfSit != 1) { S(0); return; }
		const float D = (V9C & 1) ? FMath::Abs(Self.Pelvis.Y - Opp.Pelvis.Y) : FMath::Abs(Self.Pelvis.X - Opp.Pelvis.X);
		if (Plan == 4 || Plan == 5)
		{
			if (D >= 15.f) { Held = Sav10; } else { ++PStep; }
			return;
		}
		if (D >= 15.f) { Held = Sav10; return; }
		Held = DOut[V9C] | NMAIPad::CDown;
		Sav10 = Plan == 0xD ? NMAIPad::B : 0xC000;
		VA0 = Reach(Plan == 0xD ? 5 : 6);
		++PStep; return;
	}
	case 4:
		if (Plan == 0xD || Plan == 0xE) { if (SelfSit == 2) { return; } if (SelfSit == 4) { ++PStep; return; } S(0); return; }
		{
			if (OppSit == 0xF) { S(0); return; }
			Arg86 = 0;
			const int32 Need = InFront(Self, Opp) ? 4 : 5;
			if (Plan == Need) { Held = DOut[V9C] | NMAIPad::CDown; ++PStep; } else { const int32 Pl = Plan; S(0x64); Arg86 = Pl; }
		}
		return;
	case 5:
		if (Plan == 0xD || Plan == 0xE) { if (SelfSit == 2) { ++PStep; return; } if (SelfSit == 4) { return; } S(0); return; }
		if (SelfSit == 2) { return; } if (SelfSit == 4) { ++PStep; return; } S(0); return;
	case 6:
		if (Plan == 0xD || Plan == 0xE) { RunApproach(VA0 + 25.f, (Opp.F80 & 5) == 0, Sav10, { 5, 8 }, true); return; }
		if (SelfSit == 2) { ++PStep; return; } if (SelfSit == 4) { return; } S(0); return;
	default:
		RunApproach(130.f, (Opp.F80 & 3) == 0 && OppSit != 0xF, NMAIPad::A, { 5, 0xB }, true);
	}
}

void FNMAIBrain::P06()
{
	// 0x06 func_800FE508
	if (PStep == 0)
	{
		if ((Cat82 & 0xE0FE) == 0)
		{
			if (!Self.bHolding) { Held = StrikePad(1, OppSit == 0x14 ? (Opp.bTreeOfWoe ? 5 : 4) : 0, nullptr); }
			else { Held = (Match.Rules & 0x2000) ? NMAIPad::R : NMAIPad::B; }
		}
		else { Held = NMAIPad::B; }
		++PStep; return;
	}
	if (PStep == 1) { if (SelfSit == 8) { PStep = 2; } else { S(0); } }   // falls into step 2 (original)
	if (SelfSit != 1) { return; }
	if (OppSit > 0x10 && OppSit < 0x13 && (Cat82 & 0x103) && PDist > 170.f && Chance(Skill)) { Decision(TEXT("RunAttack"), { 1.0 }); return; }
	int32 Pl = 0;
	if (PDist < 160.f)
	{
		if (Chance(Skill) && Chance(250)) { PStep = 0; return; }
		if (!Self.bHolding && Chance(Skill))
		{
			switch (OppSit)
			{
			case 8: Held = NMAIPad::R; break;
			case 1: case 0xE: Pl = 1; break;
			case 0xB: Held = Chance(500) ? NMAIPad::A : NMAIPad::L; break;
			default: break;
			}
		}
	}
	S(Pl);
}

void FNMAIBrain::P07()
{
	// 0x07 func_800FEA94
	if (PStep == 0) { Held = NMAIPad::R; T18 = Rand1000() & 0xC; PStep = 1; return; }
	Held = NMAIPad::R;
	if (--T18 < 0) { S(0); }
}

void FNMAIBrain::P08()
{
	// 0x08 func_800FEB14: steps 2 / 3 are never entered from step 1 (it jumps to 4), as in the original.
	if (OppSit != 0xF) { S(0); return; }
	switch (PStep)
	{
	case 0: Arg86 = 0; if (TDist <= BodyReach) { ++PStep; } else { Held = DirToOpp(); } return;
	case 1: if (Plan != 8 || (Cat82 & 1) || (Match.Rules & 0x4000)) { PStep = 4; } else { S(0); } return;
	case 2: if (SelfSit == 0x35) { ++PStep; } else { S(0); } return;
	case 3: if (SelfSit == 0x2F || SelfSit == 0x35) { return; } if (SelfSit == 1) { ++PStep; } else { S(0); } return;
	case 4: Held = NMAIPad::L; S(0); return;
	default: return;
	}
}

void FNMAIBrain::P09()
{
	// 0x09 func_800FEC98
	if (PStep == 0) { Held = NMAIPad::B; PStep = 1; return; }
	if (PStep == 1)
	{
		if (SelfSit != 8) { S(0); return; }
		if (Cat82 & 0x80) { Sav10 = NMAIPad::B; }
		else if (!bFinisher) { if (!Self.bHolding) { Sav10 = StrikePad((Flags80 & 2) ? 2 : 1, 1, nullptr); } }
		else { Sav10 = StrikePad(1, 1, nullptr); }
		Held = Sav10; ++PStep; return;
	}
	if (SelfSit == 1)
	{
		if (OppSit > 0x10 && OppSit < 0x13) { if (PDist > 170.f && Chance(500)) { Decision(TEXT("RunAttack"), { 1.0 }); } }
		else { S(0); }
	}
	else if (SelfSit == 8) { if (Self.State == 0x22) { Held = Sav10; } }
	else { S(0); }
}

void FNMAIBrain::P0A()
{
	// 0x0A func_800FEE64
	if (PStep == 0)
	{
		VA0 = 0.f; Held = NMAIPad::CDown;
		if (Cat82 & 0x80) { Sav10 = NMAIPad::B; VA0 = 175.f; }
		else if (!bFinisher && Self.bHolding) { Sav10 = (Match.Rules & 0x2000) ? NMAIPad::R : NMAIPad::B; VA0 = Reach(14); }
		else
		{
			// func_800FF1B4
			int32 C = -1;
			for (int32 i = 0; i < 4 && C < 0; ++i) { if (FMath::Abs(Wrap(OutwardAng[i] - Ang64)) < 0xAA) { C = 2 * i; } }
			for (int32 i = 0; i < 4 && C < 0; ++i) { if (FMath::Abs(Wrap(Angle(Self.Pelvis, Posts[i]) - Ang64)) < 0xAA) { C = 2 * i + 1; } }
			const int32 F = (!bFinisher && !(Flags80 & 1)) ? 2 : 1;
			int32 Idx = 0;
			if (C == -1) { Sav10 = StrikePad(F, 2, &Idx); }
			else { Sav10 = StrikePad(F, 3, &Idx); if (Idx == 5 || Idx == 6) { Held |= DOct[C]; } }
			VA0 = Reach(FMath::Max(0, Idx));
		}
		++PStep; return;
	}
	RunApproach(VA0 + 20.f, (Opp.F80 & 5) == 0, Sav10, { 5, 8 }, !Self.bHolding);
}

void FNMAIBrain::P0B()
{
	// 0x0B / 0x0C func_800FF288
	if (PStep == 0)
	{
		int32 O = Oct(Angle(Opp.Pelvis, Self.Pelvis));
		if (Self.Pelvis.Size() > 150.f && FMath::Abs(Wrap(OctAng[Oct(Angle(FVector2D::ZeroVector, Self.Pelvis))] - OctAng[O])) < 0x300) { O = (O + (Chance(500) ? 2 : -2)) & 7; }
		VA0 = 0.f; Sav10 = DOct[O]; ++PStep; return;
	}
	if (PStep == 1)
	{
		if (SelfSit != 1) { S(0); return; }
		if (TDist >= 185.f)
		{
			Sav10 = Plan == 0xB ? NMAIPad::B : 0xC000;
			VA0 = Reach(Plan == 0xB ? 3 : 4);
			Held = NMAIPad::CDown; ++PStep;
		}
		else { Held = Sav10; }
		return;
	}
	RunApproach(VA0 + 25.f, (Opp.F80 & 5) == 0, Sav10, { 5, 8 }, true);
}

void FNMAIBrain::P0D() { P04(); }

void FNMAIBrain::P0F()
{
	// 0x0F func_800FFB98
	if (PStep == 0)
	{
		if (SelfSit == 1) { if (OppSit == 0x1D) { return; } if (OppSit == 3) { PStep = 1; } else { S(0); } }
		else if (SelfSit != 0x1C) { S(0); }
		return;
	}
	if (Self.Loc & 4) { S(0); return; }
	if (Cat82 & 1)
	{
		if (Opp.bWhipped && TagCatch()) { S(0x10); return; }
		if (((Match.Kind & 0x1000) || (Flags80 & 0x40)) && (Prof.P34 & 0x700000) && !InHistory(0x72, 5))
		{
			const int32 O = OctToOpp();
			if (RopeDist(O / 2, Self.Pelvis) > 260.f && Level > 1)
			{
				const int32 Pr = (Flags80 & 0x40) ? 450 : (Prof.Params[0x18] == 2 ? 450 : 150);
				if (Chance(Pr)) { S(0x72); return; }
			}
		}
		if ((Prof.P38 & 0x80000) && BackUpRoom(nullptr, nullptr))
		{
			const int32 Pr = (bFinisher && Prof.Favourite == 0x116) ? 1000 : (Prof.Prefers(0x116) ? 400 : 200);
			if (Chance(Pr)) { S(0x5A); return; }
		}
	}
	if (!Opp.bWhipped) { return; }
	if (!(Cat82 & 1)) { S(0); }
	else { S(WhipFollowUp(false)); }
}

void FNMAIBrain::P10()
{
	// 0x10 / 0x11 / 0x12 func_80100174
	switch (PStep)
	{
	case 0:
		if (OppSit != 3) { S(0); }   // no return (original)
		if (FMath::Abs(Wrap(Self.Facing - Opp.Facing)) >= 0x701) { ++PStep; }
		return;
	case 1:
		if (Plan == 0x11) { if (PDist < 200.f) { T18 = 15; ++PStep; return; } }
		else if (PDist < 150.f) { T18 = 3; ++PStep; return; }
		if (OppSit != 3) { S(0); }
		return;
	case 2:
		if (--T18 > 0) { if (Plan == 0x12 && (Self.EE & 4)) { StickY = 0x50; } else { Held = NMAIPad::A; } }
		if (SelfSit == 1) { return; }
		if (SelfSit == 0xB) { ++PStep; } else { S(0); }
		return;
	default:
		if (SelfSit == 0xB) { if (--T18 >= 1) { Held = NMAIPad::A; } } else { S(0); }
	}
}

void FNMAIBrain::P13()
{
	// 0x13 func_80100398
	switch (PStep)
	{
	case 0: if (OppSit == 0xF) { if (TDist <= BodyReach) { PStep = 1; } else { Held = DirToOpp(); } } else { S(0); } return;
	case 1: Held = NMAIPad::R; PStep = 2; return;
	default: if (Self.State == 0x38) { if (Self.Step <= 3) { Held = NMAIPad::R; } } else { S(0); }
	}
}

void FNMAIBrain::P14()
{
	// 0x14 func_80100478
	if (PStep == 0) { Held = NMAIPad::R; PStep = 1; return; }
	if (PStep == 1) { if (SelfSit == 0x36) { PStep = 2; } else { Arg86 = 0; S(0); } return; }
	if (SelfSit != 0x36) { S(Arg86); }
}

void FNMAIBrain::P15()
{
	// 0x15 func_8010051C
	if (PStep == 0) { Held = NMAIPad::L; PStep = 1; return; }
	if (SelfSit == 1)
	{
		int32 Pl = 0;
		if (PDist < 130.f && Chance(Skill) && OppSit == 0xB) { const int32 Q = (Cat82 & 0x101) ? 500 : 1000; Pl = Chance(Q) ? 0x15 : (Q < 750 ? 0x2A : 0x2B); }
		S(Pl);
	}
	else if (SelfSit != 0xE) { S(0); }
}

void FNMAIBrain::P16()
{
	// 0x16 func_80100624
	if (PStep == 0) { if (OppSit == 0xF) { Held = NMAIPad::B; PStep = 1; } else { Arg86 = 0; S(0); } return; }
	if (PStep == 1) { if (SelfSit == 9) { PStep = 2; } else { Arg86 = 0; S(0); } return; }
	if (SelfSit != 9) { S(Arg86); }
}

void FNMAIBrain::P17()
{
	// 0x17 / 0x18 func_801006E0
	if (PStep == 0) { if (Plan == 0x17 && PinMoveAt()) { S(0x13); return; } ++PStep; return; }
	if (PStep == 1)
	{
		if (SelfSit == 1) { Held = (Plan == 0x17 && OppSpiritP < 10.f && (Self.EE & 4)) ? 0xC000 : NMAIPad::A; }
		else if (SelfSit == 0x39) { PStep = 2; }
		else { S(0); }
		return;
	}
	if (PStep != 2) { return; }
	if (SelfSit != 0x39) { S(0); return; }
	if ((Self.Loc & 4) && !(Match.Rules & 0x4000) && Match.bCountOn && Match.CountLeft <= 2) { Press = NMAIPad::R; }
}

void FNMAIBrain::P19()
{
	// 0x19 func_801009B0
	if (Prof.bRevengeRules)
	{
		P19Revenge();
		return;
	}
	const int32 G = Self.Gfl;
	const bool bBehind = (G & 0x80) != 0;
	switch (PStep)
	{
	case 0:
	{
		Sav14 = 0; Sav10 = 0;
		int32 Base, Spr;
		if (!(Opp.EE & 4))
		{
			const int32 K = FMath::Clamp(int32(int8(Prof.Params[0x15])) / 3, 0, 5);
			Base = At(UNMAITuningData::Get().LockUpWait, K); Spr = At(UNMAITuningData::Get().LockUpWaitSpread, K);
			if (Chance(100)) { Base = 15; Spr = 5; }
		}
		else { Base = 15; Spr = 7; }
		T18 = Base + (Spr > 0 ? Rand1000() % (2 * Spr) : 0) - Spr; ++PStep; return;
	}
	case 1:
	{
		if (SelfSit != 0xD) { S(0); return; }
		if (--T18 >= 0) { return; }
		if (bFinisher && FinisherHold()) { return; }
		if (WallShove()) { return; }
		auto ChgPos = [&]() { Press = Held = NMAIPad::L; PStep = 3; };
		auto Stick = [&]() { Sav14 = 0x50; ++PStep; };
		const uint32 P3 = Prof.P3C;
		if ((G & 5) == 5)
		{
			if (((((P3 >> 16) & 1) && ((P3 >> 16) & 2)) || (P3 & 0x30000) == 0) && Chance(200) && !(G & 0x700)) { ChgPos(); return; }
			if (G & 0x100)
			{
				if (Chance(OppSpiritP < 10.f ? 100 : 0)) { Sav10 = 0xC000; ++PStep; return; }
				if (bBehind ? (P3 & 0x400000) : (P3 & 0x200000)) { Stick(); return; }
				S(0x1A); return;
			}
			uint32 Fl;
			if (G & 0x200) { Fl = P3 & 0x800000; }
			else if (G & 0x400) { Fl = P3 & 0x1000000; }
			else
			{
				if ((Prof.P34 & 2) && !bBehind && Chance(700)) { Sav10 = NMAIPad::B; ++PStep; return; }
				if (Chance(OppSpiritP < 10.f ? 100 : 0)) { Sav10 = 0xC000; ++PStep; return; }
				if (bBehind ? (P3 & 0x20000) : (P3 & 0x10000)) { Stick(); return; }
				S(0x1A); return;
			}
			if (Fl) { Stick(); } else { Sav10 = NMAIPad::A; ++PStep; }
			return;
		}
		if (Chance(100) && !(G & 0x700)) { ChgPos(); return; }
		if ((G & 0x180) == 0x100)
		{
			const int32 Pr = (Prof.Prefers(0xB2) || Prof.Prefers(0xB3) || Prof.Prefers(0xCC)) ? 300 : 100;
			if (Chance(Pr)) { Press = Held = NMAIPad::L; S(0); return; }
		}
		if (G & 0x600) { Sav10 = Chance((G & 4) ? 150 : 300) ? NMAIPad::CDown : NMAIPad::A; ++PStep; return; }
		if (G & 0x100)
		{
			if (!bBehind && (Flags80 & 0x10) && Chance((G & 4) ? 0 : 50)) { Sav10 = NMAIPad::CDown; ++PStep; return; }
			S(0x1A); return;
		}
		if (!bBehind)
		{
			if (Flags80 & 0x10)
			{
				if (Match.Venue > 9 && Chance(800))
				{
					LastWayOct = WayBackOctant();
					++WayRolls;
					Sav10 = DOct[LastWayOct] | NMAIPad::CDown; ++PStep; return;
				}
				if (RingOutThrow()) { return; }
				if (!(G & 4)) { if (Chance(75)) { Sav10 = DOct[WhipCorner()] | NMAIPad::CDown; ++PStep; return; } }
				else if ((Cat82 & 1) && (Prof.P38 & 0x1000000) && Prof.Anim69 == 0x417C)
				{
					// func_80101A94
					static const int32 D208[4] = { -0x600, -0x200, 0x200, 0x600 };
					for (int32 i = 0; i < 4; ++i)
					{
						if (PostDist[i] > 230.f && PostDist[i] < 280.f && FMath::Abs(Wrap(D208[i] - Self.Facing)) < 0xAA)
						{
							Sav10 = DPost[i] | NMAIPad::CDown; S(0x75); return;
						}
					}
				}
				if ((Match.Kind & 0x10000) && Chance(500)) { Sav10 = NMAIPad::CRight; ++PStep; return; }
				if (Chance(250)) { Sav10 = DOut[WhipRopeSide()] | NMAIPad::CDown; ++PStep; return; }
			}
			if (!(G & 4)) { S(0x1A); }
			else if ((Prof.P34 & 2) && Chance(700)) { Sav10 = NMAIPad::B; ++PStep; }
			else { S(0x1A); }
			return;
		}
		if (Decision(TEXT("HoldForThird"))) { S(0x6F); }
		else if (Decision(TEXT("DoubleTeam"))) { S(0x70); }
		else { S(0x1A); }
		return;
	}
	case 2:
		if (SelfSit == 0xD) { StickY = Sav14; Press = Held = Sav10; }
		else if (SelfSit != 0x20) { S(0); }
		return;
	case 3: if (SelfSit == 0xD) { if (Self.Step >= 10) { PStep = 4; } } else { S(0); } return;
	default: if (SelfSit == 0xD) { if (Self.Step <= 9) { PStep = 0; } } else { S(0); }
	}
}

void FNMAIBrain::P19Revenge()
{
	const int32 G = Self.Gfl;
	const bool bSpecial = (G & 1) != 0, bStrong = (G & 4) != 0, bBehind = (G & 0x80) != 0, bCorner = (G & 0x100) != 0;
	auto Decide = [this](uint16 Pad, int8 Stick, int32 Next, int32 Choice)
	{
		Sav10 = Pad; Sav14 = Stick; PStep = Next;
		RvLockChoice = Choice; ++RvLockCount;
		bRvLockPending = true;
		RevengeLockPress();
	};
	switch (PStep)
	{
	case 0:
	{
		Sav14 = 0; Sav10 = 0;
		bRvLockPending = RvLockHeldNext = false;
		int32 Base = 15, Spr = 7;
		if (!(Opp.EE & 4))
		{
			const int32 K = FMath::Clamp(int32(int8(Prof.Params[0x15])) / 3, 0, 5);
			Base = At(UNMAITuningData::Get().RevengeLockUpWait, K); Spr = At(UNMAITuningData::Get().RevengeLockUpWaitSpread, K);
			if (Chance(100)) { Base = 15; Spr = 5; }
		}
		T18 = Base + (Spr > 0 ? Rand1000() % (2 * Spr) : 0) - Spr; ++PStep; return;
	}
	case 1:
	{
		if (SelfSit != 0xD) { S(0); return; }
		if (--T18 >= 0) { return; }
		if (Chance(100) && !(G & (0x80 | 0x100 | 0x600))) { Decide(NMAIPad::L, 0, 3, 1); return; }
		if (bSpecial && bStrong)
		{
			if (bCorner)
			{
				if (bBehind ? (Prof.P3C & 0x400000) : (Prof.P3C & 0x200000)) { Decide(0, 0x50, 2, 2); return; }
				const bool bA = Chance(500);
				Decide(bA ? NMAIPad::A : NMAIPad::B, 0, 2, bA ? 5 : 4);
				return;
			}
			if (Prof.bRevengeComboFighter) { Decide(NMAIPad::B, 0, 2, 8); return; }
			if (OppSpiritP < 10.f && Chance(500)) { Decide(uint16(NMAIPad::A | NMAIPad::B), 0, 2, 3); return; }
			Decide(0, 0x50, 2, 2);
			return;
		}
		if (bCorner && Chance(bStrong ? 50 : 100)) { Decide(NMAIPad::CDown, 0, 2, 6); return; }
		if (!(G & (0x80 | 0x100)) && Chance(350))
		{
			const int32 D = Rand1000() % 4;
			const uint16 Dir = uint16(Chance(500) ? At(UNMAITuningData::Get().RevengeWhipCorner, D) : At(UNMAITuningData::Get().RevengeWhipRope, D));
			Decide(uint16(Dir | NMAIPad::CDown), 0, 2, 7);
			return;
		}
		if (bStrong && Prof.bRevengeComboFighter) { Decide(NMAIPad::B, 0, 2, 8); return; }
		const uint16 Btn = Chance(500) ? NMAIPad::A : NMAIPad::B;
		const int32 R = Rand1000();
		Decide(uint16(Btn | (R <= 333 ? NMAIPad::DUp : (R <= 666 ? NMAIPad::DDown : 0))), 0, 2, 9);
		return;
	}
	case 2:
		if (SelfSit != 0xD) { S(0); return; }
		RevengeLockPress();
		return;
	default:
		if (SelfSit != 0xD) { S(0); return; }
		if (bRvLockPending || RvLockHeldNext) { RevengeLockPress(); return; }
		if (Self.Step == 2) { PStep = 0; }
		return;
	}
}

void FNMAIBrain::RevengeLockPress()
{
	// Our hold reads a press only once it is in the hold, so Revenge's one-time decision is shown until the hold has it.
	if (RvLockHeldNext)
	{
		Held = Sav10;
		StickY = Sav14;
		RvLockHeldNext = false;
		return;
	}
	if (!bRvLockPending)
	{
		return;
	}
	Press = Held = Sav10;
	StickY = Sav14;
	if (Self.Step == 2)
	{
		bRvLockPending = false;
		RvLockHeldNext = true;
	}
}

int32 FNMAIBrain::RevengeStruggleChance() const
{
	// h by the perceived own health: >= 129 0.9, 65..128 1.0, below 65 1.2 (floats); x 0.6 (double); below skill 700 x 1.2 (double);
	// then skill x h (float), cut to an int16.
	const int32 H = int16(SelfHealthP);
	float F = H >= 129 ? 0.9f : (H >= 65 ? 1.f : 1.2f);
	F = float(double(F) * 0.6);
	if (Skill < 700) { F = float(double(F) * 1.2); }
	return int16(int32(float(Skill) * F));
}

void FNMAIBrain::P1A()
{
	// 0x1A func_80101590
	if (PStep == 0)
	{
		const int32 G = Self.Gfl;
		const bool bStrong = (G & 4) != 0, bBehind = (G & 0x80) != 0;
		TArrayView<const FPadSlot> T;
		const TArray<FPadSlot>* Gr = AITables().Grapples;
		if (G & 0x100) { T = bBehind ? (bStrong ? Gr[GCornerBackStrong] : Gr[GCornerBackWeak]) : (bStrong ? Gr[GCornerStrong] : Gr[GCornerWeak]); }
		else if (bBehind) { T = bStrong ? Gr[GBackStrong] : Gr[GBackWeak]; }
		else { T = bStrong ? ((Prof.P34 & 2) ? Gr[GFrontStrong9] : Gr[GFrontStrong]) : Gr[GFrontWeak]; }
		if (SelfSit != 0xD) { S(0); return; }
		if (!bFinisher)
		{
			if (Chance(300)) { for (const FPadSlot& E : T) { if (Prof.Prefers(E.Slot)) { Sav10 = E.Pad; PStep = 1; return; } } }
		}
		else { for (const FPadSlot& E : T) { if (E.Slot == Prof.Favourite) { Sav10 = E.Pad; PStep = 1; return; } } }
		Sav10 = T[Rand1000() % T.Num()].Pad; PStep = 1; return;
	}
	if (PStep == 1) { if (SelfSit == 0xD) { Press = Held = Sav10; } else { S(0); } return; }
	S(0);
}

void FNMAIBrain::P1D()
{
	// 0x1D func_80102404
	if (Prof.bRevengeRules)
	{
		if (Chance(RevengeStruggleChance())) { Press = 0xC030; }
		if (SelfSit != 6) { S(0); }
		return;
	}
	float F = At(UNMAITuningData::Get().MashScaleA, FMath::Min<int32>(Prof.Params[0x24], 2));
	if (SelfHealthP < 128.f) { F *= SelfHealthP < 65.f ? (Level > 2 ? 1.3f : 1.25f) : (Level > 2 ? 1.2f : 1.15f); }
	if (Chance(int32(Skill * F * At(UNMAITuningData::Get().MashScaleB, FMath::Min<int32>(Prof.Params[0x25], 4))))) { Press = 0xC030; }
	if (SelfSit != 6) { S(0); }
}

void FNMAIBrain::P1E()
{
	// 0x1E func_8010257C
	if (Chance(int32(Skill * EscapeFactor())) && Chance(900)) { Press = Chance(500) ? NMAIPad::B : NMAIPad::A; }
	if (SelfSit != 3)
	{
		int32 Pl = 0;
		if (SelfSit == 2 && (Self.Loc & 1)) { Pl = Chance(500) ? 0x6B : 0x6C; }
		S(Pl);
	}
}

void FNMAIBrain::P1F()
{
	// 0x1F func_80102660
	if (PStep == 0)
	{
		if (Self.State == 0x49)
		{
			if (Q42 == 1 || Q42 == 3) { Sav10 = Opp.Pelvis.Y < Self.Pelvis.Y ? 0x800 : 0x400; }
			else { Sav10 = Opp.Pelvis.X < Self.Pelvis.X ? 0x100 : 0x200; }
		}
		PStep = 1;
		return;
	}
	switch (SelfSit)
	{
	case 7: case 0xF: case 0x14: case 0x26: case 0x28: case 0x3B: case 0x3C: break;
	case 0x3D: if (!CageShakeOn()) { S(0); return; } break;
	default: S(0); return;
	}
	if (Self.State == 0x49 && (DOut[Q42] & Opp.Touch)) { Held = Sav10; }
	if (Chance(int32(Skill * EscapeFactor()))) { Press = 0xC030; }
}

void FNMAIBrain::P20()
{
	// 0x20 func_801028F0
	if (PStep == 0) { T18 = Rand1000() % 28 + 8; PStep = 1; return; }
	// A tag's illegal man not allowed out of his corner waits no longer than this one update: he re-decides.
	if (SelfSit != 1 || --T18 < 1 || !Self.bAllowedOut || OppState56 != Opp.State) { S(0); return; }
	switch (OppState56)
	{
	case 1: case 0x1B: case 0x1C: case 0x2E: return;
	case 3: case 4: case 0xC:
		// chance(50) is drawn in every kind, before the kind is looked at.
		if (Chance(50) && (Match.Kind & 0x3000))
		{
			const FNMAIW& B = W[Rec((Match.Kind & 0x2000) ? Self.PartIdx : (Self.Pidx ^ 2))];
			if (B.bPresent && (B.Loc & 1) && !(B.EE & Self.EE & 4))
			{
				if (Self.OppIdx == B.OppIdx) { S(0x8F); return; }
				if (Chance(OppDown() ? Skill : Skill / 2)) { TargetPress(); return; }
			}
		}
		[[fallthrough]];
	default:
		if (PDist <= 170.f || !(Cat82 & 0x101)) { return; }
		{
			const int32 C = !Self.bHolding ? 200 : (Prof.Params[0x26] == 3 ? (OppSit != 0xF ? 200 : 0) : 200);
			if (Chance(C)) { Decision(TEXT("RunAttack"), { 1.0 }); }
		}
	}
}

void FNMAIBrain::P21()
{
	// 0x21 (walk + C-up) / 0x22 (run) func_80102C4C
	if ((Flags80 & 0x20) && !Self.bMayComeIn)
	{
		// The tag's illegal man who may not come in: on the apron plan 0; elsewhere 0x22 becomes 0x21 (the walk back onto the apron, which
		// the engine allows him).
		if (Self.Loc & 2) { S(0); return; }
		if (Plan == 0x22) { S(0x21); return; }
	}
	const uint16 ToCentre = DOct[Oct(Angle(FVector2D::ZeroVector, Self.Base) + 0x800)];
	switch (PStep)
	{
	case 0:
		if (SelfSit != 1) { if (SelfSit != 0xE) { S(0); } return; }
		if (Self.W94 & 1) { S(0); return; }
		T18 = 0;
		if (Self.bHolding && Prof.Params[0x26] != 3) { Held = NMAIPad::R; return; }
		PStep = 1; return;
	case 1:
		if (--T18 < 1)
		{
			Sav10 = ToCentre;
			if (Plan == 0x22) { Held = Sav10 | NMAIPad::CDown; PStep = 2; return; }
			T18 = 32;
		}
		if (SelfSit == 1)
		{
			Press = NMAIPad::CUp; Held = Sav10;
			if (!(Self.Loc & 4)) { return; }
			if (!OppTargetsMe()) { return; }   // the tests that give the way in up look at a man who is after me
			if (OppSit == 0x19 || OppSit == 0x1A) { S(0); return; }
			if (PDist >= 170.f) { return; }
			if (Opp.State == 0x20) { S(0); return; }
			if ((Cat82 & 0x101) && (OppSit == 0xB || OppSit == 8)) { S(0); }
			return;
		}
		if (SelfSit == 0x30) { if (Plan == 0x21 && Self.bLegal && Chance(350)) { Press = NMAIPad::CUp; return; } PStep = 3; return; }
		S(0); return;
	case 2:
		switch (SelfSit)
		{
		case 2:
			if (Self.Step == 2 && PDist < 170.f && Chance(Skill) && (OppSit == 8 || OppSit == 0xB)) { Held = NMAIPad::L; }
			else { Held = Sav10 | NMAIPad::CDown; }
			return;
		case 4: S(0x77); return;
		case 5: return;
		case 0x30: case 0x31: PStep = 3; return;
		default: S(0); return;
		}
	case 3:
		if (SelfSit != 0x30) { S(0); return; }
		if (PDist >= 160.f || (OppSit != 0xB && OppSit != 8)) { return; }
		PStep = Chance(Skill) ? 4 : 5; return;
	case 4:
		if (SelfSit != 0x30) { S(0); return; }
		if (Self.Loc & 2) { Held = NMAIPad::R; return; }
		if (OppSit == 0xB) { Held = NMAIPad::L; }
		if (OppSit == 8) { Held = NMAIPad::R; }
		return;
	default: if (SelfSit != 0x30) { S(0); }
	}
}

void FNMAIBrain::P23()
{
	// 0x23 func_80103120
	switch (PStep)
	{
	case 0:
		if (!(Match.Rules & 0x400) && (!Match.bCountOn || Match.CountLeft > 3) && !(Opp.Loc & 1))
		{
			Press = NMAIPad::CUp; Held = DOut[Q42];
			if (SelfSit == 1) { return; }
			if (SelfSit == 0x31) { PStep = 1; return; }
		}
		S(0); return;
	case 1:
		if (SelfSit != 0x31) { S(0); return; }
		if (PDist >= 160.f || (OppSit != 0xB && OppSit != 8)) { return; }
		PStep = Chance(Skill) ? 2 : 3; return;
	case 2:
		if (SelfSit != 0x31) { S(0); return; }
		if (!(Self.Loc & 2)) { if (OppSit == 0xB) { Held = NMAIPad::L; } if (OppSit != 8) { return; } }
		Held = NMAIPad::R; return;
	default: if (SelfSit != 0x31) { S(0); }
	}
}

void FNMAIBrain::P24()
{
	// 0x24 func_80103310
	if (Plan == 0x24 && (Match.Rules & 0x400)) { S(0); return; }
	switch (PStep)
	{
	case 0:
	{
		if (Plan == 0x24 && Match.bCountOn && Match.CountLeft <= 3) { S(0); return; }
		float D = RopeDist(Q54, Self.Pelvis);
		if (Opp.Loc & 1) { D = 0.f; }
		if (D >= 180.f) { Held = NMAIPad::CDown; PStep = 1; }
		else { Press = NMAIPad::CUp; Held = DirToOpp(); PStep = 2; }
		return;
	}
	case 1:
		switch (SelfSit)
		{
		case 4: S(0x77); return;
		case 2: Held = NMAIPad::CDown; return;
		case 0x31: if (PDist >= 160.f || (OppSit != 0xB && OppSit != 8)) { return; } PStep = Chance(Skill) ? 4 : 5; return;
		default: S(0); return;
		}
	case 2:
		Press = NMAIPad::CUp; Held = DirToOpp();
		if (SelfSit == 1) { if (Opp.Loc & 1) { S(0); } return; }
		if (SelfSit == 0x31) { PStep = 3; return; }
		S(0); return;
	case 3:
		if (SelfSit != 0x31) { S(0); return; }
		Held = NMAIPad::CUp;
		if (PDist >= 160.f || (OppSit != 0xB && OppSit != 8)) { return; }
		PStep = Chance(Skill) ? 4 : 5; return;
	case 4:
		if (SelfSit != 0x31) { S(0); return; }
		if (OppSit == 0xB) { Held = NMAIPad::L; }
		if (OppSit == 8) { Held = NMAIPad::R; }
		return;
	default: if (SelfSit != 0x31) { S(0); }
	}
}

void FNMAIBrain::P25()
{
	// 0x25 func_80103690
	if (!(Self.Loc & 1) || !(Opp.Loc & 4) || CountLow(4)) { S(0); return; }
	if ((FMath::Abs(Opp.Pelvis.X) > AIRing().RopePlane && FMath::Abs(Opp.Pelvis.Y) > AIRing().RopePlane) || Opp.Pelvis.Y > AIRing().FloorMaxZ) { S(0); return; }
	switch (PStep)
	{
	case 0:
		if (SelfSit != 1) { S(0); return; }
		Held = DirToOpp();
		if (!(Self.Touch & 0xF00)) { return; }
		if (DOut[Q54] & Self.Touch) { PStep = 1; return; }
		S(0); return;
	case 1:
		if (SelfSit != 1 || Q42 != Q54 || OppSit == 0x30) { S(0); return; }
		if (Q42 == 1 || Q42 == 3) { if (FMath::Abs(Self.Pelvis.Y - Opp.Pelvis.Y) >= 30.f) { Held = Self.Pelvis.Y <= Opp.Pelvis.Y ? 0x800 : 0x400; return; } }
		else if (FMath::Abs(Self.Pelvis.X - Opp.Pelvis.X) >= 30.f) { Held = Self.Pelvis.X <= Opp.Pelvis.X ? 0x100 : 0x200; return; }
		PStep = 2; return;
	case 2:
		if (SelfSit == 1) { if (Opp.F80 & 1) { return; } Press = NMAIPad::A; Held = DOut[Q54]; return; }
		if (SelfSit == 0x1A) { PStep = 3; return; }
		S(0); return;
	default: if (SelfSit != 0x1A) { S(0); }
	}
}

void FNMAIBrain::P26()
{
	// 0x26 func_80103A5C
	if (!(Self.EE & 6) && Prof.Params[0x27] != 2) { StickTaunt(); }
	S(0);
}

void FNMAIBrain::P27()
{
	// 0x27 func_80103AA8
	if (PStep == 0)
	{
		if (SelfSit != 1) { S(0); return; }
		Held = 0;
		float D = 0.f, Dz = 0.f; int32 Face = 0;
		if (!RayFn || !RayFn(Opp.Base - Self.Base, D, Face))
		{
			Sav10 = DirToOpp(); T18 = Rand1000() & 0x16; V9C = 0;
		}
		else
		{
			Sav10 = Self.Base.X < 0.f ? 0x100 : 0x200;
			if (!RayFn(FVector2D(Self.Base.X < 0.f ? 300.f : -300.f, 0.f), D, Face)) { D = 300.f; }
			Sav10 |= Self.Base.Y < 0.f ? 0x800 : 0x400;
			if (!RayFn(FVector2D(0.f, Self.Base.Y < 0.f ? 300.f : -300.f), Dz, Face)) { Dz = 300.f; }
			Sav10 &= Dz < D ? 0x300 : 0xC00;
			T18 = Rand1000() & 0x1D; V9C = 1;
		}
		++PStep; return;
	}
	if (PStep != 1) { return; }
	if (SelfSit != 1 || --T18 < 1) { S(0); return; }
	if (PDist < 180.f && V9C == 0) { S(0); }
	if (OppState56 != Opp.State) { S(0); }
	if ((Self.Loc & 4) && V9C == 0 && Self.Touch != 0) { S(0); return; }
	if (!(Match.Rules & 0x2000) && Self.LastFaceId != 0)
	{
		const uint32 T = uint32(Self.LastFaceId);
		if (T - 0x2E < 3 || T - 0x33 < 3 || T - 0xBC < 8)
		{
			Sav10 = DOct[Oct(Angle(Self.Base, Self.LastFaceMid))];
			Press |= NMAIPad::CLeft;
		}
	}
	Held = Sav10;
	if (Cat82 & 0x100)
	{
		if (V9C == 0 && Q42 != Q54) { Held = DOut[Q54]; }
	}
	if (V9C == 0) { return; }
	if (Match.Venue < 10 && !(Self.Loc & 0x40)) { return; }
	Press |= NMAIPad::CUp;
}

void FNMAIBrain::P28()
{
	// 0x28 func_80103F4C
	if (PStep == 0)
	{
		Held = NMAIPad::CDown;
		if ((Cat82 & 0x100) && Q42 != Q54) { Held = DOut[Q54] | NMAIPad::CDown; }
		PStep = 1; return;
	}
	if (SelfSit == 2) { if (PDist >= 180.f) { return; } Press = NMAIPad::DAll; S(0x77); return; }
	S(SelfSit == 4 ? 0x77 : 0);
}

void FNMAIBrain::P29()
{
	// 0x29 func_80104024
	if (PStep == 0)
	{
		const int32 O = OctToOpp();
		if (Self.Pelvis.Size() > 100.f && FMath::Abs(Wrap(OctAng[Oct(Angle(FVector2D::ZeroVector, Self.Pelvis))] - OctAng[O])) < 0x300)
		{
			Sav10 = DOct[(O + (Chance(500) ? 2 : -2)) & 7]; T18 = (Rand1000() & 0x1F) + 5;
		}
		else
		{
			const int32 K = Rand1000() > 399 ? Rand1000() % 5 + 2 : 0;
			Sav10 = DOct[(O + K) & 7]; T18 = (Rand1000() & 0x1F) + 7;
		}
		PStep = 1; return;
	}
	Held = Sav10;
	if (--T18 <= 0 || OppState56 != Opp.State) { S(0); return; }
	if (OppState56 == 1 || OppState56 == 0x1B || OppState56 == 0x1C || OppState56 == 0x2E) { return; }
	if (PDist <= 170.f || !(Cat82 & 0x101)) { return; }
	const int32 C = !Self.bHolding ? 400 : (Prof.Params[0x26] == 3 ? (OppSit != 0xF ? 400 : 0) : 400);
	if (Chance(C)) { Decision(TEXT("RunAttack"), { 1.0 }); }
}

void FNMAIBrain::P2A()
{
	// 0x2A func_801042F4
	if (PStep == 0) { T18 = GrappleDelay(); PStep = 1; }
	else if (PStep == 1) { if (--T18 < 1) { Held = NMAIPad::L; PStep = 2; } }
	else if (Self.State != 0x6B) { S(0); }
}

void FNMAIBrain::P2B()
{
	// 0x2B func_80104428
	if (PStep == 0) { T18 = GrappleDelay(); PStep = 1; return; }
	if (--T18 < 1) { Held = NMAIPad::A; S(1); PStep = 1; }
}

void FNMAIBrain::P2C()
{
	// 0x2C func_801044B8
	if (PStep == 0)
	{
		const int32 O = Oct(Angle(Opp.Pelvis, Self.Pelvis));
		int32 Idx = O;
		if (Self.Pelvis.Size() > 100.f && FMath::Abs(Wrap(OctAng[Oct(Angle(FVector2D::ZeroVector, Self.Pelvis))] - OctAng[O])) < 0x300) { Idx = (O + (Chance(500) ? 2 : -2)) & 7; }
		Held = DOct[Idx] | NMAIPad::CDown; T18 = (Rand1000() & 7) + 8; PStep = 1; return;
	}
	if (SelfSit == 2) { if (--T18 >= 0) { return; } Press = NMAIPad::DAll; S(0x77); return; }
	S(SelfSit == 4 ? 0x77 : 0);
}

void FNMAIBrain::P2D()
{
	// 0x2D func_80104648
	if (PStep == 0)
	{
		const int32 O = Oct(Angle(Opp.Pelvis, Self.Pelvis));
		int32 Idx = O;
		if (Self.Pelvis.Size() > 100.f && FMath::Abs(Wrap(OctAng[Oct(Angle(FVector2D::ZeroVector, Self.Pelvis))] - OctAng[O])) < 0x300) { Idx = (O + (Chance(500) ? 2 : -2)) & 7; }
		Sav10 = Held = DOct[Idx]; T18 = (Rand1000() & 0xF) + 15; PStep = 1; return;
	}
	if (SelfSit == 1 && T18-- > 0) { Held = Sav10; } else { S(0); }
}

void FNMAIBrain::P2E()
{
	// 0x2E func_801047C4
	if (PStep == 0) { Held = NMAIPad::R; PStep = 1; return; }
	if (SelfSit == 0xE && OppState56 == Opp.State && Opp.FramesLeft >= 2) { Held = NMAIPad::R; } else { S(0); }
}

void FNMAIBrain::P2F()
{
	// 0x2F func_80104860
	if (PStep == 0)
	{
		if (OppSit == 0x1A)
		{
			static const int32 Phase[6][2] = { {0x71,2}, {0x72,3}, {0x75,1}, {0x76,1}, {0x77,1}, {0x78,1} };
			bool bIn = false;
			for (const auto& E : Phase) { bIn |= Opp.State == E[0] && Opp.Step == E[1]; }
			if (!bIn) { return; }
		}
		else if (OppSit != 8 && OppSit != 0x19) { S(0); return; }
		T18 = StrikeDelay();
		JointCount = 0;
		for (int32 i = 0; i < 3; ++i)
		{
			const int32 C = Opp.MoveLimbs[i];
			if (C == 0x14) { JointList[JointCount++] = 9; JointList[JointCount++] = 0x11; }
			else { JointList[JointCount++] = int8(C); }
		}
		PStep = 1;   // falls into step 1 (original)
	}
	if (PStep == 1)
	{
		--T18;
		if (OppSit == 8) { if (T18 > 0) { return; } Held = NMAIPad::R; PStep = 2; return; }
		if (OppSit == 0x19 || OppSit == 0x1A)
		{
			if (T18 > 0) { return; }
			int32 Above = 0;
			for (int32 k = 0; k < JointCount; ++k)
			{
				const int32 J = FMath::Clamp<int32>(JointList[k], 0, 19);
				Above += Opp.JointY[J] - Self.JointY[5] > 50.f;
			}
			if (Above == JointCount) { ++T18; return; }
			Held = NMAIPad::R; PStep = 2; return;
		}
		S(0); return;
	}
	if (SelfSit != 0xE) { S(0); }
}

void FNMAIBrain::P30()
{
	// 0x30 func_80104BB8
	if (PStep == 0) { Sav10 = DirToOpp(); PStep = 1; return; }
	const float R = OppSit == 0xF ? BodyReach - 90.f + 75.f : 120.f;
	if (TDist < R) { S(0); }
	if (OppState56 != Opp.State) { S(0); }
	if (Self.State != 1 && Self.State != 2) { S(0); }
	Held = Sav10;   // written even on the exit update (original)
}

void FNMAIBrain::P31()
{
	// 0x31 (stick taunt) / 0x32 (taunt at a full meter = SPECIAL) func_80104CDC
	if (PStep == 0)
	{
		T18 = 0;
		if (Plan == 0x31) { if ((Self.EE & 6) || Prof.Params[0x27] == 2) { S(0); return; } StickTaunt(); }
		else { if (!(Self.EE & 2)) { S(0); return; } StickY = 80; }
		PStep = 1; return;
	}
	if (Plan == 0x32 && ++T18 > 60) { S(0); }
	if (OppState56 != Opp.State) { S(0); }
	if (SelfSit != 0x2B) { S(0); }
}

void FNMAIBrain::P33()
{
	// 0x33 func_80104E18
	if (PStep == 0) { if (PDist < 220.f) { Held = DPostOpp[Q54]; } else { PStep = 1; } return; }
	if (PStep == 1)
	{
		Held = NMAIPad::CDown;
		if (!bFinisher && Self.bHolding) { Sav10 = (Match.Rules & 0x2000) ? NMAIPad::R : NMAIPad::B; VA0 = Reach(14); }
		else { int32 Idx = 7; Sav10 = StrikePad(1, Opp.bTreeOfWoe ? 7 : 6, &Idx); VA0 = Reach(FMath::Max(0, Idx)); }
		PStep = 2; return;
	}
	switch (SelfSit)
	{
	case 4: S(0x77); return;
	case 2:
		if (Self.Step != 2) { return; }
		if (TDist < VA0 + 20.f) { Held = Sav10; return; }
		if (OppSit == 0x14 || OppSit == 0x1E) { return; }
		if (!Chance(Skill) || PDist <= 160.f) { return; }
		if (Self.bHolding && Prof.Params[0x26] == 3) { Press = NMAIPad::DAll; return; }
		if (Chance(500)) { Press = NMAIPad::DAll; } else { Held = NMAIPad::R; }
		return;
	case 5: case 8: return;
	default: S(0);
	}
}

void FNMAIBrain::P35()
{
	// 0x35 func_80105134
	if (!Chance(int32(Skill * EscapeFactor()))) { return; }
	uint16 Dv;
	if (Chance(int32(Skill * 1.15)))
	{
		if (OppSit == 0xB) { Dv = Chance(500) ? NMAIPad::A : NMAIPad::L; }
		else if (OppSit == 8 || OppSit == 0x19 || OppSit == 0x1A) { Dv = NMAIPad::R; }
		else { Dv = NMAIPad::B; }
	}
	else { Dv = NMAIPad::B; }
	if (SelfSit == 0x10) { if ((Cat82 & 0xE0FE) && Self.Timer < 3.f) { return; } }
	else if (SelfSit == 0x11 || SelfSit == 0x12) { if ((Cat82 & 0xE0FE) && Self.FramesLeft < 3) { return; } }
	else { S(0); return; }
	Press = Held = Dv;
}

void FNMAIBrain::P36()
{
	// 0x36 func_80105354
	if (PStep == 0)
	{
		if (Self.Step < 2)
		{
			if (Chance(Skill) && PDist < 160.f) { Held = NMAIPad::R; }
		}
		else if (Self.Step > 2) { PStep = 1; }
		else if (PDist >= 160.f)
		{
			// No test here for a lost, booked or entering body.
			if ((Match.Kind & 0x2000) && (Self.Loc & PartnerOfOpp().Loc & 1) && Dist2(Self.Pelvis, PartnerOfOpp().Pelvis) < 130.f)
			{
				Held = NMAIPad::R;
				TargetPress();
				return;
			}
			if (Match.Kind & 0xC000)
			{
				for (int32 i = 0; i < NM::MaxBodies; ++i)
				{
					const FNMAIW& B = W[i];
					if (B.bPresent && B.Pidx != Self.Pidx && B.Pidx != Opp.Pidx && Dist2(Self.Pelvis, B.Pelvis) < 160.f)
					{
						Held = NMAIPad::R;
						TargetPress();
						return;
					}
				}
			}
			PStep = 1; return;
		}
		else if (Cat82 & 0x101)
		{
			Held = NMAIPad::R;
			if (FMath::Abs(Wrap(Self.Facing - Ang64)) > 0xA9) { return; }
			const int32 C = Prof.Prefers(0xD9) ? 800 : 500;
			if (!Chance(Skill))
			{
				const int32 R = Rand1000();
				if (R <= 449) { Held |= Chance(C) ? NMAIPad::B : NMAIPad::A; S(0); }
				else if (R < 900) { Held |= NMAIPad::L; ++PStep; }
				else { Held = 0; ++PStep; }
			}
			else switch (OppSit)
			{
			case 1: Held |= Chance(C) ? NMAIPad::B : NMAIPad::A; S(0); break;
			case 8: Held |= NMAIPad::L; ++PStep; break;
			case 0xB: Held |= NMAIPad::B; S(0); break;
			case 0xE: Held |= NMAIPad::A; S(0); break;
			case 0xF: ++PStep; break;
			default: if ((Opp.F80 & 0xC0) || (Opp.F80 & 7)) { ++PStep; } break;
			}
		}
		if (SelfSit != 0x18) { S(0); }
		return;
	}
	if (SelfSit != 1) { if (SelfSit != 0x18) { S(0); } return; }
	if (!Chance(Skill)) { S(0); return; }
	if (OppSit == 8) { Held = NMAIPad::R; return; }
	if (OppSit == 0xB) { S(Chance(500) ? 0x2B : 0x2A); return; }
	S(0);
}

void FNMAIBrain::P37()
{
	// 0x37 func_801057BC
	if (PStep == 0) { T18 = 150; PStep = 1; return; }
	if (OppSit == 0x10 || SelfSit != 1 || Opp.State != OppState56 || --T18 < 0) { S(0); }
}

void FNMAIBrain::P38()
{
	// 0x38 func_80105854
	if (PStep == 0) { Sav10 = Held = DOct[Oct(Angle(Opp.Pelvis, Self.Pelvis))]; PStep = 1; return; }
	if (SelfSit != 1 || PostDist[Opp.Corner & 3] > 380.f || OppSit != 0x19) { S(0); } else { Held = Sav10; }
}

void FNMAIBrain::P39()
{
	// 0x39 (walk) / 0x3A (run) func_80105934
	const int32 C = Opp.Corner & 3;
	if (PStep == 0)
	{
		if (Plan == 0x39) { Sav10 = Held = DPost[C]; } else { Sav10 = 0; Held = DPost[C] | NMAIPad::CDown; }
		PStep = 1; return;
	}
	switch (SelfSit)
	{
	case 2: break;
	case 1: if (Plan == 0x3A) { S(0); return; } Held = Sav10; break;
	case 4: S(0x77); return;
	default: S(0); return;
	}
	if (OppSit == 0x19)
	{
		if (PostDist[C] >= 160.f) { return; }
		if (Self.State == 1) { S(1); } else { Press = NMAIPad::DAll; S(0x77); }
	}
	else if (Self.State == 1) { S(0); } else { Press = NMAIPad::DAll; S(0x77); }
}

void FNMAIBrain::P3B()
{
	// 0x3B func_80105AD0
	if (PStep == 0)
	{
		if (SelfSit != 1) { S(0); }
		if (FMath::Abs(Wrap(Self.Facing - Opp.Facing)) > 0x400 && PDist < Reach(10) + Prof.ReachFrames[10] * 10.f) { Held = NMAIPad::B; PStep = 1; }
		if (OppSit == 2 || OppSit == 3) { return; }
		S(0); return;
	}
	if (SelfSit != 8) { S(0); }
}

void FNMAIBrain::P3E()
{
	// 0x3E func_80105FC8
	switch (PStep)
	{
	case 0:
		if (!(Opp.Loc & 4) || OppSit == 0x30) { S(0); return; }
		if (!(Prof.P38 & 4))
		{
			if (RopeDist(Q54, Self.Pelvis) <= 260.f) { Held = DIn[Q54]; return; }
			PStep = 1; return;
		}
		// func_80106210
		switch (PCount)
		{
		case 0:
		{
			auto EdgeLen = [this](int32 C)
			{
				// func_80132700
				const int32 A = Angle(Posts[C], Opp.Pelvis);
				const double R = double(A) * (2.0 * PI / 4096.0);
				const FVector2D Dir(float(FMath::Sin(R)), float(FMath::Cos(R)));
				FVector2D Q = Posts[C];
				if (FMath::Abs(Dir.Y) > 1e-4f) { const float Zl = Wrap(A) > -0x400 && Wrap(A) < 0x400 ? AIRing().RopePlane : -AIRing().RopePlane; Q += Dir * ((Zl - Posts[C].Y) / Dir.Y); }
				else { Q.X = Dir.X > 0.f ? AIRing().RopePlane : -AIRing().RopePlane; }
				return FVector2D::Distance(Posts[C], Q);
			};
			const int32 C1 = (Q54 + 1) & 3, C2 = Q54 ^ 2;
			Held = DPost[EdgeLen(C2) < EdgeLen(C1) ? C1 : C2] | NMAIPad::CDown; PCount = 1; return;
		}
		case 1: if (SelfSit == 2) { PCount = 2; } else if (SelfSit == 4) { PCount = 3; } else { S(0); } return;
		case 2: if (SelfSit == 2) { return; } if (SelfSit == 1) { PStep = 1; return; } if (SelfSit == 4) { PCount = 3; return; } S(0); return;
		default: if (SelfSit == 2) { Press = NMAIPad::DAll; return; } if (SelfSit == 4) { return; } S(0); return;
		}
	case 1: Held = NMAIPad::CDown; PStep = 2; return;
	case 2:
		switch (SelfSit) { case 4: PStep = 4; return; case 2: Held = NMAIPad::A; return; case 0x1A: PStep = 3; return; default: S(0); return; }
	case 3: if (SelfSit != 0x1A) { S(0); } return;
	default:
		switch (SelfSit)
		{
		case 4: return;
		case 2: Held = Press = NMAIPad::R; return;
		case 5: if (Prof.Params[0x27] != 2 && !(Self.EE & 2)) { StickTaunt(); } return;
		case 0x2B: return;
		default: S(0);
		}
	}
}

void FNMAIBrain::P3F()
{
	// 0x3F (0x10A, A) / 0x40 (0x10B, stick) func_80106438
	auto Guard = [&]() { if (!(Opp.Loc & 4) || OppSit == 0x30) { S(0); return true; } return false; };
	switch (PStep)
	{
	case 0:
	{
		if (Guard()) { return; }
		const bool bOddSide = (Q54 & 1) != 0;
		const float D = bOddSide ? Self.Pelvis.Y - Opp.Pelvis.Y : Self.Pelvis.X - Opp.Pelvis.X;
		if (D >= 50.f) { Held = bOddSide ? 0x400 : 0x200; return; }
		if (D <= -50.f) { Held = bOddSide ? 0x800 : 0x100; return; }
		++PStep; return;
	}
	case 1:
		if (Guard()) { return; }
		if (Q54 == 1 && Self.Pelvis.X < -100.f) { Held = 0x100; return; }
		if (Q54 == 0 && Self.Pelvis.Y < -100.f) { Held = 0x800; return; }
		if (Q54 == 2 && Self.Pelvis.Y > 100.f) { Held = 0x400; return; }
		if (Q54 == 3 && Self.Pelvis.X > 100.f) { Held = 0x200; return; }
		++PStep; return;
	case 2:
		Held = DIn[Q54] | NMAIPad::CDown;
		if (Plan == 0x3F) { Sav10 = NMAIPad::A; Sav14 = 0; } else { Sav10 = 0; Sav14 = 0x50; }
		++PStep; return;
	case 3: if (SelfSit == 2) { return; } if (SelfSit == 4) { ++PStep; return; } S(0); return;
	default:
		if (SelfSit == 4) { Held = Sav10; StickY = Sav14; }
		else if (SelfSit == 2) { if (!(Opp.Loc & 4) || OppSit == 0x30) { Press = NMAIPad::DAll; } else { Held = Sav10; StickY = Sav14; } }
		else if (SelfSit != 0x1A) { S(0); }
	}
}

void FNMAIBrain::P41()
{
	// 0x41 / 0x42 func_801068AC
	switch (PStep)
	{
	case 0:
		T18 = 0;
		if (Self.Loc & 4) { S(0); return; }
		{
			// func_80106C7C
			const bool bTaken = Opp.Corner == Q52 && ((Opp.State == 0x18 && Opp.Step < 5) || Opp.State == 0xA || Opp.State == 0x1C);
			if (bTaken) { S(0); return; }
		}
		Press = NMAIPad::CDown; Sav10 = Held = DPost[Q52] | NMAIPad::CDown; PStep = 1; return;
	case 1:
		if (SelfSit == 2 || Self.State == 0xA) { PStep = 2; return; }
		if (SelfSit == 1) { if (++T18 < 31) { Press = NMAIPad::CDown; Held = Sav10; } else { S(0); } return; }
		S(0); return;
	case 2:
		if (Self.State == 0xA) { PStep = 3; return; }
		if (Self.State == 3 || Self.State == 0x9E || Self.State == 0x9F) { Held = Sav10; return; }
		if (Self.State == 4) { S(0x77); return; }
		S(0); return;
	case 3:
		if (Self.State == 0xA) { Held = NMAIPad::CDown; if (Self.F4 & 2) { PStep = 4; } } else { S(0); }
		return;
	default:
		if (SelfSit != 0x19) { S(0); return; }
		if (Self.F4 & 8) { Held = NMAIPad::CDown; return; }
		switch (OppSit)
		{
		case 0x13: Held = NMAIPad::CDown; [[fallthrough]];
		case 0xF: case 0x10:
			if (Prof.Params[0x27] == 2 || (Self.EE & 2) || OppTimerP < 31.f || !Chance(200)) { return; }
			Held = NMAIPad::CDown; StickTaunt(); return;
		case 0x26: if (!(Opp.F80 & 0x80)) { Held = NMAIPad::CDown; } return;
		case 0x30: case 0x31: Held = NMAIPad::CDown; Press = NMAIPad::R; return;
		default:
			if (Opp.F80 & 1) { Held = NMAIPad::CDown; }
			else if (PDist < Reach(12) + 50.f && PDist > 130.f && Opp.State != 3) { return; }
			else { Held = NMAIPad::CDown; Press = NMAIPad::R; }
		}
	}
}

void FNMAIBrain::P43()
{
	// 0x43 func_80106D44
	switch (PStep)
	{
	case 0:
		if ((Match.Rules & 0x400) || !(Self.Loc & 3)) { S(0); return; }
		if (Self.Loc & 1) { Sav10 = Held = DOut[Q54] | 0xC; PStep = 1; return; }
		if (Flags80 & 0x20)
		{
			if (!(Self.W96 & 0x80) || !Self.bMayComeIn) { return; }
			if (int32(int16(Partner().Health)) > 0x7F && int32(int16(OppOfPartner().Health)) > 0x7F) { return; }
			if (!Chance(200)) { return; }
		}
		PStep = 3;
		return;
	case 1:
		switch (SelfSit)
		{
		case 1: if (Self.Loc & 2) { PStep = 3; } else { S(0); } return;
		case 2: case 0x2A: Held = Sav10; return;
		case 4: S(0x77); return;
		case 0x31: return;
		default: S(0); return;
		}
	case 3:
		if (SelfSit != 1 || !(Self.Loc & 2) || !(Opp.Loc & 1)) { S(0); return; }
		if (FMath::Abs(Wrap(Ang64 - InwardAng[Q42])) < 0x155)
		{
			if (!(Opp.F80 & 5)) { ++PStep; }
			return;
		}
		Held = (Q42 & 1) ? (Self.Pelvis.Y <= Opp.Pelvis.Y ? 0x800 : 0x400) : (Self.Pelvis.X <= Opp.Pelvis.X ? 0x100 : 0x200);
		return;
	case 4: Press = NMAIPad::A; Held = DIn[Q42]; ++PStep; return;
	default: if (SelfSit != 0x1A) { S(0); }
	}
}

void FNMAIBrain::P45()
{
	// 0x45 func_8010735C
	if (PStep == 0)
	{
		int32 Cn, Sp;
		if (Opp.EE & 4) { Cn = 15; Sp = 7; }
		else { Cn = At(UNMAITuningData::Get().LegCatchWait, Prof.Params[0x23] & 3); Sp = At(UNMAITuningData::Get().LegCatchWaitSpread, Prof.Params[0x23] & 3); if (Chance(100)) { Cn = 15; Sp = 5; } }
		T18 = Cn + (Sp > 0 ? Rand1000() % (2 * Sp) : 0) - Sp; PStep = 1; return;
	}
	if (PStep == 1) { if (--T18 < 0) { Press = Chance(500) ? NMAIPad::A : NMAIPad::B; PStep = 2; } return; }
	if (SelfSit != 0x22) { S(0); }
}

void FNMAIBrain::P46()
{
	// 0x46 func_801074E4
	if (PStep == 0) { Sav10 = Chance(500) ? NMAIPad::A : NMAIPad::B; PStep = 1; return; }
	if (SelfSit == 0x23) { Held = Sav10; } else { S(0); }
}

void FNMAIBrain::P49()
{
	// 0x49..0x4C func_80107854
	const bool bWantDown = Plan == 0x4A || Plan == 0x4C;
	switch (PStep)
	{
	case 0: Arg86 = 0; if (Opp.bFaceDown == bWantDown) { PStep = 3; } else { Held = NMAIPad::CLeft; PStep = 1; } return;
	case 1: if (SelfSit == 0x35) { PStep = 2; } else { S(0); } return;
	case 2: if (SelfSit == 0x2F || SelfSit == 0x35) { return; } if (SelfSit == 1) { PStep = 3; } else { S(0); } return;
	case 3:
		if (!(Opp.F80 & 8)) { S(0); return; }
		if (Plan <= 0x4A || (Opp.F80 & 0x10)) { PStep = 4; } else { const int32 Pl = Plan; S(0x14); Arg86 = Pl; }
		return;
	case 4: if (Opp.F80 & 8) { Held = NMAIPad::B; PStep = 5; } else { S(0); } return;
	default: if (SelfSit != 9) { S(0); }
	}
}

void FNMAIBrain::P4D()
{
	// 0x4D..0x51 func_80107A64
	switch (PStep)
	{
	case 0:
		Arg86 = 0;
		if (Plan == 0x4D) { PStep = 4; return; }
		{
			const bool bWantDown = Plan == 0x4F || Plan == 0x51;
			if (Opp.bFaceDown != bWantDown) { Held = NMAIPad::CLeft; PStep = 1; } else { PStep = 3; }
		}
		return;
	case 1: if (SelfSit == 0x35) { PStep = 2; } else { S(0); } return;
	case 2: if (SelfSit == 0x2F || SelfSit == 0x35) { return; } if (SelfSit == 1) { PStep = 3; } else { S(0); } return;
	case 3:
		if (!(Opp.F80 & 8)) { S(0); return; }
		if (Plan <= 0x4F || (Opp.F80 & 0x10)) { PStep = 4; } else { const int32 Pl = Plan; S(0x14); Arg86 = Pl; }
		return;
	case 4:
	{
		int32 O = Oct(Angle(Opp.Pelvis, Self.Pelvis));
		if (Self.Pelvis.Size() > 150.f && FMath::Abs(Wrap(OctAng[Oct(Angle(FVector2D::ZeroVector, Self.Pelvis))] - OctAng[O])) < 0x300) { O = (O + (Chance(500) ? 2 : -2)) & 7; }
		Sav10 = DOct[O]; PStep = 5; return;
	}
	case 5:
		if (Self.State == 1 || Self.State == 2)
		{
			if (BodyReach + 20.f < TDist) { PStep = 6; }
			else if (Self.Touch) { S(0); }
			else { Held = Sav10; }
		}
		else { S(0); }
		if (OppSit != 0xF) { S(0); }
		return;
	case 6: Held = NMAIPad::CDown; PStep = 7; return;
	default:
		switch (SelfSit)
		{
		case 4: S(0x77); return;
		case 2: if (TDist < BodyReach) { Press = Held = NMAIPad::B; } return;
		case 0xA: return;
		default: S(0);
		}
	}
}

void FNMAIBrain::P52()
{
	// 0x52..0x55 func_80107E4C
	const bool bSpecial = Plan >= 0x60;
	const int32 K = Plan - (bSpecial ? 0x60 : 0x52);
	const bool bWantDown = (K & 1) != 0;
	switch (PStep)
	{
	case 0:
		T18 = 0; Arg86 = 0;
		if (OppSit != 0xF) { S(0); return; }
		if (!bSpecial)
		{
			if (Opp.F80 & 0x10) { const int32 Pl = Plan; S(0x16); Arg86 = Pl; return; }
			PStep = 1; return;
		}
		if (Opp.bFaceDown != bWantDown) { Held = NMAIPad::CLeft; PStep = 1; } else { PStep = 3; }
		return;
	case 1:
		if (!bSpecial) { if (Opp.bFaceDown == bWantDown) { PStep = 4; } else { Held = NMAIPad::CLeft; PStep = 2; } return; }
		if (SelfSit == 0x35) { PStep = 2; } else { S(0); } return;
	case 2:
		if (!bSpecial) { if (SelfSit == 0x35) { PStep = 3; } else { S(0); } return; }
		if (SelfSit == 0x2F || SelfSit == 0x35) { return; } if (SelfSit == 1) { PStep = 3; } else { S(0); } return;
	case 3:
		if (!bSpecial) { if (SelfSit == 0x2F || SelfSit == 0x35) { return; } if (SelfSit == 1) { PStep = 4; } else { S(0); } return; }
		if (!(Opp.F80 & 8)) { S(0); return; }
		if (Opp.F80 & 0x10) { PStep = 4; } else { const int32 Pl = Plan; S(0x14); Arg86 = Pl; }
		return;
	case 4:
	{
		if (bSpecial ? ((Opp.F80 & 0x18) != 0x18) : (OppSit != 0xF)) { S(0); return; }
		if (Self.Touch && ++T18 >= 16) { Held = NMAIPad::A; PStep = 5; return; }
		const int32 D = FMath::Abs(Wrap(Ang64 - Opp.Facing));
		const bool bFeet = bSpecial ? (K == 1 || K == 2) : (K == 1 || K == 2);
		if (bFeet)
		{
			if (D > (bSpecial ? 0x51C : 0x4E3)) { Held = NMAIPad::A; PStep = 5; }
			else if (D < 0x11C) { Held = NMAIPad::CDown; PStep = 6; }
			else { Held = DOct[Oct(Opp.Facing)]; }
		}
		else
		{
			if (D <= (bSpecial ? 0x2E2 : 0x31B)) { Held = NMAIPad::A; PStep = 5; }
			else if (D > 0x6E3) { Held = NMAIPad::CDown; PStep = 6; }
			else { Held = DOct[Oct(Opp.Facing) ^ 4]; }
		}
		return;
	}
	case 5: if (SelfSit != 0x39) { S(0); } return;
	case 6: if (SelfSit == 1 || SelfSit == 2) { Held = NMAIPad::CDown; } else if (SelfSit == 0x2A) { PStep = 7; } else { S(0); } return;
	default: if (SelfSit == 2 || SelfSit == 0x2A) { return; } if (SelfSit == 1) { PStep = 4; } else { S(0); }
	}
}

void FNMAIBrain::P56()
{
	// 0x56 func_80108238
	if (PStep == 0) { Sav10 = DOct[(Oct(Opp.Facing) + (Chance(500) ? 2 : -2)) & 7]; PStep = 1; return; }
	if (Self.State != 1 && Self.State != 2) { S(0); return; }
	if (!(Self.Loc & 2) && PDist < 120.f && Chance(Chance(int32(Skill * 0.2)) ? 1 : 0)) { S(0x2F); return; }   // the double call is original
	Held = Sav10;
	if (Opp.State != OppState56) { S(0); }
}

void FNMAIBrain::P57()
{
	// 0x57 func_8010838C
	if (Q42 != Q54) { S(0); return; }
	const float FS = (Q42 & 1) ? Self.Pelvis.Y : Self.Pelvis.X, FO = (Q42 & 1) ? Opp.Pelvis.Y : Opp.Pelvis.X;
	switch (PStep)
	{
	case 0: PStep = 1; return;
	case 1:
		if (Self.State != 1) { S(0); return; }
		if (FMath::Abs(FS - FO) < 30.f) { PStep = 2; }
		else { Held = (Q42 & 1) ? (FS <= FO ? 0x800 : 0x400) : (FS <= FO ? 0x100 : 0x200); }
		return;
	case 2:
		if (Opp.F80 & 1) { return; }
		if (OppSit != 0x30 && (Self.Loc & 2)) { Press = NMAIPad::A; Held = DOut[Q54]; PStep = 3; } else { S(0); }
		return;
	default: if (SelfSit != 0x1A) { S(0); }
	}
}

void FNMAIBrain::P58()
{
	// 0x58 func_801085D8
	if (PStep == 0) { Held = NMAIPad::CDown; PStep = 1; return; }
	if (PStep == 1)
	{
		if (SelfSit != 2) { S(0); return; }
		if (PDist >= Reach(12)) { return; }
		if (OppSit == 0x30) { Press = NMAIPad::DAll; return; }
		Press = Held = NMAIPad::A; PStep = 2; return;
	}
	if (SelfSit != 0x1A) { S(0); }
}

void FNMAIBrain::P59()
{
	// 0x59 func_801086AC
	switch (PStep)
	{
	case 0:
	{
		int32 Sd = 0, N = 0;
		if (!SpringboardRoom(&Sd, &N)) { S(0); return; }
		Sav10 = DOut[Sd]; V9C = N;
		if (OppSit == 0x10) { if (N < OppTimerP) { PStep = 2; } else { S(0); } }
		else if (OppSit == 0x13) { PStep = N < Opp.FramesLeft ? 1 : 2; }
		else { S(0); }
		return;
	}
	case 1:
		if (OppSit == 0x10) { PStep = 2; return; }
		if (OppSit == 0x13)
		{
			const float Lat = (Sav10 == 0x400 || Sav10 == 0x800) ? FMath::Abs(Self.Pelvis.X - Opp.Pelvis.X) : FMath::Abs(Self.Pelvis.Y - Opp.Pelvis.Y);
			if (Lat > 50.f) { S(0); return; }
			if (V9C < Opp.FramesLeft) { return; }
			++PStep; return;
		}
		S(0); return;
	case 2: if (OppSit == 0x10 || OppSit == 0x13) { Held = Sav10 | NMAIPad::CDown; PStep = 3; } else { S(0); } return;
	default:
		switch (SelfSit) { case 2: Press = NMAIPad::A; return; case 4: S(0x77); return; case 0x1A: return; default: S(0); }
	}
}

void FNMAIBrain::P5A()
{
	// 0x5A func_801088EC
	switch (PStep)
	{
	case 0:
	{
		int32 Sd = 0, N = 0;
		if (!BackUpRoom(&Sd, &N)) { S(0); return; }
		// func_80108A34
		const float OS = FMath::Max(1.f, Opp.RunSpeed);
		const float DO = RopeDist(OctToOpp() / 2, Opp.Pelvis);
		T18 = int32(float(int32((DO - 100.f) / OS) + 18) + (460.f - (Reach(13) + 30.f)) / OS) - (N + Prof.ReachFrames[13]);
		Sav10 = DOut[Sd]; PStep = 1; return;
	}
	case 1:
		if (OppSit != 3) { S(0); return; }
		if (T18 < 1) { Held = Sav10 | NMAIPad::CDown; PStep = 2; } else { --T18; }
		return;
	default:
		switch (SelfSit) { case 2: Press = OppSit != 3 ? NMAIPad::DAll : NMAIPad::A; return; case 4: S(0x77); return; case 0x1A: return; default: S(0); }
	}
}

void FNMAIBrain::P5B()
{
	// 0x5B func_80108B38
	switch (PStep)
	{
	case 0: T18 = 0; Sav10 = Held = DOut[Q54]; PStep = 1; return;
	case 1:
		if (OppSit != 0xF) { S(0); return; }
		if (SelfSit == 1)
		{
			if (!Self.Touch) { Held = (TDist < BodyReach && DirToOpp() == Sav10) ? (Sav10 | NMAIPad::CDown) : Sav10; if (Held & NMAIPad::CDown) { Press = NMAIPad::CDown; } }
			else if (Sav10 & Self.Touch) { PStep = 2; }
		}
		else if (SelfSit == 0x2A) { Held = Sav10; }
		else { S(0); }
		return;
	case 2:
		if (SelfSit == 1 && OppSit == 0xF)
		{
			if (FMath::Abs(Wrap(Ang64 - InwardAng[Q42])) < 0x155 || (Self.Touch && ++T18 > 15)) { Press = NMAIPad::A; Held = DOut[Q42]; return; }
			Held = (Q42 & 1) ? (Self.Pelvis.Y <= Opp.Pelvis.Y ? 0x800 : 0x400) : (Self.Pelvis.X <= Opp.Pelvis.X ? 0x100 : 0x200);
		}
		else if (SelfSit == 0x1B) { PStep = 3; }
		else { S(0); }
		return;
	default: if (SelfSit != 0x1B) { S(0); }
	}
}

void FNMAIBrain::P5C()
{
	// 0x5C func_80108E28
	const int32 C = Q52;
	switch (PStep)
	{
	case 0: Sav10 = Held = DPost[C] | NMAIPad::CDown; PStep = 1; return;
	case 1:
		if (OppSit != 0xF) { S(0); return; }
		switch (SelfSit)
		{
		case 2: return;
		case 1: if (PostDist[C] >= 60.f) { Held = Sav10; } else { PStep = 2; } return;
		case 4: S(0x77); return;
		case 0x2A: Held = Sav10; return;
		default: S(0); return;
		}
	case 2:
		if (SelfSit == 1) { if (OppSit != 0xF) { S(0); return; } Held = DPost[C]; if (DPost[C] & Self.Touch) { Press = NMAIPad::A; } }
		else if (SelfSit == 0x1B) { PStep = 3; }
		else { S(0); }
		return;
	default: if (SelfSit != 0x1B) { S(0); }
	}
}

void FNMAIBrain::P5E()
{
	// 0x5E func_80109008
	if (PStep == 0) { Held = NMAIPad::L; PStep = 1; return; }
	if (PStep == 1) { if (SelfSit == 0x15) { PStep = 2; } else { Arg86 = 0; S(0); } return; }
	if (SelfSit != 0x15) { const int32 A = Arg86; S(A); if (A == 2) { PStep = 1; } }
}

void FNMAIBrain::P5F()
{
	// 0x5F func_801090D4
	if (PStep == 0)
	{
		if (Opp.State == 3)
		{
			if (PDist >= 250.f) { return; }
			if (Chance(300)) { S(6); }
			else if (Chance(At(UNMAITuningData::Get().RunCounterChance, Prof.Params[0x23] & 3) + 2 * int32(SelfSpiritP))) { PStep = 1; }
			else { S(0x2C); }
		}
		else if (Opp.State == 8 || OppSit == 8) { if (Chance(At(UNMAITuningData::Get().RunCounterChance, Prof.Params[0x23] & 3))) { PStep = 1; } }
		else { S(0); }
		return;
	}
	if (Opp.State == 3) { return; }
	if (OppSit == 8) { if (Opp.ActiveStart - Opp.AFrame - 1 <= 0) { Held = NMAIPad::R; } }
	else { S(0); }
}

void FNMAIBrain::P64()
{
	// 0x64 func_80109650
	switch (PStep)
	{
	case 0:
		if (TDist < 90.f) { PStep = 1; }
		if (Opp.State != OppState56) { S(0); }
		Held = DirToOpp(); return;
	case 1: Held = NMAIPad::L; PStep = 2; return;
	case 2: if (SelfSit != 0x33) { Arg86 = 0; S(0); } else { PStep = 3; } return;
	default:
		if (SelfSit != 0x33) { const int32 A = Arg86; S(A); if (A == 2) { PStep = 1; } else if (A >= 4 && A <= 5) { PStep = 4; } }
	}
}

void FNMAIBrain::P65()
{
	// 0x65 func_801097A8
	if (Match.Rules & 0x2000) { S(0); return; }
	if (PStep == 0) { Sav10 = DOut[Q42]; PStep = 1; return; }
	if (PStep == 1)
	{
		if (SelfSit == 1 && OppSit != 0x19 && OppSit != 0x1A && (!(Opp.Loc & 4) || PDist >= 200.f))
		{
			if (Self.Pelvis.Y > 560.f) { Sav10 = Q40 < 2 ? 0x100 : 0x200; }
			Press = NMAIPad::CLeft; Held = Sav10; return;
		}
		if (SelfSit == 0x32) { PStep = 2; return; }
		S(0); return;
	}
	if (SelfSit == 1) { if (!Self.bHolding && Chance(At(UNMAITuningData::Get().CrowdRetryChance, Prof.Params[6] & 3))) { PStep = 1; } else { S(0); } }
	else if (SelfSit != 0x32) { S(0); }
}

void FNMAIBrain::P66()
{
	// 0x66 func_80109980
	if (PStep == 0) { Sav10 = DOut[Q42]; PStep = 1; return; }
	if (PStep == 1)
	{
		if (SelfSit != 0xD) { S(0); return; }
		if (Sav10 & Self.Touch) { PStep = 2; }
		else if (!(Sav10 & Opp.Touch)) { Held = Sav10; }
		else { Sav10 = DOut[Q42] | ((Q42 & 1) ? (Self.Pelvis.Y <= Opp.Pelvis.Y ? 0x400 : 0x800) : (Self.Pelvis.X <= Opp.Pelvis.X ? 0x200 : 0x100)); }
		return;
	}
	if (SelfSit == 0xD) { Held = DOut[Q42]; Press = (Match.Kind & 0x10000) ? NMAIPad::CRight : NMAIPad::CUp; }
	else if (SelfSit != 0x1C) { S(0); }
}

void FNMAIBrain::P67()
{
	// 0x67 func_80109BCC
	if (Match.Venue > 9) { S(0); return; }
	switch (PStep)
	{
	case 0: Sav10 = DOct[Oct(Angle(FVector2D::ZeroVector, Self.Pelvis) + 0x800)]; PStep = 1; return;
	case 1:
		if (SelfSit != 0xD) { S(0); return; }
		if (Self.Touch) { PStep = 2; }
		else if (Opp.Touch) { Sav10 = DIn[Q42] | ((Q42 & 1) ? (Opp.Pelvis.Y < Self.Pelvis.Y ? 0x800 : 0x400) : (Opp.Pelvis.X < Self.Pelvis.X ? 0x100 : 0x200)); }
		Held = Sav10; return;
	case 2:
		if (SelfSit != 0xD) { S(0); return; }
		if (!(Q42 & 1)) { if (Self.Pelvis.X > AIRing().RopePlane) { Held = 0x200; return; } if (Self.Pelvis.X < -AIRing().RopePlane) { Held = 0x100; return; } }
		else { if (Self.Pelvis.Y > AIRing().RopePlane) { Held = 0x400; return; } if (Self.Pelvis.Y < -AIRing().RopePlane) { Held = 0x800; return; } }
		PStep = 3; return;
	default:
		if (SelfSit == 0xD) { Press = NMAIPad::CUp; Held = DIn[Q42]; } else if (SelfSit != 0x1C) { S(0); }
	}
}

void FNMAIBrain::P68()
{
	// 0x68 func_80109F50
	if (PStep == 0)
	{
		Sav10 = (Q42 & 1) ? (Chance(500) ? 0x800 : 0x400) : (Chance(500) ? 0x100 : 0x200);
		T18 = Rand1000() & 0xC; Held = Sav10; PStep = 1; return;
	}
	if (SelfSit == 1 && --T18 > 0) { Held = Sav10; } else { S(0); }
}

void FNMAIBrain::P69()
{
	// 0x69..0x6D func_8010A1D0
	static const int32 Entry[4] = { 3, 4, 5, 6 };
	static const uint16 Pads[4] = { 0x4000, 0xC000, 0x4000, 0xC000 };
	switch (PStep)
	{
	case 0:
		if (Plan == 0x6D) { Sav10 = NMAIPad::A; VA0 = 160.f; }
		else { Sav10 = Pads[Plan - 0x69]; VA0 = Reach(Entry[Plan - 0x69]); }
		if (Plan <= 0x6A) { Held = NMAIPad::CDown; PStep = 3; return; }
		if (Self.State == 3) { PStep = 3; return; }
		Held = DIn[OctToOpp() / 2] | NMAIPad::CDown; PStep = 1; return;
	case 1: if (SelfSit == 2) { return; } if (SelfSit == 4) { PStep = 2; return; } S(0); return;
	case 2: if (SelfSit == 2) { PStep = 3; return; } if (SelfSit == 4) { return; } S(0); return;
	default:
		switch (SelfSit)
		{
		case 2:
			if (Self.Step != 2) { return; }
			if (PDist < 170.f && Chance(Skill) && (OppSit == 8 || OppSit == 0xB)) { Held = NMAIPad::L; return; }
			if (TDist < VA0 + 100.f) { Held = Sav10; }
			return;
		case 4: S(0x77); return;
		case 5: case 8: case 0xB: return;
		default: S(0);
		}
	}
}

void FNMAIBrain::P6E()
{
	// 0x6E func_8010A474
	const FVector2D C0 = FVector2D::ZeroVector;
	const float OD = Opp.Pelvis.Size(), SD = Self.Pelvis.Size();
	auto RowFlags = [this](int32 PlanArg) -> uint32
	{
		for (const FPadSlot& E : GroundPlan) { if (E.Pad == PlanArg) { return Prof.Owns(E.Slot) ? Prof.Flags20(E.Slot) : 0u; } }
		return 0u;
	};
	auto RowSlot = [](int32 PlanArg) { for (const FPadSlot& E : GroundPlan) { if (E.Pad == PlanArg) { return E.Slot; } } return 0; };
	switch (PStep)
	{
	case 0:
	{
		if (!(Cat82 & 1)) { S(Arg86); return; }
		if (Arg86 == 8 && TagCornerDrag()) { PStep = 1; return; }
		if (Arg86 != 8 && (RowFlags(Arg86) & 0x200) && (TagCornerDrag() || OD > 60.f)) { PStep = 1; return; }
		if (OD < 60.f || OD < SD) { S(Arg86); return; }
		if (Arg86 == 0x52 && Prof.Anim0xEC_B1B) { PStep = 1; return; }
		if (!(Cat82 & 1) || !(Match.Rules & 2) || Level < 2) { S(Arg86); return; }
		int32 Pr = 0;
		if (OppTimerP > 30.f)
		{
			if (Arg86 == 8) { Pr = bFinisher ? 300 : 150; }
			else if (RowFlags(Arg86) & 0x1E00)
			{
				Pr = !bFinisher ? ((Prof.Params[0x1E] == 1 || Prof.Params[0x1F] == 1) ? 200 : 50)
					: (Prof.Favourite == RowSlot(Arg86) ? 1000 : 150);
			}
		}
		if (Chance(Pr)) { PStep = 1; } else { S(Arg86); }
		return;
	}
	case 1: if (SelfSit == 1) { Held = NMAIPad::CLeft | DOct[Oct(Angle(C0, Opp.Pelvis) + 0x800)]; PStep = 2; } else { S(Arg86); } return;
	case 2:
		if (SelfSit == 0x39) { if (OD >= 60.f) { Held = NMAIPad::CLeft | DOct[Oct(Angle(C0, Opp.Pelvis) + 0x800)]; } else { PStep = 3; } }
		else { S(Arg86); }
		return;
	default: if (SelfSit != 0x2F && SelfSit != 0x39) { S(Arg86); }
	}
}

void FNMAIBrain::P6F()
{
	// 0x6F (C-down) / 0x70 (C-up) func_8010A9F4
	if (SelfSit == 0xD && (Self.Gfl & 0x80)) { Press = Held = Plan == 0x6F ? NMAIPad::CDown : NMAIPad::CUp; } else { S(0); }
}

void FNMAIBrain::P71()
{
	// 0x71 func_8010AA5C
	const TArray<int32>& RunIn = AITables().RunInClips;
	if (PStep == 0)
	{
		bool bOk = false;
		for (int32 A : RunIn) { bOk |= Prof.AnimE8 == A; }
		if ((Self.EE & 2) || Prof.Params[0x27] == 2 || !bOk) { S(0); return; }
		int32 Q = Q52;
		if (PostDist[Q ^ 2] <= 100.f) { Q ^= 1; }
		Press = NMAIPad::CDown; Held = DPostOpp[Q] | NMAIPad::CDown; PStep = 1; return;
	}
	switch (SelfSit) { case 2: StickY = 0x50; return; case 4: S(0x77); return; case 0x2B: return; default: S(0); }
}

void FNMAIBrain::P72()
{
	// 0x72 func_8010AC3C
	switch (PStep)
	{
	case 0:
	{
		const int32 Sd = (OctToOpp() / 2) ^ 2;
		V9C = DOut[Sd];
		Sav10 = ((Flags80 & 0x40) && RopeDist(Sd, Self.Pelvis) < 200.f && Chance(700)) ? uint16(V9C) : 0;
		PStep = 1; return;
	}
	case 1:
		if (SelfSit != 1) { S(0); return; }
		if (FMath::Abs(Wrap(Self.Facing - Opp.Facing)) > 0x400 && PDist < 260.f)
		{
			Held = NMAIPad::L;
			if (Prof.P34 & 0x100000) { Held = uint16(V9C) | NMAIPad::L; }
			if ((Prof.P34 & 0x400000) && Chance(500)) { Held |= uint16(V9C); }
			PStep = 2; return;
		}
		if (OppSit == 2 || OppSit == 3) { if (!(Sav10 & Self.Touch)) { Held = Sav10; } return; }
		S(0); return;
	case 2: if (SelfSit == 0x3A) { PStep = 3; } else { S(0); } return;
	default: if (SelfSit != 0x2F && SelfSit != 0x3A) { S(0xF); }
	}
}

void FNMAIBrain::P73()
{
	// 0x73 func_8010AEDC
	switch (PStep)
	{
	case 0:
		if (OppSit != 0x29) { S(0); return; }
		T18 = Opp.FramesLeft - 6 - Prof.ReachFrames[0];
		PStep = 1;
		return;
	case 1:
		if (--T18 < 0) { Held = NMAIPad::B; PStep = 2; return; }
		if (TDist > 130.f) { Held = DirToOpp(); }
		return;
	case 2:
		if (SelfSit == 8) { if (Self.State == 0x22) { Held = NMAIPad::B; } return; }
		S(0);
		return;
	default: return;
	}
}

void FNMAIBrain::P74()
{
	// 0x74 func_8010B004
	switch (PStep)
	{
	case 0: case 2:
		if (SelfSit == 4) { ++PStep; } else if (SelfSit == 2 || SelfSit == 0x2A || SelfSit == 0x37) { Held = NMAIPad::CDown; } else { S(0); }
		return;
	case 1: case 3:
		if (SelfSit == 2 || SelfSit == 0x37) { Held = NMAIPad::CDown; ++PStep; } else if (SelfSit != 4) { S(0); }
		return;
	case 4:
		switch (SelfSit) { case 4: S(0x77); return; case 2: case 0x37: if (TDist < BodyReach) { Press = Held = NMAIPad::B; } return; case 0xA: PStep = 5; return; default: S(0); return; }
	default:
		if (SelfSit == 0xA || SelfSit == 0x2F) { return; }
		S(0);
	}
}

void FNMAIBrain::P75()
{
	// 0x75 func_8010B1C4
	if (!(Cat82 & 1)) { S(0); return; }
	switch (PStep)
	{
	case 0: if (SelfSit == 0xD) { Press = Held = Sav10; } else if (SelfSit == 0x1C) { PStep = 1; } else { S(0); } return;
	case 1:
		if (OppSit == 0x17 || OppSit == 0x14)
		{
			V9C = Q52;
			T18 = int32(PostDist[Q52] * 0.29454545454545455) - int32(2.f * RopeDist(Q52, Self.Pelvis) / FMath::Max(1.f, Self.RunSpeed) + 18.f);
			PStep = 2;
		}
		else if (OppSit != 0x1D && OppSit != 0x1F) { S(0); }
		return;
	case 2: if (--T18 <= 0) { Held = DOut[V9C] | NMAIPad::CDown; PStep = 3; } return;
	case 3: if (SelfSit == 2) { return; } if (SelfSit == 4) { PStep = 4; return; } S(0); return;
	case 4: if (SelfSit == 2) { PStep = 5; return; } if (SelfSit == 4) { return; } S(0); return;
	default:
		switch (SelfSit)
		{
		case 2:
			if (Self.Step != 2) { return; }
			if (PDist < 185.f && Chance(Skill) && (OppSit == 8 || OppSit == 0xB)) { Held = NMAIPad::L; return; }
			if (!(Opp.F80 & 3)) { Held = NMAIPad::A; return; }
			if (Chance(Skill)) { const int32 R = Rand1000(); if (R < 200) { Held = NMAIPad::R; return; } if (R < 600) { Held = NMAIPad::L; return; } }
			S(0x77); return;
		case 4: S(0x77); return;
		case 5: case 0xB: return;
		default: S(0);
		}
	}
}

void FNMAIBrain::P77()
{
	// 0x77 func_8010B8B0
	if (SelfSit == 2) { Press = NMAIPad::DAll; } else if (SelfSit != 4) { S(0); }
}

void FNMAIBrain::P78()
{
	// 0x78 func_8010B8F8
	if (Self.State != 0x51) { S(0); return; }
	const int32 Fo = Oct(Self.Facing), Po = Oct(Angle(FVector2D::ZeroVector, Self.Pelvis));
	const float R = Self.Pelvis.Size();
	static const uint16 F60[8] = { 0x100, 0x400, 0x400, 0x200, 0x200, 0x800, 0x800, 0x100 }, F70[8] = { 0x200, 0x800, 0x800, 0x100, 0x100, 0x400, 0x400, 0x200 };
	switch (PStep)
	{
	case 0: if (R < 75.f || Fo == Po) { PStep = 2; } else { V9C = (Po & 1) == 0 ? 1 : 0; PStep = 1; } return;
	case 1:
		if (R >= 75.f && Fo != Po)
		{
			if (Fo == (Po ^ 4)) { Held = V9C ? F70[Po] : F60[Po]; return; }
			if (Q42 != Q54 && Q40 != Q52) { PStep = 2; return; }
			if (FMath::Abs(Wrap(PostAng[Q40] - Self.Facing)) >= 0x200 && FMath::Abs(Wrap(OutwardAng[Q42] - Self.Facing)) >= 0x200)
			{
				Sav10 = Held = DOct[Oct(Angle(FVector2D::ZeroVector, Self.Pelvis) + 0x800)]; T18 = 10; PStep = 6; return;
			}
		}
		PStep = 2; return;
	case 2: Sav10 = DOct[Fo]; PStep = 3; return;
	case 3: if (Self.HoldTimer > 30 && R < 130.f) { Held = Sav10; } else { PStep = 4; } return;
	case 4: Sav10 = Held = DOut[WhipRopeSide()] | NMAIPad::CDown; PStep = 5; return;
	case 5: if (SelfSit == 0xD) { Press = Held = Sav10; } else { S(0); } return;
	default: Held = Sav10; if (--T18 < 0) { PStep = 1; }
	}
}

void FNMAIBrain::P90()
{
	// 0x90 func_8010E3F4
	const FNMAIW* T = nullptr;
	if ((Match.Kind & 0x4000) && (Opp.W94 & 1))
	{
		for (int32 i = 0; i < NM::MaxBodies && !T; ++i) { if (W[i].Pidx != Self.Pidx && !(W[i].W94 & 1)) { T = &W[i]; } }
	}
	if (!T) { S(0); return; }
	if (PStep == 0) { Held = DOct[Oct(Angle(Self.Base, T->Base))] | NMAIPad::CDown; PStep = 1; return; }
	if (PStep != 1) { return; }
	if (SelfSit == 2)
	{
		if (Dist2(Self.Base, T->Base) >= 200.f) { return; }
		Press = NMAIPad::DAll;
		S(0x77);
	}
	else { S(SelfSit == 4 ? 0x77 : 0); }
}

int32 FNMAIBrain::Advantage(int32 K) const
{
	// func_80102360: ((my perceived spirit / 2 + base) - (his spirit / 4 + his health)) / 2 in C integer division; base 100, 200 (k 1), 300 (k 2)
	const int32 Base = K == 1 ? 200 : (K == 2 ? 300 : 100);
	return ((int32(int16(SelfSpiritP)) / 2 + Base) - (int32(int16(OppSpiritP)) / 4 + int32(int16(OppHealthP)))) / 2;
}

// Def Jam: Fight for NY's CPU around a fighter stuck on a wall (not No Mercy's): W = max(1, base + int(diff x (100 - D))).

namespace
{
	constexpr float WallUnit = 8.25f;
	constexpr float WallNear = 30.f * WallUnit;
	constexpr float WallStep = 19.f * WallUnit;
	constexpr float WallFar = 40.f * WallUnit;
	constexpr float WallGrabRange = 110.f;           // pelvis to pelvis: from here No Mercy's strong lunge reaches a wrestler slumped on the rail
	constexpr float WallStrikeRange = 130.f;
}

int32 FNMAIBrain::WallDifficulty() const { return At(UNMAITuningData::Get().WallDifficultyByLevel, FMath::Clamp(Level, 0, 4)); }

void FNMAIBrain::P91()
{
	// 0x91, not No Mercy's: the grab on an opponent stuck on a wall.
	if (PStep == 0)
	{
		if (!Opp.bWallStuck || SelfSit != 1) { S(0); return; }
		if (TDist > WallGrabRange) { Held = DirToOpp(); return; }
		Held = NMAIPad::A; PStep = 1; return;
	}
	if (Self.State == 0x50) { Held = NMAIPad::A; return; }
	S(0);
}

void FNMAIBrain::WallMash()
{
	// FUN_002f9970. An update is two of the game's ticks; R stands for the game's strong modifier.
	const int32 D = WallDifficulty();
	const int32 Burst = D < 34 ? 4 : (D < 67 ? 7 : 10), Pause = D < 34 ? 15 : (D < 67 ? 10 : 5);
	if (WallMashTick % (2 * Burst + Pause) < 2 * Burst) { Press = Held = NMAIPad::R; }
	WallMashTick += 2;
}

bool FNMAIBrain::WallShove()
{
	// FUN_002fab38 situation 5: here the shove is No Mercy's Irish whip straight at the barricade.
	const bool bRecent = WallShoveBar > 0;
	if (bRecent) { --WallShoveBar; }
	if (!Self.bWallShove || !(Cat82 & 0x100) || !(Flags80 & 0x10) || (Self.Gfl & 0x780)) { return false; }
	const int32 O = Oct(Self.WallShoveAng);
	if (FMath::Abs(Wrap(OctAng[O] - Self.Facing)) < 0x300) { return false; }   // func_8011B168 turns a whip within 67.5 deg of my facing behind me: the wall is past him
	const int32 Wt = bRecent ? 1 : 120;
	if (Rand1000() % (Wt + 81) >= Wt) { return false; }
	WallShoveBar = 5;
	Sav10 = DOct[O] | NMAIPad::CDown;
	++PStep;
	return true;
}

void FNMAIBrain::UpdateByTrees(const FNMAIW All[NM::MaxBodies], int32 InSelf, TArray<FString>* Trace)
{
	SetInputs(All, InSelf);
	const UNMAITreeSet* Set = UNMAITreeSet::Get();
	if (!Set || !Set->Update)
	{
		Held = Press = 0;
		StickX = StickY = 0;
		return;
	}
	FNMAITreeContext Ctx(*this);
	Ctx.Trace = Trace;
	ActiveTrace = Trace;
	FNMAITreeRunner::RunTree(Set->Update, Ctx);
	ActiveTrace = nullptr;
}

bool FNMAIBrain::Decision(const TCHAR* Name, std::initializer_list<double> Args)
{
	FNMAITreeContext Ctx(*this);
	Ctx.Trace = ActiveTrace;
	return FNMAITreeRunner::RunNamed(FName(Name), Ctx, TConstArrayView<double>(Args.begin(), int32(Args.size())));
}

void FNMAIBrain::TreePlan(int32 P, int32 Mode, int32 Arg)
{
	switch (Mode)
	{
	case 1: SKeep(P); break;
	case 2: S2(P); break;
	case 3: SArg(P, Arg); break;
	default: S(P); break;
	}
}

#include "AI/Tree/NMAITreeVocab.generated.inl"
