// WCW/nWo Revenge's front end in our menus: the select screen's Revenge layout, the arena select's REVENGE category and the pre-match card.

#include "FrontEnd/NMFrontEnd.h"
#include "FrontEnd/NMMenuScreensData.h"
#include "Core/NMTableAsset.h"

#include "Arena/NMArena.h"
#include "Core/NMGameInstance.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"

namespace
{
	// One item unit is 1.595 px across and 1.0633 down in the 480 x 240 framebuffer.
	inline float RvX(float U) { return 241.6f + 1.595f * U; }
	inline float RvY(float V) { return 103.2f + 1.0633f * V; }

	constexpr float RvShadeAlpha = 127.f / 255.f;
	struct FRevengeTTables
	{
		int32 RvWave[16] = {};
		FColor RvBarRamp[8];
	};
	const FRevengeTTables& RevengeT()
	{
		static TNMTableCache<FRevengeTTables> Cache;
		return Cache.Get([](FRevengeTTables& T)
		{
			const UNMMenuScreensData& D = UNMMenuScreensData::Get();
			(void)D;
			const UNMRevengeFrontEndData& RV = UNMRevengeFrontEndData::Get();
			for (int32 I = 0; I < 16 && I < RV.Wave.Num(); ++I) { T.RvWave[I] = RV.Wave[I]; }
			for (int32 I = 0; I < 8 && I < RV.BarColours.Num(); ++I) { T.RvBarRamp[I] = RV.BarColours[I]; }
		});
	}

	// The wave: each corner of the cursor's item moves out by W[t - k], one step an update.
	inline float Wv(int32 K) { return float(RevengeT().RvWave[K & 15]); }

	struct FRvBox
	{
		float L, T, R, B;
	};

	// func_800A1C30's picture quad, each edge at its two corners' mean since we draw rectangles. A held item keeps only BR's +1.
	FRvBox WaveTex(FRvBox Q, int32 T, bool bLive)
	{
		if (!bLive)
		{
			Q.B += 0.5f;
			return Q;
		}
		Q.L -= (Wv(T) + Wv(T - 2)) * 0.5f;
		Q.R += (Wv(T - 1) + Wv(T - 3)) * 0.5f;
		Q.T -= (Wv(T - 4) + Wv(T - 5)) * 0.5f;
		Q.B += (Wv(T - 6) + Wv(T - 7)) * 0.5f;
		return Q;
	}

	// func_800A3500's text quad: the same with the x offsets one less.
	FRvBox WaveText(FRvBox Q, int32 T, bool bLive)
	{
		Q = WaveTex(Q, bLive ? T : 15, bLive);
		Q.L += 1.f;
		Q.R -= 1.f;
		return Q;
	}

	FRvBox RowNameBox(float TexW)
	{
		if (TexW >= 128.f)
		{
			return { -58.f, -6.f, 58.f, 6.f };
		}
		const float A = FMath::FloorToFloat(TexW * 0.45703125f);
		return { -(A + 3.f), -6.f, A - 3.f, 6.f };
	}

	constexpr float RvListU = -63.f, RvBannerV = -31.f, RvRowV = -14.f, RvRowStep = 14.f;
	constexpr float RvBoxU = 56.f, RvBoxV = -26.f;
	constexpr float RvArenaU = -78.f, RvArenaV = -39.f, RvArenaStep = 26.f;
	constexpr float RvIconW = 32.f, RvIconH = 96.f;
	constexpr int32 RvIconVs = 5;

	// The stable slide over 15 updates; from n = 7 the old page's pieces tumble (m = n - 6).
	inline float SlideOut(int32 N) { return FMath::Min(96.f, 3.f * N * (N + 1)); }
	inline float SlideIn(int32 N) { return FMath::Max(0.f, 96.f - 3.f * N * (N + 1)); }
	inline int32 SlideAlphaIn(int32 N) { return FMath::Min(255, (N + 1) * (N + 2)); }

	// The bar item's own definition lights five segments, whatever the wrestler.
	constexpr int32 RvBarLit = 5;

