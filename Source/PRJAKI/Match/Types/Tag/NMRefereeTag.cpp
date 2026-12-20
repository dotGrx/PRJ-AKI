// The official in a tag team match: a team's legal man, and the slot credited with a loss (a handicap's two teams use them too).

#include "Match/NMReferee.h"
#include "Wrestler/NMWrestler.h"

int32 ANMReferee::TeamLegal(int32 Team) const
{
	int32 First = -1;
	for (int32 I = 0; I < NumW; ++I)
	{
		if (W(I) && (W(I)->IsTeamB() ? 1 : 0) == Team)
		{
			if (W(I)->IsLegal() && !W(I)->IsLost())
			{
				return I;
			}
			First = First < 0 ? I : First;
		}
	}
	return First;
}

int32 ANMReferee::TagCredit(int32 LostIndex) const
{
	const ANMWrestler* L = W(LostIndex);
	const int32 C = L ? L->GetCreditSlot() : -1;
	if (C >= 0 && C < NumW && C != LostIndex && W(C) && W(C)->IsTeamB() != L->IsTeamB())
	{
		return C;
	}
	return TeamLegal(L && L->IsTeamB() ? 0 : 1);
}
