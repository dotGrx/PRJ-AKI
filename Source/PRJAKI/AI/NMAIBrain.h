// The CPU opponent's decision core, a 1:1 port of WWF No Mercy's AI (Docs/NM_AI.md). Like NM's, it produces pad input only.

#pragma once

#include "CoreMinimal.h"
#include "Core/NMTypes.h"

class ANMWrestler;

/** NM pad bits as the AI writes them: logical buttons, D-pad in world directions (up +z, right +x). */
namespace NMAIPad
{
	constexpr uint16 A = 0x8000, B = 0x4000, Z = 0x2000, DUp = 0x800, DDown = 0x400, DLeft = 0x200, DRight = 0x100,
		L = 0x20, R = 0x10, CUp = 8, CDown = 4, CLeft = 2, CRight = 1, DAll = 0xF00;
}

/** One wrestler as NM's AI sees it. */
struct FNMAIW
{
	int32 State = 1;
	int32 Step = 0;
	uint16 Loc = 1;           // 1 ring, 2 apron, 4 floor, 0x40 table
	uint16 F80 = 0;           // 1 busy, 8 lying, 0x10 sitting / all fours, 0x40 pinning, 0x80 pinned
	bool bFaceDown = false;
	uint8 EE = 0;             // 1 zero spirit, 2 full, 4 SPECIAL
	bool bHolding = false;
	bool bWhipped = false;
	bool bCornerRun = false;
	bool bStrongWhip = false;
	float Health = 255.f;
	float Spirit = 50.f;
	float Parts[5] = { 50.f, 50.f, 50.f, 50.f, 50.f };
	float Timer = 0.f;
	float SpecialTimer = 0.f;
	FVector2D Pelvis = FVector2D::ZeroVector;
	float PelvisY = 90.f;
	FVector2D Base = FVector2D::ZeroVector;
	int32 Facing = 0;         // 12-bit (0 = +z, 0x400 = +x)
	int32 AFrame = 0;
	int32 FramesLeft = 0;
	int32 ActiveStart = 0;
	int32 Gfl = 0;            // grapple flags: 1 special, 4 strong, 0x80 behind, 0x100 corner, 0x200 rope, 0x400 apron
	int32 Corner = 0;
	uint8 F4 = 0;             // turnbuckle bits: 1 climbing, 2 idle on top, 8 taunting on top
	bool bTreeOfWoe = false;
	uint16 Touch = 0;
	float RunSpeed = 12.f;
	int32 HoldTimer = 0;
	float BodyReach = 90.f;
	uint32 P34 = 0x02C02809;
	float JointY[20] = {};
	int32 MoveLimbs[3] = { 0, 0, 0 };
	int32 LastFaceId = 0;
	FVector2D LastFaceMid = FVector2D::ZeroVector;
	bool bPresent = true;
	int32 Pidx = 0;
	int32 OppIdx = 1;
	int32 PartIdx = 0;        // the slot of its partner: with a second or a run-in, a legal man's is slot | 2 and theirs slot & 1; otherwise its own
	uint8 E9 = 0x10;          // 1 the second, 2 a run-in, 4 guest referee, 0x10 legal
	uint8 F1 = 0;             // 1 lost with the next entrant booked into the record, 2 a run-in's job is on, 0x10 just entered
	bool bDPadRun = false;
	uint16 W94 = 0;           // 1 lost, 2 loss seen, 4 winner, 8 pinfall, 0x10 ring-out pending, 0x20 submission, 0x40 TKO
	uint16 W96 = 0;
	                          // Filled for the AI's own record only.
	uint32 P38 = 0;
	bool bCpu = false;
	bool bLegal = true;
	bool bTeamB = false;
	uint8 F2 = 0;
	int32 DC = 0;
	float DE = 0.f;
	bool bMayComeIn = false;
	bool bAllowedOut = true;
	int32 ApronSide = 0;
	uint32 MoveRec20 = 0;
	float LastDamage = 0.f;
	uint16 F8C = 0;
	bool bDownFrozen = false;
	// The ladder match (kept apart from Loc, which its users compare).
	bool bOnLadder = false;
	bool bLadderTop = false;
	int32 LadderLevel = 0;
	int32 Blocker = -1;       // the body my push met this update: a wrestler's index, >= 100 an object, -1 none
	bool bHoldingLadder = false;
	int32 Side60 = 0;
	int32 Side64 = 0;
	uint16 LastFaceDir = 0;
	uint16 LastFaceFlags = 0;
	bool bWallStuck = false;
	bool bWallShove = false;
	int32 WallShoveAng = 0;
};

