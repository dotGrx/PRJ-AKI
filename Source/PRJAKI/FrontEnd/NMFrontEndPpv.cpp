// Pay Per View (Docs/PRJAKI_PayPerView.md): the card screen (setup, editor, show), the keyboard for the event
// and the place, the tabs as this mode uses them, the result written into the card, Skip's simulation, the save block, and the
// way to and back from the two scenes (NMPpvScene.cpp).

#include "FrontEnd/NMFrontEnd.h"
#include "FrontEnd/NMMenuScreensData.h"
#include "Core/NMTableAsset.h"

#include "Arena/NMArena.h"
#include "Core/NMGameInstance.h"
#include "Match/NMMatchRules.h"
#include "Components/AudioComponent.h"
#include "Engine/Texture2D.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "FrontEnd/NMFrontEndTables.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMFEPpv, Log, All);

namespace
{
	constexpr int32 KUp = 0x800, KDown = 0x400, KLeft = 0x200, KRight = 0x100;
	constexpr int32 KA = int32(ENMButton::A), KB = int32(ENMButton::B), KStart = int32(ENMButton::Start), KL = int32(ENMButton::L), KR = int32(ENMButton::R);
	constexpr int32 KCRight = int32(ENMButton::CRight);
	constexpr int32 KBack = int32(ENMButton::CDown) | int32(ENMButton::B);
	constexpr uint32 PpvBit = NMMatchType::PayPerView;

	// NM's item space in the 4:3 framebuffer, as the tabs and King of the Ring's bracket use it
	constexpr float ItemSX = 1.5949f, ItemSY = 1.0633f;
	inline float ItemX(float U) { return 240.f + ItemSX * (U + 1.f); }
	inline float ItemY(float V) { return 120.f + ItemSY * (V - 15.8f); }

	inline FLinearColor Srgb(uint8 R, uint8 G, uint8 B, float A = 1.f)
	{
		FLinearColor L(FColor(R, G, B));
		L.A = A;
		return L;
	}

	struct FPpvRow { int32 File; int32 HalfW; int32 Kind; };
	struct FSlotRect { int16 P[4]; int16 N[4]; };
	struct FPpvTTables
	{
		float RowV[4] = {};
		float ButtonU[3] = {};
		int32 SetupLabel[4] = {};
		FPpvRow PpvRows[17] = {};
		int32 ColumnFirst[4] = {};
		float ColumnU[3] = {};
		int32 Up[12] = {}, Down[12] = {};
		int32 Counts[8] = {};
		FSlotRect LayoutTwo[4] = {}, LayoutThree[4] = {}, LayoutTag[4] = {}, LayoutRumble[4] = {}, LayoutRef1[4] = {}, LayoutRef3[4] = {}, LayoutRefH[4] = {};
		int16 MarkCol[5][2] = {}, MarkRow[3][2] = {};
		int32 KindLabel[17] = {};
		int32 BeltPictureOf[7] = {}, BeltNameOf[7] = {};
	};
	/** DA_FE_MenuScreens in the shapes this file's code reads, made again when the asset changes. */
	const FPpvTTables& PpvT()
	{
		static TNMTableCache<FPpvTTables> Cache;
		return Cache.Get([](FPpvTTables& T)
		{
			const UNMMenuScreensData& D = UNMMenuScreensData::Get();
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Files = [](const TArray<TSoftObjectPtr<UTexture2D>>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = UNMMenuScreensData::FileOf(L[I]); } };
			const auto Rect = [](const FNMMenuRect& R, int32* Out) { Out[0] = R.Left; Out[1] = R.Top; Out[2] = R.Right; Out[3] = R.Bottom; };
			(void)Ints; (void)Floats; (void)Files; (void)Rect;
			Floats(D.SetupRowHeights, T.RowV, 4);
			Floats(D.SetupButtonX, T.ButtonU, 3);
			Files(D.SetupLabels, T.SetupLabel, 4);
			for (int32 I = 0; I < 17 && I < D.KindRows.Num(); ++I) { T.PpvRows[I] = { UNMMenuScreensData::FileOf(D.KindRows[I].Label), D.KindRows[I].HalfWidth, D.KindRows[I].Kind }; }
			Ints(D.KindColumnFirst, T.ColumnFirst, 4);
			Floats(D.KindColumnX, T.ColumnU, 3);
			Ints(D.SetupLinksUp, T.Up, 12);
			Ints(D.SetupLinksDown, T.Down, 12);
			Ints(D.OptionChoices, T.Counts, 8);
			FSlotRect* Lay[7] = { T.LayoutTwo, T.LayoutThree, T.LayoutTag, T.LayoutRumble, T.LayoutRef1, T.LayoutRef3, T.LayoutRefH };
			for (int32 L = 0; L < 7 && L < D.CardLayouts.Num(); ++L)
			{
				for (int32 S = 0; S < 4 && S < D.CardLayouts[L].Slots.Num(); ++S)
				{
					const FNMCardSlotRects& R = D.CardLayouts[L].Slots[S];
					const int32 PR[4] = { R.Portrait.Left, R.Portrait.Top, R.Portrait.Right, R.Portrait.Bottom }, NR[4] = { R.Label.Left, R.Label.Top, R.Label.Right, R.Label.Bottom };
					for (int32 J = 0; J < 4; ++J) { Lay[L][S].P[J] = int16(PR[J]); Lay[L][S].N[J] = int16(NR[J]); }
				}
			}
			for (int32 I = 0; I < 5 && I < D.MarkColumns.Num(); ++I) { T.MarkCol[I][0] = int16(D.MarkColumns[I].X); T.MarkCol[I][1] = int16(D.MarkColumns[I].Y); }
			for (int32 I = 0; I < 3 && I < D.MarkRows.Num(); ++I) { T.MarkRow[I][0] = int16(D.MarkRows[I].X); T.MarkRow[I][1] = int16(D.MarkRows[I].Y); }
			Files(D.KindLabels, T.KindLabel, 17);
			Files(D.TitlePictures, T.BeltPictureOf, 7);
			Files(D.TitleNames, T.BeltNameOf, 7);
		});
	}
	constexpr float RowU = -180.f;
	constexpr float PanelU = 0.f, PanelV = 20.f;
	constexpr float ButtonV = 101.f;

	inline int32 ColumnOf(int32 Row) { return Row < 6 ? 0 : Row < 13 ? 1 : 2; }

	const TCHAR* ButtonText(int32 Id)
	{
		switch (Id)
		{
		case 0x61A: return TEXT("txt_kr_btn_continue");
		case 0x619: return TEXT("txt_kr_btn_newgame");
		case 0x633: return TEXT("txt_ppv_btn_delete");
		case 0x643: return TEXT("txt_ppv_btn_cancel");
		case 0x642: return TEXT("txt_btn_decision");
		case 0x622: return TEXT("txt_ppv_btn_complete");
		case 0x623: return TEXT("txt_kr_btn_match");
		case 0x625: return TEXT("txt_kr_btn_skip");
		case 0x641: return TEXT("txt_ppv_btn_end");
		case 0x61C: return TEXT("txt_kr_btn_quit");
		case 0x628: return TEXT("txt_kr_btn_exit");
		default: return nullptr;
		}
	}
	int32 ButtonPlate(int32 Id)
	{
		return Id == 0x619 || Id == 0x643 || Id == 0x641 || Id == 0x628 ? 0x4587 : Id == 0x625 ? 0x4586 : 0x4585;
	}

	// D_801500BC: a Time Limit option's index into the time tables ("No Limit" = 0)
	const int32 TimeIndex[6] = { 1, 2, 3, 4, 5, 0 };
}

// ---- what the card is

int32 ANMFrontEndGameMode::PpvRowKind(int32 Row) { return PpvT().PpvRows[FMath::Clamp(Row, 0, 16)].Kind; }

int32 ANMFrontEndGameMode::PpvKindWord(int32 Kind) { return NMPpvTables().KindWord[FMath::Clamp(Kind, 0, 16)]; }

int32 ANMFrontEndGameMode::PpvKindFlags(int32 Kind)
{
	switch (Kind)
	{
	case 1: return 0x2000;
	case 2: return 0x4000;
	case 3: return 0x8000;
	case 4: return 0x20000;
	case 5: return int32(NMMatchType::Single | NMMatchType::Cage);
	case 6: return 0x101000;
	case 7: return 0x102000;
	case 8: return 0x108000;
	case 9: return 0x120000;
	case 10: return 0x81400;
	case 11: return 0x88800;
	case 12: return 0xA0800;
	case 13: return 0x8001000;
	case 14: return 0x8002000;
	case 15: return 0x8008000;
	case 16: return 0x8020000;
	default: return 0x1000;
	}
}

int32 ANMFrontEndGameMode::PpvButton(int32 Index) const
{
	const int32 Set = Ppv.Buttons & 0xFF;
	return Set >= 0 && Set <= 16 && Index >= 0 && Index < 3 ? NMPpvTables().ButtonSet[Set][Index] : 0;
}

bool ANMFrontEndGameMode::IsPpvBackdrop() const
{
	// background 12 behind the card, the keyboard, the tabs and Options while the mode is 2 (Select, the matchup and the post-match
	// screens have their own)
	if ((GetMenuMode() != 2 && !bPpvOptions) || GetMenuMode() == 8)
	{
		return false;
	}
	return Screen == ENMFEScreen::Card || Screen == ENMFEScreen::Keyboard || Screen == ENMFEScreen::Options || (IsTab(Screen) && !IsArenaVpw() && !IsArenaRevenge() && !IsArenaWm2k());
}

int32 ANMFrontEndGameMode::PpvFirstUnplayed() const
{
	// func_801390FC: the first of the count's matches with no result; the count when every one has one
	for (int32 I = 0; I < Ppv.Count && I < FNMPpvState::Max; ++I)
	{
		if (Ppv.Rec[I].Result == 0)
		{
			return I;
		}
	}
	return Ppv.Count;
}

uint32 ANMFrontEndGameMode::PpvRand()
{
	// func_80036110: NM's generator. Its low bits step in a fixed pattern, so NM's % 8 / % 4 / & 1 draws are not independent; the
	// port keeps the generator for that. Seeded from the clock here
	if (PpvRandState == 0)
	{
		PpvRandState = uint32(FPlatformTime::Cycles()) | 1u;
	}
	// below 2^30, so NM's signed % never sees a negative value
	const uint32 A = PpvRandState * 4u + 2u, B = PpvRandState * 4u + 3u;
	PpvRandState = (A * B) >> 2;
	return PpvRandState;
}

// ---- into the mode

void ANMFrontEndGameMode::EnterPpv()
{
	SessMatch = SessPlayer = -1;
	bSessRules = false;
	SessBelt = -2;
	Belt = -1;
	bRulesLoaded = false;
	bRematch = false;
	CurSlot = 0;
	FMemory::Memzero(SlotId);
	SeatedChampion = 0;
	bPpvOptions = false;
	bPpvRows = false;
	bPpvRulesView = false;
	PpvEndTimer = -1;
	MenuMatchFlags = int32(PpvBit | 0x1000u);
	NextScreen = ENMFEScreen::Card;
	FadeState = ENMFEFade::ToScreenQuick;
	FadeTimer = -1;
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV enter: the black to the card"));
}

void ANMFrontEndGameMode::PpvOpen()
{
	// func_801392F0
	Ppv = FNMPpvState();
	MenuMatchFlags = int32(PpvBit | 0x1000u);
	PpvLoadBlock();
	ArmEnter(ENMFEScreen::Card);
	if (Ppv.Event.IsEmpty())
	{
		Ppv.State = 0;
		PpvSetButtons(0x104);
		Ppv.Cursor = 0;
		UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV open: no card, the setup state"));
		return;
	}
	Ppv.State = 2;
	Ppv.Playing = FMath::Min(PpvFirstUnplayed(), FMath::Max(Ppv.Count - 1, 0));
	Ppv.Shown = 0;
	PpvSetButtons(PpvFirstUnplayed() >= Ppv.Count ? 0x102 : 0x101);
	Ppv.Cursor = 9;
	Sfx(0x401);
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV open: the card \"%s\" at \"%s\", arena %d, %d matches, playing %d"), *Ppv.Event, *Ppv.Place, Ppv.Arena, Ppv.Count, Ppv.Playing);
}

