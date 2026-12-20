#include "Match/NMMatchRules.h"
#include "Core/NMTypes.h"
#include "Match/NMMatchData.h"

#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	/** DA_NM_MatchRules as the code reads it. A missing asset leaves every row 0 and no limit. */
	struct FRuleTables
	{
		uint8 Rows[15][12] = {};
		int32 Minutes[6] = {};
	};
	const FRuleTables& RuleTables()
	{
		static TNMTableCache<FRuleTables> Cache;
		return Cache.Get([](FRuleTables& T)
		{
			const UNMMatchRulesData* D = UNMMatchRulesData::Get();
			for (int32 R = 0; R < 15; ++R)
			{
				T.Rows[R][0] = uint8(R);
				if (D && D->Presets.IsValidIndex(R))
				{
					const FNMRulePreset& P = D->Presets[R];
					uint8* B = T.Rows[R];
					B[1] = uint8(P.TimeLimit); B[2] = uint8(P.RingOut);
					B[3] = P.bPinfall ? 0 : 1; B[4] = P.bSubmission ? 0 : 1; B[5] = P.bTKO ? 0 : 1; B[6] = P.bRopeBreak ? 0 : 1; B[7] = P.bDQ ? 0 : 1;
					B[8] = uint8(P.Blood); B[9] = P.bInterference ? 0 : 1; B[10] = uint8(P.TagHelpTime); B[11] = P.bRumbleTimeCount ? 0 : 1;
				}
			}
			for (int32 O = 0; D && O < 6 && O < D->TimeLimitMinutes.Num(); ++O)
			{
				T.Minutes[O] = D->TimeLimitMinutes[O];
			}
		});
	}
}

FNMMatchRules FNMMatchRules::FromOptionBytes(const uint8 B[12])
{
	FNMMatchRules R;
	R.TimeLimitOption = FMath::Clamp<int32>(B[1], 0, 5);
	R.RingOut = ENMRingOut(FMath::Clamp<int32>(B[2], 0, 3));
	R.bPinfall = B[3] == 0;
	R.bSubmission = B[4] == 0;
	R.bTKO = B[5] == 0;
	R.bRopeBreak = B[6] == 0;
	R.bDQ = B[7] == 0;
	R.Blood = B[8] == 0 ? ENMBloodRule::On : B[8] == 1 ? ENMBloodRule::FirstBlood : ENMBloodRule::Off;
	R.bInterference = B[9] == 0;
	return R;
}

const uint8* FNMMatchRules::BuiltInRow(int32 Row)
{
	return RuleTables().Rows[FMath::Clamp(Row, 0, 14)];
}

FNMMatchRules FNMMatchRules::FromRecord(const uint8* B, int32 InMatchFlags, int32 NumBytes)
{
	if (uint32(InMatchFlags) & NMMatchType::Ladder)
	{
		return FromRecordLadder(B, InMatchFlags);
	}
	if (uint32(InMatchFlags) & NMMatchType::Cage)
	{
		return FromRecordCage(B, InMatchFlags);
	}
	FNMMatchRules R = FromOptionBytes(B);
	R.MatchFlags = InMatchFlags;
	if (uint32(InMatchFlags) & NMMatchType::Tag)
	{
		ReadRecordTag(R, B);
	}
	if (uint32(InMatchFlags) & NMMatchType::IronMan)
	{
		ReadRecordIronMan(R, B);
	}
	if (uint32(InMatchFlags) & NMMatchType::RoyalRumble)
	{
		ReadRecordRumble(R, B, InMatchFlags, NumBytes);
	}
	if (uint32(InMatchFlags) & NMMatchType::GuestReferee)
	{
		ReadRecordGuestReferee(R);
	}
	if (uint32(InMatchFlags) & (NMMatchType::TripleThreat | NMMatchType::Handicap))
	{
		ReadRecordThreeWay(R);
	}
	return R;
}

