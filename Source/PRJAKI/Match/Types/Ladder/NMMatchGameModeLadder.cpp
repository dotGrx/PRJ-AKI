// PRJ AKI - the ladder match's part of the match game mode: the ladder and the prize, set up with the props

#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchGameModePrivate.h"
#include "Arena/NMProps.h"

void ANMMatchGameMode::StartLadder()
{
	if (MatchRules.IsLadder())
	{
		PropManager->SetupLadderMatch(MatchRules.HasBelt());
	}
}
