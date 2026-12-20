// Championship mode's side of the match (Docs/PRJAKI_Championship.md). Dev switches for a direct boot (slots are match slots 0..3):
//   -NMStory=<chapter type 0..19> with -NMStoryRows=a,b,c,d -NMStoryPads -NMStoryRules=<24 hex> -NMStoryBelt -NMStoryCount -NMStoryVenue
//   -NMStoryDoorsClosed -NMRunInRule -NMStoryInterference -NMStoryCpuLevel -NMEntrantCpuLevels -NMEntrances=0|1
//   -NMStartCondition<slot>=b0,...,b7 -NMBeltCarried<slot> -NMRunInGate<slot> -NMRunIns=<row>,<row> -NMRunInPads=<pad>,<pad>

#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchData.h"
#include "Core/NMTableAsset.h"
#include "Match/NMMatchGameModePrivate.h"
#include "Match/NMMatchTally.h"
#include "Match/NMMatchRules.h"
#include "Match/NMReferee.h"
#include "Match/Types/RoyalRumble/NMRumble.h"
#include "Wrestler/NMWrestler.h"
#include "Core/NMData.h"
#include "Core/NMGameInstance.h"
#include "Core/NMTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	struct FStoryKindTTables
	{
		int32 F[20] = {};
		int32 E[20] = {};
	};
	const FStoryKindTTables& StoryKindT()
	{
		static TNMTableCache<FStoryKindTTables> Cache;
		return Cache.Get([](FStoryKindTTables& T)
		{
			const UNMMatchRulesData& D = UNMMatchRulesData::Get() ? *UNMMatchRulesData::Get() : *GetDefault<UNMMatchRulesData>();
			(void)D;
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			(void)Ints; (void)Floats;
			for (int32 I = 0; I < 20 && I < D.ChapterKinds.Num(); ++I) { T.F[I] = D.ChapterKinds[I].MatchKind; T.E[I] = D.ChapterKinds[I].Entrants; }
		});
	}
}

namespace
{
	int32 StoryNum(FString S)
	{
		S.TrimStartAndEndInline();
		if (S.StartsWith(TEXT("0x")) || S.StartsWith(TEXT("0X")))
		{
			return int32(FCString::Strtoi(*S.RightChop(2), nullptr, 16));
		}
		for (TCHAR C : S)
		{
			if ((C >= 'a' && C <= 'f') || (C >= 'A' && C <= 'F'))
			{
				return int32(FCString::Strtoi(*S, nullptr, 16));
			}
		}
		return FCString::Atoi(*S);
	}

	/** func_800EE640's kind word for a chapter type */
	void KindOfType(int32 Type, int32& Flags, int32& Entrants)
	{
		const int32 T = FMath::Clamp(Type, 0, 19);
		Flags = StoryKindT().F[T];
		Entrants = StoryKindT().E[T];
	}

	const UNMGameInstance* SetupGI(const UObject* Ctx)
	{
		const UNMGameInstance* GI = UNMGameInstance::Get(Ctx);
		return GI && GI->Setup.bActive ? GI : nullptr;
	}
}

