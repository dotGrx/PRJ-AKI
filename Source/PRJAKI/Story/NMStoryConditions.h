// Championship mode's branch conditions, as No Mercy's code runs them. A condition word is cut into groups; a group is tested only
// when its bits are not zero, and a row is taken when no tested group failed and at least one was tested.

#pragma once

#include "CoreMinimal.h"
#include "Story/NMStoryData.h"

class UNMStoryChapterNode;
class UNMStoryCondition;

struct PRJAKI_API FNMStoryMatchView
{
	uint32 Kind = 0;
	uint32 Decision = 0;
	int32 WinnerTeam = -1;
	int32 Minutes = 0;
	int32 EndVenue = -1;
	int32 Hits[16] = {};
	int32 WeaponHits[16] = {};
	uint32 EndBits = 0;
	int32 Entrants = 0;
	int32 Eliminations[4] = {};
	int32 SlotId[4] = { -1, -1, -1, -1 };
	int32 Player = 0;
	int32 Rival = 0;
	int32 Choice = 0;
	int32 Completion = 0;
};

namespace NMStoryConditions
{
	constexpr uint32 GroupMasks[5] = { 0x7, 0x3000, 0x70, 0xF00, 0x70000 };

	PRJAKI_API int32 ResultCode(const FNMStoryMatchView& V);
	PRJAKI_API int32 PlayerResult(int32 Result, const FNMStoryMatchView& V);
	PRJAKI_API int32 RivalResult(int32 Result, const FNMStoryMatchView& V);
	PRJAKI_API int32 TestGroup(uint32 Value, int32 Result, const FNMStoryMatchView& V);
	PRJAKI_API int32 TestPlacing(uint32 Value, const FNMStoryMatchView& V);
	PRJAKI_API int32 TestHits(uint32 Value, const FNMStoryMatchView& V);
	PRJAKI_API bool WordHolds(uint32 Word, int32 Result, const FNMStoryMatchView& V);
	PRJAKI_API int32 SelectOutcome(const UNMStoryChapterNode& Chapter, int32 Result, const FNMStoryMatchView& V);
	PRJAKI_API bool ConditionsOf(uint32 Word, UObject* Outer, TArray<TObjectPtr<UNMStoryCondition>>& Out);
}
