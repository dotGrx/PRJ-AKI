// A single's second and run-ins in the match game mode (Docs/PRJAKI_RunIns.md).

#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchGameModePrivate.h"
#include "Match/NMReferee.h"
#include "Match/RunIns/NMRunIns.h"
#include "Arena/NMRingActor.h"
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

void ANMMatchGameMode::StartRunIns(FNMStartContext& Ctx)
{
	// built now with the others, so nothing loads after the bell
	UNMRosterData* Table = Ctx.Table;
	UNMGameInstance* GI = Ctx.GI;
	TArray<FString>& RowNames = Ctx.RowNames;
	FString StoryRows[2];
	int32 StoryCostume[2] = { 0, 0 };
	int32 StoryPad[2] = { 0, 0 };
	if (bStory)
	{
		for (int32 Side = 0; Side < 2 && bStorySetup && GI; ++Side)
		{
			StoryRows[Side] = GI->Setup.Row[2 + Side];
			StoryCostume[Side] = GI->Setup.Costume[2 + Side] & 3;
			StoryPad[Side] = FMath::Clamp(GI->Setup.Controller[2 + Side], 0, 4);
		}
		FString Forced;   // -NMRunIns=<row>,<row>, -NMRunInPads=<pad>,<pad>
		TArray<FString> ForcedRows;
		if (FParse::Value(FCommandLine::Get(), TEXT("NMRunIns="), Forced, false) && Forced.ParseIntoArray(ForcedRows, TEXT(",")) > 0)
		{
			for (int32 Side = 0; Side < 2 && Side < ForcedRows.Num(); ++Side)
			{
				StoryRows[Side] = ForcedRows[Side] == TEXT("-") ? FString() : ForcedRows[Side];
			}
		}
		TArray<FString> PadParts;
		if (FParse::Value(FCommandLine::Get(), TEXT("NMRunInPads="), Forced, false) && Forced.ParseIntoArray(PadParts, TEXT(",")) > 0)
		{
			for (int32 Side = 0; Side < 2 && Side < PadParts.Num(); ++Side)
			{
				StoryPad[Side] = FMath::Clamp(FCString::Atoi(*PadParts[Side]), 0, 4);
			}
		}
	}
	const bool bSingleKind = !bRumble && !bGuestRef && (uint32(MatchRules.MatchFlags) & (NMMatchType::Single | NMMatchType::Cage)) == NMMatchType::Single;
	const bool bHandicapRunIn = bStory && bThree && bHandicap && !bGuestRef && !StoryRows[1].IsEmpty();
	if (bSingleKind || bHandicapRunIn)
	{
		const FString Rows[2] = { RowNames[0], RowNames[1] };
		UNMRunIns::FPick Picks[2];
		if (bStory)
		{
			for (int32 Side = bHandicapRunIn ? 1 : 0; Side < 2; ++Side)
			{
				const UNMWrestlerData* D = StoryRows[Side].IsEmpty() ? nullptr : Table->FindWrestler(StoryRows[Side]);
				if (D && D->Moveset && D->Attributes.HasBody())
				{
					Picks[Side] = { StoryRows[Side], StoryCostume[Side], 2 };
				}
				else if (!StoryRows[Side].IsEmpty())
				{
					UE_LOG(LogNMMatch, Error, TEXT("NMSTORY slot %d: %s has no body or moveset: the slot stays empty"), 2 + Side, *StoryRows[Side]);
				}
			}
		}
		else
		{
			UNMRunIns::Choose(Table, Rows, (MatchRules.RuleWord() & NMRule::Interference) != 0, Picks);
		}
		static const FVector2D SecondSpot[2] = { FVector2D(-180.f, -350.f), FVector2D(180.f, 350.f) };   // D_80146460
		ANMWrestler* Men[2] = { Wrestlers[0].Get(), Wrestlers[1].Get() };
		ANMWrestler* Sides[2] = { nullptr, nullptr };
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const UNMRunIns::FPick& P = Picks[Side];
			const UNMWrestlerData* SData = P.Role != 0 ? Table->FindWrestler(P.Row) : nullptr;
			if (!SData)
			{
				continue;
			}
			const bool bSecond = P.Role == 1;
			ANMWrestler* Target = bHandicapRunIn ? Wrestlers[0].Get() : Men[bSecond ? Side : Side ^ 1];
			const FNMStartSpot* Data = StartData ? StartData->Find(3 + Side, bSecond ? ENMStartRole::Second : ENMStartRole::RunIn) : nullptr;
			const FVector2D Spot = Data ? Data->Position : bSecond ? SecondSpot[Side] : FVector2D(0.f, 1500.f);
			const FVector2D To = Target->GetGroundPos() - Spot;
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ANMWrestler* W = GetWorld()->SpawnActor<ANMWrestler>(ANMWrestler::StaticClass(), FTransform::Identity, Params);
			W->SetRing(Rings[0]);
			NM::FRingScope SpawnScope(W->GetRing());
			W->SetCostumeOverride(P.Costume);
			W->InitWrestler(SData, Config, Spot, FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)), 2 + Side);
			W->TickMeshAfter(this);
			FNMAISense::DevPlace(W, TEXT("floor"));
			W->SetOpponent(Target);
			W->SetSideRole(P.Role);
			if (bHandicapRunIn)
			{
				W->SetTagTeam(Wrestlers[2].Get(), false);
			}
			Wrestlers.Add(W);
			W->PreloadMoveAnims();
			const int32 Index = Wrestlers.Num() - 1;
			SpawnedRow[Index] = P.Row;
			Sides[Side] = W;
			if (bStory && StoryPad[Side] > 0 && Index < NM::MaxBodies)
			{
				SlotController[Index] = MenuPad[Index] = BoundPad[Index] = StoryPad[Side];
				bSideHuman[Index] = true;
			}
			UE_LOG(LogNMMatch, Log, TEXT("NMMATCH slot %d (side %d): %s, Type %d, %s%s"), 2 + Side, bHandicapRunIn ? 2 : Side, *P.Row, P.Costume + 1,
				bSecond ? TEXT("the second, at ringside") : TEXT("a run-in, off stage"),
				Index < NM::MaxBodies && bSideHuman[Index] ? *FString::Printf(TEXT(", on controller %d"), SlotController[Index]) : TEXT(""));
		}
		if (Sides[0] || Sides[1])
		{
			bSideBodies = true;
			TArray<ANMWrestler*> All;
			for (ANMWrestler* B : Wrestlers)
			{
				All.Add(B);
			}
			for (ANMWrestler* B : Wrestlers)
			{
				B->SetBodies(All);
			}
			RunIns = NewObject<UNMRunIns>(this);
			if (bHandicapRunIn)
			{
				ANMWrestler* NoSides[2] = { nullptr, nullptr };
				RunIns->Setup(this, nullptr, Men, NoSides);
				RunIns->SetHandicapSide(Wrestlers[2].Get(), Sides[1]);
			}
			else
			{
				RunIns->Setup(this, nullptr, Men, Sides);
			}
		}
	}
}

