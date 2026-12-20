#include "Match/Types/RoyalRumble/NMRumble.h"

#include "Core/NMGameInstance.h"
#include "Match/NMMatchGameMode.h"
#include "Match/NMReferee.h"
#include "Match/NMMatchData.h"
#include "Wrestler/NMWrestler.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMRumbleMatch, Log, All);

namespace
{
	// func_800E08C4
	int32 CountdownSlide(int32 Step)
	{
		const TArray<int32>& L = UNMMatchHudData::NoMercy().RumbleCountdownSlide;
		return L.Num() > 0 ? L[FMath::Clamp(Step, 0, L.Num() - 1)] : 7;
	}
}

int32 UNMRumble::StartTarget(int32 Slot, int32 NumSlots)
{
	if (Slot < 4)
	{
		return Slot ^ 3;
	}
	const int32 Pair = Slot ^ 1;
	return Slot < 8 && Pair < NumSlots ? Pair : 0;
}

int32 UNMRumble::StartIndex(int32 Slot, const int32 TeamSize[4])
{
	if (TeamSize[0] == 0)
	{
		return Slot;
	}
	int32 First = 0;
	for (int32 T = 0; T < Slot; ++T)
	{
		First += TeamSize[T];
	}
	return First;
}

void UNMRumble::Setup(ANMMatchGameMode* InGM, const TArray<FNMRumbleEntrant>& InEntrants, const int32 InTeamSize[4], bool bInTimeCount, bool bInEntrantCamera, float InEntryZ,
	int32 InSlots)
{
	GM = InGM;
	Slots = FMath::Clamp(InSlots, 4, NM::MaxBodies);
	Entrants = InEntrants;
	bTimeCount = bInTimeCount;
	bEntrantCamera = bInEntrantCamera;
	EntryZ = InEntryZ;
	bTeamBattle = InTeamSize[0] != 0;
	NextIndex = FMath::Min(Slots, Entrants.Num());
	LockSlot = -1;
	bFreeze = false;
	for (int32 I = 0; I < Slots; ++I)
	{
		SlotIndex[I] = StartIndex(I, InTeamSize);
		TeamEnd[I] = bTeamBattle ? SlotIndex[I] + InTeamSize[I & 3] : 0;
		bTeamLast[I] = bTeamBattle && InTeamSize[I & 3] == 1;
		Result[I] = FNMRumbleSlotResult();
		const bool bCpu = GM->IsSlotCpu(I);
		Result[I].bHuman = !bCpu;
		Result[I].bCpu = bCpu;
		Result[I].EntrantIndex = SlotIndex[I];
	}
	UE_LOG(LogNMRumbleMatch, Log, TEXT("NMRUMBLE %d entrants, %d slots, time count %d, entrant camera %d, entry from z %.0f, teams %d %d %d %d"), Entrants.Num(), Slots,
		bTimeCount ? 1 : 0, bEntrantCamera ? 1 : 0, EntryZ, InTeamSize[0], InTeamSize[1], InTeamSize[2], InTeamSize[3]);
}

int32 UNMRumble::Remaining() const
{
	int32 Legal = 0;
	for (int32 I = 0; I < Slots; ++I)
	{
		const ANMWrestler* W = GM ? GM->GetWrestler(I) : nullptr;
		Legal += W && W->IsLegal() ? 1 : 0;
	}
	return FMath::Min(999, (Entrants.Num() - NextIndex) + Legal);
}

int32 UNMRumble::TeamLeft(int32 Slot) const
{
	Slot = SlotOf(Slot);
	const ANMWrestler* W = GM ? GM->GetWrestler(Slot) : nullptr;
	return TeamEnd[Slot] - SlotIndex[Slot] - (W && W->IsLegal() ? 0 : 1);
}

