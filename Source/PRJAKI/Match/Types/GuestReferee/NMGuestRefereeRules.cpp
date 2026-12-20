
#include "Match/NMMatchRules.h"

void FNMMatchRules::ReadRecordGuestReferee(FNMMatchRules& R)
{
	R.bInterference = false;   // no run-ins with a guest referee
}

void FNMMatchRules::SwitchesGuestReferee(FNMMatchRules& R)
{
	// -NMRef=<roster row>: a guest referee single on a direct boot
	R.MatchFlags |= int32(NMMatchType::GuestReferee | 0x400u);
	R.bInterference = false;
}
