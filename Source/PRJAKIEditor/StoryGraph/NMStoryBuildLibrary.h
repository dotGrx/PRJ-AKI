// Builds Championship's story assets from No Mercy's own tables (PRJAKI_ONLY=story). Every typed field is turned back into NM's word and
// compared; any difference is a line of the report.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "NMStoryBuildLibrary.generated.h"

UCLASS()
class UNMStoryBuildLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Returns the report; it starts "OK" when every conversion went back to NM's word. */
	UFUNCTION(BlueprintCallable, Category = "NM Story")
	static FString BuildStory(const FString& ChampionshipJson, const FString& RawJson);

	UFUNCTION(BlueprintCallable, Category = "NM Story")
	static FString LinkCharacters(const FString& RawJson, const FString& RosterJson);
};
