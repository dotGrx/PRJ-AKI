// PRJ AKI - a ring's key light: a point light saved in the map over one corner of a ring, so the ropes cast shadows on the mat

#pragma once

#include "CoreMinimal.h"
#include "Engine/PointLight.h"
#include "NMKeyLight.generated.h"

namespace NMKey
{
	constexpr float Out = 560.f, Up = 1150.f;
	constexpr float Candela = 200.f;
	constexpr float Attenuation = 3000.f;
	constexpr float MultiRingAttenuation = 1600.f;
	constexpr float SourceRadius = 25.f;
}

UCLASS(meta = (DisplayName = "NM Key Light"))
class PRJAKI_API ANMKeyLight : public APointLight
{
	GENERATED_BODY()

public:
	ANMKeyLight(const FObjectInitializer& ObjectInitializer);

	/** The ring this light is one of the four keys of. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Key Light") TObjectPtr<class ANMRingActor> Ring;
	/** The corner it stands over, between ring sides Corner and Corner + 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Key Light", meta = (ClampMin = "0", ClampMax = "3")) int32 Corner = 0;
};
