// King of the Ring's menu screens (Docs/PRJAKI_KingOfTheRing.md); the crowning scene is NMKotrCrown.cpp.

#include "FrontEnd/NMFrontEnd.h"
#include "FrontEnd/NMMenuScreensData.h"
#include "Core/NMTableAsset.h"

#include "Arena/NMArena.h"
#include "Core/NMGameInstance.h"
#include "Match/NMMatchRules.h"
#include "Components/AudioComponent.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

#include "FrontEnd/NMFrontEndTables.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMFEKotr, Log, All);

namespace
{
	constexpr int32 KUp = 0x800, KDown = 0x400, KLeft = 0x200, KRight = 0x100;
	constexpr int32 KA = int32(ENMButton::A), KB = int32(ENMButton::B), KStart = int32(ENMButton::Start), KL = int32(ENMButton::L), KR = int32(ENMButton::R);
	constexpr int32 KCUp = int32(ENMButton::CUp), KCDown = int32(ENMButton::CDown), KCLeft = int32(ENMButton::CLeft), KCRight = int32(ENMButton::CRight);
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

	// MATCH in mode 3 (0x8014FE1C)
	struct FKotrRow { int32 File; int32 HalfW; int32 Kind; int32 Remembered; };
	struct FKotrTTables
	{
		FKotrRow KotrRows[5] = {};
		int32 Counts[8] = {};
	};
	const FKotrTTables& KotrT()
	{
		static TNMTableCache<FKotrTTables> Cache;
		return Cache.Get([](FKotrTTables& T)
		{
			const UNMMenuScreensData& D = UNMMenuScreensData::Get();
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Files = [](const TArray<TSoftObjectPtr<UTexture2D>>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = UNMMenuScreensData::FileOf(L[I]); } };
			const auto Rect = [](const FNMMenuRect& R, int32* Out) { Out[0] = R.Left; Out[1] = R.Top; Out[2] = R.Right; Out[3] = R.Bottom; };
			(void)Ints; (void)Floats; (void)Files; (void)Rect;
			for (int32 I = 0; I < 5 && I < D.KotrRows.Num(); ++I) { T.KotrRows[I] = { UNMMenuScreensData::FileOf(D.KotrRows[I].Label), D.KotrRows[I].HalfWidth, D.KotrRows[I].Kind, D.KotrRows[I].Record }; }
			Ints(D.OptionChoices, T.Counts, 8);
		});
	}

	// func_8012EC60
	int32 ButtonId(int32 Set, int32 Index)
	{
		static const int32 Sets[8][3] = { { 0, 0, 0 }, { 0x61A, 0x619, 0 }, { 0x642, 0, 0 }, { 0x642, 0x648, 0x649 }, { 0x642, 0, 0x642 }, { 0x623, 0x625, 0 }, { 0x624, 0x625, 0 },
			{ 0x623, 0, 0 } };
		return (Set & 0x80) && Index >= 0 && Index < 3 ? Sets[Set & 7][Index] : 0;
	}
	const TCHAR* ButtonText(int32 Id)
	{
		switch (Id)
		{
		case 0x61A: return TEXT("txt_kr_btn_continue");
		case 0x619: return TEXT("txt_kr_btn_newgame");
		case 0x642: return TEXT("txt_btn_decision");
		case 0x648: return TEXT("txt_kr_btn_allplayer");
		case 0x649: return TEXT("txt_kr_btn_allcpu");
		case 0x623: return TEXT("txt_kr_btn_match");
		case 0x624: return TEXT("txt_kr_btn_watch");
		case 0x625: return TEXT("txt_kr_btn_skip");
		case 0x61C: return TEXT("txt_kr_btn_quit");
		case 0x627: return TEXT("txt_kr_btn_rules");
		case 0x628: return TEXT("txt_kr_btn_exit");
		default: return nullptr;
		}
	}
	int32 ButtonPlate(int32 Id)
	{
		return Id == 0x619 || Id == 0x628 ? 0x4587 : (Id == 0x648 || Id == 0x649 || Id == 0x625 || Id == 0x627) ? 0x4586 : 0x4585;
	}
	const float ButtonU[3] = { -99.f, -33.f, 33.f };
	constexpr float ButtonV = 101.f;

	// D_801500F8
	inline int32 TplA(int32 N, int32 I) { return NMKotrTables().Template[FMath::Clamp(N, 0, 16)][FMath::Clamp(I, 0, 14)][0]; }
	inline int32 TplB(int32 N, int32 I) { return NMKotrTables().Template[FMath::Clamp(N, 0, 16)][FMath::Clamp(I, 0, 14)][1]; }
	inline int32 TplNext(int32 N, int32 I) { return uint8(NMKotrTables().Template[FMath::Clamp(N, 0, 16)][FMath::Clamp(I, 0, 14)][2]); }   // func_801300F8
	inline int32 TplPage(int32 N, int32 I) { return NMKotrTables().Template[FMath::Clamp(N, 0, 16)][FMath::Clamp(I, 0, 14)][3]; }          // func_80130124

	// D_801500BC
	const int32 TimeIndex[6] = { 1, 2, 3, 4, 5, 0 };
	constexpr uint32 KotrBit = NMMatchType::KingOfTheRing;
}

bool ANMFrontEndGameMode::KotrSlots(int32 N, int32 Match, FIntPoint& A, FIntPoint& B, FIntPoint& W)
{
	if (N < 3 || N > 16 || Match < 0 || Match > N - 2)
	{
		return false;
	}
	if (N >= 9 && Match == N - 2)
	{
		// the final of a two-half tree is in neither half's table: its slots are the semi-finals' spots
		FIntPoint A1, B1, W1, A2, B2, W2;
		if (!KotrSlots(N, N - 4, A1, B1, W1) || !KotrSlots(N, N - 3, A2, B2, W2))
		{
			return false;
		}
		A = W1;
		B = W2;
		W = FIntPoint(0, 24);
		return true;
	}
	if (!NMKotrTables().HasPos[N][Match])
	{
		return false;
	}
	const int16* P = NMKotrTables().Pos[N][Match];
	A = FIntPoint(P[0], P[1]);
	B = FIntPoint(P[2], P[3]);
	W = FIntPoint(P[4], P[5]);
	return true;
}

int32 ANMFrontEndGameMode::KotrItemEntrant(int32 Item) const
{
	if (Item >= 1 && Item <= 8)
	{
		return Item - 1 < Kr.Left ? Item - 1 : -1;
	}
	if (Item >= 9 && Item <= 16)
	{
		return Item - 9 < Kr.Right ? Kr.Left + Item - 9 : -1;
	}
	return -1;
}

FVector2D ANMFrontEndGameMode::KotrItemPos(int32 Item) const
{
	// func_80130150
	const bool bRight = Item >= 9;
	const int32 K = bRight ? Item - 9 : Item - 1;
	const int32 Size = bRight ? Kr.Right : Kr.Left;
	FVector2D P(bRight ? 432.f - (Kr.Count == 9 ? 120.f : 0.f) : -432.f, float(-32 + 16 * K + (8 - Size) * 8));
	if (Kr.SwapCount > 0 && Kr.Lift >= 0 && Kr.Lift2 >= 0)
	{
		const float T = float(Kr.SwapCount) / 12.f;
		if (Item == Kr.Lift + 1)
		{
			P = Kr.SwapTo + (Kr.SwapFrom - Kr.SwapTo) * T;
		}
		else if (Item == Kr.Lift2 + 1)
		{
			P = Kr.SwapFrom + (Kr.SwapTo - Kr.SwapFrom) * T;
		}
	}
	P.X += float(Kr.Scroll);
	return P;
}

int32 ANMFrontEndGameMode::KotrButton(int32 Index) const
{
	return ButtonId(Kr.Buttons, Index);
}

int32 ANMFrontEndGameMode::KotrDecisionIndex(int32 Word, bool bSingleKind)
{
	// func_80109EF8, in its order
	const uint32 W = uint32(Word);
	if (W & 0x1000000) { return 0xE; }
	if (W & 0x2000000) { return 0xF; }
	if (W & 0x40000) { return 0xC; }
	if (W & 0x800) { return 0; }
	if (W & 0x2000) { return 2; }
	if (W & 0x4000) { return 3; }
	if (W & 0x10000) { return 5; }
	if (W & 0x20000) { return 0xD; }
	if (W & 0x80000) { return 6; }
	if (W & 0x8000) { return 4; }
	if (W & 0x100000) { return 7; }
	if (W & 0x200000) { return 8; }
	if (W & 0x400000) { return 9; }
	return bSingleKind && (W & 0xE0000000) ? 0xB : 1;
}

void ANMFrontEndGameMode::EnterKotr()
{
	Kr = FNMKotrState();
	KotrSelectSlots = 0;
	bKotrOptions = bRulesLocked = false;
	KotrEndTimer = -1;
	KotrChampion = -1;
	ArmEnter(ENMFEScreen::Bracket);
	if (KotrLoadBlock())
	{
		KotrResumeState();
		UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR resume: kind %X, %d entrants, belt %d, arena %d"), Kr.Kind, Kr.Count, Kr.Belt, Kr.Arena);
		CutToScreen(ENMFEScreen::Bracket);
		return;
	}
	Kr.Count = 16;
	Kr.HiA = Kr.HiB = 0;
	BuildMatchTab();
	CutToScreen(ENMFEScreen::Match);
}

void ANMFrontEndGameMode::KotrCommitMatchRow()
{
	// func_8012D918
	const FKotrRow& R = KotrT().KotrRows[FMath::Clamp(MatchRow, 0, 4)];
	Kr.Kind = R.Kind;
	MenuMatchFlags = KotrKindFlags(R.Kind);
}

int32 ANMFrontEndGameMode::KotrKindFlags(int32 Kind)
{
	return int32(KotrBit | ((Kind & 0x40) ? NMMatchType::Ladder : 0u) | ((Kind & 0x10) ? NMMatchType::Cage : 0u) | ((Kind & 2) ? NMMatchType::Tag : NMMatchType::Single));
}

void ANMFrontEndGameMode::BuildKotrNumber()
{
	int32 N = SessCount;
	if (N < 3)
	{
		UNMGameInstance* GI = UNMGameInstance::Get(this);
		N = GI ? GI->Remembered(RememberedIndex()).Count : -1;
	}
	if (N < 3)
	{
		N = 16;
	}
	NumAsked = NumShown = NumTurnTo = FMath::Clamp(N - 1, 2, 15);
	NumTurnPos = NumTurnVel = 0;
}

void ANMFrontEndGameMode::StoreKotrNumber()
{
	// func_8012E9F0
	Kr.Count = SessCount = FMath::Clamp(NumTurnTo + 1, 3, 16);
	Kr.HiA = Kr.HiB = 0;
	KotrSelectSlots = (Kr.Kind & 2) ? 2 * Kr.Count : Kr.Count;
	UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR number: %d entrants"), Kr.Count);
}