int32 FNMMatchRules::RuleSetSlotOf(int32 InMatchFlags)
{
	// func_801337A8
	const uint32 K = uint32(InMatchFlags);
	const int32 Kind = (K & NMMatchType::Tag) ? 1 : (K & NMMatchType::TripleThreat) ? 2 : (K & NMMatchType::Handicap) ? 3 : 0;
	if (K & NMMatchType::RoyalRumble)
	{
		return 13;
	}
	if (K & NMMatchType::Ladder)
	{
		return 5;
	}
	if (K & NMMatchType::Cage)
	{
		return 4;
	}
	if (K & NMMatchType::GuestReferee)
	{
		return Kind == 2 ? 7 : Kind == 3 ? 8 : 6;
	}
	if (K & NMMatchType::IronMan)
	{
		return 9 + Kind;
	}
	return Kind;
}

bool FNMMatchRules::IsDrawRecord(const uint8 B[12], int32 InMatchFlags)
{
	if (uint32(InMatchFlags) & (NMMatchType::Ladder | NMMatchType::Cage | NMMatchType::IronMan))
	{
		return false;
	}
	return B[3] != 0 && B[4] != 0 && B[5] != 0 && B[7] != 0 && B[8] != 1 && B[1] == 5 && B[2] >= 2;
}

FNMMatchRules FNMMatchRules::FromPreset(int32 Index)
{
	return FromOptionBytes(RuleTables().Rows[FMath::Clamp(Index, 0, 14)]);
}

FNMMatchRules FNMMatchRules::Ladder(bool bBelt)
{
	// for a cage or ladder kind only the blood option is read
	FNMMatchRules R;
	R.TimeLimitOption = 5;
	R.RingOut = ENMRingOut::Off;
	R.bPinfall = R.bSubmission = R.bTKO = R.bRopeBreak = R.bDQ = R.bInterference = false;
	R.Blood = ENMBloodRule::On;
	R.MatchFlags = int32(NMMatchType::Single | NMMatchType::Ladder | (bBelt ? NMMatchType::Belt : 0u));
	return R;
}

FNMMatchRules FNMMatchRules::FromCommandLine()
{
	const TCHAR* Cmd = FCommandLine::Get();
	int32 Preset = 0;
	FParse::Value(Cmd, TEXT("NMRules="), Preset);
	FNMMatchRules R = FromPreset(Preset);
	int32 V = 0;
	if (FParse::Value(Cmd, TEXT("NMLadder="), V) && V != 0)
	{
		SwitchesLadder(R, Cmd);
	}
	if (FParse::Value(Cmd, TEXT("NMCage="), V) && V != 0)
	{
		SwitchesCage(R, Cmd);
	}
	FString RefRow;
	if (FParse::Value(Cmd, TEXT("NMRef="), RefRow) && !RefRow.IsEmpty())
	{
		SwitchesGuestReferee(R);
	}
	if (FParse::Value(Cmd, TEXT("NMRumble="), V) && V >= 4)
	{
		SwitchesRumble(R, Cmd);
	}
	if (FParse::Value(Cmd, TEXT("NMIronMan="), V) && V != 0)
	{
		SwitchesIronMan(R);
	}
	if (FParse::Value(Cmd, TEXT("NMTag="), V) && V != 0)
	{
		SwitchesTag(R, Cmd);
	}
	SwitchesThreeWay(R, Cmd, RefRow);
	if (FParse::Value(Cmd, TEXT("NMTimeLimit="), V)) { R.TimeLimitOption = FMath::Clamp(V, 0, R.IsIronMan() ? 4 : 5); }
	if (FParse::Value(Cmd, TEXT("NMRingOut="), V)) { R.RingOut = ENMRingOut(FMath::Clamp(V, 0, 3)); }
	if (FParse::Value(Cmd, TEXT("NMPinfall="), V)) { R.bPinfall = V != 0; }
	if (FParse::Value(Cmd, TEXT("NMSubmission="), V)) { R.bSubmission = V != 0; }
	if (FParse::Value(Cmd, TEXT("NMTKO="), V)) { R.bTKO = V != 0; }
	if (FParse::Value(Cmd, TEXT("NMRopeBreak="), V)) { R.bRopeBreak = V != 0; }
	if (FParse::Value(Cmd, TEXT("NMDQ="), V)) { R.bDQ = V != 0; }
	if (FParse::Value(Cmd, TEXT("NMBlood="), V)) { R.Blood = ENMBloodRule(FMath::Clamp(V, 0, 2)); }
	if (FParse::Value(Cmd, TEXT("NMInterference="), V)) { R.bInterference = V != 0; }
	if (FParse::Value(Cmd, TEXT("NMReplay="), V)) { R.bReplay = V != 0; }
	return R;
}