	inline FLinearColor RvColor(const FColor& C, float A = 1.f)
	{
		FLinearColor L(C);
		L.A = A;
		return L;
	}
}

bool ANMFrontEndGameMode::IsRevengeCard() const
{
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	// Revenge's card is for two: other kinds keep NM's matchup in every arena.
	return (Screen == ENMFEScreen::Matchup || Screen == ENMFEScreen::PostMatch) && KindMode() != 1 && !IsTagKind() && !IsThreeWayKind() && GI
		&& NMArena::IsRevengeVenue(GI->LastArena);
}

int32 ANMFrontEndGameMode::RevengeStageRow() const
{
	// Revenge's front end draws an arena's entrance stage behind its menus: on its arena select the cursor's row's, elsewhere the
	// chosen arena's.
	if (IsArenaRevenge())
	{
		return FMath::Clamp(ArenaRow, 0, NMArena::RevengeRows - 1);
	}
	if (IsRevengeLayout() || IsRevengeCard())
	{
		const UNMGameInstance* GI = UNMGameInstance::Get(this);
		return FMath::Max(GI ? NMArena::RevengeRowOf(GI->LastArena) : 0, 0);
	}
	return -1;
}

void UNMFrontEndWidget::PutSpun(UTexture2D* T, float X0, float Y0, float X1, float Y1, float Degrees, const FLinearColor& Color)
{
	const int32 Index = Used;
	Put(T, X0, Y0, X1, Y1, Color);
	if (Used == Index || FMath::IsNearlyZero(Degrees))
	{
		return;
	}
	UImage* Img = Pool[Index];
	Img->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	Img->SetRenderTransformAngle(Degrees);
	PoolState[Index] |= 2;
}

void UNMFrontEndWidget::DrawRevengeHeaders(const ANMFrontEndGameMode* GM, float DV, float Alpha)
{
	// Our modes and kinds as Revenge names theirs; a Royal Rumble and a triple threat are its Battle Royal.
	const int32 Mode = GM->GetMenuMode();
	const TCHAR* const ModeArt = Mode == 0 ? TEXT("rv_head_exhibition") : Mode == 8 ? TEXT("rv_head_championship") : TEXT("rv_head_special");
	const TCHAR* const KindArt = GM->KindMode() == 1 || GM->IsTripleKind() ? TEXT("rv_head_battleroyal") : GM->IsTagKind() ? TEXT("rv_head_tag")
		: GM->IsHandicapKind() ? TEXT("rv_head_handicap") : TEXT("rv_head_single");
	const FLinearColor C(1.f, 1.f, 1.f, Alpha);
	Put(Tex(ModeArt), RvX(-78.f - 48.f), RvY(-65.f - 12.f + DV), RvX(-78.f + 48.f), RvY(-65.f + 12.f + DV), C);
	Put(Tex(KindArt), RvX(26.f - 48.f), RvY(-65.f - 12.f + DV), RvX(26.f + 48.f), RvY(-65.f + 12.f + DV), C);
}

