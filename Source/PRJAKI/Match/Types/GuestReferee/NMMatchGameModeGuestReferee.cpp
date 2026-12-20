// The guest referee's part of the match game mode.

#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchGameModePrivate.h"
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

void ANMMatchGameMode::StartGuestReferee(FNMStartContext& Ctx)
{
	UNMGameInstance* GI = Ctx.GI;
	FString& RefRow = Ctx.RefRow;
	bGuestRef = MatchRules.IsGuestReferee();
	RefRow = bFromFrontEnd ? GI->Setup.RefRow : FString();
	FParse::Value(FCommandLine::Get(), TEXT("NMRef="), RefRow);
	if (bGuestRef && RefRow.IsEmpty())
	{
		UE_LOG(LogNMMatch, Error, TEXT("NMMATCH a guest referee match with no referee picked: no referee"));
		bGuestRef = false;
		MatchRules.MatchFlags &= ~int32(NMMatchType::GuestReferee | 0xC00u);
	}
}

void ANMMatchGameMode::StartGuestRefereePads()
{
	if (bGuestRef && !bThree)
	{
		// a direct boot has no PLAYER row: slot 0 gives controller 1 up to him
		SlotController[2] = 1;
		if (!bFromFrontEnd)
		{
			SlotController[0] = 0;
		}
		if (SlotController[0] == 1) { SlotController[0] = 0; }
		if (SlotController[1] == 1) { SlotController[1] = 0; }
		bP2Human = SlotController[1] != 0;
	}
}

void ANMMatchGameMode::StartGuestRefereeBody(FNMStartContext& Ctx)
{
	UNMRosterData* Table = Ctx.Table;
	FString& RefRow = Ctx.RefRow;
	if (bGuestRef)
	{
		const UNMWrestlerData* RData = Table->FindWrestler(RefRow);
		if (!RData || !RData->Moveset || !RData->Attributes.HasBody())
		{
			UE_LOG(LogNMMatch, Error, TEXT("NMMATCH the guest referee %s has no body or moveset: a plain single instead"), *RefRow);
			bGuestRef = false;
			MatchRules.MatchFlags &= ~int32(NMMatchType::GuestReferee | 0xC00u);
		}
		else
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ANMWrestler* W = GetWorld()->SpawnActor<ANMWrestler>(ANMWrestler::StaticClass(), FTransform::Identity, Params);
			W->SetRing(Rings[0]);
			NM::FRingScope SpawnScope(W->GetRing());
			// his spot is the start positions' referee (P3)
			const int32 RefSlot = bThree ? 3 : 2;
			const FNMStartSpot* RefData = StartData ? StartData->Find(RefSlot + 1, ENMStartRole::Referee) : nullptr;
			FVector2D RefSpot = RefData ? RefData->Position : bThree ? FVector2D(100.f, -100.f) : FVector2D(-80.f, 80.f);
			float RefYaw = RefData ? StartData->FacingOf(*RefData, 1) : FRotator::NormalizeAxis(90.f - NM::AngleToDeg(bThree ? -0x200 : 0x71C));
			FString Spot, X, Z;
			if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMStart%d="), RefSlot + 1), Spot, false) && Spot.Split(TEXT(","), &X, &Z))
			{
				RefSpot = FVector2D(FCString::Atof(*X), FCString::Atof(*Z));
			}
			W->InitWrestler(RData, Config, RefSpot, RefYaw, RefSlot);
			W->TickMeshAfter(this);
			W->SetGuestRef(true);
			W->SetOpponent(Wrestlers[0]);
			Wrestlers.Add(W);
			W->PreloadMoveAnims();
			SpawnedRow[RefSlot] = RefRow;
			TArray<ANMWrestler*> All;
			for (ANMWrestler* B : Wrestlers)
			{
				All.Add(B);
			}
			for (ANMWrestler* B : Wrestlers)
			{
				B->SetBodies(All);
			}
			UE_LOG(LogNMMatch, Log, TEXT("NMMATCH guest referee: %s, slot %d, on controller %d"), *RefRow, RefSlot, SlotController[RefSlot]);
		}
	}
}

ANMWrestler* ANMMatchGameMode::GetGuestRefBody() const
{
	const int32 I = bThree ? 3 : 2;
	return bGuestRef && Wrestlers.IsValidIndex(I) ? Wrestlers[I].Get() : nullptr;
}
