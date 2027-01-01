// No Mercy's screens before Superstar Select: the title, the main menu, arena select and Options. Docs/PRJAKI_Menus.md

#include "Fonts/FontMeasure.h"
#include "FrontEnd/NMMenuScreensData.h"
#include "Core/NMTableAsset.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "FrontEnd/NMFrontEnd.h"

#include "Arena/NMArena.h"
#include "Core/NMGameInstance.h"
#include "FrontEnd/NMMovie.h"
#include "UI/NMPauseMenu.h"
#include "Story/NMStorySubsystem.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"
#include "Core/NMPaths.h"
#include "FrontEnd/NMMenuRoomData.h"
#include "UI/NMBitmapFont.h"
#include "Match/NMMatchPlayerController.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMFEMenu, Log, All);

namespace
{
	struct FNMRoomMove { int32 From = 0, To = 0, First = 0, Count = 0; };
	struct FRoomTables
	{
		FVector Eye[4] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };
		TArray<FVector> Samples;
		TArray<FNMRoomMove> Moves;
	};
	FVector Single(const FVector& V) { return FVector(float(V.X), float(V.Y), float(V.Z)); }
	const FRoomTables& Room()
	{
		static TNMTableCache<FRoomTables> Cache;
		return Cache.Get([](FRoomTables& T)
		{
			const UNMMenuRoomData* D = UNMMenuRoomData::Get();
			if (!D)
			{
				return;
			}
			for (int32 V = 0; V < 4; ++V)
			{
				T.Eye[V] = Single(D->Eye(ENMMenuRoomView(V)));
			}
			for (const FNMMenuRoomMove& M : D->Moves)
			{
				T.Moves.Add({ int32(M.From), int32(M.To), T.Samples.Num(), M.Path.Num() });
				for (const FVector& P : M.Path)
				{
					T.Samples.Add(Single(P));
				}
			}
		});
	}
	constexpr int32 KUp = 0x800, KDown = 0x400, KLeft = 0x200, KRight = 0x100;
	constexpr int32 KA = int32(ENMButton::A), KStart = int32(ENMButton::Start);
	constexpr int32 KBack = int32(ENMButton::CDown) | int32(ENMButton::B);

	inline float MenuX(float U) { return 240.f + 1.2f * U; }
	inline float MenuY(float V) { return 122.f + 1.0714f * (V - 17.75f); }

	inline FLinearColor Srgb(uint8 R, uint8 G, uint8 B, float A = 1.f)
	{
		FLinearColor L(FColor(R, G, B));
		L.A = A;
		return L;
	}

	// No Mercy's item space: the menu items are 3D quads seen by the room's camera (vertical FOV 33).
	constexpr float ItemSX = 1.5949f, ItemSY = 1.0633f;
	inline float ItemX(float U) { return 240.f + ItemSX * (U + 1.f); }
	inline float ItemY(float V) { return 120.f + ItemSY * (V - 15.8f); }

	struct FMainItem { int16 Y; int16 File; int16 HalfW; bool bEnabled; int16 ConfirmSfx; };
	struct FMenusTTables
	{
		FMainItem MainItems[3][7] = {};
		int32 MainCount[3] = {};
		float VpwArenaV[NMArena::VpwRows] = {};
		int32 Breath[16] = {};
		int32 OptionCounts[8] = {};
		float Stack[3][4] = {};
	};
	const FMenusTTables& MenusT()
	{
		static TNMTableCache<FMenusTTables> Cache;
		return Cache.Get([](FMenusTTables& T)
		{
			const UNMMenuScreensData& D = UNMMenuScreensData::Get();
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Files = [](const TArray<TSoftObjectPtr<UTexture2D>>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = UNMMenuScreensData::FileOf(L[I]); } };
			const auto Rect = [](const FNMMenuRect& R, int32* Out) { Out[0] = R.Left; Out[1] = R.Top; Out[2] = R.Right; Out[3] = R.Bottom; };
			(void)Ints; (void)Floats; (void)Files; (void)Rect;
			for (int32 P = 0; P < 3 && P < D.MainMenuPages.Num(); ++P)
			{
				const TArray<FNMMainMenuItem>& L = D.MainMenuPages[P].Items;
				T.MainCount[P] = FMath::Min(L.Num(), 7);
				for (int32 I = 0; I < 7 && I < L.Num(); ++I)
				{
					T.MainItems[P][I] = { int16(L[I].Y), int16(UNMMenuScreensData::FileOf(L[I].Label)), int16(L[I].HalfWidth), L[I].bEnabled, int16(L[I].ConfirmSound) };
				}
			}
			Floats(D.Vpw2ArenaRows, T.VpwArenaV, NMArena::VpwRows);
			Ints(D.CursorBreath, T.Breath, 16);
			Ints(D.OptionChoices, T.OptionCounts, 8);
			for (int32 I = 0; I < 3 && I < D.PageNames.Num(); ++I) { Floats(D.PageNames[I].Values, T.Stack[I], 4); }
		});
	}
	// -NMFEAllRows: the cursor stops on every row, as in No Mercy
	inline bool MainEnabled(int32 PageIndex, int32 Row)
	{
		static const bool bAll = FParse::Param(FCommandLine::Get(), TEXT("NMFEAllRows"));
		return bAll || (MenusT().MainItems[PageIndex][Row].bEnabled && !(MenusT().MainItems[PageIndex][Row].File == 0x448E && ANMFrontEndGameMode::bChampionshipLocked));
	}
	const int32 PageNext[3] = { 1, 2, 0 };   // D_80147F50
	const int32 PagePrev[3] = { 2, 0, 1 };   // D_80147F44

	constexpr int32 NmArenaRows = NMArena::NmRows;
	constexpr int32 VpwArenaRows = NMArena::VpwRows;
	inline int32 ArenaRowCount(int32 Cat) { return NMArena::Categories[FMath::Clamp(Cat, 0, NMArena::NumCategories - 1)].NumRows; }
	inline bool ArenaEnabled(int32 Cat, int32 Row) { return NMArena::GameOfCategory(Cat) == ENMGame::NoMercy ? Row == 0 : (Row >= 0 && Row < ArenaRowCount(Cat)); }
	inline int32 FirstArenaRow(int32 Cat) { return 0; }
	inline int32 ArenaIdOfRow(int32 Cat, int32 Row) { return NMArena::ArenaOfRow(Cat, Row); }
	inline int32 NextArenaCategory(int32 Cat, bool bRight)
	{
		const int32 N = ANMFrontEndGameMode::ArenaCategories;
		return (Cat + (bRight ? 1 : N - 1)) % N;
	}
	inline float VpwArenaX(float U) { return 241.6f + 1.6f * U; }
	inline float VpwArenaBarY(float V) { return 120.f + (V - 14.f) * 1.06609f; }
	inline float VpwArenaFocusY(float V) { return 103.156f + 1.06609f * V; }
	// 28 apart, not VPW2's 30, so the sixth row's breathing cursor stays on screen

	// the port's eighth option, the Royal Rumble's entrant camera, squeezes the rows to 14 apart
	constexpr int32 OptionRows = 8;
	constexpr int32 OptionControllerRow = OptionRows;
	constexpr int32 OptionGraphicsRow = OptionRows + 1;
	constexpr float OptionTop = -34.f, OptionStep = 14.f, OptionControllerY = 78.f;
	// the Options and Controls rows cross-fade as NM's lists do
	constexpr int32 ControlsFade = 7;
}

void ANMFrontEndGameMode::StepTitle(const FMenuPad& P)
{
	// everything loads under the title, shaders included: PRESS START appears, and works, once it has, so no later screen waits on anything
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	bPressShown = false;
	if (GI && !GI->IsEverythingLoaded())
	{
		return;
	}
	if (!bLoadLogged)
	{
		bLoadLogged = true;
		UE_LOG(LogNMFEMenu, Log, TEXT("NMFE everything loaded at update %d"), UpdateCount);
	}
	switch (TitleState)
	{
	case 0:
		if (Fade != 0 || TitleFade.Alpha != 255)
		{
			return;
		}
		bPressShown = true;
		if (bPressUp)
		{
			if (++PressCount > 40) { PressCount = 40; bPressUp = false; }
		}
		else if (--PressCount < 1)
		{
			PressCount = 1;
			bPressUp = true;
		}
		if (P.Pressed & (KA | KStart))
		{
			Sfx(0x417);
			TitleState = 0x46;
			TitleTimer = 0;
			UE_LOG(LogNMFEMenu, Log, TEXT("NMFE title: start at update %d"), UpdateCount);
		}
		return;
	case 0x46:
		if (++TitleTimer == 1)
		{
			Sfx(0x40C);
		}
		TitleDim = FMath::Min(8 * TitleTimer, 120);
		if (TitleTimer >= 15)
		{
			TitleState = 0x47;
			TitleTimer = 0;
		}
		return;
	case 0x47:
		// No Mercy shows its Rumble Pak message here; the port loads the saved data instead and goes on by itself
		if (++TitleTimer == 1)
		{
			// the worker may still be reading the file: the step holds here
			UNMGameInstance* SaveGI = UNMGameInstance::Get(this);
			if (SaveGI && !SaveGI->LoadSave(false))
			{
				TitleTimer = 0;
				bMessageAsked = true;
			}
		}
		else
		{
			bMessageAsked = true;
			if (TitleTimer >= 2 + 7 + 12)
			{
				TitleState = 0x4F;
				TitleTimer = 0;
			}
		}
		return;
	case 0x4F:
		if (++TitleTimer == 1)
		{
			Sfx(0x414);
		}
		TitleDim = FMath::Max(0, 128 - 8 * TitleTimer);
		if (TitleTimer >= 17)
		{
			TitleState = 0;
			TitleTimer = 0;
			TitleDim = 0;
			CutToScreen(ENMFEScreen::Main);
		}
		return;
	default:
		TitleState = 0;
		return;
	}
}

bool ANMFrontEndGameMode::MenuInputOpen() const
{
	if (Screen != ENMFEScreen::Main && Screen != ENMFEScreen::Options && !IsTab(Screen) && Screen != ENMFEScreen::Bracket && Screen != ENMFEScreen::Card
		&& Screen != ENMFEScreen::Keyboard && Screen != ENMFEScreen::StoryList && Screen != ENMFEScreen::Story)
	{
		return true;
	}
	return FadeState == ENMFEFade::None && !IsRoomMoving() && FadeOf(Screen).Alpha == 255 && EnterCount[EnterIndex()] == 0;
}

void ANMFrontEndGameMode::StepItemFade(FItemFade& F, bool bCurrent)
{
	// the speed is reset on arrival only, so a fade cut short starts faster (No Mercy's quirk)
	const int32 Target = bCurrent ? 255 : 0;
	if (F.Alpha == Target)
	{
		F.Speed = 0;
		if (!bCurrent)
		{
			F.Rise = 0;
		}
		return;
	}
	F.Speed += 8;
	const int32 D = F.Speed * 3 / 2;
	if (bCurrent)
	{
		F.Alpha = FMath::Min(255, F.Alpha + D);
		++F.Rise;
	}
	else
	{
		F.Alpha = FMath::Max(0, F.Alpha - D);
		F.Rise = 0;
	}
	if (F.Alpha == Target)
	{
		F.Speed = 0;
	}
}

