// No Mercy's raw story tables, for the editor checks only.

#pragma once

#include "CoreMinimal.h"

namespace NMStoryRaw
{
	bool Load();
	/** -1 unknown. */
	int32 RowOf(int32 Chapter, int32 OutcomeIndex);
	TArray<int32> RowsOf(int32 Chapter);
	uint32 WordOfRow(int32 Row, bool* bOutDefault = nullptr);
}
