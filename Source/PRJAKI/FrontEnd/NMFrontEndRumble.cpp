// The Royal Rumble's own menu screens (Docs/NM_RoyalRumbleMenus.md).

#include "FrontEnd/NMFrontEnd.h"
#include "FrontEnd/NMMenuScreensData.h"
#include "Core/NMTableAsset.h"
#include "FrontEnd/NMMatchupLayout.h"

#include "Core/NMGameInstance.h"
#include "Match/NMMatchRules.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMFERumble, Log, All);

namespace
{
	constexpr int32 KUp = 0x800, KDown = 0x400, KLeft = 0x200, KRight = 0x100;
	constexpr int32 KA = int32(ENMButton::A), KStart = int32(ENMButton::Start), KL = int32(ENMButton::L), KR = int32(ENMButton::R);
	constexpr int32 KBack = int32(ENMButton::CDown) | int32(ENMButton::B);

	// NM's item space in the 4:3 framebuffer
	constexpr float ItemSX = 1.5949f, ItemSY = 1.0633f;
	inline float ItemX(float U) { return 240.f + ItemSX * (U + 1.f); }
	inline float ItemY(float V) { return 120.f + ItemSY * (V - 15.8f); }

	inline FLinearColor Srgb(uint8 R, uint8 G, uint8 B, float A = 1.f)
	{
		FLinearColor L(FColor(R, G, B));
		L.A = A;
		return L;
	}

	// D_80147F60
	const TCHAR* const PadTag[4] = { TEXT("txt_p1"), TEXT("txt_p2"), TEXT("txt_p3"), TEXT("txt_p4") };

	const float TeamItemX = -66.f;
	struct FRumbleTTables
	{
		int32 TeamTile[4] = {};
		float TeamItemY[4] = {};
		int32 BackRect[4][4] = {}, PortraitRect[4][4] = {}, LabelRect[4][4] = {}, WaitRect[4][4] = {};
	};
	const FRumbleTTables& RumbleT()
	{
		static TNMTableCache<FRumbleTTables> Cache;
		return Cache.Get([](FRumbleTTables& T)
		{
			const UNMMenuScreensData& D = UNMMenuScreensData::Get();
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Files = [](const TArray<TSoftObjectPtr<UTexture2D>>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = UNMMenuScreensData::FileOf(L[I]); } };
			const auto Rect = [](const FNMMenuRect& R, int32* Out) { Out[0] = R.Left; Out[1] = R.Top; Out[2] = R.Right; Out[3] = R.Bottom; };
			(void)Ints; (void)Floats; (void)Files; (void)Rect;
			Files(D.TeamTiles, T.TeamTile, 4);
			Floats(D.TeamRowHeights, T.TeamItemY, 4);
			if (D.Panels.IsValidIndex(6))
			{
				const FNMMatchupPanel& Pa = D.Panels[6];
				for (int32 I = 0; I < 4; ++I)
				{
					if (Pa.Backs.IsValidIndex(I)) { Rect(Pa.Backs[I], T.BackRect[I]); }
					if (Pa.Portraits.IsValidIndex(I)) { Rect(Pa.Portraits[I], T.PortraitRect[I]); }
					if (Pa.Labels.IsValidIndex(I)) { Rect(Pa.Labels[I], T.LabelRect[I]); }
					if (Pa.WaitLabels.IsValidIndex(I)) { Rect(Pa.WaitLabels[I], T.WaitRect[I]); }
				}
			}
		});
	}
	const float TeamRestY = 73.f, TeamButtonY = 105.f;
}

int32 ANMFrontEndGameMode::TeamOfSlot(int32 Slot) const
{
	if (IsTagKind() && KindMode() != 1 && GetMenuMode() != 3)
	{
		return Slot >= 0 && Slot < 4 ? Slot / 2 : -1;
	}
	if (KindMode() == 1 && TeamSize[0] != 0)
	{
		// func_8010BDF0
		int32 End = 0;
		for (int32 T = 0; T < 4; ++T)
		{
			End += TeamSize[T];
			if (Slot < End)
			{
				return T;
			}
		}
		return 3;
	}
	return Slot >= 0 && Slot < 4 ? Slot : -1;
}

int32 ANMFrontEndGameMode::RingCapacity() const
{
	if (KindMode() != 1 || GetMenuMode() == 2 || GetRumbleOrder() == 2)
	{
		return 4;
	}
	// the port's byte 12 (byte 10 is NM's Tag Help Time)
	uint8 B = RuleRecord[12];
	if (!bRulesLoaded)
	{
		uint8 Saved[FNMMatchRules::RecordBytes] = {};
		if (UNMGameInstance* GI = UNMGameInstance::Get(this))
		{
			GI->GetRuleSet(RuleSetSlot(), Saved);
		}
		B = Saved[12];
	}
	return 4 + FMath::Clamp<int32>(B, 0, NM::MaxBodies - 4);
}

int32 ANMFrontEndGameMode::StarterCount() const
{
	return IsTeamBattle() ? 4 : FMath::Clamp(FMath::Min(RingCapacity(), RumbleCount), 4, NM::MaxBodies);
}

int32 ANMFrontEndGameMode::ResultSlots() const
{
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	return GI ? FMath::Clamp(GI->Setup.RumbleSlots, 4, NM::MaxBodies) : 4;
}

int32 ANMFrontEndGameMode::StarterSlot(int32 M) const
{
	// func_80134760
	M = FMath::Clamp(M, 0, NM::MaxBodies - 1);
	if (KindMode() == 1 && TeamSize[0] != 0)
	{
		int32 First = 0;
		for (int32 T = 0; T < M; ++T)
		{
			First += TeamSize[T];
		}
		return FMath::Min(First, MaxSlots - 1);
	}
	return M;
}

void ANMFrontEndGameMode::SetRumbleSlots()
{
	// func_8012E670(1)
	const int32 Order = GetRumbleOrder();
	RumbleSlots = Order == 0 ? FMath::Min(RingCapacity(), RumbleCount) : RumbleCount;
	const int32 Each = Order == 2 && RumbleCount > 4 ? RumbleCount / 4 : 0;
	TeamSize[0] = TeamSize[1] = TeamSize[2] = TeamSize[3] = Each;
}

