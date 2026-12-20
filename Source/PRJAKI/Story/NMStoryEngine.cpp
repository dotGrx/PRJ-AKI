// Each function follows the No Mercy function it names; the comments say where the port can't do the same.

#include "Story/NMStoryEngine.h"

#include "Core/NMData.h"
#include "Core/NMGameInstance.h"
#include "FrontEnd/NMFrontEnd.h"
#include "Match/NMMatchRules.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMStoryEngine, Log, All);

namespace NMStoryRoster
{
	static TMap<int32, FString>& Map()
	{
		static TMap<int32, FString> M;
		static bool bBuilt = false;
		if (!bBuilt)
		{
			const UNMRosterData* Roster = UNMRosterData::Get();
			if (!Roster)
			{
				return M;
			}
			bBuilt = true;
			for (const TSoftObjectPtr<UNMWrestlerData>& W : Roster->Wrestlers)
			{
				FString Row = W.GetAssetName();
				Row.RemoveFromStart(TEXT("CH_"));
				const int32 Id = IdOfRow(Row);
				if (Id != 0 && !M.Contains(Id & 0xFFF))
				{
					M.Add(Id & 0xFFF, Row);
				}
			}
		}
		return M;
	}

	int32 IdOfRow(const FString& Row)
	{
		if (Row.IsEmpty())
		{
			return 0;
		}
		int32 Id = ANMFrontEndGameMode::IdOfRow(Row);
		if (Id == 0)
		{
			// a new character gets 0xE00 + its place in the roster, which no NM id uses
			if (const UNMRosterData* Roster = UNMRosterData::Get())
			{
				if (const UNMWrestlerData* W = Roster->FindWrestler(Row))
				{
					Id = W->Attributes.WrestlerId;
				}
				if ((Id & 0xFFF) == 0)
				{
					const FString Asset = TEXT("CH_") + Row;
					const int32 Index = Roster->Wrestlers.IndexOfByPredicate([&Asset](const TSoftObjectPtr<UNMWrestlerData>& W) { return W.GetAssetName() == Asset; });
					Id = Index >= 0 ? 0xE00 + Index : 0;
				}
			}
		}
		return Id & 0xFFF;
	}

	FString RowOfId(int32 Id)
	{
		const FString* R = Map().Find(Id & 0xFFF);
		return R ? *R : FString();
	}

	FNMStoryCast CastOf(int32 Packed)
	{
		FNMStoryCast C;
		C.Id = Packed & 0xFFF;
		C.Costume = (Packed >> 12) & 3;
		C.Row = C.Id != 0 ? RowOfId(C.Id) : FString();
		return C;
	}

	TArray<int32> RosterIds()
	{
		TArray<int32> Ids;
		Map().GetKeys(Ids);
		Ids.Sort();
		return Ids;
	}
}

UNMSaveGame* FNMStoryEngine::Save() const
{
	return BB.Save;
}

const UNMStoryChapterNode* FNMStoryEngine::CurrentChapter() const
{
	return Data ? Data->FindChapter(BB.Record.Chapter) : nullptr;
}

void FNMStoryEngine::Event(ENMStoryEvent E, int32 Value, const FString& Text, int32 Scene)
{
	FNMStoryEventInfo I;
	I.Event = E;
	I.Chapter = BB.Record.Chapter;
	I.Scene = Scene;
	I.Value = Value;
	I.Text = Text;
	Events.Add(I);
}

FString FNMStoryEngine::RowOf(int32 Packed) const
{
	return bResolveRows && (Packed & 0xFFF) != 0 ? NMStoryRoster::RowOfId(Packed & 0xFFF) : FString();
}

FString FNMStoryEngine::NameOf(int32 Packed) const
{
	const FString Row = RowOf(Packed);
	return Row.IsEmpty() ? FString::Printf(TEXT("0x%03X"), Packed & 0xFFF) : FString::Printf(TEXT("%s:%d"), *Row, (Packed >> 12) & 3);
}

FNMStoryCast FNMStoryEngine::MakeCast(int32 Packed) const
{
	FNMStoryCast C;
	C.Id = Packed & 0xFFF;
	C.Costume = (Packed >> 12) & 3;
	C.Row = RowOf(Packed);
	return C;
}

static FNMBodyCondition DefaultBlock()
{
	return FNMBodyCondition();
}

bool FNMStoryEngine::IsSeen(int32 Chapter) const
{
	const UNMSaveGame* S = Save();
	return S && Chapter >= 0 && (Chapter >> 3) < S->ChaptersSeen.Num() && (S->ChaptersSeen[Chapter >> 3] >> (Chapter & 7) & 1) != 0;
}

void FNMStoryEngine::MarkSeen(int32 Chapter)
{
	UNMSaveGame* S = Save();
	if (S && Chapter >= 0 && (Chapter >> 3) < UNMSaveGame::NumChaptersSeenBytes)
	{
		if (S->ChaptersSeen.Num() < UNMSaveGame::NumChaptersSeenBytes)
		{
			S->ChaptersSeen.SetNumZeroed(UNMSaveGame::NumChaptersSeenBytes);
		}
		S->ChaptersSeen[Chapter >> 3] |= uint8(1 << (Chapter & 7));
	}
}

int32 FNMStoryEngine::Completion(int32 Title) const
{
	const UNMStoryGraph* T = Data ? Data->GetTitle(Title) : nullptr;
	if (!T)
	{
		return 0;
	}
	int32 Seen = 0, All = 0;
	for (const UNMStoryChapterNode* C : T->Chapters())
	{
		Seen += IsSeen(C->Number) ? 1 : 0;
		++All;
	}
	return All == 0 ? 0 : Seen * 100 / All;
}

bool FNMStoryEngine::IsUnlocked(int32 Bit) const
{
	const UNMSaveGame* S = Save();
	if (!S)
	{
		return false;
	}
	if (Bit >= 0 && Bit < 12)
	{
		return (S->WrestlerUnlocks >> Bit & 1) != 0;
	}
	if (Bit >= 0xA8 && Bit < 0xA8 + UNMSaveGame::NumTitles)
	{
		return (S->TitlesUnlocked >> (Bit - 0xA8) & 1) != 0;
	}
	return false;
}

