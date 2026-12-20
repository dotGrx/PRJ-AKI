// The match's events as the crowd and commentary hear them (Docs/PRJAKI_CrowdSound.md).

#pragma once

#include "CoreMinimal.h"

class ANMWrestler;

enum class ENMMatchEvent : uint8
{
	MatchStart,
	MatchEnd,           // Value = the decision word
	PinStart,           // Value 1 in the ring, 0 outside
	PinCount,           // Value = the count
	KickOut,            // Value = the count reached
	SubmissionHold,
	SubmissionEscape,
	Special,
	SpecialMove,        // Value 1 starts, 0 ends
	Reversal,
	RingOut,            // Value 1 out, 0 back in
	VictoryScene,
	MatchOutro,         // Value = fade updates
};

struct FNMMatchEvent
{
	ENMMatchEvent Type = ENMMatchEvent::MatchStart;
	ANMWrestler* Who = nullptr;
	ANMWrestler* Other = nullptr;
	int32 Value = 0;
	int32 Frame = 0;

	static const TCHAR* Name(ENMMatchEvent T)
	{
		static const TCHAR* Names[] = { TEXT("MatchStart"), TEXT("MatchEnd"), TEXT("PinStart"), TEXT("PinCount"), TEXT("KickOut"), TEXT("SubmissionHold"),
			TEXT("SubmissionEscape"), TEXT("Special"), TEXT("SpecialMove"), TEXT("Reversal"), TEXT("RingOut"), TEXT("VictoryScene"), TEXT("MatchOutro") };
		return Names[FMath::Clamp(int32(T), 0, int32(UE_ARRAY_COUNT(Names)) - 1)];
	}
};
