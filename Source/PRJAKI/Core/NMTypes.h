// Core types shared by the match engine. Docs/PRJAKI_Engine.md
// 1 No Mercy unit = 1 cm; NM (x, y up, z) maps to UE (X = x, Y = z, Z = y). The logic steps at No Mercy's 30 Hz.

#pragma once

#include "CoreMinimal.h"
#include "NMTypes.generated.h"

class USkeletalMeshComponent;
class ANMRingActor;

namespace NM
{
	constexpr float FrameRate = 30.f;
	constexpr float FrameTime = 1.f / FrameRate;

	/** Most wrestler records in a match: No Mercy's four, raised to nine for the Royal Rumble. */
	constexpr int32 MaxBodies = 9;
	/** No Mercy's own record count. */
	constexpr int32 NMBodies = 4;

	inline float AngleToDeg(int32 A) { return float(A) * (360.f / 4096.f); }
	inline int32 DegToAngle(float D) { return FMath::RoundToInt(D * (4096.f / 360.f)) & 0xFFF; }

	inline FVector ToUE(const FVector& Nm) { return FVector(Nm.X, Nm.Z, Nm.Y); }
	inline FVector FromUE(const FVector& Ue) { return FVector(Ue.X, Ue.Z, Ue.Y); }

	// No Mercy runs its logic in game space but draws mirrored in x; the port presents in drawn space (UE X = -x).

	/** True unless -NMGameSpaceRender: presentation in NM's drawn space. */
	PRJAKI_API bool DrawSpace();

	/** A ring's world frame; at the origin it is the identity. */
	struct FRingFrame
	{
		FVector Origin = FVector::ZeroVector;
		float YawDeg = 0.f;
		double C = 1.0, S = 0.0;
		bool bIdentity = true;

