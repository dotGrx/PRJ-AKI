// Def Jam's fitted body and face tables as data assets.
#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "NMDefJamFaceTablesData.generated.h"

/** The collarbone's turn for one arm direction. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMShoulderSample
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sample", meta = (ToolTip = "Where the upper arm points, shoulder to elbow (unit length, in the chest's frame)."))
	FVector3f ArmDirection = FVector3f::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sample", meta = (ToolTip = "The collarbone's mean turn against the chest from its rest there, Def Jam's clips averaged near that direction."))
	FQuat4f CollarboneTurn = FQuat4f::Identity;
};

/** Vendetta's collarbone turn by arm direction. */
UCLASS(BlueprintType)
class PRJAKI_API UNMDefJamShoulderData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shoulders", meta = (ToolTip = "The left collarbone: directions spread evenly over the sphere."))
	TArray<FNMShoulderSample> Left;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shoulders", meta = (ToolTip = "The right collarbone, the same directions."))
	TArray<FNMShoulderSample> Right;

	/** Null when not imported. */
	static const UNMDefJamShoulderData* Get();
};

/** Fight for NY face poses for Vendetta's face keys. */
UCLASS(BlueprintType)
class PRJAKI_API UNMFFNYFaceMapData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Face", meta = (ToolTip = "For each of Vendetta's face poses 0 to 10, Fight for NY's brow pose (0 to 12) keyed there."))
	TArray<int32> BrowByFacePose;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Face", meta = (ToolTip = "For each of Vendetta's face poses 0 to 10, Fight for NY's mouth pose (0 to 14) keyed there."))
	TArray<int32> MouthByFacePose;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Face", meta = (ToolTip = "For each of Vendetta's lip poses 0 to 11, the Fight for NY mouth pose that fits it (the port's reading: no clip keys both)."))
	TArray<int32> MouthByLipPose;

	/** Null when not imported. */
	static const UNMFFNYFaceMapData* Get();
};
