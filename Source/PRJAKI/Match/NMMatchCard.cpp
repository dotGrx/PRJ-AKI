#include "Match/NMMatchCard.h"

#include "Core/NMGameInstance.h"
#include "Match/NMMatchGameMode.h"
#include "Audio/NMMusic.h"
#include "Match/RunIns/NMRunIns.h"
#include "Wrestler/NMWrestler.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMCard, Log, All);

int32 FNMMatchCard::NumWrestlers() const
{
	int32 N = 0;
	for (const FNMCardEntrant& E : Entrants)
	{
		N += E.Role == ENMCardRole::Wrestler ? 1 : 0;
	}
	return N;
}

const FNMCardEntrant* FNMMatchCard::Wrestler(int32 I) const
{
	for (const FNMCardEntrant& E : Entrants)
	{
		if (E.Role == ENMCardRole::Wrestler && I-- == 0)
		{
			return &E;
		}
	}
	return nullptr;
}

FNMMatchCard FNMMatchCard::Build(ANMMatchGameMode* GM, const TArray<ANMWrestler*>& Bodies)
{
	FNMMatchCard Card;
	const UNMGameInstance* GI = UNMGameInstance::Get(GM);
	if (GI)
	{
		Card.Belt = GI->Setup.bActive ? GI->Setup.Belt : -1;
		Card.Arena = GI->Setup.bActive ? GI->Setup.Arena : GI->LastArena;
	}
	UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(GM);
	for (ANMWrestler* W : Bodies)
	{
		if (!W)
		{
			continue;
		}
		FNMCardEntrant& E = Card.Entrants.AddDefaulted_GetRef();
		E.Role = ENMCardRole::Wrestler;
		E.Body = W;
		E.Row = GM->RowOf(W);
		E.Costume = W->GetCostume();
		E.Slot = W->GetSlot();
		UAnimMontage* Walk = nullptr, * Idle = nullptr, * Pose = nullptr, * Taunt = nullptr;
		float Speed = 0.f;
		W->GetEntranceData(Walk, Idle, Pose, Taunt, Speed, E.Tron, E.Theme, E.bVPW2);
		// a new cue restarts his theme even when the same track is playing
		E.ThemeCue = E.Theme && Music ? Music->NewCue() : 0;
	}
	if (const UNMRunIns* RI = GM->GetRunIns())
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			ANMWrestler* S = RI->GetBody(Side);
			if (!S || !S->IsSecond())
			{
				continue;
			}
			FNMCardEntrant& E = Card.Entrants.AddDefaulted_GetRef();
			E.Role = ENMCardRole::Second;
			E.Body = S;
			E.Row = GM->RowOf(S);
			E.Costume = S->GetCostume();
			E.Slot = Side;
		}
	}
	for (int32 I = 0; I < Card.Entrants.Num(); ++I)
	{
		const FNMCardEntrant& E = Card.Entrants[I];
		UE_LOG(LogNMCard, Log, TEXT("NMCARD %d: %s %s (slot %d, Type %d) theme %d cue %d tron %d%s"), I, E.Role == ENMCardRole::Wrestler ? TEXT("wrestler") : TEXT("second"),
			*E.Row, E.Slot, E.Costume + 1, E.Theme, E.ThemeCue, E.Tron, E.bVPW2 ? TEXT(" (VPW2)") : TEXT(""));
	}
	return Card;
}
