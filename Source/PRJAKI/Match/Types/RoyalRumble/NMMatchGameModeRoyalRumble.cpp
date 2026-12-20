// The Royal Rumble's part of the match game mode.

#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchGameModePrivate.h"
#include "Match/NMReferee.h"
#include "Match/NMHighlightReel.h"
#include "Match/NMMatchTally.h"
#include "Match/Types/RoyalRumble/NMRumble.h"
#include "Arena/NMArena.h"
#include "Arena/NMProps.h"
#include "Arena/NMRingActor.h"
#include "Audio/NMMusic.h"
#include "Camera/NMMatchCamera.h"
#include "FrontEnd/NMFrontEnd.h"
#include "FX/NMBloodSweat.h"
#include "FX/NMMatchFX.h"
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

void ANMMatchGameMode::StartRumble(FNMStartContext& Ctx)
{
	UNMRosterData* Table = Ctx.Table;
	UNMGameInstance* GI = Ctx.GI;
	const TFunction<FString(int32)>& KeyOf = Ctx.KeyOf;
	TArray<FString>& RowNames = Ctx.RowNames;
	TArray<FNMRumbleEntrant>& RumbleList = Ctx.RumbleList;
	bRumble = MatchRules.IsRoyalRumble();
	if (bRumble)
	{
		TArray<FString> Rows;
		TArray<int32> Costumes;
		if (bFromFrontEnd && GI->Setup.EntrantRows.Num() >= GI->Setup.EntrantCount)
		{
			Rows = GI->Setup.EntrantRows;
			Costumes = GI->Setup.EntrantCostumes;
		}
		else
		{
			// -NMRumble=<n> entrants, -NMEntrants=<row>,<row>,... names them in order; the rest are drawn at random.
			int32 Want = 4;
			FParse::Value(FCommandLine::Get(), TEXT("NMRumble="), Want);
			FString Named;
			if (FParse::Value(FCommandLine::Get(), TEXT("NMEntrants="), Named, false))
			{
				Named.ParseIntoArray(Rows, TEXT(","));
			}
			if (bFromFrontEnd)
			{
				Want = GI->Setup.EntrantCount;
				Rows = GI->Setup.EntrantRows;
				Costumes = GI->Setup.EntrantCostumes;
			}
			Want = FMath::Clamp(Want, 4, 40);
			TArray<FString> Pool;
			for (int32 I = 0; I < Table->Wrestlers.Num(); ++I)
			{
				const UNMWrestlerData* D = Table->FindWrestler(KeyOf(I));
				if (D && D->Moveset && D->Attributes.HasBody())
				{
					Pool.Add(KeyOf(I));
				}
			}
			FRandomStream Draw(FParse::Param(FCommandLine::Get(), TEXT("NMLog")) ? 12345 : int32(FPlatformTime::Cycles()));
			int32 Round = 0;
			while (Rows.Num() < Want && Pool.Num() > 0)
			{
				TArray<FString> Bag = Pool;
				while (Bag.Num() > 0 && Rows.Num() < Want)
				{
					const int32 Pick = Draw.RandRange(0, Bag.Num() - 1);
					if (Round > 0 || !Rows.Contains(Bag[Pick]))
					{
						Rows.Add(Bag[Pick]);
					}
					Bag.RemoveAt(Pick);
				}
				++Round;
			}
			Rows.SetNum(FMath::Min(Rows.Num(), Want));
		}
		TMap<FString, int32> Seen;
		for (int32 I = 0; I < Rows.Num(); ++I)
		{
			const UNMWrestlerData* EData = Table->FindWrestler(Rows[I]);
			if (!EData || !EData->Moveset || !EData->Attributes.HasBody())
			{
				UE_LOG(LogNMMatch, Error, TEXT("NMMATCH Royal Rumble entrant %s has no body or moveset: he is left out"), *Rows[I]);
				continue;
			}
			FNMRumbleEntrant E;
			E.Row = Rows[I];
			int32& Times = Seen.FindOrAdd(Rows[I]);
			E.Costume = Costumes.IsValidIndex(I) ? Costumes[I] : (Times & 3);
			++Times;
			RumbleList.Add(E);
		}
		if (RumbleList.Num() < 4)
		{
			UE_LOG(LogNMMatch, Error, TEXT("NMMATCH a Royal Rumble needs four entrants with bodies: a plain single instead"));
			bRumble = false;
			MatchRules.MatchFlags = int32(NMMatchType::Single);
		}
		// -NMTeams=a,b,c,d: a Team Battle on a direct boot (with -NMRumble=<their sum>).
		for (int32 T = 0; T < 4; ++T)
		{
			RumbleTeams[T] = bFromFrontEnd ? FMath::Max(0, GI->Setup.TeamSize[T]) : 0;
		}
		{
			FString TeamList;
			TArray<FString> Sizes;
			if (FParse::Value(FCommandLine::Get(), TEXT("NMTeams="), TeamList, false) && TeamList.ParseIntoArray(Sizes, TEXT(",")) == 4)
			{
				for (int32 T = 0; T < 4; ++T)
				{
					RumbleTeams[T] = FMath::Max(0, FCString::Atoi(*Sizes[T]));
				}
			}
		}
		if (RumbleTeams[0] != 0 && (!bRumble || RumbleTeams[1] < 1 || RumbleTeams[2] < 1 || RumbleTeams[3] < 1
			|| RumbleTeams[0] + RumbleTeams[1] + RumbleTeams[2] + RumbleTeams[3] != RumbleList.Num()))
		{
			UE_LOG(LogNMMatch, Error, TEXT("NMMATCH Team Battle: the team sizes %d %d %d %d do not make %d entrants: a plain Royal Rumble instead"), RumbleTeams[0], RumbleTeams[1],
				RumbleTeams[2], RumbleTeams[3], RumbleList.Num());
			RumbleTeams[0] = RumbleTeams[1] = RumbleTeams[2] = RumbleTeams[3] = 0;
		}
		if (!bRumble || RumbleTeams[0] == 0)
		{
			RumbleTeams[0] = RumbleTeams[1] = RumbleTeams[2] = RumbleTeams[3] = 0;
			MatchRules.MatchFlags &= ~int32(NMMatchType::TeamBattle);
		}
		else
		{
			MatchRules.MatchFlags |= int32(NMMatchType::TeamBattle);
		}
		RumbleSlots = RumbleTeams[0] != 0 ? 4 : FMath::Clamp(MatchRules.RingCapacity, 4, FMath::Min(NM::MaxBodies, FMath::Max(4, RumbleList.Num())));
		if (bRumble && GI)
		{
			GI->Setup.bRumbleResult = false;
		}
	}
	if (bRumble)
	{
		RowNames.Reset();
		for (int32 I = 0; I < RumbleSlots; ++I)
		{
			const int32 First = UNMRumble::StartIndex(I, RumbleTeams);
			RowNames.Add(RumbleList[First].Row);
			SpawnedRow[I] = RumbleList[First].Row;
		}
		// -NMCPU<slot + 1> leaves a slot with a pad script to the CPU.
		int32 HighPad = 0;
		for (int32 I = 0; I < RumbleSlots; ++I)
		{
			const bool bCpuSwitch = FParse::Param(FCommandLine::Get(), *FString::Printf(TEXT("NMCPU%d"), I + 1));
			MenuPad[I] = bFromFrontEnd ? (I < 4 ? FMath::Clamp(GI->Setup.Controller[I], 0, 4) : 0) : bCpuSwitch ? 0 : (I == 0 || (I < 4 && Scripts[I].Num() > 0)) ? I + 1 : 0;
			HighPad = FMath::Max(HighPad, MenuPad[I]);
		}
		int32 Spare = HighPad + 1;
		int32 AnyHuman = 0;
		for (int32 I = 0; I < RumbleSlots; ++I)
		{
			BoundPad[I] = MenuPad[I] != 0 ? MenuPad[I] : Spare++;
			SlotController[I] = BoundPad[I];
			AnyHuman += MenuPad[I] != 0 ? 1 : 0;
		}
		// The pause belongs to the human slots chosen in the menus; a Z + C toggle does not move it.
		for (int32 I = 0; I < RumbleSlots; ++I)
		{
			bPauseRight[I] = (AnyHuman == 0 && BoundPad[I] <= 4) || MenuPad[I] != 0;
		}
		int32 Players = 1;
		for (int32 I = 0; I < RumbleSlots; ++I)
		{
			Players = FMath::Max(Players, FMath::Min(BoundPad[I], 4));
		}
		if (Players > 1 && GetGameInstance() && GetGameInstance()->GetGameViewportClient())
		{
			GetGameInstance()->GetGameViewportClient()->SetForceDisableSplitscreen(true);
		}
		for (int32 P = 1; P < Players; ++P)
		{
			if (!UGameplayStatics::GetPlayerController(this, P))
			{
				UGameplayStatics::CreatePlayer(this, P, true);
			}
		}
		bP2Human = false;
		FString PadList, BoundList;
		for (int32 I = 0; I < RumbleSlots; ++I)
		{
			PadList += FString::Printf(TEXT(" %d"), MenuPad[I]);
			BoundList += FString::Printf(TEXT(" %d"), BoundPad[I]);
		}
		UE_LOG(LogNMMatch, Log, TEXT("NMMATCH Royal Rumble controllers: %d slots, menu pads%s, bound%s"), RumbleSlots, *PadList, *BoundList);
	}
}

