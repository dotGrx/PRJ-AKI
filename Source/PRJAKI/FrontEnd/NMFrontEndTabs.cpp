// The tabbed screens before Superstar Select: MATCH, PLAYER, RULES and BELT, with ARENA (Docs/PRJAKI_Menus.md).

#include "FrontEnd/NMFrontEnd.h"
#include "FrontEnd/NMMenuScreensData.h"
#include "Core/NMTableAsset.h"

#include "Arena/NMArena.h"
#include "Core/NMGameInstance.h"
#include "Match/NMMatchRules.h"
#include "Engine/Texture2D.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMFETabs, Log, All);

namespace
{
	constexpr int32 KUp = 0x800, KDown = 0x400, KLeft = 0x200, KRight = 0x100;
	constexpr int32 KA = int32(ENMButton::A), KStart = int32(ENMButton::Start), KL = int32(ENMButton::L), KR = int32(ENMButton::R);
	constexpr int32 KBack = int32(ENMButton::CDown) | int32(ENMButton::B);

	constexpr float ItemSX = 1.5949f, ItemSY = 1.0633f;
	inline float ItemX(float U) { return 240.f + ItemSX * (U + 1.f); }
	inline float ItemY(float V) { return 120.f + ItemSY * (V - 15.8f); }

	inline FLinearColor Srgb(uint8 R, uint8 G, uint8 B, float A = 1.f)
	{
		FLinearColor L(FColor(R, G, B));
		L.A = A;
		return L;
	}

	struct FMatchRow { int32 File; int32 HalfW; };

	struct FPlayerRow { int32 Pads; int32 Slot[2]; };
	// A human's CPU partner carries the human's own pad.
	struct FTagPlayerRow { int32 Pads; int32 Slot[4]; };
	struct FThreePlayerRow { int32 Pads; int32 Slot[4]; int32 Label[3]; };
	struct FRumblePlayerRow { int32 Pads; int32 Slot[4]; };
	struct FTabsTTables
	{
		FMatchRow MatchRows[5] = {};
		FPlayerRow PlayerTable[4] = {};
		FPlayerRow RefPlayerTable[4] = {};
		int32 RefMatchRows[3] = {};
		FTagPlayerRow TagPlayerTable[8] = {};
		int32 TagLabelPad[8][4] = {};
		FThreePlayerRow TriplePlayerTable[7] = {};
		FThreePlayerRow HandicapPlayerTable[6] = {};
		FThreePlayerRow RefTriplePlayerTable[7] = {};
		FThreePlayerRow RefHandicapPlayerTable[6] = {};
		int32 RuleListSingle[9] = {};
		int32 RuleListLadder[2] = {};
		int32 RuleListIron[9] = {};
		int32 RuleListTag[9] = {};
		int32 RuleListIronTag[9] = {};
		FMatchRow OrderRows[3] = {};
		FRumblePlayerRow RumblePlayerTable[8] = {};
		int32 RuleListRumble[9] = {};
		float RumbleTabCentre[6] = {};
		int32 BeltByRow[7] = {};
		int32 BeltRowFiles[7] = {};
		int32 BeltRowHalfW[7] = {};
		int32 TagBeltByRow[2] = {};
		int32 TagBeltRowFiles[2] = {};
		int32 BeltPicture[7] = {};
		float TabCentre[5] = {};
		FMatchRow KotrMatchRows[5] = {};
		float C3[3] = {};
		float C4[4] = {};
		float C5[5] = {};
		float C6[6] = {};
		float C7[7] = {};
	};
	const FTabsTTables& TabsT()
	{
		static TNMTableCache<FTabsTTables> Cache;
		return Cache.Get([](FTabsTTables& T)
		{
			const UNMMenuScreensData& D = UNMMenuScreensData::Get();
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Files = [](const TArray<TSoftObjectPtr<UTexture2D>>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = UNMMenuScreensData::FileOf(L[I]); } };
			const auto Rect = [](const FNMMenuRect& R, int32* Out) { Out[0] = R.Left; Out[1] = R.Top; Out[2] = R.Right; Out[3] = R.Bottom; };
			(void)Ints; (void)Floats; (void)Files; (void)Rect;
			const auto Rows = [](const TArray<FNMMenuLabelRow>& L, FMatchRow* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I].File = UNMMenuScreensData::FileOf(L[I].Label); Out[I].HalfW = L[I].HalfWidth; } };
			const auto Players = [](const TArray<FNMPlayerRow>& L, auto* Out, int32 N, int32 Slots)
			{
				for (int32 I = 0; I < N && I < L.Num(); ++I)
				{
					Out[I].Pads = L[I].ControllersNeeded;
					for (int32 K = 0; K < Slots && K < L[I].SlotControllers.Num(); ++K) { Out[I].Slot[K] = L[I].SlotControllers[K]; }
				}
			};
			const auto Three = [&Players](const TArray<FNMPlayerRow>& L, FThreePlayerRow* Out, int32 N)
			{
				Players(L, Out, N, 4);
				for (int32 I = 0; I < N && I < L.Num(); ++I) { for (int32 K = 0; K < 3 && K < L[I].LabelControllers.Num(); ++K) { Out[I].Label[K] = L[I].LabelControllers[K]; } }
			};
			Rows(D.MatchRows, T.MatchRows, 5);
			Players(D.PlayerRows, T.PlayerTable, 4, 2);
			Players(D.RefereePlayerRows, T.RefPlayerTable, 4, 2);
			Ints(D.RefereeMatchRows, T.RefMatchRows, 3);
			Players(D.TagPlayerRows, T.TagPlayerTable, 8, 4);
			for (int32 I = 0; I < 8 && I < D.TagPlayerRows.Num(); ++I) { Ints(D.TagPlayerRows[I].LabelControllers, T.TagLabelPad[I], 4); }
			Three(D.TriplePlayerRows, T.TriplePlayerTable, 7);
			Three(D.HandicapPlayerRows, T.HandicapPlayerTable, 6);
			Three(D.RefereeTriplePlayerRows, T.RefTriplePlayerTable, 7);
			Three(D.RefereeHandicapPlayerRows, T.RefHandicapPlayerTable, 6);
			int32* Lists[6] = { T.RuleListSingle, T.RuleListLadder, T.RuleListIron, T.RuleListTag, T.RuleListIronTag, T.RuleListRumble };
			const int32 ListN[6] = { 9, 2, 9, 9, 9, 9 };
			for (int32 I = 0; I < 6 && I < D.RuleLists.Num(); ++I) { Ints(D.RuleLists[I].Values, Lists[I], ListN[I]); }
			Rows(D.RumbleOrderRows, T.OrderRows, 3);
			Players(D.RumblePlayerRows, T.RumblePlayerTable, 8, 4);
			Floats(D.RumbleTabCentres, T.RumbleTabCentre, 6);
			for (int32 I = 0; I < 7 && I < D.BeltRows.Num(); ++I) { T.BeltByRow[I] = D.BeltRows[I].Kind; T.BeltRowFiles[I] = UNMMenuScreensData::FileOf(D.BeltRows[I].Label); T.BeltRowHalfW[I] = D.BeltRows[I].HalfWidth; }
			for (int32 I = 0; I < 2 && I < D.TagBeltRows.Num(); ++I) { T.TagBeltByRow[I] = D.TagBeltRows[I].Kind; T.TagBeltRowFiles[I] = UNMMenuScreensData::FileOf(D.TagBeltRows[I].Label); }
			Files(D.TitlePictures, T.BeltPicture, 7);
			Floats(D.TabCentres, T.TabCentre, 5);
			Rows(D.KotrMatchRows, T.KotrMatchRows, 5);
			float* Cells[5] = { T.C3, T.C4, T.C5, T.C6, T.C7 };
			for (int32 I = 0; I < 5 && I < D.CellCentres.Num(); ++I) { Floats(D.CellCentres[I].Values, Cells[I], I + 3); }
		});
	}
	// A handicap's "1P & CPU" partner carries 1P's own pad (the commit makes him the CPU); in the referee handicap the team's CPU partner
	// is a real CPU slot (pad 0).
	const FThreePlayerRow& ThreeRowOf(bool bRef, bool bTriple, int32 Row)
	{
		return bTriple ? (bRef ? TabsT().RefTriplePlayerTable : TabsT().TriplePlayerTable)[FMath::Clamp(Row, 0, 6)] : (bRef ? TabsT().RefHandicapPlayerTable : TabsT().HandicapPlayerTable)[FMath::Clamp(Row, 0, 5)];
	}

	// RULES in a Royal Rumble ends with our own Ring Capacity (4 to 9 men in the ring).
	const ENMFEScreen RumbleTabOrder[6] = { ENMFEScreen::Match, ENMFEScreen::Number, ENMFEScreen::Player, ENMFEScreen::Arena, ENMFEScreen::Rules, ENMFEScreen::Belt };
	const TCHAR* const RumbleTabName[6] = { TEXT("order"), TEXT("number"), TEXT("player"), TEXT("arena"), TEXT("rules"), TEXT("belt") };

	inline const FMatchRow& MatchRowOf(int32 Mode, int32 Row);

	const ENMFEScreen TabOrder[5] = { ENMFEScreen::Match, ENMFEScreen::Player, ENMFEScreen::Arena, ENMFEScreen::Rules, ENMFEScreen::Belt };

	const ENMFEScreen KotrTabOrder[5] = { ENMFEScreen::Match, ENMFEScreen::Number, ENMFEScreen::Arena, ENMFEScreen::Rules, ENMFEScreen::Belt };
	const TCHAR* const KotrTabLabel[5] = { TEXT("txt_tab_0"), TEXT("txt_tab_kr_number"), TEXT("txt_tab_2"), TEXT("txt_tab_3"), TEXT("txt_tab_4") };

	inline const FMatchRow& MatchRowOf(int32 Mode, int32 Row)
	{
		if (Mode == 3)
		{
			return TabsT().KotrMatchRows[FMath::Clamp(Row, 0, 4)];
		}
		return Mode == 1 ? TabsT().OrderRows[FMath::Clamp(Row, 0, 2)] : TabsT().MatchRows[Mode == 4 ? TabsT().RefMatchRows[FMath::Clamp(Row, 0, 2)] : FMath::Clamp(Row, 0, 4)];
	}

	// func_80133270 for a Royal Rumble: with every fall off, only Count Out "Lose" lets the match end.
	inline bool IsRumbleDrawRecord(const uint8 B[12])
	{
		return B[3] != 0 && B[4] != 0 && B[5] != 0 && B[7] != 0 && B[8] != 1 && B[2] != 0;
	}
}