// ---- the save's block

bool ANMFrontEndGameMode::PpvLoadBlock()
{
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	UNMSaveGame* Save = GI ? GI->GetSave() : nullptr;
	for (FNMPpvState::FRecord& R : Ppv.Rec)
	{
		R = FNMPpvState::FRecord();
	}
	Ppv.Event.Reset();
	Ppv.Place.Reset();
	Ppv.Arena = -1;
	Ppv.Count = 0;
	if (!Save)
	{
		return false;
	}
	const FNMPpvSave& B = Save->Ppv;
	Ppv.Event = B.Event.Left(20);
	Ppv.Place = B.Place.Left(20);
	Ppv.Arena = B.Arena;
	Ppv.Count = FMath::Clamp(B.Count, 0, FNMPpvState::Max);
	Ppv.Spare = B.Spare;
	for (int32 I = 0; I < FNMPpvState::Max && I < B.Records.Num(); ++I)
	{
		const FNMPpvRecord& S = B.Records[I];
		FNMPpvState::FRecord& R = Ppv.Rec[I];
		R.Belt = S.Belt >= 0 && S.Belt < UNMSaveGame::NumTitles ? S.Belt : -1;
		for (int32 K = 0; K < 4; ++K)
		{
			R.Ids[K] = S.Row[K].IsEmpty() ? 0 : IdOfRow(S.Row[K]);
			R.Types[K] = S.Costume[K] & 3;
		}
		R.Kind = FMath::Clamp(S.Kind, 0, 16);
		FMemory::Memcpy(R.Rules, S.Rules.GetData(), FMath::Min(S.Rules.Num(), 12));
		R.Minutes = S.Minutes;
		R.Seconds = S.Seconds;
		R.Result = S.Result;
		R.Method = S.Method;
		R.WinnerId = S.WinnerRow.IsEmpty() ? 0 : IdOfRow(S.WinnerRow);
	}
	return !Ppv.Event.IsEmpty();
}

void ANMFrontEndGameMode::PpvStoreBlock()
{
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (!GI)
	{
		return;
	}
	FNMPpvSave& B = GI->GetSave()->Ppv;
	B.Event = Ppv.Event.Left(20);
	B.Place = Ppv.Place.Left(20);
	B.Arena = Ppv.Arena;
	B.Count = Ppv.Count;
	B.Spare = Ppv.Spare;
	B.Records.SetNum(FNMPpvState::Max);
	FString Recs;
	for (int32 I = 0; I < FNMPpvState::Max; ++I)
	{
		const FNMPpvState::FRecord& R = Ppv.Rec[I];
		FNMPpvRecord& S = B.Records[I];
		S = FNMPpvRecord();
		S.Belt = R.Belt;
		for (int32 K = 0; K < 4; ++K)
		{
			S.Row[K] = R.Ids[K] != 0 ? RowOf(R.Ids[K]) : FString();
			S.Costume[K] = R.Types[K] & 3;
		}
		S.Kind = R.Kind;
		S.Rules.SetNumZeroed(12);
		FMemory::Memcpy(S.Rules.GetData(), R.Rules, 12);
		S.Minutes = R.Minutes;
		S.Seconds = R.Seconds;
		S.Result = R.Result;
		S.Method = R.Method;
		S.WinnerRow = R.WinnerId != 0 ? RowOf(R.WinnerId) : FString();
		if (I < Ppv.Count)
		{
			Recs += FString::Printf(TEXT(" m%d k%d %s-%s b%d r%d"), I, R.Kind, *RowOf(R.Ids[0]), *RowOf(R.Ids[1]), R.Belt, R.Result);
		}
	}
	GI->WriteSave();
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV saved: \"%s\" \"%s\" arena %d count %d:%s"), *B.Event, *B.Place, B.Arena, B.Count, *Recs);
}

// ---- the states

void ANMFrontEndGameMode::PpvFirstEmpty()
{
	// func_80139B48: the cursor to the first empty field, else Decision. The port's arena ids go past 9 (VPW2's venues), so -1 is unset here
	int32 To = 0;
	if (!Ppv.Event.IsEmpty())
	{
		To = 1;
		if (Ppv.Arena >= 0)
		{
			To = 2;
			if (!Ppv.Place.IsEmpty())
			{
				To = 3;
				if (Ppv.Count != 0)
				{
					PpvSetButtons(0x506);
					To = 9;
				}
			}
		}
	}
	Ppv.Cursor = To;
}

void ANMFrontEndGameMode::PpvNextMatch()
{
	// func_80139608
	const int32 First = PpvFirstUnplayed();
	if (First < Ppv.Count)
	{
		Ppv.Shown = Ppv.Playing = First;
		if (Ppv.Rec[First].Belt < 0)
		{
			PpvSetButtons(0x0C);
		}
		else
		{
			PpvSetButtons(0x0E);
			Ppv.Cursor = 9;
		}
		return;
	}
	Ppv.Playing = Ppv.Shown = FMath::Max(Ppv.Count - 1, 0);
	PpvSetButtons(0x0B);
	Ppv.bPanelBlocked = true;
	Ppv.Cursor = 9;
}

void ANMFrontEndGameMode::PpvShowState(int32 Code)
{
	// func_80139A44: the block read, the show state; with a code, the result into the playing record and the block saved
	const int32 Playing = Ppv.Playing;
	PpvLoadBlock();
	Ppv.State = 2;
	Ppv.Playing = FMath::Clamp(Playing, 0, FNMPpvState::Max - 1);
	Ppv.bPanelBlocked = false;
	Ppv.Cursor = 9;
	MenuMatchFlags = int32(PpvBit | 0x1000u);
	if (Code != 0)
	{
		PpvStoreBlock();
	}
	PpvNextMatch();
}

// ---- screen 0xF: the input

void ANMFrontEndGameMode::StepCard(const FMenuPad& P)
{
	if (PpvEndTimer >= 0)
	{
		StepPpvLeaving();
		return;
	}
	if (StepDialog(P))
	{
		return;
	}
	if (Ppv.State == 2 && (Ppv.Buttons & 0xFF) != 1 && (Ppv.Buttons & 0xFF) != 2)
	{
		bPromptAsked = true;
	}
	if (!bInputOpen)
	{
		return;
	}
	const bool bOnButton = Ppv.Cursor >= 9 && Ppv.Cursor <= 11;
	// func_8013A8B0
	if (Ppv.State != 0 && (Ppv.Cursor == 6 || Ppv.State == 2))
	{
		const int32 Was = Ppv.Shown;
		if ((P.Pressed | P.Repeat) & KR)
		{
			Ppv.Shown = Ppv.Shown + 1 < Ppv.Count ? Ppv.Shown + 1 : 0;
		}
		else if ((P.Pressed | P.Repeat) & KL)
		{
			Ppv.Shown = Ppv.Shown - 1 >= 0 ? Ppv.Shown - 1 : FMath::Max(Ppv.Count - 1, 0);
		}
		else if (Ppv.Cursor == 6 && (P.Repeat & KDown))
		{
			Ppv.Cursor = 9;
			Sfx(0x401);
			return;
		}
		if (Was != Ppv.Shown)
		{
			Sfx(0x406);
			return;
		}
	}
	if (Ppv.State == 1 && bOnButton && (P.Repeat & KUp))
	{
		Ppv.Cursor = 6;
		Sfx(0x401);
		return;
	}
	if (P.Pressed & KBack)
	{
		PpvBack();
		return;
	}
	if (P.Pressed & KStart)
	{
		if (Ppv.Cursor <= 8 && Ppv.Cursor != 6)
		{
			Ppv.Cursor = 9;
			Sfx(0x401);
		}
		else if (Ppv.Cursor == 6)
		{
			PpvEditMatch();
		}
		else if (const int32 Id = PpvButton(Ppv.Cursor - 9))
		{
			PpvAction(Id);
		}
		return;
	}
	if (P.Pressed & KA)
	{
		if (Ppv.State == 0 && Ppv.Cursor >= 0 && Ppv.Cursor <= 3)
		{
			PpvAction(0x8800 + Ppv.Cursor);
		}
		else if (Ppv.Cursor == 6 && Ppv.State == 1)
		{
			PpvEditMatch();
		}
		else if (bOnButton)
		{
			if (const int32 Id = PpvButton(Ppv.Cursor - 9))
			{
				PpvAction(Id);
			}
		}
		return;
	}
	if (Ppv.State == 0)
	{
		if (P.Repeat & (KUp | KDown))
		{
			const int32 To = (P.Repeat & KUp) ? PpvT().Up[FMath::Clamp(Ppv.Cursor, 0, 11)] : PpvT().Down[FMath::Clamp(Ppv.Cursor, 0, 11)];
			if (To != Ppv.Cursor)
			{
				Ppv.Cursor = To;
				Sfx(0x401);
			}
			return;
		}
	}
	if (bOnButton && (P.Repeat & (KLeft | KRight)))
	{
		int32 B = Ppv.Cursor - 9;
		const int32 Step = (P.Repeat & KLeft) ? 2 : 1;
		for (int32 K = 0; K < 3; ++K)
		{
			B = (B + Step) % 3;
			if (PpvButton(B) != 0)
			{
				break;
			}
		}
		if (B + 9 != Ppv.Cursor)
		{
			Ppv.Cursor = B + 9;
			Sfx(0x401);
		}
	}
}

