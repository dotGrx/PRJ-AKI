// Championship mode's screens: the title list, the story screen, Game Over and the chapter's match flow. Docs/PRJAKI_Championship.md

#include "FrontEnd/NMFrontEnd.h"
#include "FrontEnd/NMMenuScreensData.h"
#include "Core/NMTableAsset.h"

#include "Core/NMGameInstance.h"
#include "Match/NMMatchRules.h"
#include "Story/NMStorySubsystem.h"
#include "Story/NMStoryScreen.h"
#include "Story/NMStoryEngine.h"
#include "Scenes/NMStorySceneDirector.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMFEStory, Log, All);

bool ANMFrontEndGameMode::bChampionshipLocked = false;

namespace
{
	constexpr int32 KUp = 0x800, KDown = 0x400, KLeft = 0x200, KRight = 0x100;
	constexpr int32 KA = int32(ENMButton::A), KB = int32(ENMButton::B), KStart = int32(ENMButton::Start);
	constexpr int32 KCUp = int32(ENMButton::CUp), KCDown = int32(ENMButton::CDown), KCLeft = int32(ENMButton::CLeft), KCRight = int32(ENMButton::CRight);

	constexpr float ItemSX = 1.5949f, ItemSY = 1.0633f;
	inline float ItemX(float U) { return 240.f + ItemSX * (U + 1.f); }
	inline float ItemY(float V) { return 120.f + ItemSY * (V - 15.8f); }

	inline FLinearColor Srgb(uint8 R, uint8 G, uint8 B, float A = 1.f)
	{
		FLinearColor L(FColor(R, G, B));
		L.A = A;
		return L;
	}

	struct FListItem { int16 X, Y; uint8 Link[4]; int16 HalfW; int32 File; };
	struct FStoryTTables
	{
		FListItem ListItems[8] = {};
		int32 BeltPicture[7] = {};
		int32 ButtonLink[3][2] = {};
	};
	const FStoryTTables& StoryT()
	{
		static TNMTableCache<FStoryTTables> Cache;
		return Cache.Get([](FStoryTTables& T)
		{
			const UNMMenuScreensData& D = UNMMenuScreensData::Get();
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Files = [](const TArray<TSoftObjectPtr<UTexture2D>>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = UNMMenuScreensData::FileOf(L[I]); } };
			const auto Rect = [](const FNMMenuRect& R, int32* Out) { Out[0] = R.Left; Out[1] = R.Top; Out[2] = R.Right; Out[3] = R.Bottom; };
			(void)Ints; (void)Floats; (void)Files; (void)Rect;
			for (int32 I = 0; I < 8 && I < D.TitleList.Num(); ++I)
			{
				const FNMTitleListItem& It = D.TitleList[I];
				FListItem& O = T.ListItems[I];
				O.X = int16(It.Place.X); O.Y = int16(It.Place.Y); O.HalfW = int16(It.HalfWidth); O.File = UNMMenuScreensData::FileOf(It.Label);
				for (int32 K = 0; K < 4 && K < It.Links.Num(); ++K) { O.Link[K] = uint8(It.Links[K]); }
			}
			Files(D.TitlePictures, T.BeltPicture, 7);
			for (int32 I = 0; I < 3 && I < D.TitleListButtonLinks.Num(); ++I) { T.ButtonLink[I][0] = D.TitleListButtonLinks[I].X; T.ButtonLink[I][1] = D.TitleListButtonLinks[I].Y; }
		});
	}
	const float ButtonU[2] = { -99.f, -33.f };
	constexpr float ButtonV = 101.f;
	int32 ButtonPlate(int32 Id) { return Id == 0x61A ? 0x4585 : 0x4587; }
	const TCHAR* ButtonLabel(int32 Id) { return Id == 0x61A ? TEXT("txt_kr_btn_continue") : Id == 0x619 ? TEXT("txt_kr_btn_newgame") : Id == 0x629 ? TEXT("txt_st_btn_save") : nullptr; }

	inline float FullTextH(float H) { return float(int32(H) * (0x200 - 0xFF) / 0xFF); }

	UNMStorySubsystem* StoryOf(const UObject* O) { return UNMStorySubsystem::Get(O); }

	/** -NMFEStorySceneSkip ends every scene at once: a check of the screens without the scenes. */
	bool SceneSkipProbe() { static const bool b = FParse::Param(FCommandLine::Get(), TEXT("NMFEStorySceneSkip")); return b; }
}

void ANMFrontEndGameMode::EnterStory()
{
	UNMStorySubsystem* Story = StoryOf(this);
	if (!Story)
	{
		return;
	}
	CurSlot = 0;
	FMemory::Memzero(SlotId);
	SeatedChampion = SeatedPartner = 0;
	Belt = -1;
	MenuMatchFlags = int32(NMMatchType::Championship);
	bPlayerWritten = true;
	Controller[0] = Controller[1] = 1;   // both picks are the player's: the Tag Team title's partner on controller 1, as in his matches
	St = FNMStoryUi();
	const int32 To = Story->EnterMode();
	UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY enter: screen 0x%X, chapter %d, state %d"), To, Story->GetScreen().Chapter, Story->GetScreen().State);
	StoryGo(To, true);
}

void ANMFrontEndGameMode::StoryGo(int32 NmScreen, bool bCut)
{
	UNMStorySubsystem* Story = StoryOf(this);
	const auto Go = [&](ENMFEScreen To)
	{
		ArmEnter(To);
		if (bCut)
		{
			CutToScreen(To);
		}
		else
		{
			BeginToScreen(To);
		}
	};
	switch (NmScreen)
	{
	case 0x16:
		StoryOpenList();
		Go(ENMFEScreen::StoryList);
		break;
	case 0x15:
		StoryToRules();
		Go(ENMFEScreen::Rules);
		break;
	case UNMStorySceneDirector::PendingTitle:
		St = FNMStoryUi();
		MenuMatchFlags = 0x1000;
		MainPage = 0;
		if (UNMGameInstance* TitleGI = UNMGameInstance::Get(this))
		{
			TitleGI->MainPage = 0;
		}
		NextScreen = ENMFEScreen::Title;
		ApplyScreen();
		break;
	case 0x2A:
		if (Screen != ENMFEScreen::Story)
		{
			Go(ENMFEScreen::Story);
		}
		St.MenuState = 0x2A;
		St.MenuStep = 0;
		break;
	default:
		if (Story)
		{
			StoryMapBuild();
			StoryItems(Story->GetScreen().State);
		}
		if (Screen != ENMFEScreen::Story || bCut)
		{
			Go(ENMFEScreen::Story);
		}
		break;
	}
	UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY go 0x%X (%s): state %d"), NmScreen, bCut ? TEXT("cut") : TEXT("black"), Story ? Story->GetScreen().State : -1);
}

void ANMFrontEndGameMode::StoryOpenList()
{
	// the GBC row (item 7) is never shown; a title busy elsewhere is dimmed
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	const UNMSaveGame* Save = GI ? GI->GetSave() : nullptr;
	const UNMStorySubsystem* Story = StoryOf(this);
	for (int32 I = 0; I < 8; ++I)
	{
		St.bRowHidden[I] = I == 7 && !(Story && Story->IsGbcRowShown());
		const int32 W = Save && I < UNMSaveGame::NumTitles ? Save->TitleBusy(I) : 0;
		St.bRowDim[I] = I < 7 && W != 0 && (W & 2) == 0;
	}
	St.ListCursor = 0;
	if (St.bRowHidden[0] || St.bRowDim[0])
	{
		for (int32 Step = 0, I = 0; Step < 8; ++Step)
		{
			I = StoryT().ListItems[I].Link[3];
			if (!St.bRowHidden[I] && !St.bRowDim[I])
			{
				St.ListCursor = I;
				break;
			}
		}
	}
}