int32 ANMFrontEndGameMode::MatchRowCount(int32 Mode) { return Mode == 2 ? 17 : Mode == 5 || Mode == 6 ? 4 : Mode == 4 || Mode == 1 ? 3 : 5; }
int32 ANMFrontEndGameMode::MatchRowFile(int32 Mode, int32 Row)
{
	Row = FMath::Clamp(Row, 0, MatchRowCount(Mode) - 1);
	return Mode == 2 ? 0 : MatchRowOf(Mode, Row).File;
}
bool ANMFrontEndGameMode::MatchRowEnabled(int32 Mode, int32 Row)
{
	return Mode == 2 ? PpvKindPlayable(PpvRowKind(Row)) : Row >= 0 && Row < MatchRowCount(Mode);
}
int32 ANMFrontEndGameMode::PlayerRowPad(int32 Row, int32 Slot) const
{
	if (IsThreeWayKind() && KindMode() != 1)
	{
		return ThreeRowOf(IsRefKind(), IsTripleKind(), Row).Slot[Slot & 3];
	}
	return IsTagKind() ? TabsT().TagPlayerTable[FMath::Clamp(Row, 0, 7)].Slot[Slot & 3] : TabsT().PlayerTable[FMath::Clamp(Row, 0, 3)].Slot[Slot & 1];
}
bool ANMFrontEndGameMode::PlayerRowEnabled(int32 Row) const
{
	if (Row < 0 || Row >= PlayerRowCount())
	{
		return false;
	}
	if (IsThreeWayKind() && KindMode() != 1)
	{
		return ThreeRowOf(IsRefKind(), IsTripleKind(), Row).Pads <= PadCount();
	}
	return (KindMode() == 1 ? TabsT().RumblePlayerTable[Row].Pads : KindMode() == 4 ? TabsT().RefPlayerTable[Row].Pads : IsTagKind() ? TabsT().TagPlayerTable[Row].Pads : TabsT().PlayerTable[Row].Pads) <= PadCount();
}
float ANMFrontEndGameMode::PlayerTileCentre(int32 Tiles, int32 K)
{
	switch (Tiles)
	{
	case 3: return TabsT().C3[FMath::Clamp(K, 0, 2)];
	case 4: return TabsT().C4[FMath::Clamp(K, 0, 3)];
	case 5: return TabsT().C5[FMath::Clamp(K, 0, 4)];
	case 6: return TabsT().C6[FMath::Clamp(K, 0, 5)];
	default: return TabsT().C7[FMath::Clamp(K, 0, 6)];
	}
}
int32 ANMFrontEndGameMode::ResultCodeOf(int32 Decision, int32 KindBits, int32 WinnerTeam)
{
	// func_80138360: a triple threat: the first winner's slot + 1 (else 0xF), OR'd with the first loser's 4 / 8 / 0xC; a tag or handicap
	// kind: 1 team A, 2 team B, 3 neither; else 1 slot 0 won, 2 slot 1, 3 neither.
	const uint32 D = uint32(Decision);
	if (D == 0)
	{
		return 0;
	}
	if (KindBits & 4)
	{
		int32 C = (D & 1) ? 1 : (D & 2) ? 2 : (D & 4) ? 3 : 0xF;
		C |= (D & 0x10) ? 4 : (D & 0x20) ? 8 : (D & 0x40) ? 0xC : 0;
		return C;
	}
	if (KindBits & 0xA)
	{
		return (D & 0x200) || WinnerTeam == 0 ? 1 : (D & 0x100) || WinnerTeam == 1 ? 2 : 3;
	}
	return (D & 1) ? 1 : (D & 2) ? 2 : 3;
}
int32 ANMFrontEndGameMode::PlayerRowTiles(int32 Row, const TCHAR* Out[7]) const
{
	static const TCHAR* const PadTile[5] = { TEXT("ptile_cpu"), TEXT("ptile_1p"), TEXT("ptile_2p"), TEXT("ptile_3p"), TEXT("ptile_4p") };
	Row = FMath::Clamp(Row, 0, PlayerRowCount() - 1);
	if (IsThreeWayKind() && KindMode() != 1)
	{
		const FThreePlayerRow& R = ThreeRowOf(IsRefKind(), IsTripleKind(), Row);
		if (!IsRefKind() && R.Pads == 0)
		{
			Out[0] = TEXT("ptile_watch");
			return 1;
		}
		int32 N = 0;
		if (IsRefKind())
		{
			Out[N++] = TEXT("ptile_ref");
		}
		Out[N++] = PadTile[R.Label[0]];
		Out[N++] = IsTripleKind() ? TEXT("ptile_vs") : TEXT("ptile_amp");
		Out[N++] = PadTile[R.Label[1]];
		Out[N++] = TEXT("ptile_vs");
		Out[N++] = PadTile[R.Label[2]];
		return N;
	}
	if (IsTagKind() && KindMode() != 1)
	{
		if (Row == 7)
		{
			Out[0] = TEXT("ptile_watch");
			return 1;
		}
		static const TCHAR* const Joins[3] = { TEXT("ptile_amp"), TEXT("ptile_vs"), TEXT("ptile_amp") };
		for (int32 K = 0; K < 4; ++K)
		{
			Out[K * 2] = PadTile[TabsT().TagLabelPad[Row][K]];
			if (K < 3)
			{
				Out[K * 2 + 1] = Joins[K];
			}
		}
		return 7;
	}
	if (KindMode() == 1)
	{
		if (Row == 7)
		{
			Out[0] = TEXT("ptile_watch");
			return 1;
		}
		for (int32 K = 0; K < 4; ++K)
		{
			Out[K * 2] = PadTile[TabsT().RumblePlayerTable[Row].Slot[K]];
			if (K < 3)
			{
				Out[K * 2 + 1] = TEXT("ptile_vs");
			}
		}
		return 7;
	}
	if (KindMode() == 4)
	{
		Out[0] = TEXT("ptile_ref");
		Out[1] = PadTile[TabsT().RefPlayerTable[Row].Slot[0]];
		Out[2] = TEXT("ptile_vs");
		Out[3] = PadTile[TabsT().RefPlayerTable[Row].Slot[1]];
		return 4;
	}
	if (Row == 3)
	{
		Out[0] = TEXT("ptile_watch");
		return 1;
	}
	Out[0] = PadTile[TabsT().PlayerTable[Row].Slot[0]];
	Out[1] = TEXT("ptile_vs");
	Out[2] = PadTile[TabsT().PlayerTable[Row].Slot[1]];
	return 3;
}
int32 ANMFrontEndGameMode::GetRuleCount() const
{
	return KindMode() == 5 || IsCageKind() || (GetMenuMode() == 3 && (MenuMatchFlags & 0x100000)) ? 2 : KindMode() == 4 || IsThreeWayKind() ? 8
		: (GetMenuMode() == 2 && KindMode() == 1) ? 8 : 9;
}
int32 ANMFrontEndGameMode::GetRuleId(int32 Row) const
{
	if (IsCageKind())
	{
		return TabsT().RuleListLadder[FMath::Clamp(Row, 0, 1)];
	}
	if (GetMenuMode() == 3)
	{
		return (MenuMatchFlags & 0x100000) ? TabsT().RuleListLadder[FMath::Clamp(Row, 0, 1)] : IsTagKind() ? TabsT().RuleListTag[FMath::Clamp(Row, 0, 8)] : TabsT().RuleListSingle[FMath::Clamp(Row, 0, 8)];
	}
	return KindMode() == 1 ? TabsT().RuleListRumble[FMath::Clamp(Row, 0, 8)] : KindMode() == 5 ? TabsT().RuleListLadder[FMath::Clamp(Row, 0, 1)]
		: KindMode() == 6 ? (IsTagKind() ? TabsT().RuleListIronTag : TabsT().RuleListIron)[FMath::Clamp(Row, 0, 8)] : IsTagKind() ? TabsT().RuleListTag[FMath::Clamp(Row, 0, 8)]
		: TabsT().RuleListSingle[FMath::Clamp(Row, 0, 8)];
}
int32 ANMFrontEndGameMode::RuleValueCount(int32 Id) { return Id == 0x08 || Id == 0x14 || Id == 0x16 ? 6 : Id == 0x09 ? 5 : Id == 0x0A ? 4 : Id == 0x11 || Id == 0x0B ? 3 : 2; }
int32 ANMFrontEndGameMode::RuleByte(int32 Id)
{
	switch (Id)
	{
	case 0x08: case 0x09: return 1;
	case 0x0A: case 0x0B: return 2;
	case 0x15: return 11;
	case 0x14: return 10;
	case 0x16: return 12;   // our Ring Capacity: a byte of our own past NM's twelve
	case 0x0C: return 3;
	case 0x0D: return 4;
	case 0x0E: return 5;
	case 0x0F: return 6;
	case 0x10: return 7;
	case 0x11: case 0x12: return 8;
	default: return 9;
	}
}
int32 ANMFrontEndGameMode::BeltOfRow(int32 Row) const
{
	return IsTagKind() ? TabsT().TagBeltByRow[FMath::Clamp(Row, 0, 1)] : TabsT().BeltByRow[FMath::Clamp(Row, 0, 6)];
}
int32 ANMFrontEndGameMode::BeltRowFile(int32 Row) const
{
	return IsTagKind() ? TabsT().TagBeltRowFiles[FMath::Clamp(Row, 0, 1)] : TabsT().BeltRowFiles[FMath::Clamp(Row, 0, 6)];
}
int32 ANMFrontEndGameMode::BeltRowHalfWidth(int32 Row) const
{
	return IsTagKind() ? 40 : TabsT().BeltRowHalfW[FMath::Clamp(Row, 0, 6)];
}