void ANMFrontEndGameMode::StartBurst(int32 PageIndex, int32 Row, bool bDown)
{
	for (FLineBurst& B : Bursts)
	{
		if (B.T == 0)
		{
			B.T = -1;
			B.Page = PageIndex;
			B.Row = Row;
			B.bDown = bDown;
			for (int32& S : B.Speed)
			{
				S = FMath::RandRange(10, 24);
			}
			return;
		}
	}
}

void ANMFrontEndGameMode::StepMenuAnim()
{
	const bool bMoving = IsRoomMoving();
	const bool bTitleLeft = TitleState == 0x4F && TitleTimer >= 16;
	struct FList { FItemFade* F; bool bCurrent; };
	const FList Lists[14] = { { &TitleFade, Screen == ENMFEScreen::Title && !bTitleLeft }, { &MainFade, Screen == ENMFEScreen::Main },
		{ &StoryListFade, Screen == ENMFEScreen::StoryList }, { &StoryFade, Screen == ENMFEScreen::Story },
		{ &ArenaFade, Screen == ENMFEScreen::Arena }, { &OptionsFade, Screen == ENMFEScreen::Options }, { &MatchFade, Screen == ENMFEScreen::Match },
		{ &PlayerFade, Screen == ENMFEScreen::Player }, { &RulesFade, Screen == ENMFEScreen::Rules }, { &BeltFade, Screen == ENMFEScreen::Belt },
		{ &NumberFade, Screen == ENMFEScreen::Number }, { &BracketFade, Screen == ENMFEScreen::Bracket && KotrEndTimer < 0 },
		{ &CardFade, Screen == ENMFEScreen::Card }, { &KeyboardFade, Screen == ENMFEScreen::Keyboard } };
	for (const FList& L : Lists)
	{
		if (bMoving)
		{
			L.F->Alpha = 0;
			L.F->Rise = 0;
		}
		else
		{
			StepItemFade(*L.F, L.bCurrent);
		}
	}
	const bool bMenu = Screen == ENMFEScreen::Main || Screen == ENMFEScreen::Options || IsTab(Screen) || Screen == ENMFEScreen::Bracket || Screen == ENMFEScreen::Card
		|| Screen == ENMFEScreen::Keyboard || Screen == ENMFEScreen::StoryList || Screen == ENMFEScreen::Story;
	if (bMenu && !bMoving)
	{
		// the enter counter is only a lock: input from the 17th update of a first visit, the 7th on later ones
		const int32 I = EnterIndex();
		const FItemFade& F = FadeOf(Screen);
		if ((F.Rise >= 2 || F.Alpha == 255) && (EnterCount[I] > 0 || EnterStep[I] > 0))
		{
			EnterCount[I] -= EnterStep[I];
			EnterStep[I] -= 1;
			if (EnterCount[I] < 1)
			{
				EnterCount[I] = 0;
				EnterStep[I] = 0;
			}
		}
	}
	bInputOpen = MenuInputOpen();
	const auto Overlay = [](int32& Shown, int32& Stored, bool bAsked)
	{
		Shown = bAsked ? FMath::Min(0xFF, Stored + 0x40) : Stored;
		Stored = FMath::Max(0, Shown - 0x20);
	};
	static int32 MessageStored = 0, PromptStored = 0;
	Overlay(MessageAlpha, MessageStored, bMessageAsked);
	Overlay(PromptAlpha, PromptStored, bPromptAsked);
	// the glow's pulse only moves on updates a highlighted row is drawn
	const bool bHighlight = !bMoving && ((Screen == ENMFEScreen::Main && MainFade.Alpha == 255 && MainEnabled(MainPage, MainCursor[MainPage]))
		|| (IsTab(Screen) && Screen != ENMFEScreen::Arena && Screen != ENMFEScreen::Number && FadeOf(Screen).Alpha == 255)
		|| (Screen == ENMFEScreen::Teams && FadeState == ENMFEFade::None) || (Screen == ENMFEScreen::Result && ResultRows >= 10)
		|| (Screen == ENMFEScreen::Bracket && BracketFade.Alpha == 255) || (Screen == ENMFEScreen::Options && bKotrOptions && KotrOptionsCursor >= 0)
		|| (Screen == ENMFEScreen::Options && bPpvOptions && PpvOptionsCursor >= 0) || ((Screen == ENMFEScreen::Card || Screen == ENMFEScreen::Keyboard) && FadeOf(Screen).Alpha == 255)
		|| (Screen == ENMFEScreen::Matchup && bPpvRows) || (Screen == ENMFEScreen::StoryList && StoryListFade.Alpha == 255)
		|| (Screen == ENMFEScreen::Story && StoryFade.Alpha == 255 && (StoryItem(St.Cursor) >> 8) == 6));
	if (bHighlight)
	{
		if (bGlowUp)
		{
			if (++GlowPulse > 10) { GlowPulse = 10; bGlowUp = false; }
		}
		else if (--GlowPulse < 1)
		{
			GlowPulse = 0;
			bGlowUp = true;
		}
	}
	for (FLineBurst& B : Bursts)
	{
		if (B.T == 0)
		{
			continue;
		}
		if (Screen != ENMFEScreen::Main || bMoving || B.Page != MainPage)
		{
			B.T = 0;
		}
		else if (B.T < 0)
		{
			B.T = 1;
		}
		else if (++B.T > 10)
		{
			B.T = 0;
		}
	}
}

void ANMFrontEndGameMode::StepMain(const FMenuPad& P)
{
	if (!bInputOpen)
	{
		return;
	}
	bPromptAsked = true;
	const int32 Dirs = P.Repeat & (KUp | KDown);
	if (P.Repeat & (KLeft | int32(ENMButton::L) | KRight | int32(ENMButton::R)))
	{
		RoomPendingFrom = MainPage;
		MainPage = (P.Repeat & (KRight | int32(ENMButton::R))) ? PageNext[MainPage] : PagePrev[MainPage];
		RoomPendingTo = MainPage;
		bRoomEntrance = false;
		int32& NewCursor = MainCursor[MainPage];
		NewCursor = 0;
		for (int32 I = 0; I < MenusT().MainCount[MainPage]; ++I)
		{
			if (MainEnabled(MainPage, I))
			{
				NewCursor = I;
				break;
			}
		}
		bPromptAsked = false;
		if (UNMGameInstance* GI = UNMGameInstance::Get(this))
		{
			GI->MainPage = MainPage;
		}
		Sfx(0x40A);
		return;
	}
	int32& C = MainCursor[MainPage];
	const FMainItem& Item = MenusT().MainItems[MainPage][C];
	if (Dirs)
	{
		const int32 N = MenusT().MainCount[MainPage], Step = (Dirs & KUp) ? -1 : 1;
		for (int32 D = 1; D <= N; ++D)
		{
			const int32 T = (C + Step * D + N * D) % N;
			if (MainEnabled(MainPage, T))
			{
				if (T != C)
				{
					C = T;
					Sfx(0x401);
					StartBurst(MainPage, C, Step > 0);
				}
				break;
			}
		}
	}
	if ((P.Pressed & (KA | KStart)) && Item.bEnabled && MainEnabled(MainPage, C))
	{
		// the screen changes on this update: no flash, no black
		Sfx(Item.ConfirmSfx);
		bPromptAsked = false;
		if (Item.File == 0x448E)
		{
			EnterStory();
		}
		else if (Item.File == 0x4489)
		{
			EnterPpv();
		}
		else if (Item.File == 0x4487 || Item.File == 0x448C || Item.File == 0x448B || Item.File == 0x4488 || Item.File == 0x4492 || Item.File == 0x448A)
		{
			EnterMode(Item.File == 0x4488 ? 0x4000 : Item.File == 0x448C ? 0x101000 : Item.File == 0x448B ? 0x81400 : Item.File == 0x4492 ? 0x8001000
				: Item.File == 0x448A ? 0x10001000 : 0x1000);
		}
		else
		{
			if (const UNMGameInstance* GI = UNMGameInstance::Get(this))
			{
				const FNMOptions& O = GI->Options;
				const int32 V[OptionRows] = { O.Difficulty, O.Attitude, O.Replay, O.Camera, O.Sound, O.Music, O.Bgm, O.EntrantCamera };
				FMemory::Memcpy(OptionEdit, V, sizeof(V));
			}
			OptionRow = 0;
			CutToScreen(ENMFEScreen::Options);
		}
	}
}

void ANMFrontEndGameMode::StepArena(const FMenuPad& P)
{
	if (WmFly > 0)
	{
		if (WmFly > WmFlyUpdates)
		{
			if (FadeState == ENMFEFade::None && DialogState == 0)
			{
				WmFly = 0;
			}
			return;
		}
		if (++WmFly > WmFlyUpdates)
		{
			CommitArenaTab();
			if (bWmFlyToSelect)
			{
				GoToSelect(ENMFEScreen::Arena);
			}
			else
			{
				BuildRulesTab();
				GoTab(ENMFEScreen::Rules, 0x402);
			}
		}
		return;
	}
	if (!bInputOpen)
	{
		return;
	}
	if (GetMenuMode() == 2)
	{
		if (P.Repeat & KBack)
		{
			TabToMain();
			return;
		}
		if (P.Repeat & (KLeft | KRight))
		{
			ArenaCategory = NextArenaCategory(ArenaCategory, (P.Repeat & KRight) != 0);
			ArenaRow = FirstArenaRow(ArenaCategory);
			ArenaRowAt = UpdateCount;
			Sfx(0x407);
			return;
		}
		const int32 PpvDirs = P.Repeat & (KUp | KDown);
		if (PpvDirs)
		{
			const int32 N = ArenaRowCount(ArenaCategory);
			const int32 Step = (PpvDirs & KUp) ? -1 : 1;
			for (int32 D = 1; D <= N; ++D)
			{
				const int32 T = (ArenaRow + Step * D + N * D) % N;
				if (ArenaEnabled(ArenaCategory, T))
				{
					if (T != ArenaRow)
					{
						ArenaRow = T;
						ArenaRowAt = UpdateCount;
						Sfx(0x401);
					}
					break;
				}
			}
		}
		if (P.Pressed & KA)
		{
			PpvStoreArena();
		}
		return;
	}
	bPromptAsked = true;
	if (P.Repeat & KBack)
	{
		TabToMain();
		return;
	}
	if (P.Repeat & int32(ENMButton::L))
	{
		CommitArenaTab();
		if (GetMenuMode() == 3)
		{
			BuildKotrNumber();
			GoTab(ENMFEScreen::Number, 0x407);
			return;
		}
		BuildPlayerTab();
		GoTab(ENMFEScreen::Player, 0x407);
		return;
	}
	if (P.Repeat & int32(ENMButton::R))
	{
		CommitArenaTab();
		BuildRulesTab();
		GoTab(ENMFEScreen::Rules, 0x407);
		return;
	}
	if (P.Repeat & (KLeft | KRight))
	{
		ArenaCategory = NextArenaCategory(ArenaCategory, (P.Repeat & KRight) != 0);
		ArenaRow = FirstArenaRow(ArenaCategory);
		ArenaRowAt = UpdateCount;
		Sfx(0x407);
		UE_LOG(LogNMFEMenu, Log, TEXT("NMFE arena category %d"), ArenaCategory);
		return;
	}
	const int32 Dirs = P.Repeat & (KUp | KDown);
	if (Dirs)
	{
		const int32 N = ArenaRowCount(ArenaCategory);
		const int32 Step = (Dirs & KUp) ? -1 : 1;
		for (int32 D = 1; D <= N; ++D)
		{
			const int32 T = (ArenaRow + Step * D + N * D) % N;
			if (ArenaEnabled(ArenaCategory, T))
			{
				if (T != ArenaRow)
				{
					ArenaRow = T;
					ArenaRowAt = UpdateCount;
					Sfx(0x401);
					UE_LOG(LogNMFEMenu, Log, TEXT("NMFE arena row %d (id %d)"), ArenaRow, ArenaIdOfRow(ArenaCategory, ArenaRow));
				}
				break;
			}
		}
	}
	if (GetArenaGame() == ENMGame::WM2000 && (P.Pressed & (KStart | KA)))
	{
		WmFly = 1;
		bWmFlyToSelect = (P.Pressed & KStart) != 0;
		Sfx(0x402);
		UE_LOG(LogNMFEMenu, Log, TEXT("NMFE arena fly: row %d (id %d)"), ArenaRow, ArenaIdNow());
		return;
	}
	if (P.Pressed & KStart)
	{
		CommitArenaTab();
		GoToSelect(ENMFEScreen::Arena);
	}
	else if (P.Pressed & KA)
	{
		CommitArenaTab();
		BuildRulesTab();
		GoTab(ENMFEScreen::Rules, 0x402);
	}
}