bool ANMFrontEndGameMode::AllTypesTaken() const
{
	// Once every Type of everyone pickable is in a slot the Type rule no longer refuses, so a short roster can always fill Select
	for (int32 P = 0; P < PageCount(); ++P)
	{
		for (int32 I = 0; I < PageSize(P); ++I)
		{
			const int32 Id = PageWrestler(P, I);
			if (Id == 0 || Id == SeatedChampion || RowOf(Id).IsEmpty())
			{
				continue;
			}
			for (int32 C = 0; C < 4; ++C)
			{
				bool bTaken = false;
				for (int32 S = 0; S < CurSlot && S < MaxSlots && !bTaken; ++S)
				{
					bTaken = SlotId[S] == Id && SlotCostume[S] == C;
				}
				if (!bTaken)
				{
					return false;
				}
			}
		}
	}
	return CurSlot > 0;
}

void ANMFrontEndGameMode::BuildNumberTab()
{
	int32 N = SessCount;
	if (N < 4)
	{
		UNMGameInstance* GI = UNMGameInstance::Get(this);
		N = GI ? GI->Remembered(RememberedIndex()).Count : -1;
	}
	if (N < 4)
	{
		N = RumbleCount;
	}
	NumAsked = NumShown = NumTurnTo = FMath::Clamp(N / 4, 1, 10);
	NumTurnPos = NumTurnVel = 0;
}

void ANMFrontEndGameMode::StoreNumber()
{
	// func_8012E9F0
	RumbleCount = SessCount = FMath::Clamp(NumTurnTo * 4, 4, MaxSlots);
	SetRumbleSlots();
	UE_LOG(LogNMFERumble, Log, TEXT("NMFE number: %d entrants"), RumbleCount);
}

void ANMFrontEndGameMode::StepNumberTurn()
{
	// func_801079B4
	if (NumTurnVel == 0)
	{
		return;
	}
	NumTurnPos += NumTurnVel;
	NumTurnVel += 3;
	if (NumTurnPos >= 128)
	{
		NumShown = NumTurnTo;
		NumTurnPos = NumTurnVel = 0;
	}
}

void ANMFrontEndGameMode::StepNumberTab(const FMenuPad& P)
{
	if (!bInputOpen)
	{
		return;
	}
	if (GetMenuMode() == 2)
	{
		// Pay Per View's NUMBER
		if (NumTurnVel == 0 && (P.Repeat & (KUp | KDown)))
		{
			NumAsked = (P.Repeat & KUp) ? (NumAsked >= 14 ? 0 : NumAsked + 1) : (NumAsked <= 0 ? 14 : NumAsked - 1);
			NumTurnTo = NumAsked;
			NumTurnVel = 1;
			NumTurnPos = 0;
			Sfx(0x404);
			return;
		}
		if (P.Pressed & KA)
		{
			PpvStoreNumber();
		}
		else if (P.Repeat & KBack)
		{
			TabToMain();
		}
		return;
	}
	bPromptAsked = true;
	if (GetMenuMode() == 3)
	{
		// King of the Ring's NUMBER
		if (NumTurnVel == 0 && (P.Repeat & (KUp | KDown)))
		{
			NumAsked = (P.Repeat & KUp) ? (NumAsked >= 15 ? 2 : NumAsked + 1) : (NumAsked <= 2 ? 15 : NumAsked - 1);
			NumTurnTo = NumAsked;
			NumTurnVel = 1;
			NumTurnPos = 0;
			Sfx(0x404);
			return;
		}
		if (P.Pressed & KStart)
		{
			StoreKotrNumber();
			GoToSelect(ENMFEScreen::Number);
		}
		else if ((P.Pressed & KA) || (P.Repeat & KR))
		{
			StoreKotrNumber();
			GoTab(ENMFEScreen::Arena, (P.Pressed & KA) ? 0x402 : 0x407);
		}
		else if (P.Repeat & KL)
		{
			StoreKotrNumber();
			BuildMatchTab();
			GoTab(ENMFEScreen::Match, 0x407);
		}
		else if (P.Repeat & KBack)
		{
			TabToMain();
		}
		return;
	}
	if (NumTurnVel == 0 && (P.Repeat & (KUp | KDown)))
	{
		NumAsked = (P.Repeat & KUp) ? (NumAsked >= 10 ? 1 : NumAsked + 1) : (NumAsked <= 1 ? 10 : NumAsked - 1);
		NumTurnTo = NumAsked;
		NumTurnVel = 1;
		NumTurnPos = 0;
		Sfx(0x404);
		return;
	}
	if (P.Pressed & KStart)
	{
		StoreNumber();
		GoToSelect(ENMFEScreen::Number);
	}
	else if ((P.Pressed & KA) || (P.Repeat & KR))
	{
		StoreNumber();
		BuildPlayerTab();
		GoTab(ENMFEScreen::Player, (P.Pressed & KA) ? 0x402 : 0x407);
	}
	else if (P.Repeat & KL)
	{
		StoreNumber();
		BuildMatchTab();
		GoTab(ENMFEScreen::Match, 0x407);
	}
	else if (P.Repeat & KBack)
	{
		TabToMain();
	}
}

void ANMFrontEndGameMode::EnterTeams(bool bView)
{
	// func_8012E2F4
	bTeamView = bView;
	if (!bView)
	{
		int32 Sum = 0;
		for (int32 T = 0; T < 4; ++T)
		{
			TeamEdit[T] = FMath::Max(1, TeamSize[T]);
			Sum += TeamEdit[T];
		}
		TeamRest = FMath::Max(0, RumbleCount - Sum);
		TeamCursor = 0;
	}
	else
	{
		TeamCursor = 5;
	}
	UE_LOG(LogNMFERumble, Log, TEXT("NMFE teams %s: %d %d %d %d rest %d"), bView ? TEXT("view") : TEXT("edit"), TeamSize[0], TeamSize[1], TeamSize[2], TeamSize[3], TeamRest);
}