struct FNMAIMatch
{
	uint32 Rules = 0;
	uint32 Kind = 0x1000;     // 0x1000 single, 0x2000 tag, 0x4000 Royal Rumble / Survival, 0x8000 triple threat, 0x10000 cage, 0x20000 handicap, 0x80000 guest referee, 0x100000 ladder
	int32 CountMode = 0;      // 0 none / 1 10 count / 2 20 count
	bool bCountOn = false;
	int32 CountLeft = 0;
	int32 ClockMin = 0;
	int32 TimeOpt = 0;
	int32 Venue = 0;          // < 10 a normal arena, 10..19 a stage area, 20 the hallway, 21..24 the rooms
	bool bLadder = false;
	// The active area's way back toward the ring, as its door gives it (in the area's game space): 0 none (a random octant),
	// 1 a heading (the stage areas and the hallway), 2 a point (the rooms).
	int32 WayBack = 0;
	FVector2D WayPoint = FVector2D::ZeroVector;
	FVector2D WayHeading = FVector2D(0.f, -1.f);
	float WayHalfWidth = 180.f;
};

struct FNMAILadder
{
	bool bValid = false;
	int32 Holder = -1;
	bool bUpright = false;
	FVector2D Pos = FVector2D::ZeroVector;
	FVector2D N[2] = { FVector2D::ZeroVector, FVector2D::ZeroVector };
	int32 Region = 4;
};

/** Per-wrestler AI data. */
struct FNMAIProfile
{
	uint8 Params[0x40] = {};
	uint32 P38 = 0, P3C = 0, P34 = 0x02C02809;
	TSet<int32> Preferred;
	TSet<int32> Owned;
	int32 Favourite = 0;
	int32 Class84 = 0;
	/** Reach of slots 0xBA..0xCD (0..10), dive average (11), 0x110 (12), 0x116 (13), weapon run swing (14). */
	float Reach[17] = {};
	int32 ReachFrames[17] = {};
	bool Prefers(int32 Slot) const { return Preferred.Contains(Slot); }
	TMap<int32, uint32> RecFlags;
	uint32 Flags20(int32 Slot) const { const uint32* F = RecFlags.Find(Slot); return (F ? *F : 0u) | (Prefers(Slot) ? 0x8000u : 0u); }
	TSet<int32> B1BSlots;
	bool Anim0xEC_B1B = false;
	int32 Anim69 = 0, AnimE8 = 0;
	bool Owns(int32 Slot) const { return Owned.Contains(Slot); }
	bool bRevengeRules = false;
	bool bRevengeComboFighter = false;
};

class PRJAKI_API FNMAIBrain
{
public:
	void Init(int32 InSlot, int32 Level, const FNMAIProfile& InProf, uint32 Seed);

	bool IsFree() const { return SelfSit == 1 || SelfSit == 0x2B; }
	/** Not No Mercy's: the opponent is stuck on a wall as Def Jam: Fight for NY leaves a thrown fighter, both on the floor. */
	bool OppOnWall() const { return Opp.bWallStuck && (Cat82 & 0x100) != 0; }
	int32 WallDifficulty() const;
	void RunPlan();
	/** The world queries NM's AI makes, set by the controller. */
	TFunction<bool(const FVector2D& V, float& OutDist, int32& OutFace)> RayFn;
	TFunction<bool()> NearObjectFn;
	FNMAIMatch Match;
	FNMAILadder Ladder;

	uint16 Held = 0, Press = 0;
	int8 StickX = 0, StickY = 0;
	/** The port's own: the slot the C-right press should take (a lost CPU going for the other lost man), -1 = NM's nearest. */
	int32 PreferTarget = -1;
	/** A target the AI writes itself; the controller makes it the wrestler's target at once. -1 = no write. */
	int32 TargetWrite = -1;

	int32 Plan = 0, PStep = 0, PCount = 0;
	int32 SelfSit = 0, OppSit = 0;
	uint16 Cat82 = 0;
	int32 Skill = 500;
	int32 Level = 2;
	FString PlanName() const;
	int32 GetScratch9C() const { return V9C; }
	int32 GetTargetSlot() const { return Opp.Pidx; }
	uint8 GetFlags80() const { return Flags80; }
	int32 GetSideIndex() const { return Q42; }
	int32 GetQuadrant() const { return Q40; }
	FString CageLine() const;
	FString BackstageLine() const;
	bool OnRaisedTop() const { return ((Self.Loc | Opp.Loc) & 0x3C0) != 0; }

	static FString SitName(int32 Sit);
	/** A func_800FCFA4 weighted row: {threshold (rand1000 <= thr), plan}. */
	struct FRow { int16 Thr; int16 Plan; };