void FNMStoryEngine::Unlock(int32 Bit)
{
	// the bits are written as NM writes them, but nothing in the port is locked by them
	UNMSaveGame* S = Save();
	if (!S || Bit < 0 || Bit >= 0xAF)
	{
		return;
	}
	if (Bit < 12)
	{
		S->WrestlerUnlocks |= 1 << Bit;
	}
	else if (Bit >= 0xA8 && Bit < 0xA8 + UNMSaveGame::NumTitles)
	{
		S->TitlesUnlocked |= 1 << (Bit - 0xA8);
	}
	Event(ENMStoryEvent::Unlocked, Bit);
}

int32 FNMStoryEngine::ChampionOf(int32 Group) const
{
	// a vacant title is 0 too: the port's new save has every title unlocked and vacant
	if (TestChampions)
	{
		const int32* V = TestChampions->Find(Group);
		return V ? *V : 0;
	}
	const int32 T = Group == 7 ? 1 : Group;
	const UNMSaveGame* S = Save();
	if (!S || T < 0 || T >= UNMSaveGame::NumTitles || !IsUnlocked(0xA8 + T) || !S->Champions.IsValidIndex(T))
	{
		return 0;
	}
	const FNMChampion& C = S->Champions[T];
	const FString& Row = Group == 7 ? C.PartnerRow : C.Row;
	const int32 Costume = Group == 7 ? C.PartnerCostume : C.Costume;
	const int32 Id = NMStoryRoster::IdOfRow(Row);
	return Id == 0 ? 0 : (Id & 0xFFF) | (Costume & 3) << 12;
}

int32 FNMStoryEngine::DefaultChampion(int32 Group) const
{
	const UNMStoryGraph* G = Data && Group >= 0 && Group <= 7 ? Data->GetTitle(Group == 7 ? 1 : Group) : nullptr;
	if (!G)
	{
		return 0;
	}
	const TArray<FNMWrestlerRef>& L = Group == 7 ? G->DefaultSecondChampions : G->DefaultChampions;
	const int32 Ids[3] = { L.IsValidIndex(0) ? L[0].Packed() : 0, L.IsValidIndex(1) ? L[1].Packed() : 0, L.IsValidIndex(2) ? L[2].Packed() : 0 };
	const int32 P = BB.Player(), Q = BB.Partner();
	int32 U = Ids[0];
	if ((U & 0xFFF) == P || (U & 0xFFF) == Q)
	{
		U = Ids[1];
		if ((U & 0xFFF) == P || (U & 0xFFF) == Q)
		{
			U = Ids[2];
		}
	}
	return U & 0xFFFF;
}

bool FNMStoryEngine::InUse(int32 Packed, int32 Mode) const
{
	if (Mode == 0)
	{
		for (int32 I = 0; I < 4; ++I)
		{
			if (Packed == BB.Cast(I).Id)
			{
				return true;
			}
		}
		return false;
	}
	for (int32 I = 0; I < BB.Entrants.Num() && I < 101; ++I)
	{
		if (Packed == BB.Entrants[I].Id)
		{
			return true;
		}
	}
	return false;
}

int32 FNMStoryEngine::LinkedMan(int32 Packed, int32 Mode) const
{
	// the key is id & 0x1FFF for Terri, whose two Types link to two men
	if (!Data)
	{
		return 0;
	}
	if (const int32 Linked = UNMStoryDatabase::StoryPartnerOf(Packed & 0x3FFF))
	{
		return Linked;
	}
	const int32 Fallback = Data->UnlinkedPartner.Packed();
	return InUse(Fallback, Mode) ? Data->UnlinkedPartnerInUse.Packed() : Fallback;
}

int32 FNMStoryEngine::StagePick(int32 Code, const FNMStoryStageResult& Rec)
{
	int32 L[4] = { 0, 0, 0, 0 };
	const int32 R = Rec.Result & 0xFF;
	switch (Rec.MatchType & 0xFF)
	{
	case 0: case 4: case 5: case 10: case 14: case 15: case 17:
		L[0] = R != 2 ? 0 : 1;
		L[2] = R != 2 ? 1 : 0;
		break;
	case 1: case 6:
		if (R == 2)
		{
			L[0] = 2; L[1] = 3; L[2] = 0; L[3] = 1;
		}
		else
		{
			L[0] = 0; L[1] = 1; L[2] = 2; L[3] = 3;
		}
		break;
	case 2: case 7: case 11:
	{
		const int32 W = R & 3, Lo = R & 0xC;
		L[0] = W == 2 ? 1 : W == 3 ? 2 : 0;
		L[2] = Lo == 4 ? 0 : Lo == 8 ? 1 : 2;
		break;
	}
	case 3: case 8: case 12: case 16: case 18: case 19:
		L[3] = 1;
		if (R != 2)
		{
			L[0] = 0; L[1] = 1; L[2] = 2;
		}
		else
		{
			L[0] = 2; L[2] = 0;
		}
		break;
	case 9: case 13:
		if (R != 0)
		{
			L[0] = 0; L[1] = 1; L[2] = 3; L[3] = 2;
		}
		break;
	default:
		break;
	}
	return Rec.Word(L[Code & 3]);
}

int32 FNMStoryEngine::StageSlot(int32 Code) const
{
	const int32 X = (Code & 0xF0) >> 4;
	if ((Code & 4) == 0)
	{
		const int32 Flat = X * 5 + (Code & 0xF);
		return Flat / 5 < 10 ? BB.Record.StageResults[Flat / 5].Word(Flat % 5) : 0;
	}
	return X < 10 ? StagePick(Code, BB.Record.StageResults[X]) : 0;
}

