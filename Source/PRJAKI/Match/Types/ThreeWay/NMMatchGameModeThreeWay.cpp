// PRJ AKI - the Triple Threat's and the Handicap's part of the match game mode (one engine for both): StartPlay's steps and StepMatch's NMTT line

#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchGameModePrivate.h"
#include "Match/NMReferee.h"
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

void ANMMatchGameMode::StartThreeWay(FNMStartContext& Ctx)
{
	// a Triple Threat or a Handicap: slots 0, 1, 2 from the menus' three picks, or on a direct boot -NMP1..3 and -NMSlotPads=a,b,c (default 1,0,0; 0,0,0 with a guest referee)
	UNMRosterData* Table = Ctx.Table;
	UNMGameInstance* GI = Ctx.GI;
	const TFunction<FString(int32)>& KeyOf = Ctx.KeyOf;
	const FString& P1 = Ctx.P1;
	const FString& P2 = Ctx.P2;
	FString& RefRow = Ctx.RefRow;
	TArray<FString>& RowNames = Ctx.RowNames;
	FVector2D (&Spots)[NM::MaxBodies] = Ctx.Spots;
	bool (&bThreeCpu)[3] = Ctx.bThreeCpu;
	FString ThreeRows[3] = { P1, P2, FString() };
	if (bThree)
	{
		ThreeRows[2] = bFromFrontEnd ? GI->Setup.Row[2] : FString();
		FParse::Value(FCommandLine::Get(), TEXT("NMP3="), ThreeRows[2]);
		for (int32 K = 0; ThreeRows[2].IsEmpty() && K < Table->Wrestlers.Num(); ++K)
		{
			const FString Key = KeyOf(K);
			const UNMWrestlerData* D = Table->FindWrestler(Key);
			if (D && D->Moveset && D->Attributes.HasBody() && Key != ThreeRows[0] && Key != ThreeRows[1] && Key != RefRow)
			{
				ThreeRows[2] = Key;
			}
		}
		bool bAll = true;
		for (int32 I = 0; I < 3; ++I)
		{
			const UNMWrestlerData* D = Table->FindWrestler(ThreeRows[I]);
			bAll = bAll && D && D->Moveset && D->Attributes.HasBody();
		}
		if (!bAll)
		{
			UE_LOG(LogNMMatch, Error, TEXT("NMMATCH a %s needs three wrestlers with bodies (%s, %s, %s): a plain single instead"), bHandicap ? TEXT("handicap") : TEXT("triple threat"),
				*ThreeRows[0], *ThreeRows[1], *ThreeRows[2]);
			bThree = bHandicap = false;
			MatchRules.MatchFlags = (MatchRules.MatchFlags & ~int32(NMMatchType::TripleThreat | NMMatchType::Handicap | NMMatchType::GuestReferee | 0x800u)) | int32(NMMatchType::Single);
			bGuestRef = false;
		}
	}
	if (bThree)
	{
		RowNames.Reset();
		for (int32 I = 0; I < 3; ++I)
		{
			RowNames.Add(ThreeRows[I]);
			SpawnedRow[I] = ThreeRows[I];
		}
		// pad 0 is the CPU, n controller n
		int32 Pads[3] = { bGuestRef ? 0 : 1, 0, 0 };
		for (int32 I = 0; I < 3 && bFromFrontEnd; ++I)
		{
			Pads[I] = FMath::Clamp(GI->Setup.Controller[I], 0, 4);
		}
		FString PadSwitch;
		TArray<FString> PadParts;
		if ((FParse::Value(FCommandLine::Get(), TEXT("NMSlotPads="), PadSwitch, false) || FParse::Value(FCommandLine::Get(), TEXT("NMTagPads="), PadSwitch, false))
			&& PadSwitch.ParseIntoArray(PadParts, TEXT(",")) >= 3)
		{
			for (int32 I = 0; I < 3; ++I)
			{
				Pads[I] = FMath::Clamp(FCString::Atoi(*PadParts[I]), 0, 4);
			}
		}
		int32 AnyHuman = 0, HighPad = 0;
		for (int32 I = 0; I < 3; ++I)
		{
			MenuPad[I] = Pads[I];
			SlotController[I] = Pads[I];
			bThreeCpu[I] = Pads[I] == 0 || (bHandicap && I == 1 && Pads[1] == Pads[0]);
			AnyHuman += Pads[I] != 0 ? 1 : 0;
			HighPad = FMath::Max(HighPad, Pads[I]);
		}
		int32 Spare = HighPad + 1;
		for (int32 I = 0; I < 3; ++I)
		{
			BoundPad[I] = Pads[I] > 0 ? Pads[I] : bHandicap ? 1 : Spare++;
		}
		if (bGuestRef)
		{
			MenuPad[3] = BoundPad[3] = SlotController[3] = 1;
		}
		// func_800D9990: the human slots' controllers; all of them when nobody is human
		const int32 PauseSlots = bGuestRef ? 4 : 3;
		for (int32 I = 0; I < PauseSlots; ++I)
		{
			bPauseRight[I] = AnyHuman == 0 && !bGuestRef ? BoundPad[I] <= 4 : MenuPad[I] != 0;
		}
		int32 Players = FMath::Max(1, HighPad);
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
		UE_LOG(LogNMMatch, Log, TEXT("NMMATCH three-way: %s %s %s %s %s, pads %d %d %d, CPU %d%d%d, bound %d %d %d%s"), bHandicap ? TEXT("handicap") : TEXT("triple threat"),
			*ThreeRows[0], bHandicap ? TEXT("&") : TEXT("vs"), *ThreeRows[1], *FString::Printf(TEXT("vs %s"), *ThreeRows[2]), Pads[0], Pads[1], Pads[2], bThreeCpu[0], bThreeCpu[1],
			bThreeCpu[2], BoundPad[0], BoundPad[1], BoundPad[2], bGuestRef ? *FString::Printf(TEXT(", guest referee %s on controller 1 (slot 3)"), *RefRow) : TEXT(""));
		// the start positions: P1..P3, role Wrestler
		for (int32 I = 0; I < 3 && StartData; ++I)
		{
			if (const FNMStartSpot* S = StartData->Find(I + 1, ENMStartRole::Wrestler))
			{
				Spots[I] = S->Position;
			}
			else
			{
				UE_LOG(LogNMMatch, Error, TEXT("NMSTART %s has no spot for P%d (Wrestler)"), *GetNameSafe(StartData), I + 1);
			}
		}
	}
}