void ANMFrontEndGameMode::StepStoryList(const FMenuPad& P)
{
	if (!bInputOpen)
	{
		return;
	}
	const int32 Dirs = P.Repeat & (KUp | KDown | KLeft | KRight);
	if (Dirs)
	{
		const int32 Dir = (Dirs & KUp) ? 0 : (Dirs & KDown) ? 1 : (Dirs & KLeft) ? 2 : 3;
		int32 I = St.ListCursor;
		for (int32 Step = 0; Step < 8; ++Step)
		{
			I = StoryT().ListItems[I].Link[Dir];
			if (I == St.ListCursor || (!St.bRowHidden[I] && !St.bRowDim[I]))
			{
				break;
			}
		}
		if (I != St.ListCursor && !St.bRowHidden[I] && !St.bRowDim[I])
		{
			St.ListCursor = I;
			Sfx(0x401);
		}
	}
	if (P.Pressed & (KA | KStart))
	{
		UNMStorySubsystem* Story = StoryOf(this);
		if (!Story || St.bRowHidden[St.ListCursor] || St.bRowDim[St.ListCursor])
		{
			return;
		}
		Sfx(0x402);
		Story->SelectTitle(St.ListCursor);
		StorySelectSlots = Story->PicksNeeded();
		Belt = -1;
		bClearOnEnter = true;
		SelectFrom = ENMFEScreen::StoryList;
		UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY title %d: Select, %d pick(s)"), St.ListCursor, StorySelectSlots);
		BeginToScreen(ENMFEScreen::Select);
		return;
	}
	if (P.Pressed & KB)
	{
		MenuMatchFlags = 0x1000;
		TabToMain();
	}
}

void ANMFrontEndGameMode::StoryAfterLastPick()
{
	UNMStorySubsystem* Story = StoryOf(this);
	if (!Story)
	{
		return;
	}
	const bool bTwo = StorySelectSlots >= 2;
	const int32 To = Story->StartStory(RowOf(SlotId[0]), SlotCostume[0], bTwo ? RowOf(SlotId[1]) : FString(), bTwo ? SlotCostume[1] : 0);
	StorySelectSlots = 0;
	St = FNMStoryUi();
	UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY start: %s (type %d)%s%s, chapter %d"), *RowOf(SlotId[0]), SlotCostume[0] + 1, bTwo ? TEXT(" & ") : TEXT(""),
		bTwo ? *RowOf(SlotId[1]) : TEXT(""), Story->GetScreen().Chapter);
	StoryGo(To, false);
}

int32 ANMFrontEndGameMode::StoryItem(int32 I) const
{
	const UNMStorySubsystem* Story = StoryOf(this);
	if (!Story || (I != 0 && I != 1))
	{
		return 0;
	}
	const FNMStoryScreen S = Story->GetScreen();
	return I == 0 ? S.Item9 : S.Item10;
}

bool ANMFrontEndGameMode::IsStoryOptionPrompt() const
{
	// "Option" only in state 2
	const UNMStorySubsystem* Story = StoryOf(this);
	return Story && Story->GetScreen().State == NMStoryState::Chapter;
}

void ANMFrontEndGameMode::StoryItems(int32 State)
{
	St.Cursor = 0;
	St.LastState = State;
}

void ANMFrontEndGameMode::StepStory(const FMenuPad& P)
{
	UNMStorySubsystem* Story = StoryOf(this);
	if (!Story || !bInputOpen)
	{
		return;
	}
	const FNMStoryScreen S = Story->GetScreen();
	if (S.State != St.LastState)
	{
		StoryItems(S.State);
	}
	if (IsStoryOptionPrompt())
	{
		bPromptAsked = true;
	}
	if (P.Repeat & (KLeft | KRight))
	{
		const int32 Dir = (P.Repeat & KLeft) ? 0 : 1;
		int32 I = St.Cursor;
		for (int32 Step = 0; Step < 3; ++Step)
		{
			I = StoryT().ButtonLink[I][Dir];
			if (I < 2 && StoryItem(I) != 0)
			{
				break;
			}
		}
		if (I < 2 && I != St.Cursor && StoryItem(I) != 0)
		{
			St.Cursor = I;
			Sfx(0x401);
		}
	}
	if ((P.Pressed & (KA | KStart)) && StoryItem(St.Cursor) != 0)
	{
		const int32 Was = S.State;
		const int32 Item = St.Cursor;
		Sfx(Was == NMStoryState::Chapter && Item == 1 ? 0x413 : 0x402);
		const int32 To = Story->PressButton(Item);
		const FNMStoryScreen After = Story->GetScreen();
		UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY press item %d in state %d: screen 0x%X, state %d, chapter %d"), Item, Was, To, After.State, After.Chapter);
		if (Was == NMStoryState::Chapter && Item == 1)
		{
			St.Cursor = 0;
		}
		if (To == 0x16)
		{
			StoryGo(0x16, false);
		}
		else if (To == 0x2A || To == 0x15)
		{
			StoryGo(To, false);
		}
		else if (After.State != St.LastState && St.MenuState == 0)
		{
			StoryItems(After.State);
			StoryMapTarget();
		}
		return;
	}
	if (P.Pressed & KB)
	{
		if (S.State == NMStoryState::Chapter)
		{
			Sfx(0x403);
			if (const UNMGameInstance* GI = UNMGameInstance::Get(this))
			{
				const FNMOptions& O = GI->Options;
				const int32 V[8] = { O.Difficulty, O.Attitude, O.Replay, O.Camera, O.Sound, O.Music, O.Bgm, O.EntrantCamera };
				FMemory::Memcpy(OptionEdit, V, sizeof(V));
			}
			OptionRow = 0;
			bPpvOptions = true;
			PpvOptionsCursor = -1;
			ArmEnter(ENMFEScreen::Options);
			CutToScreen(ENMFEScreen::Options);
		}
		else if (S.State == NMStoryState::Resume)
		{
			MenuMatchFlags = 0x1000;
			TabToMain();
		}
	}
}

void ANMFrontEndGameMode::StepStoryOverlay()
{
	// the story screen's step runs where No Mercy runs it, once an update
	if (GetMenuMode() == 8 && St.MenuState == 0 && FadeState == ENMFEFade::None && !bTravelling && (Screen == ENMFEScreen::Story || Screen == ENMFEScreen::Matchup))
	{
		StoryPerFrame();
	}
	const UNMStoryScreenData* ScreenData = UNMStoryScreenData::Get();
	if (St.Layout > 0 && ScreenData && ScreenData->Layouts.IsValidIndex(St.Layout))
	{
		for (const FNMStoryScreenPlacement& L : ScreenData->Layouts[St.Layout].Elements)
		{
			const int32 Element = int32(L.Element);
			if (Element < 0 || Element >= FNMStoryUi::NumElements)
			{
				continue;
			}
			FNMStoryUi::FElement& E = St.El[Element];
			E.TargetX = L.Position.X & 0x1FF;
			E.TargetY = L.Position.Y & 0xFF;
			E.Flags = L.Flags();
			if (E.State < 0x200)
			{
				if (E.State == 0)
				{
					E.X = E.TargetX;
					E.Y = E.TargetY;
				}
				E.State += 0x20;
				if (E.State > 0xFF && E.X == E.TargetX && E.Y == E.TargetY)
				{
					E.State = 0x200;
				}
			}
			if (E.State >= 0x200)
			{
				E.State = 0x200;
				E.X = E.TargetX;
				E.Y = E.TargetY;
			}
			E.State |= 0x800;
		}
	}
	St.Layout = -1;
	for (FNMStoryUi::FElement& E : St.El)
	{
		if ((E.State & 0x800) == 0)
		{
			if (E.State > 0x200)
			{
				E.State = 0;
			}
			E.State = FMath::Max((E.State & 0xFF) - 0x20, 0);
		}
		E.State &= 0x7FF;
	}
	if (bLog && GetMenuMode() == 8)
	{
		FString Line;
		for (int32 I = 0; I < FNMStoryUi::NumElements; ++I)
		{
			if (St.El[I].State != 0)
			{
				Line += FString::Printf(TEXT(" e%d:%X@%d,%d"), I, St.El[I].State, St.El[I].X, St.El[I].Y);
			}
		}
		const UNMStorySubsystem* Story = StoryOf(this);
		UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORYF %d screen %d state %d menu %X:%d cursor %d list %d scroll %d,%d fade %d black %d%s"), UpdateCount, int32(Screen),
			Story ? Story->GetScreen().State : -1, St.MenuState, St.MenuStep, St.Cursor, St.ListCursor, St.ScrollX, St.ScrollY, Fade, StoryBlack, *Line);
	}
}