		static FRingFrame Make(const FVector& InOrigin, float InYawDeg)
		{
			FRingFrame F;
			F.Origin = InOrigin;
			F.YawDeg = FRotator::NormalizeAxis(InYawDeg);
			const double R = FMath::DegreesToRadians(double(F.YawDeg));
			F.C = FMath::Cos(R);
			F.S = FMath::Sin(R);
			// exact quarter turns stay exact (the mirror of the ring's sides must not pick up rounding noise)
			if (FMath::IsNearlyEqual(FMath::Abs(F.YawDeg), 90.f)) { F.C = 0.0; F.S = F.YawDeg > 0.f ? 1.0 : -1.0; }
			if (FMath::IsNearlyEqual(FMath::Abs(F.YawDeg), 180.f)) { F.C = -1.0; F.S = 0.0; }
			F.bIdentity = InOrigin.IsZero() && F.YawDeg == 0.f;
			return F;
		}
		FVector RotateDir(const FVector& L) const { return bIdentity ? L : FVector(C * L.X - S * L.Y, S * L.X + C * L.Y, L.Z); }
		FVector UnrotateDir(const FVector& W) const { return bIdentity ? W : FVector(C * W.X + S * W.Y, C * W.Y - S * W.X, W.Z); }
		FVector2D RotateDir(const FVector2D& L) const { return bIdentity ? L : FVector2D(C * L.X - S * L.Y, S * L.X + C * L.Y); }
		FVector2D UnrotateDir(const FVector2D& W) const { return bIdentity ? W : FVector2D(C * W.X + S * W.Y, C * W.Y - S * W.X); }
		FVector LocalToWorld(const FVector& L) const { return bIdentity ? L : RotateDir(L) + Origin; }
		FVector WorldToLocal(const FVector& W) const { return bIdentity ? W : UnrotateDir(W - Origin); }
		FVector2D LocalToWorld(const FVector2D& L) const { return bIdentity ? L : RotateDir(L) + FVector2D(Origin); }
		FVector2D WorldToLocal(const FVector2D& W) const { return bIdentity ? W : UnrotateDir(W - FVector2D(Origin)); }
		FQuat Quat() const { return bIdentity ? FQuat::Identity : FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(double(YawDeg))); }
		FTransform Transform() const { return FTransform(Quat(), Origin); }
	};

	/** The sizes the logic reads from the active ring's volumes; the defaults are No Mercy's. */
	struct FRingDims
	{
		float RopePlane = 230.f;
		float RopeBandLow = 90.f;
		float RopeBandHigh = 220.f;
		float RopeHeights[3] = { 140.f, 175.f, 210.f };
		float MatZ = 90.f;
		float SkirtPlane = 280.f;
		float FloorPost = 0.f;           // a floor-standing post's width (Def Jam's ring); 0 none
		float ApronInner = 235.f;
		float ApronOuter = 295.f;
		float ApronHalfAlong = 208.f;
		float ApronLine = 265.f;
		float ApronAlongMax = 178.f;
		FVector2D Posts[4] = { FVector2D(230.f, 230.f), FVector2D(230.f, -230.f), FVector2D(-230.f, -230.f), FVector2D(-230.f, 230.f) };
		float CornerStand = 73.54f;
		float FloorHalfX = 530.f;
		float FloorMinZ = -690.f;
		float FloorMaxZ = 530.f;
		float AisleHalfX = 140.f;
		float AisleMaxZ = 800.f;
	};

	// The active ring frame, set per wrestler / object by FRingScope.
	extern PRJAKI_API FRingFrame GRingFrame;
	extern PRJAKI_API const FRingDims* GRingDims;
	extern PRJAKI_API class ANMRingActor* GActiveRing;
	inline const FRingFrame& Frame() { return GRingFrame; }
	inline const FRingDims& Ring() { return *GRingDims; }
	inline class ANMRingActor* ActiveRing() { return GActiveRing; }

	// Backstage: while an area is active its frame stands in for the ring's.
	/** The venue being played. */
	extern PRJAKI_API int32 GVenue;
	extern PRJAKI_API bool GInArea;
	extern PRJAKI_API FRingFrame GAreaFrame;
	inline int32 Venue() { return GVenue; }
	inline bool InArea() { return GInArea; }
	extern PRJAKI_API int32 GMatchArena;
	/** No world collision (the first two updates of phase 1 after an area change). */
	extern PRJAKI_API bool GWorldCollisionOff;
	/** Enter an area (Venue >= 10) or go back to the ring. */
	PRJAKI_API void SetVenue(int32 Venue, const FRingFrame& Frame);
	PRJAKI_API FRingFrame FrameOf(const class ANMRingActor* Ring);

	PRJAKI_API void SetBaseRing(const class ANMRingActor* Ring);
	/** While alive, the logic / presentation works in this ring's frame (null = the origin, NM's numbers). */
	struct PRJAKI_API FRingScope
	{
		explicit FRingScope(const class ANMRingActor* Ring);
		~FRingScope();
	private:
		FRingFrame SavedFrame;
		const FRingDims* SavedDims;
		class ANMRingActor* SavedRing;
	};

	inline FVector Mirror(const FVector& G) { return DrawSpace() ? FVector(-G.X, G.Y, G.Z) : G; }
	inline FVector2D Mirror(const FVector2D& G) { return DrawSpace() ? FVector2D(-G.X, G.Y) : G; }

	inline FVector GameToDrawn(const FVector& G) { return GRingFrame.LocalToWorld(Mirror(G)); }
	inline FVector DrawnToGame(const FVector& D) { return Mirror(GRingFrame.WorldToLocal(D)); }
	inline FVector2D GameToDrawn(const FVector2D& G) { return GRingFrame.LocalToWorld(Mirror(G)); }
	inline FVector2D DrawnToGame(const FVector2D& D) { return Mirror(GRingFrame.WorldToLocal(D)); }

	/** A game facing (port yaw) -> the drawn actor yaw. */
	inline float GameToDrawnYaw(float Yaw) { const float L = DrawSpace() ? FRotator::NormalizeAxis(180.f - Yaw) : Yaw; return GRingFrame.bIdentity ? L : FRotator::NormalizeAxis(L + GRingFrame.YawDeg); }
	inline float DrawnToGameYaw(float Yaw) { const float L = GRingFrame.bIdentity ? Yaw : Yaw - GRingFrame.YawDeg; return DrawSpace() ? FRotator::NormalizeAxis(180.f - L) : L; }

	inline float GameToDrawnTurn(float Deg) { return DrawSpace() ? -Deg : Deg; }

	/** An anim-local offset -> game frame: the model's x is negated, as game space mirrors the drawn model. */
	inline FVector AnimLocalToGame(const FVector& L) { return DrawSpace() ? FVector(L.X, -L.Y, L.Z) : L; }

	/** A posed bone in game space; every logic read of a bone goes through this. */
	PRJAKI_API bool BoneGame(const USkeletalMeshComponent* Mesh, const TCHAR* Bone, FVector& Out);
	PRJAKI_API FVector BoneGame(const USkeletalMeshComponent* Mesh, const TCHAR* Bone);

	/** Screen stick -> game ground direction for a camera yaw; the screen sees drawn space. */
	inline FVector2D StickToGame(const FVector2D& Stick, float CameraYawDeg)
	{
		const float R = FMath::DegreesToRadians(CameraYawDeg);
		const FVector2D Fwd(FMath::Cos(R), FMath::Sin(R)), Right(-Fwd.Y, Fwd.X);
		return Mirror(FVector2D(Fwd * Stick.Y + Right * Stick.X));
	}
	inline FVector2D GameToStick(const FVector2D& World, float CameraYawDeg)
	{
		const float R = FMath::DegreesToRadians(CameraYawDeg);
		const FVector2D Fwd(FMath::Cos(R), FMath::Sin(R)), Right(-Fwd.Y, Fwd.X);
		const FVector2D D = Mirror(World);
		return FVector2D(FVector2D::DotProduct(D, Right), FVector2D::DotProduct(D, Fwd));
	}
}

