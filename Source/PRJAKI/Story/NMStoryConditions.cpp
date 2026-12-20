
#include "Story/NMStoryConditions.h"

namespace NMStoryConditions
{
	int32 ResultCode(const FNMStoryMatchView& V)
	{
		const uint32 D = V.Decision;
		if (D == 0)
		{
			return 0;
		}
		if ((V.Kind & 4) == 0)
		{
			if ((V.Kind & 0xA) == 0)
			{
				return (D & 1) ? 1 : (D & 2) ? 2 : 3;
			}
			// the port's match may give the side in WinnerTeam instead of the word
			return (D & 0x200) || V.WinnerTeam == 0 ? 1 : (D & 0x100) || V.WinnerTeam == 1 ? 2 : 3;
		}
		int32 C = (D & 1) ? 1 : (D & 2) ? 2 : (D & 4) ? 3 : 0xF;
		C |= (D & 0x10) ? 4 : (D & 0x20) ? 8 : (D & 0x40) ? 0xC : 0;
		return C;
	}

	int32 PlayerResult(int32 R, const FNMStoryMatchView& V)
	{
		const uint32 P = uint32(V.Player);
		if ((V.Kind & 4) == 0)
		{
			// a handicap with the player as the lone man: 1 and 2 swap for him
			if ((V.Kind & 8) != 0 && uint32(V.SlotId[2]) == P)
			{
				return R == 1 ? 2 : R == 2 ? 1 : R;
			}
			return R;
		}
		if (uint32(V.SlotId[0]) == P && (R & 3) == 1)
		{
			return 1;
		}
		if (uint32(V.SlotId[1]) == P && (R & 3) == 2)
		{
			return 1;
		}
		if (uint32(V.SlotId[2]) == P && (R & 3) == 3)
		{
			return 1;
		}
		return 2;
	}

	int32 RivalResult(int32 R, const FNMStoryMatchView& V)
	{
		if (uint32(V.SlotId[0]) == uint32(V.Rival))
		{
			return R;
		}
		return R == 1 ? 2 : R == 2 ? 1 : R;
	}

	static int32 Holds(bool b)
	{
		return b ? -1 : 1;
	}

	int32 TestGroup(uint32 Value, int32 R, const FNMStoryMatchView& V)
	{
		const uint32 D = V.Decision;
		switch (Value)
		{
		case 1: return Holds(PlayerResult(R, V) == 1);
		case 2: return Holds(PlayerResult(R, V) == 2);
		case 4: return Holds(PlayerResult(R, V) != 2);
		case 5: return Holds(RivalResult(R, V) != 2);
		case 6: return Holds(RivalResult(R, V) == 2 && (D & 0xA0000) != 0);
		case 0x1000: return Holds(V.Minutes < 3);
		case 0x2000: return Holds(V.Minutes < 5);
		case 0x10000: return Holds(V.Choice == 0);
		case 0x20000: return Holds(V.Choice == 1);
		case 0x30000: return Holds(V.Choice == 2);
		case 0x40000: return Holds(V.Choice == 3);
		case 0x100000: return Holds((D & 1) != 0);
		case 0x200000: return Holds((D & 0x10) != 0);
		case 0x400000: return Holds((D & 2) != 0);
		case 0x800000: return Holds((D & 4) != 0);
		case 0x1000000: return Holds((D & 0x40) != 0);
		case 0x2000000:
			return Holds(((D & 0x10) && (V.EndBits & 4)) || ((D & 0x20) && (V.EndBits & 8)) || ((D & 0x40) && (V.EndBits & 0x10)) ||
				((D & 0x80) && (V.EndBits & 0x20)));
		case 0x4000000: return Holds((V.EndBits & 0x40) != 0);
		case 0x10000000: return Holds(V.EndVenue == 0x17);
		case 0x20000000: return Holds((D & 0x4000) != 0);
		case 0x40000000: return Holds(V.Completion == 100);
		case 0x80000000: return Holds(V.Completion != 100);
		default: return 1;
		}
	}

	int32 TestPlacing(uint32 Value, const FNMStoryMatchView& V)
	{
		int32 Placing = V.Entrants;
		for (int32 K = 0; K < 4; ++K)
		{
			Placing -= V.Eliminations[K];
		}
		Placing += (V.Decision & 1) == 0 ? 1 : 0;
		switch (Value)
		{
		case 0x10: return Holds((V.Decision & 1) != 0);
		case 0x20: return Holds(Placing < 13);
		case 0x30: return Holds(Placing < 16);
		case 0x40: return Holds(Placing < 25);
		default: return 1;
		}
	}