bool ANMFrontEndGameMode::BeltRowEnabled(int32 Row) const
{
	// func_8013B5F8: Non Title Match always; a title when it is unlocked and not busy, except in King of the Ring when it is the saved
	// tournament's own title.
	if (Row == 0)
	{
		return true;
	}
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (!GI || !GI->IsTitleUnlocked(BeltOfRow(Row)))
	{
		return false;
	}
	const int32 Busy = GI->GetSave()->TitleBusy(BeltOfRow(Row));
	if (GetMenuMode() == 2)
	{
		// func_8013B5F8 in mode 2: also disabled when any match 0 .. count - 1 of the card being edited has it, the edited one included
		for (int32 I = 0; I < Ppv.Count && I < FNMPpvState::Max; ++I)
		{
			if (Ppv.Rec[I].Belt == BeltOfRow(Row))
			{
				return false;
			}
		}
	}
	return Busy == 0 || (GetMenuMode() == 3 && (Busy & 1));
}

bool ANMFrontEndGameMode::IsBeltTabOpen() const
{
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	return GI && GI->AnyTitleUnlocked();
}

int32 ANMFrontEndGameMode::ChampionId(int32 InBelt, int32* OutCostume) const
{
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (!GI || InBelt < 0 || InBelt >= UNMSaveGame::NumTitles)
	{
		return 0;
	}
	const FNMChampion& C = GI->Champion(InBelt);
	if (OutCostume)
	{
		*OutCostume = C.Costume & 3;
	}
	return C.Row.IsEmpty() ? 0 : IdOfRow(C.Row);
}

int32 ANMFrontEndGameMode::RememberedIndex() const
{
	if (GetMenuMode() == 3)
	{
		return Kr.Kind == 0x41 ? 11 : Kr.Kind == 0x42 ? 12 : Kr.Kind == 0x10 ? 10 : Kr.Kind == 2 ? 9 : 8;
	}
	const int32 Kind = IsCageKind() ? 4 : IsTagKind() ? 1 : IsTripleKind() ? 2 : IsHandicapKind() ? 3 : 0;
	return GetMenuMode() == 1 ? 5 + GetRumbleOrder() : GetMenuMode() == 5 ? 16 + Kind : GetMenuMode() == 4 ? 13 + (Kind >= 2 ? Kind - 1 : 0) : GetMenuMode() == 6 ? 0x14 + Kind : Kind;
}
int32 ANMFrontEndGameMode::RuleSetSlot() const
{
	return GetMenuMode() == 1 ? 13 : FNMMatchRules::RuleSetSlotOf(MenuMatchFlags & ~int32(NMMatchType::PayPerView | NMMatchType::KingOfTheRing | NMMatchType::Belt));
}

void ANMFrontEndGameMode::EnterMode(int32 MatchFlags)
{
	MenuMatchFlags = MatchFlags;
	SessMatch = SessPlayer = -1;
	bSessRules = false;
	SessBelt = -2;
	bRulesLoaded = false;
	Belt = -1;
	bRematch = false;
	CurSlot = 0;
	FMemory::Memzero(SlotId);
	SeatedChampion = 0;
	SessCount = -1;
	RumbleCount = RumbleSlots = 4;
	TeamSize[0] = TeamSize[1] = TeamSize[2] = TeamSize[3] = 0;
	EntrantIds.Reset();
	EntrantTypes.Reset();
	for (const ENMFEScreen S : RumbleTabOrder)
	{
		ArmEnter(S);
	}
	if (GetMenuMode() == 3)
	{
		EnterKotr();
		return;
	}
	BuildMatchTab();
	CutToScreen(ENMFEScreen::Match);
}

void ANMFrontEndGameMode::BuildMatchTab()
{
	MatchRow = SessMatch >= 0 && SessMatch < MatchRowCount(GetMenuMode()) ? SessMatch : 0;
}

void ANMFrontEndGameMode::CommitMatchTab()
{
	// Kind and count from the row; when the row differs from the one committed before, this stay's PLAYER, RULES and BELT are forgotten
	// (ARENA is kept).
	CurSlot = 0;
	FMemory::Memzero(SlotId);
	if (SessMatch != MatchRow)
	{
		SessPlayer = -1;
		bSessRules = false;
		bRulesLoaded = false;
		SessBelt = -2;
		SessCount = -1;
	}
	if (GetMenuMode() == 2)
	{
		PpvCommitMatchRow();
		return;
	}
	SessMatch = MatchRow;
	const int32 Mode = GetMenuMode();
	if (Mode == 0 || Mode == 5 || Mode == 6)
	{
		// Our match word: single 0x1000, tag 0x2000, triple threat 0x8000, handicap 0x20000, Exhibition's cage 0x1000 | 0x10000, plus the
		// mode's ladder / Ironman bits.
		const int32 ModeBits = MenuMatchFlags & int32(NMMatchType::Ladder | NMMatchType::IronMan);
		MenuMatchFlags = ModeBits | (MatchRow == 1 ? int32(NMMatchType::Tag) : MatchRow == 2 ? int32(NMMatchType::TripleThreat) : MatchRow == 3 ? int32(NMMatchType::Handicap)
			: MatchRow == 4 ? int32(NMMatchType::Single | NMMatchType::Cage) : 0x1000);
	}
	if (Mode == 4)
	{
		// Guest Referee's rows: Single, Triple Threat, Handicap -> 0x81400, 0x88800, 0xA0800 (0x400 / 0x800: the referee's match slot bit).
		MenuMatchFlags = MatchRow == 1 ? 0x88800 : MatchRow == 2 ? 0xA0800 : 0x81400;
	}
	if (Mode == 3)
	{
		KotrCommitMatchRow();
	}
	if (GetMenuMode() == 1)
	{
		RumbleSlots = 4;
		RumbleCount = 4;
		TeamSize[0] = TeamSize[1] = TeamSize[2] = TeamSize[3] = 0;
	}
}

void ANMFrontEndGameMode::BuildPlayerTab()
{
	const int32 Rows = PlayerRowCount();
	int32 First = 0;
	while (First < Rows - 1 && !PlayerRowEnabled(First))
	{
		++First;
	}
	int32 C = SessPlayer;
	if (C < 0 || C < First)
	{
		UNMGameInstance* GI = UNMGameInstance::Get(this);
		C = GI ? GI->Remembered(RememberedIndex()).PlayerRow : -1;
	}
	PlayerRow = (C >= First && C < Rows) ? C : First;
}

void ANMFrontEndGameMode::WritePlayerRow(int32 Row)
{
	Row = FMath::Clamp(Row, 0, PlayerRowCount() - 1);
	if (KindMode() == 1)
	{
		FMemory::Memzero(Controller);
		for (int32 K = 0; K < 4; ++K)
		{
			Controller[K] = TabsT().RumblePlayerTable[Row].Slot[K];
		}
	}
	else if (IsThreeWayKind())
	{
		FMemory::Memzero(Controller);
		const FThreePlayerRow& R = ThreeRowOf(IsRefKind(), IsTripleKind(), Row);
		for (int32 K = 0; K < 4; ++K)
		{
			Controller[K] = R.Slot[K];
		}
	}
	else if (KindMode() == 4)
	{
		Controller[0] = 1;
		Controller[1] = TabsT().RefPlayerTable[Row].Slot[0];
		Controller[2] = TabsT().RefPlayerTable[Row].Slot[1];
	}
	else if (IsTagKind())
	{
		FMemory::Memzero(Controller);
		for (int32 K = 0; K < 4; ++K)
		{
			Controller[K] = TabsT().TagPlayerTable[Row].Slot[K];
		}
	}
	else
	{
		Controller[0] = TabsT().PlayerTable[Row].Slot[0];
		Controller[1] = TabsT().PlayerTable[Row].Slot[1];
	}
	SessPlayer = Row;
	bPlayerWritten = true;
}