void ANMFrontEndGameMode::KotrResetRecords()
{
	// func_80130028
	for (int32 I = 0; I < FNMKotrState::Max; ++I)
	{
		FNMKotrState::FRecord& R = Kr.Rec[I];
		R = FNMKotrState::FRecord();
		if (I < Kr.Count - 1)
		{
			R.A = TplA(Kr.Count, I);
			R.B = TplB(Kr.Count, I);
		}
	}
}

void ANMFrontEndGameMode::KotrPlacePlates(bool bReset)
{
	// func_80130150
	if (bReset)
	{
		Kr.Scroll = NMKotrTables().PageScroll[0];
		Kr.Page = 0;
	}
	Kr.ScrollVel = 0;
	Kr.bTreeHidden = true;
	Kr.bPlatesShown = true;
	for (int32& T : Kr.Tag)
	{
		T = 0;
	}
	Kr.HiA = 0;
	Kr.HiB = -1;
}

void ANMFrontEndGameMode::KotrEnterSeeding()
{
	// func_80130718
	KotrHalves(Kr.Count, Kr.Left, Kr.Right);
	KotrPlacePlates(true);
	KotrResetRecords();
	Kr.HiA = Kr.HiB = -1;
	Kr.Current = -1;
	Kr.Move = 0;
	Kr.Phase = 0;
	Kr.Lift = Kr.Lift2 = -1;
	Kr.SwapCount = 0;
	Kr.MoverEntrant = -1;
	Kr.Pending = 0;
	Kr.bResume = false;
	Kr.Cursor = 20;
	KotrSetButtons(0x83);
}

void ANMFrontEndGameMode::KotrBracketPhase()
{
	// func_80130888
	KotrPlacePlates(false);
	KotrStepMatch(2);
	Kr.bTreeHidden = false;
	Kr.bPlatesShown = false;
	Kr.MoverEntrant = -1;
	Kr.Cursor = 20;
	Kr.bResume = false;
	KotrMatchButtons();
	Kr.Phase = 1;
	Kr.Scroll = NMKotrTables().PageScroll[FMath::Clamp(Kr.Page, 0, 6)];
	Kr.ScrollVel = 0;
}

void ANMFrontEndGameMode::KotrResumeState()
{
	// func_801326E0(-0x61A)
	KotrBracketPhase();
	Kr.HiA = Kr.HiB = 0x10;
	KotrSetButtons(0x81);
	Kr.Current = -1;
	Kr.Cursor = 20;
	Kr.bResume = true;
}

void ANMFrontEndGameMode::KotrRebuild()
{
	// func_80130D54
	KotrPlacePlates(true);
	Kr.Page = TplPage(Kr.Count, Kr.Current);
	Kr.bTreeHidden = false;
	Kr.bPlatesShown = false;
	Kr.MoverEntrant = -1;
	Kr.HiA = Kr.Current >= 0 ? Kr.Rec[Kr.Current].A : -1;
	Kr.HiB = Kr.Current >= 0 ? Kr.Rec[Kr.Current].B : -1;
	Kr.Cursor = 20;
	Kr.Phase = 1;
	Kr.bResume = false;
	KotrMatchButtons();
	Kr.Scroll = NMKotrTables().PageScroll[FMath::Clamp(Kr.Page, 0, 6)];
	Kr.ScrollVel = 0;
}

int32 ANMFrontEndGameMode::KotrStepMatch(int32 Dir)
{
	// func_80130E98
	if (Dir == 0 || Kr.Count < 3)
	{
		return 0;
	}
	if (Dir == 2)
	{
		Kr.Current = -1;
	}
	const int32 Last = Kr.Count - 2;
	int32 U = Kr.Current;
	for (int32 Guard = 0; Guard < 64; ++Guard)
	{
		if (Dir < 0)
		{
			U = U - 1 < 0 ? Last : U - 1;
		}
		else
		{
			U = U + 1 > Last ? 0 : U + 1;
		}
		const bool bAgain = U != Kr.Current && (Kr.Rec[U].A < 0 || Kr.Rec[U].B < 0 || (Dir == 2 && Kr.Rec[U].Result != 0));
		if (!bAgain)
		{
			break;
		}
	}
	Kr.Current = U;
	if (Dir == 2)
	{
		Kr.HiA = Kr.Rec[U].A;
		Kr.HiB = Kr.Rec[U].B;
		Kr.Page = TplPage(Kr.Count, U);
	}
	return U;
}

void ANMFrontEndGameMode::KotrSetButtons(int32 Set)
{
	Kr.Buttons = Set;
}

void ANMFrontEndGameMode::KotrMatchButtons()
{
	// func_80130814
	const auto PadOf = [this](int32 E) { return E >= 0 && E < FNMKotrState::Max ? Kr.Pads[E] : 0; };
	if (PadOf(Kr.HiA) + PadOf(Kr.HiB) == 0)
	{
		KotrSetButtons(0x86);
		return;
	}
	KotrSetButtons(0x87);
	Kr.Cursor = 20;
}

void ANMFrontEndGameMode::KotrAfterLastPick()
{
	const bool bTeams = (Kr.Kind & 2) != 0;
	for (int32 E = 0; E < FNMKotrState::Max; ++E)
	{
		const int32 S = bTeams ? 2 * E : E;
		Kr.Ids[E] = E < Kr.Count ? SlotId[S] : 0;
		Kr.Costumes[E] = E < Kr.Count ? SlotCostume[S] : 0;
		Kr.Ids2[E] = bTeams && E < Kr.Count ? SlotId[S + 1] : 0;
		Kr.Costumes2[E] = bTeams && E < Kr.Count ? SlotCostume[S + 1] : 0;
		Kr.Pads[E] = 0;
	}
	KotrSelectSlots = 0;
	KotrEnterSeeding();
	KrSelectOut = FItemFade();
	KrSelectOut.Alpha = 255;
	KrSelectPage = Page;
	KrRandomOut = 255;
	FString List;
	for (int32 E = 0; E < Kr.Count; ++E)
	{
		List += FString::Printf(TEXT("%s%s/%d"), E ? TEXT(", ") : TEXT(""), *RowOf(Kr.Ids[E]), Kr.Costumes[E] + 1);
		if (bTeams)
		{
			List += FString::Printf(TEXT(" & %s/%d"), *RowOf(Kr.Ids2[E]), Kr.Costumes2[E] + 1);
		}
	}
	UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR entrants (%d, %d left / %d right): %s"), Kr.Count, Kr.Left, Kr.Right, *List);
	ArmEnter(ENMFEScreen::Bracket);
	CutToScreen(ENMFEScreen::Bracket);
}

bool ANMFrontEndGameMode::KotrLoadBlock()
{
	// func_800E3DD0
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	UNMSaveGame* Save = GI ? GI->GetSave() : nullptr;
	if (!Save || Save->Kotr.Kind == 0)
	{
		return false;
	}
	const FNMKotrSave& B = Save->Kotr;
	if ((B.Kind != 1 && B.Kind != 2 && B.Kind != 0x10 && B.Kind != 0x41 && B.Kind != 0x42) || B.Count < 3 || B.Count > 16 || B.Entrants.Num() < FNMKotrState::Max
		|| B.Records.Num() < FNMKotrState::Max)
	{
		UE_LOG(LogNMFEKotr, Warning, TEXT("NMKOTR the saved tournament (kind %X, %d entrants) can't be played here: ignored"), B.Kind, B.Count);
		return false;
	}
	Kr.Kind = B.Kind;
	Kr.Count = B.Count;
	Kr.Belt = B.Belt >= 0 && B.Belt < UNMSaveGame::NumTitles ? B.Belt : -1;
	Kr.Arena = B.Arena;
	KotrHalves(Kr.Count, Kr.Left, Kr.Right);
	for (int32 E = 0; E < FNMKotrState::Max; ++E)
	{
		const FNMKotrEntrant& S = B.Entrants[E];
		Kr.Ids[E] = S.Row.IsEmpty() ? 0 : IdOfRow(S.Row);
		Kr.Costumes[E] = S.Costume & 3;
		Kr.Ids2[E] = S.PartnerRow.IsEmpty() ? 0 : IdOfRow(S.PartnerRow);
		Kr.Costumes2[E] = S.PartnerCostume & 3;
		Kr.Pads[E] = S.Pad;
		const FNMKotrRecord& R = B.Records[E];
		Kr.Rec[E].A = R.A;
		Kr.Rec[E].B = R.B;
		Kr.Rec[E].Minutes = R.Minutes;
		Kr.Rec[E].Seconds = R.Seconds;
		Kr.Rec[E].Result = R.Result;
		Kr.Rec[E].Decision = R.Decision;
	}
	MenuMatchFlags = KotrKindFlags(Kr.Kind);
	if (B.Rules.Num() >= 12)
	{
		FMemory::Memcpy(RuleRecord, B.Rules.GetData(), 12);
		FMemory::Memcpy(RuleEdit, RuleRecord, 12);
	}
	return true;
}

void ANMFrontEndGameMode::KotrStoreBlock()
{
	// func_800E3E64
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (!GI)
	{
		return;
	}
	FNMKotrSave& B = GI->GetSave()->Kotr;
	B.Kind = Kr.Kind;
	B.Belt = Kr.Belt;
	B.Arena = Kr.Arena;
	B.Count = Kr.Count;
	B.Rules.SetNumZeroed(12);
	FMemory::Memcpy(B.Rules.GetData(), RuleRecord, 12);
	B.Entrants.SetNum(FNMKotrState::Max);
	B.Records.SetNum(FNMKotrState::Max);
	for (int32 E = 0; E < FNMKotrState::Max; ++E)
	{
		FNMKotrEntrant& S = B.Entrants[E];
		S.Row = E < Kr.Count ? RowOf(Kr.Ids[E]) : FString();
		S.Costume = E < Kr.Count ? Kr.Costumes[E] : 0;
		S.PartnerRow = E < Kr.Count && (Kr.Kind & 2) ? RowOf(Kr.Ids2[E]) : FString();
		S.PartnerCostume = E < Kr.Count && (Kr.Kind & 2) ? Kr.Costumes2[E] : 0;
		S.Pad = E < Kr.Count ? Kr.Pads[E] : 0;
		FNMKotrRecord& R = B.Records[E];
		R.A = Kr.Rec[E].A;
		R.B = Kr.Rec[E].B;
		R.Minutes = Kr.Rec[E].Minutes;
		R.Seconds = Kr.Rec[E].Seconds;
		R.Result = Kr.Rec[E].Result;
		R.Decision = Kr.Rec[E].Decision;
	}
	GI->WriteSave();
	FString Recs;
	for (int32 I = 0; I < Kr.Count - 1; ++I)
	{
		Recs += FString::Printf(TEXT(" m%d %d-%d r%d"), I, Kr.Rec[I].A, Kr.Rec[I].B, Kr.Rec[I].Result);
	}
	UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR saved: kind %X N %d belt %d arena %d:%s"), B.Kind, B.Count, B.Belt, B.Arena, *Recs);
}