int32 ANMFrontEndGameMode::ArenaIdNow() const
{
	return ArenaIdOfRow(ArenaCategory, ArenaRow);
}

void ANMFrontEndGameMode::StepOptions(const FMenuPad& P)
{
	// edits a copy: Start commits, B drops. The last two, Controller and Graphics side by side, open their own rows over the same screen
	if (!bInputOpen)
	{
		return;
	}
	if (bControls || UpdateCount - ControlsAt < ControlsFade)
	{
		if (bControls)
		{
			StepControls(P);
		}
		return;
	}
	if (bGraphics || UpdateCount - GraphicsAt < ControlsFade)
	{
		if (bGraphics)
		{
			StepGraphics(P);
		}
		return;
	}
	if (P.Pressed & (KStart | KBack))
	{
		if (P.Pressed & KStart)
		{
			CommitOptions();
		}
		bControlsCopied = false;
		Sfx((P.Pressed & KStart) ? 0x413 : 0x403);
		EnterCount[MainPage] = 0x88;
		EnterStep[MainPage] = 0x10;
		CutToScreen(ENMFEScreen::Main);
		return;
	}
	if (OptionRow >= OptionControllerRow)
	{
		if (P.Pressed & KA)
		{
			if (OptionRow == OptionControllerRow)
			{
				EnterControls(true);
			}
			else
			{
				EnterGraphics(true);
			}
			return;
		}
		if (P.Repeat & (KLeft | KRight))
		{
			OptionRow = OptionRow == OptionControllerRow ? OptionGraphicsRow : OptionControllerRow;
			Sfx(0x401);
			return;
		}
	}
	else if (P.Repeat & (KLeft | KRight))
	{
		const int32 N = MenusT().OptionCounts[OptionRow];
		OptionEdit[OptionRow] = (OptionEdit[OptionRow] + ((P.Repeat & KRight) ? 1 : N - 1)) % N;
		Sfx(0x405);
	}
	if (P.Repeat & KUp)
	{
		OptionRow = (FMath::Min(OptionRow, OptionControllerRow) + OptionRows) % (OptionRows + 1);
		Sfx(0x401);
	}
	else if ((P.Repeat & KDown) || (P.Pressed & KA))
	{
		OptionRow = (FMath::Min(OptionRow, OptionControllerRow) + 1) % (OptionRows + 1);
		Sfx(0x401);
	}
}

float ANMFrontEndGameMode::GetControlsBlend() const
{
	const float T = FMath::Clamp(float(UpdateCount - ControlsAt) / ControlsFade, 0.f, 1.f);
	return bControls ? T : 1.f - T;
}

bool ANMFrontEndGameMode::IsLayoutConnected(int32 Layout) const
{
	return Layout <= 1 || (Layout <= PadsConnected && UGameplayStatics::GetPlayerController(this, Layout - 1) != nullptr);
}

TArray<int32> ANMFrontEndGameMode::ControlsColumnRows(int32 Column)
{
	TArray<int32> Out;
	if (const UNMControlsData* Data = UNMControlsData::Get())
	{
		for (int32 I = 0; I < Data->Rows.Num(); ++I)
		{
			if (Data->Rows[I].Column == Column)
			{
				Out.Add(I);
			}
		}
	}
	return Out;
}

void ANMFrontEndGameMode::EnterControls(bool bEnter)
{
	if (bEnter && !bControlsCopied)
	{
		const UNMGameInstance* GI = UNMGameInstance::Get(this);
		ControlsEdit = GI ? GI->Options.Controls : TArray<FNMControlLayout>();
		ControlsEdit.SetNum(NMControls::NumLayouts);
		bControlsCopied = true;
	}
	bControls = bEnter;
	bControlsWait = false;
	ControlsAt = UpdateCount;
	ControlsRow = -1;
	ControlsColumn = 0;
	Sfx(bEnter ? 0x402 : 0x403);
	UE_LOG(LogNMFEMenu, Log, TEXT("NMFE controls %s"), bEnter ? TEXT("open") : TEXT("closed"));
}

void ANMFrontEndGameMode::StepControls(const FMenuPad& P)
{
	const UNMControlsData* Data = UNMControlsData::Get();
	if (!Data)
	{
		EnterControls(false);
		return;
	}
	const int32 Layout = ControlsLayout;
	const TArray<int32> Column = ControlsColumnRows(ControlsColumn);
	const auto Selectable = [&](int32 R) { return Column.IsValidIndex(R) && NMControls::CanChange(Data->Rows[Column[R]], Layout); };
	ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(this, FMath::Max(Layout - 1, 0)));
	if (bControlsWait)
	{
		const TArray<FKey> Keys = PC ? PC->TakePressedKeys() : TArray<FKey>();
		const bool bCancel = Keys.ContainsByPredicate([&](const FKey& K) { return Data->ReservedKeys.Contains(K) && K.IsGamepadKey() == NMControls::IsGamepadLayout(Layout); });
		if (!PC || bCancel || UpdateCount - ControlsWaitAt > int32(Data->WaitSeconds * NM::FrameRate))
		{
			bControlsWait = false;
			Sfx(0x403);
			UE_LOG(LogNMFEMenu, Log, TEXT("NMFE controls: no key taken%s"), bCancel ? TEXT(" (cancelled)") : TEXT(""));
			return;
		}
		const FKey* Key = Keys.FindByPredicate([Layout](const FKey& K) { return NMControls::Accepts(Layout, K); });
		if (Key && Selectable(ControlsRow))
		{
			const FNMControlRow& Row = Data->Rows[Column[ControlsRow]];
			NMControls::SetKey(ControlsEdit, Layout, Row, *Key);
			bControlsWait = false;
			Sfx(0x405);
			UE_LOG(LogNMFEMenu, Log, TEXT("NMFE controls: layout %d %s = %s"), Layout, *Row.Action.ToString(), *Key->GetFName().ToString());
		}
		return;
	}
	if (P.Pressed & (KStart | KBack))
	{
		EnterControls(false);
		return;
	}
	const auto FirstFrom = [&](int32 From, int32 Step) -> int32
	{
		for (int32 R = From; R >= 0 && R < Column.Num(); R += Step)
		{
			if (Selectable(R))
			{
				return R;
			}
		}
		return INDEX_NONE;
	};
	if (P.Repeat & (KUp | KDown))
	{
		const bool bDown = (P.Repeat & KDown) != 0;
		int32 Next;
		if (ControlsRow == -1)
		{
			Next = bDown ? FirstFrom(0, 1) : -2;
			Next = Next == INDEX_NONE ? -2 : Next;
		}
		else if (ControlsRow == -2)
		{
			Next = bDown ? -1 : FirstFrom(Column.Num() - 1, -1);
			Next = Next == INDEX_NONE ? -1 : Next;
		}
		else
		{
			Next = FirstFrom(ControlsRow + (bDown ? 1 : -1), bDown ? 1 : -1);
			Next = Next == INDEX_NONE ? (bDown ? -2 : -1) : Next;
		}
		ControlsRow = Next;
		Sfx(0x401);
		return;
	}
	if (P.Repeat & (KLeft | KRight))
	{
		const bool bRight = (P.Repeat & KRight) != 0;
		if (ControlsRow == -1)
		{
			ControlsLayout = (ControlsLayout + (bRight ? 1 : NMControls::NumLayouts - 1)) % NMControls::NumLayouts;
			Sfx(0x405);
			UE_LOG(LogNMFEMenu, Log, TEXT("NMFE controls: layout %d"), ControlsLayout);
		}
		else if (ControlsRow >= 0)
		{
			const int32 Other = bRight ? 1 : 0;
			if (Other != ControlsColumn)
			{
				const TArray<int32> To = ControlsColumnRows(Other);
				int32 Pick = INDEX_NONE;
				for (int32 D = 0; D < To.Num() && Pick == INDEX_NONE; ++D)
				{
					for (const int32 R : { ControlsRow - D, ControlsRow + D })
					{
						if (To.IsValidIndex(R) && NMControls::CanChange(Data->Rows[To[R]], Layout))
						{
							Pick = R;
							break;
						}
					}
				}
				if (Pick != INDEX_NONE)
				{
					ControlsColumn = Other;
					ControlsRow = Pick;
					Sfx(0x401);
				}
			}
		}
		return;
	}
	if (P.Pressed & KA)
	{
		if (ControlsRow == -2)
		{
			NMControls::ResetLayout(ControlsEdit, Layout);
			Sfx(0x405);
			UE_LOG(LogNMFEMenu, Log, TEXT("NMFE controls: layout %d back to its defaults"), Layout);
		}
		else if (ControlsRow >= 0 && Selectable(ControlsRow))
		{
			if (!IsLayoutConnected(Layout))
			{
				Sfx(0x403);
				return;
			}
			bControlsWait = true;
			ControlsWaitAt = UpdateCount;
			if (PC)
			{
				// the press that opened the wait is not the answer
				PC->TakePressedKeys();
			}
			Sfx(0x402);
		}
	}
}