void UNMRumble::PreStep()
{
	CameraWord = 0;
	bNameCalled = false;
	const ANMReferee* Official = ANMReferee::Get(GM);
	if (!Official || !Official->IsFighting())
	{
		return;
	}
	for (int32 I = 0; I < Slots; ++I)
	{
		ANMWrestler* W = GM->GetWrestler(I);
		if (W && W->IsRumblePending() && W->GetLocationArea() == ENMLocation::Floor
			&& (W->GetFighterState() == ENMState::Idle || W->GetFighterState() == ENMState::Walk || W->GetFighterState() == ENMState::Down))
		{
			W->StartEntry(bTimeCount);
		}
	}
}

void UNMRumble::PostStep()
{
	if (CountdownStep >= 0)
	{
		if (!bCountdownOut)
		{
			CountdownStep = FMath::Min(CountdownStep + 1, 13);
			CountdownOff = CountdownSlide(CountdownStep);
		}
		else if (--CountdownStep < 0)
		{
			CountdownOff = 110;
			bCountdownOut = false;
		}
		else
		{
			CountdownOff = CountdownSlide(CountdownStep);
		}
	}
	if (bNameCalled)
	{
		if (NameOpen < 10 && ++NameOpen == 10)
		{
			if (ANMReferee* Official = ANMReferee::Get(GM))
			{
				Official->PlaySystemSfx(137);
			}
		}
	}
	else if (NameOpen > 0)
	{
		--NameOpen;
	}
	if (SwapSlot >= 0)
	{
		const int32 Slot = SwapSlot;
		SwapSlot = -1;
		ANMWrestler* Old = GM->GetWrestler(Slot);
		const int32 Index = Old ? Old->GetNextEntrant() : -1;
		if (Entrants.IsValidIndex(Index) && Entrants[Index].Actor)
		{
			GM->SwapEntrant(Slot, Entrants[Index].Actor, Index);
		}
		else
		{
			UE_LOG(LogNMRumbleMatch, Error, TEXT("NMRUMBLE slot %d has no entrant %d to take it"), Slot, Index);
			ReleaseLock(Slot);
			bFreeze = false;
		}
	}
}

void UNMRumble::NoteOut(int32 Slot)
{
	const ANMReferee* Official = ANMReferee::Get(GM);
	Result[SlotOf(Slot)].LastOutSeconds = Official ? Official->GetElapsedSeconds() : 0;
}

void UNMRumble::Book(ANMWrestler* Loser)
{
	if (!Loser)
	{
		return;
	}
	const int32 Slot = SlotOf(Loser->GetSlot());
	NoteOut(Slot);
	int32 Next = -1;
	if (bTeamBattle)
	{
		// With none left in the team the slot keeps its entrant index.
		if (SlotIndex[Slot] + 1 < TeamEnd[Slot])
		{
			Next = SlotIndex[Slot] + 1;
			if (Next == TeamEnd[Slot] - 1)
			{
				bTeamLast[Slot] = true;
			}
		}
	}
	else if (NextIndex < Entrants.Num() && !(GM && GM->IsStoryMatch() && GM->GetWrestler(0) && GM->GetWrestler(0)->IsLost()))
	{
		// A Championship Rumble books nobody once slot 0 is lost.
		Next = NextIndex++;
	}
	if (Entrants.IsValidIndex(Next))
	{
		SlotIndex[Slot] = Next;
		Result[Slot].EntrantIndex = Next;
		Loser->SetNextEntrant(Next);
		Loser->SetRumblePending(true);
		UE_LOG(LogNMRumbleMatch, Log, TEXT("NMRUMBLE %s (slot %d) is out; entrant %d of %d (%s) is booked into his record%s"), *Loser->GetDisplayName(), Slot,
			Next + 1, Entrants.Num(), *Entrants[Next].Row, bTeamBattle ? (bTeamLast[Slot] ? TEXT(": his team's last") : TEXT(": his team's next")) : TEXT(""));
	}
	else
	{
		// No entrant left: he stays lost, outside, a free body that can still hit people.
		if (!bTeamBattle)
		{
			SlotIndex[Slot] = 0;
		}
		Loser->SetNextEntrant(-1);
		Loser->SetLegal(false);
		// Not the game's rule, for a Ring Capacity above four: while more than three legal men are left, a man eliminated with nobody
		// to come is taken away as a booked slot is, and his body leaves the match. With four slots this never happens.
		int32 OthersLegal = 0;
		for (int32 I = 0; I < Slots; ++I)
		{
			const ANMWrestler* W = GM ? GM->GetWrestler(I) : nullptr;
			OthersLegal += W && W != Loser && W->IsLegal() && W->IsInMatch() ? 1 : 0;
		}
		if (!bTeamBattle && OthersLegal > 3)
		{
			Loser->SetRumblePending(true);
			Loser->SetRumbleRetiring(true);
		}
		UE_LOG(LogNMRumbleMatch, Log, TEXT("NMRUMBLE %s (slot %d) is out; nobody is left to come%s"), *Loser->GetDisplayName(), Slot,
			Loser->IsRumbleRetiring() ? *FString::Printf(TEXT(", %d others still in: he is taken away"), OthersLegal) : TEXT(""));
	}
}