void ANMFrontEndGameMode::BuildRulesTab()
{
	// The cursor is row 0 on every arrival.
	if (GetMenuMode() == 2)
	{
		// Mode 2: a kind just committed on MATCH has the zero record; a match not re-chosen copies the card record's own rules; after a
		// visit the record is kept. Nothing comes from the rule sets.
		if (!bSessRules && !bRulesLoaded)
		{
			FMemory::Memcpy(RuleRecord, Ppv.Rec[FMath::Clamp(Ppv.Shown, 0, FNMPpvState::Max - 1)].Rules, 12);
			bRulesLoaded = true;
		}
		for (int32 Row = 0; Row < GetRuleCount(); ++Row)
		{
			const int32 Id = GetRuleId(Row);
			uint8& V = RuleRecord[RuleByte(Id)];
			V = uint8(FMath::Min<int32>(V, RuleValueCount(Id) - 1));
		}
		FMemory::Memcpy(RuleEdit, RuleRecord, sizeof(RuleEdit));
		RuleRow = 0;
		return;
	}
	if (!bSessRules)
	{
		UNMGameInstance* GI = UNMGameInstance::Get(this);
		if (GI && GetMenuMode() == 3)
		{
			// Mode 3 always unpacks the King of the Ring block's own rules: the last tournament's, zero on a new save.
			const TArray<uint8>& K = GI->GetSave()->Kotr.Rules;
			FMemory::Memzero(RuleRecord);
			FMemory::Memcpy(RuleRecord, K.GetData(), FMath::Min(K.Num(), 12));
		}
		else if (GI)
		{
			GI->GetRuleSet(RuleSetSlot(), RuleRecord);
		}
		// a value past its option's count (a file edited by hand) would draw nothing and wrap oddly
		for (int32 Row = 0; Row < GetRuleCount(); ++Row)
		{
			const int32 Id = GetRuleId(Row);
			uint8& V = RuleRecord[RuleByte(Id)];
			V = uint8(FMath::Min<int32>(V, RuleValueCount(Id) - 1));
		}
		FMemory::Memcpy(RuleEdit, RuleRecord, sizeof(RuleEdit));
		bRulesLoaded = true;
	}
	RuleRow = 0;
}

void ANMFrontEndGameMode::CommitRulesTab()
{
	FMemory::Memcpy(RuleRecord, RuleEdit, sizeof(RuleRecord));
	bSessRules = true;
	bRulesLoaded = true;
	if (GetMenuMode() == 1)
	{
		SetRumbleSlots();
	}
	if (GetMenuMode() == 2)
	{
		FMemory::Memcpy(Ppv.Rec[FMath::Clamp(Ppv.Shown, 0, FNMPpvState::Max - 1)].Rules, RuleRecord, 12);
	}
}

void ANMFrontEndGameMode::BuildBeltTab()
{
	int32 B = SessBelt;
	if (B < -1)
	{
		UNMGameInstance* GI = UNMGameInstance::Get(this);
		B = GetMenuMode() == 2 ? -1 : GI ? GI->Remembered(RememberedIndex()).Belt : -1;
	}
	BeltRow = 0;
	for (int32 Row = 0; Row < BeltRowCount(); ++Row)
	{
		if (BeltOfRow(Row) == B && BeltRowEnabled(Row))
		{
			BeltRow = Row;
		}
	}
}

void ANMFrontEndGameMode::PickBeltRow(int32 Row)
{
	Belt = SessBelt = BeltOfRow(Row);
	UE_LOG(LogNMFETabs, Log, TEXT("NMFE belt: %d"), Belt);
}

void ANMFrontEndGameMode::CommitArenaTab()
{
	if (UNMGameInstance* GI = UNMGameInstance::Get(this))
	{
		GI->LastArena = ArenaIdNow();
		UE_LOG(LogNMFETabs, Log, TEXT("NMFE arena chosen: %d"), GI->LastArena);
	}
}

void ANMFrontEndGameMode::FillSkippedTabs()
{
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	const FNMRemembered Kept = GI ? GI->Remembered(RememberedIndex()) : FNMRemembered();
	// PLAYER: this stay's row, else the remembered one, clamped to what the controllers allow (a controller pulled out since can't leave
	// an impossible row).
	int32 Row = SessPlayer >= 0 ? SessPlayer : Kept.PlayerRow;
	int32 First = 0;
	while (First < PlayerRowCount() - 1 && !PlayerRowEnabled(First))
	{
		++First;
	}
	if (GetMenuMode() != 3 && GetMenuMode() != 2)
	{
		WritePlayerRow(Row >= First && Row < PlayerRowCount() ? Row : First);
	}
	if (!bSessRules && !bRulesLoaded)
	{
		const int32 KeepRow = RuleRow;
		BuildRulesTab();
		RuleRow = KeepRow;
	}
	// BELT: this stay's choice, else the remembered one; past the last title = none. Then the tag title is dropped in a match that is not
	// tag, and any other title in a tag match.
	int32 B = SessBelt;
	if (B < -1)
	{
		B = GetMenuMode() == 2 ? -1 : Kept.Belt;
	}
	if (B > 6 || (B == 1) != IsTagKind())
	{
		B = -1;
	}
	if (B >= 0 && GI && GI->GetSave()->TitleBusy(B) != 0)
	{
		B = -1;   // func_8010CC24: a busy title is dropped (in every mode, the King of the Ring's own included)
	}
	Belt = SessBelt = B;
	if (GetMenuMode() == 3)
	{
		int32 N = SessCount;
		if (N < 1)
		{
			N = Kept.Count;
		}
		if (N < 1)
		{
			N = 16;
		}
		Kr.Count = FMath::Clamp(N, 3, 16);
		Kr.HiA = Kr.HiB = 0;
		KotrSelectSlots = (Kr.Kind & 2) ? 2 * Kr.Count : Kr.Count;
	}
	if (GetMenuMode() == 1)
	{
		int32 N = SessCount;
		if (N < 1)
		{
			N = Kept.Count;
			if (N >= 1)
			{
				SessCount = N;   // NM copies the remembered count into the visit's choice, so the matchup's confirm writes it back (not -1)
			}
		}
		if (N < 1)
		{
			N = 4;
		}
		RumbleCount = FMath::Clamp(N, 4, MaxSlots);
		SetRumbleSlots();
	}
}

void ANMFrontEndGameMode::GoTab(ENMFEScreen To, int32 Sound)
{
	// The screen number changes on the input's update: the strip's highlight cuts, the two lists cross-fade, the prompt fades out and
	// comes back when the new tab's lock ends.
	Sfx(Sound);
	bPromptAsked = false;
	CutToScreen(To);
}

void ANMFrontEndGameMode::TabToMain()
{
	if (GetMenuMode() == 2)
	{
		Sfx(0x403);
		bPromptAsked = false;
		Belt = -1;
		MenuMatchFlags = int32(NMMatchType::PayPerView | 0x1000u);
		ArmEnter(ENMFEScreen::Card);
		CutToScreen(ENMFEScreen::Card);
		return;
	}
	// RULES' edits are gone.
	Sfx(0x403);
	bPromptAsked = false;
	Belt = -1;
	EnterCount[MainPage] = 0x88;
	EnterStep[MainPage] = 0x10;
	CutToScreen(ENMFEScreen::Main);
}

void ANMFrontEndGameMode::GoToSelect(ENMFEScreen From)
{
	Sfx(0x402);
	bPromptAsked = false;
	FillSkippedTabs();
	UE_LOG(LogNMFETabs, Log, TEXT("NMFE to select from screen %d: match row %d, player row %d (pads %d, %d), arena %d, belt %d, rules %02X %02X %02X %02X %02X %02X %02X %02X %02X"),
		int32(From), FMath::Max(SessMatch, 0), SessPlayer, Controller[0], Controller[1], UNMGameInstance::Get(this) ? UNMGameInstance::Get(this)->LastArena : -1, Belt,
		RuleRecord[1], RuleRecord[2], RuleRecord[3], RuleRecord[4], RuleRecord[5], RuleRecord[6], RuleRecord[7], RuleRecord[8], RuleRecord[9]);
	if (KindMode() == 1 ? IsRumbleDrawRecord(RuleRecord) : FNMMatchRules::IsDrawRecord(RuleRecord, MenuMatchFlags & ~int32(NMMatchType::PayPerView)))
	{
		DialogKind = 0;
		DialogFrom = From;
		DialogState = 0x46;
		DialogTimer = 0;
		DialogDim = 0;
		DialogChoice = 1;
		bDialogYes = false;
		return;
	}
	EnterSelectFrom(From);
}

void ANMFrontEndGameMode::EnterSelectFrom(ENMFEScreen From)
{
	if (GetMenuMode() == 1 && GetRumbleOrder() == 2 && RumbleSlots > 4)
	{
		// Team Battle with more than four: the team screen in its edit mode first, through the same black. Its Decision goes on to Select,
		// and B on Select's first pick comes back to it.
		TeamsFrom = From;
		SelectFrom = ENMFEScreen::Teams;
		EnterTeams(false);
		BeginToScreen(ENMFEScreen::Teams);
		return;
	}
	SelectFrom = From;
	bClearOnEnter = true;
	BeginToScreen(ENMFEScreen::Select);
}

void ANMFrontEndGameMode::SeatChampion()
{
	// func_80110DF4: with a title at stake its holder sits in the last Select slot in his stored Type, and only the challenger is picked.
	// A vacant title seats nobody.
	SeatedChampion = 0;
	SeatedPartner = 0;
	int32 C = 0;
	const int32 Id = ChampionId(Belt, &C);
	if (Id != 0)
	{
		// Slot 1 of a single, slot 2 with a guest referee. The Royal Rumble: slot 0, and the picks start at 1. A tag kind with the Tag Team
		// title: slots 2 and 3, only team A is picked; King of the Ring: slots 0 and 1, the picks from 2.
		const int32 Last = ChampionSlot();
		SlotId[Last] = Id;
		SlotCostume[Last] = C;
		SeatedChampion = Id;
		if (IsTagKind() && Belt == 1)
		{
			UNMGameInstance* GI = UNMGameInstance::Get(this);
			const FNMChampion* Champ = GI ? &GI->Champion(1) : nullptr;
			const int32 PartnerId = Champ && !Champ->PartnerRow.IsEmpty() ? IdOfRow(Champ->PartnerRow) : 0;
			if (PartnerId != 0)
			{
				SlotId[Last + 1] = PartnerId;
				SlotCostume[Last + 1] = Champ->PartnerCostume & 3;
				SeatedPartner = PartnerId;
			}
			UE_LOG(LogNMFETabs, Log, TEXT("NMFE partner seated in slot %d: %s type %d"), Last + 1, PartnerId ? *RowOf(PartnerId) : TEXT("(none)"), Champ ? (Champ->PartnerCostume & 3) + 1 : 0);
		}
		if (KindMode() == 1 || GetMenuMode() == 3)
		{
			CurSlot = IsTagKind() && SeatedPartner != 0 ? 2 : 1;
		}
		UE_LOG(LogNMFETabs, Log, TEXT("NMFE champion seated in slot %d: %s type %d"), Last, *RowOf(Id), C + 1);
	}
}