void ANMFrontEndGameMode::PpvBack()
{
	const int32 Set = Ppv.Buttons;
	if (Ppv.Cursor <= 8 && PpvButton(0) != 0)
	{
		Ppv.Cursor = 9;
		Sfx(0x401);
		return;
	}
	if ((Set & 0x400) && Ppv.Cursor == 9)
	{
		Ppv.Cursor = 10;
		Sfx(0x401);
		return;
	}
	if (Set & 0x100)
	{
		PpvAction(0x643);
		return;
	}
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

void ANMFrontEndGameMode::PpvAction(int32 Id)
{
	switch (Id)
	{
	case 0x8800:
		Sfx(0x402);
		PpvOpenKeyboard(0x510D);
		return;
	case 0x8802:
		Sfx(0x402);
		PpvOpenKeyboard(0x510F);
		return;
	case 0x8801:
	{
		Sfx(0x402);
		const UNMGameInstance* GI = UNMGameInstance::Get(this);
		const int32 Id0 = Ppv.Arena >= 0 ? Ppv.Arena : GI ? GI->LastArena : NMArena::Raw;
		ArenaCategory = NMArena::CategoryOf(Id0);
		ArenaRow = ArenaCategory == 0 ? FMath::Clamp(Id0, 0, NMArena::NmRows - 1) : NMArena::RowIn(ArenaCategory, Id0);
		ArenaRowAt = UpdateCount;
		ArmEnter(ENMFEScreen::Arena);
		CutToScreen(ENMFEScreen::Arena);
		return;
	}
	case 0x8803:
		Sfx(0x402);
		NumAsked = NumShown = NumTurnTo = 0;
		NumTurnPos = NumTurnVel = 0;
		ArmEnter(ENMFEScreen::Number);
		CutToScreen(ENMFEScreen::Number);
		return;
	case 0x642:
		PpvDecision();
		return;
	case 0x643:
		Sfx(0x403);
		if (Ppv.State == 1)
		{
			PpvToSetup();
			return;
		}
		PpvEndScene = -1;
		PpvEndTimer = 0;
		Fade = 0;
		UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV cancel: the Multi Play page"));
		return;
	case 0x622:
		Sfx(0x413);
		PpvStoreBlock();
		PpvToScene(3);
		return;
	case 0x61A:
		Ppv.bPanelBlocked = false;
		PpvNextMatch();
		Sfx(0x402);
		return;
	case 0x619:
		for (FNMPpvState::FRecord& R : Ppv.Rec)
		{
			R.Result = 0;
		}
		Sfx(0x413);
		PpvStoreBlock();
		Ppv.Playing = 0;
		PpvToScene(3);
		return;
	case 0x633:
		DialogKind = 1;
		DialogState = 0x46;
		DialogTimer = 0;
		DialogDim = 0;
		DialogChoice = 1;
		bDialogYes = false;
		DialogFrom = ENMFEScreen::Card;
		return;
	case 0x623:
		PpvPlay();
		return;
	case 0x625:
		PpvSkip();
		return;
	case 0x641:
		Sfx(0x402);
		PpvToScene(4);
		return;
	default:
		return;
	}
}

void ANMFrontEndGameMode::PpvDecision()
{
	Ppv.State = 1;
	Ppv.Cursor = 6;
	Ppv.Shown = 0;
	Ppv.Playing = 0;
	bool bAll = Ppv.Count > 0;
	for (int32 I = 0; I < Ppv.Count; ++I)
	{
		bAll = bAll && Ppv.Defined[I];
	}
	PpvSetButtons(bAll ? 0x505 : 0x104);
	Sfx(0x402);
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV decision: the editor, %d matches"), Ppv.Count);
}

void ANMFrontEndGameMode::PpvToSetup()
{
	Ppv.State = 0;
	PpvSetButtons(0x506);
	Ppv.Cursor = 0;
}

// ---- editing a match

void ANMFrontEndGameMode::PpvEditMatch()
{
	Ppv.PanelMatch = PpvRecordEmpty(Ppv.Shown) ? -1 : Ppv.Shown;
	CurSlot = 0;
	FMemory::Memzero(SlotId);
	SeatedChampion = 0;
	Belt = -1;
	SessMatch = SessPlayer = -1;
	bSessRules = false;
	SessBelt = -2;
	bRulesLoaded = false;
	MenuMatchFlags = int32(PpvBit | 0x1000u);
	MatchRow = 0;
	for (int32 K = 0; K < 4; ++K)
	{
		Controller[K] = K + 1;
	}
	bPlayerWritten = true;
	Sfx(0x402);
	ArmEnter(ENMFEScreen::Match);
	CutToScreen(ENMFEScreen::Match);
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV edit match %d"), Ppv.Shown);
}

void ANMFrontEndGameMode::PpvCommitMatchRow()
{
	// func_8012D918: a changed row zeroes RULES and the belt
	const int32 Kind = PpvRowKind(MatchRow);
	if (SessMatch != MatchRow)
	{
		bSessRules = false;
		bRulesLoaded = false;
		SessBelt = -2;
		Belt = -1;
		FMemory::Memzero(RuleRecord);
		FMemory::Memzero(RuleEdit);
		bRulesLoaded = true;
	}
	SessMatch = MatchRow;
	MenuMatchFlags = int32(PpvBit | uint32(PpvKindFlags(Kind)));
	RumbleSlots = 4;
	RumbleCount = 4;
	TeamSize[0] = TeamSize[1] = TeamSize[2] = TeamSize[3] = 0;
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV match row %d: kind %d (%X)"), MatchRow, Kind, MenuMatchFlags);
}

void ANMFrontEndGameMode::PpvAfterLastPick()
{
	// the card's own rules back (a Start from RULES leaves its edits behind), then black to func_8013ABD0
	const int32 M = FMath::Clamp(Ppv.Shown, 0, FNMPpvState::Max - 1);
	FMemory::Memcpy(RuleRecord, Ppv.Rec[M].Rules, 12);
	FMemory::Memcpy(RuleEdit, RuleRecord, 12);
	if (KindMode() == 1)
	{
		BuildEntrants();
	}
	PpvCommitEdit();
	NextScreen = ENMFEScreen::Card;
	FadeState = ENMFEFade::ToScreenQuick;
	FadeTimer = -1;
}

void ANMFrontEndGameMode::PpvCommitEdit()
{
	// func_8013ABD0
	const int32 M = FMath::Clamp(Ppv.Shown, 0, FNMPpvState::Max - 1);
	FNMPpvState::FRecord& R = Ppv.Rec[M];
	FMemory::Memcpy(R.Rules, RuleRecord, 12);
	const int32 Slots = NumSlots();
	for (int32 K = 0; K < 4; ++K)
	{
		R.Ids[K] = K < Slots ? SlotId[K] : 0;
		R.Types[K] = K < Slots ? SlotCostume[K] & 3 : 0;
	}
	R.Belt = Belt;
	R.Kind = PpvRowKind(FMath::Clamp(SessMatch, 0, 16));
	Ppv.Defined[M] = true;
	bool bAll = Ppv.Count > 0;
	for (int32 I = 0; I < Ppv.Count; ++I)
	{
		bAll = bAll && Ppv.Defined[I];
	}
	Ppv.State = 1;
	if (bAll)
	{
		PpvSetButtons(0x505);
		Ppv.Cursor = 9;
	}
	else
	{
		PpvSetButtons(0x104);
		Ppv.Cursor = 6;
	}
	MenuMatchFlags = int32(PpvBit | 0x1000u);
	Belt = -1;
	CurSlot = 0;
	FMemory::Memzero(SlotId);
	SeatedChampion = 0;
	ArmEnter(ENMFEScreen::Card);
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV match %d defined: kind %d, %s / %s / %s / %s, belt %d"), M, R.Kind, *RowOf(R.Ids[0]), *RowOf(R.Ids[1]), *RowOf(R.Ids[2]), *RowOf(R.Ids[3]), R.Belt);
}

void ANMFrontEndGameMode::PpvStoreArena()
{
	// the port keeps the arena id of the row (VPW2's venues too)
	Ppv.Arena = ArenaIdNow();
	Sfx(0x402);
	PpvFirstEmpty();
	ArmEnter(ENMFEScreen::Card);
	CutToScreen(ENMFEScreen::Card);
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV arena: %d"), Ppv.Arena);
}

void ANMFrontEndGameMode::PpvStoreNumber()
{
	Ppv.Count = FMath::Clamp(NumTurnTo + 1, 1, FNMPpvState::Max);
	Sfx(0x402);
	PpvFirstEmpty();
	ArmEnter(ENMFEScreen::Card);
	CutToScreen(ENMFEScreen::Card);
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV number: %d matches"), Ppv.Count);
}

// ---- the keyboard (screen 0x1E)

void ANMFrontEndGameMode::PpvOpenKeyboard(int32 Entry)
{
	// func_8013DEE4
	Kb = FNMPpvKeyboard();
	Kb.Entry = Entry;
	Kb.Buffer = Entry == 0x510F ? Ppv.Place : Ppv.Event;
	Kb.Caret = 0;
	Kb.Col = 15;
	Kb.Row = 5;
	Kb.bDecisionOff = Kb.Buffer.IsEmpty();
	Kb.Highlight = Kb.bDecisionOff ? 5 : 4;
	ArmEnter(ENMFEScreen::Keyboard);
	CutToScreen(ENMFEScreen::Keyboard);
}

void ANMFrontEndGameMode::StepKeyboard(const FMenuPad& P)
{
	if (!bInputOpen)
	{
		return;
	}
	++Kb.Pulse;
	const int32 Len = NMPpvTables().Entry[Kb.Entry == 0x510F ? 1 : 0][1];
	const auto CellChar = [this]() -> TCHAR
	{
		const char* S = NMPpvTables().Grid[FMath::Clamp(Kb.Row, 0, 5)];
		const int32 I = Kb.Col + (Kb.Col > 4 ? 1 : 0) + (Kb.Col > 9 ? 1 : 0);
		return I < int32(FCStringAnsi::Strlen(S)) ? TCHAR(S[I]) : TCHAR(' ');
	};
	if (Kb.Col == 15)
	{
		Kb.Highlight = Kb.Row;
		if (P.Repeat & KUp)
		{
			Kb.Col = Kb.Row == 4 ? 0 : 5;
			Kb.Row = 5;
			Sfx(0x401);
		}
		else if (P.Repeat & KDown)
		{
			Kb.Col = Kb.Row == 4 ? 0 : 5;
			Kb.Row = 0;
			Sfx(0x401);
		}
		else if (P.Repeat & (KLeft | KRight))
		{
			if (!(Kb.Row == 4 && Kb.bDecisionOff))
			{
				Kb.Row = Kb.Row == 5 ? 4 : 5;
			}
			Sfx(0x406);
		}
		else if (P.Pressed & KA)
		{
			PpvKeyboardDone(Kb.Row == 4);
			return;
		}
		else if (P.Pressed & KB)
		{
			if (Kb.Row != 5)
			{
				Kb.Row = 5;
				Sfx(0x406);
			}
			else
			{
				PpvKeyboardDone(false);
				return;
			}
		}
		else if (P.Pressed & KStart)
		{
			if (Kb.Row == 4)
			{
				PpvKeyboardDone(true);
				return;
			}
			PpvKeyboardDone(false);
			return;
		}
		PpvKeyboardTail();
		return;
	}
	Kb.Highlight = 8;
	constexpr int32 Cols = 15, Rows = 6;
	if (P.Repeat & KUp)
	{
		Sfx(0x406);
		if (--Kb.Row < 0)
		{
			if (Kb.Col < 5) { Kb.Col = 15; Kb.Row = 4; }
			else if (Kb.Col < 10) { Kb.Col = 15; Kb.Row = 5; }
			else { Kb.Row = 5; }
		}
	}
	else if (P.Repeat & KDown)
	{
		Sfx(0x406);
		if (++Kb.Row >= Rows)
		{
			if (Kb.Col < 5) { Kb.Col = 15; Kb.Row = 4; }
			else if (Kb.Col < 10) { Kb.Col = 15; Kb.Row = 5; }
			else { Kb.Row = 0; }
		}
	}
	else if (P.Repeat & KLeft)
	{
		Kb.Col = Kb.Col - 1 < 0 ? Cols - 1 : Kb.Col - 1;
		Sfx(0x406);
	}
	else if (P.Repeat & KRight)
	{
		Kb.Col = Kb.Col + 1 >= Cols ? 0 : Kb.Col + 1;
		Sfx(0x406);
	}
	else if (P.Pressed & KA)
	{
		const TCHAR C = CellChar();
		if (Kb.Caret < Kb.Buffer.Len())
		{
			Kb.Buffer[Kb.Caret] = C;
		}
		else
		{
			Kb.Buffer.AppendChar(C);
		}
		if (Kb.Caret < Len - 1)
		{
			++Kb.Caret;
		}
		Sfx(0x405);
	}
	else if (P.Pressed & KB)
	{
		if (Kb.Buffer.IsEmpty())
		{
			Kb.Col = 15;
			Kb.Row = 5;
		}
		else if (Kb.Caret >= Kb.Buffer.Len())
		{
			Kb.Buffer.LeftChopInline(1);
			Kb.Caret = FMath::Max(0, Kb.Caret - 1);
		}
		else
		{
			Kb.Buffer.RemoveAt(Kb.Caret, 1);
		}
		Sfx(0x403);
	}
	else if (P.Pressed & KCRight)
	{
		Kb.Buffer.InsertAt(FMath::Min(Kb.Caret, Kb.Buffer.Len()), TEXT(' '));
		Kb.Buffer.LeftInline(Len);
		Sfx(0x405);
		if (Kb.Caret < Len - 1 && Kb.Caret < Kb.Buffer.Len())
		{
			++Kb.Caret;
		}
	}
	else if (P.Pressed & KR)
	{
		if (Kb.Caret < Len - 1 && Kb.Caret < Kb.Buffer.Len())
		{
			++Kb.Caret;
			Sfx(0x403);
		}
	}
	else if (P.Pressed & int32(ENMButton::L))
	{
		if (Kb.Caret != 0)
		{
			--Kb.Caret;
			Sfx(0x403);
		}
	}
	else if (P.Pressed & KStart)
	{
		Kb.Col = 15;
		Kb.Row = 4;
		Sfx(0x401);
	}
	PpvKeyboardTail();
}

void ANMFrontEndGameMode::PpvKeyboardTail()
{
	FString Trimmed = Kb.Buffer;
	Trimmed.TrimEndInline();
	Kb.bDecisionOff = Trimmed.IsEmpty();
	if (Kb.bDecisionOff && Kb.Highlight == 4)
	{
		Kb.Highlight = 5;
	}
	if (Kb.Col == 15)
	{
		Kb.Highlight = Kb.bDecisionOff && Kb.Row == 4 ? 5 : Kb.Row;
	}
}

void ANMFrontEndGameMode::PpvKeyboardDone(bool bDecision)
{
	if (bDecision)
	{
		FString Trimmed = Kb.Buffer;
		Trimmed.TrimEndInline();
		if (Trimmed.IsEmpty())
		{
			Sfx(0x403);
			return;
		}
		(Kb.Entry == 0x510F ? Ppv.Place : Ppv.Event) = Kb.Buffer.Left(20);
		Sfx(0x402);
		PpvFirstEmpty();
		UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV keyboard: %s = \"%s\""), Kb.Entry == 0x510F ? TEXT("place") : TEXT("event"), *Kb.Buffer);
	}
	else
	{
		Sfx(0x403);
	}
	ArmEnter(ENMFEScreen::Card);
	CutToScreen(ENMFEScreen::Card);
}

