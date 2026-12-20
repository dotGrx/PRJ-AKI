
#include "Match/NMReferee.h"
#include "Match/NMRefereePrivate.h"
#include "Match/NMReplay.h"
#include "Match/Types/RoyalRumble/NMRumble.h"
#include "Wrestler/NMWrestler.h"

bool ANMReferee::CheckLossFlagRumble(int32 Flag)
{
	int32 Code = 0;
	switch (Flag)
	{
	case 0x8: Code = 0x4000; break;
	case 0x20: Code = 0x2000; break;
	case 0x40: Code = 0x10000; break;
	case 0x400: Code = 0x20000; break;
	case 0x10: Code = 0x80000; break;
	case 0x100: Code = 0x800; break;
	default: return false;
	}
	if (Flag == 0x100)
	{
		for (int32 I = 0; I < NumW; ++I)
		{
			if (W(I)->GetLossFlags() & Flag)
			{
				W(I)->ClearLossFlags(Flag);
				RecordDecision(I, -1, 0xC00);
				return true;
			}
		}
		return false;
	}
	if (Flag == 0x10)
	{
		bool bAny = false;
		for (int32 I = 0; I < NumW; ++I)
		{
			const ANMWrestler* B = W(I);
			bAny = bAny || (B->GetLossFlags() & Flag) != 0;
			if (!B->IsLegal() || B->IsLost())
			{
				continue;
			}
			const ENMLocation Loc = B->GetLocationArea();
			if (Loc == ENMLocation::Ring || Loc == ENMLocation::Apron)
			{
				if (B->AnimEndsOnFloor())
				{
					return false;
				}
			}
			else if (!B->IsRumblePending() && B->GetEntryStep() < 0 && !(B->GetLossFlags() & Flag))
			{
				return false;
			}
		}
		if (!bAny)
		{
			return false;
		}
		int32 Last = -1;
		bool bStoryOut = false;
		for (int32 I = 0; I < NumW; ++I)
		{
			ANMWrestler* L = W(I);
			if (!(L->GetLossFlags() & Flag))
			{
				continue;
			}
			L->SetLostFlags90(L->GetLossFlags());
			L->ClearLossFlags(Flag);
			RecordElimination(L->GetCreditSlot(), I, Code);
			Last = I;
			bStoryOut = bStoryOut || (I == 0 && Rules.IsStory());
		}
		if (bStoryOut && Rumble)
		{
			int32 InMask = 0, OutMask = 0;
			for (int32 I = 0; I < NumW; ++I)
			{
				const ANMWrestler* B = W(I);
				if (!B->IsLegal())
				{
					continue;
				}
				const ENMLocation Loc = B->GetLocationArea();
				if (Loc == ENMLocation::Ring || Loc == ENMLocation::Apron)
				{
					InMask |= 1 << I;
				}
				else if (!B->IsRumblePending() && B->GetEntryStep() < 0)
				{
					OutMask |= 1 << I;
				}
			}
			RingBell();
			RecordDecisionSets(InMask, OutMask, 0x80400);
			UE_LOG(LogNMReferee, Log, TEXT("NMRUMBLE slot 0 out in a Championship Rumble: the match ends (winners 0x%X, losers 0x%X)"), InMask, OutMask);
			return true;
		}
		if (!Rumble || Last < 0 || !Rumble->EndsMatch(Last))
		{
			return false;
		}
		// A legal body still entering means no decision yet; the last two out together is no winner.
		int32 Inside = -1, Count = 0;
		for (int32 I = 0; I < NumW; ++I)
		{
			const ANMWrestler* B = W(I);
			if (!B->IsLegal())
			{
				continue;
			}
			if (B->IsRumblePending() || B->GetEntryStep() >= 0)
			{
				return false;
			}
			const ENMLocation Loc = B->GetLocationArea();
			if (Loc == ENMLocation::Ring || Loc == ENMLocation::Apron)
			{
				Inside = I;
				++Count;
			}
		}
		RingBell();
		if (Count == 1)
		{
			RecordDecision(Inside, -1, 0x80400);
		}
		else
		{
			RecordDecision(-1, -1, 0x81400);
		}
		UE_LOG(LogNMReferee, Log, TEXT("NMRUMBLE the last ring-out (slot %d): %d left inside"), Last, Count);
		return true;
	}
	for (int32 I = 0; I < NumW; ++I)
	{
		ANMWrestler* L = W(I);
		if (!(L->GetLossFlags() & Flag))
		{
			continue;
		}
		L->SetLostFlags90(L->GetLossFlags());
		L->ClearLossFlags(Flag);
		const int32 Credit = Flag == 0x400 ? L->GetFoulWinner() : L->GetCreditSlot();
		L->AddLossFlags(1);
		if (Rumble.Get() != nullptr && Rumble->EndsMatch(I))
		{
			Rumble->Count(Credit >= 0 && Credit < NumW && Credit != I ? Credit : -1, I, Code);
			const int32 Winner = Credit >= 0 && Credit < NumW && Credit != I ? Credit : -1;
			RecordDecision(Winner, I, Code | 0x400);
			if (Replay && Winner >= 0 && !DefJamCutsActive(this))
			{
				Replay->Arm(Winner, I, Code, W(Winner)->GetAnimFramesLeftNM(), (L->GetLossFlags() & 0x80) != 0);
			}
			return true;
		}
		RecordElimination(Credit, I, Code);
		return false;
	}
	return false;
}

void ANMReferee::RecordElimination(int32 Credit, int32 Loser, int32 Code)
{
	// An elimination that does not end the match: the next entrant is booked in; the HUD is not locked.
	ANMWrestler* L = W(Loser);
	ANMWrestler* C = Credit >= 0 && Credit < NumW && Credit != Loser ? W(Credit) : nullptr;
	if (Rumble)
	{
		Rumble->Count(C ? Credit : -1, Loser, Code);
	}
	L->AddLossFlags(1);
	for (int32 I = 0; I < NumW; ++I)
	{
		W(I)->ClearLossFlags(4);
	}
	if (C)
	{
		C->AddLossFlags(4);
	}
	if (Rumble)
	{
		Rumble->Book(L);
	}
	Decision = Code | (C ? 1 << Credit : 0) | (0x10 << Loser);
	if (!bHudLocked)
	{
		ResultDelay = 30;
		ResultIndex = (Code & 0x20000) ? 7 : 2;
	}
	UE_LOG(LogNMReferee, Log, TEXT("NMRUMBLE elimination 0x%X at %d:%02d: %s out, credit %s, %d left"), Decision, Clock[0], Clock[1], *L->GetDisplayName(),
		C ? *C->GetDisplayName() : TEXT("nobody"), Rumble ? Rumble->Remaining() : -1);
}