float ANMFrontEndGameMode::GetGraphicsBlend() const
{
	const float T = FMath::Clamp(float(UpdateCount - GraphicsAt) / ControlsFade, 0.f, 1.f);
	return bGraphics ? T : 1.f - T;
}

int32 ANMFrontEndGameMode::GetGraphicsKeepSeconds() const
{
	return GraphicsKeepUntil > 0. ? FMath::Max(0, FMath::CeilToInt32(GraphicsKeepUntil - FPlatformTime::Seconds())) : -1;
}

TArray<int32> ANMFrontEndGameMode::GraphicsColumnRows(int32 Column)
{
	TArray<int32> Out;
	if (const UNMGraphicsData* Data = UNMGraphicsData::Get())
	{
		for (int32 I = 0; I < Data->Rows.Num(); ++I)
		{
			if (Data->Rows[I].Column == Column)
			{
				Out.Add(I);
			}
		}
	}
	return Out;
}

void ANMFrontEndGameMode::EnterGraphics(bool bEnter)
{
	const UNMGameUserSettings* Settings = UNMGameUserSettings::Get();
	if (bEnter && (!Settings || !UNMGraphicsData::Get()))
	{
		Sfx(0x403);
		return;
	}
	if (bEnter)
	{
		GraphicsEdit = GraphicsWas = Settings->Read();
	}
	bGraphics = bEnter;
	GraphicsAt = UpdateCount;
	GraphicsRow = GraphicsColumn = 0;
	GraphicsKeepUntil = 0.;
	Sfx(bEnter ? 0x402 : 0x403);
	UE_LOG(LogNMFEMenu, Log, TEXT("NMFE graphics %s"), bEnter ? TEXT("open") : TEXT("closed"));
}

void ANMFrontEndGameMode::ApplyGraphics()
{
	UNMGameUserSettings* Settings = UNMGameUserSettings::Get();
	const UNMGraphicsData* Data = UNMGraphicsData::Get();
	if (!Settings || !Data)
	{
		return;
	}
	Sfx(0x413);
	if (Settings->ApplyEdit(GraphicsEdit))
	{
		GraphicsKeepUntil = FPlatformTime::Seconds() + Data->KeepSeconds;
		GraphicsKeepChoice = 0;
	}
	GraphicsWas = GraphicsEdit;
}

void ANMFrontEndGameMode::StepGraphics(const FMenuPad& P)
{
	const UNMGraphicsData* Data = UNMGraphicsData::Get();
	UNMGameUserSettings* Settings = UNMGameUserSettings::Get();
	if (!Data || !Settings)
	{
		EnterGraphics(false);
		return;
	}
	if (GraphicsKeepUntil > 0.)
	{
		const bool bLate = FPlatformTime::Seconds() >= GraphicsKeepUntil;
		const bool bAnswer = (P.Pressed & (KA | KStart)) != 0;
		if (bLate || (P.Pressed & KBack) || bAnswer)
		{
			const bool bKeep = !bLate && bAnswer && GraphicsKeepChoice == 0;
			if (bKeep)
			{
				Settings->KeepDisplay();
			}
			else
			{
				Settings->RevertDisplay();
			}
			GraphicsKeepUntil = 0.;
			GraphicsEdit = GraphicsWas = Settings->Read();
			Sfx(bKeep ? 0x402 : 0x403);
		}
		else if (P.Repeat & (KLeft | KRight))
		{
			GraphicsKeepChoice ^= 1;
			Sfx(0x401);
		}
		return;
	}
	if (P.Pressed & KBack)
	{
		EnterGraphics(false);
		return;
	}
	if (P.Pressed & KStart)
	{
		ApplyGraphics();
		return;
	}
	const TArray<int32> Column = GraphicsColumnRows(GraphicsColumn);
	const auto Selectable = [&](const TArray<int32>& Of, int32 R) { return Of.IsValidIndex(R) && NMGraphics::CanChange(Data->Rows[Of[R]], GraphicsEdit); };
	if (P.Repeat & (KUp | KDown))
	{
		// the rows, then the buttons under them, round and round
		const int32 Step = (P.Repeat & KDown) ? 1 : -1;
		const int32 N = Column.Num() + 1;
		int32 At = GraphicsRow < 0 ? Column.Num() : GraphicsRow;
		do
		{
			At = (At + Step + N) % N;
		}
		while (At < Column.Num() && !Selectable(Column, At));
		GraphicsRow = At == Column.Num() ? -1 : At;
		Sfx(0x401);
		return;
	}
	if (GraphicsRow < 0)
	{
		if (P.Repeat & (KLeft | KRight))
		{
			GraphicsColumn ^= 1;
			Sfx(0x401);
		}
		else if (P.Pressed & KA)
		{
			if (GraphicsColumn == 0)
			{
				ApplyGraphics();
			}
			else
			{
				GraphicsEdit = Settings->Defaults();
				Sfx(0x405);
				UE_LOG(LogNMFEMenu, Log, TEXT("NMFE graphics: the defaults, not applied yet"));
			}
		}
		return;
	}
	if ((P.Repeat & (KLeft | KRight)) && Selectable(Column, GraphicsRow))
	{
		const FNMGraphicsRow& Row = Data->Rows[Column[GraphicsRow]];
		NMGraphics::Cycle(Row, GraphicsEdit, (P.Repeat & KRight) != 0);
		Sfx(0x405);
		UE_LOG(LogNMFEMenu, Log, TEXT("NMFE graphics: %s = %s"), *Row.Label, *NMGraphics::NameOf(Row, GraphicsEdit));
	}
	else if (P.Pressed & KA)
	{
		// left and right change the value, so A crosses to the other column
		const TArray<int32> Other = GraphicsColumnRows(GraphicsColumn ^ 1);
		int32 To = FMath::Min(GraphicsRow, Other.Num() - 1);
		while (To >= 0 && !Selectable(Other, To))
		{
			--To;
		}
		if (To >= 0)
		{
			GraphicsColumn ^= 1;
			GraphicsRow = To;
			Sfx(0x401);
		}
	}
}

void ANMFrontEndGameMode::CommitOptions()
{
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (!GI)
	{
		return;
	}
	FNMOptions& O = GI->Options;
	O.Difficulty = OptionEdit[0];
	O.Attitude = OptionEdit[1];
	O.Replay = OptionEdit[2];
	O.Camera = OptionEdit[3];
	O.Sound = OptionEdit[4];
	O.Music = OptionEdit[5];
	O.Bgm = OptionEdit[6];
	O.EntrantCamera = OptionEdit[7];
	if (bControlsCopied)
	{
		O.Controls = ControlsEdit;
	}
	GI->ApplyOptions();
	GI->WriteSave();
	MusicPlaying = -1;   // UpdateMusic starts it again at the new volume
	UE_LOG(LogNMFEMenu, Log, TEXT("NMFE options: difficulty %d attitude %d replay %d camera %d sound %d music %d bgm %d entrant camera %d"), O.Difficulty, O.Attitude, O.Replay, O.Camera,
		O.Sound, O.Music, O.Bgm, O.EntrantCamera);
}

void ANMFrontEndGameMode::UpdateMusic()
{
	int32 Want = Screen == ENMFEScreen::Title ? 0 : Screen == ENMFEScreen::Main || (Screen == ENMFEScreen::Options && !bKotrOptions && !bPpvOptions) ? 14 : 16;
	if (GetMenuMode() == 8 && Screen != ENMFEScreen::Main && Screen != ENMFEScreen::Title)
	{
		const UNMStorySubsystem* Story = UNMStorySubsystem::Get(this);
		Want = St.MenuState == 0x2A ? 10 : St.MenuState == 0x6D ? 0 : Screen == ENMFEScreen::Story && Story ? Story->GetScreen().Music : 0xF;
	}
	if (Want != MusicPlaying && FadeState != ENMFEFade::ToMatch)
	{
		StartMusic(Want);
	}
}

void ANMFrontEndGameMode::SetupRoom()
{
	// the room, unlit, in its own place in the world: the wrestlers' stage is at the origin
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	const FString Path = NMPaths::MenuRoom;
	if (!FPlatformProperties::RequiresCookedData())
	{
		Registry.ScanPathsSynchronous({ Path });
	}
	TArray<FAssetData> Assets;
	Registry.GetAssetsByPath(FName(*Path), Assets, true);
	UStaticMeshComponent* Tv = nullptr;
	for (const FAssetData& A : Assets)
	{
		if (A.IsInstanceOf(UStaticMesh::StaticClass()))
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Stage);
			C->SetupAttachment(Stage->GetRootComponent());
			C->SetStaticMesh(Cast<UStaticMesh>(A.GetAsset()));
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetVisibility(false);
			C->RegisterComponent();
			RoomParts.Add(C);
			if (A.AssetName == TEXT("TV_Screen"))
			{
				Tv = C;
			}
		}
	}
	// the TV's 49 steps at 2 updates each, as a movie. Without the file it keeps the glb's frame 0
	TvMovie = UNMMovie::Open(this, TEXT("NM_MenuTV"), true);
	if (Tv && Tv->GetMaterial(0) && TvMovie)
	{
		UMaterialInstanceDynamic* TvMat = UMaterialInstanceDynamic::Create(Tv->GetMaterial(0), this);
		TvMat->SetTextureParameterValue(TEXT("BaseColorTexture"), TvMovie->GetTexture());
		Tv->SetMaterial(0, TvMat);
	}
	UE_LOG(LogNMFEMenu, Log, TEXT("NMFE room: %d parts, TV movie %d"), RoomParts.Num(), TvMovie ? 1 : 0);

	// position and tilt on the parent, the spin on the child, because the spin comes first
	const FString BuildingPath = NMPaths::ArenaSelectBuildings;
	static const TCHAR* const BuildingFolders[4] = { TEXT("Budokan"), TEXT("Dome"), TEXT("Korakuen"), TEXT("Stadium") };
	if (!FPlatformProperties::RequiresCookedData())
	{
		Registry.ScanPathsSynchronous({ BuildingPath });
	}
	USceneComponent* Tilt = NewObject<USceneComponent>(Stage);
	Tilt->SetupAttachment(Stage->GetRootComponent());
	Tilt->SetRelativeLocationAndRotation(FVector(-260.4f, 924.3f, -169.5f), FRotator(0.f, 0.f, -7.5f));
	Tilt->RegisterComponent();
	BuildingSpin = NewObject<USceneComponent>(Stage);
	BuildingSpin->SetupAttachment(Tilt);
	BuildingSpin->SetRelativeScale3D(FVector(0.6f));
	BuildingSpin->RegisterComponent();
	TArray<FAssetData> BuildingAssets;
	Registry.GetAssetsByPath(FName(*BuildingPath), BuildingAssets, true);
	for (const FAssetData& A : BuildingAssets)
	{
		if (A.IsInstanceOf(UStaticMesh::StaticClass()))
		{
			// the glb import nests it a level or two further down
			FString Rel = A.PackagePath.ToString().Mid(BuildingPath.Len() + 1), Folder;
			if (!Rel.Split(TEXT("/"), &Folder, nullptr))
			{
				Folder = Rel;
			}
			int32 Row = -1;
			for (int32 R = 0; R < UE_ARRAY_COUNT(BuildingFolders); ++R)
			{
				if (Folder == BuildingFolders[R])
				{
					Row = R;
				}
			}
			if (Row < 0)
			{
				continue;
			}
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Stage);
			C->SetupAttachment(BuildingSpin);
			C->SetStaticMesh(Cast<UStaticMesh>(A.GetAsset()));
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetVisibility(false);
			C->RegisterComponent();
			BuildingParts.Add(C);
			BuildingRow.Add(Row);
		}
	}
	int32 PerRow[4] = { 0, 0, 0, 0 };
	for (const int32 R : BuildingRow)
	{
		++PerRow[R];
	}
	UE_LOG(LogNMFEMenu, Log, TEXT("NMFE arena select buildings: %d parts (Budokan %d, Dome %d, Korakuen %d, Stadium %d)"), BuildingParts.Num(), PerRow[0], PerRow[1], PerRow[2], PerRow[3]);
}