bool ANMFrontEndGameMode::IsStoryOverlayUp() const
{
	for (const FNMStoryUi::FElement& E : St.El)
	{
		if (E.State != 0)
		{
			return true;
		}
	}
	return false;
}

void ANMFrontEndGameMode::StoryPerFrame()
{
	UNMStorySubsystem* Story = StoryOf(this);
	if (!Story)
	{
		return;
	}
	const FMenuPad& P = Pads[0];
	const int32 State = Story->GetScreen().State;
	switch (State)
	{
	case NMStoryState::Resume:
		St.Layout = 1;
		StoryMapStep(true);
		break;
	case NMStoryState::Overwrite:
	case NMStoryState::Retry:
		St.Layout = State == NMStoryState::Overwrite ? 2 : 8;
		if (P.Repeat & (KUp | KDown))
		{
			Story->ToggleCursor();
		}
		break;
	case NMStoryState::Chapter:
		StoryMapStep(true);
		St.Layout = 3;
		break;
	case NMStoryState::Scene:
		St.Layout = 3;
		break;
	case NMStoryState::MatchSetup:
	case NMStoryState::Match:
		St.Layout = 5;
		break;
	case NMStoryState::Prize:
	{
		bool bSound = false;
		Story->StepCount((P.Pressed & KA) != 0, bSound);
		if (bSound)
		{
			Sfx(0x41F);
		}
		St.Layout = 6;
		break;
	}
	case NMStoryState::PrizeDone:
		St.Layout = 6;
		break;
	case NMStoryState::GameOver:
		St.Layout = 9;
		break;
	case NMStoryState::TitleWon:
	{
		St.Layout = 0xB;
		bool bSound = false;
		if (Story->StepCount((P.Pressed & KA) != 0, bSound))
		{
			St.MenuState = 0x6D;
			St.MenuStep = 0;
			UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY the title won: counted, menu state 0x6D"));
		}
		if (bSound)
		{
			Sfx(0x41F);
		}
		break;
	}
	default:
		break;
	}
	if (State != St.LastState && Screen == ENMFEScreen::Story)
	{
		StoryItems(State);
	}
}

void ANMFrontEndGameMode::StoryMapBuild()
{
	const UNMStorySubsystem* Story = StoryOf(this);
	const UNMStoryDatabase* Data = UNMStoryDatabase::Get();
	const UNMStoryGraph* T = Story && Data ? Data->GetTitle(Story->GetBlackboard().Title) : nullptr;
	St.MaxCount = St.Stages = 0;
	for (int32 K = 0; K < 10; ++K)
	{
		const int32 N = T ? T->StageSize(K) : 0;
		St.StageCount[K] = FMath::Max(N, 0);
		if (N > 0)
		{
			St.MaxCount = FMath::Max(St.MaxCount, N);
			++St.Stages;
		}
	}
	StoryMapTarget();
	St.SpeedX = St.SpeedY = 0;
	St.ScrollX = St.WantX;
	St.ScrollY = St.WantY;
}

void ANMFrontEndGameMode::StoryMapTarget()
{
	const UNMStorySubsystem* Story = StoryOf(this);
	const UNMStoryDatabase* Data = UNMStoryDatabase::Get();
	const UNMStoryGraph* T = Story && Data ? Data->GetTitle(Story->GetBlackboard().Title) : nullptr;
	if (!T)
	{
		return;
	}
	const int32 P = T->PathIndex(Story->GetBlackboard().Record.Chapter);
	if (P == 0xFF)
	{
		return;
	}
	const int32 N = St.StageCount[FMath::Clamp(P >> 4, 0, 9)];
	int32 X = 0;
	if (N > 5)
	{
		X = FMath::Clamp(((P & 0xF) * 2 + 1 - N) * 16, (N - 6) * -16, (N - 6) * 16);
	}
	int32 Y = FMath::Max((P >> 4) * 32 - 0x40, 0);
	Y = FMath::Min(Y, St.Stages * 32 - 0x90);
	St.WantX = X;
	St.WantY = Y;
}

void ANMFrontEndGameMode::StoryMapStep(bool bPadScroll)
{
	const int32 Held = Pads[0].Held;
	if (St.ScrollY == St.WantY && St.ScrollX == St.WantX)
	{
		St.SpeedY = St.SpeedX = 0;
		if (bPadScroll)
		{
			if ((Held & KCUp) && St.ScrollY > 0)
			{
				St.WantY -= 16;
			}
			if ((Held & KCDown) && St.WantY < St.Stages * 32 - 0x90)
			{
				St.WantY += 16;
			}
			if (St.MaxCount > 6)
			{
				if ((Held & KCLeft) && (St.MaxCount - 6) * -16 < St.WantX)
				{
					St.WantX -= 16;
				}
				if ((Held & KCRight) && St.WantX < (St.MaxCount - 6) * 16)
				{
					St.WantX += 16;
				}
			}
		}
	}
	const auto Move = [](int32& Now, int32 Want, int32& Speed)
	{
		if (Now == Want)
		{
			return;
		}
		++Speed;
		const bool bUp = Now < Want;
		Now += bUp ? Speed : -Speed;
		if (bUp ? Now >= Want : Now <= Want)
		{
			Now = Want;
		}
		if (Now == Want)
		{
			Speed = 0;
		}
	};
	Move(St.ScrollY, St.WantY, St.SpeedY);
	Move(St.ScrollX, St.WantX, St.SpeedX);
}