void ANMFrontEndGameMode::KotrRememberRecord()
{
	// func_80132628
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (!GI)
	{
		return;
	}
	FNMRemembered& R = GI->Remembered(RememberedIndex());
	R.PlayerRow = -1;
	R.Belt = SessBelt < -1 ? -1 : SessBelt;
	R.Count = SessCount;
	GI->WriteSave();
	UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR remembered for record %d: belt %d, count %d"), RememberedIndex(), R.Belt, R.Count);
}

void ANMFrontEndGameMode::KotrStepScroll()
{
	if (Kr.Cursor >= 1 && Kr.Cursor <= 8)
	{
		Kr.Page = 0;
	}
	else if (Kr.Cursor >= 9 && Kr.Cursor <= 16)
	{
		Kr.Page = Kr.Count == 9 ? 5 : 6;
	}
	const int32 Target = NMKotrTables().PageScroll[FMath::Clamp(Kr.Page, 0, 6)];
	if (Kr.Scroll < Target)
	{
		Kr.ScrollVel += 8;
		Kr.Scroll += Kr.ScrollVel;
		if (Kr.Scroll >= Target)
		{
			Kr.Scroll = Target;
			Kr.ScrollVel = 0;
		}
	}
	else if (Kr.Scroll > Target)
	{
		Kr.ScrollVel -= 8;
		Kr.Scroll += Kr.ScrollVel;
		if (Kr.Scroll <= Target)
		{
			Kr.Scroll = Target;
			Kr.ScrollVel = 0;
		}
	}
	else
	{
		Kr.ScrollVel = 0;
	}
}

void ANMFrontEndGameMode::StepBracket(const FMenuPad& P)
{
	if (KotrEndTimer >= 0)
	{
		if (++KotrEndTimer >= 8 && !bTravelling)
		{
			KotrToCrowning(KotrChampion);
		}
		return;
	}
	if (Kr.Pending != 0)
	{
		StepKotrApply();
	}
	else if (Kr.SwapCount > 0)
	{
		--Kr.SwapCount;
		Kr.HiA = KotrItemEntrant(Kr.Lift2 + 1);
		if (Kr.SwapCount == 0)
		{
			KotrSwapEnd();
		}
	}
	else if (bInputOpen && Kr.ScrollVel == 0)
	{
		const bool bOnPlate = Kr.Cursor >= 1 && Kr.Cursor <= 16;
		if (P.Pressed & KA)
		{
			if (bOnPlate)
			{
				KotrAction(0x44B);
			}
			else
			{
				const int32 Id = KotrButton(Kr.Cursor - 20);
				if (Id != 0 && !(KotrButtonsBlocked()))
				{
					KotrAction(Id);
				}
			}
		}
		else if ((bOnPlate && (P.Pressed & KB)) || (!bOnPlate && (P.Pressed & KBack)))
		{
			// on a plate C-down is "All CPU", so there only B backs out
			KotrBack();
		}
		else
		{
			int32 Bits = P.Repeat & (KUp | KDown | KLeft | KRight | KL | KR | KCLeft | KCRight);
			Bits |= P.Pressed & (KCUp | KCDown);
			if (Bits)
			{
				for (int32 Guard = 0; Guard < 20; ++Guard)
				{
					KotrSeedingInput(Bits);
					const bool bPlate = Kr.Cursor >= 1 && Kr.Cursor <= 16;
					const bool bBad = bPlate ? (KotrItemEntrant(Kr.Cursor) < 0 || Kr.Cursor == Kr.Lift + 1)
						: (KotrButton(Kr.Cursor - 20) == 0 || KotrButtonsBlocked());
					if (!bBad)
					{
						break;
					}
				}
			}
		}
	}
	KotrStepScroll();
	if ((Kr.Buttons & 0x4) && Kr.Pending == 0)
	{
		bPromptAsked = true;
	}
	StepItemFade(KrSelectOut, false);
	KrRandomOut = FMath::Max(0, KrRandomOut - 0x20);
	const bool bAsk = !Kr.bPlatesShown && Kr.MoverEntrant < 0 && Kr.Current >= 0 && Kr.Current < Kr.Count - 1;
	Kr.BannerAlpha = bAsk ? FMath::Min(0xFF, Kr.BannerStored + 0x40) : Kr.BannerStored;
	Kr.BannerStored = FMath::Max(0, Kr.BannerAlpha - 0x20);
}

int32 ANMFrontEndGameMode::KotrSeedingInput(int32 Bits)
{
	int32 Result = -1;
	const int32 LastPage = KotrLastPage();
	if (!Kr.bPlatesShown && Kr.MoverEntrant < 0 && Kr.Current >= 0)
	{
		const int32 Was = Kr.Current;
		if (Bits & KUp)
		{
			KotrStepMatch(-1);
		}
		else if (Bits & KDown)
		{
			KotrStepMatch(1);
		}
		if (Was != Kr.Current)
		{
			Kr.HiA = Kr.Rec[Kr.Current].A;
			Kr.HiB = Kr.Rec[Kr.Current].B;
			Kr.Page = TplPage(Kr.Count, Kr.Current);
			KotrMatchButtons();
			Sfx(0x401);
		}
	}
	const bool bOnPlate = Kr.Cursor >= 1 && Kr.Cursor <= 16;
	if (!bOnPlate)
	{
		if (Kr.Cursor < 20 || Kr.Cursor > 22)
		{
			return Result;
		}
		if (KotrButton(0) == 0x642)
		{
			const int32 Was = Kr.HiA;
			if (Bits & KUp)
			{
				Kr.HiA = (Kr.Page > 3 ? Kr.Left + Kr.Right : Kr.Left) - 1;
			}
			else if (Bits & KDown)
			{
				Kr.HiA = Kr.Page < 4 ? 0 : Kr.Left;
			}
			if (Was != Kr.HiA)
			{
				Kr.Cursor = Kr.HiA < Kr.Left ? Kr.HiA + 1 : Kr.HiA - Kr.Left + 9;
				Sfx(0x401);
				Result = 10;
			}
		}
		if (Result >= 0)
		{
			return Result;
		}
		if (Bits & KL)
		{
			Kr.Page = Kr.Page == 0 ? LastPage : Kr.Page - 1;
			Sfx(0x40A);
		}
		else if (Bits & KR)
		{
			Kr.Page = Kr.Page + 1 > LastPage ? 0 : Kr.Page + 1;
			Sfx(0x40A);
		}
		else if (Bits & (KLeft | KRight))
		{
			const int32 Step = (Bits & KLeft) ? 2 : 1;
			int32 B = Kr.Cursor - 20;
			for (int32 K = 0; K < 3; ++K)
			{
				B = (B + Step) % 3;
				if (KotrButton(B) != 0)
				{
					break;
				}
			}
			if (B + 20 != Kr.Cursor && !KotrButtonsBlocked())
			{
				Kr.Cursor = B + 20;
				Sfx(0x401);
				Result = 10;
			}
		}
		return Result;
	}
	const bool bBlocked = KotrButtonsBlocked();
	int32 E = Kr.HiA;
	if (Bits & KUp)
	{
		E = Kr.HiA - 1;
		if (!bBlocked)
		{
			if (Kr.Cursor < 9 ? E < 0 : E < Kr.Left)
			{
				E = -1;
			}
		}
		else if (E < 0)
		{
			E = Kr.Left + Kr.Right - 1;
		}
	}
	else if (Bits & KDown)
	{
		E = Kr.HiA + 1;
		if (!bBlocked)
		{
			if (Kr.Cursor < 9 ? E >= Kr.Left : E >= Kr.Left + Kr.Right)
			{
				E = -1;
			}
		}
		else if (E >= Kr.Left + Kr.Right)
		{
			E = 0;
		}
	}
	else
	{
		// func_801310C8
		int32 Act = -1;
		const int32 Tagged = Kr.HiA;
		const bool bTeams = (Kr.Kind & 2) != 0;
		if (Bits & (KLeft | KCLeft))
		{
			Act = 10;
			if (Tagged >= 0 && Tagged < FNMKotrState::Max)
			{
				int32& T = Kr.Tag[Tagged];
				T = bTeams ? (T - 1 < 2 ? 4 : T - 1) : (T - 1 < 0 ? 1 : T - 1);
			}
		}
		else if (Bits & (KRight | KCRight))
		{
			Act = 10;
			if (Tagged >= 0 && Tagged < FNMKotrState::Max)
			{
				int32& T = Kr.Tag[Tagged];
				T = bTeams ? (T < 2 ? 4 : T + 1 > 4 ? 2 : T + 1) : (T + 1 > 1 ? 0 : T + 1);
			}
		}
		else if (Bits & KCUp)
		{
			KotrAction(0x648);
			Act = 10;
		}
		else if (Bits & KCDown)
		{
			KotrAction(0x649);
			Act = 10;
		}
		if (Act >= 0)
		{
			Sfx(0x404);
			Result = Act;
		}
		else if (Kr.Right != 0)
		{
			if (!(Bits & (KL | KR)))
			{
				if (Kr.Cursor == Kr.Lift + 1 || KotrItemEntrant(Kr.Cursor) < 0)
				{
					const int32 H = Kr.HiA;
					E = H < Kr.Left / 2 ? H + 1 : H - 1;
					if (Kr.Left <= H)
					{
						E = H + 1;
						if (Kr.Left + Kr.Right / 2 <= H)
						{
							E = H - 1;
						}
					}
				}
			}
			else
			{
				int32 Limit;
				if (Kr.Cursor < 9)
				{
					E = Kr.HiA + Kr.Left;
					Limit = Kr.Left + Kr.Right;
				}
				else
				{
					E = Kr.HiA - Kr.Left;
					Limit = Kr.Left;
				}
				if (E >= Limit)
				{
					E = Limit - 1;
				}
			}
		}
	}
	Kr.HiA = E;
	const int32 To = E < 0 ? 20 : E < Kr.Left ? E + 1 : E - Kr.Left + 9;
	if (To != Kr.Cursor)
	{
		Kr.Cursor = To;
		Sfx(0x401);
		Result = 10;
	}
	Kr.HiB = -1;
	return Result;
}

void ANMFrontEndGameMode::KotrLiftPlate(int32 Mode, int32 ItemMinusOne)
{
	// func_801324E8
	if (Mode == 1)
	{
		Kr.Lift2 = ItemMinusOne;
		const FVector2D A = KotrItemPos(Kr.Lift + 1) - FVector2D(float(Kr.Scroll), 0.f);
		const FVector2D B = KotrItemPos(Kr.Lift2 + 1) - FVector2D(float(Kr.Scroll), 0.f);
		Kr.SwapFrom = A;
		Kr.SwapTo = B;
		Kr.SwapCount = 12;
		return;
	}
	if (Mode == 0)
	{
		Kr.Lift = ItemMinusOne;
	}
}

