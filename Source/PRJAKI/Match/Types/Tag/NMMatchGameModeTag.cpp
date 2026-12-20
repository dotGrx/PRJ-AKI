// The tag team match's part of the match game mode.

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

void ANMMatchGameMode::StartTag(FNMStartContext& Ctx)
{
	// four bodies, team A slots 0 + 1 and team B slots 2 + 3, each one's partner slot ^ 1.
	UNMRosterData* Table = Ctx.Table;
	UNMGameInstance* GI = Ctx.GI;
	const TFunction<FString(int32)>& KeyOf = Ctx.KeyOf;
	const FString& P1 = Ctx.P1;
	const FString& P2 = Ctx.P2;
	TArray<FString>& RowNames = Ctx.RowNames;
	FVector2D (&Spots)[NM::MaxBodies] = Ctx.Spots;
	bool (&bTagCpu)[4] = Ctx.bTagCpu;
	bTag = !bRumble && MatchRules.IsTag();
	FString TagRows[4] = { P1, P2, FString(), FString() };
	if (bTag)
	{
		for (int32 I = 2; I < 4; ++I)
		{
			TagRows[I] = bFromFrontEnd ? GI->Setup.Row[I] : FString();
			FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMP%d="), I + 1), TagRows[I]);
		}
		for (int32 I = 2; I < 4; ++I)
		{
			for (int32 K = 0; TagRows[I].IsEmpty() && K < Table->Wrestlers.Num(); ++K)
			{
				const FString Key = KeyOf(K);
				const UNMWrestlerData* D = Table->FindWrestler(Key);
				const bool bUsed = Key == TagRows[0] || Key == TagRows[1] || Key == TagRows[2] || Key == TagRows[3];
				if (D && D->Moveset && D->Attributes.HasBody() && !bUsed)
				{
					TagRows[I] = Key;
				}
			}
		}
		bool bAll = true;
		for (int32 I = 0; I < 4; ++I)
		{
			const UNMWrestlerData* D = Table->FindWrestler(TagRows[I]);
			bAll = bAll && D && D->Moveset && D->Attributes.HasBody();
		}
		if (!bAll)
		{
			UE_LOG(LogNMMatch, Error, TEXT("NMMATCH a tag match needs four wrestlers with bodies (%s, %s, %s, %s): a plain single instead"), *TagRows[0], *TagRows[1],
				*TagRows[2], *TagRows[3]);
			bTag = false;
			MatchRules.MatchFlags = (MatchRules.MatchFlags & ~int32(NMMatchType::Tag)) | int32(NMMatchType::Single);
		}
	}
	if (bTag)
	{
		RowNames.Reset();
		const FString (&TagRow)[4] = TagRows;
		for (int32 I = 0; I < 4; ++I)
		{
			RowNames.Add(TagRow[I]);
			SpawnedRow[I] = TagRow[I];
		}
		int32 Pads[4] = { 1, 0, 0, 0 };
		for (int32 I = 0; I < 4 && bFromFrontEnd; ++I)
		{
			Pads[I] = FMath::Clamp(GI->Setup.Controller[I], 0, 4);
		}
		FString PadSwitch;
		TArray<FString> PadParts;
		if (FParse::Value(FCommandLine::Get(), TEXT("NMTagPads="), PadSwitch, false) && PadSwitch.ParseIntoArray(PadParts, TEXT(",")) == 4)
		{
			for (int32 I = 0; I < 4; ++I)
			{
				Pads[I] = FMath::Clamp(FCString::Atoi(*PadParts[I]), 0, 4);
			}
		}
		// a slot whose pad is 0, or an odd slot sharing his partner's controller, is CPU: both read that controller and the CPU bit
		// decides who obeys it
		int32 AnyHuman = 0, Players = 1;
		for (int32 I = 0; I < 4; ++I)
		{
			MenuPad[I] = Pads[I];
			BoundPad[I] = Pads[I] > 0 ? Pads[I] : 1;
			SlotController[I] = Pads[I];
			bTagCpu[I] = Pads[I] == 0 || ((I & 1) && Pads[I] == Pads[I - 1]);
			AnyHuman += Pads[I] != 0 ? 1 : 0;
			Players = FMath::Max(Players, Pads[I]);
		}
		for (int32 I = 0; I < 4; ++I)
		{
			bPauseRight[I] = AnyHuman == 0 ? true : Pads[I] != 0;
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
		UE_LOG(LogNMMatch, Log, TEXT("NMMATCH tag match: %s & %s vs %s & %s, pads %d %d %d %d, CPU %d%d%d%d, %s"), *TagRow[0], *TagRow[1], *TagRow[2], *TagRow[3],
			Pads[0], Pads[1], Pads[2], Pads[3], bTagCpu[0], bTagCpu[1], bTagCpu[2], bTagCpu[3], MatchRules.IsNoTag() ? TEXT("No Tag (rule 0x40: all four legal)")
			: *FString::Printf(TEXT("Tag Help Time %d updates"), MatchRules.TagHelpUpdates()));
		for (int32 I = 0; I < 4 && StartData; ++I)
		{
			const bool bPartnerRole = !MatchRules.IsNoTag() && (I & 1);
			if (const FNMStartSpot* S = StartData->Find(I + 1, bPartnerRole ? ENMStartRole::Partner : ENMStartRole::Wrestler, MatchRules.IsNoTag() ? FName(TEXT("NoTag")) : NAME_None))
			{
				Spots[I] = S->Position;
			}
			else
			{
				UE_LOG(LogNMMatch, Error, TEXT("NMSTART %s has no spot for P%d (%s%s)"), *GetNameSafe(StartData), I + 1, bPartnerRole ? TEXT("Partner") : TEXT("Wrestler"),
					MatchRules.IsNoTag() ? TEXT(", layout NoTag") : TEXT(""));
			}
		}
	}
}

void ANMMatchGameMode::StartTagBodies()
{
	if (bTag)
	{
		TArray<ANMWrestler*> All;
		for (int32 I = 0; I < 4; ++I)
		{
			All.Add(Wrestlers[I]);
		}
		for (int32 I = 0; I < 4; ++I)
		{
			ANMWrestler* W = Wrestlers[I];
			W->SetTagTeam(Wrestlers[I ^ 1], I >= 2);
			W->SetLegal(MatchRules.IsNoTag() || (I & 1) == 0);
			W->SetBodies(All);
			W->SetOpponent(Wrestlers[MatchRules.IsNoTag() ? I ^ 2 : (I & 2) ^ 2]);
			W->PreloadMoveAnims();
		}
	}
}

void ANMMatchGameMode::LogTag() const
{
	// -NMLog's NMTAG line: every body's state, area, legality, tag flags, help timer, target and health
	FString Line;
	for (int32 Bi = 0; Bi < Wrestlers.Num() && Bi < 4; ++Bi)
	{
		const ANMWrestler* B = Wrestlers[Bi];
		const ENMLocation Loc = B->GetLocationArea();
		const int32 TagState = B->GetTagStateNumber();
		Line += FString::Printf(TEXT(" | %d %s %s %s:%d (%.0f,%.0f) a%d%s f%X h%d t%d hp%.0f%s"), Bi, *B->GetDisplayName(),
			TagState ? *FString::Printf(TEXT("0x%X/%d"), TagState, B->GetTagStep()) : *UEnum::GetValueAsString(B->GetFighterState()).RightChop(10),
			*B->GetAnimName().ToString(), B->GetAnimFrame(), B->GetGroundPos().X, B->GetGroundPos().Y, Loc == ENMLocation::Ring ? 1 : Loc == ENMLocation::Apron ? 2 : 4,
			B->IsLegal() ? TEXT(" L") : TEXT(""), B->GetTagFlags(), B->GetTagHelpTimer(), B->GetOpponent() ? B->GetOpponent()->GetSlot() : -1, B->GetCondition(),
			B->TagMayComeIn() ? TEXT(" IN") : TEXT(""));
		if (const ANMAIController* BAI = CpuControllers[Bi])
		{
			Line += FString::Printf(TEXT(" p%X"), BAI->GetBrain().Plan);
		}
	}
	UE_LOG(LogNMMatch, Log, TEXT("NMTAG %d%s | window %d"), MatchFrame, *Line, Wrestlers[0]->TagHelpWindow() ? 1 : 0);
}

void ANMMatchGameMode::OnTagSwap(ANMWrestler* In, ANMWrestler* Out)
{
	// the controller stays bound to both slots, so the human now plays the man coming in. Neither AI context is reset
	const int32 A = Wrestlers.IndexOfByKey(In), B = Wrestlers.IndexOfByKey(Out);
	if (!bTag || A == INDEX_NONE || B == INDEX_NONE || A >= NM::MaxBodies || B >= NM::MaxBodies)
	{
		return;
	}
	const bool bCpuA = CpuControllers[A] != nullptr, bCpuB = CpuControllers[B] != nullptr;
	if (bCpuA == bCpuB)
	{
		return;
	}
	CpuControllers[A] = bCpuB ? RumbleAI[A].Get() : nullptr;
	CpuControllers[B] = bCpuA ? RumbleAI[B].Get() : nullptr;
	if (Referee)
	{
		Referee->SetCpuSlot(A, CpuControllers[A] != nullptr);
		Referee->SetCpuSlot(B, CpuControllers[B] != nullptr);
	}
	UE_LOG(LogNMMatch, Log, TEXT("NMTAG control: slot %d (%s) is now %s, slot %d (%s) %s"), A, *In->GetDisplayName(), CpuControllers[A] ? TEXT("the CPU's") : TEXT("the human's"),
		B, *Out->GetDisplayName(), CpuControllers[B] ? TEXT("the CPU's") : TEXT("the human's"));
}