void ANMFrontEndGameMode::StepStoryMenuState()
{
	UNMStorySubsystem* Story = StoryOf(this);
	const FMenuPad& P = Pads[0];
	switch (St.MenuState)
	{
	case 0x29:
		// the director has the scene from the moment SceneStarted is broadcast
		StoryPerFrame();
		Fade = FMath::Min(Fade + 0x10, 0xFF);
		if (Fade >= 0xFF && St.MenuStep == 0)
		{
			St.MenuStep = 1;
			UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY scene %d: white at update %d (the scene director's)"), Story ? Story->GetPendingScene() : 0, UpdateCount);
			if (SceneSkipProbe() && Story)
			{
				// -NMFEStorySceneSkip: the scene ends where it would start; its return as the director would pass it on
				const int32 To = Story->SceneEnded();
				UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY probe: scene skipped, screen 0x%X, state %d"), To, Story->GetScreen().State);
				St.MenuState = 0;
				St.MenuStep = 0;
				St = FNMStoryUi();
				StoryGo(To, true);
				Fade = 0xFF;
			}
		}
		break;
	case 0x2A:
		if (St.MenuStep == 0)
		{
			StoryBlack = FMath::Min(StoryBlack + 0x10, 0xFF);
			if (StoryBlack >= 0xFF)
			{
				St.MenuStep = 1;
			}
		}
		else if (St.MenuStep == 1)
		{
			St.Layout = 10;
			if (P.Pressed & (KA | KB | KStart))
			{
				St.MenuStep = 2;
			}
		}
		else
		{
			St.Layout = 10;
			StoryBlack = FMath::Min(StoryBlack + 0x10, 0x1FF);
			if (StoryBlack >= 0x1FF)
			{
				if (Story)
				{
					Story->GameOverDone();
				}
				UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY Game Over done at update %d: the Single Play page"), UpdateCount);
				St = FNMStoryUi();
				StoryBlack = 0;
				Fade = 0xFF;
				MenuMatchFlags = 0x1000;
				MainPage = 1;
				MainCursor[1] = 0;
				if (UNMGameInstance* GI = UNMGameInstance::Get(this))
				{
					GI->MainPage = 1;
				}
				EnterCount[MainPage] = 0x88;
				EnterStep[MainPage] = 0x10;
				CutToScreen(ENMFEScreen::Main);
			}
		}
		break;
	case 0x6D:
		St.Layout = 0xB;
		Fade = FMath::Min(Fade + 8, 0xFF);
		if (Fade >= 0xFF && St.MenuStep == 0)
		{
			St.MenuStep = 1;
			const bool bTaken = Story && Story->StartTitleCard();
			UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY the title won: white at update %d, the title card %s"), UpdateCount, bTaken ? TEXT("handed to the scenes") : TEXT("(no scene director bound)"));
			if (!bTaken)
			{
				// nobody plays the card (the director not bound): the menus go on to the Single Play page
				St = FNMStoryUi();
				MenuMatchFlags = 0x1000;
				MainPage = 1;
				MainCursor[1] = 0;
				EnterCount[MainPage] = 0x88;
				EnterStep[MainPage] = 0x10;
				CutToScreen(ENMFEScreen::Main);
			}
		}
		break;
	default:
		St.MenuState = 0;
		break;
	}
}

void ANMFrontEndGameMode::OnStoryEvent(const FNMStoryEventInfo& Info)
{
	if (Info.Event == ENMStoryEvent::SceneStarted && !bTravelling)
	{
		StorySceneStarted();
	}
}

void ANMFrontEndGameMode::StorySceneStarted()
{
	St.MenuState = 0x29;
	St.MenuStep = 0;
	UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY SceneStarted: menu state 0x29 at update %d"), UpdateCount);
}

void ANMFrontEndGameMode::StoryToRules()
{
	// the rules screen shows the set-up's rules, read-only; the menus' slots take its wrestlers
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (!GI)
	{
		return;
	}
	const FNMMatchSetup& S = GI->Setup;
	MenuMatchFlags = S.MatchFlags & ~int32(NMMatchType::Belt);
	Belt = PostBelt = S.Belt;
	SeatedChampion = SeatedPartner = 0;
	StorySelectSlots = 0;
	FMemory::Memzero(SlotId);
	FMemory::Memzero(SlotCostume);
	if (KindMode() == 1)
	{
		EntrantIds.Reset();
		EntrantTypes.Reset();
		for (int32 I = 0; I < S.EntrantRows.Num() && I < MaxSlots; ++I)
		{
			EntrantIds.Add(IdOfRow(S.EntrantRows[I]));
			EntrantTypes.Add(S.EntrantCostumes.IsValidIndex(I) ? S.EntrantCostumes[I] & 3 : 0);
		}
		RumbleCount = SessCount = FMath::Clamp(S.EntrantCount, 4, MaxSlots);
		RumbleSlots = 4;
		SessMatch = 0;
		FMemory::Memzero(TeamSize);
		for (int32 I = 0; I < 4; ++I)
		{
			SlotId[I] = S.WrestlerId[I];
			SlotCostume[I] = S.Costume[I] & 3;
			Controller[I] = S.Controller[I];
		}
	}
	else
	{
		for (int32 M = 0; M < MatchWrestlers(); ++M)
		{
			const int32 Sel = SelectSlotOfMatch(M);
			SlotId[Sel] = S.WrestlerId[M];
			SlotCostume[Sel] = S.Costume[M] & 3;
			Controller[Sel] = S.Controller[M];
		}
		if (IsRefKind())
		{
			SlotId[0] = S.RefId;
			SlotCostume[0] = S.RefCostume & 3;
			Controller[0] = 1;
		}
	}
	CurSlot = NumSlots();
	bPlayerWritten = true;
	FMemory::Memcpy(RuleRecord, S.Rules, sizeof(RuleRecord));
	FMemory::Memcpy(RuleEdit, RuleRecord, sizeof(RuleEdit));
	bRulesLoaded = true;
	RuleRow = 0;
	bStoryRules = true;
	UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY RULES view: chapter %d, flags %X, %s vs %s, rules %s"), S.StoryChapter, MenuMatchFlags, *RowOf(SlotId[0]), *RowOf(SlotId[1]),
		*FNMMatchRules::FromRecord(RuleRecord, S.MatchFlags, FNMMatchRules::RecordBytes).Describe());
}

void ANMFrontEndGameMode::StoryFromMatch(const FNMMatchSetup& S, bool bDecided)
{
	// a decided match that is not a Royal Rumble goes through the post-match screen; otherwise straight on to MatchEnded
	MenuMatchFlags = S.MatchFlags & ~int32(NMMatchType::Belt);
	MainPage = 1;
	if (!bDecided || S.Decision == 0 || KindMode() == 1)
	{
		NextScreen = ENMFEScreen::Story;
		ApplyScreen();
		StoryPostNext();
		return;
	}
	const int32 Shift = IsRefKind() ? 1 : 0;
	for (int32 I = 0; I < MatchWrestlers(); ++I)
	{
		SlotId[I + Shift] = S.WrestlerId[I];
		SlotCostume[I + Shift] = S.Costume[I];
		Controller[I + Shift] = S.Controller[I];
	}
	if (Shift)
	{
		SlotId[0] = S.RefId;
		SlotCostume[0] = S.RefCostume;
		Controller[0] = 1;
	}
	CurSlot = NumSlots();
	PostWinnerTeam = S.WinnerTeam;
	bPostTitleKept = S.bTitleKept;
	PostDecision = S.Decision;
	PostMinutes = S.ResultMinutes;
	PostSeconds = S.ResultSeconds;
	Belt = PostBelt = S.Belt;
	PostWinner = S.Winner;
	PostCursor = 0;
	bPlayerWritten = true;
	NextScreen = ENMFEScreen::PostMatch;
	ApplyScreen();
	FadeState = ENMFEFade::EnterModels;
	UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY post-match: chapter %d, flags %X, decision %X, winner %d"), S.StoryChapter, MenuMatchFlags, PostDecision, PostWinner);
}

void ANMFrontEndGameMode::StoryPostNext()
{
	UNMStorySubsystem* Story = StoryOf(this);
	if (!Story)
	{
		return;
	}
	MenuMatchFlags = int32(NMMatchType::Championship);
	St = FNMStoryUi();
	// (a direct boot's MatchEnded may already have run at the front end's load: the story is past state 5 then)
	const int32 To = Story->GetScreen().State == NMStoryState::Match ? Story->MatchEnded() : 0x17;
	const FNMStoryScreen S = Story->GetScreen();
	UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY after the match: screen 0x%X, state %d, chapter %d, gain %d"), To, S.State, S.Chapter, S.Gain);
	StoryGo(To, Screen != ENMFEScreen::PostMatch);
}

