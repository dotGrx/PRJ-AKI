
#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchGameModePrivate.h"
#include "Match/Types/Cage/NMCage.h"
#include "Arena/NMRingActor.h"
#include "Engine/World.h"

void ANMMatchGameMode::StartCage()
{
	NMCage::SetupMatch(GetWorld(), Rings.Num() > 0 ? Rings[0].Get() : nullptr, MatchRules.IsCage());
}