void UNMFrontEndWidget::DrawRevengePage(const ANMFrontEndGameMode* GM, int32 PageIndex, float DU, int32 Alpha, bool bCurrent, int32 Tumble)
{
	if (Alpha <= 0)
	{
		return;
	}
	const float A = float(Alpha) / 255.f;
	const float M = float(Tumble);
	const float Spin = Tumble > 0 ? (0.805f * M * M + 3.4f * M) * float(GM->GetRvSlideDir()) : 0.f;
	const float Drop = Tumble > 0 ? 0.4f * M * M + 2.1f * M : 0.f;
	const float Scale = Tumble > 0 ? 1.f - 0.015f * M : 1.f;
	const auto Piece = [&](UTexture2D* T, float U, float V, const FRvBox& Q, const FLinearColor& C)
	{
		const float CU = U + DU + (Q.L + Q.R) * 0.5f, CV = V + Drop + (Q.T + Q.B) * 0.5f;
		const float HU = (Q.R - Q.L) * 0.5f * Scale, HV = (Q.B - Q.T) * 0.5f * Scale;
		PutSpun(T, RvX(CU - HU), RvY(CV - HV), RvX(CU + HU), RvY(CV + HV), Spin, C);
	};
	Piece(Tex(ANMFrontEndGameMode::RevengeBanner(PageIndex)), RvListU, RvBannerV, { -59.f, -7.f, 59.f, 7.f }, FLinearColor(1.f, 1.f, 1.f, A));
	// The bar is plain black at half alpha, as the real game shows it.
	const int32 N = ANMFrontEndGameMode::PageSize(PageIndex);
	const int32 Focus = bCurrent ? GM->GetTile() : -1;
	UTexture2D* const Bar = nullptr;
	const auto Row = [&](int32 I)
	{
		const bool bLive = I == Focus;
		const int32 Id = ANMFrontEndGameMode::PageWrestler(PageIndex, I);
		// Revenge leaves a locked wrestler out; we list everyone, one that can't be picked now at half alpha, as on VPW2's page.
		const float RowA = A * (GM->CanPick(Id) ? 1.f : 0.5f);
		const float V = RvRowV + RvRowStep * I;
		const int32 T = GM->GetRvFocusTicks();   // (Revenge's clock: 20 updates a second)
		if (bLive)
		{
			Piece(Tex(TEXT("rv_cursor_box")), RvListU, V, { -61.f, -8.f, 61.f, 8.f }, FLinearColor(1.f, 1.f, 1.f, A));
		}
		Piece(Bar, RvListU, V, WaveTex({ -59.f, -7.f, 59.f, 7.f }, T, bLive), FLinearColor(0.f, 0.f, 0.f, RowA * RvShadeAlpha));
		const int32 C = bLive ? GM->GetCostume() : 0;
		if (UTexture2D* Name = Tex(FString::Printf(TEXT("txt_rvw_name_%d_%d"), Id, C)))
		{
			Piece(Name, RvListU, V, WaveText(RowNameBox(float(Name->GetSizeX())), T, bLive), FLinearColor(1.f, 1.f, 1.f, RowA));
		}
	};
	for (int32 I = 0; I < N; ++I)
	{
		if (I != Focus)
		{
			Row(I);
		}
	}
	if (Focus >= 0 && Focus < N)
	{
		Row(Focus);
	}
}