/** The N64 pad as No Mercy reads it (button word bits). The Xbox mapping fills this. */
UENUM(meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class ENMButton : uint16
{
	None = 0 UMETA(Hidden),
	CRight = 0x0001,
	CLeft = 0x0002,
	CDown = 0x0004,
	CUp = 0x0008,
	R = 0x0010,
	L = 0x0020,
	Taunt = 0x0080,      // the right stick (a Def Jam Vendetta style flick)
	DRight = 0x0100,
	DLeft = 0x0200,
	DDown = 0x0400,
	DUp = 0x0800,
	Start = 0x1000,
	Z = 0x2000,
	B = 0x4000,
	A = 0x8000,
};
ENUM_CLASS_FLAGS(ENMButton);

/** One frame of pad input, sticks in screen space (-1..1, +Y up). */
USTRUCT(BlueprintType)
struct FNMPadFrame
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "NM") int32 Held = 0;
	UPROPERTY(BlueprintReadWrite, Category = "NM") int32 Pressed = 0;
	UPROPERTY(BlueprintReadWrite, Category = "NM") int32 Released = 0;
	UPROPERTY(BlueprintReadWrite, Category = "NM") FVector2D Stick = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "NM") FVector2D Analog = FVector2D::ZeroVector;

	bool IsHeld(ENMButton B) const { return (Held & int32(B)) != 0; }
	bool WasPressed(ENMButton B) const { return (Pressed & int32(B)) != 0; }
	bool WasReleased(ENMButton B) const { return (Released & int32(B)) != 0; }
};

/** Direction of a grapple / strike command, in screen axes as No Mercy reads them. */
UENUM(BlueprintType)
enum class ENMDir : uint8
{
	None,
	LeftRight,
	Up,
	Down,
	Any,      // data only: matches any held direction (back grapples, directional strikes)
};

UENUM(BlueprintType)
enum class ENMGrapple : uint8
{
	Weak,
	Strong,
	Back,
	BackStrong,
	StrikeWeak,    // B tap
	StrikeStrong,  // B held 8 frames
	StrikeCombo,   // A + B
	Running,
	Special,
	Escape,        // the victim's escape from a back grapple
	Ground,
	Dive,
	Taunt,
	StrikeCounter, // B tap at an opponent running at you
	Evade,         // R held while running
	RunGrapple,    // A held while running
	RunCatch,
	GroundGrapple,
	Corner,
	CornerStrike,
	Apron,
	ApronStrike,
	CrouchStrike,
};

UENUM(BlueprintType)
enum class ENMButtonSlot : uint8
{
	A,
	B,
};

UENUM(BlueprintType)
enum class ENMEndState : uint8
{
	Standing,       // both stand (e.g. a release or a strike that doesn't floor)
	Dazed,          // victim stands, stunned
	DownFaceUp,
	DownFaceDown,
};

