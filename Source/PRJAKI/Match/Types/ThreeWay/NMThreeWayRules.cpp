// PRJ AKI - the Triple Threat's and the Handicap's rules (one engine for both): no run-ins, and the direct boot's -NMTriple=1 / -NMHandicap=1

#include "Match/NMMatchRules.h"

#include "Misc/Parse.h"

void FNMMatchRules::ReadRecordThreeWay(FNMMatchRules& R)
{
	// the single's rows without Interference
	R.bInterference = false;
}

void FNMMatchRules::SwitchesThreeWay(FNMMatchRules& R, const TCHAR* Cmd, const FString& RefRow)
{
	// -NMTriple=1 / -NMHandicap=1: a Triple Threat / Handicap on a direct boot, from a new save's rule set for the kind (also with -NMLadder=1, -NMIronMan=1 or -NMRef=<row>)
	int32 Tri = 0, Hc = 0;
	FParse::Value(Cmd, TEXT("NMTriple="), Tri);
	FParse::Value(Cmd, TEXT("NMHandicap="), Hc);
	if (Tri != 0 || Hc != 0)
	{
		int32 Belt = 0, Iron = 0, Lad = 0;
		FParse::Value(Cmd, TEXT("NMBelt="), Belt);
		FParse::Value(Cmd, TEXT("NMIronMan="), Iron);
		FParse::Value(Cmd, TEXT("NMLadder="), Lad);
		const bool bRef = !RefRow.IsEmpty() && !Lad && !Iron;
		const int32 Flags = int32(Hc != 0 ? NMMatchType::Handicap : NMMatchType::TripleThreat) | (Lad ? int32(NMMatchType::Ladder) : 0)
			| (Iron && !Lad ? int32(NMMatchType::IronMan) : 0) | (bRef ? int32(NMMatchType::GuestReferee | 0x800u) : 0) | (Lad && Belt ? int32(NMMatchType::Belt) : 0);
		R = FromRecord(BuiltInRow(RuleSetSlotOf(Flags)), Flags);
	}
}