void ANMFrontEndGameMode::RememberMatchStart()
{
	// On the matchup's confirm (not a rematch): this mode and kind's record and rules are saved.
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (!GI || bRematch || GetMenuMode() == 3 || GetMenuMode() == 2)
	{
		return;
	}
	FNMRemembered& R = GI->Remembered(RememberedIndex());
	R.PlayerRow = SessPlayer;
	R.Belt = Belt;
	if (GetMenuMode() == 1)
	{
		R.Count = SessCount;
	}
	GI->SetRuleSet(RuleSetSlot(), RuleRecord);
	GI->WriteSave();
	UE_LOG(LogNMFETabs, Log, TEXT("NMFE remembered for record %d: player row %d, belt %d; rule set %d saved"), RememberedIndex(), R.PlayerRow, R.Belt, RuleSetSlot());
}

void ANMFrontEndGameMode::WriteChampion()
{
	// On Quit after a decided title match the winner becomes the holder; Rematch writes nothing.
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (IsTagKind())
	{
		// A tag kind: the winning team's first slot is the champion, its second the partner, whoever scored. Not on a DQ or a count-out.
		const int32 S = PostWinnerTeam == 0 ? 0 : PostWinnerTeam == 1 ? 2 : -1;
		if (GI && PostBelt >= 0 && PostBelt < UNMSaveGame::NumTitles && S >= 0 && SlotId[S] != 0 && SlotId[S + 1] != 0 && !bPostTitleKept)
		{
			FNMChampion& C = GI->Champion(PostBelt);
			C.Row = RowOf(SlotId[S]);
			C.Costume = SlotCostume[S] & 3;
			C.PartnerRow = RowOf(SlotId[S + 1]);
			C.PartnerCostume = SlotCostume[S + 1] & 3;
			GI->WriteSave();
			UE_LOG(LogNMFETabs, Log, TEXT("NMFE title %d: the champions are %s type %d and %s type %d"), PostBelt, *C.Row, C.Costume + 1, *C.PartnerRow, C.PartnerCostume + 1);
		}
		PostBelt = -1;
		Belt = -1;
		return;
	}
	// Match slot n is Select slot n, or n + 1 behind the referee's slot 0. The first winner's slot takes it; in a handicap the team-A man
	// who scored takes it alone.
	const int32 WinSlot = PostWinner >= 0 ? SelectSlotOfMatch(PostWinner) : -1;
	if (GI && PostBelt >= 0 && PostBelt < UNMSaveGame::NumTitles && PostWinner >= 0 && PostWinner < MatchWrestlers() && SlotId[WinSlot] != 0 && !bPostTitleKept)
	{
		FNMChampion& C = GI->Champion(PostBelt);
		C.Row = RowOf(SlotId[WinSlot]);
		C.Costume = SlotCostume[WinSlot];
		C.PartnerRow.Reset();
		C.PartnerCostume = 0;
		GI->WriteSave();
		UE_LOG(LogNMFETabs, Log, TEXT("NMFE title %d: the champion is %s type %d"), PostBelt, *C.Row, C.Costume + 1);
	}
	PostBelt = -1;
	Belt = -1;
}

void ANMFrontEndGameMode::StepMatchTab(const FMenuPad& P)
{
	if (!bInputOpen)
	{
		return;
	}
	bPromptAsked = true;
	const int32 Mode = GetMenuMode();
	const int32 N = MatchRowCount(Mode);
	const int32 Dirs = P.Repeat & (KUp | KDown | KLeft | KRight);
	if (Mode == 2 && Dirs)
	{
		// Mode 2's three columns (rows 0..5, 6..12, 13..16): up / down within the column, wrapping; left / right to the other columns' row at
		// the same height (the column's last when it is shorter), round; rows we can't play are passed over.
		static const int32 First[4] = { 0, 6, 13, 17 };
		const int32 Col = MatchRow < 6 ? 0 : MatchRow < 13 ? 1 : 2;
		int32 To = MatchRow;
		if (Dirs & (KUp | KDown))
		{
			const int32 Len = First[Col + 1] - First[Col];
			for (int32 D = 1; D <= Len; ++D)
			{
				const int32 T = First[Col] + (MatchRow - First[Col] + ((Dirs & KUp) ? Len - D : D)) % Len;
				if (MatchRowEnabled(Mode, T)) { To = T; break; }
			}
		}
		else
		{
			const int32 Line = MatchRow - First[Col];
			for (int32 K = 1; K <= 3 && To == MatchRow; ++K)
			{
				const int32 C = (Col + ((Dirs & KLeft) ? 3 - K : K)) % 3;
				const int32 Len = First[C + 1] - First[C];
				for (int32 L = FMath::Min(Line, Len - 1); L >= 0; --L)
				{
					if (MatchRowEnabled(Mode, First[C] + L)) { To = First[C] + L; break; }
				}
				for (int32 L = FMath::Min(Line, Len - 1) + 1; L < Len && To == MatchRow; ++L)
				{
					if (MatchRowEnabled(Mode, First[C] + L)) { To = First[C] + L; break; }
				}
			}
		}
		if (To != MatchRow)
		{
			MatchRow = To;
			Sfx(0x401);
		}
	}
	else if (Dirs)
	{
		const int32 Step = (Dirs & (KUp | KLeft)) ? -1 : 1;
		for (int32 D = 1; D <= N; ++D)
		{
			const int32 T = (MatchRow + Step * D + N * D) % N;
			if (MatchRowEnabled(Mode, T))
			{
				if (T != MatchRow)
				{
					MatchRow = T;
					Sfx(0x401);
				}
				break;
			}
		}
	}
	if (P.Pressed & KStart)
	{
		CommitMatchTab();
		GoToSelect(ENMFEScreen::Match);
	}
	else if (Mode == 2 && ((P.Pressed & KA) || (P.Repeat & KR)))
	{
		CommitMatchTab();
		BuildRulesTab();
		GoTab(ENMFEScreen::Rules, (P.Pressed & KA) ? 0x402 : 0x407);
	}
	else if ((P.Pressed & KA) || (P.Repeat & KR))
	{
		CommitMatchTab();
		if (Mode == 3)
		{
			BuildKotrNumber();
			GoTab(ENMFEScreen::Number, (P.Pressed & KA) ? 0x402 : 0x407);
		}
		else if (Mode == 1)
		{
			BuildNumberTab();
			GoTab(ENMFEScreen::Number, (P.Pressed & KA) ? 0x402 : 0x407);
		}
		else
		{
			BuildPlayerTab();
			GoTab(ENMFEScreen::Player, (P.Pressed & KA) ? 0x402 : 0x407);
		}
	}
	else if (P.Repeat & KL)
	{
		CommitMatchTab();
		if (IsBeltTabOpen())
		{
			BuildBeltTab();
			GoTab(ENMFEScreen::Belt, 0x407);
		}
		else
		{
			BuildRulesTab();
			GoTab(ENMFEScreen::Rules, 0x407);
		}
	}
	else if (P.Repeat & KBack)
	{
		TabToMain();
	}
}

void ANMFrontEndGameMode::StepPlayerTab(const FMenuPad& P)
{
	// A cursor left on a row that just became disabled moves down to the next enabled one.
	const int32 PlayerRows = PlayerRowCount();
	while (PlayerRow < PlayerRows - 1 && !PlayerRowEnabled(PlayerRow))
	{
		++PlayerRow;
	}
	if (!bInputOpen)
	{
		return;
	}
	bPromptAsked = true;
	const int32 Dirs = P.Repeat & (KUp | KDown);
	if (Dirs)
	{
		const int32 Step = (Dirs & KUp) ? -1 : 1;
		for (int32 D = 1; D <= PlayerRows; ++D)
		{
			const int32 T = (PlayerRow + Step * D + PlayerRows * D) % PlayerRows;
			if (PlayerRowEnabled(T))
			{
				if (T != PlayerRow)
				{
					PlayerRow = T;
					Sfx(0x401);
				}
				break;
			}
		}
	}
	if (P.Pressed & KStart)
	{
		WritePlayerRow(PlayerRow);
		GoToSelect(ENMFEScreen::Player);
	}
	else if ((P.Pressed & KA) || (P.Repeat & KR))
	{
		WritePlayerRow(PlayerRow);
		GoTab(ENMFEScreen::Arena, (P.Pressed & KA) ? 0x402 : 0x407);
	}
	else if (P.Repeat & KL)
	{
		WritePlayerRow(PlayerRow);
		if (GetMenuMode() == 1)
		{
			BuildNumberTab();
			GoTab(ENMFEScreen::Number, 0x407);
		}
		else
		{
			BuildMatchTab();
			GoTab(ENMFEScreen::Match, 0x407);
		}
	}
	else if (P.Repeat & KBack)
	{
		TabToMain();
	}
}

