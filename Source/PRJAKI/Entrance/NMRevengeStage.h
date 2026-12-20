// WCW/nWo Revenge's entrance stage: set, lights, pyro, smoke and flash.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Actor.h"
#include "NMRevengeStage.generated.h"

class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class USoundBase;
class UTexture2D;

/** What a light of the stage is. */
UENUM(BlueprintType)
enum class ENMRevengeStageEffect : uint8
{
	AnimatedFlare UMETA(DisplayName = "Animated Flare", ToolTip = "An 80 x 80 flare, six frames, one an update."),
	Flare1 UMETA(DisplayName = "Flare 1", ToolTip = "A 150 x 150 flare."),
	Flare2 UMETA(DisplayName = "Flare 2", ToolTip = "A 150 x 150 flare."),
	Flare3 UMETA(DisplayName = "Flare 3", ToolTip = "A 150 x 150 flare."),
	Flare4 UMETA(DisplayName = "Flare 4", ToolTip = "A 150 x 150 flare."),
	Searchlight UMETA(DisplayName = "Searchlight Beam", ToolTip = "A beam 1000 wide and 1500 long from the light."),
	FireballPyro UMETA(DisplayName = "Pyro: Fireball", ToolTip = "Fires the wrestler's style; a fireball emitter where the mixed style is used."),
	RocketPyro UMETA(DisplayName = "Pyro: Rocket", ToolTip = "Fires the wrestler's style; a looping rocket where the mixed style is used."),
	FlamePyro UMETA(DisplayName = "Pyro: Flame", ToolTip = "Fires the wrestler's style; a flame loop where the mixed style is used."),
	ColumnPyro UMETA(DisplayName = "Pyro: Column", ToolTip = "Fires the wrestler's style; a looping rocket where the mixed style is used."),
	VideoScreen UMETA(DisplayName = "Video Screen", ToolTip = "A screen of the stage (drawn by the set itself)."),
};

/** How a light moves. */
UENUM(BlueprintType)
enum class ENMRevengeLightMotion : uint8
{
	Steady UMETA(ToolTip = "Full size, no turn."),
	Pulse UMETA(ToolTip = "Grows and shrinks by a quarter, 32 updates a cycle."),
	Blink UMETA(ToolTip = "Half size, flashing to 1.5 for two updates twice every 64 updates; Setting moves the phase."),
	SlowBlink UMETA(DisplayName = "Slow Blink", ToolTip = "Half size, flashing to 1.5 for two updates every 64 updates; Setting moves the phase."),
	Spin UMETA(ToolTip = "A turn every 128 updates, its size 0.5 to 1.5 with the turn. Setting 128 or more turns the other way."),
	Sweep UMETA(ToolTip = "Swings back and forth; Setting's low four bits set the period and the reach, 128 or more swings the other way."),
	Chase UMETA(ToolTip = "Lit in turn with its neighbours: Setting is its place in the chase (16 and up: a 64-update chase, else 128)."),
	Dim UMETA(ToolTip = "Half size."),
	Swing UMETA(ToolTip = "Swings 10 degrees about a resting angle: Setting's low four bits x 45 degrees, its high four bits the phase."),
};

USTRUCT(BlueprintType)
struct PRJAKI_API FNMRevengeLightMove
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage") ENMRevengeLightMotion Motion = ENMRevengeLightMotion::Steady;
	/** The motion's setting (0 to 255). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage", meta = (ClampMin = "0", ClampMax = "255")) int32 Setting = 0;
};

/** One light of the stage. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMRevengeStageLight
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage") ENMRevengeStageEffect Effect = ENMRevengeStageEffect::Flare1;
	/** In the stage set's own units. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage") FVector Place = FVector::ZeroVector;
	/** Its own motion, when the scripts don't move it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage", DisplayName = "Own Motion") FNMRevengeLightMove OwnMove;
	/** Its motion under each of the five light scripts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage", DisplayName = "Script Motions") TArray<FNMRevengeLightMove> ScriptMoves;
	/** Pyro: updates after the style fires. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage", DisplayName = "Pyro Delay") int32 PyroDelay = 0;
};

/** The stage's drifting smoke. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMRevengeStageSmoke
{
	GENERATED_BODY()

	/** Updates between puffs; 0: no smoke. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage") int32 Period = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage") float Radius = 0.f;
	/** Each other puff's side offset. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage", DisplayName = "Side Swing") float SideSwing = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage", DisplayName = "Depth Offset") float DepthOffset = 0.f;
};

/** How the video screens pick a still or the live picture. */
UENUM(BlueprintType)
enum class ENMRevengeScreenProgram : uint8
{
	None UMETA(ToolTip = "No screens."),
	Strips UMETA(ToolTip = "Souled Out's: panel i shows its still while (c - i) & 256 is 0, else its strip of the live picture."),
	Quarters UMETA(ToolTip = "Bash at the Beach's: panel i by (c - 16 i) & 384: 0 its still of set 0, 256 its still of set 1, else its quarter of the live picture."),
	Whole UMETA(ToolTip = "Halloween Havoc's: a screen with delay d shows its still while (c + 64 d) & 256 is 0, else the whole live picture."),
	Quadrant UMETA(ToolTip = "Starrcade's: as Whole, but the live picture's quarter d."),
};