namespace
{
	/** NMFE.Story: opens Championship's screens on the story as it stands. */
	FAutoConsoleCommandWithWorldAndArgs GNMFEStoryCmd(TEXT("NMFE.Story"), TEXT("Front end: Championship's screens on the story as it stands [0x16|0x17|0x15|0x2A]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ANMFrontEndGameMode* GM = World ? World->GetAuthGameMode<ANMFrontEndGameMode>() : nullptr;
			UNMStorySubsystem* Story = World ? UNMStorySubsystem::Get(World) : nullptr;
			if (!GM || !Story)
			{
				return;
			}
			const int32 To = Args.Num() > 0 ? int32(FCString::Strtoi(*Args[0], nullptr, 0)) : (Story->IsStoryActive() ? 0x17 : 0x16);
			GM->ProbeStory(To);
		}));
}

void ANMFrontEndGameMode::ProbeStory(int32 NmScreen)
{
	MenuMatchFlags = int32(NMMatchType::Championship);
	MainPage = 1;
	St = FNMStoryUi();
	UE_LOG(LogNMFEStory, Log, TEXT("NMFESTORY probe: screen 0x%X"), NmScreen);
	StoryGo(NmScreen, true);
}

void UNMFrontEndWidget::PutStoryText(UTexture2D* T, float X, float Y, int32 TextFlags, float Alpha, float MaxW)
{
	// alpha 0xFF placement flags: 0x800 centres x, 0x400 centres y
	if (!T || Alpha <= 0.f)
	{
		return;
	}
	const float W = float(T->GetSizeX()), H = float(T->GetSizeY());
	if (MaxW > 0.f && MaxW < W)
	{
		const float Y0 = (TextFlags & 0x400) ? Y - float(int32(H) / 2) : Y;
		Put(T, X, Y0, X + MaxW, Y0 + H, FLinearColor(1.f, 1.f, 1.f, Alpha));
		return;
	}
	float X0 = X, Y0 = Y;
	if (TextFlags & 0x800) { X0 -= float(int32(W) / 2); }
	if (TextFlags & 0x400) { Y0 -= float(int32(H) / 2); }
	if (TextFlags & 0x100) { X0 -= W; }
	if (TextFlags & 0x200) { Y0 -= H; }
	Put(T, X0, Y0, X0 + W, Y0 + FullTextH(H), FLinearColor(1.f, 1.f, 1.f, Alpha));
}

float UNMFrontEndWidget::StoryTypedWidth(const FString& Text, TCHAR Font, float* OutH)
{
	// the rasteriser's layout: a glyph advances its width - 3, a space the font's own
	const float Space = Font == TEXT('B') ? 13.f : 4.f;
	float W = 0.f, H = 0.f;
	bool bAny = false;
	for (const TCHAR C : Text)
	{
		if (C == TEXT(' '))
		{
			W += Space;
			continue;
		}
		if (UTexture2D* G = Tex(FString::Printf(TEXT("txt_sch_%c_%02X"), Font, int32(C) & 0xFF)))
		{
			W += float(G->GetSizeX()) - 3.f;
			H = FMath::Max(H, float(G->GetSizeY()));
			bAny = true;
		}
	}
	if (OutH)
	{
		*OutH = H > 0.f ? H : (Font == TEXT('B') ? 27.f : 17.f);
	}
	return bAny ? W + 3.f : W;
}

float UNMFrontEndWidget::PutStoryTyped(const FString& Text, TCHAR Font, float X, float Y, int32 TextFlags, float Alpha, float MaxW)
{
	float H = 0.f;
	const float W = StoryTypedWidth(Text, Font, &H);
	float X0 = X, Y0 = Y;
	if (TextFlags & 0x800) { X0 -= float(int32(W) / 2); }
	if (TextFlags & 0x400) { Y0 -= float(int32(H) / 2); }
	if (TextFlags & 0x100) { X0 -= W; }
	if (TextFlags & 0x200) { Y0 -= H; }
	const float SY = MaxW > 0.f ? MaxW / FMath::Max(H, 1.f) : FullTextH(H) / FMath::Max(H, 1.f);
	const float Space = Font == TEXT('B') ? 13.f : 4.f;
	float At = X0;
	for (const TCHAR C : Text)
	{
		if (C == TEXT(' '))
		{
			At += Space;
			continue;
		}
		if (UTexture2D* G = Tex(FString::Printf(TEXT("txt_sch_%c_%02X"), Font, int32(C) & 0xFF)))
		{
			Put(G, At, Y0, At + float(G->GetSizeX()), Y0 + float(G->GetSizeY()) * SY, FLinearColor(1.f, 1.f, 1.f, Alpha));
			At += float(G->GetSizeX()) - 3.f;
		}
	}
	return W;
}

void UNMFrontEndWidget::PutStoryQuad(const FVector2f P[4], const FColor& C, const FBox2f& Clip)
{
	// the lines' layer, a polygon clipped to the map's scissor and laid as a fan of triangles
	TArray<FVector2f> Poly(P, 4);
	const auto ClipEdge = [&](int32 Axis, float Bound, bool bMin)
	{
		TArray<FVector2f> Out;
		for (int32 I = 0; I < Poly.Num(); ++I)
		{
			const FVector2f A = Poly[I], B = Poly[(I + 1) % Poly.Num()];
			const bool bAIn = bMin ? A[Axis] >= Bound : A[Axis] <= Bound;
			const bool bBIn = bMin ? B[Axis] >= Bound : B[Axis] <= Bound;
			if (bAIn)
			{
				Out.Add(A);
			}
			if (bAIn != bBIn)
			{
				const float T = (Bound - A[Axis]) / (B[Axis] - A[Axis]);
				Out.Add(A + (B - A) * T);
			}
		}
		Poly = MoveTemp(Out);
	};
	ClipEdge(0, Clip.Min.X, true);
	ClipEdge(0, Clip.Max.X, false);
	ClipEdge(1, Clip.Min.Y, true);
	ClipEdge(1, Clip.Max.Y, false);
	FColor Col = C;
	Col.A = uint8(FMath::Clamp(float(C.A) * AlphaScale, 0.f, 255.f));
	for (int32 I = 1; I + 1 < Poly.Num(); ++I)
	{
		const FVector2f Tri[4] = { Poly[0], Poly[I], Poly[I + 1], Poly[I + 1] };
		// (the layer's quad is TL, TR, BL, BR: triangles 0-1-3 and 0-3-2)
		const int32 Order[4] = { 0, 1, 3, 2 };
		for (const int32 K : Order)
		{
			FKotrVert V;
			V.Pos = Tri[K];
			V.Color = Col;
			KotrLineVerts.Add(V);
		}
	}
}

