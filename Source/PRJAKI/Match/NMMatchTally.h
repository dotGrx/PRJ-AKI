// The match's tallies Championship reads. Process-wide: the instant replay never counts, so it changes nothing here.

#pragma once

#include "CoreMinimal.h"
#include "Match/NMMatchFacts.h"

class ANMWrestler;

namespace NMTally
{
	PRJAKI_API void BeginMatch();
	PRJAKI_API void ClearSlot(int32 Slot);
	PRJAKI_API void CountHit(const ANMWrestler* Attacker, const ANMWrestler* Victim, int32 Kind);
	PRJAKI_API void AddEndBits(int32 Bits);
	PRJAKI_API void NoteDecision(int32 Venue, int32 Minutes, int32 Seconds, int32 Bits);
	PRJAKI_API bool IsDecided();
	PRJAKI_API const FNMMatchFacts& Get();
	PRJAKI_API int32 DecisionMinutes();
	PRJAKI_API int32 DecisionSeconds();
	PRJAKI_API FString Describe(const FNMMatchFacts& F);
}
