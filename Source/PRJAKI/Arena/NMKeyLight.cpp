#include "Arena/NMKeyLight.h"

#include "Components/PointLightComponent.h"

ANMKeyLight::ANMKeyLight(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	UPointLightComponent* L = PointLightComponent;
	L->Mobility = EComponentMobility::Movable;
	L->IntensityUnits = ELightUnits::Candelas;
	L->Intensity = NMKey::Candela;
	L->bUseInverseSquaredFalloff = true;
	L->AttenuationRadius = NMKey::Attenuation;
	L->SourceRadius = NMKey::SourceRadius;
	L->SoftSourceRadius = NMKey::SourceRadius;
	L->CastShadows = true;
	L->IndirectLightingIntensity = 0.f;
	L->VolumetricScatteringIntensity = 0.f;
	L->SpecularScale = 0.f;
	L->LightingChannels.bChannel0 = false;
	L->LightingChannels.bChannel1 = true;
	L->LightingChannels.bChannel2 = false;
}
