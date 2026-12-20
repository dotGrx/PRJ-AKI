#include "Match/RunIns/NMRunIns.h"

#include "Core/NMData.h"
#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchRules.h"
#include "Match/NMReferee.h"
#include "Wrestler/NMWrestler.h"
#include "Core/NMTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMRunIns, Log, All);

namespace
{
	/** Playable (NM: unlocked): a body and a moveset. */
	bool Playable(const UNMWrestlerData* D)
	{
		return D && D->Moveset && D->Attributes.HasBody();
	}

	FString KeyOfAsset(const TSoftObjectPtr<UNMWrestlerData>& Soft)
	{
		return Soft.GetAssetName().RightChop(3);
	}

	FString RowOfLink(const FNMWrestlerLink& Link)
	{
		const UNMWrestlerData* D = Link.IsSet() ? Link.Wrestler.LoadSynchronous() : nullptr;
		return D && Playable(D) ? KeyOfAsset(Link.Wrestler) : FString();
	}
}

void UNMRunIns::Choose(const UNMRosterData* Roster, const FString Rows[2], bool bInterference, FPick Out[2])
{
	Out[0] = Out[1] = FPick();
	if (!Roster)
	{
		return;
	}
	auto InMatch = [&](const FString& Row)
	{
		return Row == Rows[0] || Row == Rows[1] || Row == Out[0].Row || Row == Out[1].Row;
	};
	// -NMSeconds=<row>,<row> ("-": the side's "Accompanied by")
	FString ForcedSec;
	TArray<FString> SecRows;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMSeconds="), ForcedSec, false))
	{
		ForcedSec.ParseIntoArray(SecRows, TEXT(","));
	}
	for (int32 I = 0; I < 2; ++I)
	{
		if (SecRows.IsValidIndex(I) && SecRows[I] != TEXT("-"))
		{
			if (Playable(Roster->FindWrestler(SecRows[I])) && !InMatch(SecRows[I]))
			{
				Out[I] = { SecRows[I], 0, 1 };
				continue;
			}
			UE_LOG(LogNMRunIns, Error, TEXT("NMRUNIN -NMSeconds: %s can't be side %d's second (no body / moveset, or in the match)"), *SecRows[I], I);
		}
		const UNMWrestlerData* D = Roster->FindWrestler(Rows[I]);
		if (!D)
		{
			continue;
		}
		const FNMWrestlerLink& With = D->Attributes.AccompaniedBy;
		const FString Row = RowOfLink(With);
		if (!Row.IsEmpty() && !InMatch(Row))
		{
			Out[I] = { Row, With.Type(), 1 };
		}
	}
	if (!bInterference)
	{
		return;
	}
	// -NMRunIns=<row>,<row> ("-": drawn)
	FString Forced;
	TArray<FString> ForcedRows;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMRunIns="), Forced, false))
	{
		Forced.ParseIntoArray(ForcedRows, TEXT(","));
	}
	// from the OTHER man's rivals at 50 / 30 / 20 per cent, else a random wrestler
	TArray<FString> Pool;
	for (const TSoftObjectPtr<UNMWrestlerData>& Soft : Roster->Wrestlers)
	{
		if (Playable(Soft.LoadSynchronous()))
		{
			Pool.Add(KeyOfAsset(Soft));
		}
	}
	for (int32 I = 0; I < 2; ++I)
	{
		if (Out[I].Role != 0)
		{
			continue;
		}
		if (ForcedRows.IsValidIndex(I) && ForcedRows[I] != TEXT("-"))
		{
			if (Playable(Roster->FindWrestler(ForcedRows[I])) && !InMatch(ForcedRows[I]))
			{
				Out[I] = { ForcedRows[I], 0, 2 };
				continue;
			}
			UE_LOG(LogNMRunIns, Error, TEXT("NMRUNIN -NMRunIns: %s can't be side %d's run-in (no body / moveset, or in the match): drawn instead"), *ForcedRows[I], I);
		}
		const UNMWrestlerData* Other = Roster->FindWrestler(Rows[I ^ 1]);
		const TArray<FNMWrestlerLink> Rivals = Other ? Other->Attributes.Rivals : TArray<FNMWrestlerLink>();
		bool bTried[3] = { false, false, false };
		for (int32 Guard = 0; Guard < 1000; ++Guard)
		{
			const int32 R = FMath::RandRange(0, 99);
			int32 K = 3;
			if (R <= 49 && !bTried[0]) { K = 0; }
			else if (R <= 79 && !bTried[1]) { K = 1; }
			else if (!bTried[2]) { K = 2; }
			if (K < 3)
			{
				bTried[K] = true;
				const FNMWrestlerLink Link = Rivals.IsValidIndex(K) ? Rivals[K] : FNMWrestlerLink();
				const FString Row = RowOfLink(Link);
				if (!Row.IsEmpty() && !InMatch(Row))
				{
					Out[I] = { Row, Link.Type(), 2 };
					break;
				}
				continue;
			}
			// func_8000AE38
			TArray<FString> Free;
			for (const FString& Row : Pool)
			{
				if (!InMatch(Row))
				{
					Free.Add(Row);
				}
			}
			if (Free.Num() > 0)
			{
				Out[I] = { Free[FMath::RandRange(0, Free.Num() - 1)], 0, 2 };
			}
			break;
		}
	}
}