void ANMMatchGameMode::StartRumbleBodies(FNMStartContext& Ctx)
{
	UNMRosterData* Table = Ctx.Table;
	TArray<FString>& RowNames = Ctx.RowNames;
	TArray<FNMRumbleEntrant>& RumbleList = Ctx.RumbleList;
	if (bRumble)
	{
		TArray<ANMWrestler*> All;
		for (int32 I = 0; I < RumbleSlots; ++I)
		{
			Wrestlers[I]->SetOpponent(Wrestlers[UNMRumble::StartTarget(I, RumbleSlots)]);
			Wrestlers[I]->SetEntrantIndex(UNMRumble::StartIndex(I, RumbleTeams));
			Wrestlers[I]->PreloadMoveAnims();
			RumbleList[UNMRumble::StartIndex(I, RumbleTeams)].Actor = Wrestlers[I];
			All.Add(Wrestlers[I]);
		}
		for (ANMWrestler* B : Wrestlers)
		{
			B->SetBodies(All);
		}
		for (int32 I = 0; I < RumbleList.Num(); ++I)
		{
			if (RumbleList[I].Actor)
			{
				continue;
			}
			const UNMWrestlerData* EData = Table->FindWrestler(RumbleList[I].Row);
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ANMWrestler* W = GetWorld()->SpawnActor<ANMWrestler>(ANMWrestler::StaticClass(), FTransform::Identity, Params);
			W->SetRing(Rings[0]);
			NM::FRingScope SpawnScope(W->GetRing());
			W->SetCostumeOverride(RumbleList[I].Costume);
			W->InitWrestler(EData, Config, FVector2D(0.f, 3000.f), -90.f, 7);
			W->TickMeshAfter(this);
			W->SetInMatch(false);
			W->SetActorHiddenInGame(true);
			RumbleList[I].Actor = W;
		}
		UE_LOG(LogNMMatch, Log, TEXT("NMMATCH Royal Rumble%s: %d entrants, %d in the ring at once; %s start"), RumbleTeams[0] ? TEXT(" (Team Battle)") : TEXT(""), RumbleList.Num(),
			RumbleSlots, *FString::Join(RowNames, TEXT(", ")));
	}
}

