// The official in a guest referee match: the counts the guest referee's states hand him.

#include "Match/NMReferee.h"
#include "Match/NMRefereePrivate.h"
#include "Match/NMMatchEvents.h"
#include "Arena/NMCrowd.h"
#include "FX/NMMatchFX.h"
#include "Wrestler/NMWrestler.h"

void ANMReferee::GuestPinCount(ANMWrestler* Pinned, int32 N)
{
	PinShown = N;
	HudPinCount(N);
	if (FX && FX->GetCrowd() && Pinned)
	{
		FX->GetCrowd()->OnPinCount(Pinned, N);
	}
	SoundEvent(ENMMatchEvent::PinCount, Pinned, N);
}

void ANMReferee::GuestCountTwo(ANMWrestler* Pinned)
{
	if (!bHudLocked)
	{
		StartBanner(UNMMatchHudData::NoMercy().CountTwo);   // D_801448E4
	}
	if (FX && FX->GetCrowd() && Pinned)
	{
		FX->GetCrowd()->OnPinBroken(Pinned, 2, 20);
	}
	SoundEvent(ENMMatchEvent::KickOut, Pinned, 2);
}

void ANMReferee::GuestCountOut()
{
	if ((CountFlags & 1) && CountRemaining > 0 && !NoCount())
	{
		CountOutCount();
	}
}
