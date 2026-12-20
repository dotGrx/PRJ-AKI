// An Ironman match's official: a fall credited.

#include "Match/NMReferee.h"
#include "Match/NMRefereePrivate.h"
#include "Wrestler/NMWrestler.h"

void ANMReferee::CreditFall(ANMWrestler* Victim, int32 Slot)
{
	if (Slot < 0 || Slot >= NM::MaxBodies)
	{
		return;
	}
	Falls[Slot] = FMath::Min(Falls[Slot] + 1, 99);
	if (Victim)
	{
		Victim->IronManFallReset();
	}
	UE_LOG(LogNMReferee, Log, TEXT("NMIRON fall for slot %d (%s) at %d:%02d: falls %d - %d%s"), Slot, W(Slot) ? *W(Slot)->GetDisplayName() : TEXT("?"),
		Clock[0], Clock[1], Falls[0], Falls[1], Victim ? *FString::Printf(TEXT(", %s reset"), *Victim->GetDisplayName()) : TEXT(""));
}