void ANMFrontEndGameMode::KotrSwapEnd()
{
	// func_80131ED8. The cursor lands on item entrant + 1, as NM's does, even where that is a hidden item
	const int32 E1 = KotrItemEntrant(Kr.Lift + 1), E2 = KotrItemEntrant(Kr.Lift2 + 1);
	if (E1 >= 0 && E2 >= 0)
	{
		Swap(Kr.Ids[E1], Kr.Ids[E2]);
		Swap(Kr.Costumes[E1], Kr.Costumes[E2]);
		Swap(Kr.Ids2[E1], Kr.Ids2[E2]);
		Swap(Kr.Costumes2[E1], Kr.Costumes2[E2]);
		Swap(Kr.Tag[E1], Kr.Tag[E2]);
		UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR swap: entrants %d and %d (%s, %s)"), E1, E2, *RowOf(Kr.Ids[E1]), *RowOf(Kr.Ids[E2]));
	}
	Kr.HiA = E1;
	Kr.Cursor = E1 + 1;
	Kr.Lift = Kr.Lift2 = -1;
	Kr.SwapCount = 0;
}

void ANMFrontEndGameMode::KotrAction(int32 Action)
{
	// func_801326E0 for screen 10
	switch (Action)
	{
	case 0x61A:
		KotrBracketPhase();
		Sfx(0x413);
		return;
	case 0x619:
		Kr.Count = 16;
		Kr.HiA = Kr.HiB = 0;
		Kr.bResume = false;
		Sfx(0x413);
		BuildMatchTab();
		ArmEnter(ENMFEScreen::Match);
		CutToScreen(ENMFEScreen::Match);
		return;
	case 0x642:
		KotrDecision();
		return;
	case 0x648:
	case 0x649:
		for (int32& T : Kr.Tag)
		{
			T = (Kr.Kind & 2) ? (Action == 0x648 ? 4 : 2) : (Action == 0x648 ? 1 : 0);
		}
		Sfx(0x404);
		return;
	case 0x44B:
	{
		if (Kr.Lift >= 0)
		{
			KotrLiftPlate(1, Kr.Cursor - 1);
			return;
		}
		KotrLiftPlate(0, Kr.Cursor - 1);
		for (int32 Guard = 0; Guard < 20; ++Guard)
		{
			KotrSeedingInput(KDown);
			if (KotrItemEntrant(Kr.Cursor) >= 0 && Kr.Cursor != Kr.Lift + 1)
			{
				break;
			}
		}
		return;
	}
	case 0x623:
	case 0x624:
		if (Kr.Current < 0 || Kr.Rec[Kr.Current].Result != 0)
		{
			Sfx(0x403);
			return;
		}
		KotrPlay();
		Sfx(0x402);
		return;
	case 0x625:
		KotrSkip();
		return;
	default:
		return;
	}
}

void ANMFrontEndGameMode::KotrBack()
{
	// func_8010D44C case 10
	const bool bOnPlate = Kr.Cursor >= 1 && Kr.Cursor <= 16;
	if (bOnPlate)
	{
		if (Kr.Lift < 0)
		{
			Kr.Cursor = 20;
			Kr.HiA = -1;
			Sfx(0x403);
			return;
		}
		Kr.HiA = KotrItemEntrant(Kr.Lift + 1);
		Kr.Lift = -1;
		Sfx(0x403);
		return;
	}
	const int32 Id = KotrButton(Kr.Cursor - 20);
	if (Id == 0x619 || Id == 0x61A)
	{
		TabToMain();
		return;
	}
	if (Id == 0x642 || Id == 0x648 || Id == 0x649)
	{
		Sfx(0x403);
		const bool bTeams = (Kr.Kind & 2) != 0;
		for (int32 E = 0; E < Kr.Count && E < MaxSlots; ++E)
		{
			const int32 S = bTeams ? 2 * E : E;
			SlotId[S] = Kr.Ids[E];
			SlotCostume[S] = Kr.Costumes[E];
			if (bTeams && S + 1 < MaxSlots)
			{
				SlotId[S + 1] = Kr.Ids2[E];
				SlotCostume[S + 1] = Kr.Costumes2[E];
			}
		}
		KotrSelectSlots = bTeams ? 2 * Kr.Count : Kr.Count;
		CurSlot = KotrSelectSlots;
		bBackOnEnter = true;
		CutToScreen(ENMFEScreen::Select);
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
	bKotrOptions = true;
	KotrOptionsCursor = -1;
	ArmEnter(ENMFEScreen::Options);
	CutToScreen(ENMFEScreen::Options);
}

void ANMFrontEndGameMode::KotrDecision()
{
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	Kr.Arena = GI ? GI->LastArena : NMArena::Raw;
	Kr.Belt = Belt;
	for (int32 E = 0; E < FNMKotrState::Max; ++E)
	{
		Kr.Pads[E] = E < Kr.Count ? (Kr.Tag[E] > 1 ? Kr.Tag[E] - 2 : Kr.Tag[E]) : 0;
	}
	KotrBracketPhase();
	KotrStoreBlock();
	KotrRememberRecord();
	Sfx(0x401);
	FString PadList;
	for (int32 E = 0; E < Kr.Count; ++E)
	{
		PadList += (Kr.Kind & 2) ? (Kr.Pads[E] == 2 ? TEXT("MM ") : Kr.Pads[E] == 1 ? TEXT("Mc ") : TEXT("cc ")) : Kr.Pads[E] ? TEXT("M") : TEXT("c");
	}
	UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR decision: arena %d belt %d, MAN / CPU %s, first match %d"), Kr.Arena, Kr.Belt, *PadList, Kr.Current);
}

void ANMFrontEndGameMode::KotrPlay()
{
	// fresh condition: nothing carries over between a tournament's matches
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (GI && GI->GetSave()->Kotr.Rules.Num() >= 12)
	{
		FMemory::Memcpy(RuleRecord, GI->GetSave()->Kotr.Rules.GetData(), 12);
		FMemory::Memcpy(RuleEdit, RuleRecord, 12);
	}
	bRulesLoaded = true;
	const FNMKotrState::FRecord& R = Kr.Rec[Kr.Current];
	Belt = Kr.Current == Kr.Count - 2 ? Kr.Belt : -1;
	bPlayerWritten = true;
	SeatedChampion = 0;
	SeatedPartner = 0;
	KotrSelectSlots = 0;
	bRematch = false;
	if (Kr.Kind & 2)
	{
		int32 Next = 1;
		const auto Team = [&](int32 E, int32 S)
		{
			SlotId[S] = Kr.Ids[E];
			SlotCostume[S] = Kr.Costumes[E];
			SlotId[S + 1] = Kr.Ids2[E];
			SlotCostume[S + 1] = Kr.Costumes2[E];
			const int32 Pad = Kr.Pads[E];
			Controller[S] = Pad == 0 ? 0 : Next;
			Controller[S + 1] = Pad == 0 ? 0 : Pad == 1 ? Next : Next + 1;
			Next += Pad;
		};
		Team(R.A, 0);
		Team(R.B, 2);
		CurSlot = 4;
	}
	else
	{
		SlotId[0] = Kr.Ids[R.A];
		SlotCostume[0] = Kr.Costumes[R.A];
		SlotId[1] = Kr.Ids[R.B];
		SlotCostume[1] = Kr.Costumes[R.B];
		Controller[0] = Kr.Pads[R.A] ? 1 : 0;
		Controller[1] = Kr.Pads[R.B] ? (Kr.Pads[R.A] ? 2 : 1) : 0;
		CurSlot = 2;
	}
	if (GI)
	{
		GI->LastArena = Kr.Arena;
	}
	UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR match %d: %s (pad %d) vs %s (pad %d), belt %d"), Kr.Current, *RowOf(SlotId[0]), Controller[0], *RowOf(SlotId[(Kr.Kind & 2) ? 2 : 1]),
		Controller[(Kr.Kind & 2) ? 2 : 1], Belt);
	if (Kr.Kind & 2)
	{
		UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR match %d: partners %s (pad %d), %s (pad %d)"), Kr.Current, *RowOf(SlotId[1]), Controller[1], *RowOf(SlotId[3]), Controller[3]);
	}
	BeginToScreen(ENMFEScreen::Matchup);
}

void ANMFrontEndGameMode::KotrSkip()
{
	if (Kr.Current < 0)
	{
		return;
	}
	const bool bPlayed = Kr.Rec[Kr.Current].Result != 0;
	if (Kr.Page != TplPage(Kr.Count, Kr.Current))
	{
		Kr.Page = TplPage(Kr.Count, Kr.Current);
		Sfx(bPlayed ? 0x403 : 0x413);
		return;
	}
	if (bPlayed)
	{
		Sfx(0x403);
		return;
	}
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (GI && GI->GetSave()->Kotr.Rules.Num() >= 12)
	{
		FMemory::Memcpy(RuleRecord, GI->GetSave()->Kotr.Rules.GetData(), 12);
	}
	KotrSimulate();
	Sfx(0x402);
}

void ANMFrontEndGameMode::KotrSimulate()
{
	// func_8013843C for mode 3
	const FNMMatchRules Rules = FNMMatchRules::FromRecord(RuleRecord, MenuMatchFlags);
	const uint32 RuleWord = Rules.RuleWord();
	const bool bCountOut = Rules.RingOutCount() != 0;
	const int32 TimeIdx = (Kr.Kind & 0x40) ? TimeIndex[FMath::Clamp<int32>(RuleRecord[1], 0, 5)] : TimeIndex[FMath::Clamp(Rules.TimeLimitOption, 0, 5)];
	int32 WinsA = 0, WinsB = 0, WinsC = 0;
	for (int32 I = 0; I < 7; ++I)
	{
		const int32 R = FMath::Rand() % 8;
		if (R < 4) { ++WinsA; }
		else if (R < 8) { ++WinsB; }
		else { ++WinsC; }
	}
	uint32 Decision = 0x201;
	if (WinsA < WinsB || WinsA < WinsC)
	{
		Decision = 0x102;
		if (WinsB < WinsA || WinsB < WinsC)
		{
			Decision = 0x1000;
		}
	}
	if (Kr.Kind & 0x40)
	{
		Decision |= 0x40000;
	}
	else if (Kr.Kind & 0x10)
	{
		Decision |= 0x2000000;
	}
	else
	{
		int32 List[10];
		for (int32 I = 0; I < 9; ++I)
		{
			List[I] = NMKotrTables().SimMethods[I];
		}
		for (int32 I = 0; I < 9; ++I)
		{
			const int32 X = FMath::Rand() % 9, Y = FMath::Rand() % 9;
			Swap(List[X], List[Y]);
		}
		List[9] = 6;
		for (int32 I = 0; I < 10; ++I)
		{
			bool bDone = false;
			switch (List[I])
			{
			case 0: if (TimeIdx != 0 && (RuleWord & 0x20000)) { Decision |= 0x800; bDone = true; } break;
			case 1: if (RuleWord & NMRule::Submission) { Decision |= 0x2000; bDone = true; } break;
			case 2: if (RuleWord & (NMRule::TKO | NMRule::FirstBlood)) { Decision |= 0x10000; bDone = true; } break;
			case 3: if (bCountOut || (RuleWord & NMRule::InstantRingOut)) { Decision |= 0x80000; bDone = true; } break;
			case 4: if (RuleWord & NMRule::Pinfall) { Decision |= 0x4000; bDone = true; } break;
			case 5: if (RuleWord & NMRule::DQ) { Decision |= 0x20000; bDone = true; } break;
			default: Decision |= 0x800; bDone = true; break;
			}
			if (bDone)
			{
				break;
			}
		}
	}
	const int32 Limit = int32(NMKotrTables().SimMinutes[FMath::Clamp(TimeIdx, 0, 5)]) * 60;
	int32 Time = Limit;
	if ((Decision & 0x8800) == 0 && Limit > 60)
	{
		Time = FMath::Rand() % (Limit - 60) + 60;
	}
	KrLastMinutes = Time / 60;
	KrLastSeconds = Time % 60;
	KrLastDecision = int32(Decision);
	// func_80138360
	Kr.Pending = (Decision & 1) ? 1 : (Decision & 2) ? 2 : 3;
	int32 ProbeSide = 0;   // -NMFEKotrSide=1|2|3: forces Skip's winner (3: no winner)
	if (FParse::Value(FCommandLine::Get(), TEXT("NMFEKotrSide="), ProbeSide) && ProbeSide >= 1 && ProbeSide <= 3)
	{
		Kr.Pending = ProbeSide;
		KrLastDecision = ProbeSide == 3 ? 0x8000 : int32((Decision & ~0x303u) | (ProbeSide == 1 ? 0x201u : 0x102u));
	}
	UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR skip match %d: %d-%d draws, decision %X, %d:%02d, side %d"), Kr.Current, WinsA, WinsB, Decision, KrLastMinutes, KrLastSeconds, Kr.Pending);
}

