// An entrance as an asset.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "NMEntranceAsset.generated.h"

class ULevelSequence;
class UAnimMontage;
class UAnimSequenceBase;

/** How an arena stages entrances. */
UENUM(BlueprintType)
enum class ENMEntranceStyle : uint8
{
	/** Orbit, tron, stage walk. */
	NoMercy,
	/** VPW2's hall entrance. */
	VPW2,
	/** Def Jam Vendetta's pre-fight intro. */
	DefJam,
	/** Revenge's lead-in and walk. */
	Revenge,
	/** WrestleMania 2000's entrance. */
	WM2000 UMETA(DisplayName = "WrestleMania 2000")
};

inline const TCHAR* NMEntranceStyleFolder(ENMEntranceStyle Style)
{
	switch (Style)
	{
	case ENMEntranceStyle::NoMercy: return TEXT("Raw");
	case ENMEntranceStyle::VPW2: return TEXT("Hall");
	case ENMEntranceStyle::DefJam: return TEXT("DefJam");
	case ENMEntranceStyle::Revenge: return TEXT("Revenge");
	case ENMEntranceStyle::WM2000: return TEXT("WM2000");
	}
	return TEXT("Raw");
}

/** WM2000's scene colours. */
UENUM(BlueprintType)
enum class ENMWm2kLighting : uint8
{
	Neutral UMETA(ToolTip = "Plain white light."),
	BluePulse UMETA(DisplayName = "Blue With White Pulses", ToolTip = "Blue, with a white pulse every 32 updates."),
	ColourCycle UMETA(DisplayName = "Colour Cycle", ToolTip = "Red, yellow, magenta, green and blue in turn, 15 updates each, easing between."),
	TealPulse UMETA(DisplayName = "Teal With Pulses", ToolTip = "Teal, with a bright pulse every 32 updates."),
	Flicker UMETA(ToolTip = "White and pink in turn, 32 updates each, switching at once."),
	Green,
	BlackThenRed UMETA(DisplayName = "Black, Then Red", ToolTip = "Black, turning red from update 48."),
	Purple,
	RedPulse UMETA(DisplayName = "Red With Pulses", ToolTip = "Red, with a bright pulse every 32 updates."),
	InstantColourCycle UMETA(DisplayName = "Colour Cycle, Hard Cuts", ToolTip = "The colour cycle's five colours, 90 updates each, switching at once."),
	YellowGreenFlicker UMETA(DisplayName = "Yellow And Green Flicker", ToolTip = "Yellow and green in turn, 32 updates each, switching at once."),
	Red,
};

/** WM2000's Titantron length. */
UENUM(BlueprintType)
enum class ENMWm2kTronLength : uint8
{
	Short UMETA(DisplayName = "3 Seconds", ToolTip = "90 updates."),
	Medium UMETA(DisplayName = "6.3 Seconds", ToolTip = "189 updates."),
	Long UMETA(DisplayName = "12 Seconds", ToolTip = "360 updates."),
};

/** WM2000's stage smoke and fire. */
UENUM(BlueprintType)
enum class ENMWm2kStageEmitter : uint8
{
	None,
	Mist UMETA(DisplayName = "Thrown Puffs", ToolTip = "A puff every 15 updates on the near half of a ring about the stage's middle, thrown up and drifting out (the emitter's mode 1)."),
	RingOfFire UMETA(DisplayName = "Floor Mist", ToolTip = "A puff every 5 updates on a line across the stage front, drifting toward the cameras along the floor (the emitter's mode 2)."),
};

/** WM2000's stage walk lights. */
UENUM(BlueprintType)
enum class ENMWm2kStageEvent : uint8
{
	None,
	LightsAt40 UMETA(DisplayName = "Stage Lights At Update 40", ToolTip = "The stage's first light group comes on 40 updates into the walk."),
	LightsEvery45 UMETA(DisplayName = "Second Lights Every 45 Updates", ToolTip = "The stage's second light group fires every 45 updates."),
	Rise UMETA(DisplayName = "Rise Lights", ToolTip = "With a rising entrance: the fire lights at update 16, then their burst as he reaches the floor."),
};

/** WM2000's ring light show. */
UENUM(BlueprintType)
enum class ENMWm2kRingShow : uint8
{
	None,
	Flashes UMETA(ToolTip = "Random white flashes while he poses on the turnbuckles."),
	Sparks UMETA(ToolTip = "The stage emitter at the apron, then the lights dimmed."),
	Volley UMETA(ToolTip = "The ring rig's light groups 0, 1, 2 and 0 at updates 63, 82, 101 and 123 of his pose."),
	LatePyro UMETA(DisplayName = "Late Pyro", ToolTip = "The ring rig's first lights at update 230 of his pose."),
	Burst UMETA(ToolTip = "The ring bars at update 208 of his pose; lights out before it."),
};