void ANMFrontEndGameMode::StartRoomMove(int32 From, int32 To)
{
	RoomView = To;
	RoomMove = -1;
	RoomPendingFrom = RoomPendingTo = -1;
	bRoomEntrance = From == 3 || To == 3;
	const TArray<FNMRoomMove>& Moves = Room().Moves;
	for (int32 I = 0; I < Moves.Num(); ++I)
	{
		if (Moves[I].From == From && Moves[I].To == To)
		{
			RoomMove = I;
			RoomStep = 0;
			break;
		}
	}
	UE_LOG(LogNMFEMenu, Log, TEXT("NMFE room move %d -> %d (%d)"), From, To, RoomMove);
}

void ANMFrontEndGameMode::StepRoom()
{
	if (RoomPendingTo >= 0)
	{
		StartRoomMove(RoomPendingFrom, RoomPendingTo);
	}
	else if (RoomMove >= 0 && (!Room().Moves.IsValidIndex(RoomMove) || ++RoomStep >= Room().Moves[RoomMove].Count - 1))
	{
		RoomMove = -1;
	}
	if (BuildingSpin)
	{
		BuildingSpin->SetRelativeRotation(FRotator(0.f, -0.1f * float(UpdateCount), 0.f));
	}
}

FVector ANMFrontEndGameMode::RoomEyeNow() const
{
	const FRoomTables& T = Room();
	if (RoomMove < 0 || !T.Moves.IsValidIndex(RoomMove))
	{
		return T.Eye[FMath::Clamp(RoomView, 0, 3)];
	}
	const FNMRoomMove& M = T.Moves[RoomMove];
	const FVector& A = T.Samples[M.First + FMath::Clamp(RoomStep, 0, M.Count - 1)];
	const FVector& B = T.Samples[M.First + FMath::Clamp(RoomStep + 1, 0, M.Count - 1)];
	return FMath::Lerp(A, B, RoomAlpha);
}

void ANMFrontEndGameMode::UpdateRoom()
{
	const bool bRoom = RoomParts.Num() > 0 && (Screen == ENMFEScreen::Main || Screen == ENMFEScreen::Options || (IsTab(Screen) && !IsArenaVpw() && !IsArenaRevenge() && !IsArenaWm2k())
		|| Screen == ENMFEScreen::Teams
		|| Screen == ENMFEScreen::StoryList || Screen == ENMFEScreen::Story)
		&& !IsPpvBackdrop();
	const int32 BuildingWant = !IsArenaVpw() ? -1 : ArenaRow >= 0 && ArenaRow < 4 ? ArenaRow : 2;
	if (BuildingWant != BuildingShownRow)
	{
		BuildingShownRow = BuildingWant;
		for (int32 I = 0; I < BuildingParts.Num(); ++I)
		{
			BuildingParts[I]->SetVisibility(BuildingRow[I] == BuildingWant);
		}
	}
	if (bRoom != bRoomShown)
	{
		bRoomShown = bRoom;
		for (UStaticMeshComponent* C : RoomParts)
		{
			C->SetVisibility(bRoom);
		}
		if (TvMovie)
		{
			TvMovie->SetPaused(!bRoom);
		}
	}
	if (Backdrop)
	{
		Backdrop->SetVisibility(!bRoom);
	}
}

void UNMFrontEndWidget::PutBand(const TCHAR* Name)
{
	// the bands are 4:3; their edge columns reach out to a wider viewport
	const float Side = OffsetX / FMath::Max(ScaleX, 0.001f);
	if (Side > 0.f)
	{
		Put(Tex(FString(Name) + TEXT("_l")), -Side, 0.f, 0.f, 240.f);
		Put(Tex(FString(Name) + TEXT("_r")), 480.f, 0.f, 480.f + Side, 240.f);
	}
	Put(Tex(Name), 0.f, 0.f, 480.f, 240.f);
}

int32 UNMFrontEndWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const ANMFrontEndGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMFrontEndGameMode>() : nullptr;
	const UNMGameInstance* GI = GM ? UNMGameInstance::Get(GM) : nullptr;
	if (!GI || GM->GetScreen() != ENMFEScreen::Title || GI->IsEverythingLoaded())
	{
		return LayerId;
	}
	const FVector2D Size = FVector2D(AllottedGeometry.GetLocalSize());
	const float S = Size.Y / 240.f;
	const float Progress = GI->GetLoadProgress();
	if (!LoadFont)
	{
		return LayerId;
	}

	static const TCHAR Chars[] = TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789,/()%. ");
	static const uint8 Cells[][3] = {
		{60, 48, 7}, {70, 48, 7}, {80, 48, 7}, {90, 48, 7}, {100, 48, 7}, {110, 48, 7}, {120, 48, 7}, {130, 48, 7}, {140, 48, 5}, {150, 48, 5},
		{0, 64, 7}, {10, 64, 7}, {20, 64, 10}, {30, 64, 7}, {40, 64, 7}, {50, 64, 7}, {60, 64, 7}, {70, 64, 7}, {80, 64, 7}, {90, 64, 7},
		{100, 64, 7}, {110, 64, 7}, {120, 64, 10}, {130, 64, 7}, {140, 64, 7}, {150, 64, 7}, {120, 32, 7}, {130, 32, 5}, {140, 32, 7}, {150, 32, 7},
		{0, 48, 8}, {10, 48, 7}, {20, 48, 7}, {30, 48, 7}, {40, 48, 7}, {50, 48, 7}, {30, 0, 4}, {130, 0, 7}, {20, 16, 6}, {30, 16, 6},
		{20, 32, 10}, {40, 0, 6}, {0, 0, 7} };
	constexpr int32 NumChars = UE_ARRAY_COUNT(Chars) - 1;
	if (LoadGlyphs.Num() != NumChars)
	{
		LoadGlyphs.SetNum(NumChars);
		for (int32 I = 0; I < NumChars; ++I)
		{
			FSlateBrush& B = LoadGlyphs[I];
			B.SetResourceObject(LoadFont);
			B.ImageSize = FVector2D(10.f, 16.f);
			// half a texel inside the cell, or the filtered edge picks up the next cell
			B.SetUVRegion(FBox2f(FVector2f((Cells[I][0] + 0.5f) / 160.f, (Cells[I][1] + 0.5f) / 112.f), FVector2f((Cells[I][0] + 9.5f) / 160.f, (Cells[I][1] + 15.5f) / 112.f)));
		}
	}
	const UNMGameInstance::FLoadStatus St = GI->GetLoadStatus();
	auto Grouped = [](int32 N)
	{
		FString Out = FString::FromInt(FMath::Max(0, N));
		for (int32 I = Out.Len() - 3; I > 0; I -= 3)
		{
			Out.InsertAt(I, TEXT(','));
		}
		return Out;
	};
	const FString Stage = St.bShaders ? TEXT("PREPARING SHADERS ") : TEXT("LOADING ");
	const int32 Pct = St.Total > 0 ? FMath::FloorToInt(100.f * float(St.Done) / float(St.Total)) : FMath::FloorToInt(Progress * 100.f);
	const FString Count = St.Total > 0 ? FString::Printf(TEXT("%s / %s (%d%%)"), *Grouped(St.Done), *Grouped(St.Total), Pct) : FString::Printf(TEXT("(%d%%)"), Pct);
	const float GX = 0.95f * 1.3f * S, GY = 0.6f * 1.3f * S;
	const FString Line = Stage + Count;
	float Width = 0.f;
	for (const TCHAR C : Line)
	{
		const TCHAR* At = FCString::Strchr(Chars, C);
		Width += (At ? Cells[At - Chars][2] : 7) * GX;
	}
	const float Shadow = FMath::Max(1.f, 0.7f * S);
	float X = Size.X - 18.f * S - Width;
	const float Y = Size.Y - 16.f * S - 15.f * GY;
	for (int32 I = 0; I < Line.Len(); ++I)
	{
		const TCHAR* At = FCString::Strchr(Chars, Line[I]);
		if (!At || Line[I] == TEXT(' '))
		{
			X += 7.f * GX;
			continue;
		}
		const int32 G = int32(At - Chars);
		const FLinearColor Tint = I < Stage.Len() ? FLinearColor(1.f, 1.f, 1.f) : FLinearColor(0.62f, 0.62f, 0.62f);
		const FVector2f Cell(9.f * GX, 15.f * GY);
		const FVector2f At2(X + 0.5f * GX, Y + 0.5f * GY);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 4, AllottedGeometry.ToPaintGeometry(Cell, FSlateLayoutTransform(At2 + FVector2f(Shadow, Shadow))),
			&LoadGlyphs[G], ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, 0.7f));
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 5, AllottedGeometry.ToPaintGeometry(Cell, FSlateLayoutTransform(At2)),
			&LoadGlyphs[G], ESlateDrawEffect::None, Tint);
		X += Cells[G][2] * GX;
	}
	return LayerId + 5;
}

void UNMFrontEndWidget::DrawTitle(const ANMFrontEndGameMode* GM)
{
	PutFlat(0.f, 0.f, 480.f, 240.f, FLinearColor::Black, true);
	if (const int32 A = GM->GetRowsAlpha(ENMFEScreen::Title))
	{
		Put(File(0x458A), 11.9f, 3.7f, 471.3f, 233.3f, FLinearColor(1.f, 1.f, 1.f, float(A) / 255.f));
	}
	// Start: the black dims the logo to 47 %; it is drawn under the overlay texts, so the message is not dimmed
	if (const int32 D = GM->GetTitleDim())
	{
		PutFlat(0.f, 0.f, 480.f, 240.f, FLinearColor(0.f, 0.f, 0.f, float(D) / 255.f), true);
	}
	if (const int32 P = GM->GetPressStartAlpha())
	{
		Put(File(0x458B), 170.f, 180.f, 310.f, 203.f, FLinearColor(1.f, 1.f, 1.f, float(P) / 255.f));
	}
	PutOverlayText(TEXT("txt_save_load"), 240.f, 110.f - 8.5f, GM->GetMessageAlpha(), false);
}