void UNMFrontEndWidget::DrawStoryList(const ANMFrontEndGameMode* GM)
{
	PutBand(TEXT("band_tabs"));
	DrawHeader(1, 0x449D);
	DrawMainRows(GM, GM->GetRowsAlpha(ENMFEScreen::Main), false);
	const int32 Alpha = GM->GetRowsAlpha(ENMFEScreen::StoryList);
	if (Alpha <= 0)
	{
		return;
	}
	const FNMStoryUi& S = GM->GetStoryUi();
	const float A = float(Alpha) / 255.f;
	for (int32 I = 0; I < 8; ++I)
	{
		if (S.bRowHidden[I])
		{
			continue;
		}
		const FListItem& It = StoryT().ListItems[I];
		const float X = ItemX(It.X), Y = ItemY(It.Y);
		if (I == S.ListCursor && Alpha == 255 && !S.bRowDim[I])
		{
			const int32 P = GM->GetGlowPulse();
			const float GW = float(40 + int32(float(P) * 1.5f + 3.f)), GH = float(10 + int32(float(P) * 0.5f + 1.f));
			Put(Tex(TEXT("glow_4583")), X - GW * ItemSX, Y - GH * ItemSY, X + GW * ItemSX, Y + GH * ItemSY, Srgb(0, 255, 0));
			Put(File(It.File), X - float(It.HalfW + 6) * ItemSX, Y - 12.f * ItemSY, X + float(It.HalfW + 6) * ItemSX, Y + 12.f * ItemSY, Srgb(255, 144, 0));
		}
		else
		{
			const FLinearColor C = S.bRowDim[I] ? Srgb(128, 128, 128, A * 0.5f) : FLinearColor(1.f, 1.f, 1.f, A);
			Put(File(It.File), X - float(It.HalfW) * ItemSX, Y - 10.f * ItemSY, X + float(It.HalfW) * ItemSX, Y + 10.f * ItemSY, C);
		}
	}
	const int32 Title = S.ListCursor;
	if (Title < 0 || Title > 6)
	{
		return;
	}
	const UNMStorySubsystem* Story = UNMStorySubsystem::Get(GM);
	const int32 Pct = Story ? FMath::Clamp(Story->Completion(Title), 0, 100) : 0;
	UTexture2D* Plate = File(0x458D);
	for (int32 K = 0; K < 2; ++K)
	{
		const float CX = K == 0 ? -65.f : 65.f, CY = 60.f;
		const auto R = [&](float U0, float V0, float U1, float V1, UTexture2D* T, const FLinearColor& C)
		{
			Put(T, ItemX(CX + U0), ItemY(CY + V0), ItemX(CX + U1), ItemY(CY + V1), C);
		};
		const FLinearColor White(1.f, 1.f, 1.f, A);
		PutUV(Plate, ItemX(CX - 60.f), ItemY(CY - 15.f), ItemX(CX - 55.f), ItemY(CY + 15.f), 0.f, 0.f, 4.f / 32.f, 1.f, White);
		PutUV(Plate, ItemX(CX - 55.f), ItemY(CY - 15.f), ItemX(CX + 55.f), ItemY(CY + 15.f), 4.f / 32.f, 0.f, 28.f / 32.f, 1.f, White);
		PutUV(Plate, ItemX(CX + 55.f), ItemY(CY - 15.f), ItemX(CX + 60.f), ItemY(CY + 15.f), 28.f / 32.f, 0.f, 1.f, 1.f, White);
		if (K == 0)
		{
			R(-50.f, -12.f, 50.f, 12.f, File(StoryT().BeltPicture[Title]), White);
			R(-50.f, -20.f, 0.f, -10.f, File(0x4629), White);
		}
		else
		{
			R(-50.f, -5.f, 50.f, 0.f, nullptr, Srgb(0, 0, 255, A * 0.5f));
			if (Pct > 0)
			{
				R(-50.f, -5.f, -50.f + float(Pct), 0.f, nullptr, Srgb(255, 0, 0, A * 0.5f));
			}
			R(-50.f, -20.f, 0.f, -10.f, File(0x462A), White);
			PutFitSpan(Tex(FString::Printf(TEXT("txt_st_pct_%d"), Pct)), ItemX(CX), ItemY(CY), ItemX(CX + 48.f), ItemY(CY + 10.f), 48.f, White);
		}
	}
}

void UNMFrontEndWidget::DrawStory(const ANMFrontEndGameMode* GM)
{
	PutBand(TEXT("band_tabs"));
	DrawHeader(1, 0x449D);
	DrawMainRows(GM, GM->GetRowsAlpha(ENMFEScreen::Main), false);
	const int32 Alpha = GM->GetRowsAlpha(ENMFEScreen::Story);
	const float A = float(Alpha) / 255.f;
	const FNMStoryUi& S = GM->GetStoryUi();
	for (int32 I = 0; I < 2 && Alpha > 0; ++I)
	{
		const int32 Id = GM->StoryItem(I);
		if ((Id >> 8) != 6)
		{
			continue;
		}
		const float BX = ItemX(ButtonU[I]), BY = ItemY(ButtonV);
		if (S.Cursor == I && Alpha == 255)
		{
			const int32 Pulse = GM->GetGlowPulse();
			const float GW = float(40 + int32(float(Pulse) * 1.5f + 3.f)), GH = float(7 + int32(float(Pulse) * 0.5f + 1.f));
			Put(Tex(TEXT("glow_4583")), BX - GW * ItemSX, BY - GH * ItemSY, BX + GW * ItemSX, BY + GH * ItemSY, Srgb(0, 255, 0));
		}
		Put(File(ButtonPlate(Id)), BX - 40.f * ItemSX, BY - 7.f * ItemSY, BX + 40.f * ItemSX, BY + 7.f * ItemSY, FLinearColor(1.f, 1.f, 1.f, A));
		if (const TCHAR* Label = ButtonLabel(Id))
		{
			PutInBox(Tex(Label), BX - 30.f * ItemSX, BY - 6.f * ItemSY, BX + 30.f * ItemSX, BY + 6.f * ItemSY, FLinearColor(1.f, 1.f, 1.f, A));
		}
	}
	if (GM->IsStoryOptionPrompt())
	{
		PutOverlayText(TEXT("txt_kr_option"), 440.f, 208.f, GM->GetPromptAlpha(), true);
	}
}

void UNMFrontEndWidget::DrawStoryOverlay(const ANMFrontEndGameMode* GM)
{
	const int32 F = GM->GetStoryBlack() != 0 ? -GM->GetStoryBlack() : GM->GetFade();
	if (F < 0)
	{
		PutFlat(0.f, 0.f, 480.f, 240.f, FLinearColor(0.f, 0.f, 0.f, float(FMath::Min(-F, 0xFF)) / 255.f), true);
	}
	const int32 White = F > 0 ? FMath::Min(F, 0xFF) : F < -0xFF ? FMath::Min(-0x100 - F, 0xFF) : 0;
	if (White > 0)
	{
		PutFlat(0.f, 0.f, 480.f, 240.f, FLinearColor(1.f, 1.f, 1.f, float(White) / 255.f), true);
	}
	const FNMStoryUi& S = GM->GetStoryUi();
	for (int32 E = 0; E < FNMStoryUi::NumElements; ++E)
	{
		const FNMStoryUi::FElement& El = S.El[E];
		if (El.State == 0)
		{
			continue;
		}
		int32 X = El.X, Y = El.Y, Alpha = El.State & 0xFF;
		if (El.State & 0x100)
		{
			int32 DX = (El.TargetX - El.X) * Alpha, DY = (El.TargetY - El.Y) * Alpha;
			if (DX < 0) { DX += 0xFF; }
			if (DY < 0) { DY += 0xFF; }
			X = El.X + (DX >> 8);
			Y = El.Y + (DY >> 8);
			Alpha = 0xFF;
		}
		else if (El.State > 0xFF)
		{
			Alpha = 0xFF;
		}
		const int32 TextFlags = ((El.Flags & 0x200) << 2) | ((El.Flags & 0x400) ? 0x100 : 0) | ((El.Flags & 0x8000) ? 1 : 0);
		DrawStoryElement(GM, E, float(X), float(Y), TextFlags, Alpha);
	}
	if (White > 0)
	{
		PutFlat(0.f, 0.f, 480.f, 240.f, FLinearColor(1.f, 1.f, 1.f, float(White) / 255.f), true);
	}
}

