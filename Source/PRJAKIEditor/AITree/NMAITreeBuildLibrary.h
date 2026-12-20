// Builds the CPU's decision trees as Behavior Tree assets (Docs/PRJAKI_AITrees.md).

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "NMAITreeBuildLibrary.generated.h"

UCLASS()
class PRJAKIEDITOR_API UNMAITreeBuildLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Builds every tree and deletes the BT_NM_ assets the spec no longer has. Trees edited since their build are kept unless bForce. */
	UFUNCTION(BlueprintCallable, Category = "NM AI")
	static FString BuildTrees(const FString& JsonPath, bool bForce = false);
};