// ---- playing a match

void ANMFrontEndGameMode::PpvSetupMatch(int32 Match)
{
	// func_8013AA48
	const FNMPpvState::FRecord& R = Ppv.Rec[FMath::Clamp(Match, 0, FNMPpvState::Max - 1)];
	MenuMatchFlags = int32(PpvBit | uint32(PpvKindFlags(R.Kind)));
	Belt = R.Belt;
	SessMatch = -1;
	FMemory::Memzero(SlotId);
	FMemory::Memzero(SlotCostume);
	for (int32 K = 0; K < 4; ++K)
	{
		SlotId[K] = R.Ids[K];
		SlotCostume[K] = R.Types[K] & 3;
		Controller[K] = 1;
	}
	TeamSize[0] = TeamSize[1] = TeamSize[2] = TeamSize[3] = 0;
	if (R.Kind == 2)
	{
		RumbleCount = 40;
		RumbleSlots = 4;
		SessCount = 40;
		BuildEntrants();
	}
	else
	{
		RumbleCount = RumbleSlots = 4;
	}
	CurSlot = NumSlots();
	SeatedChampion = Belt >= 0 ? ChampionId(Belt) : 0;
	SeatedPartner = 0;
	if (Belt == 1 && IsTagKind())
	{
		UNMGameInstance* ChampGI = UNMGameInstance::Get(this);
		const FNMChampion* Champ = ChampGI ? &ChampGI->Champion(1) : nullptr;
		SeatedPartner = Champ && !Champ->PartnerRow.IsEmpty() ? IdOfRow(Champ->PartnerRow) : 0;
	}
	bPlayerWritten = true;
	bPpvRows = true;
	bRematch = false;
	FMemory::Memcpy(RuleRecord, R.Rules, 12);
	FMemory::Memcpy(RuleEdit, RuleRecord, 12);
	bRulesLoaded = true;
	if (UNMGameInstance* GI = UNMGameInstance::Get(this))
	{
		if (Ppv.Arena >= 0)
		{
			GI->LastArena = Ppv.Arena;
		}
	}
}

void ANMFrontEndGameMode::PpvPlay()
{
	if (Ppv.Playing < 0 || Ppv.Playing >= Ppv.Count || Ppv.Rec[Ppv.Playing].Result != 0)
	{
		return;
	}
	const int32 Kind = Ppv.Rec[Ppv.Playing].Kind;
	if (!PpvKindPlayable(Kind))
	{
		// every kind plays: only a damaged record's kind gets here
		Sfx(0x403);
		UE_LOG(LogNMFEPpv, Warning, TEXT("NMPPV match %d is kind %d, which the port can't play"), Ppv.Playing, Kind);
		return;
	}
	PpvSetupMatch(Ppv.Playing);
	Sfx(0x402);
	bPpvRulesView = true;
	RuleRow = 0;
	ArmEnter(ENMFEScreen::Rules);
	CutToScreen(ENMFEScreen::Rules);
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV match %d: kind %d, %s vs %s, belt %d, arena %d"), Ppv.Playing, Kind, *RowOf(SlotId[0]), *RowOf(SlotId[1]), Belt, Ppv.Arena);
}

void ANMFrontEndGameMode::StepPpvRulesView(const FMenuPad& P)
{
	if (!bInputOpen)
	{
		return;
	}
	bPromptAsked = true;
	if (P.Pressed & (KA | KStart))
	{
		Sfx(0x402);
		PpvNoteRules();
		bPpvRulesView = false;
		PpvRowsUp();
		BeginToScreen(ENMFEScreen::Matchup);
	}
	else if (P.Pressed & KBack)
	{
		Sfx(0x403);
		bPpvRulesView = false;
		PpvShowState(0);
		ArmEnter(ENMFEScreen::Card);
		CutToScreen(ENMFEScreen::Card);
	}
}

void ANMFrontEndGameMode::PpvRowsUp()
{
	bPpvRows = true;
	PpvRow = 0;
	while (PpvRow < PlayerRowCount() - 1 && !PlayerRowEnabled(PpvRow))
	{
		++PpvRow;
	}
}

void ANMFrontEndGameMode::StepPpvRows(const FMenuPad& P)
{
	const int32 N = PlayerRowCount();
	const auto Try = [&](int32 To)
	{
		if (To >= 0 && To < N && PlayerRowEnabled(To) && To != PpvRow)
		{
			PpvRow = To;
			Sfx(0x401);
			return true;
		}
		return false;
	};
	if (P.Repeat & KUp)
	{
		for (int32 T = PpvRow - 2; T >= 0 && !Try(T); T -= 2) {}
	}
	else if (P.Repeat & KDown)
	{
		for (int32 T = PpvRow + 2; T < N && !Try(T); T += 2) {}
	}
	else if (P.Repeat & KLeft)
	{
		Try((PpvRow & 1) ? PpvRow - 1 : PpvRow + 1);
	}
	else if (P.Repeat & KRight)
	{
		Try((PpvRow & 1) ? PpvRow - 1 : PpvRow + 1);
	}
	if (P.Pressed & (KA | KStart))
	{
		WritePlayerRow(PpvRow);
		bPpvRows = false;
		Sfx(0x402);
		UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV matchup row %d: pads %d %d %d %d"), PpvRow, Controller[0], Controller[1], Controller[2], Controller[3]);
	}
	else if (P.Pressed & KBack)
	{
		Sfx(0x403);
		bPpvRows = false;
		bPpvRulesView = true;
		RuleRow = 0;
		ArmEnter(ENMFEScreen::Rules);
		BeginToScreen(ENMFEScreen::Rules);
	}
}

void ANMFrontEndGameMode::PpvNoteRules()
{
	// the part of the commit Skip reads later, stale: the rule word, the time index, the count-out, the kind flags
	const FNMMatchRules Rules = FNMMatchRules::FromRecord(RuleRecord, MenuMatchFlags & ~int32(PpvBit));
	PpvSimWord = int32(Rules.RuleWord());
	PpvSimTime = TimeIndex[FMath::Clamp(Rules.TimeLimitOption, 0, 5)];
	PpvSimCountOut = Rules.RingOutCount();
	PpvSimFlags = MenuMatchFlags & ~int32(PpvBit);
}

// ---- results

int32 ANMFrontEndGameMode::PpvResultCode(int32 Decision, int32 Kind) const
{
	// func_80138360: one-on-one 1 / 2 / 3 (none); tag and handicap 1 team A, 2 team B, 3 none; triple threat the winner's slot + 1
	// (0xF none) and the loser
	const uint32 W = uint32(PpvKindWord(Kind)), D = uint32(Decision);
	if (D == 0)
	{
		return 0;
	}
	if (W & 4)
	{
		int32 C = (D & 1) ? 1 : (D & 2) ? 2 : (D & 4) ? 3 : 0xF;
		C |= (D & 0x10) ? 4 : (D & 0x20) ? 8 : (D & 0x40) ? 0xC : 0;
		return C;
	}
	if (W & 0xA)
	{
		return (D & 0x200) ? 1 : (D & 0x100) ? 2 : 3;
	}
	return (D & 1) ? 1 : (D & 2) ? 2 : 3;
}

void ANMFrontEndGameMode::PpvWriteResult(int32 Code, int32 Minutes, int32 Seconds, int32 Decision, int32 WinnerId, int32 WinnerType)
{
	// func_80139554
	FNMPpvState::FRecord& R = Ppv.Rec[FMath::Clamp(Ppv.Playing, 0, FNMPpvState::Max - 1)];
	R.Minutes = Minutes;
	R.Seconds = Seconds;
	R.Result = Code;
	R.Method = 0xF0 + KotrDecisionIndex(Decision, (PpvSimFlags & 0x1000) != 0);
	R.WinnerId = 0;
	if (R.Kind == 2 && Code != 5)
	{
		R.WinnerId = WinnerId;
		R.Result = (WinnerType & 3) + 1;
	}
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV result match %d: code %d, %d:%02d, decision %X, method %X, winner %s"), Ppv.Playing, R.Result, Minutes, Seconds, Decision,
		R.Method - 0xF0, *RowOf(R.WinnerId));
}

void ANMFrontEndGameMode::PpvSkip()
{
	// Skip: the match set up as Match does, then the simulation, the result into the card, saved, no scene. The card's own rules
	// are NOT loaded on this path: the method and the time come from whatever the last commit left. The cursor stays on Skip
	if (Ppv.Playing < 0 || Ppv.Playing >= Ppv.Count || Ppv.Rec[Ppv.Playing].Result != 0)
	{
		return;
	}
	const uint8 Kept[12] = { RuleRecord[0], RuleRecord[1], RuleRecord[2], RuleRecord[3], RuleRecord[4], RuleRecord[5], RuleRecord[6], RuleRecord[7], RuleRecord[8],
		RuleRecord[9], RuleRecord[10], RuleRecord[11] };
	PpvSetupMatch(Ppv.Playing);
	FMemory::Memcpy(RuleRecord, Kept, 12);   // func_8013AA48 doesn't load the record's rules
	FMemory::Memcpy(RuleEdit, Kept, 12);
	bPpvRows = false;
	PpvSimulate();
	PpvStoreBlock();
	const int32 Cursor = Ppv.Cursor;
	PpvShowState(0);
	Ppv.Cursor = PpvButton(Cursor - 9) != 0 ? Cursor : 9;
	MenuMatchFlags = int32(PpvBit | 0x1000u);
	Belt = -1;
	Sfx(0x402);
}