bool FNMStoryEngine::IsFree(int32 Packed) const
{
	const int32 V = Packed & 0xFFF;
	for (int32 I = 0; I < 4; ++I)
	{
		if (V == BB.Cast(I).Id)
		{
			return false;
		}
	}
	for (const FNMStoryStageResult& R : BB.Record.StageResults)
	{
		for (int32 K = 0; K < 4; ++K)
		{
			if (V == (R.Participants[K].Packed() & 0xFFF))
			{
				return false;
			}
		}
	}
	for (int32 I = 0; I < BB.Entrants.Num() && I < 101; ++I)
	{
		if (V == BB.Entrants[I].Id)
		{
			return false;
		}
	}
	return true;
}

int32 FNMStoryEngine::RandomPick(int32 Code)
{
	const int32 P = Code & 0xF;
	if (!Data || !Data->Pools.IsValidIndex(P))
	{
		return 0;
	}
	TArray<int32> Pool;
	for (const FNMWrestlerRef& W : Data->Pools[P].Wrestlers)
	{
		Pool.Add(W.Packed());
	}
	int32 N = 0;
	while (N < Pool.Num() && Pool[N] != 0)
	{
		++N;
	}
	if (N == 0)
	{
		return 0;
	}
	TArray<int32> Idx;
	for (int32 I = 0; I < N; ++I)
	{
		Idx.Add(I);
	}
	for (int32 Pass = 0; Pass < N; ++Pass)
	{
		for (int32 S = 0; S < N; ++S)
		{
			const int32 A = int32(Rand.Next()) % N;
			const int32 B = int32(Rand.Next()) % N;
			Swap(Idx[A], Idx[B]);
		}
	}
	for (int32 I = 0; I < N; ++I)
	{
		if (IsFree(Pool[Idx[I]]))
		{
			return Pool[Idx[I]] & 0xFFFF;
		}
	}
	return Pool[Idx[N - 1]] & 0xFFFF;
}

void FNMStoryEngine::SetStartCondition(int32 Slot, const FNMStoryCastSlot* Start, int32 Block)
{
	if (Slot < 0 || Slot > 3 || BB.Slots[Slot].Id <= 0)
	{
		return;
	}
	FNMBodyCondition C = DefaultBlock();
	if (!Start || Start->Start == ENMStoryStart::CarriedOver)
	{
		if (Block == 0 || Block == 1)
		{
			C = BB.Record.Condition[Block];
		}
	}
	else
	{
		const uint8 Health = uint8(Start->Health), Part = uint8(Start->BodyParts);
		C.Bytes[0] = Health;
		for (int32 K = 1; K <= 5; ++K)
		{
			C.Bytes[K] = Part;
		}
		C.Bytes[6] = 0;
		C.Bytes[7] = 0;   // NM leaves this byte unset
	}
	BB.Slots[Slot].Start = C;
}

void FNMStoryEngine::CopyConditionsBack(const FNMBodyCondition End[4])
{
	const UNMStoryChapterNode* Ch = CurrentChapter();
	const bool bCarry = Ch && Ch->Match.bDamageCarriesOver;
	for (int32 Slot = 0; Slot < 4; ++Slot)
	{
		const int32 Id = BB.Slots[Slot].Id;
		if (Id <= 0)
		{
			continue;
		}
		const int32 Dst = Id == BB.Player() ? 0 : Id == BB.Partner() ? 1 : -1;
		if (Dst >= 0)
		{
			BB.Record.Condition[Dst] = bCarry ? End[Slot] : DefaultBlock();
		}
	}
}

int32 FNMStoryEngine::CastSlot(int32 Slot, int32 Code, int32 Controller, int32 Cpu, const FNMStoryCastSlot* Start)
{
	int32 Block = -1;
	int32 V = Code & 0xFFFF;
	if (Code & 0x8000)
	{
		const int32 K = Code & 0x8F00;
		V = 0;
		if (K == 0x8200)
		{
			V = RandomPick(Code);
		}
		else if (K == 0x8000)
		{
			V = BB.Cast(Code & 7).Packed();
			if (Code < 0x8002)
			{
				Block = Code - 0x8000;
			}
		}
		else if (K == 0x8100)
		{
			V = DefaultChampion(Code & 0xF);
		}
		else if (K == 0x8300)
		{
			V = StageSlot(Code);
		}
		else if (K == 0x8400)
		{
			const FNMStoryMatchSlot& S = BB.Slots[Code & 3];
			V = LinkedMan(int32((uint32(S.Id) & 0xFFF) | (uint32(S.Type) << 12)) & 0xFFFF, 1);
		}
	}
	if (Slot >= 0)
	{
		if (BB.Entrants.Num() < 101)
		{
			BB.ResetEntrants();
		}
		if (Slot < 101)
		{
			BB.Entrants[Slot].Id = V & 0xFFF;
			BB.Entrants[Slot].Type = (V >> 12) & 3;
			BB.Entrants[Slot].CpuLevel = Cpu;
		}
		if (Slot < 4)
		{
			FNMStoryMatchSlot& S = BB.Slots[Slot];
			S.Controller = Controller;
			S.Type = BB.Entrants[Slot].Type;
			S.CpuLevel = Cpu;
			S.Id = BB.Entrants[Slot].Id;
			SetStartCondition(Slot, Start, Block);
		}
	}
	return V;
}

void FNMStoryEngine::CastRow(const FNMStoryCastSlot& Row, int32 Slot, int32 Cpu)
{
	int32 Excl[4] = { BB.Player(), 0xFFF, 0xFFF, 0xFFF };
	if (BB.Title == 1)
	{
		Excl[2] = BB.Partner();
		Excl[3] = BB.RivalPartner();
	}
	if (BB.Title < 7)
	{
		Excl[1] = BB.Rival();
	}
	const int32 First = Row.Code(0, Data) & 0xFFFF;
	int32 Pick = First;
	int32 Controller = 0;
	if ((First & 0x8000) == 0)
	{
		int32 K = 0;
		for (; K < 4; ++K)
		{
			const int32 V = Row.Code(K, Data) & 0xFFF;
			if (V != Excl[0] && V != Excl[1] && V != Excl[2] && V != Excl[3])
			{
				break;
			}
		}
		Pick = K < 4 ? Row.Code(K, Data) & 0xFFFF : Row.FallbackCode(Data) & 0xFFFF;
	}
	else if (First == 0x8000 || (First == 0x8001 && (BB.KindWord & 0xA) != 0 && Slot == 1))
	{
		Controller = 1;
	}
	CastSlot(Slot, Pick, Controller, Cpu, &Row);
}