void UNMRunIns::Setup(ANMMatchGameMode* InGM, ANMReferee* InRef, ANMWrestler* const InMen[2], ANMWrestler* const InBodies[2])
{
	GM = InGM;
	Ref = InRef;
	for (int32 I = 0; I < 2; ++I)
	{
		Men[I] = InMen[I];
		Bodies[I] = InBodies[I];
	}
}

void UNMRunIns::SetHandicapSide(ANMWrestler* InMan, ANMWrestler* InBody)
{
	Men[2] = InMan;
	Bodies[2] = InBody;
	bHandicapSide = InBody != nullptr;
}

void UNMRunIns::SetGates(int32 InGate2, int32 InGate3)
{
	// func_80115000
	Gate[0] = InGate2;
	Gate[1] = InGate3;
	for (int32 Side = 0; Side < 3 && Ref; ++Side)
	{
		const ANMWrestler* B = Bodies[Side];
		if (B && B->IsRunIn() && GetGate(Side) != 0)
		{
			Ref->AddInterference(SideBit(Side));
			UE_LOG(LogNMRunIns, Log, TEXT("NMRUNIN side %d (%s, slot %d): gate 0x%X, wanted from the load"), Side, *B->GetDisplayName(), B->GetSlot(), GetGate(Side));
		}
	}
}

int32 UNMRunIns::GetGate(int32 Side) const
{
	return Side == 2 ? Gate[1] : (Side == 0 || Side == 1) ? Gate[Side] : 0;
}

bool UNMRunIns::GateOpen(int32 G) const
{
	// func_8011D5D0's gate test
	if (G == 0)
	{
		return true;
	}
	if (G & 0x100)
	{
		return (G & 0xFF) <= (Ref ? Ref->GetElapsedSeconds() : 0);
	}
	if (G & 0x200)
	{
		return NM::Venue() == (G & 0xFF);
	}
	return false;
}

void UNMRunIns::PreStep()
{
	// func_8011D400
	if (!Ref || !Ref->IsFighting())
	{
		return;
	}
	if ((Ref->GetRuleWord() & NMRule::Interference) && (uint32(Ref->GetRules().MatchFlags) & NMMatchType::Single))
	{
		const bool bThreeFirst = FMath::RandRange(0, 999) <= 500;
		if (bThreeFirst)
		{
			if (TryStart(1) || TryStart(0)) { return; }
		}
		else
		{
			if (TryStart(0) || TryStart(1)) { return; }
		}
	}
	if (bHandicapSide && Ref->GetRules().IsHandicap())
	{
		TryStart(2);
	}
}

bool UNMRunIns::TryStart(int32 Side)
{
	// func_8011D5D0
	ANMWrestler* B = GetBody(Side);
	const int32 Bit = SideBit(Side);
	if (!B && Side < 2 && Men[Side] && Ref->GetRules().IsStory() && !Ref->IsMatchOver() && !Ref->IsAreaTransit() && (Ref->GetInterferencePending() & Bit)
		&& GateOpen(GetGate(Side)))
	{
		// an empty Championship slot still starts, but nobody comes
		Ref->ClearInterference(Bit);
		Men[Side]->MarkRunInCame();
		UE_LOG(LogNMRunIns, Log, TEXT("NMRUNIN side %d's slot is empty: its run-in is taken as come (F1 |= 8 on %s), nobody runs in, at %s"), Side,
			*Men[Side]->GetDisplayName(), *Ref->ClockText());
		return true;
	}
	if (!B || !B->IsRunIn() || !B->IsOffStage() || Ref->IsMatchOver() || Ref->IsAreaTransit() || !(Ref->GetInterferencePending() & Bit)
		|| !GateOpen(GetGate(Side)))
	{
		return false;
	}
	Ref->ClearInterference(Bit);
	B->StartRunIn();
	UE_LOG(LogNMRunIns, Log, TEXT("NMRUNIN %s runs in for %s (slot %d, side %d, gate 0x%X) at %s, venue %d"), *B->GetDisplayName(),
		Men[Side] ? *Men[Side]->GetDisplayName() : TEXT("?"), B->GetSlot(), Side, GetGate(Side), *Ref->ClockText(), NM::Venue());
	return true;
}

bool UNMRunIns::TakeLock(int32 Slot)
{
	if (LockSlot >= 0 && LockSlot != Slot)
	{
		return false;
	}
	LockSlot = Slot;
	return true;
}

void UNMRunIns::ReleaseLock(int32 Slot)
{
	if (LockSlot == Slot)
	{
		LockSlot = -1;
	}
}
