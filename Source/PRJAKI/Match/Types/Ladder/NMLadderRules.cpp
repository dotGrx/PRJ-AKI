// PRJ AKI - the ladder match's rules: a ladder kind's record (only Time Limit and Bloodshed are read), -NMLadder=1, and the rule word

#include "Match/NMMatchRules.h"

#include "Misc/Parse.h"

FNMMatchRules FNMMatchRules::FromRecordLadder(const uint8* B, int32 InMatchFlags)
{
	// func_80135EE8: a cage or ladder kind skips every option but Bloodshed
	FNMMatchRules R = Ladder((uint32(InMatchFlags) & NMMatchType::Belt) != 0);
	if (uint32(InMatchFlags) & NMMatchType::Tag)
	{
		R.MatchFlags = (R.MatchFlags & ~int32(NMMatchType::Single)) | int32(NMMatchType::Tag);
		R.TagHelpTime = 5;
	}
	// Ladder: Triple Threat and Ladder
	const int32 Three = InMatchFlags & int32(NMMatchType::TripleThreat | NMMatchType::Handicap);
	if (Three)
	{
		R.MatchFlags = (R.MatchFlags & ~int32(NMMatchType::Single)) | Three;
	}
	R.TimeLimitOption = FMath::Clamp<int32>(B[1], 0, 5);
	R.Blood = B[8] == 0 ? ENMBloodRule::On : ENMBloodRule::Off;
	return R;
}

void FNMMatchRules::SwitchesLadder(FNMMatchRules& R, const TCHAR* Cmd)
{
	int32 Belt = 0;
	FParse::Value(Cmd, TEXT("NMBelt="), Belt);
	R = Ladder(Belt != 0);
}

uint32 FNMMatchRules::RuleWordLadderOrCage() const
{
	// func_80135EE8: only Bloodshed counts for a cage or ladder kind; Tag and Handicap also get No Tag
	return (Blood == ENMBloodRule::On ? NMRule::Blood : 0u) | (IsTag() || IsHandicap() ? NMRule::NoTag : 0u);
}
