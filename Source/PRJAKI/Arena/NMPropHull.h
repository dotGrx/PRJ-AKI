// The prop Blueprints' collision components

#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Components/ShapeComponent.h"
#include "NMPropHull.generated.h"

/** What the logic uses a hull for. */
UENUM(BlueprintType)
enum class ENMHullRole : uint8
{
	Walls,
	TopWalls,
	ObjectTop,
	ObjectContact,
};

/** One NM face on a hull edge. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMHullFace
{
	GENERATED_BODY()

	/** The hull edge this face lies on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") int32 Edge = 0;
	/** The face id. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") int32 Id = 0;
	/** The interaction flags (NMFace namespace). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") int32 Flags = 0;
	/** The face's class word: the class, the direction bits and the wall kind, which picks the surface sound. 0. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") int32 Word26 = 0;
	/** The face's A -> B runs against the edge's direction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") bool bReversed = false;
	/** The normal points into the hull (the table-top walls hold a body inside), else out of it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") bool bNormalInward = false;
	/** Only when the prop stands free. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") bool bFreeStandingOnly = false;
	/** Where the numbers come from in the original game. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") FString Source;
};

/** A box hull: the box's size and transform are the geometry. */
UCLASS(ClassGroup = "NM", meta = (BlueprintSpawnableComponent))
class PRJAKI_API UNMHullBoxComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UNMHullBoxComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") ENMHullRole Role = ENMHullRole::Walls;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") TArray<FNMHullFace> Faces;
	/** ObjectContact: NM's contact points, in this component's frame. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") TArray<FVector> ContactPoints;
	/** Where the shape comes from in the original game. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") FString Source;

	/** Edge E's ends in the world (the box's top and bottom project on the same line). */
	void GetEdgeWorld(int32 E, FVector& A, FVector& B) const;
	/** The top quad's corners in the world, in the order +X-Y, -X-Y, -X+Y, +X+Y. */
	void GetTopQuadWorld(FVector Out[4]) const;
	/** The world height range of the box. */
	void GetWorldZ(float& OutLo, float& OutHi) const;
	FVector GetCentreWorld() const { return GetComponentLocation(); }
	int32 NumEdges() const { return 4; }
};

/** A vertical prism with a convex footprint, for what a box cannot hold exactly (the steps are not quite rectangular). */
UCLASS(ClassGroup = "NM", meta = (BlueprintSpawnableComponent))
class PRJAKI_API UNMHullConvexComponent : public UShapeComponent
{
	GENERATED_BODY()

public:
	UNMHullConvexComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") ENMHullRole Role = ENMHullRole::Walls;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") TArray<FNMHullFace> Faces;
	/** The footprint's corners in order, local xy. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") TArray<FVector2D> Footprint;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") float ZLo = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") float ZHi = 90.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") FString Source;

	void GetEdgeWorld(int32 E, FVector& A, FVector& B) const;
	void GetWorldZ(float& OutLo, float& OutHi) const;
	FVector GetCentreWorld() const;
	int32 NumEdges() const { return Footprint.Num(); }
	float GetHullLineThickness() const { return LineThickness; }

	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual void UpdateBodySetup() override;
};
