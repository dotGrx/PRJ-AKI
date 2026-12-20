// CrowdVAT editor - what the Crowd Editing Mode's tools place, and how. Shown in the mode's panel; kept between sessions
// (EditorPerProjectUserSettings).

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "UObject/SoftObjectPtr.h"
#include "CrowdVATAnimSet.h"
#include "CrowdVATCrowdAsset.h"
#include "CrowdVATCrowdSet.h"
#include "Engine/EngineTypes.h"
#include "CrowdVATEditSettings.generated.h"

class AActor;

UCLASS(config = EditorPerProjectUserSettings, BlueprintType)
class CROWDVATEDITOR_API UCrowdVATEditSettings : public UObject
{
	GENERATED_BODY()

public:
	/** The crowd being edited: Save writes the level's painted members into it, Load puts its members into the level to edit. An arena
	 *  loads it with an ACrowdVATActor (Crowd Asset) or UCrowdVATLibrary::SpawnCrowd, so nothing needs painting into the arena itself. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Crowd Asset") TSoftObjectPtr<UCrowdVATCrowdAsset> CrowdAsset;
	/** Where New Crowd Asset makes one. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Crowd Asset", meta = (ContentDir)) FDirectoryPath NewAssetFolder;

	/** The layer the tools paint on, on the level's crowd actor. A layer is members and the crowd set they are dealt from; the tools make it
	 *  (with the values below) if the actor has none of this name. The values below are the layer's: changing one changes the layer. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Layer", meta = (GetOptions = "GetLayerOptions")) FName Layer = TEXT("Crowd");
	/** The layer's people. Each member painted is dealt one of them, and they are all dealt again whenever the level loads. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Layer") TSoftObjectPtr<UCrowdVATCrowdSet> CrowdSet;
	/** One person for the whole layer, when it has no crowd set. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Layer", AdvancedDisplay) TSoftObjectPtr<UCrowdVATAnimSet> AnimSet;
	/** On: who stands where is dealt afresh every time the level loads. Off: always the deal of Seed. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Layer") bool bRandomEachLoad = true;
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Layer", meta = (EditCondition = "!bRandomEachLoad")) int32 Seed = 1;

	/** Brush radius (cm). [ and ] change it in the viewport. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Brush", meta = (ClampMin = "10", UIMax = "3000")) float BrushRadius = 300.f;
	/** Members per square metre the paint brush fills to. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Brush", meta = (ClampMin = "0.01", UIMax = "4")) float Density = 1.2f;
	/** No two members closer than this (cm). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Brush", meta = (ClampMin = "0")) float MinSpacing = 70.f;

	/** Turn members toward the target (an actor, or else the target location), like a crowd toward the ring. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Placement") bool bFaceTarget = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement", meta = (EditCondition = "bFaceTarget")) TSoftObjectPtr<AActor> TargetActor;
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Placement", meta = (EditCondition = "bFaceTarget")) FVector TargetLocation = FVector::ZeroVector;
	/** Random turn either way (degrees). Without a target, members get any yaw. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Placement", meta = (ClampMin = "0", ClampMax = "180")) float YawJitter = 15.f;
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Placement") FVector2D ScaleRange = FVector2D(0.95, 1.05);
	/** Tilt members with the surface (off: upright, as people stand). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Placement") bool bAlignToSurface = false;
	/** Steepest surface a member is placed on (degrees). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Placement", meta = (ClampMin = "0", ClampMax = "90")) float MaxSlope = 40.f;
	/** Raise (or sink) members off the surface (cm). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Placement") float ZOffset = 0.f;
	/** Where a trace finds no surface (no collision), place at the brush's height anyway. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Placement") bool bPlaceWithoutSurface = true;

	/** Grid and Line tools: spacing along a row and between rows (cm). The grid's rows run across the direction to the target, front row
	 *  nearest it; the line's first row is the line itself, at any angle. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Grid / Line") FVector2D GridSpacing = FVector2D(70.0, 110.0);
	/** Grid and Line tools: each row higher than the one in front (cm), for stands on flat ground. 0 follows the surface. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Grid / Line", meta = (ClampMin = "0")) float RowRise = 0.f;
	/** Line tool: rows laid behind the line (away from the target; with no target, away from the viewport camera). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Grid / Line", meta = (ClampMin = "1", UIMax = "40")) int32 LineRows = 1;

	/** How the layer's members animate. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Layer Animation") ECrowdVATMode Mode = ECrowdVATMode::StateMachine;
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Layer Animation", meta = (ClampMin = "0", EditCondition = "Mode == ECrowdVATMode::StateMachine")) int32 Mood = 1;
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Layer Animation", meta = (ClampMin = "0", EditCondition = "Mode == ECrowdVATMode::Single")) int32 SingleClip = 0;
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Layer Animation") FVector2D PlayRate = FVector2D(0.95, 1.05);

	/** With no crowd set and no single person chosen: the project's first crowd set. */
	void FillPeopleIfEmpty();
	/** The level's layer names (and this one), for the Layer dropdown. */
	UFUNCTION() TArray<FName> GetLayerOptions() const;
	/** These values out of a layer, and into one (true when something changed). */
	void ReadLayer(const FCrowdVATCrowdLayer& From);
	bool IsLayerValue(FName Property) const;

	/** A value was edited in the panel. */
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnEdited, FName /*Property*/);
	FOnEdited OnEdited;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif
};