void ANMMatchGameMode::StartRumbleReferee(FNMStartContext& Ctx)
{
	UNMGameInstance* GI = Ctx.GI;
	TArray<FNMRumbleEntrant>& RumbleList = Ctx.RumbleList;
	if (bRumble)
	{
		for (int32 I = 2; I < RumbleSlots; ++I)
		{
			Referee->AddWrestler(Wrestlers[I]);
		}
		const UNMArenaData* RumbleArena = ANMWorldSettings::ArenaOf(this);
		int32 CamSwitch = -1;   // -NMEntrantCam=0|1
		const bool bOption = FParse::Value(FCommandLine::Get(), TEXT("NMEntrantCam="), CamSwitch) ? CamSwitch != 0 : (!GI || GI->Options.EntrantCamera == 0);
		const bool bArena = !RumbleArena || RumbleArena->bRumbleEntrantCamera;
		Rumble = NewObject<UNMRumble>(this);
		Rumble->Setup(this, RumbleList, RumbleTeams, (MatchRules.RuleWord() & NMRule::TimeCount) != 0, bOption && bArena, RumbleArena ? RumbleArena->RumbleEntryDistance : 2450.f,
			RumbleSlots);
		Referee->SetRumble(Rumble);
	}
}

void ANMMatchGameMode::LogRumble() const
{
	FString Line;
	for (int32 i = 0; i < Wrestlers.Num(); ++i)
	{
		const ANMWrestler* B = Wrestlers[i];
		const ENMLocation Loc = B->GetLocationArea();
		Line += FString::Printf(TEXT(" | %d %s %s %s:%d (%.0f,%.0f) a%d%s%s e%d t%d"), i, *B->GetDisplayName(), *UEnum::GetValueAsString(B->GetFighterState()).RightChop(10),
			*B->GetAnimName().ToString(), B->GetAnimFrame(), B->GetGroundPos().X, B->GetGroundPos().Y, Loc == ENMLocation::Ring ? 1 : Loc == ENMLocation::Apron ? 2 : 4,
			B->IsLost() ? TEXT(" L") : TEXT(""), B->IsRumblePending() ? TEXT(" P") : TEXT(""), B->GetEntryStep(), B->GetOpponent() ? B->GetOpponent()->GetSlot() : -1);
	}
	UE_LOG(LogNMMatch, Log, TEXT("NMRB %d%s | left %d lock %d freeze %d"), MatchFrame, *Line, Rumble->Remaining(), Rumble->GetLockSlot(), Rumble->IsFrozen() ? 1 : 0);
}