	void UpdateByTrees(const FNMAIW All[NM::MaxBodies], int32 InSelf, TArray<FString>* Trace = nullptr);
	bool TreeFact(int32 Id, const FNMAIW& B, int32 BI, int32 A0, int32 A1, int32 A2) const;
	double TreeValue(int32 Id, const FNMAIW& B, int32 BI, int32 A0, int32 A1);
	void TreeAct(int32 Id, const FNMAIW& B, int32 BI, double A0, double A1, double A2);
	/** NM's plan setters by Mode: 0 S, 1 SKeep, 2 S2, 3 SArg. */
	void TreePlan(int32 P, int32 Mode, int32 Arg);
	int32 TreeRand1000() { return Rand1000(); }
	bool TreeChance(int32 P) { return Chance(P); }
	int32 TreeParam(int32 I) const { return Prof.Params[FMath::Clamp(I, 0, 0x3F)]; }
	const FNMAIW& TreeBody(int32 I) const { return I >= 0 ? W[Rec(I)] : Self; }
	void TreeRunPlan() { RunPlan(); }
	void TreePerceive() { PerceiveCore(); }
	bool Decision(const TCHAR* Name, std::initializer_list<double> Args = {});
	/** For the log: Revenge's last lock-up decision code and how many it made. */
	int32 RvLockChoice = 0, RvLockCount = 0;
	bool IsRevengeRules() const { return Prof.bRevengeRules; }

private:
	void P19Revenge();
	int32 RevengeStruggleChance() const;
	/**
	 * Revenge presses its lock-up decision once; our hold reads a press only once it is in the hold, so the decision is shown again
	 * until the hold has it.
	 */
	void RevengeLockPress();
	bool bRvLockPending = false, RvLockHeldNext = false;
	void SetInputs(const FNMAIW All[NM::MaxBodies], int32 InSelf);
	void PerceiveCore();
	TArray<FString>* ActiveTrace = nullptr;

	int32 Rand1000();
	bool Chance(int32 PerMille);
	uint32 Lcg();
	uint32 LcgState = 1, LcgInc = 1, PickState = 1;
	int16 Pool[32] = {};
	float Noise(float V, float K);

	void S(int32 P);
	void SKeep(int32 P) { if (Plan != P) S(P); }
	void S2(int32 P) { S(P); Flags80 = (Flags80 & ~3) | 2; }
	void SArg(int32 P, int32 Arg) { S(P); Arg86 = Arg; Flags80 &= ~3; }
	void Pick(const FRow* Rows);
	bool InHistory(int32 P, int32 N) const;

	static int32 Angle(const FVector2D& From, const FVector2D& To);
	static int32 Wrap(int32 A);
	static int32 Oct(int32 Ang) { return ((Ang + 0x1100) >> 9) & 7; }
	static int32 Side4(int32 Ang) { return ((Ang + 0x1200) >> 10) & 3; }
	static float RopeDist(int32 Side, const FVector2D& P);
	static int32 Quad(const FVector2D& P);
	static int32 SideOf(const FVector2D& P) { return Side4(Angle(FVector2D::ZeroVector, P)); }
	bool InFront(const FNMAIW& A, const FNMAIW& Bw) const;
	uint16 DirToOpp() const;
	int32 OctToOpp() const { return Oct(Angle(Self.Pelvis, Opp.Pelvis)); }
	uint32 P3h() const { return Prof.P3C >> 16; }
	bool OppDown() const { return OppSit == 0xF || OppSit == 0x10 || OppSit == 0x13; }
	bool OppTargetsMe() const { return Opp.OppIdx == Self.Pidx; }

	void TargetPress();
	bool LastTwo() const;
	bool ThirdDiver() const;
	void WhipOthers(int32 Out[2]) const;
	int32 Advantage(int32 K) const;

	bool RunInActive(bool bOthersOnly) const;
	bool SaveGate() const;
	int32 SaveReach(uint16 PLoc, int32 PQuad, int32 PSide) const;   // how the partner can be reached (0 not, 1, 2 both in the ring, 3 / 4 both on the floor)
	const FNMAIW& Partner() const { return W[Rec(Self.PartIdx)]; }
	const FNMAIW& PartnerOfOpp() const { return W[Rec(Opp.PartIdx)]; }
	const FNMAIW& OppOfPartner() const { return W[Rec(Partner().OppIdx)]; }

	bool TagCornerWalk() const;
	bool PartnerCovering() const;
	bool TagCornerDrag() const;
	bool TagCatch() const;