void ANMFrontEndGameMode::PpvSimulate()
{
	// func_8013843C, with NM's generator and the stale rule word / time / count-out
	const FNMPpvState::FRecord& Rec = Ppv.Rec[Ppv.Playing];
	const uint32 Kind = uint32(PpvKindWord(Rec.Kind));
	const uint32 Rules = uint32(PpvSimWord);
	const int32 TimeIdx = FMath::Clamp(PpvSimTime, 0, 5), CountOut = PpvSimCountOut;
	uint32 Decision = 0;
	if ((Kind & 0x204) == 0)
	{
		// seven draws: < 4 a point for A, < 8 for B, else neither; the most wins
		const int32 Mod = (TimeIdx != 0 || CountOut != 0) ? 11 : 8;
		int32 A = 0, B = 0, C = 0;
		for (int32 I = 0; I < 7; ++I)
		{
			const int32 R = int32(PpvRand()) % Mod;
			if (R < 4) { ++A; } else if (R < 8) { ++B; } else { ++C; }
		}
		Decision = 0x201;
		if ((A < B || A < C) && (Decision = 0x102, B < A || B < C))
		{
			Decision = 0x1000;
		}
	}
	else
	{
		const int32 R = int32(PpvRand()) % 4;
		Decision = R == 1 ? 2 : R == 0 ? 1 : R == 2 ? 4 : 8;
		if (Kind & 4)
		{
			if (Decision == 2) { Decision = (PpvRand() & 1) ? 0x10 : 0x40; }
			else if (Decision == 1) { Decision = (PpvRand() & 1) ? 0x20 : 0x40; }
			else if (Decision == 4) { Decision = (PpvRand() & 1) ? 0x10 : 0x20; }
			else { Decision = 0xF; }
		}
	}
	int32 TimeSecs = 0;
	bool bTimeDone = false;
	if (Decision == 0x1000)
	{
		if (int32(PpvRand()) % 8 < 4)
		{
			if (TimeIdx != 0) { Decision |= 0x8000; }
			else if (CountOut != 0) { Decision |= 0x100000; }
		}
		else if (CountOut != 0)
		{
			Decision |= 0x100000;
		}
		else if (TimeIdx != 0)
		{
			Decision |= 0x8000;
		}
		else
		{
			TimeSecs = int32(NMKotrTables().SimMinutes[0]) * 60;
			bTimeDone = true;
		}
	}
	else if (Kind & 0x40) { Decision |= 0x40000; }
	else if (Kind & 0x100) { Decision |= 0x1000000; }
	else if (Kind & 0x10) { Decision |= 0x2000000; }
	else
	{
		int32 List[10];
		for (int32 I = 0; I < 9; ++I)
		{
			List[I] = NMKotrTables().SimMethods[I];
		}
		for (int32 I = 0; I < 9; ++I)
		{
			const int32 X = int32(PpvRand()) % 9, Y = int32(PpvRand()) % 9;
			Swap(List[X], List[Y]);
		}
		List[9] = 6;
		for (int32 I = 0; I < 10; ++I)
		{
			bool bDone = true;
			switch (List[I])
			{
			case 0: bDone = TimeIdx != 0 && (Rules & 0x20000); if (bDone) { Decision |= 0x800; } break;
			case 1: bDone = (Rules & 0x10) != 0; if (bDone) { Decision |= 0x2000; } break;
			case 2: bDone = (Rules & 0x1001) != 0; if (bDone) { Decision |= 0x10000; } break;
			case 3: bDone = CountOut != 0 || (Rules & 0x400); if (bDone) { Decision |= 0x80000; } break;
			case 4: bDone = (Rules & 0x20) != 0; if (bDone) { Decision |= 0x4000; } break;
			case 5: bDone = (Rules & 0x2000) != 0; if (bDone) { Decision |= 0x20000; } break;
			default: Decision = 0x1000; break;
			}
			if (bDone)
			{
				break;
			}
		}
	}
	if (!bTimeDone)
	{
		const int32 Limit = int32(NMKotrTables().SimMinutes[TimeIdx]) * 60;
		TimeSecs = Limit;
		if ((Decision & 0x8800) == 0 && Limit > 60)
		{
			TimeSecs = int32(PpvRand()) % (Limit - 60) + 60;
		}
	}
	int32 WinnerId = 0, WinnerType = 0;
	if (Kind & 0x200)
	{
		// func_80137E40: the Rumble's eliminations; every position's last entrant is written N - 4 + position whatever happened
		int32 Slot[4] = { 0, 1, 2, 3 };
		const int32 N = FMath::Max(RumbleCount, 4);
		uint32 S2 = 0, S3 = 0;
		for (int32 Next = 4; Next < N + 3; ++Next)
		{
			S2 = (S2 + PpvRand()) & 3;
			while (Slot[S2] >= N)
			{
				S2 = (S2 + PpvRand()) & 3;
			}
			do
			{
				S3 = (S3 + PpvRand()) & 3;
			} while (S3 == S2);
			if (Slot[S3] < N)
			{
				PpvRand();   // the statistics' draw (never shown)
			}
			PpvRand();       // the human / CPU toggle's draw (never shown)
			Slot[S2] = Next;
		}
		Decision = 0;
		for (int32 M = 0; M < 4; ++M)
		{
			if (Slot[M] < N)
			{
				Decision = M == 0 ? 1 : M == 1 ? 2 : M == 2 ? 4 : 8;
			}
		}
	}
	const int32 Code = PpvResultCode(int32(Decision), Rec.Kind);
	if (Kind & 0x200)
	{
		const int32 E = FMath::Clamp(RumbleCount - 4 + (Code - 1), 0, NumEntrants() - 1);
		WinnerId = GetEntrantId(E);
		WinnerType = GetEntrantType(E);
	}
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV skip match %d: kind word %X, rule word %X, time %d, count-out %d: decision %X, %d:%02d, code %d"), Ppv.Playing, Kind, Rules, TimeIdx,
		CountOut, Decision, TimeSecs / 60, TimeSecs % 60, Code);
	PpvWriteResult(Code, TimeSecs / 60, TimeSecs % 60, int32(Decision), WinnerId, WinnerType);
}

// ---- after a match

void ANMFrontEndGameMode::PpvFromMatch(const FNMMatchSetup& S, bool bDecided)
{
	PpvLoadBlock();
	Ppv.State = 2;
	Ppv.Playing = FMath::Clamp(S.PpvMatch, 0, FNMPpvState::Max - 1);
	Ppv.Shown = Ppv.Playing;
	MenuMatchFlags = S.MatchFlags & ~int32(NMMatchType::Belt);
	PpvSimWord = 0;
	PpvSetupMatch(Ppv.Playing);
	PpvNoteRules();
	bPpvRows = false;
	PostDecision = S.Decision;
	PostMinutes = S.ResultMinutes;
	PostSeconds = S.ResultSeconds;
	PostWinner = S.Winner;
	bPostTitleKept = S.bTitleKept;
	PostBelt = Belt = S.Belt;
	if (!bDecided)
	{
		UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV match %d quit: still to play"), Ppv.Playing);
		Belt = PostBelt = -1;
		PpvShowState(0);
		ArmEnter(ENMFEScreen::Card);
		NextScreen = ENMFEScreen::Card;
		ApplyScreen();
		return;
	}
	if (S.MatchFlags & 0x4000)
	{
		RestoreRumble(S);
		MenuMatchFlags = int32(PpvBit | 0x4000u);
		EnterResult();
		UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV match %d (Rumble) decided: %X"), Ppv.Playing, S.Decision);
		NextScreen = ENMFEScreen::Result;
		ApplyScreen();
		return;
	}
	const int32 Shift = IsRefKind() ? 1 : 0;
	for (int32 I = 0; I < MatchWrestlers(); ++I)
	{
		SlotId[I + Shift] = S.WrestlerId[I];
		SlotCostume[I + Shift] = S.Costume[I];
		Controller[I + Shift] = S.Controller[I];
	}
	PostWinnerTeam = S.WinnerTeam;
	if (Shift)
	{
		SlotId[0] = S.RefId;
		SlotCostume[0] = S.RefCostume;
		Controller[0] = 1;
	}
	CurSlot = NumSlots();
	if (S.bRules)
	{
		FMemory::Memcpy(RuleRecord, S.Rules, sizeof(RuleRecord));
		FMemory::Memcpy(RuleEdit, RuleRecord, sizeof(RuleEdit));
	}
	bRematch = true;
	PostCursor = 0;
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV match %d decided: %X, %d:%02d"), Ppv.Playing, S.Decision, S.ResultMinutes, S.ResultSeconds);
	NextScreen = ENMFEScreen::PostMatch;
	ApplyScreen();
	FadeState = ENMFEFade::EnterModels;
}

void ANMFrontEndGameMode::PpvPostQuit()
{
	const int32 Kind = Ppv.Rec[FMath::Clamp(Ppv.Playing, 0, FNMPpvState::Max - 1)].Kind;
	const int32 Code = PpvResultCode(PostDecision, Kind);
	int32 WinnerId = 0, WinnerType = 0;
	if (Kind == 2)
	{
		WriteRumbleChampion();
		if (const UNMGameInstance* GI = UNMGameInstance::Get(this))
		{
			const FNMRumbleSlotResult& R = GI->Setup.RumbleResult[FMath::Clamp(Code - 1, 0, NM::MaxBodies - 1)];
			WinnerId = R.WrestlerId != 0 ? R.WrestlerId : IdOfRow(R.Row);
			WinnerType = R.Costume & 3;
		}
	}
	else
	{
		WriteChampion();
	}
	PpvSimFlags = MenuMatchFlags & ~int32(PpvBit);
	PpvWriteResult(Code, PostMinutes, PostSeconds, PostDecision, WinnerId, WinnerType);
	PpvStoreBlock();
	PpvShowState(0);
	Belt = PostBelt = -1;
	bRematch = false;
	ArmEnter(ENMFEScreen::Card);
	BeginToScreen(ENMFEScreen::Card);
}

// ---- the scenes and the way out

void ANMFrontEndGameMode::PpvToScene(int32 Scene)
{
	PpvEndScene = Scene;
	PpvEndTimer = 0;
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV to scene %d (arena %d)"), Scene, Ppv.Arena);
}

void ANMFrontEndGameMode::StepPpvLeaving()
{
	++PpvEndTimer;
	if (PpvEndScene == 0)
	{
		Fade = FMath::Min(Fade + 8, 0xFF);
		if (Fade >= 0xFF)
		{
			const int32 ExitPage = GetMenuMode() == 8 ? 1 : 0;
			PpvEndTimer = -1;
			bPpvOptions = false;
			MenuMatchFlags = 0x1000;
			MainPage = ExitPage;
			if (UNMGameInstance* GI = UNMGameInstance::Get(this))
			{
				GI->MainPage = ExitPage;
			}
			Belt = -1;
			MainCursor[ExitPage] = 0;
			EnterCount[MainPage] = 0x88;
			EnterStep[MainPage] = 0x10;
			CutToScreen(ENMFEScreen::Main);
		}
		return;
	}
	if (PpvEndScene < 0)
	{
		Fade = FMath::Max(Fade - 0x40, -0xFF);
		if (Fade <= -0xFF)
		{
			PpvEndTimer = -1;
			PpvEndScene = 0;
			MenuMatchFlags = 0x1000;
			MainPage = 0;
			if (UNMGameInstance* GI = UNMGameInstance::Get(this))
			{
				GI->MainPage = 0;
			}
			MainCursor[0] = 2;
			EnterCount[MainPage] = 0x88;
			EnterStep[MainPage] = 0x10;
			NextScreen = ENMFEScreen::Main;
			ApplyScreen();
			FadeState = ENMFEFade::FromBlackQuick;
		}
		return;
	}
	Fade = FMath::Max(Fade - 0x10, -0xFF);
	if (Fade > -0xFF || bTravelling)
	{
		return;
	}
	bTravelling = true;
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	const int32 Arena = Ppv.Arena >= 0 ? Ppv.Arena : NMArena::Raw;
	if (GI)
	{
		FNMMatchSetup& S = GI->Setup;
		S = FNMMatchSetup();
		S.bActive = true;
		S.Arena = Arena;
		S.MatchFlags = int32(PpvBit);
		S.PpvScene = PpvEndScene;
		S.PpvMatch = 0;
		GI->LastArena = Arena;
		GI->Entry = ENMFrontEndEntry::PpvScene;
	}
	if (Music)
	{
		Music->Stop();
	}
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV scene %d: the map of arena %d"), PpvEndScene, Arena);
	UGameplayStatics::OpenLevel(this, NMArena::MapOf(Arena), true, TEXT("game=/Script/PRJAKI.NMPpvSceneGameMode"));
}

void ANMFrontEndGameMode::PpvFromScene(const FNMMatchSetup& S)
{
	if (S.PpvScene == 4)
	{
		MenuMatchFlags = 0x1000;
		MainPage = 0;
		if (UNMGameInstance* GI = UNMGameInstance::Get(this))
		{
			GI->MainPage = 0;
		}
		MainCursor[0] = 0;
		Belt = -1;
		UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV the show is over: the Multi Play page"));
		NextScreen = ENMFEScreen::Main;
		ApplyScreen();
		return;
	}
	Ppv = FNMPpvState();
	PpvShowState(0);
	ArmEnter(ENMFEScreen::Card);
	UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV the show begins: match %d"), Ppv.Playing);
	NextScreen = ENMFEScreen::Card;
	ApplyScreen();
}

