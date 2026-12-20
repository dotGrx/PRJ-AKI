// The steel cage match's rules: the cage kind's record (Time Limit and Bloodshed only) and the direct boot's -NMCage=1.

#include "Match/NMMatchRules.h"

#include "Misc/Parse.h"

FNMMatchRules FNMMatchRules::FromRecordCage(const uint8* B, int32 InMatchFlags)
{
	FNMMatchRules R = Ladder(false);
	R.MatchFlags = InMatchFlags;
	R.TimeLimitOption = FMath::Clamp<int32>(B[1], 0, 5);
	R.Blood = B[8] == 0 ? ENMBloodRule::On : ENMBloodRule::Off;
	return R;
}

void FNMMatchRules::SwitchesCage(FNMMatchRules& R, const TCHAR* Cmd)
{
	// -NMCage=1: a steel cage match on a direct boot (no limit, blood Yes); -NMBelt=1 a title
	int32 Belt = 0;
	FParse::Value(Cmd, TEXT("NMBelt="), Belt);
	const int32 Flags = int32(NMMatchType::Single | NMMatchType::Cage | (Belt != 0 ? NMMatchType::Belt : 0u));
	R = FromRecord(BuiltInRow(RuleSetSlotOf(Flags)), Flags);
}
