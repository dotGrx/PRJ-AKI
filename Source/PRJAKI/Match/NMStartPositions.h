// Where each body starts a match (Docs/PRJAKI_StartPositions.md).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Actor.h"
#include "NMStartPositions.generated.h"

/** A match type. */
UENUM(BlueprintType)
enum class ENMMatchKind : uint8
{
	Single,
	Tag,
	TripleThreat UMETA(DisplayName = "Triple Threat"),
	/** Always 2-on-1. */
	Handicap,
	Cage,
	RoyalRumble UMETA(DisplayName = "Royal Rumble"),
	LadderSingle UMETA(DisplayName = "Ladder: Single"),
	LadderTag UMETA(DisplayName = "Ladder: Tag"),
	LadderTripleThreat UMETA(DisplayName = "Ladder: Triple Threat"),
	LadderHandicap UMETA(DisplayName = "Ladder: Handicap"),
	RefereeSingle UMETA(DisplayName = "Referee: Single"),
	RefereeTripleThreat UMETA(DisplayName = "Referee: Triple Threat"),
	RefereeHandicap UMETA(DisplayName = "Referee: Handicap"),
	IronManSingle UMETA(DisplayName = "Ironman: Single"),
	IronManTag UMETA(DisplayName = "Ironman: Tag"),
	IronManTripleThreat UMETA(DisplayName = "Ironman: Triple Threat"),
	IronManHandicap UMETA(DisplayName = "Ironman: Handicap"),
	Survival,
	ChampionshipSingleRunIns UMETA(DisplayName = "Single with run-ins (Championship)"),
	ChampionshipHandicapRunIn UMETA(DisplayName = "Handicap with run-in (Championship)"),
	Num UMETA(Hidden)
};

/** Who a spot is for. */
UENUM(BlueprintType)
enum class ENMStartRole : uint8
{
	/** In the match from the bell. */
	Wrestler,
	/** A tag partner on the apron. */
	Partner,
	/** A single's second. */
	Second,
	/** A run-in, off stage until his side wants him. */
	RunIn,
	/** The referee. */
	Referee
};

/** Where a spot is. */
UENUM(BlueprintType)
enum class ENMStartArea : uint8
{
	Ring,
	Apron,
	Floor,
	/** Not on screen at the bell. */
	OffStage
};

/** How a spot's body faces at the bell. */
UENUM(BlueprintType)
enum class ENMStartFacing : uint8
{
	/** His opponent's spot. */
	Opponent,
	/** The spot of the player named in Face Player. */
	Player,
	/** A fixed yaw (degrees: 0 = +x, 90 = +z). */
	Yaw,
	/** The ring's middle. */
	RingCentre
};

/** One body's start, in the ring's game space (cm). */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStartSpot
{
	GENERATED_BODY()

	/** The match slot + 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Start", meta = (ClampMin = "1", ClampMax = "9")) int32 Player = 1;
	/** A named layout variant (NoTag: the tag types' No Tag). Its spots replace the same players' own. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Start") FName Layout;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Start") ENMStartRole Role = ENMStartRole::Wrestler;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Start") ENMStartArea Area = ENMStartArea::Ring;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Start") FVector2D Position = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Start") ENMStartFacing Facing = ENMStartFacing::Opponent;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Start", meta = (EditCondition = "Facing == ENMStartFacing::Player", EditConditionHides, ClampMin = "1", ClampMax = "9"))
	int32 FacePlayer = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Start", meta = (EditCondition = "Facing == ENMStartFacing::Yaw", EditConditionHides))
	float Yaw = 0.f;
	/** Where the value comes from. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Start") FString Source;
};

/** A match type's start positions. */
UCLASS(BlueprintType)
class PRJAKI_API UNMStartPositions : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Start") TArray<FNMStartSpot> Spots;

	const FNMStartSpot* Find(int32 Player, ENMStartRole Role = ENMStartRole::Wrestler, FName Layout = NAME_None) const;
	float FacingOf(const FNMStartSpot& Spot, int32 OpponentPlayer) const;
};

struct FNMMatchRules;
class UNMArenaData;
class UNMEngineConfig;

namespace NMStart
{
	PRJAKI_API ENMMatchKind KindOf(const FNMMatchRules& Rules);
	PRJAKI_API const UNMStartPositions* For(const UNMArenaData* Arena, const UNMEngineConfig* Config, ENMMatchKind Kind);
	PRJAKI_API FVector GameToRingLocal(const FVector2D& Game, float Height = 0.f);
	PRJAKI_API FVector2D RingLocalToGame(const FVector& Local);
	PRJAKI_API float GameToRingLocalYaw(float Yaw);
	PRJAKI_API float RingLocalToGameYaw(float Yaw);
}

/** The positioning tool: shows a match kind's spots around a ring and edits them in the viewport. Editor only. */
UCLASS(meta = (DisplayName = "NM Start Position Preview"))
class PRJAKI_API ANMStartPositionPreview : public AActor
{
	GENERATED_BODY()

public:
	ANMStartPositionPreview();
	virtual void OnConstruction(const FTransform& Transform) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual bool IsEditorOnly() const override { return true; }
#endif

	UPROPERTY(EditAnywhere, Category = "NM Start") ENMMatchKind Kind = ENMMatchKind::Single;
	/** A named layout to show (NoTag). None: the type's own. */
	UPROPERTY(EditAnywhere, Category = "NM Start") FName Layout;
	/** The arena whose override to show. Empty: this map's arena, else the default. */
	UPROPERTY(EditAnywhere, Category = "NM Start") TObjectPtr<class UNMArenaData> Arena;
	/** The asset shown (resolved from Kind and Arena). */
	UPROPERTY(VisibleAnywhere, Category = "NM Start") TObjectPtr<UNMStartPositions> Shown;
	/** Drag a handle to move its spot; turn it for a Yaw spot's facing. */
	UPROPERTY(EditAnywhere, Category = "NM Start", meta = (MakeEditWidget)) TArray<FTransform> Handles;
	/** Write handle moves into the shown asset at once. */
	UPROPERTY(EditAnywhere, Category = "NM Start") bool bWriteToAsset = true;
	/** Draw the ring's apron and rope lines (for a map with no ring). */
	UPROPERTY(EditAnywhere, Category = "NM Start") bool bDrawRing = true;

	/** Reload the handles from the asset (after editing it in its own window). */
	UFUNCTION(CallInEditor, Category = "NM Start") void LoadFromAsset();

private:
	void Resolve();
	void Rebuild();
	void WriteBack();
	TArray<int32> ShownSpots() const;
	UPROPERTY() TObjectPtr<class UStaticMesh> DiscMesh;
	UPROPERTY() TObjectPtr<class UMaterialInterface> DiscMaterial;
	UPROPERTY() TObjectPtr<class UBoxComponent> ApronBox;
	UPROPERTY() TObjectPtr<class UBoxComponent> RopeBox;
	TWeakObjectPtr<UNMStartPositions> LoadedFrom;
};