// ---- Options from the card

void ANMFrontEndGameMode::StepPpvOptions(const FMenuPad& P)
{
	if (PpvEndTimer >= 0)
	{
		StepPpvLeaving();
		return;
	}
	if (!bInputOpen)
	{
		return;
	}
	constexpr int32 Rows = 8;
	const auto Leave = [this](int32 Which)
	{
		CommitOptions();
		Sfx(0x402);
		if (Which == 0)
		{
			const ENMFEScreen Back = GetMenuMode() == 8 ? ENMFEScreen::Story : ENMFEScreen::Card;
			bPpvOptions = false;
			ArmEnter(Back);
			CutToScreen(Back);
			return;
		}
		PpvEndScene = 0;
		PpvEndTimer = 0;
		UE_LOG(LogNMFEPpv, Log, TEXT("NMPPV exit: the card stays saved"));
	};
	if (P.Pressed & KBack)
	{
		if (PpvOptionsCursor != 0)
		{
			PpvOptionsCursor = 0;
			OptionRow = Rows;
			Sfx(0x401);
		}
		return;
	}
	if (PpvOptionsCursor >= 0)
	{
		if (P.Repeat & (KLeft | KRight))
		{
			PpvOptionsCursor ^= 1;
			Sfx(0x401);
		}
		else if (P.Repeat & KUp)
		{
			PpvOptionsCursor = -1;
			OptionRow = Rows - 1;
			Sfx(0x401);
		}
		else if (P.Repeat & KDown)
		{
			PpvOptionsCursor = -1;
			OptionRow = 0;
			Sfx(0x401);
		}
		else if (P.Pressed & (KA | KStart))
		{
			Leave(PpvOptionsCursor);
		}
		return;
	}
	if (P.Pressed & KStart)
	{
		Leave(0);
		return;
	}
	if (P.Repeat & (KLeft | KRight))
	{
		const int32 N = PpvT().Counts[FMath::Clamp(OptionRow, 0, 7)];
		OptionEdit[OptionRow] = (OptionEdit[OptionRow] + ((P.Repeat & KRight) ? 1 : N - 1)) % N;
		Sfx(0x405);
	}
	if (P.Repeat & KUp)
	{
		if (OptionRow == 0)
		{
			PpvOptionsCursor = 0;
			OptionRow = Rows;
		}
		else
		{
			--OptionRow;
		}
		Sfx(0x401);
	}
	else if ((P.Repeat & KDown) || (P.Pressed & KA))
	{
		if (OptionRow >= Rows - 1)
		{
			PpvOptionsCursor = 0;
			OptionRow = Rows;
		}
		else
		{
			++OptionRow;
		}
		Sfx(0x401);
	}
}

// ---- the dev way in

void ANMFrontEndGameMode::PpvProbe()
{
	// -NMFEStart=ppv: the mode's entry as the main menu row makes it. -NMFEPpvCard="<event>|<place>|<arena>|<kind>:<row>/<row>[/...][:belt],..."
	// writes a card into the save first, -NMFEPpvPlayed=n gives its first n matches a made-up result, -NMFEPpvRules=<12 bytes> their rules
	FString Card;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMFEPpvCard="), Card, false))
	{
		TArray<FString> Parts;
		Card.ParseIntoArray(Parts, TEXT("|"), false);
		if (Parts.Num() >= 4)
		{
			Ppv = FNMPpvState();
			Ppv.Event = Parts[0].Left(20);
			Ppv.Place = Parts[1].Left(20);
			Ppv.Arena = FCString::Atoi(*Parts[2]);
			TArray<FString> Matches;
			Parts[3].ParseIntoArray(Matches, TEXT(","));
			Ppv.Count = FMath::Clamp(Matches.Num(), 1, FNMPpvState::Max);
			for (int32 I = 0; I < Ppv.Count; ++I)
			{
				TArray<FString> F;
				Matches[I].ParseIntoArray(F, TEXT(":"), false);
				FNMPpvState::FRecord& R = Ppv.Rec[I];
				R.Kind = F.Num() > 0 ? FMath::Clamp(FCString::Atoi(*F[0]), 0, 16) : 0;
				if (F.Num() > 1)
				{
					TArray<FString> Rows;
					F[1].ParseIntoArray(Rows, TEXT("/"));
					for (int32 K = 0; K < 4 && K < Rows.Num(); ++K)
					{
						R.Ids[K] = IdOfRow(Rows[K]);
						R.Types[K] = 0;
					}
				}
				R.Belt = F.Num() > 2 ? FCString::Atoi(*F[2]) : -1;
			}
			// -NMFEPpvRules=b0,b1,..,b11: every record's 12 rule bytes
			FString RuleList;
			TArray<FString> Bytes;
			if (FParse::Value(FCommandLine::Get(), TEXT("NMFEPpvRules="), RuleList, false) && RuleList.ParseIntoArray(Bytes, TEXT(",")) > 0)
			{
				for (int32 I = 0; I < Ppv.Count; ++I)
				{
					for (int32 B = 0; B < 12 && B < Bytes.Num(); ++B)
					{
						Ppv.Rec[I].Rules[B] = uint8(FCString::Atoi(*Bytes[B]));
					}
				}
			}
			int32 Played = 0;
			FParse::Value(FCommandLine::Get(), TEXT("NMFEPpvPlayed="), Played);
			for (int32 I = 0; I < Played && I < Ppv.Count; ++I)
			{
				Ppv.Rec[I].Result = 1;
				Ppv.Rec[I].Minutes = 3;
				Ppv.Rec[I].Seconds = 21;
				Ppv.Rec[I].Method = 0xF3;
			}
			PpvStoreBlock();
		}
	}
	EnterPpv();
	FadeState = ENMFEFade::None;
	Fade = 0;
	MenuMatchFlags = int32(PpvBit | 0x1000u);
	PpvOpen();
	NextScreen = ENMFEScreen::Card;
}

// ---- the drawing: common pieces

namespace
{
	FString GlyphName(TCHAR Font, TCHAR C) { return FString::Printf(TEXT("txt_ch_%c_%02X"), Font, int32(C) & 0xFF); }
	int32 SpaceAdvance(TCHAR Font) { return NMPpvTables().SpaceAdvance[Font == TEXT('b') ? 1 : Font == TEXT('k') ? 2 : 0]; }

	const FSlotRect* LayoutOf(int32 Kind)
	{
		switch (Kind)
		{
		case 3: case 4: case 8: case 9: case 15: case 16: return PpvT().LayoutThree;
		case 1: case 7: case 14: return PpvT().LayoutTag;
		case 2: return PpvT().LayoutRumble;
		case 10: return PpvT().LayoutRef1;
		case 11: return PpvT().LayoutRef3;
		case 12: return PpvT().LayoutRefH;
		default: return PpvT().LayoutTwo;
		}
	}
	// text on the card's items: the rasteriser's texel against the item unit
	constexpr float TextUnit = 68.f / 96.f;
	const FLinearColor Orange = FLinearColor(FColor(255, 144, 0));
}

float UNMFrontEndWidget::TypedWidth(const FString& Text, TCHAR Font, float* OutHeight)
{
	float W = 0.f, H = 0.f;
	bool bAny = false;
	for (const TCHAR C : Text)
	{
		if (C == TEXT(' '))
		{
			W += float(SpaceAdvance(Font));
			continue;
		}
		if (UTexture2D* G = Tex(GlyphName(Font, C)))
		{
			W += float(G->GetSizeX()) - 3.f;
			H = FMath::Max(H, float(G->GetSizeY()));
			bAny = true;
		}
	}
	if (OutHeight)
	{
		*OutHeight = H > 0.f ? H : (Font == TEXT('b') ? 27.f : 17.f);
	}
	return bAny ? W + 3.f : W;
}

float UNMFrontEndWidget::PutTyped(const FString& Text, TCHAR Font, float X, float Y, float SX, float SY, const FLinearColor& Color, bool bCentre)
{
	// NM's rasteriser lays a string's glyphs each at the last one's x + its width - 3, a space at the font's own advance; drawn
	// glyph by glyph, later over earlier
	float H = 0.f;
	const float W = TypedWidth(Text, Font, &H);
	float At = bCentre ? X - W * SX * 0.5f : X;
	const float Top = Y - H * SY * 0.5f;
	for (const TCHAR C : Text)
	{
		if (C == TEXT(' '))
		{
			At += float(SpaceAdvance(Font)) * SX;
			continue;
		}
		if (UTexture2D* G = Tex(GlyphName(Font, C)))
		{
			Put(G, At, Top, At + float(G->GetSizeX()) * SX, Top + float(G->GetSizeY()) * SY, Color);
			At += (float(G->GetSizeX()) - 3.f) * SX;
		}
	}
	return W * SX;
}

void UNMFrontEndWidget::PutTypedFit(const FString& Text, TCHAR Font, float X0, float Y0, float X1, float Y1, float Span, const FLinearColor& Color)
{
	float H = 0.f;
	const float W = TypedWidth(Text, Font, &H);
	if (W <= 0.f)
	{
		return;
	}
	const float SX = (X1 - X0) / FMath::Max(Span, W), SY = (Y1 - Y0) / FMath::Max(H, 1.f);
	PutTyped(Text, Font, (X0 + X1) * 0.5f, (Y0 + Y1) * 0.5f, SX, SY, Color, true);
}

void UNMFrontEndWidget::PutShaded(float X0, float Y0, float X1, float Y1, const FColor& TL, const FColor& TR, const FColor& BL, const FColor& BR)
{
	const float A = AlphaScale;
	const auto V = [&](float X, float Y, FColor C)
	{
		FKotrVert Vx;
		Vx.Pos = FVector2f(X, Y);
		C.A = uint8(FMath::Clamp(float(C.A) * A, 0.f, 255.f));
		Vx.Color = C;
		KotrLineVerts.Add(Vx);
	};
	V(X0, Y0, TL);
	V(X1, Y0, TR);
	V(X0, Y1, BL);
	V(X1, Y1, BR);
}

// ---- the card screen

void UNMFrontEndWidget::DrawPpvSetupRows(const ANMFrontEndGameMode* GM, int32 Alpha)
{
	const FNMPpvState& P = GM->GetPpv();
	const float A = float(Alpha) / 255.f;
	const auto Pt = [](int32 I, float& U, float& V) { U = float(NMPpvTables().Shape18[I][0]); V = float(NMPpvTables().Shape18[I][1]); };
	for (int32 Row = 0; Row < 4; ++Row)
	{
		const bool bNoM = Row == 3;
		const float IU = RowU, IV = PpvT().RowV[Row];
		const auto Rect = [&](int32 I0, int32 I1, UTexture2D* T, const FLinearColor& C)
		{
			float U0, V0, U1, V1;
			Pt(I0, U0, V0);
			Pt(I1, U1, V1);
			Put(T, ItemX(IU + U0), ItemY(IV + V0), ItemX(IU + U1), ItemY(IV + V1), C);
		};
		if (P.State == 0 && P.Cursor == Row && Alpha == 255 && GM->GetDialogState() == 0)
		{
			const int32 Pulse = GM->GetGlowPulse();
			const float GX0 = 60.f, GX1 = bNoM ? 160.f : 110.f;
			const float GW = float(int32(float(Pulse) * 1.5f + 3.f)), GH = float(int32(float(Pulse) * 0.5f + 1.f));
			Put(Tex(TEXT("glow_4583")), ItemX(IU + GX0 - GW), ItemY(IV - 7.f - GH), ItemX(IU + GX1 + GW), ItemY(IV + 7.f + GH), Srgb(0, 255, 0));
		}
		UTexture2D* Bar = File(0x4846);
		const FLinearColor White(1.f, 1.f, 1.f, A);
		Rect(0, bNoM ? 2 : 1, Bar, White);
		Rect(bNoM ? 4 : 3, 5, Bar, White);
		Rect(6, bNoM ? 8 : 7, File(PpvT().SetupLabel[Row]), White);
		float U0, V0, U1, V1;
		Pt(bNoM ? 9 : 11, U0, V0);
		Pt(bNoM ? 10 : 12, U1, V1);
		const float X0 = ItemX(IU + U0), X1 = ItemX(IU + U1), Y0 = ItemY(IV + V0), Y1 = ItemY(IV + V1);
		const float Span = bNoM ? 40.f : 230.f;
		const FLinearColor C(Orange.R, Orange.G, Orange.B, A);
		if (Row == 0 || Row == 2)
		{
			PutTypedFit(Row == 0 ? P.Event : P.Place, TEXT('s'), X0, Y0, X1, Y1, Span, C);
		}
		else if (Row == 1 && P.Arena >= 0)
		{
			PutFitSpan(Tex(FString::Printf(TEXT("txt_ppv_arena_s_%d"), P.Arena)), X0, Y0, X1, Y1, Span, C);
		}
		else if (Row == 3 && P.Count > 0)
		{
			PutFitSpan(Tex(FString::Printf(TEXT("txt_ppv_count_%d"), P.Count)), X0, Y0, X1, Y1, Span, C);
		}
	}
}