void ANMFrontEndGameMode::StepRulesTab(const FMenuPad& P)
{
	if (!bInputOpen)
	{
		return;
	}
	if (bPpvRulesView)
	{
		StepPpvRulesView(P);
		return;
	}
	if (bStoryRules)
	{
		bPromptAsked = true;
		if (P.Pressed & (KA | KStart))
		{
			Sfx(0x402);
			bStoryRules = false;
			BeginToScreen(ENMFEScreen::Matchup);
		}
		return;
	}
	bPromptAsked = true;
	if (bRulesLocked)
	{
		const int32 Dirs = P.Repeat & (KUp | KDown);
		if (Dirs)
		{
			const int32 N = GetRuleCount();
			RuleRow = (RuleRow + ((Dirs & KUp) ? N - 1 : 1)) % N;
			Sfx(0x401);
		}
		if (P.Pressed & KBack)
		{
			Sfx(0x403);
			bRulesLocked = false;
			ArmEnter(ENMFEScreen::Options);
			CutToScreen(ENMFEScreen::Options);
		}
		return;
	}
	if (P.Repeat & (KLeft | KRight))
	{
		const int32 Id = GetRuleId(RuleRow);
		const int32 N = RuleValueCount(Id);
		uint8& V = RuleEdit[RuleByte(Id)];
		V = uint8((V + ((P.Repeat & KRight) ? 1 : N - 1)) % N);
		Sfx(0x405);
		return;
	}
	const int32 Dirs = P.Repeat & (KUp | KDown);
	if (Dirs)
	{
		const int32 N = GetRuleCount();
		RuleRow = (RuleRow + ((Dirs & KUp) ? N - 1 : 1)) % N;
		Sfx(0x401);
	}
	if ((P.Pressed & KStart) && GetMenuMode() == 2)
	{
		GoToSelect(ENMFEScreen::Rules);
	}
	else if (P.Pressed & KStart)
	{
		CommitRulesTab();
		GoToSelect(ENMFEScreen::Rules);
	}
	else if (P.Pressed & KA)
	{
		CommitRulesTab();
		if (IsBeltTabOpen())
		{
			BuildBeltTab();
			GoTab(ENMFEScreen::Belt, 0x402);
		}
		else
		{
			GoToSelect(ENMFEScreen::Rules);
		}
	}
	else if (P.Repeat & KL)
	{
		CommitRulesTab();
		if (GetMenuMode() == 2)
		{
			BuildMatchTab();
			GoTab(ENMFEScreen::Match, 0x407);
		}
		else
		{
			GoTab(ENMFEScreen::Arena, 0x407);
		}
	}
	else if (P.Repeat & KR)
	{
		CommitRulesTab();
		if (IsBeltTabOpen())
		{
			BuildBeltTab();
			GoTab(ENMFEScreen::Belt, 0x407);
		}
		else
		{
			BuildMatchTab();
			GoTab(ENMFEScreen::Match, 0x407);
		}
	}
	else if (P.Repeat & KBack)
	{
		TabToMain();
	}
}

void ANMFrontEndGameMode::StepBeltTab(const FMenuPad& P)
{
	if (!bInputOpen)
	{
		return;
	}
	bPromptAsked = true;
	const int32 Dirs = P.Repeat & (KUp | KDown);
	if (Dirs)
	{
		const int32 Step = (Dirs & KUp) ? -1 : 1;
		const int32 BeltRows = BeltRowCount();
		for (int32 D = 1; D <= BeltRows; ++D)
		{
			const int32 T = (BeltRow + Step * D + BeltRows * D) % BeltRows;
			if (BeltRowEnabled(T))
			{
				if (T != BeltRow)
				{
					BeltRow = T;
					Sfx(0x401);
				}
				break;
			}
		}
	}
	if (P.Pressed & (KA | KStart))
	{
		PickBeltRow(BeltRow);
		GoToSelect(ENMFEScreen::Belt);
	}
	else if (P.Repeat & KL)
	{
		PickBeltRow(BeltRow);
		BuildRulesTab();
		GoTab(ENMFEScreen::Rules, 0x407);
	}
	else if (P.Repeat & KR)
	{
		PickBeltRow(BeltRow);
		BuildMatchTab();
		GoTab(ENMFEScreen::Match, 0x407);
	}
	else if (P.Repeat & KBack)
	{
		TabToMain();
	}
}

bool ANMFrontEndGameMode::StepDialog(const FMenuPad& P)
{
	switch (DialogState)
	{
	case 0:
		return false;
	case 0x46:
		if (++DialogTimer == 1)
		{
			Sfx(0x40C);
		}
		DialogDim = FMath::Min(8 * DialogTimer, 120);
		if (DialogTimer >= 15)
		{
			DialogState = 0x47;
			DialogTimer = 0;
		}
		return true;
	case 0x47:
		bMessageAsked = true;
		DialogDim = 120;
		if (++DialogTimer < 3)
		{
			return true;
		}
		if (P.Repeat & (KUp | KDown))
		{
			DialogChoice ^= 1;
			Sfx(0x406);
		}
		else if (P.Pressed & KA)
		{
			bDialogYes = DialogChoice == 0;
			if (DialogKind != 1 || !bDialogYes)
			{
				Sfx(bDialogYes ? 0x405 : 0x403);
			}
			DialogState = 0x4F;
			DialogTimer = 0;
		}
		else if (P.Pressed & KBack)
		{
			if (DialogChoice == 0)
			{
				DialogChoice = 1;
				Sfx(0x406);
			}
			else
			{
				bDialogYes = false;
				Sfx(0x403);
				DialogState = 0x4F;
				DialogTimer = 0;
			}
		}
		return true;
	default:
		if (++DialogTimer == 1)
		{
			Sfx(0x414);
		}
		DialogDim = FMath::Max(0, 128 - 8 * DialogTimer);
		if (DialogTimer >= 16)
		{
			DialogState = 0;
			DialogTimer = 0;
			DialogDim = 0;
			if (bDialogYes && DialogKind == 1)
			{
				if (UNMGameInstance* GI = UNMGameInstance::Get(this))
				{
					GI->GetSave()->ClearPpv();
					GI->WriteSave();
				}
				UE_LOG(LogNMFETabs, Log, TEXT("NMPPV deleted: the setup state"));
				Sfx(0x413);
				PpvOpen();
			}
			else if (bDialogYes)
			{
				EnterSelectFrom(DialogFrom);
			}
		}
		return true;
	}
}

void UNMFrontEndWidget::PutFitText(UTexture2D* T, float X0, float Y0, float X1, float Y1, const FLinearColor& Color)
{
	if (!T)
	{
		return;
	}
	const float Full = X1 - X0;
	const float W = FMath::Min(Full, Full * float(T->GetSizeX()) / 74.f);
	const float CX = (X0 + X1) * 0.5f;
	Put(T, CX - W * 0.5f, Y0, CX + W * 0.5f, Y1, Color);
}

void UNMFrontEndWidget::PutLabelRow(const ANMFrontEndGameMode* GM, UTexture2D* Label, float U, float V, float HalfW, bool bFocus, bool bEnabled, int32 Alpha)
{
	const float X = ItemX(U), Y = ItemY(V);
	const float A = float(Alpha) / 255.f;
	if (bFocus && bEnabled && Alpha == 255)
	{
		const int32 P = GM->GetGlowPulse();
		const float GW = float(40 + int32(float(P) * 1.5f + 3.f)), GH = float(10 + int32(float(P) * 0.5f + 1.f));
		Put(Tex(TEXT("glow_4583")), X - GW * ItemSX, Y - GH * ItemSY, X + GW * ItemSX, Y + GH * ItemSY, Srgb(0, 255, 0));
		Put(Label, X - (HalfW + 6.f) * ItemSX, Y - 12.f * ItemSY, X + (HalfW + 6.f) * ItemSX, Y + 12.f * ItemSY, Srgb(255, 144, 0));
	}
	else
	{
		Put(Label, X - HalfW * ItemSX, Y - 10.f * ItemSY, X + HalfW * ItemSX, Y + 10.f * ItemSY, bEnabled ? FLinearColor(1.f, 1.f, 1.f, A) : Srgb(128, 128, 128, A * 0.5f));
	}
}