void ANMMatchGameMode::RumbleToggle(int32 Slot)
{
	// Z with any C button hands the slot between human and CPU at any time; never in a Championship Royal Rumble.
	const FNMPadFrame& Raw = RumbleRaw[Slot];
	if (!Rumble || !RumbleAI[Slot] || !(Raw.Pressed & int32(ENMButton::Z)) || !(Raw.Held & 0xF) || MatchRules.IsStory())
	{
		return;
	}
	const bool bToCpu = CpuControllers[Slot] == nullptr;
	if (bToCpu)
	{
		RumbleAI[Slot]->ResumeCpu();
		CpuControllers[Slot] = RumbleAI[Slot];
	}
	else
	{
		CpuControllers[Slot] = nullptr;
	}
	if (Referee)
	{
		Referee->SetCpuSlot(Slot, bToCpu);
	}
	Rumble->Mark(Slot, bToCpu);
	UE_LOG(LogNMMatch, Log, TEXT("NMRUMBLE Z + C on controller %d at NMF %d: slot %d (%s) is now %s"), BoundPad[Slot], MatchFrame, Slot,
		Wrestlers.IsValidIndex(Slot) ? *Wrestlers[Slot]->GetDisplayName() : TEXT("?"), bToCpu ? TEXT("the CPU's") : TEXT("a human's"));
}

int32 ANMMatchGameMode::VictoryMusic() const
{
	const int32 Winner = Referee ? Referee->GetWinnerIndex() : -1;
	if (!Wrestlers.IsValidIndex(Winner))
	{
		const int32 None[2] = { 0, 0 };
		return UNMMusicSubsystem::VictoryMusicId(0, None);
	}
	const int32 Theme[2] = { UNMMusicSubsystem::MusicIdOf(Wrestlers[Winner]->GetRow(), Wrestlers[Winner]->GetCostume()), 0 };
	return UNMMusicSubsystem::VictoryMusicId(1, Theme);
}

bool ANMMatchGameMode::RumbleHolds(int32 Slot) const
{
	if (!Rumble || !Wrestlers.IsValidIndex(Slot))
	{
		return false;
	}
	const ANMWrestler* W = Wrestlers[Slot];
	return Rumble->IsFrozen() || W->IsRumblePending() || W->GetEntryStep() >= 0;
}