void UNMFrontEndWidget::DrawStoryElement(const ANMFrontEndGameMode* GM, int32 E, float X, float Y, int32 TextFlags, int32 Alpha)
{
	const UNMStorySubsystem* Story = UNMStorySubsystem::Get(GM);
	if (!Story)
	{
		return;
	}
	const FNMStoryScreen S = Story->GetScreen();
	const FNMStoryBlackboard& BB = Story->GetBlackboard();
	const float A = float(Alpha) / 255.f;
	// a wrestler's name plate: his Character Data's, for the costume (the story screen's art of No Mercy's names)
	const auto Name = [&](const FNMStoryCast& C, const TCHAR* Kind) -> UTexture2D*
	{
		const UNMRosterData* Roster = UNMRosterData::Get();
		const FString Row = C.Row.IsEmpty() ? NMStoryRoster::RowOfId(C.Id) : C.Row;
		const UNMWrestlerData* D = Roster && !Row.IsEmpty() ? Roster->FindWrestler(Row) : nullptr;
		const int32 Type = C.Costume & 3;
		if (!D || !D->Attributes.Costumes.IsValidIndex(Type))
		{
			return nullptr;
		}
		const FNMCostumeStats& Co = D->Attributes.Costumes[Type];
		return (FCString::Strcmp(Kind, TEXT("stshort")) == 0 ? Co.StoryShortNamePlate : Co.StoryNamePlate).LoadSynchronous();
	};
	switch (E)
	{
	case 0:
		PutStoryText(Tex(FString::Printf(TEXT("txt_st_title_%d"), FMath::Clamp(S.Title, 0, 7))), X, Y, TextFlags, A, 240.f - X);
		break;
	case 1:
		PutStoryTyped(FString::Printf(TEXT("Chapter %d"), S.Stage), TEXT('B'), X, Y, TextFlags, A);
		break;
	case 2:
		if (S.Title == 1)
		{
			PutStoryText(Name(BB.Cast(1), TEXT("stname")), X, Y + 24.f, TextFlags, A, 240.f - X);
		}
		PutStoryText(Name(BB.Cast(0), TEXT("stname")), X, Y, TextFlags, A, 240.f - X);
		break;
	case 3:
		DrawStoryMoney(GM, X, Y, (TextFlags & 1) != 0, Alpha);
		break;
	case 6:
	{
		TArray<FString> Lines;
		S.Description.ToString().ParseIntoArray(Lines, TEXT("\n"), false);
		if (Lines.Num() == 0)
		{
			break;
		}
		const UNMStoryDatabase* Data = UNMStoryDatabase::Get();
		const UNMStoryChapterNode* Ch = Data ? Data->FindChapter(S.Chapter) : nullptr;
		const int32 Continues = Ch ? Ch->Match.Continues : 0;
		const float Bottom = Y + 16.f * Lines.Num() + (Continues != 0 ? 24.f : 0.f);
		PutFlat(0.f, Y - 2.f, 479.f, FMath::Min(Bottom + 2.f, 239.f), FLinearColor(0.f, 0.f, 0.f, float(Alpha >> 1) / 255.f));
		float LY = Y;
		for (const FString& Line : Lines)
		{
			// %cNN: the scene cast's slot NN - 1's short name, as the rasteriser expands it; the rest typed
			struct FPiece { UTexture2D* T; float Adv; };
			TArray<FPiece> Pieces;
			float W = 0.f;
			for (int32 I = 0; I < Line.Len(); ++I)
			{
				const TCHAR C = Line[I];
				if (C == TEXT('%') && I + 3 < Line.Len() && Line[I + 1] == TEXT('c') && FChar::IsDigit(Line[I + 2]) && FChar::IsDigit(Line[I + 3]))
				{
					const int32 CastIdx = (Line[I + 2] - TEXT('0')) * 10 + (Line[I + 3] - TEXT('0')) - 1;
					I += 3;
					const FNMStoryCast Cast = Story->GetSceneCast(FMath::Clamp(CastIdx, 0, 7));
					if (UTexture2D* T = Cast.Id != 0 ? Name(Cast, TEXT("stshort")) : nullptr)
					{
						Pieces.Add({ T, float(T->GetSizeX()) - 3.f });
						W += float(T->GetSizeX()) - 3.f;
					}
					continue;
				}
				if (C == TEXT(' '))
				{
					Pieces.Add({ nullptr, 4.f });
					W += 4.f;
					continue;
				}
				if (UTexture2D* G = Tex(FString::Printf(TEXT("txt_sch_M_%02X"), int32(C) & 0xFF)))
				{
					Pieces.Add({ G, float(G->GetSizeX()) - 3.f });
					W += float(G->GetSizeX()) - 3.f;
				}
			}
			W += 3.f;
			float At = X - float(int32(W) / 2);
			for (const FPiece& Pc : Pieces)
			{
				if (Pc.T)
				{
					Put(Pc.T, At, LY, At + float(Pc.T->GetSizeX()), LY + FullTextH(float(Pc.T->GetSizeY())), FLinearColor(1.f, 1.f, 1.f, A));
				}
				At += Pc.Adv;
			}
			LY += 16.f;
		}
		if (Continues != 0)
		{
			const int32 Left = Continues - BB.Retries;
			PutStoryText(Tex(TEXT("txt_st_continues")), X + 64.f, LY + 8.f, 0x100, A);
			PutStoryTyped(FString::FromInt(FMath::Abs(Left)), Left == 0 ? TEXT('Z') : TEXT('S'), X + 72.f, LY + 8.f, 0, A);
		}
		break;
	}
	case 7:
		DrawStoryMap(GM, X - float(GM->GetStoryUi().ScrollX), Y - float(GM->GetStoryUi().ScrollY), Alpha);
		break;
	case 9:
		PutStoryText(Tex(TEXT("txt_st_failed")), X, Y, 0x800, A);
		break;
	case 10:
	{
		PutStoryText(Tex(TEXT("txt_st_retry")), X, Y, 0x100, A);
		PutStoryText(Tex(TEXT("txt_st_left")), X + 8.f, Y + 10.f, 0, A);
		PutStoryTyped(FString::FromInt(FMath::Abs(S.ContinuesLeft)), TEXT('S'), X + 48.f, Y + 10.f, 0, A);
		const float YY = Y + 32.f;
		for (int32 L = 0; L < 2; ++L)
		{
			if (UTexture2D* T = Tex(L == 0 ? TEXT("txt_st_yes") : TEXT("txt_st_no")))
			{
				Put(T, X, YY + 24.f * L, X + float(T->GetSizeX()), YY + 24.f * L + float(T->GetSizeY()), FLinearColor(1.f, 1.f, 1.f, A));
			}
		}
		if (UTexture2D* C = Tex(TEXT("txt_st_cursor")))
		{
			const float CY = YY + 24.f * float(S.Cursor & 1);
			Put(C, X - 24.f, CY, X - 24.f + float(C->GetSizeX()), CY + float(C->GetSizeY()), FLinearColor(1.f, 1.f, 1.f, A));
		}
		break;
	}
	case 11:
		if (UTexture2D* T = Tex(TEXT("txt_st_gameover")))
		{
			float W = float(T->GetSizeX() * 0x200 / 0x100), H = float(T->GetSizeY() * 0x200 / 0x100);
			float X0 = X - float(int32(W) / 2), Y0 = Y - float(int32(H) / 2);
			if (W >= 384.f)
			{
				X0 = 48.f;
				W = 384.f;
			}
			Put(T, X0, Y0, X0 + W, Y0 + H, FLinearColor(1.f, 1.f, 1.f, A));
		}
		break;
	case 12:
	{
		PutFlat(0.f, 0.f, 479.f, 239.f, FLinearColor(0.f, 0.f, 0.f, float(Alpha >> 1) / 255.f), true);
		PutStoryText(Tex(TEXT("txt_st_ow_0")), X, Y, 0xC00, A);
		PutStoryText(Tex(TEXT("txt_st_ow_1")), X, Y + 24.f, 0xC00, A);
		const float YY = Y + 44.f;
		for (int32 L = 0; L < 2; ++L)
		{
			if (UTexture2D* T = Tex(L == 0 ? TEXT("txt_st_yes") : TEXT("txt_st_no")))
			{
				Put(T, X, YY + 24.f * L, X + float(T->GetSizeX()), YY + 24.f * L + float(T->GetSizeY()), FLinearColor(1.f, 1.f, 1.f, A));
			}
		}
		if (UTexture2D* C = Tex(TEXT("txt_st_cursor")))
		{
			const float CY = YY + 24.f * float(S.Cursor & 1);
			Put(C, X - 24.f, CY, X - 24.f + float(C->GetSizeX()), CY + float(C->GetSizeY()), FLinearColor(1.f, 1.f, 1.f, A));
		}
		break;
	}
	default:
		// 4 and 5 (the chapter card's "Chapter n" and title) are the opening scene's chapter card; 8 draws nothing
		break;
	}
}

