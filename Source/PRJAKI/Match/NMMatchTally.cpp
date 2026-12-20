#include "Match/NMMatchTally.h"

#include "Wrestler/NMWrestler.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMTally, Log, All);

namespace
{
	FNMMatchFacts GTally;
	bool bGDecided = false;
	int32 GMinutes = -1;
	int32 GSeconds = -1;
}

void NMTally::BeginMatch()
{
	GTally = FNMMatchFacts();
	bGDecided = false;
	GMinutes = GSeconds = -1;
}

void NMTally::ClearSlot(int32 Slot)
{
	if (Slot < 0 || Slot > 3)
	{
		return;
	}
	for (int32 V = 0; V < 4; ++V)
	{
		GTally.Hits[Slot * 4 + V] = 0;
		GTally.WeaponHits[Slot * 4 + V] = 0;
	}
}

void NMTally::CountHit(const ANMWrestler* Attacker, const ANMWrestler* Victim, int32 Kind)
{
	if (!Attacker || !Victim || (Kind != 0 && Kind != 2))
	{
		return;
	}
	const int32 A = Attacker->GetSlot(), V = Victim->GetSlot();
	if (A < 0 || A > 3 || V < 0 || V > 3)
	{
		return;
	}
	int32* T = Kind == 2 ? GTally.WeaponHits : GTally.Hits;
	if (T[A * 4 + A] != 0xFFFF)
	{
		++T[A * 4 + A];
	}
	if (T[A * 4 + V] != 0xFFFF)
	{
		++T[A * 4 + V];
	}
	UE_LOG(LogNMTally, Log, TEXT("NMTALLY %s (slot %d) -> %s (slot %d) kind %d: total %d, on him %d"), *Attacker->GetDisplayName(), A, *Victim->GetDisplayName(), V,
		Kind, T[A * 4 + A], T[A * 4 + V]);
}

void NMTally::AddEndBits(int32 Bits)
{
	if ((GTally.EndBits & Bits) != Bits)
	{
		UE_LOG(LogNMTally, Log, TEXT("NMFACT end bits |= 0x%X"), Bits);
	}
	GTally.EndBits |= Bits;
}

void NMTally::NoteDecision(int32 Venue, int32 Minutes, int32 Seconds, int32 Bits)
{
	GTally.EndVenue = Venue;
	GTally.EndBits |= Bits;
	GMinutes = Minutes;
	GSeconds = Seconds;
	bGDecided = true;
	UE_LOG(LogNMTally, Log, TEXT("NMFACT decision: venue %d, clock %d:%02d, end bits 0x%X"), Venue, Minutes, Seconds, GTally.EndBits);
}

bool NMTally::IsDecided()
{
	return bGDecided;
}

const FNMMatchFacts& NMTally::Get()
{
	return GTally;
}

int32 NMTally::DecisionMinutes()
{
	return GMinutes;
}

int32 NMTally::DecisionSeconds()
{
	return GSeconds;
}

FString NMTally::Describe(const FNMMatchFacts& F)
{
	FString H, WH, C;
	for (int32 I = 0; I < 16; ++I)
	{
		H += FString::Printf(TEXT("%s%d"), I == 0 ? TEXT("") : (I % 4 == 0 ? TEXT("/") : TEXT(",")), F.Hits[I]);
		WH += FString::Printf(TEXT("%s%d"), I == 0 ? TEXT("") : (I % 4 == 0 ? TEXT("/") : TEXT(",")), F.WeaponHits[I]);
	}
	for (int32 S = 0; S < 4; ++S)
	{
		const uint8* B = F.EndCondition[S].Bytes;
		C += FString::Printf(TEXT(" c%d=%02x,%d,%d,%d,%d,%d,%d,%d"), S, B[0], B[1], B[2], B[3], B[4], B[5], B[6], B[7]);
	}
	return FString::Printf(TEXT("valid %d venue %d bits 0x%X (bleeding %d%d%d%d table %d runin %d%d) hits %s weapon %s rumble %d made %d,%d,%d,%d%s"),
		F.bValid ? 1 : 0, F.EndVenue, F.EndBits, F.WasBleeding(0) ? 1 : 0, F.WasBleeding(1) ? 1 : 0, F.WasBleeding(2) ? 1 : 0, F.WasBleeding(3) ? 1 : 0,
		F.TableBroken() ? 1 : 0, (F.EndBits & 1) ? 1 : 0, (F.EndBits & 2) ? 1 : 0, *H, *WH, F.RumbleEntrants, F.RumbleEliminationsMade[0],
		F.RumbleEliminationsMade[1], F.RumbleEliminationsMade[2], F.RumbleEliminationsMade[3], *C);
}