void ANMFrontEndGameMode::StepKotrApply()
{
	// func_8010FE8C
	if (Kr.Current < 0 || Kr.Current >= FNMKotrState::Max)
	{
		Kr.Pending = 0;
		return;
	}
	FNMKotrState::FRecord& R = Kr.Rec[Kr.Current];
	// func_8010FBE4
	FIntPoint SA, SB, SW;
	KotrSlots(Kr.Count, Kr.Current, SA, SB, SW);
	const bool bAWon = Kr.Pending == 1;
	if (!(Kr.Count > 8 && Kr.Current == Kr.Count - 2) && SA.X != SB.X)
	{
		if ((SA.X < 0 && SA.X < SB.X) || (SA.X > 0 && SB.X < SA.X))
		{
			SA.X = SB.X;
		}
		else
		{
			SB.X = SA.X;
		}
	}
	const FIntPoint From = bAWon ? SA : SB;
	const FIntPoint To = SW;
	const int32 Winner = bAWon ? R.A : R.B, Loser = bAWon ? R.B : R.A;
	int32 Champion = -1;
	Kr.HiA = Kr.HiB = -1;
	if (Kr.Phase == 2)
	{
		Kr.Move += Kr.MoveSpeed;
		Kr.MoveSpeed += 2;
		if (Kr.Move > 0xFF)
		{
			Kr.Move = 0;
			const int32 Next = TplNext(Kr.Count, Kr.Current);
			if (Next == 0)
			{
				Kr.HiA = Winner;
				Kr.HiB = Loser;
				Kr.Current = Kr.Count - 1;
				Kr.Rec[Kr.Current].A = Winner;
				Kr.Rec[Kr.Current].B = Loser;
				Champion = Winner;
			}
			else
			{
				FNMKotrState::FRecord& N = Kr.Rec[Next & 0xF];
				((Next & 0x80) ? N.B : N.A) = Winner;
				KotrStepMatch(2);
			}
			Kr.Phase = 1;
		}
	}
	else
	{
		const int32 Res = Kr.Pending == 3 || Kr.Pending == 4 ? 0 : Kr.Pending;
		R.Minutes = KrLastMinutes;
		R.Seconds = KrLastSeconds;
		R.Result = Res;
		R.Decision = 0xF0 + KotrDecisionIndex(KrLastDecision, !(Kr.Kind & 2));
		UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR result match %d: %d-%d side %d, %d:%02d, method %X"), Kr.Current, R.A, R.B, Res, R.Minutes, R.Seconds, R.Decision - 0xF0);
		if (Res != 0)
		{
			Kr.Move = 1;
			Kr.MoveSpeed = 8;
			Kr.Phase = 2;
			Kr.MoverEntrant = Winner;
		}
	}
	if (Kr.Move == 0)
	{
		Kr.MoverEntrant = -1;
	}
	else
	{
		// func_8010FD48
		const int32 DX = FMath::Abs(From.X - To.X), DY = FMath::Abs(From.Y - To.Y);
		const int32 D = ((DX + DY) * Kr.Move) >> 8;
		int32 X = To.X, Y = From.Y;
		if (D < DX)
		{
			X = From.X - (From.X - To.X) * D / FMath::Max(DX, 1);
		}
		else
		{
			Y = From.Y - (From.Y - To.Y) * (D - DX) / FMath::Max(DY, 1);
		}
		Kr.MoverPos = FVector2D(float(Kr.Scroll + X), float(Y + 24));
	}
	if (Kr.Move == 0)
	{
		Kr.Pending = 0;
		if (Champion < 0)
		{
			KotrStoreBlock();
			Kr.HiA = Kr.Rec[Kr.Current].A;
			Kr.HiB = Kr.Rec[Kr.Current].B;
			KotrMatchButtons();
		}
		else
		{
			UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR champion: entrant %d (%s), runner-up %d"), Champion, *RowOf(Kr.Ids[Champion]), Loser);
			KotrChampion = Champion;
			KotrEndTimer = 0;
		}
	}
}

FString ANMFrontEndGameMode::KotrMatchupLine(int32& OutLogoX) const
{
	// func_80115C28 in mode 3 ("Math" is NM's own spelling)
	OutLogoX = -1;
	const bool bFinal = Kr.Current == Kr.Count - 2;
	if (!bFinal)
	{
		return (Kr.Kind & 0x40) ? TEXT("txt_kr_ladder_match") : (Kr.Kind & 0x10) ? TEXT("txt_cage_match") : (Kr.Kind & 2) ? TEXT("txt_tag_match") : TEXT("txt_single_match");
	}
	if (Kr.Belt >= 0 && Kr.Belt < 7)
	{
		const UNMGameInstance* GI = UNMGameInstance::Get(this);
		const int32 Arena = GI && GI->LastArena >= 0 && GI->LastArena <= 9 ? GI->LastArena : 0;
		OutLogoX = NMKotrTables().FinalLogoX[Kr.Belt][Arena];
		return FString::Printf(TEXT("txt_kr_final_%d"), Kr.Belt);
	}
	return (Kr.Kind & 0x40) ? TEXT("txt_kr_ladder_finals") : (Kr.Kind & 1) ? TEXT("txt_kr_single_finals") : TEXT("txt_kr_tag_finals");
}

void ANMFrontEndGameMode::KotrFromMatch(const FNMMatchSetup& S, bool bDecided)
{
	MenuMatchFlags = S.MatchFlags & ~int32(NMMatchType::Belt);
	Kr = FNMKotrState();
	if (!KotrLoadBlock())
	{
		UE_LOG(LogNMFEKotr, Warning, TEXT("NMKOTR back from a match with no tournament saved: the main menu"));
		NextScreen = ENMFEScreen::Main;
		ApplyScreen();
		return;
	}
	KotrSelectSlots = 0;
	Kr.Current = FMath::Clamp(S.KotrMatch, 0, Kr.Count - 2);
	KrLastMinutes = S.ResultMinutes;
	KrLastSeconds = S.ResultSeconds;
	KrLastDecision = S.Decision;
	PostDecision = S.Decision;
	PostMinutes = S.ResultMinutes;
	PostSeconds = S.ResultSeconds;
	if (bDecided)
	{
		const int32 N = (Kr.Kind & 2) ? 4 : 2;
		for (int32 I = 0; I < N; ++I)
		{
			SlotId[I] = S.WrestlerId[I];
			SlotCostume[I] = S.Costume[I];
			Controller[I] = S.Controller[I];
		}
		CurSlot = N;
		bPlayerWritten = true;
		Belt = PostBelt = S.Belt;
		PostWinner = S.Winner;
		PostWinnerTeam = S.WinnerTeam;
		bRematch = true;
		PostCursor = 0;
		UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR match %d decided: %X, %d:%02d"), Kr.Current, S.Decision, S.ResultMinutes, S.ResultSeconds);
		NextScreen = ENMFEScreen::PostMatch;
		ApplyScreen();
		FadeState = ENMFEFade::EnterModels;
		return;
	}
	KotrRebuild();
	UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR match %d quit: still to play"), Kr.Current);
	ArmEnter(ENMFEScreen::Bracket);
	NextScreen = ENMFEScreen::Bracket;
	ApplyScreen();
}

void ANMFrontEndGameMode::StepKotrOptions(const FMenuPad& P)
{
	// func_8013F584
	if (KotrEndTimer >= 0)
	{
		Fade = FMath::Min(Fade + 8, 0xFF);
		if (Fade >= 0xFF)
		{
			KotrEndTimer = -1;
			bKotrOptions = false;
			MainPage = 0;
			if (UNMGameInstance* GI = UNMGameInstance::Get(this))
			{
				GI->MainPage = 0;
			}
			Belt = -1;
			MainCursor[0] = 0;
			EnterCount[MainPage] = 0x88;
			EnterStep[MainPage] = 0x10;
			CutToScreen(ENMFEScreen::Main);
		}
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
			bKotrOptions = false;
			ArmEnter(ENMFEScreen::Bracket);
			CutToScreen(ENMFEScreen::Bracket);
		}
		else if (Which == 1)
		{
			bRulesLocked = true;
			BuildRulesTab();
			ArmEnter(ENMFEScreen::Rules);
			CutToScreen(ENMFEScreen::Rules);
		}
		else
		{
			KotrEndTimer = 0;
			UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR exit: the tournament stays saved"));
		}
	};
	if (P.Pressed & KBack)
	{
		if (KotrOptionsCursor != 0)
		{
			KotrOptionsCursor = 0;
			OptionRow = Rows;
			Sfx(0x401);
		}
		return;
	}
	if (KotrOptionsCursor >= 0)
	{
		if (P.Repeat & (KLeft | KRight))
		{
			KotrOptionsCursor = (KotrOptionsCursor + ((P.Repeat & KRight) ? 1 : 2)) % 3;
			Sfx(0x401);
		}
		else if (P.Repeat & KUp)
		{
			KotrOptionsCursor = -1;
			OptionRow = Rows - 1;
			Sfx(0x401);
		}
		else if (P.Repeat & KDown)
		{
			KotrOptionsCursor = -1;
			OptionRow = 0;
			Sfx(0x401);
		}
		else if (P.Pressed & (KA | KStart))
		{
			Leave(KotrOptionsCursor);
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
		const int32 N = KotrT().Counts[FMath::Clamp(OptionRow, 0, 7)];
		OptionEdit[OptionRow] = (OptionEdit[OptionRow] + ((P.Repeat & KRight) ? 1 : N - 1)) % N;
		Sfx(0x405);
	}
	if (P.Repeat & KUp)
	{
		if (OptionRow == 0)
		{
			KotrOptionsCursor = 0;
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
			KotrOptionsCursor = 0;
			OptionRow = Rows;
		}
		else
		{
			++OptionRow;
		}
		Sfx(0x401);
	}
}