/** One panel of a video screen. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMRevengeScreenPanel
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage") TArray<FVector> Corners;
	/** Its stills, by set. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage") TArray<TObjectPtr<UTexture2D>> Stills;
	/** The live picture's corners on this panel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage", DisplayName = "Live Corners") TArray<FVector> LiveCorners;
	/** The part of the live picture it shows, 0..1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage", DisplayName = "Live Part") FVector4 LiveRect = FVector4(0.f, 0.f, 1.f, 1.f);
};

USTRUCT(BlueprintType)
struct PRJAKI_API FNMRevengeScreen
{
	GENERATED_BODY()

	/** Updates before this screen starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage") int32 Delay = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage") TArray<FNMRevengeScreenPanel> Panels;
};

/** An arena's Revenge entrance stage. */
UCLASS(BlueprintType)
class PRJAKI_API UNMRevengeStageData : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Which of Revenge's four stage walks is used. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage", DisplayName = "Walk Layout", meta = (ClampMin = "0", ClampMax = "3")) int32 WalkLayout = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage") TArray<FNMRevengeStageLight> Lights;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage") FNMRevengeStageSmoke Smoke;

	/** The set's place in the scene, as rows. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Set Place") FVector RowX = FVector(0.299817f, 0.000183f, -0.010468f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Set Place") FVector RowY = FVector(0.f, 0.299954f, 0.005236f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Set Place") FVector RowZ = FVector(0.01047f, -0.005233f, 0.299772f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Set Place") FVector Offset = FVector(16.2f, 11.503659f, -57.407977f);

	/** The sprite every light, pyro quad and puff uses. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Looks") TObjectPtr<UNiagaraSystem> Sprite;
	/** The flares: animated, 1, 2, 3, 4, then the searchlight beam. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Looks", DisplayName = "Light Looks") TArray<TObjectPtr<UMaterialInterface>> LightLooks;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Looks", DisplayName = "Flame Look") TObjectPtr<UMaterialInterface> FlameLook;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Looks", DisplayName = "Fireball Look") TObjectPtr<UMaterialInterface> FireballLook;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Looks", DisplayName = "Burst Look") TObjectPtr<UMaterialInterface> BurstLook;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Looks", DisplayName = "Column Look") TObjectPtr<UMaterialInterface> ColumnLook;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Looks", DisplayName = "Smoke Look") TObjectPtr<UMaterialInterface> SmokeLook;
	/** The pyro's burst sound. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Sounds", DisplayName = "Burst Sound") TObjectPtr<USoundBase> BurstSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Sounds", DisplayName = "Flame Sound") TObjectPtr<USoundBase> FlameSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Sounds", DisplayName = "Launch Sound") TObjectPtr<USoundBase> LaunchSound;

	/** How its video screens show. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Screens", DisplayName = "Screen Program") ENMRevengeScreenProgram ScreenProgram = ENMRevengeScreenProgram::None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Screens") TArray<FNMRevengeScreen> Screens;
	/** The screens' material. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage|Screens", DisplayName = "Screen Look") TObjectPtr<UMaterialInterface> ScreenLook;

	FVector SetToScene(const FVector& P) const { return RowX * P.X + RowY * P.Y + RowZ * P.Z + Offset; }
};

/** Where the stage stands in its map, with its data. */
UCLASS(BlueprintType)
class PRJAKI_API ANMRevengeStage : public AActor
{
	GENERATED_BODY()

public:
	ANMRevengeStage();
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Stage") TObjectPtr<UNMRevengeStageData> Stage;
};