void ANMMatchGameMode::ApplyStoryProbe(UNMGameInstance* GI, const UNMRosterData* Table)
{
	const TCHAR* Cmd = FCommandLine::Get();
	int32 Type = -1;
	bStoryProbe = false;
	if (!GI || !Table || !FParse::Value(Cmd, TEXT("NMStory="), Type) || Type < 0 || Type > 19)
	{
		return;
	}
	bStoryProbe = true;
	FNMMatchSetup S;
	S.bActive = true;
	S.StoryChapter = 0;
	int32 Flags = 0x1000, Entrants = 2;
	KindOfType(Type, Flags, Entrants);
	const bool bRef = (Flags & int32(NMMatchType::GuestReferee)) != 0;
	const bool bList = Entrants == 0;
	TArray<FString> Rows, Pool;
	FString List;
	if (FParse::Value(Cmd, TEXT("NMStoryRows="), List, false))
	{
		List.ParseIntoArray(Rows, TEXT(","));
	}
	for (const TSoftObjectPtr<UNMWrestlerData>& Soft : Table->Wrestlers)
	{
		const UNMWrestlerData* D = Soft.LoadSynchronous();
		if (D && D->Moveset && D->Attributes.HasBody())
		{
			Pool.Add(Soft.GetAssetName().RightChop(3));
		}
	}
	if (Pool.Num() == 0)
	{
		return;
	}
	int32 Count = bList ? 30 : Entrants;
	FParse::Value(Cmd, TEXT("NMStoryCount="), Count);
	Count = FMath::Clamp(Count, bList ? 4 : Entrants, 101);
	for (int32 I = 0; Rows.Num() < Count; ++I)
	{
		const FString& Next = Pool[I % Pool.Num()];
		if (!Rows.Contains(Next) || I >= Pool.Num())
		{
			Rows.Add(Next);
		}
	}
	int32 Pads[4] = { bRef ? 0 : 1, 0, 0, 0 };
	TArray<FString> PadParts;
	if (FParse::Value(Cmd, TEXT("NMStoryPads="), List, false) && List.ParseIntoArray(PadParts, TEXT(",")) > 0)
	{
		for (int32 I = 0; I < 4 && I < PadParts.Num(); ++I)
		{
			Pads[I] = FMath::Clamp(FCString::Atoi(*PadParts[I]), 0, 4);
		}
	}
	const int32 InMatch = bRef ? Entrants - 1 : FMath::Min(Entrants == 0 ? 4 : Entrants, 4);
	for (int32 Slot = 0; Slot < InMatch && Slot < Rows.Num(); ++Slot)
	{
		if (Rows[Slot] == TEXT("-"))
		{
			continue;
		}
		S.Row[Slot] = Rows[Slot];
		const UNMWrestlerData* D = Table->FindWrestler(Rows[Slot]);
		S.WrestlerId[Slot] = D ? D->Attributes.WrestlerId : 0;
		S.Costume[Slot] = 0;
		S.Controller[Slot] = Pads[Slot];
	}
	if (bRef && Rows.IsValidIndex(Entrants - 1))
	{
		S.RefRow = Rows[Entrants - 1];
		const UNMWrestlerData* D = Table->FindWrestler(S.RefRow);
		S.RefId = D ? D->Attributes.WrestlerId : 0;
	}
	if (Flags & int32(NMMatchType::RoyalRumble))
	{
		S.EntrantCount = Count;
		S.RumbleSlots = 4;
		for (int32 I = 0; I < Count; ++I)
		{
			S.EntrantRows.Add(Rows[I]);
			S.EntrantCostumes.Add(0);
		}
		TArray<FString> Lv;
		if (FParse::Value(Cmd, TEXT("NMEntrantCpuLevels="), List, false) && List.ParseIntoArray(Lv, TEXT(",")) > 0)
		{
			for (const FString& L : Lv)
			{
				S.EntrantCpuLevels.Add(FCString::Atoi(*L));
			}
		}
	}
	int32 Belt = -1;
	FParse::Value(Cmd, TEXT("NMStoryBelt="), Belt);
	S.Belt = Belt >= 0 && Belt < 7 ? Belt : -1;
	S.MatchFlags = Flags | int32(NMMatchType::Championship) | (S.Belt >= 0 ? int32(NMMatchType::Belt) : 0);
	// rows 15..44 are the story's own: give them with -NMStoryRules
	S.bRules = true;
	FMemory::Memcpy(S.Rules, FNMMatchRules::BuiltInRow(FNMMatchRules::RuleSetSlotOf(Flags)), 12);
	S.Rules[12] = 0;
	FString Hex;
	if (FParse::Value(Cmd, TEXT("NMStoryRules="), Hex, false) && Hex.Len() >= 24)
	{
		for (int32 I = 0; I < 12; ++I)
		{
			S.Rules[I] = uint8(FCString::Strtoi(*Hex.Mid(I * 2, 2), nullptr, 16));
		}
	}
	S.Arena = 0;
	FParse::Value(Cmd, TEXT("NMArenaId="), S.Arena);
	FParse::Value(Cmd, TEXT("NMStoryVenue="), S.StartVenue);
	S.bDoorsClosed = FParse::Param(Cmd, TEXT("NMStoryDoorsClosed"));
	S.bRunInRule = true;
	S.bStoryInterference = Type == 14 || Type == 15 || Type == 18 || Type == 19;
	GI->Setup = S;
	UE_LOG(LogNMMatch, Log, TEXT("NMSTORY probe setup: chapter type %d, flags 0x%X, rows %s / %s / %s / %s%s, pads %d %d %d %d, entrants %d, belt %d"), Type, S.MatchFlags,
		*S.Row[0], *S.Row[1], *S.Row[2], *S.Row[3], bRef ? *FString::Printf(TEXT(", referee %s"), *S.RefRow) : TEXT(""), S.Controller[0], S.Controller[1],
		S.Controller[2], S.Controller[3], S.EntrantCount, S.Belt);
}