void ANMFrontEndGameMode::KotrToCrowning(int32 Winner)
{
	// func_801100B4
	if (bTravelling)
	{
		return;
	}
	bTravelling = true;
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	const int32 E = FMath::Clamp(Winner, 0, FNMKotrState::Max - 1);
	if (GI)
	{
		FNMMatchSetup& S = GI->Setup;
		S = FNMMatchSetup();
		S.bActive = true;
		S.Row[0] = RowOf(Kr.Ids[E]);
		S.WrestlerId[0] = Kr.Ids[E];
		S.Costume[0] = Kr.Costumes[E];
		S.Controller[0] = Kr.Pads[E];
		if (Kr.Kind & 2)
		{
			S.Row[1] = RowOf(Kr.Ids2[E]);
			S.WrestlerId[1] = Kr.Ids2[E];
			S.Costume[1] = Kr.Costumes2[E];
			S.Controller[1] = Kr.Pads[E];
		}
		S.Belt = Kr.Belt;
		S.Arena = Kr.Arena;
		// NM clears the match type before the crowning: a cage tournament's crowning has no cage
		S.MatchFlags = MenuMatchFlags & ~int32(NMMatchType::Cage);
		S.KotrMatch = Kr.Count - 1;
		S.Winner = 0;
		GI->LastArena = Kr.Arena;
		GI->Entry = ENMFrontEndEntry::KotrCrowning;
	}
	if (Music)
	{
		Music->Stop();
	}
	UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR to the crowning scene: %s%s%s, belt %d, arena %d"), *RowOf(Kr.Ids[E]), (Kr.Kind & 2) ? TEXT(" & ") : TEXT(""),
		(Kr.Kind & 2) ? *RowOf(Kr.Ids2[E]) : TEXT(""), Kr.Belt, Kr.Arena);
	UGameplayStatics::OpenLevel(this, NMArena::MapOf(Kr.Arena), true, TEXT("game=/Script/PRJAKI.NMKotrCrownGameMode"));
}

void ANMFrontEndGameMode::KotrEndOfCrowning()
{
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (!GI)
	{
		return;
	}
	const FNMMatchSetup& S = GI->Setup;
	GI->GetSave()->ClearKotr();
	if (S.Belt >= 0 && S.Belt < UNMSaveGame::NumTitles && !S.Row[0].IsEmpty())
	{
		FNMChampion& C = GI->Champion(S.Belt);
		C.Row = S.Row[0];
		C.Costume = S.Costume[0] & 3;
		C.PartnerRow = S.Belt == 1 ? S.Row[1] : FString();
		C.PartnerCostume = S.Belt == 1 ? S.Costume[1] & 3 : 0;
		UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR title %d: the champion is %s type %d%s%s"), S.Belt, *C.Row, C.Costume + 1, C.PartnerRow.IsEmpty() ? TEXT("") : TEXT(", partner "),
			*C.PartnerRow);
	}
	GI->WriteSave();
	UE_LOG(LogNMFEKotr, Log, TEXT("NMKOTR the tournament is over: the block cleared"));
	Belt = PostBelt = -1;
	MenuMatchFlags = 0x1000;
	MainPage = 0;
	GI->MainPage = 0;
	MainCursor[0] = 0;
}

void ANMFrontEndGameMode::KotrProbe()
{
	// -NMFEStart=bracket: a test tournament: -NMFEKotrN=<3..16>, -NMFEKotrKind=1|2|16|65|66, -NMFEKotrBelt=<0..6>,
	// -NMFEKotrDecide=1 with -NMFEKotrMan=a,b,... as MAN
	const TCHAR* Cmd = FCommandLine::Get();
	int32 N = 16, Kind = 1, Decide = 0, ProbeBelt = -1;
	FParse::Value(Cmd, TEXT("NMFEKotrN="), N);
	FParse::Value(Cmd, TEXT("NMFEKotrKind="), Kind);
	FParse::Value(Cmd, TEXT("NMFEKotrDecide="), Decide);
	FParse::Value(Cmd, TEXT("NMFEKotrBelt="), ProbeBelt);
	Kr = FNMKotrState();
	Kr.Kind = Kind == 0x41 || Kind == 2 || Kind == 0x42 || Kind == 0x10 ? Kind : 1;
	MenuMatchFlags = KotrKindFlags(Kr.Kind);
	const bool bTeams = (Kr.Kind & 2) != 0;
	Kr.Count = FMath::Clamp(N, 3, 16);
	MatchRow = SessMatch = Kr.Kind == 0x41 ? 3 : Kr.Kind == 0x42 ? 4 : Kr.Kind == 0x10 ? 2 : Kr.Kind == 2 ? 1 : 0;
	SessCount = Kr.Count;
	bSessRules = bRulesLoaded = false;
	BuildRulesTab();
	Belt = SessBelt = ProbeBelt >= 0 && ProbeBelt < 7 && (ProbeBelt == 1) == bTeams ? ProbeBelt : -1;
	TArray<int32> Ids;
	for (int32 Pg = 0; Pg < PageCount(); ++Pg)
	{
		for (int32 I = 0; I < PageSize(Pg); ++I)
		{
			if (!RowOf(PageWrestler(Pg, I)).IsEmpty())
			{
				Ids.AddUnique(PageWrestler(Pg, I));
			}
		}
	}
	SeatedChampion = 0;
	SeatedPartner = 0;
	int32 C0 = 0;
	int32 Holder = 0;   // -NMFEKotrHolder=1: the first wrestler is made the title's holder first
	if (Belt >= 0 && FParse::Value(Cmd, TEXT("NMFEKotrHolder="), Holder) && Holder != 0 && Ids.Num() > 0)
	{
		if (UNMGameInstance* GI = UNMGameInstance::Get(this))
		{
			FNMChampion& HC = GI->Champion(Belt);
			HC.Row = RowOf(Ids[0]);
			HC.Costume = 0;
			if (bTeams)
			{
				HC.PartnerRow = RowOf(Ids[1 % Ids.Num()]);
				HC.PartnerCostume = 0;
			}
		}
	}
	const int32 Champ = Belt >= 0 ? ChampionId(Belt, &C0) : 0;
	const int32 Picks = bTeams ? 2 * Kr.Count : Kr.Count;
	for (int32 E = 0; E < Picks && Ids.Num() > 0; ++E)
	{
		SlotId[E] = Ids[E % Ids.Num()];
		SlotCostume[E] = (E / Ids.Num()) & 3;
	}
	if (Champ != 0)
	{
		SlotId[0] = Champ;   // func_80110DF4
		SlotCostume[0] = C0;
		SeatedChampion = Champ;
		if (bTeams)
		{
			UNMGameInstance* GI = UNMGameInstance::Get(this);
			const FNMChampion* HC = GI ? &GI->Champion(1) : nullptr;
			if (HC && !HC->PartnerRow.IsEmpty())
			{
				SlotId[1] = SeatedPartner = IdOfRow(HC->PartnerRow);
				SlotCostume[1] = HC->PartnerCostume & 3;
			}
		}
	}
	CurSlot = Picks;
	KotrAfterLastPick();
	if (Decide)
	{
		FString Man;
		TArray<FString> Parts;
		if (FParse::Value(Cmd, TEXT("NMFEKotrMan="), Man, false))
		{
			Man.ParseIntoArray(Parts, TEXT(","));
		}
		for (const FString& S : Parts)
		{
			FString EStr = S, TStr;
			const bool bTile = S.Split(TEXT(":"), &EStr, &TStr);
			const int32 E = FCString::Atoi(*EStr);
			if (E >= 0 && E < Kr.Count)
			{
				Kr.Tag[E] = bTeams ? (bTile ? FMath::Clamp(FCString::Atoi(*TStr), 2, 4) : 3) : 1;
			}
		}
		if (bTeams)
		{
			for (int32 E = 0; E < Kr.Count; ++E)
			{
				Kr.Tag[E] = FMath::Max(Kr.Tag[E], 2);
			}
		}
		KotrDecision();
	}
}

class SNMKotrLines : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SNMKotrLines) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&) {}
	TArray<FVector2f> Points;
	TArray<FColor> Colors;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1.f, 1.f); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
		const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
	{
		if (Points.Num() < 4)
		{
			return LayerId;
		}
		const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White);
		const FSlateRenderTransform& RT = AllottedGeometry.GetAccumulatedRenderTransform();
		TArray<FSlateVertex> Verts;
		TArray<SlateIndex> Indices;
		Verts.Reserve(Points.Num());
		for (int32 I = 0; I < Points.Num(); ++I)
		{
			Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(RT, Points[I], FVector2f(0.5f, 0.5f), Colors.IsValidIndex(I) ? Colors[I] : FColor::White));
		}
		for (int32 Q = 0; Q + 3 < Points.Num(); Q += 4)
		{
			Indices.Append({ SlateIndex(Q), SlateIndex(Q + 1), SlateIndex(Q + 3), SlateIndex(Q), SlateIndex(Q + 3), SlateIndex(Q + 2) });
		}
		FSlateDrawElement::MakeCustomVerts(OutDrawElements, LayerId, Handle, Verts, Indices, nullptr, 0, 0);
		return LayerId;
	}
};

TSharedRef<SWidget> UNMKotrLines::RebuildWidget()
{
	TSharedRef<SNMKotrLines> W = SNew(SNMKotrLines);
	Lines = W;
	return W;
}

void UNMKotrLines::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Lines.Reset();
}

void UNMKotrLines::SetQuads(TArray<FVector2f>&& Points, TArray<FColor>&& Colors)
{
	if (Lines.IsValid())
	{
		SNMKotrLines& L = static_cast<SNMKotrLines&>(*Lines);
		L.Points = MoveTemp(Points);
		L.Colors = MoveTemp(Colors);
		L.Invalidate(EInvalidateWidgetReason::Paint);
	}
}

void UNMFrontEndWidget::PutFitSpan(UTexture2D* T, float X0, float Y0, float X1, float Y1, float Span, const FLinearColor& Color)
{
	if (!T)
	{
		return;
	}
	const float Full = X1 - X0;
	const float W = FMath::Min(Full, Full * float(T->GetSizeX()) / Span);
	const float CX = (X0 + X1) * 0.5f;
	Put(T, CX - W * 0.5f, Y0, CX + W * 0.5f, Y1, Color);
}