/** High-level fighter state (the NM state machine is finer; this is what the port drives). */
UENUM(BlueprintType)
enum class ENMState : uint8
{
	Idle,
	Walk,
	Run,
	Strike,
	GrappleStart,    // NM 0x50 steps 0-2
	GrappleAttempt,  // NM 0x50 steps 3-4
	Lockup,          // NM 0x51 steps 0-1
	GrappleHold,     // NM 0x51 step 2
	GrappleDecode,   // NM 0x51 steps 3-6
	GrappleBreak,    // NM 0x51 step 7
	ChangePosition,  // NM 0x51 steps 10-11
	Grappled,        // NM 0x52
	Recover,         // NM 0x30
	MoveAttacker,
	MoveVictim,
	HitReact,
	Dazed,           // NM 0x33
	Down,
	GetUp,
	Block,
	Ropes,           // NM 4
	HoldAttacker,    // NM 0x48 / 0x4A
	HoldVictim,      // NM 0x49 / 0x4B
	Turnbuckle,      // NM 0x0A
	Dive,            // NM 0x79 / 0x7B
	Taunt,           // NM 0x1B
	Whip,            // NM 0x0B
	Whipped,         // NM 0x0C
	CornerDazed,     // NM 0x18
	GroundGrapple,   // NM 0x46
	CatchAttempt,    // NM 0x50 step 3, catch slot
	LegCaught,       // NM 0x6A
	RopeStagger,     // NM 0x17
	OverTop,         // NM 0x70
	RingTransit,     // NM 0x6E / 0x6F
	Apron,           // NM 0x32 on the apron
	TreeOfWoe,       // NM 0x34
	ObjectAction,    // NM 0x8A..0x90
	FloorPair,       // NM 0x86 / 0x87, 0x0D..0x10
	WallCrash,       // NM 0x15 / 0x16
	RunEntry,        // NM 0x9A / 0x9B, 0x9E
	Evade,           // NM 0x1D
	RunUnder,        // NM 0x1E
	CounterStance,   // NM 0x6B
	Bump,            // NM 0x05
	PickUp,          // NM 0x38
	PickedUp,        // NM 0x39
	Hunched,         // NM 0x32
	CornerPull,      // NM 0x3A / 0x40
	CornerPulled,    // NM 0x3B / 0x41
	PinApproach,     // NM 0x42
	PinCovered,      // NM 0x43
	/** Ground mechanics: being worked on while down. */
	GroundVictim,    // NM 0x47
	RollOver,        // NM 0x36
	RolledOver,      // NM 0x37
	HunchTurn,       // NM 0x97
	HunchTurned,     // NM 0x98
	/** Knocked out cold. */
	KnockedOut,      // NM 0x2E
	Bleeding,        // NM 0x2F
	PostRam,         // NM 0x11 / 0x13
	PostRammed,      // NM 0x12 / 0x14
	/** Back-hold moves: dragging an opponent from behind. */
	BackDrag,        // NM 0x7F
	BackDragged,     // NM 0x80
	BackCarry,       // NM 0x81
	BackCarried,     // NM 0x82
	/** VPW2's shoot fighting, which No Mercy left out: going for a takedown. */
	ShootTakedown,        // VPW2 0x5C
	ShootTakedownVictim,  // VPW2 0x5D
	MountApproach,        // VPW2 0x5E
	MountApproached,      // VPW2 0x5F
	Mount,                // VPW2 0x60
	Mounted,              // VPW2 0x61
	ComboAttacker,        // VPW2 0x5A
	ComboVictim,          // VPW2 0x5B
	/** Ladder match: using the ladder. */
	Ladder,               // NM 0xAA..0xBD (LadderState)
	/** Acting as the guest referee. */
	GuestRef,             // NM 0xA6..0xA9 (RefState)
	/** The stomp that breaks up a cover or a hold, and knocks a kneeling guest referee off his count. */
	Stomp,                // NM 0x29 / 0x2A
	/** Royal Rumble: entering the match. */
	Entry,                // NM 0xA3 (EntryStep)
	LeaveRing,            // NM 0xA4
	LostRoll,             // NM 0x99
	LostWalk,             // NM 0x96
	/** Leading a double-team move, which involves three wrestlers. */
	DoubleTeamLead,       // NM 0x83
	DoubleTeamJoin,       // NM 0x84
	DoubleTeamVictim,     // NM 0x85
	/** Tag team match: walking back to the corner. */
	TagWalkBack,          // NM 0x92
	TagIn,                // NM 0x93
	TagOut,               // NM 0x94
	TagReach,             // NM 0x95
	/** Steel cage match: climbing the cage. */
	Cage,                 // NM 0x6E, 0x6F, 0xC2..0xCF (CageState)
	/** Moving between the backstage areas. */
	Backstage,            // NM 0xD0 / 0xD1, 0xBE, 0xC1 (AreaState)
};

/** Where a wrestler stands (1 ring, 2 apron, 4 floor). */
UENUM(BlueprintType)
enum class ENMLocation : uint8
{
	Ring,
	Apron,
	Floor,
	Table,           // 0x40: on top of the announce table
	Cage,            // 0x400: on a cage wall
};