bool UNMRumble::EndsMatch(int32 Slot) const
{
	// A Championship Rumble ends when slot 0, the player, is the one out.
	if (Slot == 0 && GM && GM->IsStoryMatch())
	{
		return true;
	}
	int32 In = 0;
	if (!bTeamBattle)
	{
		// Entrants still to book: no. Else fewer than two bodies that are not lost: yes.
		if (NextIndex < Entrants.Num())
		{
			return false;
		}
		for (int32 I = 0; I < Slots; ++I)
		{
			const ANMWrestler* W = GM->GetWrestler(I);
			In += W && !W->IsLost() ? 1 : 0;
		}
		return In < 2;
	}
	// Team Battle: fewer than three slots on their last member: no. The eliminated slot not on its last member: no.
	// Fewer than two slots that are not lost, booked or entering: yes.
	int32 OnLast = 0;
	for (int32 I = 0; I < 4; ++I)
	{
		OnLast += bTeamLast[I] ? 1 : 0;
	}
	if (OnLast < 3)
	{
		return false;
	}
	for (int32 I = 0; I < 4; ++I)
	{
		const ANMWrestler* W = GM->GetWrestler(I);
		In += W && (!W->IsLost() || W->IsRumblePending() || W->GetEntryStep() >= 0) ? 1 : 0;
	}
	if (!bTeamLast[SlotOf(Slot)])
	{
		return false;
	}
	return In < 2;
}

void UNMRumble::Count(int32 CreditSlot, int32 LoserSlot, int32 Code)
{
	// Each number goes to the half (human / CPU) of whoever has the slot at that moment.
	if (CreditSlot >= 0 && CreditSlot < Slots)
	{
		const ANMWrestler* C = GM->GetWrestler(CreditSlot);
		const bool bLost = C && C->IsLost();
		FNMRumbleHalf& H = GM->IsSlotCpu(CreditSlot) ? Result[CreditSlot].Cpu : Result[CreditSlot].Human;
		if (!bLost)
		{
			++H.Eliminations;
		}
		// A ring-out made by a man already out is counted again apart.
		if (Code & 0x4000) { ++H.Pins; }
		else if (Code & 0x2000) { ++H.Submissions; }
		else if (Code & 0x10000) { ++H.KOs; }
		else if (Code & 0x80000)
		{
			++H.RingOuts;
			if (bLost)
			{
				++H.RingOutsWhileLost;
			}
		}
		if (!bLost && LoserSlot >= 0 && LoserSlot < Slots)
		{
			++H.ByVictim[LoserSlot];
		}
	}
	if (LoserSlot >= 0 && LoserSlot < Slots)
	{
		FNMRumbleHalf& H = GM->IsSlotCpu(LoserSlot) ? Result[LoserSlot].Cpu : Result[LoserSlot].Human;
		++H.TimesEliminated;
	}
}

void UNMRumble::Mark(int32 Slot, bool bCpu)
{
	(bCpu ? Result[SlotOf(Slot)].bCpu : Result[SlotOf(Slot)].bHuman) = true;
}

