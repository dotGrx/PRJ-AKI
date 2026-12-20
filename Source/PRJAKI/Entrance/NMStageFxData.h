// The entrances' stage lights and effects as assets (PRJAKI_ONLY=stagefx).
#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "NMStageFxData.generated.h"

/** A light program's colour and its updates. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMLightStep
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ToolTip = "The light's colour (display bytes, 128 = as lit)."))
	FColor Colour = FColor(128, 128, 128);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ClampMin = "1", ToolTip = "How many updates the colour is the target."))
	int32 Updates = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ClampMin = "0", ToolTip = "How fast the light moves to it, per channel an update (0: at once)."))
	int32 Ease = 8;
};

/** A light program. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMLightProgram
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light")
	TArray<FNMLightStep> Steps;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Light", meta = (ToolTip = "Starts again after its last colour (else the last colour stays)."))
	bool bLoop = true;

	const FNMLightStep* At(int32 T) const
	{
		int32 Total = 0;
		for (const FNMLightStep& S : Steps)
		{
			Total += FMath::Max(1, S.Updates);
		}
		if (Total == 0)
		{
			return nullptr;
		}
		int32 K = bLoop ? ((T % Total) + Total) % Total : FMath::Clamp(T, 0, Total - 1);
		for (const FNMLightStep& S : Steps)
		{
			if (K < FMath::Max(1, S.Updates))
			{
				return &S;
			}
			K -= FMath::Max(1, S.Updates);
		}
		return &Steps.Last();
	}
};

/** No Mercy's entrance lights. */
UCLASS(BlueprintType)
class PRJAKI_API UNMEntranceLightsData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lights", meta = (ToolTip = "The stage light by the entrant's light style, 0 to 15 (style 4 also flashes at random)."))
	TArray<FNMLightProgram> StageStyles;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Glows", meta = (ToolTip = "The stage glows' eight colours (a glow style picks among them)."))
	TArray<FColor> GlowColours;

	static const UNMEntranceLightsData& Get();
};

/** A WrestleMania 2000 stage effect quad. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMWm2kEffectQuad
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect", meta = (ToolTip = "Its left and right edge, about the light."))
	FVector2D Across = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect", meta = (ToolTip = "Its bottom and top edge, about the light."))
	FVector2D Up = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect", meta = (ToolTip = "Its texture runs along -x (the texture's start at the +x corners)."))
	bool bTextureAlongMinusX = false;
};

/** WrestleMania 2000's stage lights and effects. */
UCLASS(BlueprintType)
class PRJAKI_API UNMWm2kStageFxData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lights", meta = (ToolTip = "Each Stage / Ring Lighting choice's program, in the choice list's order (Neutral first)."))
	TArray<FNMLightProgram> LightPrograms;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effects", meta = (ToolTip = "The effects' quads by effect number (0 glow .. 9 fireball)."))
	TArray<FNMWm2kEffectQuad> Effects;

	static const UNMWm2kStageFxData& Get();
};

/** A Revenge stage routine quad. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStageQuad
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quad", meta = (ToolTip = "Its centre."))
	FVector2D Centre = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Quad", meta = (ToolTip = "Its width and height."))
	FVector2D Size = FVector2D::ZeroVector;
};

/** Revenge's stage lights and routines. */
UCLASS(BlueprintType)
class PRJAKI_API UNMRevengeStageFxData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lights", meta = (ToolTip = "The colours a light cycles through, by colour index."))
	TArray<FColor> LightColours;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Routines", meta = (ToolTip = "The flames' four quads."))
	TArray<FNMStageQuad> Flames;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Routines", meta = (ToolTip = "The column."))
	FNMStageQuad Column;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Routines", meta = (ToolTip = "The bursts' four quads."))
	TArray<FNMStageQuad> Bursts;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Routines", meta = (ToolTip = "The fireball."))
	FNMStageQuad Fireball;

	static const UNMRevengeStageFxData& Get();
};
