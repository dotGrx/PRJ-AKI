// WrestleMania 2000's entrance data: paths, teams and stages.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Actor.h"
#include "Entrance/NMEntranceAsset.h"
#include "NMWm2kStage.generated.h"

class UAnimMontage;
class UNMWrestlerData;

/** A point of a WrestleMania 2000 entrance path. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMWm2kPathPoint
{
	GENERATED_BODY()

	/** Walk units; drawn at -X. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Path") int32 X = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Path") int32 Z = 0;
	/** The walk step this point waits on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Path", meta = (ClampMin = "0", ClampMax = "15")) int32 Code = 0;
	/** 400 under the floor; he rises from it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Path", DisplayName = "Under The Floor") bool bBelow = false;
	/** He poses here. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Path", DisplayName = "Pose Here") bool bPose = false;
	/** He turns to Facing here first. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Path", DisplayName = "Turn First") bool bTurnFirst = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Path") int32 Facing = 0;
};

USTRUCT(BlueprintType)
struct PRJAKI_API FNMWm2kPath
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Path") TArray<FNMWm2kPathPoint> Points;
};

/** What a WrestleMania 2000 stage light is. */
UENUM(BlueprintType)
enum class ENMWm2kLightKind : uint8
{
	Glow UMETA(ToolTip = "A purple glow 80 across, always lit."),
	LargeGlow UMETA(DisplayName = "Large Glow", ToolTip = "A purple glow 150 across, always lit."),
	FireLoop UMETA(DisplayName = "Fire Loop", ToolTip = "A fire 100 wide and 150 high, its 11 frames looping, always lit."),
	FlameColumn UMETA(DisplayName = "Flame Column", ToolTip = "A flame column 160 wide and 400 high when commanded: 27 frames, red flashes on the scene and four sparks."),
	Rocket UMETA(ToolTip = "A rocket streak 400 high, then a burst 600 across, when commanded. Its group delays it 4 updates a group."),
	FloorFlame UMETA(DisplayName = "Floor Flame", ToolTip = "A flame 300 wide on the floor that burns on (frames 8 to 19 looping) until finished: the rise's ring of fire. Its delay staggers it 2 updates a step."),
	SparkFountain UMETA(DisplayName = "Spark Fountain", ToolTip = "A fountain of sparks 160 wide and 400 high when commanded."),
	Flare UMETA(ToolTip = "A flare 200 across that shoots out and up for 9 updates, trailing sparks, when its group is commanded."),
	BarBurst UMETA(DisplayName = "Bar Burst", ToolTip = "A rocket, then a burst, again and again in a wave along its group, until the lights are told to idle."),
	Fireball UMETA(ToolTip = "A fireball 400 wide and 800 high when commanded."),
};