void UNMFrontEndWidget::DrawSelectRevenge(const ANMFrontEndGameMode* GM)
{
	DrawRevengeHeaders(GM);
	const int32 Slide = GM->GetRvSlide();
	const float Dir = float(GM->GetRvSlideDir());
	if (Slide > 0)
	{
		const int32 OldA = 255 - SlideAlphaIn(Slide);
		DrawRevengePage(GM, GM->GetOldPage(), -Dir * SlideOut(Slide), OldA, false, FMath::Max(0, Slide - 6));
		DrawRevengePage(GM, GM->GetPage(), Dir * SlideIn(Slide), SlideAlphaIn(Slide), true, 0);
	}
	else
	{
		DrawRevengePage(GM, GM->GetPage(), 0.f, 255, true, 0);
	}

	UTexture2D* Icons = Tex(TEXT("rv_player_icons"));
	const int32 Count = GM->GetRvUpdates();
	const auto Cell = [&](int32 K, const FRvBox& Q)
	{
		const float V0 = (16.f * K) / RvIconH, V1 = (16.f * K + 16.f) / RvIconH;
		const float U0 = K == RvIconVs ? 0.f : 4.f / RvIconW, U1 = K == RvIconVs ? 1.f : 28.f / RvIconW;
		PutUV(Icons, RvX(RvBoxU + Q.L), RvY(RvBoxV + Q.T), RvX(RvBoxU + Q.R), RvY(RvBoxV + Q.B), U0, V0, U1, V1);
	};
	const FRvBox LeftQ = { -36.f, -6.f, -18.f, 6.f }, RightQ = { 18.f, -6.f, 36.f, 6.f };
	const auto Picker = [&](int32 Pad, const FRvBox& Q)
	{
		Put(Tex(TEXT("rv_cursor_box")), RvX(RvBoxU + Q.L), RvY(RvBoxV + Q.T), RvX(RvBoxU + Q.R), RvY(RvBoxV + Q.B));
		Cell(FMath::Clamp(Pad, 0, 4), WaveTex(Q, Count, true));
	};
	Cell(RvIconVs, { -12.f, -6.f, 12.f, 6.f });
	const int32 Slots = GM->NumSlots();
	const int32 Cur = FMath::Min(GM->GetCurSlot(), Slots - 1);
	// More than two picks: the left cell says who is picking, the right counts the picks (our own addition).
	const bool bCounter = GM->KindMode() == 1 || GM->GetMenuMode() == 3 || GM->IsTagKind() || GM->IsThreeWayKind();
	if (bCounter)
	{
		const bool bTag = GM->IsTagKind() && GM->KindMode() != 1 && GM->GetMenuMode() != 3;
		const int32 Team = GM->TeamOfSlot(Cur);
		const int32 Pad = bTag || GM->IsThreeWayKind() ? GM->SlotLabelPad(Cur) : Team >= 0 ? GM->GetSlotController(Team) : 0;
		Picker(Pad, LeftQ);
		const FString Text = FString::Printf(TEXT("%d/%d"), FMath::Min(GM->GetCurSlot() + 1, Slots), Slots);
		TArray<UTexture2D*> Glyphs;
		float Width = 0.f, Height = 1.f;
		for (const TCHAR Ch : Text)
		{
			UTexture2D* G = Tex(Ch == TEXT('/') ? FString(TEXT("txt_dig_rv_slash")) : FString::Printf(TEXT("txt_dig_rv_%c"), Ch));
			if (G)
			{
				Glyphs.Add(G);
				Width += float(G->GetSizeX() - 1);
				Height = FMath::Max(Height, float(G->GetSizeY()));
			}
		}
		const float PxH = RvY(6.f) - RvY(-6.f), S = PxH / Height;
		const float CX = RvX(RvBoxU + (RightQ.L + RightQ.R) * 0.5f);
		float X = CX - (Width + 1.f) * S * 0.5f;
		for (UTexture2D* G : Glyphs)
		{
			Put(G, X, RvY(RvBoxV - 6.f), X + G->GetSizeX() * S, RvY(RvBoxV + 6.f));
			X += (G->GetSizeX() - 1) * S;
		}
	}
	else
	{
		for (int32 I = 0; I < 2; ++I)
		{
			const FRvBox& Q = I == 0 ? LeftQ : RightQ;
			const int32 Id = GM->GetSlotId(I);
			if (Id > 0 && I < GM->GetCurSlot())
			{
				if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_short_%d_%d"), Id, GM->GetSlotCostume(I))))
				{
					const float CX = RvX(RvBoxU + (I == 0 ? -22.f : 22.f)), HW = T->GetSizeX() * 1.387f * 0.5f;
					Put(T, CX - HW, RvY(RvBoxV - 6.f), CX + HW, RvY(RvBoxV + 6.f));
				}
			}
			else if (I == Cur)
			{
				Picker(GM->GetSlotController(I), Q);
			}
			else
			{
				Cell(FMath::Clamp(GM->GetSlotController(I), 0, 4), Q);
			}
		}
	}

	const int32 Id = GM->FocusedId();
	if (Id != 0 && (Slide == 0 || Slide >= 13))
	{
		PutFlat(268.f, 169.f, 428.f, 205.f, FLinearColor(0.f, 0.f, 0.f, RvShadeAlpha));
		if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_short_%d_%d"), Id, GM->GetCostume())))
		{
			const float X0 = FMath::FloorToFloat(348.f - float(T->GetSizeX() / 2));
			Put(T, X0, 173.f, X0 + T->GetSizeX(), 173.f + T->GetSizeY());
		}
		if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_rvw_height_%d"), Id)))
		{
			Put(T, 340.f - T->GetSizeX(), 187.f, 340.f, 187.f + T->GetSizeY());
		}
		if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_rvw_weight_%d"), Id)))
		{
			Put(T, 356.f, 187.f, 356.f + T->GetSizeX(), 187.f + T->GetSizeY());
		}
	}
}