void ANMFrontEndGameMode::StepTeams(const FMenuPad& P)
{
	if (bTeamView)
	{
		if (P.Pressed & (KA | KStart))
		{
			Sfx(0x402);
			BeginToScreen(ENMFEScreen::Matchup);
		}
		else if (P.Pressed & KBack)
		{
			Sfx(0x403);
			bBackOnEnter = true;
			BeginToScreen(ENMFEScreen::Select);
		}
		return;
	}
	// func_8012E4D0. Controller 1's own team also changes while the cursor is on row 0 and that team is not team 1, as NM reads it
	const auto Change = [this](int32 Team, int32 Dirs)
	{
		if (Team < 0 || Team > 3)
		{
			return;
		}
		if ((Dirs & KLeft) && TeamEdit[Team] > 1)
		{
			--TeamEdit[Team];
			++TeamRest;
			Sfx(0x404);
		}
		else if ((Dirs & KRight) && TeamRest > 0)
		{
			++TeamEdit[Team];
			--TeamRest;
			Sfx(0x404);
		}
	};
	const int32 Side1 = P.Repeat & (KLeft | KRight);
	if (Side1 && TeamCursor >= 0 && TeamCursor <= 3)
	{
		Change(TeamCursor, Side1);
	}
	for (int32 C = 1; C <= 4; ++C)
	{
		const int32 Side = Pads[C - 1].Repeat & (KLeft | KRight);
		if (!Side)
		{
			continue;
		}
		for (int32 T = 0; T < 4; ++T)
		{
			if (Controller[T] == C && (C != 1 || (TeamCursor == 0 && T != 0)))
			{
				Change(T, Side);
			}
		}
	}
	const int32 Dirs = P.Repeat & (KUp | KDown);
	if (Dirs)
	{
		static const int32 Stops[5] = { 0, 1, 2, 3, 5 };
		int32 At = TeamCursor == 5 ? 4 : FMath::Clamp(TeamCursor, 0, 3);
		for (int32 D = 0; D < 5; ++D)
		{
			At = (At + ((Dirs & KUp) ? 4 : 1)) % 5;
			if (Stops[At] != 5 || TeamRest == 0)
			{
				break;
			}
		}
		if (Stops[At] != TeamCursor)
		{
			TeamCursor = Stops[At];
			Sfx(0x401);
		}
	}
	if (TeamCursor == 5 && TeamRest != 0)
	{
		TeamCursor = 3;
	}
	if ((P.Pressed & KStart) && TeamRest == 0 && TeamCursor != 5)
	{
		TeamCursor = 5;
		Sfx(0x402);
	}
	else if ((P.Pressed & (KA | KStart)) && TeamCursor == 5 && TeamRest == 0)
	{
		// func_8012E670(-1)
		for (int32 T = 0; T < 4; ++T)
		{
			TeamSize[T] = TeamEdit[T];
		}
		Sfx(0x402);
		UE_LOG(LogNMFERumble, Log, TEXT("NMFE teams decided: %d %d %d %d"), TeamSize[0], TeamSize[1], TeamSize[2], TeamSize[3]);
		SelectFrom = ENMFEScreen::Teams;
		bClearOnEnter = true;
		BeginToScreen(ENMFEScreen::Select);
	}
	else if (P.Pressed & KBack)
	{
		Sfx(0x403);
		ArmEnter(TeamsFrom);
		CutToScreen(TeamsFrom);
	}
}

void ANMFrontEndGameMode::BuildEntrants()
{
	// func_8013486C
	EntrantIds.Reset();
	EntrantTypes.Reset();
	const int32 Picked = FMath::Min(RumbleSlots, RumbleCount);
	for (int32 I = 0; I < Picked; ++I)
	{
		EntrantIds.Add(SlotId[I]);
		EntrantTypes.Add(SlotCostume[I]);
	}
	int32 DrawPage = 0, EmptyPages = 0, RoundStart = 0;
	bool bFirstRound = true;
	while (EntrantIds.Num() < RumbleCount && EmptyPages < 2 * PageCount())
	{
		TArray<int32> Cand;
		for (int32 I = 0; I < PageSize(DrawPage); ++I)
		{
			const int32 W = PageWrestler(DrawPage, I);
			if (W == 0 || RowOf(W).IsEmpty())
			{
				continue;
			}
			bool bStarter = false;
			for (int32 K = 0; K < Picked && bFirstRound; ++K)
			{
				bStarter = bStarter || EntrantIds[K] == W;
			}
			if (!bStarter)
			{
				Cand.Add(W);
			}
		}
		for (int32 I = 0; I < Cand.Num(); ++I)
		{
			Cand.Swap(FMath::RandRange(0, Cand.Num() - 1), FMath::RandRange(0, Cand.Num() - 1));
		}
		bool bDrawn = false;
		for (const int32 W : Cand)
		{
			bool bIn = false;
			for (int32 K = RoundStart; K < EntrantIds.Num() && !bIn; ++K)
			{
				bIn = EntrantIds[K] == W;
			}
			if (!bIn)
			{
				EntrantIds.Add(W);
				EntrantTypes.Add(FMath::RandRange(0, 1));
				bDrawn = true;
				break;
			}
		}
		EmptyPages = bDrawn ? 0 : EmptyPages + 1;
		if (EmptyPages >= PageCount())
		{
			// everyone the roster has is in the list (NM's roster can't run out; the port's can): the draw starts over
			RoundStart = EntrantIds.Num();
			bFirstRound = false;
		}
		DrawPage = (DrawPage + 1) % PageCount();
	}
	FString List;
	for (int32 I = 0; I < EntrantIds.Num(); ++I)
	{
		List += FString::Printf(TEXT("%s%s/%d"), I ? TEXT(", ") : TEXT(""), *RowOf(EntrantIds[I]), EntrantTypes[I] + 1);
	}
	UE_LOG(LogNMFERumble, Log, TEXT("NMFE entrants (%d picked of %d): %s"), Picked, EntrantIds.Num(), *List);
}

void ANMFrontEndGameMode::AfterLastPick()
{
	// func_8010C928 case 1
	BuildEntrants();
	if (IsTeamBattle())
	{
		EnterTeams(true);
		BeginToScreen(ENMFEScreen::Teams);
	}
	else
	{
		BeginToScreen(ENMFEScreen::Matchup);
	}
}

void ANMFrontEndGameMode::RestoreRumble(const FNMMatchSetup& S)
{
	MenuMatchFlags = 0x4000;
	SessMatch = FMath::Clamp(S.RumbleOrder, 0, 2);
	RumbleCount = SessCount = FMath::Clamp(S.EntrantCount, 4, MaxSlots);
	EntrantIds.Reset();
	EntrantTypes.Reset();
	for (int32 I = 0; I < S.EntrantRows.Num() && I < MaxSlots; ++I)
	{
		EntrantIds.Add(IdOfRow(S.EntrantRows[I]));
		EntrantTypes.Add(S.EntrantCostumes.IsValidIndex(I) ? S.EntrantCostumes[I] & 3 : 0);
	}
	FMemory::Memzero(Controller);
	FMemory::Memzero(SlotId);
	for (int32 M = 0; M < 4; ++M)
	{
		TeamSize[M] = S.TeamSize[M];
		Controller[M] = S.Controller[M];
	}
	RumbleSlots = SessMatch == 0 ? FMath::Min(4 + FMath::Clamp<int32>(S.bRules ? S.Rules[12] : 0, 0, NM::MaxBodies - 4), RumbleCount) : RumbleCount;
	for (int32 I = 0; I < RumbleSlots && I < EntrantIds.Num(); ++I)
	{
		SlotId[I] = EntrantIds[I];
		SlotCostume[I] = EntrantTypes[I];
	}
	CurSlot = RumbleSlots;
	bPlayerWritten = true;
	Belt = PostBelt = S.Belt;
	PostWinner = S.Winner;
	bPostTitleKept = S.bTitleKept;
	SeatedChampion = Belt >= 0 && ChampionId(Belt) == SlotId[0] ? SlotId[0] : 0;
	if (S.bRules)
	{
		FMemory::Memcpy(RuleRecord, S.Rules, sizeof(RuleRecord));
		FMemory::Memcpy(RuleEdit, RuleRecord, sizeof(RuleEdit));
		bRulesLoaded = true;
	}
	bRematch = true;
	SelectFrom = ENMFEScreen::Match;
}