void FNMStoryEngine::SetRival(int32 Winner, int32 Partner, bool bPartner)
{
	if ((Winner & 0xFFF) == BB.Rival())
	{
		return;
	}
	BB.Cast(4) = BB.Cast(2);
	BB.Cast(2) = MakeCast(Winner & 0x3FFF);
	if ((BB.Title == 1 || BB.Title == 6) && bPartner)
	{
		BB.Cast(3) = MakeCast(Partner & 0x3FFF);
	}
	Event(ENMStoryEvent::TitleChanged, BB.Rival(), NameOf(BB.Cast(2).Packed()));
}

void FNMStoryEngine::StartStory(int32 Title, const FNMStoryCast& Pick0, const FNMStoryCast& Pick1)
{
	BB.Stage = 1;
	BB.Record.Earnings = 0;
	BB.Retries = 0;
	BB.Title = Title;
	for (FNMStoryCast& C : BB.Record.Cast)
	{
		C = FNMStoryCast();
	}
	BB.Record.Flags.Reset();
	FNMStoryCast P0 = Pick0, P1 = Pick1;
	P0.Id = P0.Id != 0 ? P0.Id & 0xFFF : NMStoryRoster::IdOfRow(P0.Row);
	P1.Id = P1.Id != 0 ? P1.Id & 0xFFF : NMStoryRoster::IdOfRow(P1.Row);
	BB.Cast(0) = MakeCast(P0.Packed());
	if (!P0.Row.IsEmpty())
	{
		BB.Cast(0).Row = P0.Row;
	}
	if (Title == 1)
	{
		BB.Cast(1) = MakeCast(P1.Packed());
		if (!P1.Row.IsEmpty())
		{
			BB.Cast(1).Row = P1.Row;
		}
	}
	else if (Title == 6)
	{
		BB.Cast(1) = MakeCast(LinkedMan(P0.Packed(), 0));
	}
	BB.Record.Condition[0] = DefaultBlock();
	BB.Record.Condition[1] = DefaultBlock();
	const UNMStoryGraph* T = Data ? Data->GetTitle(Title) : nullptr;
	const auto StartOf = [T](ENMStoryStartSide Side)
	{
		const UNMStoryStartNode* N = T ? T->FindStart(Side) : nullptr;
		return N && N->Next ? N->Next->Number : 0;
	};
	int32 Start = StartOf(ENMStoryStartSide::Challenger);
	if (Title < 7)
	{
		const int32 P = BB.Player(), Q = BB.Partner();
		int32 C = ChampionOf(Title);
		bool bHolds = (C & 0xFFF) == P;
		if (Title == 1 && !bHolds)
		{
			if ((C & 0xFFF) == Q)
			{
				bHolds = true;
			}
			else
			{
				C = ChampionOf(7);
				bHolds = (C & 0xFFF) == Q || (C & 0xFFF) == P;
			}
		}
		if (bHolds)
		{
			BB.Cast(2) = BB.Cast(0);
			BB.Cast(3) = BB.Cast(1);
			Start = StartOf(ENMStoryStartSide::DefendingChampion);
		}
		else
		{
			int32 Rival = ChampionOf(Title), Second = 0;
			if (Rival == 0)
			{
				Rival = DefaultChampion(Title);
				if (Title == 1)
				{
					Second = DefaultChampion(7);
				}
				else if (Title == 6)
				{
					Second = LinkedMan(Rival, 0);
				}
			}
			else if (Title == 1)
			{
				Second = ChampionOf(7);
			}
			else if (Title == 6)
			{
				Second = LinkedMan(Rival, 0);
			}
			BB.Cast(2) = MakeCast(Rival & 0x3FFF);
			if (Second != 0)
			{
				BB.Cast(3) = MakeCast(Second & 0x3FFF);
			}
		}
	}
	EnterChapter(Start);
	for (FNMStoryStageResult& R : BB.Record.StageResults)
	{
		R = FNMStoryStageResult();
	}
	for (uint8& P : BB.Record.Path)
	{
		P = 0xFF;
	}
	BB.ScreenState = NMStoryState::Chapter;
	BB.bSaveHidden = false;
	Event(ENMStoryEvent::StoryStarted, Title, NameOf(BB.Cast(0).Packed()));
}

void FNMStoryEngine::EnterChapter(int32 Chapter)
{
	BB.Record.Chapter = Chapter;
}

void FNMStoryEngine::CastScene(int32 Scene)
{
	for (FNMStoryMatchSlot& S : BB.Slots)
	{
		S.Id = -1;
	}
	BB.ResetEntrants();
	for (FNMStoryCast& C : BB.SceneCast)
	{
		C = FNMStoryCast();
	}
	const UNMStoryChapterNode* Ch = CurrentChapter();
	const int32 Cpu = Ch ? int32(Ch->Match.CpuLevel) : 0;
	const UNMStoryScene* E = Data ? Data->FindScene(Scene) : nullptr;
	BB.Scene = Scene;
	BB.SceneScript = Scene;
	if (E)
	{
		for (int32 K = 0; K < E->Cast.Num(); ++K)
		{
			CastRow(E->Cast[K], K, Cpu);
			const FNMStoryEntrant& En = BB.Entrants[K & 7];
			BB.SceneCast[K & 7] = MakeCast(En.Id | En.Type << 12);
			if (K < 4)
			{
				BB.BeltCarried[K] = int32(E->Cast[K].Belt);
			}
		}
	}
	BB.BeltOnLine = -1;
	Setup.Decision = 0;
	BB.Arena = Ch ? int32(Ch->Match.Arena) : 0;
	Event(ENMStoryEvent::SceneStarted, Scene, FString(), Scene);
}