/** A point of one of Revenge's entrance paths. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMRevengePathPoint
{
	GENERATED_BODY()

	/** Walk units; drawn at -X. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Path") int32 X = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Path") int32 Z = 0;
	/** Facing, 4096 a turn, 0 toward +Z. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Path") int32 Facing = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Path", DisplayName = "Turn First") bool bTurnFirst = false;
	/** The walk step this point waits on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Path", meta = (ClampMin = "0", ClampMax = "15")) int32 Code = 0;
};

USTRUCT(BlueprintType)
struct PRJAKI_API FNMRevengePath
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Path") TArray<FNMRevengePathPoint> Points;
};

/** Where a wrestler already out stands while the next one walks. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMRevengeStandSpot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Path") int32 X = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Path") int32 Z = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Path") int32 Facing = 0;
};

/** Revenge's entrance walks (DA_RV_Walks). */
UCLASS(BlueprintType)
class PRJAKI_API UNMRevengeWalkData : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Stage walks, four per layout. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Walks", DisplayName = "Stage Paths") TArray<FNMRevengePath> StagePaths;
	/** Walks to the ring (0..11) and in it (12..31). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Walks", DisplayName = "Ring Paths") TArray<FNMRevengePath> RingPaths;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Walks", DisplayName = "Stand Spots") TArray<FNMRevengeStandSpot> StandSpots;
	/** A walk clip everyone shares. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Walks|Clips") TObjectPtr<class UAnimMontage> Walk;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Walks|Clips") TObjectPtr<class UAnimMontage> Stand;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Walks|Clips") TObjectPtr<class UAnimMontage> Run;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Walks|Clips", DisplayName = "Climb To The Apron") TObjectPtr<class UAnimMontage> Climb;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Walks|Clips", DisplayName = "Slide In") TObjectPtr<class UAnimMontage> SlideIn;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge Walks|Clips", DisplayName = "Through The Ropes") TObjectPtr<class UAnimMontage> Ropes;
};

struct FNMRevengeQuad
{
	UMaterialInterface* Look = nullptr;
	FVector Centre = FVector::ZeroVector;
	FVector2D Size = FVector2D::ZeroVector;
	float Roll = 0.f;
	float Frame = 0.f;
	FLinearColor Env = FLinearColor::White;
	FLinearColor Prim = FLinearColor::White;
	float Alpha = 1.f;
	/** Same key from update to update: the presenter blends between them; -1 never. */
	int32 Key = -1;
	FVector Normal = FVector::ZeroVector;
	FVector Up = FVector::ZeroVector;
	bool bFaceCamera = false;
};

class PRJAKI_API FNMRevengeStageFx
{
public:
	void Load(const UNMRevengeStageData* InData);
	void StartPart(int32 Script);
	void Fire(int32 Style);
	int32 GetStyle() const { return Style; }
	void Step(TArray<FNMRevengeQuad>& Out, int32& Sound);
	FLinearColor Overlay() const { return OverlayColour; }
	int32 WalkerAmbient() const { return Ambient; }
	bool IsLoaded() const { return Data != nullptr; }
	const UNMRevengeStageData* GetData() const { return Data; }

private:
	struct FPuff
	{
		int32 T = -1, Dt = 5, Vy = 0, Size = 256, Life = 800, Drift = 0, X = 0, Z = 0, Y12 = 0, Yaw = 0;
		float Phase = 0.5f;
	};
	void Spawn(const FPuff& P);
	void StepPool(bool bDraw, TArray<FNMRevengeQuad>* Out);
	void Routine(int32 Light, int32 N, TArray<FNMRevengeQuad>& Out, int32& Sound);
	void Flash(int32 R, int32 G, int32 B);
	const UNMRevengeStageData* Data = nullptr;
	TArray<int32> Counter, ColourIndex;
	TArray<FIntVector> Rgb;
	TArray<FPuff> Pool;
	int32 Frame = 0;
	int32 Spin = 0;
	int32 Script = 0, Style = 0;
	int32 Fl[4] = { 0, 0, 0, 0 };
	int32 Ambient = 128;
	FLinearColor OverlayColour = FLinearColor::Transparent;
};

namespace NMRevengeSprites
{
	/** Ticks last, so what its owner sets in a frame draws in that frame. */
	PRJAKI_API UNiagaraComponent* Make(UObject* Outer, UNiagaraSystem* Sys, UMaterialInterface* Look);
	/** A component keeps its look for life. Prev / Blend blend a key's quad between two updates. */
	PRJAKI_API void Present(UObject* Outer, UNiagaraSystem* Sys, const TArray<FNMRevengeQuad>& Quads, TArray<TObjectPtr<UNiagaraComponent>>& Pool,
		TArray<TWeakObjectPtr<UMaterialInterface>>& Looks, TFunctionRef<FVector(const FVector&)> ToWorld, float SizeScale, const FVector& Normal, const FVector& Up,
		const TArray<FNMRevengeQuad>* Prev = nullptr, float Blend = 1.f);
}