void ANMFrontEndGameMode::EnterResult()
{
	// func_80140104
	ResultRows = 0;
	ResultCursor = 0;
	ResultWinner = -1;
	if (const UNMGameInstance* GI = UNMGameInstance::Get(this))
	{
		for (int32 M = 0; M < 4; ++M)
		{
			if (GI->Setup.Decision >> M & 1)
			{
				ResultWinner = M;
				break;
			}
		}
		if (GI->Setup.RumbleSlots > 4)
		{
			// positions past the fourth don't fit NM's four winner bits
			ResultWinner = GI->Setup.Winner;
		}
		UE_LOG(LogNMFERumble, Log, TEXT("NMFE result table: decision %X, winner position %d"), GI->Setup.Decision, ResultWinner);
	}
}

void ANMFrontEndGameMode::StepResult(const FMenuPad& P)
{
	if (ResultRows < ResultRowCount())
	{
		// func_801404D8
		ResultRows = (P.Pressed & KA) ? ResultRowCount() : ResultRows + 1;
		return;
	}
	if (GetMenuMode() == 2)
	{
		if (P.Pressed & (KA | KStart))
		{
			Sfx(0x403);
			PpvPostQuit();
		}
		return;
	}
	if (P.Repeat & (KLeft | KRight))
	{
		ResultCursor ^= 1;
		Sfx(0x401);
	}
	if (P.Pressed & (KA | KStart))
	{
		if (ResultCursor == 0)
		{
			Sfx(0x403);
			WriteRumbleChampion();
			bClearOnEnter = true;
			BeginToScreen(ENMFEScreen::Main);
		}
		else
		{
			// Rematch: nothing is saved and the tables are not rebuilt
			Sfx(0x402);
			bRematch = true;
			BeginToScreen(ENMFEScreen::Matchup);
		}
	}
}

void ANMFrontEndGameMode::WriteRumbleChampion()
{
	// func_8010A19C
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (GI && PostBelt >= 0 && PostBelt < UNMSaveGame::NumTitles && ResultWinner >= 0 && ResultWinner < NM::MaxBodies)
	{
		const FNMRumbleSlotResult& R = GI->Setup.RumbleResult[ResultWinner];
		if (!R.Row.IsEmpty())
		{
			FNMChampion& C = GI->Champion(PostBelt);
			C.Row = R.Row;
			C.Costume = R.Costume & 3;
			C.PartnerRow.Reset();
			C.PartnerCostume = 0;
			GI->WriteSave();
			UE_LOG(LogNMFERumble, Log, TEXT("NMFE title %d: the champion is %s type %d"), PostBelt, *C.Row, C.Costume + 1);
		}
	}
	PostBelt = -1;
	Belt = -1;
}

void ANMFrontEndGameMode::ProbeResult()
{
	// -NMFEStart=result: the result table with made-up numbers
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (!GI)
	{
		return;
	}
	FNMMatchSetup& S = GI->Setup;
	S = FNMMatchSetup();
	S.MatchFlags = 0x4000;
	S.EntrantCount = 12;
	S.RumbleSlots = 4;   // -NMFECap=<4..9>: the Ring Capacity
	FParse::Value(FCommandLine::Get(), TEXT("NMFECap="), S.RumbleSlots);
	S.RumbleSlots = FMath::Clamp(S.RumbleSlots, 4, NM::MaxBodies);
	TArray<int32> Ids;
	for (int32 P = 0; P < PageCount(); ++P)
	{
		for (int32 I = 0; I < PageSize(P); ++I)
		{
			if (!RowOf(PageWrestler(P, I)).IsEmpty())
			{
				Ids.Add(PageWrestler(P, I));
			}
		}
	}
	for (int32 I = 0; I < 12 && Ids.Num() > 0; ++I)
	{
		S.EntrantRows.Add(RowOf(Ids[I % Ids.Num()]));
		S.EntrantCostumes.Add(I / Ids.Num());
	}
	for (int32 M = 0; M < S.RumbleSlots && Ids.Num() > 0; ++M)
	{
		S.Controller[M] = M == 0 ? 1 : 0;
		S.Row[M] = S.EntrantRows[M];
		S.WrestlerId[M] = Ids[M % Ids.Num()];
		FNMRumbleSlotResult& R = S.RumbleResult[M];
		R.Row = S.EntrantRows[(M + 4) % 12];
		R.WrestlerId = IdOfRow(R.Row);
		R.Costume = 0;
		R.bHuman = M == 0 || M == 2;
		R.bCpu = M != 0;
		for (int32 V = 0; V < S.RumbleSlots; ++V)
		{
			R.Human.ByVictim[V] = V == M ? 0 : (M + V) % 3;
			R.Cpu.ByVictim[V] = V == M ? 0 : (M * 2 + V) % 4;
		}
		R.Human.Eliminations = 2 + M;
		R.Cpu.Eliminations = 12 - M;
		R.Human.TimesEliminated = 1;
		R.Cpu.TimesEliminated = M;
		R.Human.Pins = M;
		R.Cpu.Pins = 3;
		R.Human.Submissions = 1;
		R.Cpu.Submissions = M / 2;
		R.Human.KOs = 0;
		R.Cpu.KOs = 1;
		R.Human.RingOuts = 4;
		R.Cpu.RingOuts = 10 + M;
		R.Human.RingOutsWhileLost = M == 0 ? 1 : 0;
		R.Cpu.RingOutsWhileLost = M == 3 ? 2 : 0;
	}
	S.Decision = 0x4412;
	S.bRumbleResult = true;
	RestoreRumble(S);
	EnterResult();
}