	int32 TestHits(uint32 Value, const FNMStoryMatchView& V)
	{
		int32 Slot = 0;
		for (int32 K = 0; K < 4; ++K)
		{
			if (uint32(V.SlotId[K]) == uint32(V.Player))
			{
				Slot = K;
				break;
			}
		}
		const int32* Row = ((Value & 0x400) ? V.WeaponHits : V.Hits) + Slot * 4;
		int32 S = 0;
		for (int32 K = 0; K < 4; ++K)
		{
			if (V.Decision & (0x10u << K))
			{
				S += Row[K];
			}
		}
		if ((Value & 0x800) == 0)
		{
			for (int32 K = 0; K < 4; ++K)
			{
				if ((V.Decision & (0x10u << K)) && Row[K] < S)
				{
					S = Row[K];
				}
			}
		}
		switch (Value & 0x300)
		{
		case 0x200: return Holds(S >= 5);
		case 0x100: return Holds(S != 0);
		case 0x300: return Holds(S > 9);
		default: return Holds(S == 0);
		}
	}

	bool WordHolds(uint32 Word, int32 R, const FNMStoryMatchView& V)
	{
		int32 Answer = 0;
		for (int32 I = 0; I < 32; ++I)
		{
			const uint32 Mask = I < 5 ? GroupMasks[I] : I < 0x14 ? 0u : 1u << I;
			if ((Word & Mask) == 0)
			{
				continue;
			}
			Answer = I == 2 ? TestPlacing(Word & 0x70, V) : I == 3 ? TestHits(Word & 0xF00, V) : TestGroup(Word & Mask, R, V);
			if (Answer == 1)
			{
				return false;
			}
		}
		return Answer < 0;
	}

	int32 SelectOutcome(const UNMStoryChapterNode& Chapter, int32 R, const FNMStoryMatchView& V)
	{
		for (int32 I = 0; I < Chapter.Outcomes.Num(); ++I)
		{
			const UNMStoryOutcomeNode* O = Chapter.Outcomes[I];
			if (O && (O->IsOtherwise() || WordHolds(O->Word(), R, V)))
			{
				return I;
			}
		}
		return -1;
	}

	bool ConditionsOf(uint32 Word, UObject* Outer, TArray<TObjectPtr<UNMStoryCondition>>& Out)
	{
		bool bAll = true;
		if (const uint32 G = Word & GroupMasks[0])
		{
			UNMStoryCondResult* C = NewObject<UNMStoryCondResult>(Outer, NAME_None, RF_Transactional);
			const int32 Idx = G == 1 ? 0 : G == 2 ? 1 : G == 4 ? 2 : G == 5 ? 3 : G == 6 ? 4 : -1;
			bAll &= Idx >= 0;
			C->Result = ENMStoryResult(FMath::Max(Idx, 0));
			Out.Add(C);
		}
		if (const uint32 G = Word & GroupMasks[1])
		{
			UNMStoryCondTime* C = NewObject<UNMStoryCondTime>(Outer, NAME_None, RF_Transactional);
			bAll &= G == 0x1000 || G == 0x2000;
			C->Time = G == 0x2000 ? ENMStoryMatchTime::Under5 : ENMStoryMatchTime::Under3;
			Out.Add(C);
		}
		if (const uint32 G = Word & GroupMasks[2])
		{
			UNMStoryCondPlacing* C = NewObject<UNMStoryCondPlacing>(Outer, NAME_None, RF_Transactional);
			bAll &= G >= 0x10 && G <= 0x40;
			C->Placing = ENMStoryPlacing(FMath::Clamp(int32(G >> 4) - 1, 0, 3));
			Out.Add(C);
		}
		if (const uint32 G = Word & GroupMasks[3])
		{
			UNMStoryCondHits* C = NewObject<UNMStoryCondHits>(Outer, NAME_None, RF_Transactional);
			C->Kind = (G & 0x400) ? ENMStoryHitsKind::WeaponHits : ENMStoryHitsKind::Hits;
			C->Over = (G & 0x800) ? ENMStoryHitsOver::Sum : ENMStoryHitsOver::Least;
			C->Count = ENMStoryHitsCount((G >> 8) & 3);
			Out.Add(C);
		}
		if (const uint32 G = Word & GroupMasks[4])
		{
			UNMStoryCondChoice* C = NewObject<UNMStoryCondChoice>(Outer, NAME_None, RF_Transactional);
			bAll &= G >= 0x10000 && G <= 0x40000;
			C->Choice = FMath::Clamp(int32(G >> 16), 1, 4);
			Out.Add(C);
		}
		static const uint32 FactBits[11] = { 0x100000, 0x200000, 0x400000, 0x800000, 0x1000000, 0x2000000, 0x4000000, 0x10000000, 0x20000000,
			0x40000000, 0x80000000u };
		uint32 Bits = Word & 0xFFF00000u;
		for (int32 F = 0; F < 11; ++F)
		{
			if (Bits & FactBits[F])
			{
				UNMStoryCondFact* C = NewObject<UNMStoryCondFact>(Outer, NAME_None, RF_Transactional);
				C->Fact = ENMStoryFact(F);
				Out.Add(C);
				Bits &= ~FactBits[F];
			}
		}
		bAll &= Bits == 0;
		uint32 Back = 0;
		for (const UNMStoryCondition* C : Out)
		{
			Back |= C->Word();
		}
		return bAll && Back == (Word & (GroupMasks[0] | GroupMasks[1] | GroupMasks[2] | GroupMasks[3] | GroupMasks[4] | 0xFFF00000u));
	}
}