bool FNMStoryEngine::MatchPlayed() const
{
	const UNMStoryChapterNode* Ch = CurrentChapter();
	const int32 Skip = Ch ? Ch->Match.SkipChoice() : -1;
	return Skip < 0 || BB.Choice != Skip;
}

int32 FNMStoryEngine::Gate(const FNMStoryRunInGate& G) const
{
	const UNMStoryChapterNode* Ch = CurrentChapter();
	const int32 ByteA = Ch ? Ch->Match.ByteA() : 0;
	switch (G.When)
	{
	case ENMStoryRunInWhen::AfterSeconds: return 0x100 | (G.Seconds & 0xFF);
	case ENMStoryRunInWhen::WhileInVenue: return 0x200 | (int32(G.Venue) & 0xFF);
	case ENMStoryRunInWhen::WhileInThisRing: return (ByteA & 0xF) | 0x200;
	case ENMStoryRunInWhen::WhileOnThisStage: return ((ByteA + 10) & 0xF) | 0x200;
	default: return 0;
	}
}

int32 FNMStoryEngine::RumbleFromList(int32 List, int32 Cpu)
{
	if (!Data || !Data->RumbleLists.IsValidIndex(List))
	{
		return 0;
	}
	const TArray<FNMStoryRumbleEntrant>& L = Data->RumbleLists[List].Entrants;
	const int32 N = L.Num() + 1;
	CastSlot(0, 0x8000, 1, Cpu, nullptr);
	bool bRivalSeen = false;
	for (int32 K = 1; K < N; ++K)
	{
		const int32 E = L[K - 1].Word() & 0xFFFF;
		int32 Code;
		if ((E & 0xFFF) == BB.Player())
		{
			Code = 0x201;
		}
		else if (bRivalSeen && (E & 0xFFF) == BB.Rival())
		{
			Code = 0x204;
		}
		else
		{
			Code = E & 0x3FFF;
			if (E == 0x8002)
			{
				Code = 0x8002;
				bRivalSeen = true;
			}
		}
		CastSlot(K, Code, 0, E >> 14, nullptr);
	}
	return N;
}

void FNMStoryEngine::SetUpMatch()
{
	const UNMStoryChapterNode* Ch = CurrentChapter();
	if (!Ch || !Data)
	{
		UE_LOG(LogNMStoryEngine, Error, TEXT("NMSTORY set-up: no data for chapter %d"), BB.Record.Chapter);
		return;
	}
	const int32 StageIdx = FMath::Clamp(BB.Stage - 1, 0, 9);
	FNMStoryStageResult& Rec = BB.Record.StageResults[StageIdx];
	for (FNMStoryCast& P : Rec.Participants)
	{
		P = FNMStoryCast();
	}
	const int32 Type = int32(Ch->Match.Type);
	bool bRunIns = false;
	int32 K = 0;
	switch (Type)
	{
	case 4: K = 0x10; break;
	case 5: case 6: case 7: case 8: K = 0x40; break;
	case 10: case 11: case 12: K = 0x80; break;
	case 14: case 15: case 18: case 19: bRunIns = true; break;
	case 17: K = 0x100; break;
	default: break;
	}
	switch (Type)
	{
	case 0: case 5: case 10: case 14: case 15: case 17: K |= 1; break;
	case 1: case 6: K |= 2; break;
	case 2: case 7: case 11: K |= 4; break;
	case 3: case 8: case 12: case 16: case 18: case 19: K |= 8; break;
	case 9: case 13: K |= 0x200; break;
	default: break;
	}
	BB.KindWord = K;
	int32 N = Data->EntrantsOf(Ch->Match.Type);
	Rec.MatchType = Type;
	for (FNMStoryMatchSlot& S : BB.Slots)
	{
		S.Id = -1;
	}
	BB.ResetEntrants();
	if (N < 5)
	{
		for (int32 Slot = 0; Slot < N; ++Slot)
		{
			const FNMStoryCastSlot Row = Ch->Match.Cast.IsValidIndex(Slot) ? Ch->Match.Cast[Slot] : FNMStoryCastSlot();
			CastRow(Row, Slot, int32(Ch->Match.CpuLevel));
			if (bRunIns && Slot > 1)
			{
				BB.RunInGate[Slot] = Gate(Row.RunIn);
			}
		}
	}
	else
	{
		N = RumbleFromList(Data->RumbleListIndex(Ch->Match.RumbleList), int32(Ch->Match.CpuLevel));
	}
	BB.EntrantCount = N;
	for (int32 Slot = 0; Slot < 4; ++Slot)
	{
		FNMStoryMatchSlot& S = BB.Slots[Slot];
		if (S.Id < 1)
		{
			S.Controller = -1;
			S.Type = -1;
			S.Id = -1;
		}
		const int32 Packed = int32((uint32(S.Id) & 0xFFF) | (uint32(S.Type) << 12)) & 0xFFFF;
		Rec.Participants[Slot].Id = Packed & 0xFFF;
		Rec.Participants[Slot].Costume = (Packed >> 12) & 3;
		Rec.Participants[Slot].Row = S.Id > 0 ? RowOf(Packed) : FString();
	}
	for (int32 I = 0; I < 101; ++I)
	{
		if (I < N ? BB.Entrants[I].Id == 0 : true)
		{
			BB.Entrants[I].Id = 0xFFFF;
		}
	}
	for (int32& B : BB.BeltCarried)
	{
		B = 0;
	}
	BB.BeltOnLine = int32(Ch->Match.TitleOnTheLine) - 1;
	if (BB.BeltOnLine >= 0)
	{
		if (BB.Title == 7)
		{
			if (K & 2)
			{
				BB.BeltCarried[2] = BB.BeltCarried[3] = BB.BeltOnLine + 1;
			}
			else
			{
				BB.BeltCarried[1] = BB.BeltOnLine + 1;
			}
		}
		else
		{
			for (int32 Slot = 0; Slot < 4; ++Slot)
			{
				const int32 Id = BB.Slots[Slot].Id;
				if (Id == BB.Rival() || (BB.Title == 1 && Id == BB.RivalPartner()))
				{
					BB.BeltCarried[Slot] = BB.BeltOnLine + 1;
				}
			}
		}
	}
	BB.Arena = Ch->Match.ByteA() & 0xF;
	BB.Venue = VenueOf(BB.Arena, int32(Ch->Match.Venue) & 7);
	BB.RuleBits = (Ch->Match.bDoorsClosed ? 1 : 0) | (bRunIns ? 2 : 0);
	WritePortSetup(*Ch);
	Event(ENMStoryEvent::MatchStarted, K);
}

