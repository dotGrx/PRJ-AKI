#include "Arena/NMSurface.h"

ENMImpactStyle UNMPhysicalMaterial::ActiveStyle = ENMImpactStyle::NoMercy;

void UNMPhysicalMaterial::SetActiveStyle(ENMImpactStyle Style)
{
	ActiveStyle = Style;
	UE_LOG(LogTemp, Log, TEXT("NMSURFACE impact style %d"), int32(Style));
}

const FNMImpactSound* UNMPhysicalMaterial::ImpactNow() const
{
	const FNMImpactSound* S = Impacts.Find(ActiveStyle);
	if (S && S->IsSet())
	{
		return S;
	}
	S = Impacts.Find(ENMImpactStyle::NoMercy);
	return S && S->IsSet() ? S : nullptr;
}