/** What a part is. */
UENUM(BlueprintType)
enum class ENMEntrancePartKind : uint8
{
	/** Nobody on show, around the ring. */
	Intro,
	/** His own tron, full screen. */
	Tron,
	/** At the map's NMEntranceLocker. */
	Backstage,
	/** On the stage set, or his corner. */
	Stage,
	Ramp,
	Apron,
	/** Both wrestlers, around the ring. */
	Ring,
	/** The announcer calls him. */
	Call,
	/** The last shot before the bell. */
	End,
	/** After the match: the victory scene. */
	Victory,
	/** No Mercy's pre-match title card. */
	TitleCard,
	/** No Mercy's stage pose. */
	Pose
};

/** How a stage glow pulses. */
UENUM(BlueprintType)
enum class ENMStageGlowPulse : uint8
{
	/** A full turn in 128 updates. */
	Spin,
	/** Swells and shrinks by a quarter over 32 updates. */
	Breathe,
	/** Bright for 2 updates in every 64, dim otherwise. */
	Flash
};

/** A camera-facing stage card. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStageGlow
{
	GENERATED_BODY()

	/** NM units from NMEntranceOrigin. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance") FVector Position = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance") float HalfSize = 75.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance") ENMStageGlowPulse Pulse = ENMStageGlowPulse::Spin;
};

USTRUCT(BlueprintType)
struct PRJAKI_API FNMEntrancePart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance") ENMEntrancePartKind Kind = ENMEntrancePartKind::Stage;

	/** What plays; one at random. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance") TArray<TObjectPtr<ULevelSequence>> Sequences;

	/** Once per wrestler (After only). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance") bool bEachWrestler = false;

	/** His anim's sounds play. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance") bool bAnimSounds = false;

	/** Only the entrant is on show. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance", DisplayName = "Only The Entrant") bool bOnlyEntrant = false;

	/** Nothing skips this part. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance", DisplayName = "Can't Skip") bool bNoSkip = false;

	/** A, B or Start jump to Skip To. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance", meta = (EditCondition = "!bNoSkip")) int32 SkipFrom = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance", meta = (EditCondition = "!bNoSkip")) int32 SkipTo = 0;

	/** Start skips the rest. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance", DisplayName = "Start Ends Entrances") bool bStartEndsEntrances = false;
};

/** Revenge's stage pyro at his pose. */
UENUM(BlueprintType)
enum class ENMRevengePyro : uint8
{
	Random UMETA(ToolTip = "Picked each time: flame columns 10%, rocket 5%, looping rocket 10%, fireball 5%, looping fireball 10%, mixed 10%, rocket then flames 10%, nothing 40% (most wrestlers)."),
	FlameColumns UMETA(DisplayName = "Flame Columns", ToolTip = "Four stacked flames on every pyro emitter, looping."),
	FlameBursts UMETA(DisplayName = "Flame Bursts", ToolTip = "Three flame bursts on a 22-update loop."),
	Rocket UMETA(ToolTip = "A rocket column with smoke, then four bursts with a white flash, once."),
	RocketLoop UMETA(DisplayName = "Rocket Loop", ToolTip = "The rocket every 48 updates."),
	Fireball UMETA(ToolTip = "A red and yellow fireball, once."),
	FireballLoop UMETA(DisplayName = "Fireball Loop", ToolTip = "The fireball every 28 updates."),
	Mixed UMETA(ToolTip = "Each emitter its own: fireball loops, rocket loops and flame loops by its kind."),
	RocketThenFlames UMETA(DisplayName = "Rocket Then Flames", ToolTip = "The rocket, then the flame bursts for good."),
	None UMETA(ToolTip = "Nothing fires."),
};

/** Where his walk ends. */
UENUM(BlueprintType)
enum class ENMRevengeRingEnd : uint8
{
	Middle UMETA(ToolTip = "The middle of the ring, facing the hard camera."),
	CornerFacingOut UMETA(DisplayName = "Corner, Facing Out", ToolTip = "His corner, facing the post (word 0x200)."),
	CornerFacingIn UMETA(DisplayName = "Corner, Facing In", ToolTip = "His corner, facing the ring (word 0x400)."),
};