void UNMRumble::WriteResult(int32 Decision, int32 WinnerSlot)
{
	// The name shown for a slot is its last entrant's.
	UNMGameInstance* GI = UNMGameInstance::Get(GM);
	const ANMReferee* Official = ANMReferee::Get(GM);
	if (!GI)
	{
		return;
	}
	FNMMatchSetup& S = GI->Setup;
	S.RumbleSlots = Slots;
	for (int32 I = 0; I < NM::MaxBodies; ++I)
	{
		S.RumbleResult[I] = FNMRumbleSlotResult();
	}
	for (int32 I = 0; I < Slots; ++I)
	{
		FNMRumbleSlotResult& R = Result[I];
		if (const ANMWrestler* W = GM->GetWrestler(I))
		{
			R.Row = GM->GetSpawnedRow(I);
			R.WrestlerId = GM->RosterIdOf(W);
			R.Costume = W->GetCostume();
			R.Health = FMath::Clamp(int32(W->GetCondition()), 0, 255);
		}
		S.RumbleResult[I] = R;
		FString HBy, CBy;
		for (int32 V = 0; V < Slots; ++V)
		{
			HBy += FString::Printf(TEXT(" %d"), R.Human.ByVictim[V]);
			CBy += FString::Printf(TEXT(" %d"), R.Cpu.ByVictim[V]);
		}
		UE_LOG(LogNMRumbleMatch, Log, TEXT("NMRUMBLE result slot %d: %s (entrant %d, type %d) human %d cpu %d | H made %d out %d pin %d sub %d ko %d ro %d (lost %d) by%s | C made %d out %d pin %d sub %d ko %d ro %d (lost %d) by%s | last out %d s, health %d"),
			I, *R.Row, R.EntrantIndex + 1, R.Costume, R.bHuman ? 1 : 0, R.bCpu ? 1 : 0,
			R.Human.Eliminations, R.Human.TimesEliminated, R.Human.Pins, R.Human.Submissions, R.Human.KOs, R.Human.RingOuts, R.Human.RingOutsWhileLost, *HBy,
			R.Cpu.Eliminations, R.Cpu.TimesEliminated, R.Cpu.Pins, R.Cpu.Submissions, R.Cpu.KOs, R.Cpu.RingOuts, R.Cpu.RingOutsWhileLost, *CBy, R.LastOutSeconds, R.Health);
	}
	S.bRumbleResult = true;
	S.RumbleClockSeconds = Official ? Official->GetElapsedSeconds() : 0;
	S.Decision = Decision;
	S.Winner = WinnerSlot;
	UE_LOG(LogNMRumbleMatch, Log, TEXT("NMRUMBLE result: decision 0x%X, winner slot %d, clock %d s, next entrant index %d of %d"), Decision, WinnerSlot, S.RumbleClockSeconds,
		NextIndex, Entrants.Num());
}

bool UNMRumble::TakeLock(int32 Slot)
{
	if (LockSlot >= 0 && LockSlot != Slot)
	{
		return false;
	}
	LockSlot = Slot;
	return true;
}

void UNMRumble::ReleaseLock(int32 Slot)
{
	if (LockSlot == Slot)
	{
		LockSlot = -1;
	}
}

void UNMRumble::ShowCountdown(int32 N)
{
	N = FMath::Clamp(N, 0, 10);
	CountdownN = N;
	if (CountdownStep < 0)
	{
		CountdownStep = 0;
		CountdownOff = CountdownSlide(0);
	}
	bCountdownOut = false;
	if (ANMReferee* Official = ANMReferee::Get(GM))
	{
		const TArray<int32>& Sfx = UNMMatchHudData::NoMercy().RumbleCountdownSounds;
		if (N <= 3 && Sfx.IsValidIndex(N))
		{
			Official->PlaySystemSfx(Sfx[N]);
		}
		if (N == 0)
		{
			Official->PlaySystemSfx(70);
		}
	}
}

void UNMRumble::HideCountdown()
{
	if (CountdownStep >= 0)
	{
		bCountdownOut = true;
	}
}

void UNMRumble::CallName(const ANMWrestler* W)
{
	if (W)
	{
		Named = W;
		bNameCalled = true;
	}
}