void UNMFrontEndWidget::DrawHeader(int32 Page, int32 SubFile)
{
	Put(File(0x4493 + Page), 45.f, 8.f, 173.f, 39.f);
	if (SubFile != 0)
	{
		UTexture2D* Sub = File(SubFile);
		Put(Sub, 178.f, 18.f, Sub && Sub->GetSizeX() >= 128 ? 305.f : 273.f, 33.f);
	}
}

void UNMFrontEndWidget::DrawPageStack(const ANMFrontEndGameMode* GM)
{
	const bool bDim = GM->IsStackDimmed();
	const float Half = 128.f / 255.f;
	const int32 Page = GM->GetMainPage();
	for (int32 I = 0; I < 3; ++I)
	{
		Put(File(0x4493 + I), MenusT().Stack[I][0], MenusT().Stack[I][1], MenusT().Stack[I][2], MenusT().Stack[I][3], FLinearColor(1.f, 1.f, 1.f, !bDim && I == Page ? 1.f : Half));
	}
	Put(File(0x45AD), 232.f, 185.f, 257.f, 205.f, FLinearColor(1.f, 1.f, 1.f, bDim ? Half : 1.f));
	Put(File(0x45AC), 413.f, 155.f, 438.f, 175.f, FLinearColor(1.f, 1.f, 1.f, bDim ? Half : 1.f));
}

void UNMFrontEndWidget::DrawMainRows(const ANMFrontEndGameMode* GM, int32 Alpha, bool bLive)
{
	if (Alpha <= 0)
	{
		return;
	}
	const int32 Page = GM->GetMainPage();
	const float X = ItemX(-80.f);
	const int32 Focus = GM->GetMainCursor();
	const float A = float(Alpha) / 255.f;
	for (int32 I = 0; I < MenusT().MainCount[Page]; ++I)
	{
		const FMainItem& It = MenusT().MainItems[Page][I];
		const float Y = ItemY(float(It.Y));
		if (bLive && I == Focus && MainEnabled(Page, I) && Alpha == 255)
		{
			const int32 P = GM->GetGlowPulse();
			const float GW = float(40 + int32(float(P) * 1.5f + 3.f)), GH = float(10 + int32(float(P) * 0.5f + 1.f));
			Put(Tex(TEXT("glow_4583")), X - GW * ItemSX, Y - GH * ItemSY, X + GW * ItemSX, Y + GH * ItemSY, Srgb(0, 255, 0));
			Put(File(It.File), X - float(It.HalfW + 6) * ItemSX, Y - 12.f * ItemSY, X + float(It.HalfW + 6) * ItemSX, Y + 12.f * ItemSY, Srgb(255, 144, 0));
		}
		else
		{
			const FLinearColor C = MainEnabled(Page, I) ? FLinearColor(1.f, 1.f, 1.f, A) : Srgb(128, 128, 128, A * 0.5f);
			Put(File(It.File), X - float(It.HalfW) * ItemSX, Y - 10.f * ItemSY, X + float(It.HalfW) * ItemSX, Y + 10.f * ItemSY, C);
		}
	}
	if (!bLive)
	{
		return;
	}
	for (int32 K = 0; K < ANMFrontEndGameMode::NumBursts; ++K)
	{
		const ANMFrontEndGameMode::FLineBurst& B = GM->GetBurst(K);
		if (B.T <= 0 || B.Page != Page || B.Row >= MenusT().MainCount[Page])
		{
			continue;
		}
		const float Y = ItemY(float(MenusT().MainItems[Page][B.Row].Y));
		const FLinearColor C = Srgb(0x3F, 0xFF, 0x3F, float(255 - 16 * (B.T - 1)) / 255.f);
		const int32 H = B.T / 2;
		const auto Line = [&](float U0, float V0, float U1, float V1)
		{
			PutFlat(X + U0 * ItemSX, Y + V0 * ItemSY, X + U1 * ItemSX, Y + V1 * ItemSY, C);
		};
		const float LTop = float((B.Speed[0] * 7 / 10) * H), LBottom = float((B.Speed[2] * 7 / 10) * H);
		const float MRight = float((B.Speed[1] * 3 / 10) * B.T), MLeft = float((B.Speed[3] * 3 / 10) * B.T);
		if (LTop > 0.f) { Line(-LTop, -11.f, LTop, -10.f); }
		if (LBottom > 0.f) { Line(-LBottom, 10.f, LBottom, 11.f); }
		Line(40.f, B.bDown ? -MRight : 0.f, 41.f, B.bDown ? 0.f : MRight);
		Line(-41.f, B.bDown ? -MLeft : 0.f, -40.f, B.bDown ? 0.f : MLeft);
	}
}

void UNMFrontEndWidget::DrawMain(const ANMFrontEndGameMode* GM)
{
	const auto Prompt = [&]() { PutOverlayText(TEXT("txt_instructions"), 440.f, 208.f, GM->GetPromptAlpha(), true); };
	if (GM->IsRoomMoving())
	{
		if (GM->IsStackDimmed())
		{
			DrawPageStack(GM);
		}
		Prompt();
		return;
	}
	PutBand(TEXT("band_main"));
	DrawHeader(GM->GetMainPage(), 0);
	DrawPageStack(GM);
	static const ENMFEScreen Tabs[6] = { ENMFEScreen::Match, ENMFEScreen::Player, ENMFEScreen::Arena, ENMFEScreen::Rules, ENMFEScreen::Belt, ENMFEScreen::Number };
	for (const ENMFEScreen S : Tabs)
	{
		DrawTabRows(GM, S, GM->GetRowsAlpha(S), false);
	}
	if (const int32 A = GM->GetRowsAlpha(ENMFEScreen::Options))
	{
		AlphaScale = float(A) / 255.f;
		DrawOptionsRows(GM);
	}
	AlphaScale = 1.f;
	DrawMainRows(GM, GM->GetRowsAlpha(ENMFEScreen::Main), true);
	Prompt();
}

bool ANMFrontEndGameMode::IsVpwCard() const
{
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	// (a Royal Rumble, a tag kind, a triple threat and a handicap keep NM's matchup in every arena: VPW2's card is for two)
	return (Screen == ENMFEScreen::Matchup || Screen == ENMFEScreen::PostMatch) && KindMode() != 1 && !IsTagKind() && !IsThreeWayKind() && GI && NMArena::IsVpw2Venue(GI->LastArena);
}

void UNMFrontEndWidget::DrawMatchupVpw(const ANMFrontEndGameMode* GM)
{
	PutPlain(Tex(GM->IsCageKind() ? TEXT("txt_cage_match") : TEXT("txt_single_match")), 240.f, 55.f, 180.f, 17.f);
	if (!GM->ArePpvRowsUp())
	{
		// (a Pay Per View card's PLAYER rows stand from y 70 while they are up, so the rule line waits for them)
		PutPlain(Tex(TEXT("txt_card_rule")), 240.f, 77.f, 210.f, 17.f);
	}
	static const float NameX[2] = { 126.f, 353.f };
	static const float NameY[2] = { 128.f, 191.f };
	for (int32 I = 0; I < 2; ++I)
	{
		PutPlain(Tex(FString::Printf(TEXT("txt_vsname_%d_%d"), GM->GetSlotId(I), GM->GetSlotCostume(I))), NameX[I], NameY[I], 180.f, 24.f);
	}
	if ((GM->GetUpdateCount() & 31) < 22)
	{
		const int32 Ctrl = GM->GetSlotController(0);
		Put(Tex(Ctrl == 2 ? TEXT("vp_card_2p") : TEXT("vp_card_1p")), 107.f, 150.f, 149.f, 170.f);
	}
	Put(Tex(TEXT("vp_card_vs")), 217.f, 149.f, 262.f, 171.f);
}

void UNMFrontEndWidget::DrawArenaVpw(const ANMFrontEndGameMode* GM)
{
	static const float CrumbX[2][2] = { { 36.f, 113.f }, { 119.f, 196.f } };
	static const float CrumbShade[2] = { 0.25f, 0.6f };
	const int32 Mode = GM->GetMenuMode(), KMode = GM->KindMode();
	static const TCHAR* const OrderCrumb[3] = { TEXT("txt_vp_crumb_k_random"), TEXT("txt_vp_crumb_k_select"), TEXT("txt_vp_crumb_k_teambattle") };
	const FString Crumb[2] = { Mode == 1 ? TEXT("txt_vp_crumb_m1") : Mode == 2 ? TEXT("txt_vp_crumb_m2") : Mode == 3 ? TEXT("txt_vp_crumb_m3") : Mode == 5 ? TEXT("txt_vp_crumb_m5") : TEXT("txt_vp_crumb_m0"),
		KMode == 1 ? OrderCrumb[FMath::Clamp(GM->GetRumbleOrder(), 0, 2)] : KMode == 4 ? TEXT("txt_vp_crumb_k_referee")
		: (Mode == 3 && (GM->GetKotr().Kind & 0x40)) || (Mode == 2 && KMode == 5) ? TEXT("txt_vp_crumb_k_ladder") : GM->IsCageKind() ? TEXT("txt_vp_crumb_k_cage")
		: GM->IsTagKind() ? TEXT("txt_vp_crumb_k_tag") : GM->IsTripleKind() ? TEXT("txt_vp_crumb_k_triple") : GM->IsHandicapKind() ? TEXT("txt_vp_crumb_k_handicap")
		: TEXT("txt_vp_crumb_k_single") };
	for (int32 I = 0; I < 2; ++I)
	{
		const float S = CrumbShade[I];
		Put(Tex(FString::Printf(TEXT("vp_crumb_%d"), I)), CrumbX[I][0], 18.f, CrumbX[I][1], 32.f, FLinearColor(S, S, S));
		PutPlain(Tex(Crumb[I]), (CrumbX[I][0] + CrumbX[I][1]) * 0.5f, 25.f, CrumbX[I][1] - CrumbX[I][0] - 4.f, 13.f);
	}
	const float U = -60.f, HV = -56.f;
	const float HY = VpwArenaFocusY(HV);
	const int32 Count = GM->GetUpdateCount();
	const float AL = MenusT().Breath[Count & 15], AR = MenusT().Breath[(Count - 8) & 15];
	Put(Tex(TEXT("vp_head")), VpwArenaX(U - 40.f), HY - 7.f, VpwArenaX(U + 40.f), HY + 7.f);
	Put(Tex(TEXT("vp_arrow_l")), VpwArenaX(U - 47.f - AL), HY - 7.f, VpwArenaX(U - 40.f - AL), HY + 7.f);
	Put(Tex(TEXT("vp_arrow_r")), VpwArenaX(U + 40.f + AR), HY - 7.f, VpwArenaX(U + 47.f + AR), HY + 7.f);
	PutPlain(Tex(TEXT("txt_vp_arena_head")), VpwArenaX(U), HY, 110.f, 13.f);
	const int32 Focus = GM->GetArenaRow();
	UTexture2D* Bar = Tex(TEXT("vp_arena_bar"));
	const auto Name = [&](int32 I, float Y, const FLinearColor& C)
	{
		if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_vpa_%d"), I)))
		{
			const float W = FMath::Min(float(T->GetSizeX()), 127.f) * 90.f / 127.f;
			Put(T, VpwArenaX(U - W * 0.5f), Y - 10.f * 1.06609f, VpwArenaX(U + W * 0.5f), Y + 10.f * 1.06609f, C);
		}
	};
	for (int32 I = 0; I < VpwArenaRows; ++I)
	{
		if (I != Focus)
		{
			const float Y = VpwArenaBarY(MenusT().VpwArenaV[I]);
			Put(Bar, VpwArenaX(U - 50.f), Y - 12.f * 1.06609f, VpwArenaX(U + 50.f), Y + 12.f * 1.06609f, Srgb(0x80, 0x80, 0x80));
			Name(I, Y, FLinearColor(1.f, 1.f, 1.f, ArenaEnabled(1, I) ? 1.f : 0.45f));
		}
	}
	const float Y = VpwArenaFocusY(MenusT().VpwArenaV[Focus]);
	const float L = MenusT().Breath[Count & 15], R = MenusT().Breath[(Count - 3) & 15], Top = MenusT().Breath[(Count - 4) & 15], B = MenusT().Breath[(Count - 7) & 15];
	Put(Tex(TEXT("vp_cursor")), VpwArenaX(U - 52.f - L), Y - 16.f * 1.06609f - Top, VpwArenaX(U + 52.f + R), Y + 16.f * 1.06609f + B);
	Put(Bar, VpwArenaX(U - 50.f - L), Y - 12.f * 1.06609f - Top, VpwArenaX(U + 50.f + R), Y + 12.f * 1.06609f + B);
	Name(Focus, Y, FLinearColor::White);
}

