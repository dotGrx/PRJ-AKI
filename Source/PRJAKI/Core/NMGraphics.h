// The player's graphics settings: the Graphics screen's rows (DA_Graphics, PRJAKI_ONLY=graphics) and what they change on this machine.
// Kept in GameUserSettings.ini, not in the save: they belong to the computer. Docs/PRJAKI_Graphics.md
#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "GameFramework/GameUserSettings.h"
#include "Scalability.h"
#include "NMGraphics.generated.h"

UENUM(BlueprintType)
enum class ENMGraphicsSetting : uint8
{
	DisplayMode,
	Resolution UMETA(ToolTip = "Its choices are the monitor's own."),
	VSync UMETA(DisplayName = "VSync"),
	FrameRateLimit,
	RenderScale UMETA(ToolTip = "The 3D picture's size against the resolution, in percent. 0 lets the engine choose for the resolution."),
	AntiAliasing,
	Brightness,
	Overall UMETA(ToolTip = "Sets every quality row at once."),
	Shadows,
	Textures,
	Effects,
	AmbientOcclusion,
};

USTRUCT(BlueprintType)
struct PRJAKI_API FNMGraphicsChoice
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Choice", meta = (ToolTip = "What the screen calls it."))
	FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Choice", meta = (ToolTip = "The setting's value, e.g. frames a second (0 for no limit), percent, or a quality from 0 (lowest) to 3."))
	float Value = 0.f;
};

USTRUCT(BlueprintType)
struct PRJAKI_API FNMGraphicsRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Row")
	ENMGraphicsSetting Setting = ENMGraphicsSetting::DisplayMode;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Row", meta = (ToolTip = "What the Graphics screen calls it."))
	FString Label;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Row", meta = (ToolTip = "0: the left column, 1: the right."))
	int32 Column = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Row", meta = (ToolTip = "Left to right. Empty for Resolution."))
	TArray<FNMGraphicsChoice> Choices;
};

/** The Graphics screen's rows and words (DA_Graphics). */
UCLASS(BlueprintType)
class PRJAKI_API UNMGraphicsData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Graphics", meta = (ToolTip = "Every setting, in the screen's order within each column."))
	TArray<FNMGraphicsRow> Rows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen", meta = (ToolTip = "The button on the Options screen."))
	FString Title = TEXT("Graphics");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen")
	FString Apply = TEXT("Apply");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen")
	FString ResetToDefaults = TEXT("Reset to Defaults");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen", meta = (ToolTip = "Overall quality when the quality rows differ."))
	FString Custom = TEXT("Custom");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen", meta = (ToolTip = "Asked after the display changes."))
	FString KeepQuestion = TEXT("Keep this display setting?");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen", meta = (ToolTip = "%d is the seconds left."))
	FString KeepCountdown = TEXT("Going back in %d seconds");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen")
	FString Keep = TEXT("Keep");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen")
	FString GoBack = TEXT("Go Back");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen", meta = (ToolTip = "Seconds before an unanswered display change is undone."))
	float KeepSeconds = 15.f;

	static const UNMGraphicsData* Get();
};

/** A copy of every graphics setting, edited on the Graphics screen. */
struct PRJAKI_API FNMGraphicsEdit
{
	EWindowMode::Type DisplayMode = EWindowMode::WindowedFullscreen;
	FIntPoint Resolution = FIntPoint::ZeroValue;
	bool bVSync = false;
	float FrameRateLimit = 0.f;
	int32 AntiAliasing = 4;
	int32 AmbientOcclusion = 3;
	float Brightness = 100.f;
	Scalability::FQualityLevels Quality;

	bool operator==(const FNMGraphicsEdit& O) const;
};

UCLASS(config = GameUserSettings, configdonotcheckdefaults)
class PRJAKI_API UNMGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	static UNMGameUserSettings* Get();

	virtual void SetToDefaults() override;
	virtual void ApplyNonResolutionSettings() override;

	FNMGraphicsEdit Read() const;
	FNMGraphicsEdit Defaults() const;
	/** Puts the copy to work. True when the display itself changed: nothing is written until KeepDisplay or RevertDisplay. */
	bool ApplyEdit(const FNMGraphicsEdit& Edit);
	void KeepDisplay();
	void RevertDisplay();

	/** 0 off, 1 low, 2 medium, 3 the arena's own look. */
	int32 GetAmbientOcclusion() const { return AmbientOcclusion; }
	/** Whether the picture is built up over frames, which the ambient occlusion's moving grain relies on. */
	bool IsAntiAliasingTemporal() const { return AntiAliasing == 2 || AntiAliasing == 4; }

private:
	UPROPERTY(config) int32 AntiAliasing = 4;
	UPROPERTY(config) int32 AmbientOcclusion = 3;
	UPROPERTY(config) float Brightness = 100.f;
};

namespace NMGraphics
{
	/** The monitor's resolutions, smallest first. */
	PRJAKI_API const TArray<FIntPoint>& Resolutions();
	/** Resolution can't be changed in a borderless window: that is always the desktop's. */
	PRJAKI_API bool CanChange(const FNMGraphicsRow& Row, const FNMGraphicsEdit& Edit);
	/** The next choice to the left or right. */
	PRJAKI_API void Cycle(const FNMGraphicsRow& Row, FNMGraphicsEdit& Edit, bool bRight);
	PRJAKI_API FString NameOf(const FNMGraphicsRow& Row, const FNMGraphicsEdit& Edit);
}
