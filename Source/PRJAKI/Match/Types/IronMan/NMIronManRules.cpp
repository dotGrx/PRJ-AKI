
#include "Match/NMMatchRules.h"

void FNMMatchRules::ReadRecordIronMan(FNMMatchRules& R, const uint8* B)
{
	// Time Limit 5..60 min. only; Bloodshed never First Blood
	R.TimeLimitOption = FMath::Clamp<int32>(B[1], 0, 4);
	R.Blood = B[8] == 0 ? ENMBloodRule::On : ENMBloodRule::Off;
}

void FNMMatchRules::SwitchesIronMan(FNMMatchRules& R)
{
	// -NMIronMan=1: an Ironman single on a direct boot
	R = FromRecord(BuiltInRow(9), int32(NMMatchType::Single | NMMatchType::IronMan));
}