void UNMFrontEndWidget::DrawArena(const ANMFrontEndGameMode* GM)
{
	// the tabs are drawn by DrawTab (NMFrontEndTabs.cpp)
	DrawTab(GM);
}

void UNMFrontEndWidget::DrawArenaRows(const ANMFrontEndGameMode* GM)
{
	switch (NMArena::GameOfCategory(GM->GetArenaCategory()))
	{
	case ENMGame::VPW2: DrawArenaVpw(GM); return;
	case ENMGame::Revenge: DrawArenaRevenge(GM); return;
	case ENMGame::WM2000: DrawArenaWm2k(GM); return;
	default: break;
	}
	const float X = MenuX(-85.f);
	const int32 Row = GM->GetArenaRow();
	const bool bFull = GM->GetRowsAlpha(ENMFEScreen::Arena) == 255;
	for (int32 I = 0; I < NmArenaRows; ++I)
	{
		const float Y = MenuY(-33.f + 12.f * I);
		const bool bFocus = I == Row && bFull;
		if (bFocus)
		{
			Put(File(0x4583), X - 44.f, Y - 8.f, X + 44.f, Y + 8.f, Srgb(0x30, 0xD0, 0x30, 0.85f));
		}
		const FLinearColor C = bFocus ? Srgb(255, 150, 0) : FLinearColor(1.f, 1.f, 1.f, ArenaEnabled(0, I) ? 1.f : 0.5f);
		Put(File(0x462B + I), X - 42.f, Y - 10.7f, X + 42.f, Y + 10.7f, C);
	}
	const float CatY = MenuY(-33.f + 12.f * NmArenaRows) + 4.f;
	PutPlain(Tex(TEXT("txt_cat_l")), X - 48.f, CatY, 12.f, 12.f);
	PutPlain(Tex(TEXT("txt_cat_r")), X + 48.f, CatY, 12.f, 12.f);
	PutPlain(Tex(TEXT("txt_arena_cat_nm")), X, CatY, 76.f, 12.f);
	Put(Tex(FString::Printf(TEXT("arena_preview_%d"), ArenaIdOfRow(0, Row))), MenuX(50.f - 72.f), MenuY(23.f - 54.f), MenuX(50.f + 72.f), MenuY(23.f + 54.f));
}

void UNMFrontEndWidget::DrawOptions(const ANMFrontEndGameMode* GM)
{
	PutBand(TEXT("band_options"));
	DrawHeader(GM->IsStoryOptions() ? 1 : GM->IsKotrOptions() || GM->IsPpvOptions() ? 0 : 2, GM->IsStoryOptions() ? 0x449D : GM->IsKotrOptions() ? 0x4499
		: GM->IsPpvOptions() ? 0x4498 : 0x449E);
	const float Rows = float(GM->GetRowsAlpha(ENMFEScreen::Options)) / 255.f;
	const float Blend = GM->GetControlsBlend();
	const float Graphics = GM->GetGraphicsBlend();
	AlphaScale = Rows * (1.f - Blend) * (1.f - Graphics);
	if (AlphaScale > 0.f)
	{
		DrawOptionsRows(GM);
	}
	if (Blend > 0.f)
	{
		AlphaScale = Rows * Blend;
		DrawControlsRows(GM, AlphaScale);
	}
	if (Graphics > 0.f)
	{
		AlphaScale = Rows * Graphics;
		DrawGraphicsRows(GM, AlphaScale);
	}
	AlphaScale = 1.f;
	if (GM->IsKotrOptions())
	{
		DrawKotrOptionsButtons(GM);
	}
	if (GM->IsPpvOptions())
	{
		DrawPpvOptionsButtons(GM);
	}
	DrawMainRows(GM, GM->GetRowsAlpha(ENMFEScreen::Main), false);
}

void UNMFrontEndWidget::DrawOptionsRows(const ANMFrontEndGameMode* GM)
{
	UTexture2D* Chip = File(0x4582);
	const int32 Row = GM->GetOptionRow();
	const bool bFull = GM->GetRowsAlpha(ENMFEScreen::Options) == 255 && GM->GetControlsBlend() == 0.f && GM->GetGraphicsBlend() == 0.f;
	for (int32 I = 0; I < OptionRows; ++I)
	{
		const float Y = MenuY(OptionTop + OptionStep * I);
		const float LX = MenuX(-97.f);
		const bool bFocus = I == Row && bFull;
		UTexture2D* Label = Tex(FString::Printf(TEXT("txt_opt_%d"), I));
		// a label wider than the others' 68 (the port's "Entrant Camera") keeps its own width and ends where theirs end
		const float LabelW = Label ? FMath::Max(68.f, float(Label->GetSizeX())) : 68.f;
		const float LabelX = LX + 34.f - LabelW * 0.5f;
		if (bFocus)
		{
			Put(File(0x4583), LabelX - LabelW * 0.5f - 10.f, Y - 9.f, LX + 44.f, Y + 9.f, Srgb(0x30, 0xD0, 0x30, 0.85f));
		}
		PutPlain(Label, LabelX, Y, LabelW, 14.f, bFocus ? Srgb(255, 150, 0) : FLinearColor::White);
		const int32 Value = GM->GetOptionValue(I);
		for (int32 J = 0; J < MenusT().OptionCounts[I]; ++J)
		{
			const float CX = MenuX(-97.f + 50.f + 40.f * J);
			const bool bChosen = J == Value;
			Put(Chip, CX - 23.f, Y - 7.5f, CX + 23.f, Y + 7.5f, bChosen ? FLinearColor::White : Srgb(0x80, 0x80, 0x80));
			PutPlain(Tex(FString::Printf(TEXT("txt_opt_%d_%d"), I == 7 ? 1 : I, J)), CX, Y, 44.f, 14.f, bChosen ? FLinearColor::White : FLinearColor(1.f, 1.f, 1.f, 0.55f));
		}
	}
	// Controller and Graphics open their own rows; the King of the Ring's and Pay Per View's options leave both off
	const float CY = MenuY(OptionControllerY);
	const bool bController = !GM->IsKotrOptions() && !GM->IsPpvOptions();
	const auto Button = [&](int32 ButtonRow, float U0, float U1)
	{
		const bool bFocus = bController && bFull && Row == ButtonRow;
		if (bFocus)
		{
			Put(File(0x4583), MenuX(U0) - 9.6f, CY - 9.f, MenuX(U1) + 9.6f, CY + 9.f, Srgb(0x30, 0xD0, 0x30, 0.85f));
		}
		Put(Chip, MenuX(U0), CY - 7.5f, MenuX(U1), CY + 7.5f, FLinearColor(1.f, 1.f, 1.f, bController ? 1.f : 0.5f));
		return bFocus ? Srgb(255, 150, 0) : FLinearColor(1.f, 1.f, 1.f, bController ? 1.f : 0.5f);
	};
	const UNMGraphicsData* Graphics = UNMGraphicsData::Get();
	if (bController && Graphics)
	{
		const FLinearColor C = Button(OptionControllerRow, -120.f, -5.f);
		PutPlain(Tex(TEXT("txt_opt_controller")), MenuX(-62.5f), CY, 90.f, 14.f, C);
		const FLinearColor G = Button(OptionGraphicsRow, 5.f, 120.f);
		PutMenuText(Graphics->Title, MenuX(62.5f), CY, 14.f / 17.f, 120.f, 0, G);
	}
	else
	{
		PutPlain(Tex(TEXT("txt_opt_controller")), 240.f, CY, 90.f, 14.f, Button(OptionControllerRow, -120.f, 120.f));
	}
	if (bController)
	{
		PutPlain(Tex(TEXT("txt_decision")), 420.f, 217.f, 90.f, 16.f);
	}
}

void UNMFrontEndWidget::PutMenuText(const FString& Text, float X, float Y, float Scale, float MaxW, int32 Align, const FLinearColor& Color)
{
	const UNMBitmapFont* Font = UNMBitmapFont::Load(NMPaths::NoMercyMenuFont);
	UTexture2D* Atlas = Font ? Font->Atlas.LoadSynchronous() : nullptr;
	if (!Atlas || Text.IsEmpty())
	{
		return;
	}
	float W = Font->Overhang;
	for (const TCHAR C : Text)
	{
		const FNMFontGlyph* G = Font->Find(C);
		W += C == TEXT(' ') ? Font->SpaceAdvance : G ? G->Width : 0;
	}
	const float S = MaxW > 0.f ? FMath::Min(Scale, MaxW / W) : Scale;
	const float H = Font->CellHeight;
	const float AW = Atlas->GetSizeX(), AH = Atlas->GetSizeY();
	float Pen = Align < 0 ? X : Align == 0 ? X - W * S * 0.5f : X - W * S;
	for (const TCHAR C : Text)
	{
		const FNMFontGlyph* G = Font->Find(C);
		if (C == TEXT(' ') || !G)
		{
			Pen += (C == TEXT(' ') ? Font->SpaceAdvance : 0) * S;
			continue;
		}
		const float CW = G->Width + Font->Overhang;
		PutUV(Atlas, Pen, Y - H * S * 0.5f, Pen + CW * S, Y + H * S * 0.5f, G->X / AW, G->Y / AH, (G->X + CW) / AW, (G->Y + H) / AH, Color);
		Pen += G->Width * S;
	}
}