void FNMStoryEngine::WritePortSetup(const UNMStoryChapterNode& Ch)
{
	FNMMatchSetup S;
	S.bActive = true;
	S.StoryChapter = Ch.Number;
	const uint32 K = uint32(BB.KindWord);
	uint32 F = 0;
	if (K & 0x200)
	{
		F = NMMatchType::RoyalRumble;
	}
	else if (K & 1)
	{
		F = NMMatchType::Single;
	}
	else if (K & 2)
	{
		F = NMMatchType::Tag;
	}
	else if (K & 4)
	{
		F = NMMatchType::TripleThreat;
	}
	else if (K & 8)
	{
		F = NMMatchType::Handicap;
	}
	else if (K & 0x10)
	{
		F = NMMatchType::Single | NMMatchType::Cage;
	}
	if (K & 0x40)
	{
		F |= NMMatchType::Ladder;
	}
	if (K & 0x80)
	{
		F |= NMMatchType::GuestReferee | ((K & 1) ? 0x400u : 0x800u);
	}
	if (K & 0x100)
	{
		F |= NMMatchType::IronMan;
	}
	if (BB.BeltOnLine >= 0)
	{
		F |= NMMatchType::Belt;
	}
	S.MatchFlags = int32(F | NMMatchType::Championship);
	S.Belt = BB.BeltOnLine;
	S.Arena = BB.Arena;
	S.StartVenue = BB.Venue >= 10 ? BB.Venue : -1;
	S.bDoorsClosed = (BB.RuleBits & 1) != 0;
	S.bStoryInterference = (BB.RuleBits & 2) != 0;
	S.bRunInRule = true;
	S.CpuLevel = int32(Ch.Match.CpuLevel);
	S.Entrances = Ch.Match.bEntrances ? 1 : 0;
	S.bRules = true;
	Ch.Match.Rules.ToRecord(Ch.Match.Type, S.Rules);
	S.Rules[12] = 0;
	const int32 N = BB.EntrantCount;
	const bool bRef = (K & 0x80) != 0;
	const int32 Wrestlers = bRef ? N - 1 : FMath::Min(N, 4);
	for (int32 Slot = 0; Slot < 4; ++Slot)
	{
		const FNMStoryMatchSlot& M = BB.Slots[Slot];
		const bool bHere = M.Id > 0 && Slot < Wrestlers;
		const int32 Packed = bHere ? (M.Id & 0xFFF) | (M.Type & 3) << 12 : 0;
		S.Row[Slot] = bHere ? RowOf(Packed) : FString();
		S.WrestlerId[Slot] = bHere ? M.Id : 0;
		S.Costume[Slot] = bHere ? M.Type & 3 : 0;
		S.Controller[Slot] = bHere ? FMath::Max(M.Controller, 0) : 0;
		S.StartCondition[Slot] = M.Start;
		S.BeltCarried[Slot] = BB.BeltCarried[Slot] - 1;
		S.RunInGate[Slot] = BB.RunInGate[Slot];
	}
	if (bRef && N >= 1 && N <= 4)
	{
		const FNMStoryMatchSlot& M = BB.Slots[N - 1];
		const int32 Packed = M.Id > 0 ? (M.Id & 0xFFF) | (M.Type & 3) << 12 : 0;
		S.RefRow = RowOf(Packed);
		S.RefId = M.Id > 0 ? M.Id : 0;
		S.RefCostume = M.Id > 0 ? M.Type & 3 : 0;
	}
	S.EntrantCount = 4;
	if (K & 0x200)
	{
		S.EntrantCount = N;
		S.RumbleSlots = 4;
		for (int32 I = 0; I < N && I < 101; ++I)
		{
			const FNMStoryEntrant& E = BB.Entrants[I];
			const int32 Packed = E.Id == 0xFFFF ? 0 : (E.Id & 0xFFF) | (E.Type & 3) << 12;
			S.EntrantRows.Add(Packed ? RowOf(Packed) : FString());
			S.EntrantCostumes.Add(E.Type & 3);
			S.EntrantCpuLevels.Add(E.CpuLevel);
		}
		for (int32 Slot = 0; Slot < 4; ++Slot)
		{
			const FNMStoryEntrant& E = BB.Entrants[Slot];
			const int32 Packed = E.Id == 0xFFFF ? 0 : (E.Id & 0xFFF) | (E.Type & 3) << 12;
			S.Row[Slot] = Packed ? RowOf(Packed) : FString();
			S.WrestlerId[Slot] = Packed & 0xFFF;
			S.Costume[Slot] = E.Type & 3;
		}
	}
	Setup = S;
}

FNMStoryMatchView FNMStoryEngine::View() const
{
	FNMStoryMatchView V;
	V.Kind = uint32(BB.KindWord);
	V.Decision = uint32(Setup.Decision);
	V.WinnerTeam = Setup.WinnerTeam;
	V.Minutes = Setup.ResultMinutes;
	const FNMMatchFacts& F = Setup.Facts;
	V.EndVenue = F.bValid ? F.EndVenue : -1;
	for (int32 I = 0; I < 16; ++I)
	{
		V.Hits[I] = F.bValid ? F.Hits[I] : 0;
		V.WeaponHits[I] = F.bValid ? F.WeaponHits[I] : 0;
	}
	V.EndBits = F.bValid ? uint32(F.EndBits) : 0;
	V.Entrants = BB.EntrantCount;
	for (int32 K = 0; K < 4; ++K)
	{
		V.Eliminations[K] = F.bValid ? F.RumbleEliminationsMade[K]
			: Setup.bRumbleResult ? Setup.RumbleResult[K].Human.Eliminations + Setup.RumbleResult[K].Cpu.Eliminations : 0;
		V.SlotId[K] = BB.Slots[K].Id;
	}
	V.Player = BB.Player();
	V.Rival = BB.Rival();
	V.Choice = BB.Choice;
	V.Completion = Completion(BB.Title);
	return V;
}