void UNMFrontEndWidget::DrawTabChrome(const ANMFrontEndGameMode* GM)
{
	PutBand(TEXT("band_tabs"));
	if (GM->GetMenuMode() == 8)
	{
		DrawHeader(1, 0x449D);
		return;
	}
	DrawHeader(0, GM->GetMenuMode() == 1 ? 0x4497 : GM->GetMenuMode() == 2 ? 0x4498 : GM->GetMenuMode() == 3 ? 0x4499 : GM->GetMenuMode() == 5 ? 0x449B
		: GM->GetMenuMode() == 4 ? 0x449A : GM->GetMenuMode() == 6 ? 0x44A0 : 0x4496);
	if (GM->GetMenuMode() == 2)
	{
		if (GM->GetPpv().State != 1 || GM->IsPpvRulesView())
		{
			return;
		}
		static const ENMFEScreen PpvTabOrder[3] = { ENMFEScreen::Match, ENMFEScreen::Rules, ENMFEScreen::Belt };
		static const float PpvTabCentre[3] = { 130.f, 245.f, 360.f };
		static const TCHAR* const PpvTabName[3] = { TEXT("match"), TEXT("rules"), TEXT("belt") };
		for (int32 I = 0; I < 3; ++I)
		{
			const bool bCurrent = GM->GetScreen() == PpvTabOrder[I];
			const float A = (I == 2 && !GM->IsBeltTabOpen()) ? float(0x60) / 255.f : 1.f;
			const float X = PpvTabCentre[I];
			Put(Tex(bCurrent ? TEXT("tab_plate_on_w") : TEXT("tab_plate_off_w")), X - 58.f, 42.f, X + 58.f, 54.f, FLinearColor(1.f, 1.f, 1.f, A));
			PutPlain(Tex(FString::Printf(TEXT("txt_tab_ppv_%s%s"), PpvTabName[I], bCurrent ? TEXT("_cur") : TEXT(""))), X, 48.f, 100.f, 10.f, FLinearColor(1.f, 1.f, 1.f, A));
		}
		Put(File(0x45AD), 34.f, 39.f, 56.f, 57.f);
		Put(File(0x45AC), 433.f, 39.f, 455.f, 57.f);
		return;
	}
	if (GM->GetMenuMode() == 1)
	{
		for (int32 I = 0; I < 6; ++I)
		{
			const bool bCurrent = GM->GetScreen() == RumbleTabOrder[I];
			const float A = (I == 5 && !GM->IsBeltTabOpen()) ? float(0x60) / 255.f : 1.f;
			const float X = TabsT().RumbleTabCentre[I];
			Put(Tex(bCurrent ? TEXT("tab_plate_on_n") : TEXT("tab_plate_off_n")), X - 32.f, 42.f, X + 32.f, 54.f, FLinearColor(1.f, 1.f, 1.f, A));
			PutPlain(Tex(FString::Printf(TEXT("txt_tab_%s%s"), RumbleTabName[I], bCurrent ? TEXT("_cur") : TEXT(""))), X, 48.f, 49.f, 10.f, FLinearColor(1.f, 1.f, 1.f, A));
		}
		Put(File(0x45AD), 34.f, 39.f, 56.f, 57.f);
		Put(File(0x45AC), 433.f, 39.f, 455.f, 57.f);
		return;
	}
	const bool bKotr = GM->GetMenuMode() == 3;
	for (int32 I = 0; I < 5; ++I)
	{
		const bool bCurrent = GM->GetScreen() == (bKotr ? KotrTabOrder[I] : TabOrder[I]);
		const float A = (I == 4 && !GM->IsBeltTabOpen()) ? float(0x60) / 255.f : 1.f;
		const float X = TabsT().TabCentre[I];
		Put(Tex(bCurrent ? TEXT("tab_plate_on") : TEXT("tab_plate_off")), X - 38.f, 42.f, X + 38.f, 54.f, FLinearColor(1.f, 1.f, 1.f, A));
		PutPlain(Tex(bKotr ? FString(KotrTabLabel[I]) : FString::Printf(TEXT("txt_tab_%d"), I)), X, 48.f, 60.f, 10.f, bCurrent ? Srgb(255, 220, 0) : FLinearColor(1.f, 1.f, 1.f, A));
	}
	Put(File(0x45AD), 34.f, 39.f, 56.f, 57.f);
	Put(File(0x45AC), 433.f, 39.f, 455.f, 57.f);
}

void UNMFrontEndWidget::DrawMatchRows(const ANMFrontEndGameMode* GM, int32 Alpha, bool bLive)
{
	const int32 Mode = GM->GetMenuMode();
	if (Mode == 2)
	{
		DrawPpvMatchRows(GM, Alpha, bLive);
		return;
	}
	for (int32 I = 0; I < ANMFrontEndGameMode::MatchRowCount(Mode); ++I)
	{
		const FMatchRow& R = MatchRowOf(Mode, I);
		PutLabelRow(GM, File(R.File), 0.f, -35.f + 18.f * I, float(R.HalfW), bLive && I == GM->GetMatchRow(), ANMFrontEndGameMode::MatchRowEnabled(Mode, I), Alpha);
	}
}

void UNMFrontEndWidget::DrawPlayerRows(const ANMFrontEndGameMode* GM, int32 Alpha, bool bLive)
{
	const float A = float(Alpha) / 255.f;
	const float X = ItemX(0.f);
	for (int32 I = 0; I < GM->PlayerRowCount(); ++I)
	{
		const float Y = ItemY(-35.f + 16.f * I);
		const bool bEnabled = GM->PlayerRowEnabled(I);
		const bool bFocus = bLive && I == GM->GetPlayerRow() && bEnabled && Alpha == 255;
		if (bFocus)
		{
			const int32 P = GM->GetGlowPulse();
			const float GW = float(50 + int32(float(P) * 1.5f + 3.f)), GH = float(10 + int32(float(P) * 0.5f + 1.f));
			Put(Tex(TEXT("glow_4583")), X - GW * ItemSX, Y - GH * ItemSY, X + GW * ItemSX, Y + GH * ItemSY, Srgb(0, 255, 0));
		}
		const FLinearColor C = bFocus ? Srgb(255, 144, 0) : bEnabled ? FLinearColor(1.f, 1.f, 1.f, A) : Srgb(128, 128, 128, A * 0.5f);
		const TCHAR* Tiles[7] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };
		const int32 N = GM->PlayerRowTiles(I, Tiles);
		if (N == 1)
		{
			const float HW = bFocus ? 27.f : 23.f, HH = bFocus ? 7.f : 6.f;
			Put(Tex(Tiles[0]), X - HW * ItemSX, Y - HH * ItemSY, X + HW * ItemSX, Y + HH * ItemSY, C);
			continue;
		}
		for (int32 K = 0; K < N; ++K)
		{
			const float P = ANMFrontEndGameMode::PlayerTileCentre(N, K);
			const float Half = bFocus ? 18.f : 16.f, HH = bFocus ? 7.f : 6.f;
			const float U0 = float(FMath::TruncToInt((P - Half) * 0.5625f)), U1 = float(FMath::TruncToInt((P + Half) * 0.5625f));
			Put(Tex(Tiles[K]), X + U0 * ItemSX, Y - HH * ItemSY, X + U1 * ItemSX, Y + HH * ItemSY, C);
		}
	}
}

void UNMFrontEndWidget::DrawRulesRows(const ANMFrontEndGameMode* GM, int32 Alpha, bool bLive)
{
	static const TCHAR* const Time[6] = { TEXT("txt_rv_5min"), TEXT("txt_rv_10min"), TEXT("txt_rv_15min"), TEXT("txt_rv_30min"), TEXT("txt_rv_60min"), TEXT("txt_rv_nolimit") };
	static const TCHAR* const Count[4] = { TEXT("txt_rv_10counts"), TEXT("txt_rv_20counts"), TEXT("txt_rv_hardcore"), TEXT("txt_rv_nocount") };
	static const TCHAR* const Blood3[3] = { TEXT("txt_rv_yes"), TEXT("txt_rv_firstblood"), TEXT("txt_rv_no") };
	static const TCHAR* const YesNo[2] = { TEXT("txt_rv_yes"), TEXT("txt_rv_no") };
	static const TCHAR* const RumbleOut[3] = { TEXT("txt_rv_lose"), TEXT("txt_rv_hardcore"), TEXT("txt_rv_no") };
	static const TCHAR* const Capacity[6] = { TEXT("txt_rv_cap4"), TEXT("txt_rv_cap5"), TEXT("txt_rv_cap6"), TEXT("txt_rv_cap7"), TEXT("txt_rv_cap8"), TEXT("txt_rv_cap9") };
	static const TCHAR* const TagHelp[6] = { TEXT("txt_rv_5sec"), TEXT("txt_rv_10sec"), TEXT("txt_rv_20sec"), TEXT("txt_rv_30sec"), TEXT("txt_rv_60sec"), TEXT("txt_rv_notag") };
	UTexture2D* Plate = File(0x4582);
	const float A = float(Alpha) / 255.f;
	const float X = ItemX(-97.f);
	for (int32 I = 0; I < GM->GetRuleCount(); ++I)
	{
		const float Y = ItemY(-35.f + 14.f * I);
		const int32 Id = GM->GetRuleId(I);
		const bool bFocus = bLive && I == GM->GetRuleRow() && Alpha == 255 && !GM->IsPpvRulesView() && !GM->IsStoryRules();
		if (bFocus)
		{
			const int32 P = GM->GetGlowPulse();
			const float GW = float(29 + int32(float(P) * 1.5f + 3.f)), GH = float(6 + int32(float(P) * 0.5f + 1.f));
			Put(Tex(TEXT("glow_4583")), X - GW * ItemSX, Y - GH * ItemSY, X + GW * ItemSX, Y + GH * ItemSY, Srgb(0, 255, 0));
		}
		PutFitText(Tex(FString::Printf(TEXT("txt_rule_%02X"), Id == 0x12 ? 0x11 : Id == 0x09 ? 0x08 : Id)), X - 29.f * ItemSX, Y - 6.f * ItemSY, X + 29.f * ItemSX, Y + 6.f * ItemSY,
			bFocus ? Srgb(255, 144, 0) : FLinearColor(1.f, 1.f, 1.f, A));
		const int32 N = ANMFrontEndGameMode::RuleValueCount(Id);
		const TCHAR* const* Names = Id == 0x08 || Id == 0x09 ? Time : Id == 0x0A ? Count : Id == 0x0B ? RumbleOut : Id == 0x11 ? Blood3 : Id == 0x16 ? Capacity : Id == 0x14 ? TagHelp : YesNo;
		const int32 Value = GM->GetRuleValue(I);
		for (int32 J = 0; J < N; ++J)
		{
			const bool bSix = N >= 5;
			const float Step = bSix ? 33.f : 40.f;
			const float P0 = 31.f + Step * J, P1 = (bSix ? 61.f : 69.f) + Step * J;
			const float T0 = (bSix ? 29.f : 30.f) + Step * J, T1 = (bSix ? 63.f : 70.f) + Step * J;
			const FLinearColor C = J == Value ? FLinearColor(1.f, 1.f, 1.f, A) : Srgb(128, 128, 128, A);
			Put(Plate, X + P0 * ItemSX, Y - 6.f * ItemSY, X + P1 * ItemSX, Y + 6.f * ItemSY, C);
			PutFitText(Tex(Names[J]), X + T0 * ItemSX, Y - 7.f * ItemSY, X + T1 * ItemSX, Y + 7.f * ItemSY, C);
		}
	}
}