uint32 FNMMatchRules::RuleWord() const
{
	if (uint32(MatchFlags) & (NMMatchType::Ladder | NMMatchType::Cage))
	{
		return RuleWordLadderOrCage() | uint32(ForcedRuleBits);
	}
	if (IsRoyalRumble())
	{
		return RuleWordRumble() | uint32(ForcedRuleBits);
	}
	// func_80135EE8
	uint32 W = 0;
	if (bInterference) W |= NMRule::Interference;
	if (bRopeBreak) W |= NMRule::RopeBreak;
	if (bPinfall) W |= NMRule::Pinfall;
	if (bTKO) W |= NMRule::TKO;
	if (bDQ) W |= NMRule::DQ;
	if (bSubmission) W |= NMRule::Submission;
	if (Blood == ENMBloodRule::On) W |= NMRule::Blood;
	if (Blood == ENMBloodRule::FirstBlood) W |= NMRule::Blood | NMRule::FirstBlood;
	if (RingOut == ENMRingOut::FallsCountAnywhere) W |= NMRule::FallsAnywhere;
	if (IsIronMan()) W |= NMRule::IronMan;
	if (IsTag() && TagHelpTime >= 5) W |= NMRule::NoTag;
	if (IsHandicap()) W |= NMRule::NoTag;
	return W | uint32(ForcedRuleBits);
}

int32 FNMMatchRules::RingOutCount() const
{
	if (uint32(MatchFlags) & (NMMatchType::Ladder | NMMatchType::Cage | NMMatchType::RoyalRumble))
	{
		return 0;
	}
	return RingOut == ENMRingOut::Count10 ? 10 : RingOut == ENMRingOut::Count20 ? 20 : 0;
}

int32 FNMMatchRules::TimeLimitMinutes() const
{
	if (IsRoyalRumble())
	{
		return 0;
	}
	return RuleTables().Minutes[FMath::Clamp(TimeLimitOption, 0, 5)];
}

FString FNMMatchRules::Describe() const
{
	return FString::Printf(TEXT("%s%s%s%stime %s, ring out %s, pinfall %d, submission %d, TKO %d, rope break %d, DQ %d, blood %d, interference %d (rule word 0x%X)"),
		IsTag() ? *FString::Printf(TEXT("TAG MATCH (help %d: %s), "), TagHelpTime, IsNoTag() ? TEXT("No Tag") : *FString::Printf(TEXT("%d updates"), TagHelpUpdates())) : TEXT(""),
		IsTripleThreat() ? TEXT("TRIPLE THREAT, ") : IsHandicap() ? TEXT("HANDICAP (2 on 1), ") : TEXT(""),
		IsIronMan() ? TEXT("IRONMAN MATCH, ") : TEXT(""), IsLadder() ? (HasBelt() ? TEXT("LADDER MATCH for the belt, ") : TEXT("LADDER MATCH, "))
		: (uint32(MatchFlags) & NMMatchType::Cage) ? TEXT("CAGE MATCH, ") : TEXT(""),
		TimeLimitMinutes() ? *FString::Printf(TEXT("%d min"), TimeLimitMinutes()) : TEXT("none"),
		RingOut == ENMRingOut::Count10 ? TEXT("10") : RingOut == ENMRingOut::Count20 ? TEXT("20") : RingOut == ENMRingOut::FallsCountAnywhere ? TEXT("anywhere") : TEXT("off"),
		bPinfall, bSubmission, bTKO, bRopeBreak, bDQ, int32(Blood), bInterference, RuleWord());
}