void UNMFrontEndWidget::DrawKotrPlate(const ANMFrontEndGameMode* GM, int32 Entrant, float U, float V, int32 Flags, int32 Alpha, float Scale)
{
	// func_801249AC
	const FNMKotrState& K = GM->GetKotr();
	if (Entrant < 0 || Entrant >= FNMKotrState::Max)
	{
		return;
	}
	const float A = float(Alpha) / 255.f;
	const auto R = [&](float X0, float Y0, float X1, float Y1, UTexture2D* T, const FLinearColor& C)
	{
		Put(T, ItemX(U + X0 * Scale), ItemY(V + Y0 * Scale), ItemX(U + X1 * Scale), ItemY(V + Y1 * Scale), C);
	};
	if (Flags & 0x100)
	{
		R(-53.f, -11.f, 53.f, 11.f, Tex(TEXT("glow_4583")), Srgb(0, 255, 0, A));
	}
	if (Flags & 0x1000)
	{
		// func_8011E83C
		const bool bRightHalf = (Flags & 0x80) != 0;
		const float X0 = bRightHalf ? -69.f : -52.f, X1 = bRightHalf ? 52.f : 69.f, Y0 = -11.f, Y1 = 11.f;
		UTexture2D* F = File(0x458C);
		const float Xs[4] = { X0, X0 + 12.f, X1 - 12.f, X1 }, Ss[4] = { 0.f, 0.25f, 0.75f, 1.f };
		const float Ys[2][2] = { { Y0, Y0 + 12.f }, { Y1 - 12.f, Y1 } }, Ts[2][2] = { { 0.f, 0.25f }, { 0.75f, 1.f } };
		for (int32 Row = 0; Row < 2; ++Row)
		{
			for (int32 Col = 0; Col < 3; ++Col)
			{
				PutUV(F, ItemX(U + Xs[Col] * Scale), ItemY(V + Ys[Row][0] * Scale), ItemX(U + Xs[Col + 1] * Scale), ItemY(V + Ys[Row][1] * Scale), Ss[Col], Ts[Row][0], Ss[Col + 1],
					Ts[Row][1], FLinearColor(1.f, 1.f, 1.f, A));
			}
		}
	}
	R(-48.f, -7.f, 48.f, 7.f, File(0x4584), FLinearColor(1.f, 1.f, 1.f, A));
	float Shade = 1.f;
	if (Flags & 0x400)
	{
		Shade = 1.f - float(0x40) / 255.f;
	}
	if (Flags & 0x40)
	{
		const float TX0 = (Flags & 0x80) ? -62.f : 34.f, TX1 = (Flags & 0x80) ? -34.f : 62.f;
		const int32 Tile = FMath::Clamp(K.Tag[Entrant], 0, 4);
		R(TX0, -7.f, TX1, 7.f, Tex(FString::Printf(TEXT("kr_tag_%d"), Tile)), FLinearColor(Shade, Shade, Shade, A));
	}
	if (Flags & 0x200)
	{
		Shade = 1.f - float(0x80) / 255.f;
	}
	// the full name, as the original's plates show; the match banner keeps the short names
	if (K.Kind & 2)
	{
		// a tag kind: NM's "A＆B組" has no glyphs in the US font (blank 7-pixel cells), so the line is the two names a space apart
		UTexture2D* N1 = Tex(FString::Printf(TEXT("txt_short_%d_%d"), K.Ids[Entrant], K.Costumes[Entrant] & 3));
		UTexture2D* N2 = Tex(FString::Printf(TEXT("txt_short_%d_%d"), K.Ids2[Entrant], K.Costumes2[Entrant] & 3));
		if (!N1 || !N2)
		{
			return;
		}
		const float W1 = float(N1->GetSizeX()), W2 = float(N2->GetSizeX());
		const float W = W1 + 1.f + W2 + 4.f;
		const float S = FMath::Min(1.f, 96.f / W) * 68.f * Scale / 96.f;
		const float X0 = U - W * S * 0.5f;
		const FLinearColor C(Shade, Shade, Shade, A);
		Put(N1, ItemX(X0), ItemY(V - 7.f * Scale), ItemX(X0 + W1 * S), ItemY(V + 7.f * Scale), C);
		Put(N2, ItemX(X0 + (W1 + 1.f) * S), ItemY(V - 7.f * Scale), ItemX(X0 + (W1 + 1.f + W2) * S), ItemY(V + 7.f * Scale), C);
		return;
	}
	UTexture2D* Name = Tex(FString::Printf(TEXT("txt_rbname_%d_%d"), K.Ids[Entrant], K.Costumes[Entrant] & 3));
	PutFitSpan(Name, ItemX(U - 34.f * Scale), ItemY(V - 7.f * Scale), ItemX(U + 34.f * Scale), ItemY(V + 7.f * Scale), 96.f, FLinearColor(Shade, Shade, Shade, A));
}

void UNMFrontEndWidget::BuildKotrLines(const ANMFrontEndGameMode* GM, int32 Alpha)
{
	// func_80146800
	KotrLineVerts.Reset();
	const FNMKotrState& K = GM->GetKotr();
	if (Alpha <= 0 || K.Count < 3)
	{
		return;
	}
	const uint8 A = uint8(FMath::Clamp(Alpha, 0, 255));
	const auto Half = [&](const FNMKotrLine* Lines, int32 Num, bool bRight)
	{
		for (int32 L = 0; L < Num; ++L)
		{
			const FNMKotrLine& Ln = Lines[L];
			const bool bVert = Ln.Kind >= 2;
			const int8 (*Base)[2] = NMKotrTables().LineBase[bVert ? 1 : 0];
			const int8 (*Wd)[2] = NMKotrTables().LineWidth[(bRight ? 2 : 0) + (bVert ? 1 : 0)][FMath::Clamp<int32>(Ln.Width, 0, 4)];
			const uint8* Shade = NMKotrTables().LineShade[bVert ? 1 : 0];
			for (int32 V = 0; V < 8; ++V)
			{
				const bool bEnd = bVert ? (V & 2) != 0 : (V & 1) != 0;
				const float X = float(bEnd ? Ln.X1 : Ln.X0) + float(Base[V][0] + Wd[V][0]) + float(K.Scroll);
				const float Y = float(bEnd ? Ln.Y1 : Ln.Y0) + float(Base[V][1] + Wd[V][1]) + 24.f;
				FKotrVert Vx;
				Vx.Pos = FVector2f(ItemX(X), ItemY(Y));
				Vx.Color = FColor(Shade[V], Shade[V], Shade[V], A);
				KotrLineVerts.Add(Vx);
			}
		}
	};
	const FNMKotrTables& KT = NMKotrTables();
	if (K.Left >= 3 && K.Left <= 8 && KT.LinesL[K.Left].Num() > 0)
	{
		Half(KT.LinesL[K.Left].GetData(), KT.LinesL[K.Left].Num(), false);
	}
	if (K.Right >= 4 && K.Right <= 8 && KT.LinesR[K.Right].Num() > 0)
	{
		Half(KT.LinesR[K.Right].GetData(), KT.LinesR[K.Right].Num(), true);
	}
}

void UNMFrontEndWidget::DrawKotrButtons(const ANMFrontEndGameMode* GM, int32 Alpha)
{
	const FNMKotrState& K = GM->GetKotr();
	const float A = float(Alpha) / 255.f;
	const int32 Pulse = GM->GetGlowPulse();
	for (int32 I = 0; I < 3; ++I)
	{
		const int32 Id = GM->KotrButton(I);
		if (Id == 0)
		{
			continue;
		}
		const float BX = ItemX(ButtonU[I]), BY = ItemY(ButtonV);
		const float BA = (GM->KotrButtonsBlocked() ? 128.f / 255.f : 1.f) * A;
		if (K.Cursor == 20 + I && !GM->KotrButtonsBlocked() && Alpha == 255)
		{
			const float GW = float(40 + int32(float(Pulse) * 1.5f + 3.f)), GH = float(7 + int32(float(Pulse) * 0.5f + 1.f));
			Put(Tex(TEXT("glow_4583")), BX - GW * ItemSX, BY - GH * ItemSY, BX + GW * ItemSX, BY + GH * ItemSY, Srgb(0, 255, 0));
		}
		Put(File(ButtonPlate(Id)), BX - 40.f * ItemSX, BY - 7.f * ItemSY, BX + 40.f * ItemSX, BY + 7.f * ItemSY, FLinearColor(1.f, 1.f, 1.f, BA));
		PutInBox(Tex(ButtonText(Id)), BX - 30.f * ItemSX, BY - 6.f * ItemSY, BX + 30.f * ItemSX, BY + 6.f * ItemSY, FLinearColor(1.f, 1.f, 1.f, BA));
	}
}

void UNMFrontEndWidget::DrawKotrBanner(const ANMFrontEndGameMode* GM)
{
	// func_80116A18
	const FNMKotrState& K = GM->GetKotr();
	if (K.BannerAlpha <= 0 || K.Current < 0 || K.Current >= K.Count - 1)
	{
		return;
	}
	const FNMKotrState::FRecord& R = K.Rec[K.Current];
	const auto IdOf = [&](int32 E) { return E >= 0 && E < FNMKotrState::Max ? K.Ids[E] : 0; };
	const auto CostOf = [&](int32 E) { return E >= 0 && E < FNMKotrState::Max ? K.Costumes[E] & 3 : 0; };
	// func_80115B34
	const bool bTeams = (K.Kind & 2) != 0;
	const auto TagOf = [&](int32 E) { return E >= 0 && E < FNMKotrState::Max ? FMath::Clamp(K.Pads[E] + (bTeams ? 2 : 0), 0, 4) : 0; };
	const auto Id2Of = [&](int32 E) { return bTeams && E >= 0 && E < FNMKotrState::Max ? K.Ids2[E] : 0; };
	const auto Cost2Of = [&](int32 E) { return E >= 0 && E < FNMKotrState::Max ? K.Costumes2[E] & 3 : 0; };
	DrawResultBanner(36.f, K.BannerAlpha, IdOf(R.A), CostOf(R.A), IdOf(R.B), CostOf(R.B), R.Result, TagOf(R.A), TagOf(R.B), R.Minutes, R.Seconds,
		R.Decision >= 0xF0 ? R.Decision - 0xF0 : -1, Id2Of(R.A), Cost2Of(R.A), Id2Of(R.B), Cost2Of(R.B));
}