void UNMFrontEndWidget::DrawBeltRows(const ANMFrontEndGameMode* GM, int32 Alpha, bool bLive)
{
	for (int32 I = 0; I < GM->BeltRowCount(); ++I)
	{
		PutLabelRow(GM, File(GM->BeltRowFile(I)), -60.f, -30.f + 17.f * I, float(GM->BeltRowHalfWidth(I)), bLive && I == GM->GetBeltRow(), GM->BeltRowEnabled(I), Alpha);
	}
	const int32 Title = GM->BeltOfRow(GM->GetBeltRow());
	if (Title < 0)
	{
		return;
	}
	const float A = float(Alpha) / 255.f;
	const FLinearColor White(1.f, 1.f, 1.f, A);
	int32 Costume = 0;
	const int32 Champion = GM->ChampionId(Title, &Costume);
	int32 PartnerId = 0, PartnerCostume = 0;
	if (Title == 1)
	{
		if (UNMGameInstance* GI = UNMGameInstance::Get(GM))
		{
			const FNMChampion& C = GI->Champion(1);
			PartnerId = C.PartnerRow.IsEmpty() ? 0 : ANMFrontEndGameMode::IdOfRow(C.PartnerRow);
			PartnerCostume = C.PartnerCostume & 3;
		}
	}
	const float PX = ItemX(60.f), PY = ItemY(-12.f);
	const auto Portrait = [&](int32 Id, int32 Cos, float U0, float V0, float U1, float V1)
	{
		Put(File(0x459A), PX + (U0 - 6.f) * ItemSX, PY + (V0 - 6.f) * ItemSY, PX + (U1 + 6.f) * ItemSX, PY + (V1 + 6.f) * ItemSY, FLinearColor(1.f, 1.f, 1.f, A * 0.5f));
		Put(ANMFrontEndGameMode::Portrait(Id, Cos), PX + U0 * ItemSX, PY + V0 * ItemSY, PX + U1 * ItemSX, PY + V1 * ItemSY, White);
	};
	if (Champion != 0 && Title == 1)
	{
		Portrait(Champion, Costume, -55.f, -25.f, -5.f, 25.f);
		if (PartnerId != 0)
		{
			Portrait(PartnerId, PartnerCostume, 5.f, -15.f, 55.f, 35.f);
		}
	}
	else if (Champion != 0)
	{
		Portrait(Champion, Costume, -28.f, -28.f, 28.f, 28.f);
	}
	const float BX = ItemX(60.f), BY = ItemY(35.f);
	Put(Tex(TEXT("belt_plate_l")), BX - 60.f * ItemSX, BY - 15.f * ItemSY, BX - 55.f * ItemSX, BY + 15.f * ItemSY, White);
	Put(Tex(TEXT("belt_plate_m")), BX - 55.f * ItemSX, BY - 15.f * ItemSY, BX + 55.f * ItemSX, BY + 15.f * ItemSY, White);
	Put(Tex(TEXT("belt_plate_r")), BX + 55.f * ItemSX, BY - 15.f * ItemSY, BX + 60.f * ItemSX, BY + 15.f * ItemSY, White);
	Put(File(Title == 0 && Champion == 2 ? 0x4627 : TabsT().BeltPicture[Title]), BX - 50.f * ItemSX, BY - 12.f * ItemSY, BX + 50.f * ItemSX, BY + 12.f * ItemSY, White);
	Put(File(0x4629), BX - 50.f * ItemSX, BY - 20.f * ItemSY, BX, BY - 10.f * ItemSY, White);
	// A vacant title (NM never lists one) says so in the same place.
	const float NX = ItemX(60.f), NY = ItemY(65.f);
	UTexture2D* Name = Champion != 0 ? Tex(FString::Printf(TEXT("txt_short_%d_%d"), Champion, Costume)) : Tex(TEXT("txt_vacant"));
	if (Champion != 0 && Title == 1)
	{
		PutPlain(Name, NX - 10.f * ItemSX, NY - 8.f * ItemSY, 100.f * ItemSX, 16.f * ItemSY, White);
		if (PartnerId != 0)
		{
			PutPlain(Tex(FString::Printf(TEXT("txt_short_%d_%d"), PartnerId, PartnerCostume)), NX + 10.f * ItemSX, NY + 12.f * ItemSY, 100.f * ItemSX, 16.f * ItemSY, White);
		}
		return;
	}
	PutPlain(Name, NX, NY, 100.f * ItemSX, 16.f * ItemSY, White);
}

void UNMFrontEndWidget::DrawTabRows(const ANMFrontEndGameMode* GM, ENMFEScreen Of, int32 Alpha, bool bLive)
{
	if (Alpha <= 0)
	{
		return;
	}
	AlphaScale = 1.f;
	switch (Of)
	{
	case ENMFEScreen::Match: DrawMatchRows(GM, Alpha, bLive); break;
	case ENMFEScreen::Player: DrawPlayerRows(GM, Alpha, bLive); break;
	case ENMFEScreen::Rules: DrawRulesRows(GM, Alpha, bLive); break;
	case ENMFEScreen::Belt: DrawBeltRows(GM, Alpha, bLive); break;
	case ENMFEScreen::Number: DrawNumberRows(GM, Alpha); break;
	case ENMFEScreen::Arena:
		AlphaScale = float(Alpha) / 255.f;
		DrawArenaRows(GM);
		AlphaScale = 1.f;
		break;
	default: DrawMainRows(GM, Alpha, false); break;
	}
}

void UNMFrontEndWidget::DrawDialog(const ANMFrontEndGameMode* GM)
{
	if (GM->GetDialogState() == 0 && GM->GetMessageAlpha() <= 0)
	{
		return;
	}
	if (const int32 D = GM->GetDialogDim())
	{
		PutFlat(0.f, 0.f, 480.f, 240.f, FLinearColor(0.f, 0.f, 0.f, float(D) / 255.f), true);
	}
	const int32 A = GM->GetMessageAlpha();
	if (A <= 0)
	{
		return;
	}
	PutOverlayText(GM->GetDialogKind() == 1 ? TEXT("txt_ppv_del_1") : TEXT("txt_draw_1"), 240.f, 100.f - 8.5f, A, false);
	PutOverlayText(GM->GetDialogKind() == 1 ? TEXT("txt_ppv_del_2") : TEXT("txt_draw_2"), 240.f, 120.f - 8.5f, A, false);
	static const TCHAR* const Answers[2] = { TEXT("txt_rv_yes"), TEXT("txt_rv_no") };
	for (int32 I = 0; I < 2; ++I)
	{
		if (UTexture2D* T = Tex(Answers[I]))
		{
			PutOverlayText(Answers[I], 224.f + float(T->GetSizeX()), 140.f + 14.f * I, A, true);
		}
	}
	PutOverlayText(TEXT("txt_cursor"), 224.f, 140.f + 14.f * GM->GetDialogChoice(), A, true);
}

void UNMFrontEndWidget::DrawTab(const ANMFrontEndGameMode* GM)
{
	const ENMFEScreen Now = GM->GetScreen();
	static const ENMFEScreen Lists[7] = { ENMFEScreen::Main, ENMFEScreen::Match, ENMFEScreen::Player, ENMFEScreen::Arena, ENMFEScreen::Rules, ENMFEScreen::Belt,
		ENMFEScreen::Number };
	if (GM->IsArenaVpw() || GM->IsArenaRevenge() || GM->IsArenaWm2k())
	{
		// VPW2's, Revenge's and WrestleMania 2000's arena selects are screens of their own look: no bands, header or strip
		AlphaScale = float(GM->GetRowsAlpha(ENMFEScreen::Arena)) / 255.f;
		if (GM->IsArenaRevenge())
		{
			DrawArenaRevenge(GM);
		}
		else if (GM->IsArenaWm2k())
		{
			DrawArenaWm2k(GM);
		}
		else
		{
			DrawArenaVpw(GM);
		}
		AlphaScale = 1.f;
	}
	else
	{
		DrawTabChrome(GM);
	}
	// the lists still fading out where they stood, then this tab's at its alpha: they overlap for about five updates
	for (const ENMFEScreen S : Lists)
	{
		if (S != Now && !(S == ENMFEScreen::Arena && GM->GetArenaCategory() != 0))
		{
			DrawTabRows(GM, S, GM->GetRowsAlpha(S), false);
		}
	}
	if (!GM->IsArenaVpw() && !GM->IsArenaRevenge() && !GM->IsArenaWm2k())
	{
		DrawTabRows(GM, Now, GM->GetRowsAlpha(Now), true);
	}
	PutOverlayText((GM->AreRulesLocked() || GM->IsPpvRulesView() || GM->IsStoryRules()) && Now == ENMFEScreen::Rules ? TEXT("txt_kr_rules_locked") : TEXT("txt_decision"), 440.f, 208.f, GM->GetPromptAlpha(), true);
	DrawDialog(GM);
}