void UNMFrontEndWidget::PutUV(UTexture2D* T, float X0, float Y0, float X1, float Y1, float U0, float V0, float U1, float V1, const FLinearColor& Color)
{
	const int32 Index = Used;
	Put(T, X0, Y0, X1, Y1, Color);
	if (Used == Index || !T)
	{
		return;
	}
	UImage* Img = Pool[Index];
	FSlateBrush Part = Img->GetBrush();
	Part.SetUVRegion(FBox2f(FVector2f(U0, V0), FVector2f(U1, V1)));
	Img->SetBrush(Part);
	PoolState[Index] |= 1;
}

void UNMFrontEndWidget::PutTurned(UTexture2D* T, float X0, float Y0, float X1, float Y1, const FLinearColor& Color)
{
	const int32 Index = Used;
	Put(T, X0, Y0, X1, Y1, Color);
	if (Used == Index || !T)
	{
		return;
	}
	// a framebuffer pixel is not square: laid out lying down, then turned a quarter turn
	UImage* Img = Pool[Index];
	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Img->Slot))
	{
		const float W = (X1 - X0) * ScaleX, H = (Y1 - Y0) * ScaleY;
		const float CX = OffsetX + (X0 + X1) * 0.5f * ScaleX, CY = (Y0 + Y1) * 0.5f * ScaleY;
		CanvasSlot->SetPosition(FVector2D(CX - H * 0.5f, CY - W * 0.5f));
		CanvasSlot->SetSize(FVector2D(H, W));
	}
	Img->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	Img->SetRenderTransformAngle(90.f);
	PoolState[Index] |= 2;
}