void UNMFrontEndWidget::DrawStoryMoney(const ANMFrontEndGameMode* GM, float X, float Y, bool bWide, int32 Alpha)
{
	const UNMStorySubsystem* Story = UNMStorySubsystem::Get(GM);
	if (!Story)
	{
		return;
	}
	const FNMStoryScreen S = Story->GetScreen();
	const float A = float(Alpha) / 255.f;
	Put(File(0x1D9), X, Y, X + (bWide ? 72.f : 48.f), Y + (bWide ? 48.f : 32.f), FLinearColor(1.f, 1.f, 1.f, A));
	const float NX = X + (bWide ? 84.f : 56.f), NY = Y + (bWide ? 8.f : 4.f);
	PutStoryTyped(FString::FromInt(FMath::Abs(S.Earnings)), TEXT('B'), NX, NY, 0, A, bWide ? 40.f : 24.f);
	if (bWide && S.Gain != -1)
	{
		PutStoryTyped(FString::FromInt(FMath::Abs(S.DisplayStart)), TEXT('B'), NX, NY - 64.f, 0, A, 27.f);
		PutStoryTyped(FString::FromInt(FMath::Abs(S.Gain)), TEXT('B'), NX, NY - 40.f, 0, A, 27.f);
		PutStoryText(Tex(TEXT("txt_st_plus")), NX - 8.f, NY - 40.f, 0x100, A);
	}
}

void UNMFrontEndWidget::DrawStoryMap(const ANMFrontEndGameMode* GM, float X, float Y, int32 Alpha)
{
	const UNMStorySubsystem* Story = UNMStorySubsystem::Get(GM);
	const UNMStoryDatabase* Data = UNMStoryDatabase::Get();
	const UNMStoryGraph* T = Story && Data ? Data->GetTitle(Story->GetBlackboard().Title) : nullptr;
	if (!T)
	{
		return;
	}
	const FNMStoryBlackboard& BB = Story->GetBlackboard();
	const FNMStoryUi& U = GM->GetStoryUi();
	const int32 B1 = -(Alpha * 0xE0 / 0xFF), B2 = -(Alpha * 0x20 / 0xFF);
	UTexture2D* Bar = Tex(TEXT("st_mapbar"));
	Put(Bar, float(B1 + 0x1DC), 55.f, float(B1 + 0x1E0), 195.f);
	Put(Bar, float(B2 + 0x1E0), 55.f, float(B2 + 0x1E4), 195.f);
	const FBox2f Clip(FVector2f(float(B1 + 0x1E0), 57.f), FVector2f(float(B2 + 0x1E0), 193.f));
	const float A = float(Alpha) / 255.f;
	for (int32 K = 0; K < 9; ++K)
	{
		const int32 PB = BB.Record.Path[K];
		if (PB == 0xFF)
		{
			continue;
		}
		const float X0 = X - 16.f * float(U.StageCount[K] - 1) + 32.f * float(PB >> 4) + 16.f;
		const float X1 = X - 16.f * float(U.StageCount[K + 1] - 1) + 32.f * float(PB & 0xF) + 16.f;
		const float Y0 = Y + 16.f + 32.f * K, Y1 = Y0 + 16.f;
		const float Deg = float(int32(FMath::RoundToInt(FMath::RadiansToDegrees(FMath::Atan2(Y1 - Y0, X1 - X0)) * 4096.f / 360.f) * 360) >> 12);
		const float R1 = FMath::DegreesToRadians(Deg - 90.f), R2 = FMath::DegreesToRadians(Deg + 90.f);
		const float C1 = float(int32(2.f * FMath::Cos(R1))), S1 = float(int32(2.f * FMath::Sin(R1)));
		const float C2 = float(int32(2.f * FMath::Cos(R2))), S2 = float(int32(2.f * FMath::Sin(R2)));
		const FVector2f Q[4] = { FVector2f(X0 + C1, Y0 + S1), FVector2f(X0 + C2, Y0 + S2), FVector2f(X1 + C2, Y1 + S2), FVector2f(X1 + C1, Y1 + S1) };
		PutStoryQuad(Q, FColor(255, 255, 255, uint8(Alpha)), Clip);
	}
	UTexture2D* Tiles = File(0x1DB);
	const UNMGameInstance* GI = UNMGameInstance::Get(GM);
	const UNMSaveGame* Save = GI ? const_cast<UNMGameInstance*>(GI)->GetSave() : nullptr;
	for (int32 K = 0; K < 10; ++K)
	{
		const int32 N = U.StageCount[K];
		if (N == 0)
		{
			break;
		}
		for (int32 I = 0; I < N; ++I)
		{
			const int32 Chapter = T->ChapterAt(K, I);
			const int32 Tile = Chapter == BB.Record.Chapter ? 8 : (BB.Record.Path[K] != 0xFF && I == (BB.Record.Path[K] >> 4)) ? 0x18
				: (Save && Save->IsChapterSeen(Chapter)) ? 0x10 : 0;
			if (Tile == 0)
			{
				continue;
			}
			float NX0 = X - 16.f * float(N - 1) + 32.f * I, NY0 = Y + 32.f * K, NX1 = NX0 + 32.f, NY1 = NY0 + 16.f;
			float U0 = 0.f, U1 = 1.f, V0 = float(Tile) / 32.f, V1 = float(Tile + 8) / 32.f;
			const auto Cut = [](float& P0, float& P1, float& T0, float& T1, float Lo, float Hi)
			{
				const float Q0 = P0, L = P1 - P0, S0 = T0, SL = T1 - T0;
				P0 = FMath::Max(P0, Lo);
				P1 = FMath::Min(P1, Hi);
				T0 = S0 + SL * (P0 - Q0) / L;
				T1 = S0 + SL * (P1 - Q0) / L;
			};
			if (NX1 <= Clip.Min.X || NX0 >= Clip.Max.X || NY1 <= Clip.Min.Y || NY0 >= Clip.Max.Y)
			{
				continue;
			}
			Cut(NX0, NX1, U0, U1, Clip.Min.X, Clip.Max.X);
			Cut(NY0, NY1, V0, V1, Clip.Min.Y, Clip.Max.Y);
			PutUV(Tiles, NX0, NY0, NX1, NY1, U0, V0, U1, V1, FLinearColor(1.f, 1.f, 1.f, A));
		}
	}
}