	bool CountLow(int32 N) const { return Self.bLegal && Match.bCountOn && Match.CountLeft < N; }
	bool SpringboardRoom(int32* OutSide, int32* OutFrames) const;
	bool BackUpRoom(int32* OutSide, int32* OutFrames) const;
	bool OppStyleIsAerial() const;
	void WallMash();
	bool WallShove();

	uint16 StrikePad(int32 Flags, int32 Type, int32* OutRange);
	int32 WhipFollowUp(bool bRebound);
	bool FinisherHold();
	bool RingOutThrow();
	int32 WhipRopeSide();
	int32 WhipCorner();
	void StickTaunt();
	float EscapeFactor() const;
	int32 GrappleDelay();
	int32 StrikeDelay();
	bool PinMoveAt() const;
	float Reach(int32 Index) const;
	void RunApproach(float Trig, bool bCond, uint16 Act, std::initializer_list<int32> Wait, bool bEvadeL);

	void P01(); void P02(); void P03(); void P04(); void P06(); void P07(); void P08(); void P09(); void P0A();
	void P0B(); void P0D(); void P0F(); void P10(); void P13(); void P14(); void P15(); void P16(); void P17();
	void P19(); void P1A(); void P1D(); void P1E(); void P1F(); void P20(); void P21(); void P23(); void P24();
	void P25(); void P26(); void P27(); void P28(); void P29(); void P2A(); void P2B(); void P2C(); void P2D();
	void P2E(); void P2F(); void P30(); void P31(); void P33(); void P35(); void P36(); void P37(); void P38();
	void P39(); void P3B(); void P3E(); void P3F(); void P41(); void P43(); void P45(); void P46(); void P49();
	void P4D(); void P52(); void P56(); void P57(); void P58(); void P59(); void P5A(); void P5B(); void P5C();
	void P5E(); void P5F(); void P64(); void P65(); void P66(); void P67(); void P68(); void P69(); void P6E();
	void P6F(); void P71(); void P72(); void P73(); void P74(); void P75(); void P77(); void P78(); void P90();
	void P44(); void P47(); void P48(); void P8F();
	void P3C(); void P3D(); void P76();
	void P91();

	FNMAIW Self, Opp;
	FNMAIW W[NM::MaxBodies];   // the records by slot (up to nine with Ring Capacity); Self and Opp are copies of two of them
	static int32 Rec(int32 Slot) { return FMath::Clamp(Slot, 0, NM::MaxBodies - 1); }
	FNMAIProfile Prof;
	int32 Slot = 0;
	uint8 Flags80 = 0;
	int32 Arg86 = 0;
	int32 OppState56 = 0;
	int32 T18 = 0;
	uint16 Sav10 = 0;
	void P85(); void P86(); void P87(); void P88(); void P8A(); void P8B();
	void LadderWalk(float DX, float DZ, float Thr);
	int32 LadderBlocked() const;
	static bool CageTopFace(const FNMAIW& W);
	static bool CageBottomFace(const FNMAIW& W);
	bool CageShakeOn() const;
	void P79(); void P7B(); void P7C(); void P7F(); void P82(); void P83(); void P84();
	int32 WayBackOctant();
	int32 LastWayOct = -1;
	int32 WayRolls = 0;
	int8 Sav14 = 0;
	int32 V9C = 0;
	float VA0 = 0.f;
	FVector2D VA4 = FVector2D::ZeroVector;
	int8 JointList[8] = {}; int32 JointCount = 0;
	float PDist = 0.f, TDist = 0.f;   // perceived / true distance
	int32 Ang64 = 0;
	float SelfHealthP = 0.f, SelfSpiritP = 0.f, OppHealthP = 0.f, OppSpiritP = 0.f, OppTimerP = 0.f;
	float HeightP = 0.f;
	float PostDist[4] = {};
	float BodyReach = 90.f;
	int32 Q40 = 0, Q42 = 0, Q52 = 0, Q54 = 0;
	int32 Q44 = 0;
	int32 Q5E = 0;
	int32 RunTimer = 0;
	int32 LastPlan = 0, SamePlan = 0;
	int16 History[10] = {};
	int16 OppStateHist[16] = {};
	uint8 FloorClock[3] = { 0, 0, 0 };   // floor timer {minutes, seconds, frames}
	int32 ApronTimer = 0;             // updates a legal man stands on the apron (> 150 -> plan 0)
	bool bFinisher = false;
	int32 PrevSelfState = -1;
	int32 WallMashTick = 0;
	int32 WallShoveBar = 0;           // Fight for NY: lock-up choices left in which the wall whip counts as recently used (the variety rule)
};