void UNMFrontEndWidget::DrawArenaRevenge(const ANMFrontEndGameMode* GM)
{
	DrawRevengeHeaders(GM);
	const int32 Focus = GM->GetArenaRow();
	const int32 T = GM->GetArenaRowTimer();
	static const float Pop[3] = { 6.f, 4.f, 2.f };
	for (int32 I = 0; I < NMArena::RevengeRows; ++I)
	{
		if (I == Focus)
		{
			continue;
		}
		const float V = RvArenaV + RvArenaStep * I;
		const FRvBox Q = WaveTex({ -48.f, -12.f, 48.f, 12.f }, 15, false);
		Put(Tex(FString::Printf(TEXT("txt_rva_%d"), I)), RvX(RvArenaU + Q.L), RvY(V + Q.T), RvX(RvArenaU + Q.R), RvY(V + Q.B));
	}
	if (Focus >= 0 && Focus < NMArena::RevengeRows)
	{
		const float V = RvArenaV + RvArenaStep * Focus;
		Put(Tex(TEXT("rv_cursor_box")), RvX(RvArenaU - 50.f), RvY(V - 14.f), RvX(RvArenaU + 50.f), RvY(V + 14.f));
		FRvBox Q = WaveTex({ -48.f, -12.f, 48.f, 12.f }, T, true);
		if (T >= 0 && T < 3)
		{
			Q.T -= Pop[T];
			Q.B += Pop[T];
		}
		Put(Tex(FString::Printf(TEXT("txt_rva_%d"), Focus)), RvX(RvArenaU + Q.L), RvY(V + Q.T), RvX(RvArenaU + Q.R), RvY(V + Q.B));
	}
}

void UNMFrontEndWidget::DrawMatchupRevenge(const ANMFrontEndGameMode* GM)
{
	DrawRevengeHeaders(GM);
	Put(Tex(TEXT("rv_vs_emblem")), RvX(-24.f), RvY(26.f - 24.f), RvX(24.f), RvY(26.f + 24.f));
	UTexture2D* Icons = Tex(TEXT("rv_player_icons"));
	const int32 Count = GM->GetRvUpdates();
	for (int32 K = 0; K < 2; ++K)
	{
		const int32 S = GM->SelectSlotOfMatch(K);
		const float DU = 144.f * K, DV = 64.f * K;
		if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_vsname_%d_%d"), GM->GetSlotId(S), GM->GetSlotCostume(S))))
		{
			const float W = FMath::Min(float(T->GetSizeX()), 144.f) * 1.175f, H = T->GetSizeY() * 0.764f;
			const float CX = RvX(-71.4f + DU), CY = RvY(-21.5f + DV);
			Put(T, CX - W * 0.5f, CY - H * 0.5f, CX + W * 0.5f, CY + H * 0.5f);
		}
		const float BU = -72.f + DU, BV = -8.f + DV;
		PutFlat(RvX(BU - 42.f), RvY(BV - 5.f), RvX(BU + 42.f), RvY(BV + 5.f), RvColor(FColor(255, 0, 0)));
		PutFlat(RvX(BU - 40.f), RvY(BV - 3.f), RvX(BU + 40.f), RvY(BV + 3.f), RvColor(FColor(0, 0, 0)));
		for (int32 I = 0; I < RvBarLit; ++I)
		{
			const float SU = BU + (float(I) - 3.5f) * 10.f;
			PutFlat(RvX(SU - 4.f), RvY(BV - 2.f), RvX(SU + 4.f), RvY(BV + 2.f), RvColor(RevengeT().RvBarRamp[I]));
		}
		const int32 Pad = GM->GetSlotController(S);
		if (Pad >= 1 && Pad <= 4 && Icons)
		{
			const FRvBox Q = WaveTex({ -12.f, -14.f, 12.f, 14.f }, Count, true);
			const float LU = -23.f + DU, LV = -8.f + DV;
			PutUV(Icons, RvX(LU + Q.L), RvY(LV + Q.T), RvX(LU + Q.R), RvY(LV + Q.B), 1.f / RvIconW, (16.f * Pad + 1.f) / RvIconH, 24.f / RvIconW,
				(16.f * Pad + 15.f) / RvIconH);
		}
	}
}