void ANMMatchGameMode::StartStorySlots(const UNMGameInstance* GI)
{
	const TCHAR* Cmd = FCommandLine::Get();
	const FNMMatchSetup* S = GI && GI->Setup.bActive ? &GI->Setup : nullptr;
	bStorySetup = S && ((uint32(S->MatchFlags) & NMMatchType::Championship) || S->StoryChapter >= 0 || S->bRunInRule);
	bStory = bStorySetup || FParse::Param(Cmd, TEXT("NMRunInRule"));
	bFactsWritten = false;
	// func_80113E30(0)
	NMTally::BeginMatch();
	if (UNMGameInstance* WGI = const_cast<UNMGameInstance*>(GI))
	{
		WGI->Setup.Facts = FNMMatchFacts();
	}
	// func_800EBC40
	for (int32 Slot = 0; Slot < 4; ++Slot)
	{
		FNMBodyCondition C = bStorySetup ? S->StartCondition[Slot] : FNMBodyCondition();
		bool bSet = bStorySetup;
		FString Spec;
		TArray<FString> Parts;
		if (FParse::Value(Cmd, *FString::Printf(TEXT("NMStartCondition%d="), Slot), Spec, false) && Spec.ParseIntoArray(Parts, TEXT(",")) > 0)
		{
			for (int32 B = 0; B < 8 && B < Parts.Num(); ++B)
			{
				C.Bytes[B] = uint8(FMath::Clamp(StoryNum(Parts[B]), 0, 255));
			}
			bSet = true;
		}
		if (!bSet)
		{
			continue;
		}
		ANMReferee::FSlotSave& Save = ANMReferee::SlotSave(Slot);
		FMemory::Memcpy(Save.B, C.Bytes, 8);
		UE_CLOG(!C.IsDefault(), LogNMMatch, Log, TEXT("NMSTORY slot %d starts in %d,%d,%d,%d,%d,%d,%d,%d (func_800EBC40 -> D_80097FB8)"), Slot, C.Bytes[0], C.Bytes[1],
			C.Bytes[2], C.Bytes[3], C.Bytes[4], C.Bytes[5], C.Bytes[6], C.Bytes[7]);
	}
	UE_CLOG(bStory, LogNMMatch, Log, TEXT("NMSTORY a Championship match (kind 0x400000)%s"), bStorySetup ? *FString::Printf(TEXT(": chapter %d's setup"), S->StoryChapter)
		: TEXT(" (-NMRunInRule)"));
}

void ANMMatchGameMode::StartStoryRules(const UNMGameInstance* GI)
{
	// func_80135EE8 in mode 8
	if (!bStory)
	{
		return;
	}
	const TCHAR* Cmd = FCommandLine::Get();
	MatchRules.MatchFlags |= int32(NMMatchType::Story);
	if ((bStorySetup && GI->Setup.bStoryInterference) || FParse::Param(Cmd, TEXT("NMStoryInterference")))
	{
		MatchRules.ForcedRuleBits |= int32(NMRule::Interference);
	}
	if ((bStorySetup && GI->Setup.bDoorsClosed) || FParse::Param(Cmd, TEXT("NMDoorsClosed")))
	{
		MatchRules.ForcedRuleBits |= 0x200000;
	}
	UE_LOG(LogNMMatch, Log, TEXT("NMSTORY rules: %s (forced 0x%X)"), *MatchRules.Describe(), MatchRules.ForcedRuleBits);
}

int32 ANMMatchGameMode::StoryCpuLevel(int32 Level) const
{
	const UNMGameInstance* GI = SetupGI(this);
	int32 L = bStorySetup && GI && GI->Setup.CpuLevel >= 0 ? GI->Setup.CpuLevel : Level;
	FParse::Value(FCommandLine::Get(), TEXT("NMStoryCpuLevel="), L);
	UE_CLOG(L != Level, LogNMMatch, Log, TEXT("NMSTORY CPU level %d (chapter +0xB) for every CPU slot"), L);
	return L;
}

int32 ANMMatchGameMode::StoryEntrances() const
{
	const UNMGameInstance* GI = SetupGI(this);
	int32 E = bStorySetup && GI ? GI->Setup.Entrances : -1;
	FParse::Value(FCommandLine::Get(), TEXT("NMEntrances="), E);
	UE_CLOG(E >= 0, LogNMMatch, Log, TEXT("NMSTORY entrances %s (chapter flag 8: D_800457A0 = %d)"), E == 1 ? TEXT("on") : TEXT("off"), E == 1 ? -2 : -9);
	return E;
}

bool ANMMatchGameMode::GetStoryBelt(int32 Slot, int32& Out) const
{
	if (Slot < 0 || Slot > 3)
	{
		return false;
	}
	FString V;
	if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMBeltCarried%d="), Slot), V))
	{
		Out = StoryNum(V);
		return true;
	}
	const UNMGameInstance* GI = SetupGI(this);
	if (bStorySetup && GI)
	{
		Out = GI->Setup.BeltCarried[Slot];
		return true;
	}
	return false;
}

