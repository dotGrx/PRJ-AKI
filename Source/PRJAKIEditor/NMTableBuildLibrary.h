// Fills a game-data asset from its exporter's JSON.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "NMTableBuildLibrary.generated.h"

UCLASS()
class UNMTableBuildLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Sets every property the JSON names; unknown or missing keys are errors. Returns "OK ..." or the problems. */
	UFUNCTION(BlueprintCallable, Category = "NM Tables")
	static FString FillFromJson(UObject* Asset, const FString& Json);
};