/** One entrance. */
UCLASS(BlueprintType)
class PRJAKI_API UNMEntranceAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance") ENMEntranceStyle Style = ENMEntranceStyle::NoMercy;

	/** Played in order. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance") TArray<FNMEntrancePart> Parts;

	/** His pose when called. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance") TObjectPtr<ULevelSequence> Pose;

	/** Stage style; -1: his costume's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance", meta = (DisplayName = "Stage Style")) int32 StageStyle = 0;

	/** Wears his Entrance Mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Entrance") bool bWearEntranceGear = false;

	/** Stage pose; empty: his game's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", DisplayName = "Stage Pose") TObjectPtr<UAnimMontage> StagePose;
	/** Corner pose; empty: his taunt. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", DisplayName = "Ring Pose") TObjectPtr<UAnimMontage> RingPose;
	/** What the stage fires at his pose. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge") ENMRevengePyro Pyro = ENMRevengePyro::Random;
	/** The pose frame the pyro fires at. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", DisplayName = "Pyro Frame") int32 PyroFrame = 10;
	/** Walk clips swapped for his. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", DisplayName = "Anim Swaps") TMap<TObjectPtr<UAnimSequenceBase>, TObjectPtr<UAnimMontage>> AnimSwaps;
	/** He runs to the ring. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", DisplayName = "Runs To The Ring") bool bRuns = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", DisplayName = "Ring End") ENMRevengeRingEnd RingEnd = ENMRevengeRingEnd::Middle;

	/** Walk speed, units an update. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Walk Speed", meta = (ClampMin = "1", ClampMax = "12")) int32 WmWalkSpeed = 4;
	/** He runs to the ring. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Runs To The Ring") bool bWmRuns = false;
	/** He poses on the stage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Poses On The Stage") bool bWmPosesOnStage = false;
	/** His walk to the ring. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Ring Walk Path", meta = (ClampMin = "0", ClampMax = "47")) int32 WmRingWalkPath = 11;
	/** His ring entry path. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Ring Entry Path", meta = (ClampMin = "0", ClampMax = "47")) int32 WmRingEntryPath = 29;
	/** Ring camera plan (0 to 15). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Ring Camera Plan", meta = (ClampMin = "0", ClampMax = "15")) int32 WmRingCameraPlan = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Ring Light Show") ENMWm2kRingShow WmRingShow = ENMWm2kRingShow::None;
	/** His tron's length on the stage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Tron Length") ENMWm2kTronLength WmTronLength = ENMWm2kTronLength::Short;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Stage Lighting") ENMWm2kLighting WmStageLighting = ENMWm2kLighting::Neutral;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Ring Lighting") ENMWm2kLighting WmRingLighting = ENMWm2kLighting::Neutral;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Stage Emitter") ENMWm2kStageEmitter WmStageEmitter = ENMWm2kStageEmitter::None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Stage Lights") ENMWm2kStageEvent WmStageEvent = ENMWm2kStageEvent::None;
	/** Theme starts with the tron. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Theme Starts With The Tron") bool bWmThemeWithTron = false;
	/** Tron pulses on the walk. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Tron Pulses On The Stage") bool bWmTronPulse = false;
	/** He rises through the stage floor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000", DisplayName = "Rises Through The Stage") bool bWmRises = false;
	/** His walker's stand clip. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000|Clips", DisplayName = "Stand") TObjectPtr<UAnimMontage> WmStand;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000|Clips", DisplayName = "Walk") TObjectPtr<UAnimMontage> WmWalk;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000|Clips", DisplayName = "Stage Pose") TObjectPtr<UAnimMontage> WmStagePose;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000|Clips", DisplayName = "After The Stage Pose") TObjectPtr<UAnimMontage> WmStagePoseAfter;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000|Clips", DisplayName = "Ring Pose") TObjectPtr<UAnimMontage> WmRingPose;
	/** After his corner pose; empty: none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000|Clips", DisplayName = "Ring Pose, Second Part", meta = (ToolTip = "Played after his ring pose at each corner, only for a wrestler whose ring pose has a second part in WrestleMania 2000 (HBK, Val Venis). Empty: none.")) TObjectPtr<UAnimMontage> WmRingPose2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000|Clips", DisplayName = "After The Ring Pose") TObjectPtr<UAnimMontage> WmRingPoseAfter;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000|Clips", DisplayName = "Turnbuckle Climb") TObjectPtr<UAnimMontage> WmClimb;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000|Clips", DisplayName = "After The Climb") TObjectPtr<UAnimMontage> WmClimbAfter;
};