void ANMMatchGameMode::StartThreeWayBodies()
{
	if (bThree)
	{
		// func_80113E30: all three legal all match long
		static const int32 TripleTarget[3] = { 1, 2, 0 }, HandicapTarget[3] = { 2, 2, 0 };
		TArray<ANMWrestler*> All;
		for (int32 I = 0; I < 3; ++I)
		{
			All.Add(Wrestlers[I]);
		}
		for (int32 I = 0; I < 3; ++I)
		{
			ANMWrestler* W = Wrestlers[I];
			if (bHandicap)
			{
				W->SetTagTeam(I < 2 ? Wrestlers[I ^ 1].Get() : nullptr, I == 2);
			}
			W->SetLegal(true);
			W->SetBodies(All);
			W->SetOpponent(Wrestlers[bHandicap ? HandicapTarget[I] : TripleTarget[I]]);
			W->PreloadMoveAnims();
		}
	}
}

void ANMMatchGameMode::LogThreeWay() const
{
	// -NMLog: a line per body (slot, name, state, anim, area, legal / lost / winner / team B, target, credit, health, CPU plan), then the count-out
	FString Line;
	for (int32 Bi = 0; Bi < Wrestlers.Num() && Bi < 4; ++Bi)
	{
		const ANMWrestler* B = Wrestlers[Bi];
		const ENMLocation Loc = B->GetLocationArea();
		Line += FString::Printf(TEXT(" | %d %s %s %s:%d (%.0f,%.0f) a%d%s%s%s%s%s t%d c%d hp%.0f"), Bi, *B->GetDisplayName(), *UEnum::GetValueAsString(B->GetFighterState()).RightChop(10),
			*B->GetAnimName().ToString(), B->GetAnimFrame(), B->GetGroundPos().X, B->GetGroundPos().Y, Loc == ENMLocation::Ring ? 1 : Loc == ENMLocation::Apron ? 2 : 4,
			B->IsLegal() ? TEXT(" L") : TEXT(""), B->IsLost() ? TEXT(" X") : TEXT(""), (B->GetLossFlags() & 4) ? TEXT(" W") : TEXT(""), B->IsTeamB() ? TEXT(" B") : TEXT(""),
			B->IsGuestRef() ? TEXT(" REF") : TEXT(""), B->GetOpponent() ? B->GetOpponent()->GetSlot() : -1, B->GetCreditSlot(), B->GetCondition());
		if (const ANMAIController* BAI = CpuControllers[Bi])
		{
			Line += FString::Printf(TEXT(" p%X"), BAI->GetBrain().Plan);
		}
	}
	UE_LOG(LogNMMatch, Log, TEXT("NMTT %d%s | count %d"), MatchFrame, *Line, Referee ? Referee->GetCountOutShown() : -1);
}