void ANMMatchGameMode::LogRunIns() const
{
	// NMRI: every body's slot, state, area, role, target and health
	FString Line;
	for (int32 Bi = 0; Bi < Wrestlers.Num(); ++Bi)
	{
		const ANMWrestler* B = Wrestlers[Bi];
		const ENMLocation Loc = B->GetLocationArea();
		const ANMAIController* BAI = CpuControllers[Bi];
		const TCHAR* SideTag = B->IsSecond() ? TEXT(" S") : B->IsRunIn() ? (B->IsOffStage() ? TEXT(" RO") : B->IsRunInActive() ? TEXT(" R+") : TEXT(" R")) : TEXT("");
		Line += FString::Printf(TEXT(" | %d %s %s %s:%d (%.0f,%.0f) a%d%s%s e%d t%d h%.0f/%.0f"), B->GetSlot(), *B->GetDisplayName(),
			*UEnum::GetValueAsString(B->GetFighterState()).RightChop(10), *B->GetAnimName().ToString(), B->GetAnimFrame(), B->GetGroundPos().X,
			B->GetGroundPos().Y, Loc == ENMLocation::Ring ? 1 : Loc == ENMLocation::Apron ? 2 : 4, SideTag, B->IsHidden() ? TEXT(" hidden") : TEXT(""), B->GetEntryStep(),
			B->GetOpponent() ? B->GetOpponent()->GetSlot() : -1, B->GetCondition(), B->GetMaxHealth());
		if (BAI)
		{
			Line += FString::Printf(TEXT(" p%X q%d/%d"), BAI->GetBrain().Plan, BAI->GetBrain().GetSideIndex(), BAI->GetBrain().GetQuadrant());
		}
	}
	UE_LOG(LogNMMatch, Log, TEXT("NMRI %d%s | want 0x%X lock %d replay %d"), MatchFrame, *Line, Referee ? Referee->GetInterferencePending() : 0, RunIns->IsEntering() ? 1 : 0,
		Referee && Referee->IsReplayPlaying() ? 1 : 0);
}
