// The tag team match's rules: Tag Help Time, no run-ins, and the direct boot's -NMTag=1 / -NMTagHelp.

#include "Match/NMMatchRules.h"

#include "Misc/Parse.h"

void FNMMatchRules::ReadRecordTag(FNMMatchRules& R, const uint8* B)
{
	R.TagHelpTime = FMath::Clamp<int32>(B[10], 0, 5);
	R.bInterference = false;
}

void FNMMatchRules::SwitchesTag(FNMMatchRules& R, const TCHAR* Cmd)
{
	// -NMTag=1: a tag match on a direct boot (with -NMLadder=1 Ladder: Tag, with -NMIronMan=1 Ironman: Tag).
	int32 Belt = 0, Iron = 0, Lad = 0;
	FParse::Value(Cmd, TEXT("NMBelt="), Belt);
	FParse::Value(Cmd, TEXT("NMIronMan="), Iron);
	FParse::Value(Cmd, TEXT("NMLadder="), Lad);
	const int32 Flags = int32(NMMatchType::Tag) | (Lad ? int32(NMMatchType::Ladder) : 0) | (Iron ? int32(NMMatchType::IronMan) : 0) | (Lad && Belt ? int32(NMMatchType::Belt) : 0);
	R = FromRecord(BuiltInRow(Lad ? 5 : Iron ? 10 : 1), Flags);
	int32 Help = 0;
	if (!Lad && FParse::Value(Cmd, TEXT("NMTagHelp="), Help)) { R.TagHelpTime = FMath::Clamp(Help, 0, 5); }
}

int32 FNMMatchRules::TagHelpUpdates() const
{
	static const int32 Index[6] = { 1, 2, 3, 4, 7, 0 };
	static const int32 Limit[8] = { 0, 150, 300, 600, 900, 1200, 1500, 1800 };
	return IsNoTag() ? 0 : Limit[Index[FMath::Clamp(TagHelpTime, 0, 5)]];
}
