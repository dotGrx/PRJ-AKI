#include "FrontEnd/NMSelectScreenData.h"

#include "Core/NMData.h"
#include "Core/NMPaths.h"

const UNMSelectScreenData* UNMSelectScreenData::Get()
{
	return Cast<UNMSelectScreenData>(LoadResident(NMPaths::SelectScreenData, StaticClass()));
}

#if WITH_EDITOR
void UNMSelectScreenData::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	const auto IdOf = [](const TSoftObjectPtr<UNMWrestlerData>& Pick)
	{
		const UNMWrestlerData* W = Pick.LoadSynchronous();
		return W ? W->Attributes.WrestlerId : 0;
	};
	for (FNMSelectPage& P : Pages)
	{
		P.WrestlerIds.SetNum(P.Wrestlers.Num());
		for (int32 I = 0; I < P.Wrestlers.Num(); ++I)
		{
			P.WrestlerIds[I] = IdOf(P.Wrestlers[I]);
		}
	}
	for (FNMSelectWrestler& W : Wrestlers)
	{
		W.WrestlerId = IdOf(W.Wrestler);
	}
	Super::PostEditChangeProperty(Event);
}
#endif
