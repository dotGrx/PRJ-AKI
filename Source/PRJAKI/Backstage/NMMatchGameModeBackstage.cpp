// The backstage steps of ANMMatchGameMode's StartPlay and StepMatch.

#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchGameModePrivate.h"
#include "Match/NMReferee.h"
#include "Backstage/NMBackstage.h"
#include "Backstage/NMBackstageMatch.h"
#include "Arena/NMArena.h"
#include "Wrestler/NMWrestler.h"
#include "AI/NMAIController.h"
#include "Core/NMData.h"
#include "Core/NMGameInstance.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void ANMMatchGameMode::StartBackstage(FNMStartContext& Ctx)
{
	UNMGameInstance* GI = Ctx.GI;
	const UNMArenaData*& StartArena = Ctx.StartArena;
	StartArena = ANMWorldSettings::ArenaOf(this);
	{
		int32 ArenaId = bFromFrontEnd ? GI->Setup.Arena : NMArena::Raw;
		FParse::Value(FCommandLine::Get(), TEXT("NMArenaId="), ArenaId);   // -NMArenaId=<0..9>: that arena's stage area on a direct boot
		StartVenue = bFromFrontEnd ? GI->Setup.StartVenue : -1;
		FParse::Value(FCommandLine::Get(), TEXT("NMStartVenue="), StartVenue);
		bDoorsClosed = (bFromFrontEnd && GI->Setup.bDoorsClosed) || FParse::Param(FCommandLine::Get(), TEXT("NMDoorsClosed"));
		Backstage = NewObject<UNMBackstageMatch>(this);
		Backstage->LoadAreas(this, ArenaId);
		if (const ANMBackstageArea* StartArea = StartVenue >= 10 ? Backstage->FindArea(StartVenue) : nullptr)
		{
			NM::SetVenue(StartVenue, StartArea->GetFrame());
			if (StartArea->AreaData)
			{
				StartArena = StartArea->AreaData;
			}
			UE_LOG(LogNMMatch, Log, TEXT("NMMATCH starts in area %d (%s)"), StartVenue, *StartArea->AreaName);
		}
		else
		{
			StartVenue = -1;
		}
	}
}

void ANMMatchGameMode::StartBackstageVenue()
{
	if (Backstage)
	{
		Backstage->Begin(StartVenue, bDoorsClosed);
	}
}

void ANMMatchGameMode::LogBackstage() const
{
	// the NMBS log line
	FString Line;
	for (const ANMWrestler* B : Wrestlers)
	{
		const ENMLocation Loc = B->GetLocationArea();
		Line += FString::Printf(TEXT(" | %d %s %X:%d %s:%d (%.1f,%.1f) %.0f a%d%s"), B->GetSlot(), *B->GetDisplayName(), B->GetAreaState(), B->GetAreaStep(),
			*B->GetAnimName().ToString(), B->GetAnimFrame(), B->GetGroundPos().X, B->GetGroundPos().Y, B->GetFacing(),
			Loc == ENMLocation::Ring ? 1 : Loc == ENMLocation::Apron ? 2 : Loc == ENMLocation::Floor ? 4 : Loc == ENMLocation::Table ? 0x40 : 0x400,
			B->IsHidden() ? TEXT(" hidden") : TEXT(""));
	}
	UE_LOG(LogNMMatch, Log, TEXT("NMBS %d %s lock %d clock %s%s"), MatchFrame, *Backstage->Describe(), Backstage->IsLocked() ? 1 : 0,
		Referee ? *Referee->ClockText() : TEXT("-"), *Line);
}