int32 ANMMatchGameMode::GetRunInGate(int32 Slot) const
{
	if (Slot < 0 || Slot > 3)
	{
		return 0;
	}
	const UNMGameInstance* GI = SetupGI(this);
	int32 G = bStorySetup && GI ? GI->Setup.RunInGate[Slot] : 0;
	FString V;
	if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMRunInGate%d="), Slot), V))
	{
		G = StoryNum(V);
	}
	return G;
}

int32 ANMMatchGameMode::GetEntrantCpuLevel(int32 EntrantIndex) const
{
	const UNMGameInstance* GI = SetupGI(this);
	if (bStorySetup && GI && GI->Setup.EntrantCpuLevels.IsValidIndex(EntrantIndex))
	{
		return GI->Setup.EntrantCpuLevels[EntrantIndex];
	}
	FString List;
	TArray<FString> Lv;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMEntrantCpuLevels="), List, false) && List.ParseIntoArray(Lv, TEXT(",")) > EntrantIndex && EntrantIndex >= 0)
	{
		return FCString::Atoi(*Lv[EntrantIndex]);
	}
	return CpuLevel;
}

void ANMMatchGameMode::NoteDecisionFacts()
{
	// func_80118A20
	if (NMTally::IsDecided())
	{
		return;
	}
	int32 Bits = 0;
	for (const ANMWrestler* W : Wrestlers)
	{
		const int32 Slot = W ? W->GetSlot() : -1;
		if (Slot < 0 || Slot > 3 || W->IsOffStage())
		{
			continue;
		}
		Bits |= W->IsBleeding() ? (4 << Slot) : 0;
	}
	if ((uint32(MatchRules.MatchFlags) & NMMatchType::Single) && Wrestlers.Num() >= 2)
	{
		Bits |= Wrestlers[0]->HasRunInCome() ? 1 : 0;
		Bits |= Wrestlers[1]->HasRunInCome() ? 2 : 0;
	}
	NMTally::NoteDecision(NM::Venue(), Referee ? Referee->GetClockMinutes() : 0, Referee ? Referee->GetClockSeconds() : 0, Bits);
}

void ANMMatchGameMode::WriteFacts(FNMMatchSetup* Setup, bool bDecided)
{
	if (!Setup || bFactsWritten)
	{
		return;
	}
	bFactsWritten = true;
	FNMMatchFacts F = NMTally::Get();
	F.bValid = bDecided;
	if (bDecided)
	{
		if (bRumble && Rumble)
		{
			F.RumbleEntrants = Rumble->GetCount();
			for (int32 K = 0; K < 4; ++K)
			{
				const FNMRumbleSlotResult& R = Rumble->GetResult(K);
				F.RumbleEliminationsMade[K] = R.Cpu.Eliminations + R.Human.Eliminations;
			}
		}
		for (const ANMWrestler* W : Wrestlers)
		{
			const int32 Slot = W ? W->GetSlot() : -1;
			if (Slot < 2 || Slot > 3 || W->GetSideRole() == 0)
			{
				continue;
			}
			ANMReferee::FSlotSave& Save = ANMReferee::SlotSave(Slot);
			Save.B[0] = uint8(FMath::Clamp(int32(W->GetCondition()), 0, 255));
			Save.B[1] = uint8(int32(W->GetBodyPart(0)));
			Save.B[4] = uint8(int32(W->GetBodyPart(1)));
			Save.B[2] = uint8(int32(W->GetBodyPart(2)));
			Save.B[3] = uint8(int32(W->GetBodyPart(3)));
			Save.B[5] = uint8(int32(W->GetBodyPart(4)));
			Save.B[6] = W->IsBleeding() ? 1 : 0;
			Save.B[7] = uint8(W->GetTiredPart());
		}
		for (int32 Slot = 0; Slot < 4; ++Slot)
		{
			FMemory::Memcpy(F.EndCondition[Slot].Bytes, ANMReferee::SlotSave(Slot).B, 8);
		}
	}
	Setup->Facts = F;
	UE_LOG(LogNMMatch, Log, TEXT("NMFACTS decision 0x%X clock %d:%02d (at the decision %d:%02d) story %d | %s"), Referee ? Referee->GetDecision() : 0,
		Referee ? Referee->GetClockMinutes() : 0, Referee ? Referee->GetClockSeconds() : 0, NMTally::DecisionMinutes(), NMTally::DecisionSeconds(), bStory ? 1 : 0,
		*NMTally::Describe(F));
}