void UNMFrontEndWidget::DrawPpvHeader(const ANMFrontEndGameMode* GM)
{
	const FNMPpvState& P = GM->GetPpv();
	static const int32 HeaderLabel[3] = { 0x4849, 0x484B, 0x484A };
	for (int32 K = 0; K < 3; ++K)
	{
		const float Y0 = 17.f + 15.f * K;
		Put(File(0x4846), 0.f, Y0, 160.f + 45.f * K, Y0 + 12.f);
		// this line halves what is under it: drawn black at half alpha
		PutFlat(150.f + 45.f * K, 20.f + 15.f * K, RightEdge(), 23.f + 15.f * K, FLinearColor(0.f, 0.f, 0.f, float(0x80) / 255.f));
		Put(File(HeaderLabel[K]), 80.f + 45.f * K, 13.f + 15.f * K, 145.f + 45.f * K, 28.f + 15.f * K);
		const float VY = 20.f + 15.f * K;
		if (K == 2)
		{
			if (P.Arena >= 0)
			{
				PutPlain(Tex(FString::Printf(TEXT("txt_ppv_arena_s_%d"), P.Arena)), 310.f, VY, 280.f, 13.f, Orange);
			}
		}
		else
		{
			float H = 0.f;
			const float W = TypedWidth(K == 0 ? P.Event : P.Place, TEXT('s'), &H);
			PutTyped(K == 0 ? P.Event : P.Place, TEXT('s'), 310.f, VY, W > 280.f ? 280.f / W : 1.f, H > 13.f ? 13.f / H : 1.f, Orange);
		}
	}
	Put(File(0x4847), LeftEdge(), 78.f, RightEdge(), 90.f);
	Put(File(0x45AD), 40.f, 60.f, 65.f, 78.f);
	Put(File(0x45AC), 425.f, 60.f, 450.f, 78.f);
	UTexture2D* Marker = File(0x4858);
	for (int32 I = 0; I < FNMPpvState::Max; ++I)
	{
		const float A = I < P.Count ? 1.f : float(0x80) / 255.f;
		const float X = 22.f * I;
		if (I == P.Shown)
		{
			Put(Marker, 70.f + X, 60.f, 110.f + X, 76.f, FLinearColor(1.f, 1.f, 1.f, A));
			PutPlain(Tex(FString::Printf(TEXT("txt_ppv_ord_%d"), I)), 90.f + X, 68.f, 38.f, 12.f, FLinearColor(1.f, 1.f, 1.f, A));
		}
		else
		{
			const float X0 = I < P.Shown ? 75.f + X : 90.f + X;
			PutUV(Marker, X0, 64.f, X0 + 15.f, 72.f, 0.f, 1.f, 1.f, 0.f, FLinearColor(1.f, 1.f, 1.f, A));
		}
	}
}

void UNMFrontEndWidget::DrawPpvPanel(const ANMFrontEndGameMode* GM, int32 Alpha)
{
	const FNMPpvState& P = GM->GetPpv();
	const int32 M = FMath::Clamp(P.Shown, 0, FNMPpvState::Max - 1);
	const FNMPpvState::FRecord& R = P.Rec[M];
	const float A = float(Alpha) / 255.f;
	const FLinearColor White(1.f, 1.f, 1.f, A);
	const auto X = [](float U) { return ItemX(PanelU + U); };
	const auto Y = [](float V) { return ItemY(PanelV + V); };
	const auto Text = [&](UTexture2D* T, float U0, float V0, float U1, float V1, const FLinearColor& C)
	{
		if (!T)
		{
			return;
		}
		const float W = FMath::Min(float(T->GetSizeX()) * TextUnit, U1 - U0), H = float(T->GetSizeY()) * TextUnit;
		const float CU = (U0 + U1) * 0.5f, CV = (V0 + V1) * 0.5f;
		Put(T, X(CU - W * 0.5f), Y(CV - H * 0.5f), X(CU + W * 0.5f), Y(CV + H * 0.5f), C);
	};
	if (R.Ids[0] == 0)
	{
		Text(Tex(TEXT("txt_ppv_nodata")), -91.f, 0.f, 91.f, 24.f, White);
		return;
	}
	const int32 Kind = FMath::Clamp(R.Kind, 0, 16);
	Put(File(PpvT().KindLabel[Kind]), X(-42.f), Y(-30.f), X(42.f), Y(-15.f), White);
	if (R.Belt >= 0 && R.Belt < 7)
	{
		Put(File(PpvT().BeltPictureOf[R.Belt]), X(-42.f), Y(-15.f), X(42.f), Y(3.f), White);
		Put(File(PpvT().BeltNameOf[R.Belt]), X(-84.f), Y(-48.f), X(0.f), Y(-36.f), White);
		Put(File(0x4854), X(0.f), Y(-48.f), X(84.f), Y(-36.f), White);
	}
	const FSlotRect* L = LayoutOf(Kind);
	const bool bRef = Kind >= 10 && Kind <= 12;
	for (int32 S = 0; S < 4; ++S)
	{
		const int16* PR = L[S].P;
		if (PR[2] == PR[0] || R.Ids[S] == 0)
		{
			continue;
		}
		Put(File(0x459A), X(PR[0] - 4.f), Y(PR[1] - 4.f), X(PR[2] + 4.f), Y(PR[3] + 4.f), bRef && S == 0 ? Srgb(0x29, 0xFF, 0xF9, 0.5f * A) : Srgb(6, 6, 6, 0.5f * A));
	}
	for (int32 S = 0; S < 4; ++S)
	{
		const int16* PR = L[S].P;
		const int16* NR = L[S].N;
		if (PR[2] == PR[0] || R.Ids[S] == 0)
		{
			continue;
		}
		Put(ANMFrontEndGameMode::Portrait(R.Ids[S], R.Types[S]), X(PR[0]), Y(PR[1]), X(PR[2]), Y(PR[3]), White);
		Text(Tex(FString::Printf(TEXT("txt_short_%d_%d"), R.Ids[S], R.Types[S] & 3)), NR[0], NR[1], NR[2], NR[3], FLinearColor(Orange.R, Orange.G, Orange.B, A));
	}
	if (bRef)
	{
		Put(File(0x45AF), X(59.f), Y(-31.f), X(108.f), Y(-21.f), White);
		Put(File(0x45B0), X(59.f), Y(-31.f), X(108.f), Y(-21.f), Srgb(0x29, 0xFF, 0xF9, 0.5f * A));
	}
	const auto Vs = [&](float U0, float U1)
	{
		Put(File(0x4848), X(U0), Y(14.f), X(U1), Y(28.f), White);
		Put(File(0x459E), X(U0), Y(14.f), X(U1), Y(28.f), White);
	};
	switch (Kind)
	{
	case 2: break;
	case 3: case 8: case 11: case 15: Vs(-56.f, -28.f); Vs(28.f, 56.f); break;
	case 4: case 9: case 16: Put(File(0x45AE), X(-49.f), Y(14.f), X(-35.f), Y(28.f), White); Vs(28.f, 56.f); break;
	default: Vs(-14.f, 14.f); break;
	}
	if (R.Result == 0)
	{
		return;
	}
	const auto Mark = [&](bool bWin, int32 Col, int32 Row)
	{
		Put(File(bWin ? 0x4855 : 0x4857), X(PpvT().MarkCol[Col][0]), Y(PpvT().MarkRow[Row][0]), X(PpvT().MarkCol[Col][1]), Y(PpvT().MarkRow[Row][1]),
			bWin ? Srgb(255, 255, 127, A) : White);
	};
	const int32 Code = R.Result;
	const auto Draw = [&]() { Text(Tex(TEXT("txt_ppv_draw")), -42.f, -15.f, 42.f, 3.f, White); };
	switch (Kind)
	{
	case 2:
	{
		// 1 .. 4 = the winner's Type + 1: the W on the card slot whose index is that Type, not on who won
		static const int32 Col[4] = { 0, 1, 3, 4 }, Row[4] = { 0, 2, 2, 0 };
		const int32 S = FMath::Clamp(Code - 1, 0, 3);
		Mark(true, Col[S], Row[S]);
		break;
	}
	case 3: case 8: case 15: case 11:
	{
		const int32 Row = Kind == 11 ? 2 : 1;
		if (Code == 0xF) { Draw(); break; }
		static const int32 Col[4] = { 0, 0, 2, 4 };
		if (Code & 3) { Mark(true, Col[Code & 3], Row); }
		if (Code & 0xC) { Mark(false, Col[(Code >> 2) & 3], Row); }
		break;
	}
	case 4: case 9: case 16:
		if (Code == 1) { Mark(true, 1, 1); Mark(false, 4, 1); }
		else if (Code == 2) { Mark(true, 4, 1); Mark(false, 1, 1); }
		else { Draw(); }
		break;
	case 10:
		if (Code == 1) { Mark(true, 1, 2); Mark(false, 3, 2); }
		else if (Code == 2) { Mark(true, 3, 2); Mark(false, 1, 2); }
		else { Draw(); }
		break;
	case 12:
		if (Code == 1) { Mark(true, 1, 1); Mark(false, 3, 2); }
		else if (Code == 2) { Mark(true, 3, 2); Mark(false, 1, 1); }
		else { Draw(); }
		break;
	default:
		if (Code == 1) { Mark(true, 1, 1); Mark(false, 3, 1); }
		else if (Code == 2) { Mark(true, 3, 1); Mark(false, 1, 1); }
		else { Draw(); }
		break;
	}
}

void UNMFrontEndWidget::DrawPpvButtons(const ANMFrontEndGameMode* GM, int32 Alpha)
{
	const FNMPpvState& P = GM->GetPpv();
	const float A = float(Alpha) / 255.f;
	const int32 Pulse = GM->GetGlowPulse();
	for (int32 I = 0; I < 3; ++I)
	{
		const int32 Id = GM->PpvButton(I);
		if (Id == 0)
		{
			continue;
		}
		const float BX = ItemX(PpvT().ButtonU[I]), BY = ItemY(ButtonV);
		if (P.Cursor == 9 + I && Alpha == 255 && GM->GetDialogState() == 0)
		{
			const float GW = float(40 + int32(float(Pulse) * 1.5f + 3.f)), GH = float(7 + int32(float(Pulse) * 0.5f + 1.f));
			Put(Tex(TEXT("glow_4583")), BX - GW * ItemSX, BY - GH * ItemSY, BX + GW * ItemSX, BY + GH * ItemSY, Srgb(0, 255, 0));
		}
		Put(File(ButtonPlate(Id)), BX - 40.f * ItemSX, BY - 7.f * ItemSY, BX + 40.f * ItemSX, BY + 7.f * ItemSY, FLinearColor(1.f, 1.f, 1.f, A));
		PutInBox(Tex(ButtonText(Id)), BX - 30.f * ItemSX, BY - 6.f * ItemSY, BX + 30.f * ItemSX, BY + 6.f * ItemSY, FLinearColor(1.f, 1.f, 1.f, A));
	}
}