void FNMStoryEngine::RumbleStageResult(FNMStoryStageResult& Rec) const
{
	int32 Order[4] = { 0, 1, 2, 3 };
	auto Out = [this](int32 Slot) { return uint32(Setup.RumbleResult[Slot & 3].LastOutSeconds); };
	for (int32 I = 0; I < 3; ++I)
	{
		for (int32 J = I; J < 4; ++J)
		{
			if (Out(Order[I]) < Out(Order[J]))
			{
				Swap(Order[I], Order[J]);
			}
		}
	}
	for (int32 K = 0; K < 4; ++K)
	{
		int32 Id, Type;
		if (BB.EntrantCount < 5)
		{
			Id = BB.Slots[Order[K] & 3].Id;
			Type = BB.Slots[Order[K] & 3].Type;
		}
		else
		{
			const int32 E = Setup.RumbleResult[Order[K] & 3].EntrantIndex & 7;
			Id = BB.Entrants.IsValidIndex(E) ? BB.Entrants[E].Id : 0xFFFF;
			Type = BB.Entrants.IsValidIndex(E) ? BB.Entrants[E].Type : 0;
		}
		const int32 Packed = int32((uint32(Id) & 0xFFF) | (uint32(Type) << 12)) & 0xFFFF;
		Rec.Participants[K].Id = Packed & 0xFFF;
		Rec.Participants[K].Costume = (Packed >> 12) & 3;
		Rec.Participants[K].Row = Id > 0 && Id < 0xFFF ? RowOf(Packed) : FString();
	}
	Rec.Result = 1;
}

int32 FNMStoryEngine::SelectBranch()
{
	const UNMStoryChapterNode* Ch = CurrentChapter();
	if (!Ch)
	{
		return -1;
	}
	FNMStoryStageResult& Rec = BB.Record.StageResults[FMath::Clamp(BB.Stage - 1, 0, 9)];
	const FNMStoryMatchView V = View();
	const int32 R = NMStoryConditions::ResultCode(V);
	if ((BB.KindWord & 0x200) == 0)
	{
		Rec.Result = R & 0xFF;
	}
	else
	{
		RumbleStageResult(Rec);
	}
	const int32 I = NMStoryConditions::SelectOutcome(*Ch, R, V);
	if (Ch->Outcomes.IsValidIndex(I) && Ch->Outcomes[I])
	{
		Event(ENMStoryEvent::BranchTaken, I + 1, Ch->Outcomes[I]->Describe());
	}
	return I;
}

void FNMStoryEngine::TitleChange()
{
	// NM leaves the Women's title's rival's partner undefined here, so the port leaves it as it is
	const UNMStoryChapterNode* Ch = CurrentChapter();
	if (!Ch || !Ch->Match.bTitleChangesHands || (uint32(Setup.Decision) & 0xA0000) != 0)
	{
		return;
	}
	const FNMStoryStageResult& Rec = BB.Record.StageResults[FMath::Clamp(BB.Stage - 1, 0, 9)];
	const int32 Winner = StagePick(4, Rec);
	const int32 Partner = BB.Title == 1 ? StagePick(5, Rec) : 0;
	SetRival(Winner, Partner, BB.Title == 1);
}

int32 FNMStoryEngine::AfterMatch()
{
	const UNMStoryChapterNode* Ch = CurrentChapter();
	const int32 I = SelectBranch();
	if (!Ch || !Ch->Outcomes.IsValidIndex(I) || !Ch->Outcomes[I])
	{
		UE_LOG(LogNMStoryEngine, Error, TEXT("NMSTORY chapter %d: no branch row holds (bad data)"), BB.Record.Chapter);
		return NMStoryState::GameOver;
	}
	if (Ch->Match.TitleOnTheLine != ENMStoryBelt::None || !Ch->Match.bTitleChangesHands)
	{
		TitleChange();
	}
	const UNMStoryOutcomeNode& B = *Ch->Outcomes[I];
	const int32 Bit = B.UnlockBit();
	if (Bit >= 0)
	{
		Unlock(Bit);
	}
	const UNMStoryEndNode* EndNode = Cast<UNMStoryEndNode>(B.Next);
	const UNMStoryChapterNode* NextCh = Cast<UNMStoryChapterNode>(B.Next);
	const int32 Next = EndNode ? (EndNode->End == ENMStoryEnd::TitleWon ? 0xFFFF : 0) : NextCh ? NextCh->Number : 0;
	if (Next == 0)
	{
		if (BB.Retries < Ch->Match.Continues)
		{
			BB.Cursor = 0;
			Event(ENMStoryEvent::MissionFailed, Ch->Match.Continues - BB.Retries);
			return NMStoryState::Retry;
		}
		Event(ENMStoryEvent::MissionFailed, 0);
		return NMStoryState::GameOver;
	}
	FNMBodyCondition EndBlock[4];
	for (int32 K = 0; K < 4; ++K)
	{
		EndBlock[K] = Setup.Facts.bValid ? Setup.Facts.EndCondition[K] : BB.Slots[K].Start;
	}
	CopyConditionsBack(EndBlock);
	BB.NextChapter = Next;
	BB.PendingScene = B.PostScene ? B.PostScene->Number : 0;
	BB.Counted = 0;
	BB.DisplayStart = BB.Record.Earnings;
	BB.Gain = B.Prize * (10 - BB.Retries * (Ch->Match.PrizeCutPercent / 10)) / 10;
	return NMStoryState::Prize;
}

