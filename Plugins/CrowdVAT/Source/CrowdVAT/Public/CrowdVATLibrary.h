// CrowdVAT - loading crowds from game code: an arena (or anything) spawns its crowd asset where it wants it, nothing placed in the level.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CrowdVATLibrary.generated.h"

class ACrowdVATActor;
class UCrowdVATCrowdAsset;

UCLASS()
class CROWDVAT_API UCrowdVATLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Spawns an actor that loads the crowd, its members placed relative to Transform. */
	UFUNCTION(BlueprintCallable, Category = "Crowd", meta = (WorldContext = "WorldContextObject"))
	static ACrowdVATActor* SpawnCrowd(const UObject* WorldContextObject, UCrowdVATCrowdAsset* Crowd, FTransform Transform);

	/** Sets the mood of every crowd in the world (each member draws from it once its playing and next clips have played). */
	UFUNCTION(BlueprintCallable, Category = "Crowd", meta = (WorldContext = "WorldContextObject"))
	static void SetCrowdMood(const UObject* WorldContextObject, int32 Mood);

	/** Speed of the world's crowd clock, shared by every crowd in it: 0 holds them all where they are. */
	UFUNCTION(BlueprintCallable, Category = "Crowd", meta = (WorldContext = "WorldContextObject"))
	static void SetCrowdTimeScale(const UObject* WorldContextObject, float TimeScale);
	UFUNCTION(BlueprintPure, Category = "Crowd", meta = (WorldContext = "WorldContextObject"))
	static float GetCrowdTimeScale(const UObject* WorldContextObject);
};