void UNMFrontEndWidget::DrawCard(const ANMFrontEndGameMode* GM)
{
	const FNMPpvState& P = GM->GetPpv();
	const int32 Alpha = GM->GetRowsAlpha(ENMFEScreen::Card);
	if (P.State == 0)
	{
		PutBand(TEXT("band_ppv_setup"));
		DrawHeader(0, 0x4498);
		DrawPpvSetupRows(GM, Alpha);
	}
	else
	{
		Put(Tex(TEXT("band_ppv_card")), 0.f, 0.f, 480.f, 240.f);
		DrawPpvHeader(GM);
		DrawPpvPanel(GM, Alpha);
	}
	DrawPpvButtons(GM, Alpha);
	PutOverlayText(TEXT("txt_kr_option"), 440.f, 208.f, GM->GetPromptAlpha(), true);
	DrawDialog(GM);
}

// ---- the keyboard

void UNMFrontEndWidget::DrawKeyboard(const ANMFrontEndGameMode* GM)
{
	const FNMPpvKeyboard& K = GM->GetKeyboard();
	const int32 Alpha = GM->GetRowsAlpha(ENMFEScreen::Keyboard);
	const float A = float(Alpha) / 255.f;
	PutBand(TEXT("band_tabs"));
	DrawHeader(0, 0x4498);
	AlphaScale = A;
	{
		const float LU = 0.f, LV = -25.f;
		UTexture2D* Title = Tex(K.Entry == 0x510F ? TEXT("txt_ppv_kb_place") : TEXT("txt_ppv_kb_event"));
		if (Title)
		{
			const float W = float(Title->GetSizeX()), H = float(Title->GetSizeY());
			const float U0 = LU + NMPpvTables().Shape3A[0][0], U1 = LU + NMPpvTables().Shape3A[1][0];
			PutUV(Title, ItemX(U0), ItemY(LV - 7.f), ItemX(U0 + (U1 - U0) * FMath::Min(W, 48.f) / 48.f), ItemY(LV + 7.f), 0.f, 0.f, FMath::Min(1.f, 48.f / W),
				FMath::Min(1.f, 15.f / H));
		}
		const int32 Len = 20;
		const float X0 = LU + NMPpvTables().Shape3A[2][0], Width = float(NMPpvTables().Shape3A[3][0] - NMPpvTables().Shape3A[2][0]);
		const float Canvas = float(Len * 14 + 4);
		for (int32 I = 0; I < Len; ++I)
		{
			const float C0 = X0 + Width * float(I * 14) / Canvas + 1.f, C1 = X0 + Width * float((I + 1) * 14) / Canvas + 1.f;
			PutShaded(ItemX(C0), ItemY(LV - 6.f), ItemX(C1), ItemY(LV + 8.f), FColor(255, 255, 255, 52), FColor(255, 255, 255, 18), FColor(255, 255, 255, 18),
				FColor(255, 255, 255, 0));
		}
		if (K.Col < 15)
		{
			const int32 I = FMath::Clamp(K.Caret, 0, Len - 1);
			const float C0 = X0 + Width * float(I * 14) / Canvas + 1.f, C1 = X0 + Width * float((I + 1) * 14) / Canvas + 1.f;
			const float L = ItemX(C0), R = ItemX(C1), T = ItemY(LV - 6.f), B = ItemY(LV + 8.f);
			const FColor Red(255, 0, 0, 255), Light(0xB4, 0xB9, 0xC3, 255), Green(0x1C, 0x8D, 0x2B, 255);
			PutShaded(L, T, R, B, Red, Red, Red, Red);
			PutShaded(L + 1.f, T + 1.f, R - 1.f, B - 1.f, Light, Green, Green, Light);
		}
		const float K0 = Width / Canvas;
		float At = X0 + 1.f;
		for (int32 I = 0; I < K.Buffer.Len() && I < Len; ++I)
		{
			const TCHAR C = K.Buffer[I];
			if (C != TEXT(' '))
			{
				if (UTexture2D* G = Tex(GlyphName(TEXT('k'), C)))
				{
					PutUV(G, ItemX(At), ItemY(LV - 7.f), ItemX(At + float(G->GetSizeX()) * K0), ItemY(LV + 7.f), 0.f, 0.f, 1.f, 15.f / float(G->GetSizeY()));
				}
			}
			At += 14.f * K0;
		}
	}
	{
		const float GU = -105.f, GV = -11.f;
		const auto CellU = [](int32 C) { return float(2 * C + (C > 4 ? 1 : 0) + (C > 9 ? 1 : 0)) * 6.5f; };
		if (K.Col < 15)
		{
			const float U0 = GU + CellU(K.Col), U1 = U0 + 13.f, V0 = GV + 14.f * K.Row, V1 = V0 + 14.f;
			Put(nullptr, ItemX(U0 - 3.f), ItemY(V0 - 2.5f), ItemX(U1 + 3.f), ItemY(V1 + 2.5f), Srgb(0x22, 0x80, 0x38, A));
			Put(nullptr, ItemX(U0 - 1.5f), ItemY(V0 - 1.f), ItemX(U1 + 1.5f), ItemY(V1 + 1.f), Srgb(0x33, 0xBD, 0x54, A));
		}
		for (int32 Row = 0; Row < 6; ++Row)
		{
			const char* S = NMPpvTables().Grid[Row];
			for (int32 C = 0; C < 15; ++C)
			{
				const int32 I = C + (C > 4 ? 1 : 0) + (C > 9 ? 1 : 0);
				if (I >= int32(FCStringAnsi::Strlen(S)) || S[I] == ' ')
				{
					continue;
				}
				if (UTexture2D* G = Tex(GlyphName(TEXT('k'), TCHAR(S[I]))))
				{
					const float W = float(G->GetSizeX()) * 207.f / 225.f;
					const float CU = GU + CellU(C) + 6.5f, CV = GV + 14.f * Row + 7.f;
					Put(G, ItemX(CU - W * 0.5f), ItemY(CV - 7.f), ItemX(CU + W * 0.5f), ItemY(CV + 7.f), FLinearColor(1.f, 1.f, 1.f, A));
				}
			}
		}
	}
	{
		const int32 Pulse = GM->GetGlowPulse();
		static const float BU[2] = { -79.f, -6.f };
		for (int32 I = 0; I < 2; ++I)
		{
			const bool bOff = I == 0 && K.bDecisionOff;
			const float BX = ItemX(BU[I]), BY = ItemY(101.f);
			const float BA = bOff ? 0.5f : 1.f;
			if (K.Highlight == 4 + I && Alpha == 255 && !bOff)
			{
				const float GW = float(21 + int32(float(Pulse) * 1.5f + 3.f)), GH = float(7 + int32(float(Pulse) * 0.5f + 1.f));
				Put(Tex(TEXT("glow_4583")), BX - GW * ItemSX, BY - GH * ItemSY, BX + GW * ItemSX, BY + GH * ItemSY, Srgb(0, 255, 0));
			}
			const FLinearColor C = bOff ? Srgb(128, 128, 128, BA) : FLinearColor(1.f, 1.f, 1.f, BA);
			Put(File(I == 0 ? 0x4585 : 0x4587), BX - 21.f * ItemSX, BY - 7.f * ItemSY, BX + 21.f * ItemSX, BY + 7.f * ItemSY, C);
			PutInBox(Tex(I == 0 ? TEXT("txt_btn_decision") : TEXT("txt_ppv_btn_cancel")), BX - 24.f * ItemSX, BY - 7.f * ItemSY, BX + 24.f * ItemSX, BY + 7.f * ItemSY, C);
		}
	}
	AlphaScale = 1.f;
}

// ---- MATCH, the matchup's rows, Options

void UNMFrontEndWidget::DrawPpvMatchRows(const ANMFrontEndGameMode* GM, int32 Alpha, bool bLive)
{
	for (int32 I = 0; I < 17; ++I)
	{
		const int32 Col = ColumnOf(I);
		const FPpvRow& R = PpvT().PpvRows[I];
		PutLabelRow(GM, File(R.File), PpvT().ColumnU[Col], -35.f + 18.f * float(I - PpvT().ColumnFirst[Col]), float(R.HalfW), bLive && I == GM->GetMatchRow(),
			ANMFrontEndGameMode::PpvKindPlayable(R.Kind), Alpha);
	}
}

void UNMFrontEndWidget::DrawPpvMatchupRows(const ANMFrontEndGameMode* GM)
{
	for (int32 I = 0; I < GM->PlayerRowCount(); ++I)
	{
		const float X = ItemX((I & 1) ? 60.f : -60.f), Y = ItemY(-30.f + 23.f * float(I >> 1));
		const bool bEnabled = GM->PlayerRowEnabled(I);
		const bool bFocus = I == GM->GetPpvRow() && bEnabled;
		if (bFocus)
		{
			const int32 P = GM->GetGlowPulse();
			const float GW = float(50 + int32(float(P) * 1.5f + 3.f)), GH = float(10 + int32(float(P) * 0.5f + 1.f));
			Put(Tex(TEXT("glow_4583")), X - GW * ItemSX, Y - GH * ItemSY, X + GW * ItemSX, Y + GH * ItemSY, Srgb(0, 255, 0));
		}
		const FLinearColor C = bFocus ? Srgb(255, 144, 0) : bEnabled ? FLinearColor::White : Srgb(128, 128, 128, 0.5f);
		const TCHAR* Tiles[7] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };
		const int32 N = GM->PlayerRowTiles(I, Tiles);
		if (N == 1)
		{
			const float HW = bFocus ? 27.f : 23.f, HH = bFocus ? 7.f : 6.f;
			Put(Tex(Tiles[0]), X - HW * ItemSX, Y - HH * ItemSY, X + HW * ItemSX, Y + HH * ItemSY, C);
			continue;
		}
		for (int32 T = 0; T < N; ++T)
		{
			const float P = ANMFrontEndGameMode::PlayerTileCentre(N, T);
			const float Half = bFocus ? 18.f : 16.f, HH = bFocus ? 7.f : 6.f;
			const float U0 = float(FMath::TruncToInt((P - Half) * 0.5625f)), U1 = float(FMath::TruncToInt((P + Half) * 0.5625f));
			Put(Tex(Tiles[T]), X + U0 * ItemSX, Y - HH * ItemSY, X + U1 * ItemSX, Y + HH * ItemSY, C);
		}
	}
}

void UNMFrontEndWidget::DrawPpvOptionsButtons(const ANMFrontEndGameMode* GM)
{
	static const int32 Ids[2] = { 0x61C, 0x628 };
	const int32 Alpha = GM->GetRowsAlpha(ENMFEScreen::Options);
	const float A = float(Alpha) / 255.f;
	const int32 Pulse = GM->GetGlowPulse();
	for (int32 I = 0; I < 2; ++I)
	{
		const float BX = ItemX(PpvT().ButtonU[I]), BY = ItemY(ButtonV);
		if (GM->GetPpvOptionsButton() == I && Alpha == 255)
		{
			const float GW = float(40 + int32(float(Pulse) * 1.5f + 3.f)), GH = float(7 + int32(float(Pulse) * 0.5f + 1.f));
			Put(Tex(TEXT("glow_4583")), BX - GW * ItemSX, BY - GH * ItemSY, BX + GW * ItemSX, BY + GH * ItemSY, Srgb(0, 255, 0));
		}
		Put(File(ButtonPlate(Ids[I])), BX - 40.f * ItemSX, BY - 7.f * ItemSY, BX + 40.f * ItemSX, BY + 7.f * ItemSY, FLinearColor(1.f, 1.f, 1.f, A));
		PutInBox(Tex(ButtonText(Ids[I])), BX - 30.f * ItemSX, BY - 6.f * ItemSY, BX + 30.f * ItemSX, BY + 6.f * ItemSY, FLinearColor(1.f, 1.f, 1.f, A));
	}
}

