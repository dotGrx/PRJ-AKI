// The match card (Docs/PRJAKI_MatchCard.md): who is in a match and how each one is presented.

#pragma once

#include "CoreMinimal.h"

class ANMMatchGameMode;
class ANMWrestler;

enum class ENMCardRole : uint8
{
	Wrestler,
	/** A single's second: no entrance or theme of her own. */
	Second
};

struct PRJAKI_API FNMCardEntrant
{
	ENMCardRole Role = ENMCardRole::Wrestler;
	TWeakObjectPtr<ANMWrestler> Body;
	FString Row;
	int32 Costume = 0;
	int32 Slot = -1;
	int32 Theme = 0;
	int32 Tron = 0;
	bool bVPW2 = false;
	/** Unique to this entrant on this card. 0 for a second. */
	int32 ThemeCue = 0;
};

struct PRJAKI_API FNMMatchCard
{
	TArray<FNMCardEntrant> Entrants;
	int32 Belt = -1;
	int32 Arena = 0;

	int32 NumWrestlers() const;
	const FNMCardEntrant* Wrestler(int32 I) const;

	static FNMMatchCard Build(ANMMatchGameMode* GM, const TArray<ANMWrestler*>& Bodies);
};
