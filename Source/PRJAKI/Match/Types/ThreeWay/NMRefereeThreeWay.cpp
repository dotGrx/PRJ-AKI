// PRJ AKI - the official in a Triple Threat or a Handicap: the winner of a loss, the count-out, and the decision over lists of winners and losers

#include "Match/NMReferee.h"
#include "Match/NMRefereePrivate.h"
#include "Wrestler/NMWrestler.h"

int32 ANMReferee::LossCredit(int32 LostIndex) const
{
	if (Rules.IsTag() || Rules.IsHandicap())
	{
		return TagCredit(LostIndex);
	}
	const ANMWrestler* L = W(LostIndex);
	if (Rules.IsTripleThreat() && L)
	{
		// the credit as it is: the man who covered him, held him or last hit him
		const int32 C = L->GetCreditSlot();
		if (C >= 0 && C < NumW && C != LostIndex && W(C) && !W(C)->IsGuestRef())
		{
			return C;
		}
		const int32 T = L->GetOpponent() ? L->GetOpponent()->GetSlot() : -1;
		return T >= 0 && T < NumW && T != LostIndex ? T : -1;
	}
	return NumW == 2 ? 1 - LostIndex : -1;
}

bool ANMReferee::DecideCountOutThree()
{
	// func_80117438: the present legal bodies; inside = the ring or the apron
	int32 InMask = 0, OutMask = 0;
	for (int32 I = 0; I < NumW; ++I)
	{
		const ANMWrestler* B = W(I);
		if (!B->IsLegal() || B->IsLost() || B->IsGuestRef())
		{
			continue;
		}
		const ENMLocation L = B->GetLocationArea();
		(L == ENMLocation::Ring || L == ENMLocation::Apron ? InMask : OutMask) |= 1 << I;
	}
	if (Rules.IsHandicap())
	{
		// team A = slots 0 + 1, team B = slot 2
		int32 TeamMask[2] = { 0, 0 };
		bool bTeamOut[2] = { false, false };
		for (int32 I = 0; I < NumW; ++I)
		{
			if (W(I)->IsLegal() && !W(I)->IsLost())
			{
				const int32 T = W(I)->IsTeamB() ? 1 : 0;
				TeamMask[T] |= 1 << I;
				bTeamOut[T] = bTeamOut[T] || (OutMask & (1 << I)) != 0;
			}
		}
		UE_LOG(LogNMReferee, Log, TEXT("NMREF count-out at zero (handicap): team A %s, team B %s"), bTeamOut[0] ? TEXT("out") : TEXT("in"), bTeamOut[1] ? TEXT("out") : TEXT("in"));
		if (bTeamOut[0] && bTeamOut[1])
		{
			RecordDecision(-1, -1, 0x101400);
		}
		else if (!bTeamOut[1])
		{
			RecordDecisionSets(TeamMask[1], TeamMask[0], 0x80400);
		}
		else
		{
			RecordDecisionSets(TeamMask[0], TeamMask[1], 0x80400);
		}
		return true;
	}
	// a triple: nobody inside is a count-out with no winner; one inside wins
	const int32 NumIn = FMath::CountBits(uint32(InMask));
	UE_LOG(LogNMReferee, Log, TEXT("NMREF count-out at zero (triple): inside 0x%X, outside 0x%X"), InMask, OutMask);
	if (NumIn == 0)
	{
		RecordDecision(-1, -1, 0x81400);
		return true;
	}
	if (NumIn == 1)
	{
		RecordDecisionSets(InMask, OutMask, 0x80400);
		return true;
	}
	RecordDecisionSets(0, OutMask, 0x80000);
	return false;
}

void ANMReferee::RecordDecisionSets(int32 WinMask, int32 LoseMask, int32 Code)
{
	int32 FirstWin = -1, FirstLose = -1;
	for (int32 I = 0; I < NumW; ++I)
	{
		FirstWin = FirstWin < 0 && (WinMask & (1 << I)) ? I : FirstWin;
		FirstLose = FirstLose < 0 && (LoseMask & (1 << I)) ? I : FirstLose;
	}
	if (!(Code & 0x400))
	{
		// a triple's count-out elimination
		for (int32 I = 0; I < NumW; ++I)
		{
			W(I)->ClearLossFlags(4);
		}
		Decision = Code;
		for (int32 I = 0; I < NumW; ++I)
		{
			if (LoseMask & (1 << I))
			{
				W(I)->AddLossFlags(1);
				W(I)->SetLegal(false);
				Decision |= 0x10 << I;
			}
		}
		if (!bHudLocked)
		{
			ResultDelay = 30;
			ResultIndex = 2;
		}
		UE_LOG(LogNMReferee, Log, TEXT("NMMATCH elimination 0x%X at %d:%02d: %s counted out, the match goes on"), Decision, Clock[0], Clock[1],
			FirstLose >= 0 ? *W(FirstLose)->GetDisplayName() : TEXT("nobody"));
		return;
	}
	// the first winner and loser as a single's, then the others of the lists
	RecordDecision(FirstWin, FirstLose, Code);
	float WinHealth = 0.f, LoseHealth = 0.f;
	int32 NWin = 0, NLose = 0;
	for (int32 I = 0; I < NumW; ++I)
	{
		if (WinMask & (1 << I))
		{
			W(I)->AddLossFlags(4);
			Decision |= 1 << I;
			WinHealth += W(I)->GetCondition();
			++NWin;
		}
		if (LoseMask & (1 << I))
		{
			W(I)->AddLossFlags(1);
			W(I)->SetLegal(false);
			Decision |= 0x10 << I;
			LoseHealth += W(I)->GetCondition();
			++NLose;
		}
	}
	// D_80159208: (the winners' mean health - the losers' mean health) x 0.392, at least 0
	Margin = NWin > 0 && NLose > 0 ? FMath::TruncToInt(FMath::Max(0.f, WinHealth / NWin - LoseHealth / NLose) * 0.39215686f) : 0;
	UE_LOG(LogNMReferee, Log, TEXT("NMMATCH decision word 0x%X (winners 0x%X, losers 0x%X), margin %d"), Decision, WinMask, LoseMask, Margin);
}
