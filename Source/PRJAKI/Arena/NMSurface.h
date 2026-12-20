// PRJ AKI - surface materials: which sound a body makes against a surface, by the arena's impact style (Docs/PRJAKI_Surfaces.md)

#pragma once

#include "CoreMinimal.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "NMSurface.generated.h"

class USoundBase;

/** Whose impact sounds an arena uses. */
UENUM(BlueprintType)
enum class ENMImpactStyle : uint8
{
	NoMercy UMETA(DisplayName = "No Mercy / VPW2", ToolTip = "NM's sound bank (VPW2's venues use the same)"),
	DefJam UMETA(DisplayName = "Def Jam Vendetta")
};

/** One style's impact on a surface: a sound asset, or one of NM's sfx ids played the way NM plays it. */
USTRUCT(BlueprintType)
struct FNMImpactSound
{
	GENERATED_BODY()

	/** Played when set. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impact") TObjectPtr<USoundBase> Sound;
	/** NM's sfx id when there's no Sound (6 the barricade crash, 7 the skirt / table thud, 40 the steps, 8 the heavy thud); -1 none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impact") int32 NMSfx = -1;
	/** The Sound's pitch, picked uniformly in [min, max] for each impact. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impact") float PitchMin = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Impact") float PitchMax = 1.f;

	bool IsSet() const { return Sound != nullptr || NMSfx >= 0; }
};

/** A surface's physical material with its impact sounds per style. */
UCLASS(BlueprintType, DisplayName = "NM Surface Material")
class PRJAKI_API UNMPhysicalMaterial : public UPhysicalMaterial
{
	GENERATED_BODY()

public:
	/** A body thrown, whipped or knocked into this surface, by the arena's style. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Surface", meta = (DisplayName = "Impacts"))
	TMap<ENMImpactStyle, FNMImpactSound> Impacts;

	/** The entry for the running level's style (No Mercy's when that style has none). */
	const FNMImpactSound* ImpactNow() const;

	/** The level's style, set from its arena data when a match level loads. */
	static void SetActiveStyle(ENMImpactStyle Style);
	static ENMImpactStyle GetActiveStyle() { return ActiveStyle; }

private:
	static ENMImpactStyle ActiveStyle;
};
