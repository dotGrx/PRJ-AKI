
#include "Match/NMMatchRules.h"
#include "Core/NMTypes.h"

#include "Misc/Parse.h"

void FNMMatchRules::ReadRecordRumble(FNMMatchRules& R, const uint8* B, int32 InMatchFlags, int32 NumBytes)
{
	R.RumbleCountOut = FMath::Clamp<int32>(B[2], 0, 2);
	R.bTimeCount = B[11] == 0;
	// Ring Capacity is byte 12, past NM's twelve: 0..5 = 4..9 men.
	R.RingCapacity = NumBytes > 12 && !(uint32(InMatchFlags) & NMMatchType::PayPerView) ? 4 + FMath::Clamp<int32>(B[12], 0, NM::MaxBodies - 4) : 4;
	R.RingOut = ENMRingOut::Off;
	R.TimeLimitOption = 5;
	R.bInterference = false;
}

void FNMMatchRules::SwitchesRumble(FNMMatchRules& R, const TCHAR* Cmd)
{
	// -NMRumble=<entrants>: a Royal Rumble on a direct boot, with built-in rule row 13.
	// -NMRumbleOut=0|1|2 (Lose / Hardcore / No), -NMTimeCount=1
	R = FromRecord(BuiltInRow(13), int32(NMMatchType::RoyalRumble));
	int32 Out = 2, Time = 0;
	if (FParse::Value(Cmd, TEXT("NMRumbleOut="), Out)) { R.RumbleCountOut = FMath::Clamp(Out, 0, 2); }
	if (FParse::Value(Cmd, TEXT("NMTimeCount="), Time)) { R.bTimeCount = Time != 0; }
	int32 Cap = 4;   // -NMCapacity=4..9
	if (FParse::Value(Cmd, TEXT("NMCapacity="), Cap)) { R.RingCapacity = FMath::Clamp(Cap, 4, NM::MaxBodies); }
}

uint32 FNMMatchRules::RuleWordRumble() const
{
	uint32 Rumble = 0;
	if (bRopeBreak) Rumble |= NMRule::RopeBreak;
	if (bPinfall) Rumble |= NMRule::Pinfall;
	if (bTKO) Rumble |= NMRule::TKO;
	if (bDQ) Rumble |= NMRule::DQ;
	if (bSubmission) Rumble |= NMRule::Submission;
	if (Blood == ENMBloodRule::On) Rumble |= NMRule::Blood;
	if (Blood == ENMBloodRule::FirstBlood) Rumble |= NMRule::Blood | NMRule::FirstBlood;
	if (RumbleCountOut == 0) Rumble |= NMRule::InstantRingOut;
	if (RumbleCountOut == 1) Rumble |= NMRule::FallsAnywhere;
	if (bTimeCount) Rumble |= NMRule::TimeCount;
	return Rumble;
}
