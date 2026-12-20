// Shared by the match game mode's files only.

#pragma once

#include "CoreMinimal.h"
#include "Core/NMTypes.h"
#include "Match/Types/RoyalRumble/NMRumble.h"

class UNMRosterData;
class UNMGameInstance;
class UNMArenaData;

DECLARE_LOG_CATEGORY_EXTERN(LogNMMatch, Log, All);

struct FNMStartContext
{
	UNMRosterData* Table = nullptr;
	UNMGameInstance* GI = nullptr;
	TFunction<FString(int32)> KeyOf;                   // CH_<id> without the CH_
	FString P1, P2;
	TArray<FString> RowNames;
	/** No Mercy's single only if the start positions are missing */
	FVector2D Spots[NM::MaxBodies] = { FVector2D(-180.f, -180.f), FVector2D(180.f, 180.f) };
	FString RefRow;
	const UNMArenaData* StartArena = nullptr;
	TArray<FNMRumbleEntrant> RumbleList;
	bool bTagCpu[4] = { false, false, false, false };
	bool bThreeCpu[3] = { false, false, false };
};