/** A WrestleMania 2000 stage light. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMWm2kLight
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Light") ENMWm2kLightKind Kind = ENMWm2kLightKind::FlameColumn;
	/** In the set's own units. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Light") FVector Place = FVector::ZeroVector;
	/** Dark until a light command starts it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Light", DisplayName = "Waits For A Command") bool bCommanded = true;
	/** Its group: which command starts it, and its delay. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Light", meta = (ClampMin = "0", ClampMax = "127")) int32 Group = 0;
	/** Not lit again by the relight command. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Light", DisplayName = "Not Relit") bool bNotRelit = false;
	/** Shoots toward -X. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Light", DisplayName = "Shoots Toward -X") bool bTowardMinusX = false;
	/** Falls instead of rising. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Light", DisplayName = "Falls") bool bFalls = false;
};

/** A set's particle emitter. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMWm2kEmitter
{
	GENERATED_BODY()

	/** Updates between puffs; 0: none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Emitter") int32 Period = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Emitter") int32 Radius = 200;
	/** Moves every puff across by this much. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Emitter", DisplayName = "Side Offset") int32 SideOffset = 0;
	/** The puffs' starting height. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Emitter") int32 Height = 96;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Emitter", DisplayName = "Depth Offset") int32 DepthOffset = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Emitter", DisplayName = "Alternate Sides") bool bAlternate = false;
};

/** Where a wrestler already out stands. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMWm2kStandSpot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Path") int32 X = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Path") int32 Z = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Path") int32 Facing = 0;
};

/** A pair who walk out together. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMWm2kTeamEntrance
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team") TSoftObjectPtr<UNMWrestlerData> First;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team") TSoftObjectPtr<UNMWrestlerData> Second;
	/** The first's theme this entrance needs. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "First's Theme") TSoftObjectPtr<class UNMMusicTrack> FirstTheme;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Second's Theme") TSoftObjectPtr<class UNMMusicTrack> SecondTheme;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "First's Titantron") int32 FirstTitantron = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Second's Titantron") int32 SecondTitantron = 0;
	/** Whose Titantron plays; 0 none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Titantron") int32 Tron = 0;
	/** The pair's tron length. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team") ENMWm2kTronLength TronLength = ENMWm2kTronLength::Short;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Stage Lighting") ENMWm2kLighting StageLighting = ENMWm2kLighting::Neutral;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Ring Lighting") ENMWm2kLighting RingLighting = ENMWm2kLighting::Neutral;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Stage Emitter") ENMWm2kStageEmitter StageEmitter = ENMWm2kStageEmitter::None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Stage Lights") ENMWm2kStageEvent StageEvent = ENMWm2kStageEvent::None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Theme Starts With The Tron") bool bThemeWithTron = false;
	/** The Titantron flickers on the stage walk. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Tron Pulses On The Stage") bool bTronPulse = false;
	/** Their stage walk path. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Stage Paths") FIntPoint StagePaths = FIntPoint(0, 1);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Ring Walk Paths") FIntPoint RingWalkPaths = FIntPoint(11, 11);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Ring Entry Paths") FIntPoint RingEntryPaths = FIntPoint(29, 29);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "First Runs") bool bFirstRuns = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Second Runs") bool bSecondRuns = false;
	/** The second stays at the apron. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Second Stays Outside") bool bSecondStaysOut = true;
	/** The camera plan on the walk to the ring. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Walk Camera Plan", meta = (ClampMin = "0", ClampMax = "15")) int32 WalkCameraPlan = 0;
	/** The camera plan in the ring. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Ring Camera Plan", meta = (ClampMin = "0", ClampMax = "15")) int32 RingCameraPlan = 0;
	/** They rise through the stage: the rising camera. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Team", DisplayName = "Rising Camera") bool bRisingCamera = false;
};

/** WrestleMania 2000's entrance walks (DA_WM_Walks). */
UCLASS(BlueprintType)
class PRJAKI_API UNMWm2kWalkData : public UDataAsset
{
	GENERATED_BODY()

public:
	/** The 48 paths: stage, to the ring, in it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks") TArray<FNMWm2kPath> Paths;
	/** The clips everyone shares. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Clips", DisplayName = "Climb To The Apron") TObjectPtr<UAnimMontage> ApronClimb;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Clips", DisplayName = "Through The Ropes") TObjectPtr<UAnimMontage> Ropes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Clips", DisplayName = "Step In") TObjectPtr<UAnimMontage> StepIn;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Clips", DisplayName = "Slide In") TObjectPtr<UAnimMontage> SlideIn;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Clips") TObjectPtr<UAnimMontage> Run;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Clips", DisplayName = "Stand") TObjectPtr<UAnimMontage> Stand;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Clips", DisplayName = "Walk") TObjectPtr<UAnimMontage> Walk;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks") TArray<FNMWm2kTeamEntrance> Teams;
	/** Where wrestlers already out stand, by spot. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks", DisplayName = "Stand Spots") TArray<FNMWm2kStandSpot> StandSpots;
	/** The ring's light rig. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Ring Rig", DisplayName = "Ring Lights") TArray<FNMWm2kLight> RingLights;
	/** The ring rig's emitter. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Ring Rig", DisplayName = "Ring Emitter") FNMWm2kEmitter RingEmitter;
	/** The sprite every light and puff uses. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Looks") TObjectPtr<class UNiagaraSystem> Sprite;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Looks", DisplayName = "Light Looks") TArray<TObjectPtr<class UMaterialInterface>> LightLooks;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Looks", DisplayName = "Puff Look") TObjectPtr<class UMaterialInterface> PuffLook;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Looks", DisplayName = "Titantron Backdrop Look") TObjectPtr<class UMaterialInterface> TronBackdropLook;
	/** The flame sound. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Sounds", DisplayName = "Flame Sound") TObjectPtr<class USoundBase> FlameSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Sounds", DisplayName = "Fountain Sound") TObjectPtr<class USoundBase> FountainSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Walks|Sounds", DisplayName = "Launch Sound") TObjectPtr<class USoundBase> LaunchSound;
};

/** A door of SummerSlam's gate. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMWm2kGateDoor
{
	GENERATED_BODY()

	/** The set mesh that is this door. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage", DisplayName = "Mesh Name") FName Mesh;
	/** Its hinge, in the set's own units. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage") FVector Hinge = FVector::ZeroVector;
	/** It opens the other way round. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage", DisplayName = "Opens The Other Way") bool bOtherWay = false;
};

/** An arena's WrestleMania 2000 stage. */
UCLASS(BlueprintType)
class PRJAKI_API UNMWm2kStageData : public UDataAsset
{
	GENERATED_BODY()

public:
	/** The set's place in the scene, as rows. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage|Set Place") FVector RowX = FVector(0.3f, 0.f, 0.f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage|Set Place") FVector RowY = FVector(0.f, 0.299954f, 0.005236f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage|Set Place") FVector RowZ = FVector(0.f, -0.005236f, 0.299954f);
	/** The Titantron screen's corners; none: no screen. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage", DisplayName = "Titantron Screen") TArray<FVector> Screen;
	/** The screen's sprite. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage", DisplayName = "Screen Sprite") TObjectPtr<class UNiagaraSystem> ScreenSprite;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage", DisplayName = "Screen Look") TObjectPtr<class UMaterialInterface> ScreenLook;
	/** Wrestlers can rise through the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage", DisplayName = "Floor Opens") bool bRisingFloor = false;
	/** SummerSlam's gate doors. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage", DisplayName = "Gate Doors") TArray<FNMWm2kGateDoor> Gate;
	/** The gate's full turn, degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage", DisplayName = "Gate Swing") float GateSwing = 135.f;
	/** The stage's lights. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage") TArray<FNMWm2kLight> Lights;
	/** The stage's emitter. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage") FNMWm2kEmitter Emitter;

	FVector SetToScene(const FVector& P) const { return RowX * P.X + RowY * P.Y + RowZ * P.Z; }
};

struct FNMRevengeQuad;

class PRJAKI_API FNMWm2kStageFx
{
public:
	void Load(const TArray<FNMWm2kLight>& InLights, const FNMWm2kEmitter& InEmitter, const class UNMWm2kWalkData* InLooks, const FVector& RowX,
		const FVector& RowY, const FVector& RowZ, const FQuat& InFrame, int32 Mode);
	void Unload() { Looks = nullptr; Lights.Reset(); Pool.Reset(); }
	bool IsLoaded() const { return Looks != nullptr; }
	void Command(int32 C);
	void SetMode(int32 M) { Mode = M; }
	int32 GetMode() const { return Mode; }
	bool IsIdle() const { return bIdle; }
	void Step(TArray<FNMRevengeQuad>& Out, int32 (&Scene)[3], int32& Sound);
	int32 LitCount() const;
	int32 PuffCount() const;

private:
	struct FPuff
	{
		int32 Age = -1, Vy = 0, Factor = 256, Step = 5, Life = 800, Size = 48, X = 0, Z = 0, C = 0, Heading = 0;
		float Phase = 0.f;
	};
	struct FLightState
	{
		FNMWm2kLight L;
		int32 State = -1;
	};
	void Spawn(const FPuff& P);
	void Emit(int32 Timer);
	void UpdatePool();
	void Flash(int32 (&Scene)[3], int32 R, int32 G, int32 B);
	void Spark(int32 X, int32 Y, int32 Z, bool bFlare, int32 Factor);
	void LightQuad(TArray<FNMRevengeQuad>& Out, int32 Index, int32 Effect, int32 SheetFrame, const FVector& At) const;
	const class UNMWm2kWalkData* Looks = nullptr;
	TArray<FLightState> Lights;
	TArray<FPuff> Pool;
	FNMWm2kEmitter Emitter;
	FVector Rx = FVector(0.3f, 0.f, 0.f), Ry = FVector(0.f, 0.3f, 0.f), Rz = FVector(0.f, 0.f, 0.3f);
	FQuat Frame = FQuat::Identity;
	int32 Mode = 0;
	int32 Timer = 0;
	int32 Counter = 0;
	float SetScale = 0.f;
	bool bIdle = false;
};

/** Where the stage stands in its map, with its data. */
UCLASS(BlueprintType)
class PRJAKI_API ANMWm2kStage : public AActor
{
	GENERATED_BODY()

public:
	ANMWm2kStage();
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WrestleMania 2000 Stage") TObjectPtr<UNMWm2kStageData> Stage;
};