int32 FNMStoryEngine::Advance()
{
	const UNMStoryGraph* T = Data ? Data->GetTitle(BB.Title) : nullptr;
	const int32 Here = T ? T->PathIndex(BB.Record.Chapter) : 0xFF;
	const int32 StageIdx = FMath::Clamp(BB.Stage - 1, 0, 9);
	if (BB.NextChapter == 0xFFFF)
	{
		BB.Record.Path[StageIdx] = uint8(Here << 4);
		WinTitle();
		return NMStoryState::TitleWon;
	}
	const int32 Next = T ? T->PathIndex(BB.NextChapter) : 0xFF;
	BB.Record.Path[StageIdx] = uint8((Here << 4) | (Next & 0xF));
	EnterChapter(BB.NextChapter);
	BB.Stage += 1;
	Event(ENMStoryEvent::ChapterEntered, BB.Stage);
	return NMStoryState::Chapter;
}

void FNMStoryEngine::WinTitle()
{
	UNMSaveGame* S = Save();
	const int32 Title = BB.Title;
	if (Title < 7)
	{
		if (!IsUnlocked(0xA8 + Title))
		{
			Unlock(0xA8 + Title);
		}
		if (S && S->Champions.IsValidIndex(Title))
		{
			FNMChampion& C = S->Champions[Title];
			const FNMStoryCast& P = BB.Cast(0);
			const FNMStoryCast& Q = BB.Cast(1);
			C.Row = P.Row.IsEmpty() ? RowOf(P.Packed()) : P.Row;
			C.Costume = P.Costume & 3;
			C.PartnerRow = Q.Id == 0 ? FString() : Q.Row.IsEmpty() ? RowOf(Q.Packed()) : Q.Row;
			C.PartnerCostume = Q.Id == 0 ? 0 : Q.Costume & 3;
		}
	}
	const int32 Money = S ? S->Money : 0;
	BB.Gain = BB.Record.Earnings;
	BB.DisplayStart = Money;
	BB.Record.Earnings = Money;
	if (int64(Money) + BB.Gain > int64(UNMSaveGame::MoneyCap) - 1)
	{
		BB.Gain = UNMSaveGame::MoneyCap - Money;
	}
	BB.Counted = 0;
	if (S)
	{
		S->Money = Money + BB.Gain;
	}
	const UNMStoryGraph* T = Data ? Data->GetTitle(Title) : nullptr;
	for (int32 K = 0; K < 10; ++K)
	{
		if (BB.Record.Path[K] != 0xFF && T)
		{
			MarkSeen(T->ChapterAt(K, BB.Record.Path[K] >> 4));
		}
	}
	BB.Record.Chapter = 0;
	if (S)
	{
		S->ClearStory();
	}
	BB.ScreenState = NMStoryState::TitleWon;
	Event(ENMStoryEvent::TitleWon, Title);
	Event(ENMStoryEvent::StorySaved, 1);
}

bool FNMStoryEngine::StepCount(bool bSkip, bool& bSound)
{
	bSound = false;
	if (BB.Counted == BB.Gain)
	{
		return true;
	}
	if (!bSkip)
	{
		BB.Counted += 10;
		BB.Record.Earnings += 10;
		bSound = ((BB.Counted / 10) & 1) != 0;
		return false;
	}
	BB.Record.Earnings += BB.Gain - BB.Counted;
	BB.Counted = BB.Gain;
	return true;
}

int32 FNMStoryEngine::LoadRecord()
{
	const UNMSaveGame* S = Save();
	if (!S || S->Story.Chapter == 0)
	{
		return 0;
	}
	BB.Record = S->Story;
	for (FNMStoryCast& C : BB.Record.Cast)
	{
		if (C.Id == 0 && !C.Row.IsEmpty())
		{
			C.Id = NMStoryRoster::IdOfRow(C.Row);
		}
		C.Id &= 0xFFF;
		C.Costume &= 3;
	}
	const int32 TS = Data ? Data->TitleStageOf(BB.Record.Chapter) : 0;
	BB.Title = (TS >> 4) & 0xF;
	BB.Stage = (TS & 0xF) + 1;
	return BB.Record.Chapter;
}

void FNMStoryEngine::SaveRecord()
{
	if (UNMSaveGame* S = Save())
	{
		S->Story = BB.Record;
		Event(ENMStoryEvent::StorySaved, 0);
	}
}

void FNMStoryEngine::SceneSetRival(int32 Operand)
{
	if ((Operand & 0xF) == 0xF)
	{
		SetRival(0, 0, true);
		return;
	}
	SetRival(BB.SceneCast[Operand & 7].Packed(), BB.SceneCast[(Operand >> 4) & 7].Packed(), true);
}

void FNMStoryEngine::SceneSetParticipant(int32 N, int32 CastSlot)
{
	if (N < 0 || N > 7 || CastSlot < 0 || CastSlot > 7)
	{
		return;
	}
	BB.Cast(N) = MakeCast(BB.SceneCast[CastSlot].Packed());
}

void FNMStoryEngine::SceneMoney(int32 Operand)
{
	const int32 Delta = (Operand & 0x8000) ? (Operand & 0xFFFF) - 0x10000 : (Operand & 0xFFFF);
	const int32 Target = BB.Record.Earnings + Delta;
	BB.Gain = -1;
	BB.MoneyTarget = Target >= 0 ? int32(int16(Target)) : 0;
	Event(ENMStoryEvent::MoneyChanged, BB.MoneyTarget);
}

bool FNMStoryEngine::StepSceneMoney(bool bA)
{
	const uint32 Cur = uint32(BB.Record.Earnings), Tgt = uint32(BB.MoneyTarget);
	if (Cur != Tgt && bA)
	{
		BB.Record.Earnings = int32(Tgt);
		return false;
	}
	if (Cur < Tgt)
	{
		BB.Record.Earnings = int32(Cur + 10);
		return false;
	}
	if (Tgt < Cur)
	{
		BB.Record.Earnings = int32(Cur - 10);
		return false;
	}
	return bA;
}