void UNMFrontEndWidget::PutInBox(UTexture2D* T, float X0, float Y0, float X1, float Y1, const FLinearColor& Color)
{
	PutPlain(T, (X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, X1 - X0, Y1 - Y0, Color);
}

float UNMFrontEndWidget::PutNumber(const TCHAR* Set, int32 Value, float X, float Y, float MaxW, float MaxH, const FLinearColor& Color)
{
	const FString Digits = FString::FromInt(FMath::Max(0, Value));
	TArray<UTexture2D*, TInlineAllocator<4>> Glyphs;
	float W = 0.f, H = 0.f;
	for (const TCHAR C : Digits)
	{
		UTexture2D* G = Tex(FString::Printf(TEXT("txt_dig_%s_%c"), Set, C));
		if (!G)
		{
			return 0.f;
		}
		Glyphs.Add(G);
		W += float(G->GetSizeX()) - (Glyphs.Num() > 1 ? 3.f : 0.f);
		H = FMath::Max(H, float(G->GetSizeY()));
	}
	const float SX = FMath::Min(1.f, MaxW / FMath::Max(W, 1.f)), SY = FMath::Min(1.f, MaxH / FMath::Max(H, 1.f));
	float At = X - W * SX * 0.5f;
	for (UTexture2D* G : Glyphs)
	{
		Put(G, At, Y - H * SY * 0.5f, At + float(G->GetSizeX()) * SX, Y + H * SY * 0.5f, Color);
		At += (float(G->GetSizeX()) - 3.f) * SX;
	}
	return W * SX;
}

void UNMFrontEndWidget::DrawNumberRows(const ANMFrontEndGameMode* GM, int32 Alpha)
{
	const FLinearColor White(1.f, 1.f, 1.f, float(Alpha) / 255.f);
	const bool bTeams = GM->GetMenuMode() == 3 && (GM->GetKotr().Kind & 2);
	if (GM->GetMenuMode() == 2)
	{
		Put(Tex(TEXT("txt_ppv_number_of_matches")), 167.f, 82.f, 317.f, 100.f, White);
	}
	else if (bTeams)
	{
		PutPlain(Tex(TEXT("txt_number_of_teams")), 242.f, 91.f, 150.f, 18.f, White);
	}
	else
	{
		Put(Tex(TEXT("txt_number_of_superstars")), 167.f, 82.f, 317.f, 100.f, White);
	}
	// func_8011ED80: a flip card
	const int32 Pos = GM->GetNumberTurn();
	const float Angle = float(Pos) * PI / 128.f;
	const int32 Byte = Pos < 64 ? GM->GetNumberShown() : GM->GetNumberTurnTo();
	const int32 Value = GM->GetMenuMode() == 3 || GM->GetMenuMode() == 2 ? Byte + 1 : Byte * 4;
	const float Half = 36.f * FMath::Abs(FMath::Cos(Angle));
	if (Half < 0.05f)
	{
		return;
	}
	UTexture2D* Digits = File(0x4588);
	const auto Digit = [&](int32 D, float U0, float U1)
	{
		PutUV(Digits, ItemX(U0), ItemY(36.f - Half), ItemX(U1), ItemY(36.f + Half), 0.f, (48.f * D + 0.5f) / 480.f, 1.f, (48.f * D + 47.5f) / 480.f, White);
	};
	if (Value < 10)
	{
		Digit(Value, -24.f, 24.f);
	}
	else
	{
		Digit(Value / 10, -40.f, 8.f);
		Digit(Value % 10, -8.f, 40.f);
	}
}

void UNMFrontEndWidget::DrawRumblePanel(const ANMFrontEndGameMode* GM)
{
	const int32 Slots = GM->NumSlots();
	const int32 Cur = FMath::Min(GM->GetCurSlot(), Slots - 1);
	const int32 CurTeam = GM->TeamOfSlot(Cur);
	const bool bTag = GM->IsTagKind() && GM->KindMode() != 1 && GM->GetMenuMode() != 3;
	const int32 CurPad = bTag || GM->IsThreeWayKind() ? GM->SlotLabelPad(Cur) : CurTeam >= 0 ? GM->GetSlotController(CurTeam) : 0;
	if (GM->IsVpwLayout())
	{
		const FLinearColor Dark = Srgb(0x18, 0x18, 0x18);
		if (CurPad <= 2)
		{
			if (UTexture2D* T = Tex(CurPad == 0 ? TEXT("vp_label_cpu") : CurPad == 1 ? TEXT("vp_label_1p") : TEXT("vp_label_2p")))
			{
				const float W = T->GetSizeX() * 152.f / 128.f;
				Put(T, 323.f - W * 0.5f, 29.5f, 323.f + W * 0.5f, 41.5f);
			}
		}
		else
		{
			PutPlain(Tex(PadTag[CurPad - 1]), 323.f, 35.5f, 60.f, 11.f, Dark);
		}
		PutNumber(TEXT("s"), FMath::Min(GM->GetCurSlot() + 1, Slots), 393.f, 35.5f, 22.f, 11.f, Dark);
		PutPlain(Tex(TEXT("txt_dig_r_slash")), 407.f, 35.5f, 10.f, 11.f, Dark);
		PutNumber(TEXT("s"), Slots, 421.f, 35.5f, 22.f, 11.f, Dark);
		return;
	}
	const FLinearColor Glow = Srgb(0x91, 0xFF, 0x20, FMath::Clamp((GM->GetPulse() * 5 + 128) / 255.f, 0.f, 1.f));
	if (Slots > 4 || GM->GetMenuMode() == 3)
	{
		// func_80114CBC
		Put(File(0x459A), 326, 30, 440, 106, Srgb(6, 6, 6, 0.5f));
		Put(File(0x459A), 326, 100, 440, 176, Srgb(6, 6, 6, 0.5f));
		if (GM->FocusedId() != 0)
		{
			Put(ANMFrontEndGameMode::Portrait(GM->FocusedId(), GM->GetCostume()), 338, 40, 428, 96);
		}
		Put(File(0x459D), 338, 110, 428, 166, Glow);
		Put(File(0x459C), 338, 110, 428, 166);
		const FLinearColor Green = Srgb(0x91, 0xFF, 0x20);
		PutNumber(TEXT("b"), FMath::Min(GM->GetCurSlot() + 1, Slots), 365.f, 130.f, 35.f, 16.f, Green);
		PutPlain(Tex(TEXT("txt_dig_b_slash")), 382.f, 140.f, 35.f, 16.f, Green);
		PutNumber(TEXT("b"), Slots, 400.f, 145.f, 35.f, 16.f, Green);
		return;
	}
	// func_80114FBC
	for (int32 I = 0; I < 4; ++I)
	{
		Put(File(0x459A), RumbleT().BackRect[I][0], RumbleT().BackRect[I][1], RumbleT().BackRect[I][2], RumbleT().BackRect[I][3], Srgb(6, 6, 6, 0.5f));
	}
	for (int32 I = 0; I < 4; ++I)
	{
		const int32* PR = RumbleT().PortraitRect[I];
		const int32* LR = RumbleT().LabelRect[I];
		const int32 Id = GM->GetSlotId(I);
		const int32 Pad = bTag ? GM->SlotLabelPad(I) : GM->GetSlotController(I);
		const int32 LabelFile = Pad == 0 ? 0x45AA : 0x45A0 + Pad * 2;   // D_80149FBC
		if (Id > 0 && I != GM->GetCurSlot())
		{
			Put(ANMFrontEndGameMode::Portrait(Id, GM->GetSlotCostume(I)), PR[0], PR[1], PR[2], PR[3]);
			if ((Id == GM->GetSeatedChampion() && I == GM->ChampionSlot()) || (bTag && Id == GM->GetSeatedPartner() && I == GM->ChampionSlot() + 1))
			{
				Put(File(0x45B1), PR[0], PR[1] + 9, PR[2], PR[3] + 9);
			}
			PutText(FString::Printf(TEXT("txt_short_%d_%d"), Id, GM->GetSlotCostume(I)), (LR[0] + LR[2]) * 0.5f, (LR[1] + LR[3]) * 0.5f, 255, float(PR[2] - PR[0]), 12.f);
		}
		else if (I == GM->GetCurSlot())
		{
			if (GM->FocusedId() != 0)
			{
				Put(ANMFrontEndGameMode::Portrait(GM->FocusedId(), GM->GetCostume()), PR[0], PR[1], PR[2], PR[3]);
			}
			Put(File(0x459D), PR[0] - 9, PR[1] - 6, PR[2] + 9, PR[3] + 6, Glow);
			Put(File(0x459C), PR[0] - 9, PR[1] - 6, PR[2] + 9, PR[3] + 6);
			Put(File(LabelFile + 1), LR[0], LR[1], LR[2], LR[3], Glow);
			Put(File(LabelFile), LR[0], LR[1], LR[2], LR[3]);
		}
		else
		{
			const int32* WR = RumbleT().WaitRect[I];
			Put(File(LabelFile), WR[0], WR[1], WR[2], WR[3]);
			Put(File(0x459C), PR[0], PR[1], PR[2], PR[3]);
		}
	}
	if (bTag)
	{
		Put(File(0x45AE), 372, 70, 398, 80);
		Put(File(0x45AE), 372, 125, 398, 135);
	}
	Put(File(0x459E), 354, 96, 416, 113);
}

void UNMFrontEndWidget::DrawMatchupRumble(const ANMFrontEndGameMode* GM)
{
	// func_80115E0C
	const int32 N = GM->StarterCount();
	const UNMMatchupLayout* Layout = UNMMatchupLayout::ForMenu(GM);
	for (int32 M = 0; M < N; ++M)
	{
		const int32 S = GM->StarterSlot(M);
		if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_vsname_%d_%d"), GM->GetSlotId(S), GM->GetSlotCostume(S))))
		{
			const FNMMatchupName L = Layout->GetName(M, N);
			const float W = FMath::Min(float(T->GetSizeX()) * (L.Height * 22.f / 15.f) / float(T->GetSizeY()), L.MaxWidth);
			const float X = L.bRightAlign ? L.X - W : L.X;
			Put(T, X, L.Y - L.Height * 0.5f, X + W, L.Y + L.Height * 0.5f);
		}
	}
	const float VW = 25.f * 1.5f, VH = 25.f;
	Put(File(0x4589), 240.f - VW * 0.5f, 195.f - VH * 0.5f, 240.f + VW * 0.5f, 195.f + VH * 0.5f);
}

void UNMFrontEndWidget::DrawTeams(const ANMFrontEndGameMode* GM)
{
	const float X = ItemX(TeamItemX);
	const auto U = [X](float D) { return X + D * ItemSX; };
	const auto PutLeft = [this](UTexture2D* T, float X0, float Y0, float X1, float Y1)
	{
		if (T)
		{
			const float W = FMath::Min(float(T->GetSizeX()), X1 - X0), H = FMath::Min(float(T->GetSizeY()), Y1 - Y0);
			Put(T, X0, (Y0 + Y1 - H) * 0.5f, X0 + W, (Y0 + Y1 + H) * 0.5f);
		}
	};
	const int32 N = GM->GetRumbleCount();
	UTexture2D* Plate = File(0x4593);
	UTexture2D* Button = File(0x4585);
	const int32 TeamAt = GM->GetTeamCursor();
	const int32 Pulse = GM->GetGlowPulse();
	if (GM->IsTeamView())
	{
		// func_8012E2F4(1)
		float V = -42.f;
		int32 First = 0;
		for (int32 T = 0; T < 4; ++T)
		{
			const float Y = ItemY(V);
			const auto Vy = [Y](float D) { return Y + D * ItemSY; };
			UTexture2D* Tile = File(RumbleT().TeamTile[T]);
			const int32 Members = GM->GetTeamSize(T);
			Put(Tile, U(-60.f), Vy(-6.f), U(-48.f), Vy(6.f));
			PutInBox(Tex(PadTag[T]), U(-60.f), Vy(-6.f), U(-48.f), Vy(6.f));
			for (int32 K = 0; K < Members; ++K)
			{
				const float CU = -48.f + 48.f * float(K % 5), CV = -6.f + 12.f * float(K / 5);
				Put(Tile, U(CU), Vy(CV), U(CU + 48.f), Vy(CV + 12.f));
				PutInBox(Tex(FString::Printf(TEXT("txt_short_%d_%d"), GM->GetSlotId(First + K), GM->GetSlotCostume(First + K))), U(CU), Vy(CV), U(CU + 48.f), Vy(CV + 12.f));
			}
			First += Members;
			V += 6.f + 12.f * float((Members + 4) / 5);
		}
	}
	else
	{
		// func_8012E2F4(0)
		for (int32 Row = 0; Row < 5; ++Row)
		{
			const bool bRest = Row == 4;
			const float Y = ItemY(bRest ? TeamRestY : RumbleT().TeamItemY[Row]);
			const auto Vy = [Y](float D) { return Y + D * ItemSY; };
			const int32 Members = bRest ? GM->GetTeamRest() : GM->GetTeamEdit(Row);
			const int32 Most = bRest ? N - 4 : N - 3;
			if (!bRest && Row == TeamAt)
			{
				const float GW = float(int32(float(Pulse) * 1.5f + 3.f)), GH = float(int32(float(Pulse) * 0.5f + 1.f));
				Put(Tex(TEXT("glow_4583")), U(-60.f - GW), Vy(-6.f - GH), U(180.f + GW), Vy(18.f + GH), Srgb(0, 255, 0));
			}
			Put(Plate, U(-60.f), Vy(-6.f), U(180.f), Vy(18.f));
			if (bRest)
			{
				PutLeft(Tex(TEXT("txt_rest")), U(-24.f), Vy(-6.f), U(24.f), Vy(6.f));
			}
			else
			{
				PutLeft(Tex(PadTag[Row]), U(-60.f), Vy(-6.f), U(-24.f), Vy(6.f));
				PutLeft(Tex(GM->GetSlotController(Row) != 0 ? TEXT("txt_player") : TEXT("txt_computer")), U(-24.f), Vy(-6.f), U(24.f + 12.f), Vy(6.f));
			}
			UTexture2D* const D0 = Tex(FString::Printf(TEXT("txt_dig_s_%d"), Members % 10));
			const float NumW = Members >= 10 && D0 ? 2.f * float(D0->GetSizeX()) - 3.f : D0 ? float(D0->GetSizeX()) : 0.f;
			PutNumber(TEXT("s"), Members, U(24.f) + NumW * 0.5f, Vy(0.f), 36.f * ItemSX, 12.f * ItemSY);
			UTexture2D* Tile = File(bRest ? 0x54 : RumbleT().TeamTile[Row]);
			Put(Tile, U(-60.f), Vy(6.f), U(-60.f + 6.f * float(Most)), Vy(18.f), Srgb(128, 128, 128, 0.5f));
			for (int32 K = 0; K < Members; ++K)
			{
				Put(Tile, U(-60.f + 6.f * float(K)), Vy(6.f), U(-54.f + 6.f * float(K)), Vy(18.f));
			}
		}
	}
	const float BX = ItemX(GM->IsTeamView() ? 66.f : TeamItemX), BY = ItemY(TeamButtonY);
	const float BA = !GM->IsTeamView() && GM->GetTeamRest() != 0 ? 128.f / 255.f : 1.f;
	if (TeamAt == 5)
	{
		const float GW = float(60 + int32(float(Pulse) * 1.5f + 3.f)), GH = float(6 + int32(float(Pulse) * 0.5f + 1.f));
		Put(Tex(TEXT("glow_4583")), BX - GW * ItemSX, BY - GH * ItemSY, BX + GW * ItemSX, BY + GH * ItemSY, Srgb(0, 255, 0));
	}
	Put(Button, BX - 60.f * ItemSX, BY - 6.f * ItemSY, BX + 60.f * ItemSX, BY + 6.f * ItemSY, FLinearColor(1.f, 1.f, 1.f, BA));
	PutInBox(Tex(TEXT("txt_btn_decision")), BX - 60.f * ItemSX, BY - 6.f * ItemSY, BX + 60.f * ItemSX, BY + 6.f * ItemSY, FLinearColor(1.f, 1.f, 1.f, BA));
}

void UNMFrontEndWidget::DrawResult(const ANMFrontEndGameMode* GM)
{
	PutFlat(0.f, 0.f, 480.f, 240.f, FLinearColor::Black, true);
	const UNMGameInstance* GI = UNMGameInstance::Get(GM);
	if (!GI)
	{
		return;
	}
	const FNMMatchSetup& S = GI->Setup;
	static const TCHAR* const RowLabel[10] = { TEXT("txt_p1"), TEXT("txt_p2"), TEXT("txt_p3"), TEXT("txt_p4"), TEXT("txt_res_wins"), TEXT("txt_res_losses"), TEXT("txt_res_pins"),
		TEXT("txt_res_submissions"), TEXT("txt_res_tkos"), TEXT("txt_res_ring_outs") };
	const int32 NC = GM->ResultSlots();
	const int32 NR = GM->ResultRowCount();
	const float ColStep = 192.f / float(NC), Half = ColStep * 0.5f;
	const float RowStep = 120.f / float(NR), RowHalf = RowStep * 0.5f;
	const auto ColumnU = [ColStep](int32 M) { return -66.f + ColStep * (float(M) + 0.5f); };
	const auto RowV = [RowStep](int32 Row) { return -30.f + RowStep * (float(Row) + 0.5f); };
	const int32 Shown = GM->GetResultRows();
	const int32 Winner = GM->GetResultWinner();
	for (int32 M = 0; M < NC; ++M)
	{
		const float X = ItemX(ColumnU(M));
		const auto U = [X, Half](float D) { return X + D * (Half / 24.f) * ItemSX; };
		const auto V = [](float D) { return ItemY(36.f + D); };
		const FNMRumbleSlotResult& R = S.RumbleResult[M];
		Put(File(M < 4 ? RumbleT().TeamTile[M] : 0x54), U(-24.f), V(-90.f), U(24.f), V(60.f), FLinearColor(1.f, 1.f, 1.f, float(0xA0) / 256.f));
		if (M < 4)
		{
			Put(File(0x59 + M), U(-24.f), V(-88.f), U(24.f), V(-65.f), FLinearColor(1.f, 1.f, 1.f, float(0x50) / 256.f));
		}
		const int32 Id = R.WrestlerId != 0 ? R.WrestlerId : ANMFrontEndGameMode::IdOfRow(R.Row);
		PutInBox(Tex(FString::Printf(TEXT("txt_short_%d_%d"), Id, R.Costume & 3)), U(-24.f), V(-88.f), U(24.f), V(-76.f));
		PutInBox(Tex(!R.bHuman ? TEXT("txt_res_cpu") : !R.bCpu ? TEXT("txt_res_player") : TEXT("txt_res_player_cpu")), U(-24.f), V(-77.f), U(24.f), V(-65.f));
		if (Winner >= 0)
		{
			PutTurned(Tex(M == Winner ? TEXT("txt_winner") : TEXT("txt_loser")), U(-24.f), V(-66.f), U(24.f), V(54.f), FLinearColor(1.f, 1.f, 1.f, float(0x50) / 256.f));
		}
	}
	for (int32 Row = 0; Row < NR; ++Row)
	{
		const float Y = ItemY(RowV(Row));
		PutFlat(ItemX(-126.f), Y - RowHalf * ItemSY, ItemX(126.f), Y + RowHalf * ItemSY, FLinearColor(1.f, 1.f, 1.f, (Row & 1 ? 0.5f : 1.f) * float(0x60) / 256.f * 0.35f));
		const FString Label = Row < NC ? FString::Printf(TEXT("txt_p%d"), Row + 1) : FString(RowLabel[4 + Row - NC]);
		PutInBox(Tex(Label), ItemX(-126.f), Y - RowHalf * ItemSY, ItemX(-70.f), Y + RowHalf * ItemSY);
	}
	// func_8011FAF0
	const auto Run = [this, RowHalf](const FString& Text, float XLeft, float XRight, float Y, float Span)
	{
		TArray<UTexture2D*, TInlineAllocator<8>> Glyphs;
		float W = 0.f;
		for (const TCHAR C : Text)
		{
			UTexture2D* G = Tex(C == TEXT('(') ? FString(TEXT("txt_dig_r_lparen")) : C == TEXT(')') ? FString(TEXT("txt_dig_r_rparen")) : C == TEXT('-') ? FString(TEXT("txt_dig_r_dash"))
				: FString::Printf(TEXT("txt_dig_r_%c"), C));
			if (!G)
			{
				return;
			}
			Glyphs.Add(G);
			W += float(G->GetSizeX()) - (Glyphs.Num() > 1 ? 3.f : 0.f);
		}
		const float PerTexel = (XRight - XLeft) / FMath::Max(Span, W);
		float At = XRight - W * PerTexel;
		for (UTexture2D* G : Glyphs)
		{
			PutUV(G, At, Y - FMath::Min(6.f, RowHalf) * ItemSY, At + float(G->GetSizeX()) * PerTexel, Y + FMath::Min(6.f, RowHalf) * ItemSY, 0.f, 0.f, 1.f, 14.f / float(G->GetSizeY()));
			At += (float(G->GetSizeX()) - 3.f) * PerTexel;
		}
	};
	for (int32 Row = 0; Row < Shown && Row < NR; ++Row)
	{
		const float Y = ItemY(RowV(Row));
		for (int32 M = 0; M < NC; ++M)
		{
			const float X = ItemX(ColumnU(M));
			const float K = Half / 24.f;
			const FNMRumbleSlotResult& R = S.RumbleResult[M];
			if (Row == M)
			{
				Run(TEXT("-"), X - Half * ItemSX, X + Half * ItemSX, Y, 80.f);
				continue;
			}
			const auto Value = [Row, NC](const FNMRumbleHalf& H) -> FString
			{
				if (Row < NC)
				{
					return FString::FromInt(H.ByVictim[Row]);
				}
				switch (Row - NC + 4)
				{
				case 4: return FString::FromInt(H.Eliminations);
				case 5: return FString::FromInt(H.TimesEliminated);
				case 6: return FString::FromInt(H.Pins);
				case 7: return FString::FromInt(H.Submissions);
				case 8: return FString::FromInt(H.KOs);
				default: return H.RingOutsWhileLost > 0 ? FString::Printf(TEXT("%d(%d)"), H.RingOuts, H.RingOutsWhileLost) : FString::FromInt(H.RingOuts);
				}
			};
			if (R.bHuman && R.bCpu)
			{
				Run(Value(R.Human), X - Half * ItemSX, X - 3.f * K * ItemSX, Y, 35.f);
				PutUV(Tex(TEXT("txt_dig_r_slash")), X - 3.f * K * ItemSX, Y - FMath::Min(6.f, RowHalf) * ItemSY, X + 3.f * K * ItemSX, Y + FMath::Min(6.f, RowHalf) * ItemSY, 0.f, 0.f, 14.f / 15.f, 14.f / 17.f);
				Run(Value(R.Cpu), X + 3.f * K * ItemSX, X + Half * ItemSX, Y, 35.f);
			}
			else
			{
				Run(Value(R.bHuman ? R.Human : R.Cpu), X - Half * ItemSX, X + Half * ItemSX, Y, 80.f);
			}
		}
	}
	if (GM->AreResultButtonsUp())
	{
		static const float ButtonU[2] = { -84.f, 0.f };
		static const TCHAR* const ButtonText[2] = { TEXT("txt_next"), TEXT("txt_rematch") };
		const int32 Pulse = GM->GetGlowPulse();
		for (int32 B = 0; B < (GM->GetMenuMode() == 2 ? 1 : 2); ++B)
		{
			const float BX = ItemX(ButtonU[B]), BY = ItemY(105.f);
			if (GM->GetResultCursor() == B)
			{
				const float GW = float(32 + int32(float(Pulse) * 1.5f + 3.f)), GH = float(8 + int32(float(Pulse) * 0.5f + 1.f));
				Put(Tex(TEXT("glow_4583")), BX - GW * ItemSX, BY - GH * ItemSY, BX + GW * ItemSX, BY + GH * ItemSY, Srgb(0, 255, 0));
			}
			Put(File(B == 0 ? 0x4586 : 0x4587), BX - 32.f * ItemSX, BY - 8.f * ItemSY, BX + 32.f * ItemSX, BY + 8.f * ItemSY);
			PutInBox(Tex(ButtonText[B]), BX - 32.f * ItemSX, BY - 8.f * ItemSY, BX + 32.f * ItemSX, BY + 8.f * ItemSY);
		}
	}
}