void ANMMatchGameMode::SwapEntrant(int32 Slot, ANMWrestler* New, int32 EntrantIndex)
{
	if (!Wrestlers.IsValidIndex(Slot) || !New)
	{
		return;
	}
	ANMWrestler* Old = Wrestlers[Slot];
	New->SetRing(Old->GetRing());
	New->BeginAsEntrant(Slot, EntrantIndex, Old->GetOpponent());
	NMTally::ClearSlot(Slot);
	Wrestlers[Slot] = New;
	SpawnedRow[Slot] = Rumble && Rumble->GetEntrant(EntrantIndex) ? Rumble->GetEntrant(EntrantIndex)->Row : SpawnedRow[Slot];
	Old->Retire();
	Retired.Add(Old);
	for (ANMWrestler* W : Wrestlers)
	{
		if (W->GetOpponent() == Old)
		{
			W->SetOpponent(New);
		}
	}
	RebindBodies();
	if (ANMAIController* SlotAI = RumbleAI[Slot] ? RumbleAI[Slot].Get() : CpuControllers[Slot].Get())
	{
		SlotAI->SetupCpu(New, New->GetOpponent(), GetEntrantCpuLevel(EntrantIndex), uint32(CpuSeed + Slot * 7919 + EntrantIndex * 104729));
	}
	if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(this))
	{
		Music->Preload(New->GetRow(), New->GetCostume());
	}
	UE_LOG(LogNMMatch, Log, TEXT("NMMATCH Royal Rumble: slot %d is now %s (entrant %d), target %s"), Slot, *New->GetDisplayName(), EntrantIndex + 1,
		New->GetOpponent() ? *New->GetOpponent()->GetDisplayName() : TEXT("none"));
}

void ANMMatchGameMode::RebindBodies()
{
	TArray<ANMWrestler*> All;
	for (ANMWrestler* W : Wrestlers)
	{
		All.Add(W);
	}
	for (ANMWrestler* W : Wrestlers)
	{
		W->SetBodies(All);
	}
	if (PropManager)
	{
		PropManager->SetWrestlers(All);
	}
	if (MatchFX)
	{
		MatchFX->SetWrestlers(All);
	}
	if (BloodSweat)
	{
		BloodSweat->SetWrestlers(All);
	}
	if (MatchCamera)
	{
		MatchCamera->SetWrestlers(All);
	}
	if (Reel)
	{
		Reel->SetWrestlers(All);
	}
	if (Referee)
	{
		for (int32 I = 0; I < Wrestlers.Num(); ++I)
		{
			Referee->ReplaceWrestler(I, Wrestlers[I]);
		}
	}
}

int32 ANMMatchGameMode::RosterIdOf(const ANMWrestler* W) const
{
	for (int32 I = 0; I < Wrestlers.Num(); ++I)
	{
		if (Wrestlers[I] == W)
		{
			return ANMFrontEndGameMode::IdOfRow(SpawnedRow[I]);
		}
	}
	if (Rumble)
	{
		for (int32 I = 0; I < Rumble->GetCount(); ++I)
		{
			if (const FNMRumbleEntrant* E = Rumble->GetEntrant(I); E && E->Actor == W)
			{
				return ANMFrontEndGameMode::IdOfRow(E->Row);
			}
		}
	}
	return 0;
}

bool ANMMatchGameMode::IsEntrantCameraAllowedByArena() const
{
	const UNMArenaData* Arena = ANMWorldSettings::ArenaOf(this);
	return !Arena || Arena->bRumbleEntrantCamera;
}

bool ANMMatchGameMode::IsEntrantCameraOn() const
{
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	return !GI || GI->Options.EntrantCamera == 0;
}

void ANMMatchGameMode::SetEntrantCameraOn(bool bOn)
{
	if (UNMGameInstance* GI = UNMGameInstance::Get(this))
	{
		GI->Options.EntrantCamera = bOn ? 0 : 1;
		GI->WriteSave();
	}
	if (Rumble)
	{
		Rumble->SetEntrantCamera(bOn && IsEntrantCameraAllowedByArena());
	}
}