void UNMFrontEndWidget::DrawControlsRows(const ANMFrontEndGameMode* GM, float Alpha)
{
	const UNMControlsData* Data = UNMControlsData::Get();
	if (!Data)
	{
		return;
	}
	// the menu font's 17 rows drawn in the 14 the option labels are given
	constexpr float TextScale = 14.f / 17.f;
	constexpr float DeviceV = -38.f, RowTop = -22.f, RowStep = 11.f, ResetV = 91.f;
	static const float LabelX[2] = { MenuX(-160.f), MenuX(-2.f) };
	static const float KeyX[2] = { MenuX(-62.f), MenuX(103.f) };
	constexpr float KeyHalf = 46.f;
	UTexture2D* Chip = File(0x4582);
	UTexture2D* Glow = File(0x4583);
	const FLinearColor Orange = Srgb(255, 150, 0), GlowC = Srgb(0x30, 0xD0, 0x30, 0.85f), Grey = Srgb(0x80, 0x80, 0x80);
	const FLinearColor Dim(1.f, 1.f, 1.f, 0.5f);
	const bool bFull = Alpha >= 1.f && GM->IsControls();
	const int32 Layout = GM->GetControlsLayout();
	const bool bConnected = GM->IsLayoutConnected(Layout);
	const bool bWait = GM->IsControlsWaiting();
	const int32 Count = GM->GetUpdateCount();
	const TArray<FNMControlLayout>& Edit = GM->GetControlsEdit();

	// the device: the keyboard or a controller
	const float DY = MenuY(DeviceV);
	const bool bDeviceFocus = bFull && GM->GetControlsRow() == -1;
	PutPlain(Tex(TEXT("txt_opt_controller")), MenuX(-128.f), DY, 90.f, 14.f, FLinearColor::White);
	if (bDeviceFocus)
	{
		Put(Glow, MenuX(-74.f), DY - 9.f, MenuX(74.f), DY + 9.f, GlowC);
	}
	Put(Chip, MenuX(-70.f), DY - 7.5f, MenuX(70.f), DY + 7.5f, FLinearColor::White);
	const FString Device = Layout == 0 ? Data->KeyboardName : Data->ControllerName.Replace(TEXT("%d"), *FString::FromInt(Layout));
	PutMenuText(Device, 240.f, DY, TextScale, 150.f, 0, bDeviceFocus ? Orange : bConnected ? FLinearColor::White : Dim);
	PutPlain(Tex(TEXT("txt_cat_l")), MenuX(-80.f), DY, 12.f, 12.f);
	PutPlain(Tex(TEXT("txt_cat_r")), MenuX(80.f), DY, 12.f, 12.f);
	if (!bConnected)
	{
		PutMenuText(Data->NotConnected, MenuX(90.f), DY, TextScale, 110.f, -1, Dim);
	}

	for (int32 Col = 0; Col < 2; ++Col)
	{
		const TArray<int32> Rows = ANMFrontEndGameMode::ControlsColumnRows(Col);
		for (int32 R = 0; R < Rows.Num(); ++R)
		{
			const FNMControlRow& Row = Data->Rows[Rows[R]];
			const float Y = MenuY(RowTop + RowStep * R);
			const bool bCan = NMControls::CanChange(Row, Layout);
			const bool bFocus = bFull && GM->GetControlsColumn() == Col && GM->GetControlsRow() == R;
			if (bFocus)
			{
				Put(Glow, LabelX[Col] - 6.f, Y - 8.f, KeyX[Col] - KeyHalf, Y + 8.f, GlowC);
			}
			PutMenuText(Row.Label, LabelX[Col], Y, TextScale, KeyX[Col] - KeyHalf - LabelX[Col] - 4.f, -1, bFocus ? Orange : bCan ? FLinearColor::White : Dim);
			const bool bWaitHere = bFocus && bWait;
			const float Pulse = bWaitHere ? 0.6f + 0.4f * FMath::Abs(FMath::Sin(Count * PI / 15.f)) : 1.f;
			Put(Chip, KeyX[Col] - KeyHalf, Y - 5.f, KeyX[Col] + KeyHalf, Y + 5.f, bFocus ? FLinearColor(1.f, 1.f, 1.f, Pulse) : bCan ? Grey : Srgb(0x80, 0x80, 0x80, 0.5f));
			const FString Shown = bWaitHere ? (NMControls::IsGamepadLayout(Layout) ? Data->PressButton : Data->PressKey)
				: bCan ? NMControls::NameOf(NMControls::KeyOf(Edit, Layout, Row)) : Row.FixedOnControllers;
			PutMenuText(Shown, KeyX[Col], Y, TextScale, KeyHalf * 2.f - 6.f, 0, bWaitHere ? Orange : bCan ? FLinearColor::White : Dim);
		}
	}

	const float RY = MenuY(ResetV);
	const bool bResetFocus = bFull && GM->GetControlsRow() == -2;
	if (bResetFocus)
	{
		Put(Glow, MenuX(-74.f), RY - 9.f, MenuX(74.f), RY + 9.f, GlowC);
	}
	Put(Chip, MenuX(-70.f), RY - 7.5f, MenuX(70.f), RY + 7.5f, FLinearColor::White);
	PutMenuText(Data->ResetToDefaults, 240.f, RY, TextScale, 150.f, 0, bResetFocus ? Orange : FLinearColor::White);
}

void UNMFrontEndWidget::DrawGraphicsRows(const ANMFrontEndGameMode* GM, float Alpha)
{
	const UNMGraphicsData* Data = UNMGraphicsData::Get();
	if (!Data)
	{
		return;
	}
	const bool bFull = Alpha >= 1.f && GM->IsGraphics();
	if (GM->GetGraphicsKeepSeconds() >= 0)
	{
		DrawGraphicsKeep(GM, bFull);
		return;
	}
	constexpr float TextScale = 14.f / 17.f;
	constexpr float RowTop = -30.f, RowStep = 14.5f, ButtonV = 80.f;
	static const float LabelX[2] = { MenuX(-160.f), MenuX(2.f) };
	static const float ValueX[2] = { MenuX(-52.f), MenuX(113.f) };
	constexpr float ValueHalf = 46.f;
	UTexture2D* Chip = File(0x4582);
	UTexture2D* Glow = File(0x4583);
	const FLinearColor Orange = Srgb(255, 150, 0), GlowC = Srgb(0x30, 0xD0, 0x30, 0.85f), Grey = Srgb(0x80, 0x80, 0x80);
	const FLinearColor Dim(1.f, 1.f, 1.f, 0.5f);
	const FNMGraphicsEdit& Edit = GM->GetGraphicsEdit();
	for (int32 Col = 0; Col < 2; ++Col)
	{
		const TArray<int32> Rows = ANMFrontEndGameMode::GraphicsColumnRows(Col);
		for (int32 R = 0; R < Rows.Num(); ++R)
		{
			const FNMGraphicsRow& Row = Data->Rows[Rows[R]];
			const float Y = MenuY(RowTop + RowStep * R);
			const bool bCan = NMGraphics::CanChange(Row, Edit);
			const bool bFocus = bFull && GM->GetGraphicsColumn() == Col && GM->GetGraphicsRow() == R;
			const float X = ValueX[Col];
			if (bFocus)
			{
				Put(Glow, LabelX[Col] - 6.f, Y - 9.f, X - ValueHalf, Y + 9.f, GlowC);
			}
			PutMenuText(Row.Label, LabelX[Col], Y, TextScale, X - ValueHalf - LabelX[Col] - 4.f, -1, bFocus ? Orange : bCan ? FLinearColor::White : Dim);
			Put(Chip, X - ValueHalf, Y - 6.5f, X + ValueHalf, Y + 6.5f, bFocus ? FLinearColor::White : bCan ? Grey : Srgb(0x80, 0x80, 0x80, 0.5f));
			PutMenuText(NMGraphics::NameOf(Row, Edit), X, Y, TextScale, ValueHalf * 2.f - 26.f, 0, bCan ? FLinearColor::White : Dim);
			if (bFocus)
			{
				PutPlain(Tex(TEXT("txt_cat_l")), X - ValueHalf + 7.f, Y, 10.f, 10.f);
				PutPlain(Tex(TEXT("txt_cat_r")), X + ValueHalf - 7.f, Y, 10.f, 10.f);
			}
		}
	}
	const float BY = MenuY(ButtonV);
	const FString Buttons[2] = { Data->Apply, Data->ResetToDefaults };
	for (int32 I = 0; I < 2; ++I)
	{
		const float X = MenuX(I == 0 ? -65.f : 65.f);
		const bool bFocus = bFull && GM->GetGraphicsRow() < 0 && GM->GetGraphicsColumn() == I;
		if (bFocus)
		{
			Put(Glow, X - 74.f, BY - 9.f, X + 74.f, BY + 9.f, GlowC);
		}
		Put(Chip, X - 68.f, BY - 7.5f, X + 68.f, BY + 7.5f, FLinearColor::White);
		PutMenuText(Buttons[I], X, BY, TextScale, 128.f, 0, bFocus ? Orange : I == 0 && !GM->IsGraphicsChanged() ? Dim : FLinearColor::White);
	}
}

void UNMFrontEndWidget::DrawGraphicsKeep(const ANMFrontEndGameMode* GM, bool bFull)
{
	const UNMGraphicsData* Data = UNMGraphicsData::Get();
	const FLinearColor Orange = Srgb(255, 150, 0);
	PutMenuText(Data->KeepQuestion, 240.f, MenuY(0.f), 1.f, 300.f, 0, FLinearColor::White);
	PutMenuText(Data->KeepCountdown.Replace(TEXT("%d"), *FString::FromInt(GM->GetGraphicsKeepSeconds())), 240.f, MenuY(18.f), 14.f / 17.f, 300.f, 0, FLinearColor(1.f, 1.f, 1.f, 0.75f));
	const FString Answers[2] = { Data->Keep, Data->GoBack };
	const float Y = MenuY(46.f);
	for (int32 I = 0; I < 2; ++I)
	{
		const float X = MenuX(I == 0 ? -50.f : 50.f);
		const bool bFocus = bFull && GM->GetGraphicsKeepChoice() == I;
		if (bFocus)
		{
			Put(File(0x4583), X - 56.f, Y - 9.f, X + 56.f, Y + 9.f, Srgb(0x30, 0xD0, 0x30, 0.85f));
		}
		Put(File(0x4582), X - 50.f, Y - 7.5f, X + 50.f, Y + 7.5f, FLinearColor::White);
		PutMenuText(Answers[I], X, Y, 14.f / 17.f, 92.f, 0, bFocus ? Orange : FLinearColor::White);
	}
}
