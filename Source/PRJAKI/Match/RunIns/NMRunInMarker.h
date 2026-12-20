// Where a run-in comes from (Docs/PRJAKI_RunIns.md).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NMRunInMarker.generated.h"

UCLASS(meta = (DisplayName = "NM Run-In Marker"))
class PRJAKI_API ANMRunInMarker : public AActor
{
	GENERATED_BODY()

public:
	ANMRunInMarker();

	/** Whose run-in starts here: -1 either side, 0 or 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Run-In", meta = (ClampMin = "-1", ClampMax = "1")) int32 Side = -1;
	/** On: he runs for the ring's middle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Run-In") bool bAimAtRing = true;
	/** How far ahead his path is checked, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Run-In", meta = (ClampMin = "30")) float LookAhead = 90.f;
	/** How far out from the skirt he lines up, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Run-In", meta = (ClampMin = "60")) float ApproachOut = 150.f;

	static const ANMRunInMarker* For(const UWorld* World, int32 RunInSide);

#if WITH_EDITORONLY_DATA
private:
	UPROPERTY() TObjectPtr<class UArrowComponent> Arrow;
	UPROPERTY() TObjectPtr<class UBillboardComponent> Sprite;
#endif
};
