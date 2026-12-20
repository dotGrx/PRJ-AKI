#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "NMMatchFxData.generated.h"

/** A cinematic move camera's eye distance and height. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMCineCamera
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ToolTip = "The eye's distance from the target."))
	float Distance = 300.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ToolTip = "The eye's height (absolute, the mat at 90)."))
	float Height = 250.f;
};

/** No Mercy's move cameras and the highlight reel's ringside eyes. */
UCLASS(BlueprintType)
class PRJAKI_API UNMMoveCamerasData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cinematic", meta = (ToolTip = "The cinematic cameras, modes 20 to 36."))
	TArray<FNMCineCamera> Cinematic;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cinematic", meta = (ToolTip = "The shot's side of the target, degrees from his facing, by the shot cycle (front, behind, right, left)."))
	TArray<float> ShotQuadrants;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cinematic", meta = (ToolTip = "A body outside the far ropes: the yaw from the hard camera's side, by the shot cycle."))
	TArray<float> FarSideYaws;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cinematic", meta = (ToolTip = "The rolls a shot picks from at random (degrees)."))
	TArray<float> RollChoices;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Highlight Reel", meta = (ToolTip = "The reel's Ringside 1 to 4 eyes (game units, about the ring's centre)."))
	TArray<FVector> ReelRingsideEyes;

	static const UNMMoveCamerasData& Get();
};

/** Rumble pulses, each on and off for a number of updates. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMRumblePattern
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rumble") int32 Pulses = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rumble", meta = (ToolTip = "Each pulse's on time (updates).")) int32 OnUpdates = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rumble", meta = (ToolTip = "The gap after each pulse (updates).")) int32 OffUpdates = 0;
};

/** The controller's rumble. */
UCLASS(BlueprintType)
class PRJAKI_API UNMPadRumbleData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rumble", meta = (ToolTip = "The patterns (0: none)."))
	TArray<FNMRumblePattern> Patterns;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rumble", meta = (ToolTip = "The pattern each move event code shakes the pad with (0 none), codes 0 to 56."))
	TArray<int32> PatternOfEvent;

	static const UNMPadRumbleData& Get();
};

/** A spray's pitch from straight up and yaw off the facing (degrees). */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMSprayAim
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aim") float Pitch = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Aim") float Yaw = 0.f;
};

/** A blood stain kind: its size, turn and alpha, each with a random variation. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStainKind
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stain") float Size = 15.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stain", meta = (ToolTip = "The size is cut by up to this much of itself.")) float SizeVariation = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stain", meta = (ToolTip = "Its turn (degrees).")) float Turn = 144.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stain", meta = (ToolTip = "The turn is cut by up to this much of itself.")) float TurnVariation = 0.75f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stain") float Alpha = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stain", meta = (ToolTip = "The alpha is cut by up to this much of itself.")) float AlphaVariation = 0.15f;
};

/** How much blood to show for one health tier and damage step, for each of the four blood types. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMBloodAmounts
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Amount", meta = (ToolTip = "By blood type 0 to 3: 0 none, 1 to 3 sweat light / medium / heavy, 4 to 6 blood, 7 to 9 sweat and blood."))
	TArray<int32> ByBloodType;
};

/** One health tier's blood amounts, one entry per ten points of damage (up to five steps). */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMBloodTier
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Amount")
	TArray<FNMBloodAmounts> ByDamage;
};

/** Fight for NY's sweat and blood. */
UCLASS(BlueprintType)
class PRJAKI_API UNMBloodSweatData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Amounts", meta = (ToolTip = "By health tier: health 75 % and up, under 75 %, the health tank under 50 %."))
	TArray<FNMBloodTier> Amounts;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sprays", meta = (ToolTip = "The sprays' aims by direction: right, left, down, up, forward."))
	TArray<FNMSprayAim> Aims;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stains", meta = (ToolTip = "The stain kinds, blood levels 1 to 3."))
	TArray<FNMStainKind> Stains;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Emitters", meta = (ToolTip = "How long a sweat emitter runs, levels 1 to 3 (the game's 60 Hz updates)."))
	TArray<int32> SweatUpdates;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Emitters", meta = (ToolTip = "How long a blood emitter runs, levels 1 to 3 (the game's 60 Hz updates)."))
	TArray<int32> BloodUpdates;

	static const UNMBloodSweatData& Get();
};

/** The prompt beside a pause menu row. */
UENUM(BlueprintType)
enum class ENMPausePrompt : uint8
{
	Set,
	Change
};

/** The pause menu's layout. */
UCLASS(BlueprintType)
class PRJAKI_API UNMPauseLayoutData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout", meta = (ToolTip = "Where each of the pause menu's 38 sprites stands on the 480 x 240 screen, by its number (No Mercy's file less 1221)."))
	TArray<FIntPoint> SpritePlaces;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout", meta = (ToolTip = "The prompt beside each list row."))
	TArray<ENMPausePrompt> RowPrompts;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout", meta = (ToolTip = "The sprite the cursor stands beside, per list row (its number, as Sprite Places')."))
	TArray<int32> RowCursorSprites;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout", meta = (ToolTip = "The panel's half size as it opens, an update a step."))
	TArray<int32> PanelOpening;

	static const UNMPauseLayoutData& Get();
};