void UNMFrontEndWidget::DrawResultBanner(float Y, int32 Alpha, int32 IdA, int32 CostA, int32 IdB, int32 CostB, int32 Result, int32 TagA, int32 TagB, int32 Minutes,
	int32 Seconds, int32 Method, int32 IdA2, int32 CostA2, int32 IdB2, int32 CostB2, int32 Lines, bool bTripleCode)
{
	// func_80116A18: drawn where the original's frames show it, further out than the code places it
	if (Alpha <= 0)
	{
		return;
	}
	PutFlat(32.f, Y - 18.f, 448.f, Y + 18.f, Srgb(64, 0, 255, float(Alpha / 2) / 255.f));
	const bool bTeamsA = Lines >= 0 ? (Lines & 1) != 0 : (IdA2 != 0 || IdB2 != 0);
	const bool bTeamsB = Lines >= 0 ? (Lines & 2) != 0 : (IdA2 != 0 || IdB2 != 0);
	const auto NameA = [&](int32 Id, int32 Cost, float NY)
	{
		if (UTexture2D* T = Id ? Tex(FString::Printf(TEXT("txt_short_%d_%d"), Id, Cost)) : nullptr)
		{
			const float W = FMath::Min(float(T->GetSizeX()), 120.f), H = float(T->GetSizeY());
			Put(T, 165.f - W, NY - H * 0.5f, 165.f, NY + H * 0.5f);
		}
	};
	const auto NameB = [&](int32 Id, int32 Cost, float NY)
	{
		if (UTexture2D* T = Id ? Tex(FString::Printf(TEXT("txt_short_%d_%d"), Id, Cost)) : nullptr)
		{
			const float W = FMath::Min(float(T->GetSizeX()), 120.f), H = float(T->GetSizeY());
			Put(T, 314.f, NY - H * 0.5f, 314.f + W, NY + H * 0.5f);
		}
	};
	NameA(IdA, CostA, bTeamsA ? Y - 8.f : Y);
	NameB(IdB, CostB, bTeamsB ? Y - 8.f : Y);
	if (bTeamsA)
	{
		NameA(IdA2, CostA2, Y + 8.f);
	}
	if (bTeamsB)
	{
		NameB(IdB2, CostB2, Y + 8.f);
	}
	UTexture2D* Cap = Tex(TEXT("kr_endcap"));
	Put(Cap, 172.f, Y - 16.f, 188.f, Y + 16.f);
	PutUV(Cap, 295.f, Y - 16.f, 311.f, Y + 16.f, 1.f, 0.f, 0.f, 1.f);
	if (Result == 0)
	{
		Put(File(0x4589), 224.f, Y - 16.f, 256.f, Y + 16.f);
		Put(Tex(FString::Printf(TEXT("kr_tag_%d"), FMath::Clamp(TagA, 0, 4))), 169.f, Y - 8.f, 201.f, Y + 8.f);
		Put(Tex(FString::Printf(TEXT("kr_tag_%d"), FMath::Clamp(TagB, 0, 4))), 277.f, Y - 8.f, 309.f, Y + 8.f);
		return;
	}
	static const TCHAR* const Marks[3] = { TEXT("txt_kr_mark_w"), TEXT("txt_kr_mark_l"), TEXT("txt_kr_mark_d") };
	// func_801168C4
	const auto MarkAt = [&](int32 Mark, int32 Place)
	{
		const int32 P = FMath::Clamp(Place, 0, 3);
		PutPlain(Tex(Marks[FMath::Clamp(Mark, 0, 2)]), P == 1 ? 450.5f : 28.5f, Y + float(NMKotrTables().MarkPos[P][1]), 24.f, 20.f);
	};
	if (bTripleCode)
	{
		// func_80116950
		if (Result == 0xF)
		{
			MarkAt(2, 2);
			MarkAt(2, 3);
			MarkAt(2, 1);
		}
		else
		{
			MarkAt(0, (Result & 3) == 1 ? 2 : (Result & 3) == 2 ? 3 : 1);
			MarkAt(1, (Result & 0xC) == 4 ? 2 : (Result & 0xC) == 8 ? 3 : 1);
		}
	}
	else
	{
		MarkAt(Result == 1 ? 0 : Result == 2 ? 1 : 2, 0);
		MarkAt(Result == 2 ? 0 : Result == 1 ? 1 : 2, 1);
	}
	if (Method < 0)
	{
		return;
	}
	TArray<UTexture2D*, TInlineAllocator<6>> Glyphs;
	const FString Time = FString::Printf(TEXT("%02d:%02d"), Minutes, Seconds);
	float W = 0.f, H = 0.f;
	for (const TCHAR C : Time)
	{
		UTexture2D* G = C == TEXT(':') ? Tex(TEXT("txt_kr_colon")) : Tex(FString::Printf(TEXT("txt_dig_s_%c"), C));
		if (!G)
		{
			Glyphs.Reset();
			break;
		}
		Glyphs.Add(G);
		W += float(G->GetSizeX()) - (Glyphs.Num() > 1 ? 3.f : 0.f);
		H = FMath::Max(H, float(G->GetSizeY()));
	}
	const float S = FMath::Min(1.f, 112.f / FMath::Max(W, 1.f));
	float At = 240.f - W * S * 0.5f;
	for (UTexture2D* G : Glyphs)
	{
		Put(G, At, Y - 8.f - H * 0.5f, At + float(G->GetSizeX()) * S, Y - 8.f + H * 0.5f);
		At += (float(G->GetSizeX()) - 3.f) * S;
	}
	const int32 M = Method & 0xF;
	if (M != 0 && M != 0xC && M != 0xE && M != 0xF)
	{
		PutPlain(Tex(FString::Printf(TEXT("txt_kr_method_%X"), M)), 240.f, Y + 8.f, 112.f, 20.f);
	}
}

void UNMFrontEndWidget::DrawBracket(const ANMFrontEndGameMode* GM)
{
	const FNMKotrState& K = GM->GetKotr();
	const int32 Alpha = GM->GetRowsAlpha(ENMFEScreen::Bracket);
	if (GM->IsKotrEnding())
	{
		PutFlat(0.f, 0.f, 480.f, 240.f, FLinearColor::Black, true);
	}
	if (const int32 SA = GM->GetKotrSelectOutAlpha())
	{
		DrawPage(GM, GM->GetKotrSelectPage(), 0.f, float(SA) / 255.f, false);
	}
	if (const int32 RA = GM->GetKotrRandomOut())
	{
		if (UTexture2D* T = Tex(TEXT("txt_random")))
		{
			const float W = T->GetSizeX(), H = T->GetSizeY();
			Put(T, 0x1B8 - W, 0xD0 - H * 0.5f, 0x1B8, 0xD0 + H * 0.5f, FLinearColor(1.f, 1.f, 1.f, float(RA) / 255.f));
		}
	}
	BuildKotrLines(GM, Alpha);
	if (Alpha > 0)
	{
		const int32 N = K.Count;
		if (!K.bTreeHidden && N >= 3)
		{
			// func_80126624
			const int32 Cur = K.Phase == 1 ? K.Current : -1;
			uint32 Glowed = 0;
			const auto Plate = [&](int32 E, const FIntPoint& At, int32 Flags)
			{
				if (E < 0 || E >= FNMKotrState::Max)
				{
					return;
				}
				int32 F = Flags;
				if ((F & 0x100) && (E == K.HiA || E == K.HiB) && !(Glowed & (1u << E)))
				{
					Glowed |= 1u << E;
				}
				else
				{
					F &= ~0x100;
				}
				DrawKotrPlate(GM, E, float(K.Scroll + At.X), float(24 + At.Y), F, Alpha);
			};
			FIntPoint A, B, W;
			if (ANMFrontEndGameMode::KotrSlots(N, N - 2, A, B, W))
			{
				Plate(K.Rec[N - 1].A, W, Cur == N - 1 ? 0x100 : 0);
			}
			if (N >= 9 && ANMFrontEndGameMode::KotrSlots(N, N - 2, A, B, W))
			{
				const int32 F = (Cur == N - 2 ? 0x100 : 0);
				Plate(K.Rec[N - 2].A, A, F);
				Plate(K.Rec[N - 2].B, B, F);
			}
			for (int32 I = (N >= 9 ? N - 3 : N - 2); I >= 0; --I)
			{
				if (!ANMFrontEndGameMode::KotrSlots(N, I, A, B, W))
				{
					continue;
				}
				const FNMKotrState::FRecord& R = K.Rec[I];
				const int32 F = (R.Result != 0 ? 0x400 : 0) | (I == Cur ? 0x100 : 0);
				if (A.X != B.X)
				{
					const bool bAOuter = (A.X < 0 && A.X < B.X) || (A.X > 0 && B.X < A.X);
					if (bAOuter)
					{
						Plate(R.A, FIntPoint(B.X, A.Y), F | (R.Result == 2 ? 0x200 : 0));
					}
					else
					{
						Plate(R.B, FIntPoint(A.X, B.Y), F | (R.Result == 1 ? 0x200 : 0));
					}
				}
				Plate(R.A, A, F | (R.Result == 2 ? 0x200 : 0));
				Plate(R.B, B, F | (R.Result == 1 ? 0x200 : 0));
			}
		}
		if (K.bPlatesShown)
		{
			// func_80124E50
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				for (int32 Item = 1; Item <= 16; ++Item)
				{
					const int32 E = GM->KotrItemEntrant(Item);
					const bool bLifted = Item == K.Lift + 1 || (K.SwapCount > 0 && Item == K.Lift2 + 1);
					if (E < 0 || (Pass == 1) != bLifted)
					{
						continue;
					}
					const FVector2D P = GM->KotrItemPos(Item);
					const bool bRightHalf = Item >= 9;
					int32 F = (bLifted ? 0 : 0x40) | (bRightHalf ? 0x80 : 0);
					if (E == K.HiA || E == K.HiB)
					{
						F |= 0x100 | (bLifted ? 0 : 0x1000);
					}
					DrawKotrPlate(GM, E, float(P.X), float(P.Y), F, Alpha, bLifted ? 1.25f : 1.f);
				}
			}
		}
		if (K.MoverEntrant >= 0)
		{
			DrawKotrPlate(GM, K.MoverEntrant, float(K.MoverPos.X), float(K.MoverPos.Y), 0, 0xFF);
		}
		DrawKotrButtons(GM, Alpha);
	}
	DrawKotrBanner(GM);
	PutOverlayText(TEXT("txt_kr_option"), 440.f, 208.f, GM->GetPromptAlpha(), true);
}

void UNMFrontEndWidget::DrawKotrOptionsButtons(const ANMFrontEndGameMode* GM)
{
	static const int32 Ids[3] = { 0x61C, 0x627, 0x628 };
	const int32 Alpha = GM->GetRowsAlpha(ENMFEScreen::Options);
	const float A = float(Alpha) / 255.f;
	const int32 Pulse = GM->GetGlowPulse();
	for (int32 I = 0; I < 3; ++I)
	{
		const float BX = ItemX(ButtonU[I]), BY = ItemY(ButtonV);
		if (GM->GetKotrOptionsButton() == I && Alpha == 255)
		{
			const float GW = float(40 + int32(float(Pulse) * 1.5f + 3.f)), GH = float(7 + int32(float(Pulse) * 0.5f + 1.f));
			Put(Tex(TEXT("glow_4583")), BX - GW * ItemSX, BY - GH * ItemSY, BX + GW * ItemSX, BY + GH * ItemSY, Srgb(0, 255, 0));
		}
		Put(File(ButtonPlate(Ids[I])), BX - 40.f * ItemSX, BY - 7.f * ItemSY, BX + 40.f * ItemSX, BY + 7.f * ItemSY, FLinearColor(1.f, 1.f, 1.f, A));
		PutInBox(Tex(ButtonText(Ids[I])), BX - 30.f * ItemSX, BY - 6.f * ItemSY, BX + 30.f * ItemSX, BY + 6.f * ItemSY, FLinearColor(1.f, 1.f, 1.f, A));
	}
}

