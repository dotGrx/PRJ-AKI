// WWF WrestleMania 2000's front end in the port's menus (Docs/PRJAKI_WM2000.md): the select screen's WrestleMania 2000 layout, the arena
// select's WRESTLEMANIA 2000 category and the pre-match card in one of its seven arenas. Places are in the 480 x 240 framebuffer
// WM2000 and the port's menus share. The select runs on VPW2's select logic (WM2000's is VPW2's code) with WM2000's art.

#include "FrontEnd/NMFrontEnd.h"
#include "FrontEnd/NMWm2kFrontEndData.h"
#include "Core/NMData.h"

#include "Arena/NMArena.h"
#include "Core/NMGameInstance.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"

namespace
{
	// The wave: the cursor's item and frame move each edge by W[t - k], t the updates since the cursor came there
// the wave, the tilt, the boxes, the flight, the cards and the labels are DA_WM_FrontEnd's
	const UNMWm2kFrontEndData& WmData() { return UNMWm2kFrontEndData::Get(); }
	inline float Wv(int32 K) { const TArray<int32>& W = WmData().Wave; return W.Num() ? float(W[(K & 15) % W.Num()]) : 0.f; }
	constexpr float UX = 1.6f, UY = 1.0667f;

	struct FWmBox
	{
		float L, T, R, B;
	};

	FWmBox WaveItem(const FWmBox& Q, int32 T)
	{
		return { Q.L + UX * (1.f - Wv(T + 1)), Q.T - UY * Wv(T - 3), Q.R + UX * Wv(T - 2), Q.B + UY * (Wv(T - 6) - 1.f) };
	}

	FWmBox WaveFrame(const FWmBox& Q, int32 T)
	{
		return { Q.L - UX * Wv(T), Q.T - UY * Wv(T - 4), Q.R + UX * Wv(T - 3), Q.B + UY * Wv(T - 7) };
	}

	float ArriveTilt(int32 T) { const TArray<float>& L = WmData().ArriveTilt; return L.IsValidIndex(T) ? L[T] : 0.f; }

	// N64 colours are display-space; a UMG tint is linear
	inline FLinearColor WmSrgb(uint8 R, uint8 G, uint8 B, float A = 1.f)
	{
		FLinearColor L(FColor(R, G, B));
		L.A = A;
		return L;
	}
	// everything but the cursor's item is drawn at half shade
	inline FLinearColor Half(float A = 1.f) { return WmSrgb(0x80, 0x80, 0x80, A); }

	constexpr float RowL = 45.4f, RowR = 225.6f, RowTop = 83.f, RowStep = 17.f, RowH = 16.f;
	constexpr float NameCX = 136.3f, NameSX = 1.085f, NameH = 14.9f, NameMaxW = 176.f;
	FWmBox Box(const FNMMenuBox& B) { return { B.Left, B.Top, B.Right, B.Bottom }; }
	FWmBox BoxAt(const TArray<FNMMenuBox>& L, int32 I) { return L.IsValidIndex(I) ? Box(L[I]) : FWmBox{ 0.f, 0.f, 0.f, 0.f }; }
	inline FWmBox RowFrame(const FWmBox& Q) { return { Q.L - 4.f * UX, Q.T - 3.f * UY, Q.R + 5.f * UX, Q.B + 2.f * UY }; }
	inline FWmBox RowBox(int32 I) { return { RowL, RowTop + RowStep * I, RowR, RowTop + RowStep * I + RowH }; }

	// A stable change is VPW2's page slide (the new page in from the side over 96 of its item units, its alpha with it); a pick
	// returns at once; the wrestler is up 6 updates after the cursor stops and the info box fades with him
	constexpr float SlideUnit = 1.6f;

	inline float PickOutAlpha(int32 K) { return FMath::Max(0.f, 255.f - 1.5f * float(K * (K + 1))) / 255.f; }

	// The select model's clips: the stand looped; at the end of each clip a count goes up, wrapping 9 -> 0; at 2 the clip of code
	// 0xE3 plays, at 8 that of 0xE6, else the stand (his Character Data's Select Screen Clips)

	constexpr int32 WmFlyLast = 14;

	constexpr float HeadInset = 2.1f;

	constexpr float LogoHalfW = 78.2f;
	inline FWmBox ArenaFrame(const FWmBox& Q) { return { Q.L - 3.f * UX, Q.T - 4.f * UY, Q.R + 4.f * UX, Q.B + 3.f * UY }; }

	constexpr float CardBase = 200.f;

	/** The header strings by the port's mode and match kind (WM2000's own where it has the words). */
	FString ModeArt(const ANMFrontEndGameMode* GM)
	{
		switch (GM->GetMenuMode())
		{
		case 1: return TEXT("txt_wmw_mode_rumble");
		case 2: return TEXT("txt_wmw_mode_ppv");
		case 3: return TEXT("txt_wmw_mode_kotr");
		case 4: return TEXT("txt_wmw_mode_referee");
		case 5: return TEXT("txt_wmw_mode_ladder");
		case 6: return TEXT("txt_wmw_mode_ironman");
		case 8: return TEXT("txt_wmw_mode_story");
		default: return TEXT("txt_wmw_mode_exhibition");
		}
	}
	FString KindArt(const ANMFrontEndGameMode* GM)
	{
		const int32 Mode = GM->GetMenuMode(), K = GM->KindMode();
		return K == 1 ? TEXT("kind_rumble") : K == 4 ? TEXT("kind_referee") : (Mode == 3 && (GM->GetKotr().Kind & 0x40)) || Mode == 5 || (Mode == 2 && K == 5) ? TEXT("kind_ladder")
			: Mode == 6 ? TEXT("kind_ironman") : GM->IsCageKind() ? TEXT("kind_cage") : GM->IsTagKind() ? TEXT("kind_tag") : GM->IsTripleKind() ? TEXT("kind_triple")
			: GM->IsHandicapKind() ? TEXT("kind_handicap") : TEXT("kind_single");
	}
}

bool ANMFrontEndGameMode::IsWm2kCard() const
{
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	// a Royal Rumble, a tag kind, a triple threat and a handicap keep NM's matchup in every arena: WM2000's card is laid out for two
	return (Screen == ENMFEScreen::Matchup || Screen == ENMFEScreen::PostMatch) && KindMode() != 1 && !IsTagKind() && !IsThreeWayKind() && GI
		&& NMArena::IsWM2000Venue(GI->LastArena);
}

FName ANMFrontEndGameMode::Wm2kSelectClip(int32 Id, int32 Which)
{
	const UNMRosterData* Roster = UNMRosterData::Get();
	const UNMWrestlerData* W = Roster ? Roster->FindWrestler(RowOf(Id)) : nullptr;
	const int32 I = FMath::Clamp(Which, 0, 2);
	return W && W->SelectScreenClips.IsValidIndex(I) && !W->SelectScreenClips[I].IsNull() ? FName(*W->SelectScreenClips[I].ToSoftObjectPath().GetAssetName()) : NAME_None;
}

FName ANMFrontEndGameMode::Wm2kPlayableSelectClip(ANMFrontEndModel* M, int32 Id, int32 Which) const
{
	// a clip not baked yet plays the stand, then No Mercy's twin of WM2000's common stand
	for (const FName N : { Wm2kSelectClip(Id, Which), Wm2kSelectClip(Id, 0), FName(TEXT("A_43AA")) })
	{
		if (!N.IsNone() && M && M->FindAnim(N))
		{
			return N;
		}
	}
	return FName(TEXT("A_43AA"));
}

bool ANMFrontEndGameMode::Wm2kCardModel(int32 I, int32 N, FVector& Pos, float& Rot, FName& Clip)
{
	static const int32 Two[2] = { 0, 1 }, Three[3] = { 2, 4, 3 };
	if (I < 0 || I >= N || N < 2 || N > 3)
	{
		return false;
	}
	const int32 E = N == 2 ? Two[I] : Three[I];
	const TArray<FNMWm2kCardModel>& Models = WmData().CardModels;
	if (!Models.IsValidIndex(E))
	{
		return false;
	}
	const FNMWm2kCardModel& M = Models[E];
	Pos = M.Place;
	Rot = M.Turn;
	Clip = M.Clip.IsNull() ? NAME_None : FName(*M.Clip.ToSoftObjectPath().GetAssetName());
	return true;
}

int32 ANMFrontEndGameMode::Wm2kArenaRow() const
{
	if (IsArenaWm2k())
	{
		return FMath::Clamp(ArenaRow, 0, NMArena::WM2000Rows - 1);
	}
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	return GI ? NMArena::WM2000RowOf(GI->LastArena) : -1;
}

void UNMFrontEndWidget::PutWm2kFrame(float X0, float Y0, float X1, float Y1, float Alpha)
{
	UTexture2D* T = Tex(TEXT("wm_cursor"));
	const float CW = 12.f * UX, CH = 12.f * UY;
	const float Xs[4] = { X0, X0 + CW, X1 - CW, X1 }, Ys[4] = { Y0, Y0 + CH, Y1 - CH, Y1 };
	const float Us[4] = { 0.f, 0.25f, 0.75f, 1.f };
	const FLinearColor C(1.f, 1.f, 1.f, Alpha);
	for (int32 J = 0; J < 3; ++J)
	{
		for (int32 I = 0; I < 3; ++I)
		{
			PutUV(T, Xs[I], Ys[J], Xs[I + 1], Ys[J + 1], Us[I], Us[J], Us[I + 1], Us[J + 1], C);
		}
	}
}

void UNMFrontEndWidget::PutQuad(UTexture2D* T, const FVector2D P[4], const FLinearColor& Color)
{
	// the image laid out at the parallelogram's centre, then carried onto it by its render transform: Slate's scale, then shear,
	// then turn, about the image's centre. In screen pixels (the 480 x 240 units scale unevenly)
	const FVector2D U = P[1] - P[0], V = P[3] - P[0];
	const FVector2D Centre = (P[0] + P[2]) * 0.5;
	const float W = FMath::Max(1.f, float(U.Size())), H = FMath::Max(1.f, float(V.Size()));
	const int32 Index = Used;
	Put(T, Centre.X - W * 0.5f, Centre.Y - H * 0.5f, Centre.X + W * 0.5f, Centre.Y + H * 0.5f, Color);
	if (Used == Index)
	{
		return;
	}
	const float Ws = W * ScaleX, Hs = H * ScaleY;
	// M = Rotate(Angle) x [[A, B], [0, D]], [[A, B], [0, D]] = Shear(B / D) x Scale(A, D)
	const float M00 = float(U.X) * ScaleX / Ws, M10 = float(U.Y) * ScaleY / Ws, M01 = float(V.X) * ScaleX / Hs, M11 = float(V.Y) * ScaleY / Hs;
	const float Ang = FMath::Atan2(M10, M00);
	const float A = FMath::Sqrt(M00 * M00 + M10 * M10);
	const float C = FMath::Cos(Ang), S = FMath::Sin(Ang);
	const float B = C * M01 + S * M11, D = -S * M01 + C * M11;
	UImage* Img = Pool[Index];
	Img->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	FWidgetTransform X;
	X.Scale = FVector2D(A, D);
	X.Shear = FVector2D(FMath::RadiansToDegrees(FMath::Atan(FMath::IsNearlyZero(D) ? 0.f : B / D)), 0.f);
	X.Angle = FMath::RadiansToDegrees(Ang);
	Img->SetRenderTransform(X);
	PoolState[Index] |= 4;
}

void UNMFrontEndWidget::DrawWm2kHeaders(const ANMFrontEndGameMode* GM, bool bSelect)
{
	const auto Head = [&](const TCHAR* Box, const FWmBox& Q, const FString& Text)
	{
		Put(Tex(Box), Q.L, Q.T, Q.R, Q.B, Half());
		Put(Tex(Text), Q.L + HeadInset, Q.T, Q.R - HeadInset, Q.B);
	};
	Head(TEXT("wm_box_mode"), Box(WmData().ModeBox), ModeArt(GM));
	Head(TEXT("wm_box_match"), Box(WmData().MatchBox), FString(TEXT("txt_wmw_")) + KindArt(GM));
	if (!bSelect)
	{
		return;
	}
	const FWmBox ArenaBox = Box(WmData().ArenaBox);
	Put(Tex(TEXT("wm_box_arena")), ArenaBox.L, ArenaBox.T, ArenaBox.R, ArenaBox.B);
	const UNMGameInstance* GI = UNMGameInstance::Get(GM);
	const int32 Arena = GI ? GI->LastArena : 0;
	if (NMArena::IsWM2000Venue(Arena))
	{
		const int32 Row = NMArena::WM2000RowOf(Arena);
		Put(Tex(FString::Printf(TEXT("txt_wma_%d_l"), Row)), 203.9f, ArenaBox.T, 241.1f, ArenaBox.B);
		Put(Tex(FString::Printf(TEXT("txt_wma_%d_r"), Row)), 241.1f, ArenaBox.T, 277.2f, ArenaBox.B);
	}
	else
	{
		UTexture2D* T = Arena >= 0 && Arena <= 9 ? File(0x462B + Arena) : NMArena::IsRevengeVenue(Arena) ? Tex(FString::Printf(TEXT("txt_rva_%d"), NMArena::RevengeRowOf(Arena)))
			: Tex(FString::Printf(TEXT("txt_vpa_%d"), FMath::Max(NMArena::VpwRowOf(Arena), 0)));
		PutInBox(T, 203.9f, ArenaBox.T, 277.2f, ArenaBox.B);
	}
	UTexture2D* S = Tex(TEXT("wm_player_strip"));
	const FWmBox Strip = Box(WmData().PlayerStrip);
	PutUV(S, Strip.L, Strip.T, Strip.R, Strip.B, 0.f, 0.f, 127.f / 128.f, 0.5f);
	const int32 Count = GM->GetUpdateCount();
	const auto Cell = [&](int32 Pad, const FWmBox& Q)
	{
		const float U0 = 24.f * FMath::Clamp(Pad, 0, 4) / 128.f;
		PutUV(S, Q.L, Q.T, Q.R, Q.B, U0, 0.5f, U0 + 24.f / 128.f, 1.f);
	};
	const int32 Slots = GM->NumSlots();
	const int32 Cur = FMath::Min(GM->GetCurSlot(), Slots - 1);
	// more than two picks don't fit the strip's two cells: the left says who is picking, the right counts the picks
	const bool bCounter = GM->KindMode() == 1 || GM->GetMenuMode() == 3 || GM->IsTagKind() || GM->IsThreeWayKind();
	if (bCounter)
	{
		const bool bTag = GM->IsTagKind() && GM->KindMode() != 1 && GM->GetMenuMode() != 3;
		const int32 Team = GM->TeamOfSlot(Cur);
		const int32 Pad = bTag || GM->IsThreeWayKind() ? GM->SlotLabelPad(Cur) : Team >= 0 ? GM->GetSlotController(Team) : 0;
		Cell(Pad, WaveFrame(BoxAt(WmData().PlayerStripCells, 0), Count));
		const FString Text = FString::Printf(TEXT("%d/%d"), FMath::Min(GM->GetCurSlot() + 1, Slots), Slots);
		TArray<UTexture2D*> Glyphs;
		float Width = 0.f, Height = 1.f;
		for (const TCHAR Ch : Text)
		{
			if (UTexture2D* G = Tex(Ch == TEXT('/') ? FString(TEXT("txt_dig_wm_slash")) : FString::Printf(TEXT("txt_dig_wm_%c"), Ch)))
			{
				Glyphs.Add(G);
				Width += float(G->GetSizeX() - 1);
				Height = FMath::Max(Height, float(G->GetSizeY()));
			}
		}
		const FWmBox Q = BoxAt(WmData().PlayerStripCells, 1);
		const float SH = (Q.B - Q.T) / Height;
		float X = (Q.L + Q.R) * 0.5f - (Width + 1.f) * SH * 0.5f;
		for (UTexture2D* G : Glyphs)
		{
			Put(G, X, Q.T, X + G->GetSizeX() * SH, Q.B);
			X += (G->GetSizeX() - 1) * SH;
		}
		return;
	}
	for (int32 I = 0; I < 2; ++I)
	{
		const FWmBox Q = BoxAt(WmData().PlayerStripCells, I);
		const int32 Id = GM->GetSlotId(I);
		if (Id > 0 && I < GM->GetCurSlot())
		{
			if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_wmw_short_%d_%d"), Id, GM->GetSlotCostume(I))))
			{
				const float CX = (Q.L + Q.R) * 0.5f, HW = T->GetSizeX() * 1.28f * 0.5f;
				Put(T, CX - HW, 25.6f, CX + HW, 42.6f);
			}
		}
		else
		{
			Cell(GM->GetSlotController(I), I == Cur ? WaveFrame(Q, Count) : Q);
		}
	}
}

void UNMFrontEndWidget::DrawWm2kPage(const ANMFrontEndGameMode* GM, int32 PageIndex, float DX, bool bCurrent, float Alpha)
{
	const FLinearColor White(1.f, 1.f, 1.f, Alpha);
	const FWmBox StableBar = Box(WmData().StableBar);
	PutUV(Tex(TEXT("wm_stable_bar")), StableBar.L + DX, StableBar.T, StableBar.R + DX, StableBar.B, 15.f / 128.f, 0.f, 111.f / 128.f, 15.f / 16.f, White);
	if (UTexture2D* T = Tex(ANMFrontEndGameMode::Wm2kBanner(PageIndex)))
	{
		const float HW = FMath::Min(T->GetSizeX() * NameSX, NameMaxW) * 0.5f;
		Put(T, NameCX + DX - HW, StableBar.T, NameCX + DX + HW, StableBar.T + NameH, White);
	}
	const int32 N = ANMFrontEndGameMode::PageSize(PageIndex);
	const int32 Focus = bCurrent ? GM->GetTile() : -1;
	UTexture2D* Bar = Tex(TEXT("wm_bar_red_metal"));
	if (bCurrent)
	{
		// every Type's name of the page is loaded with it: a picture loaded on the update it is first drawn shows blank for one frame
		for (int32 I = 0; I < N; ++I)
		{
			const int32 Id = ANMFrontEndGameMode::PageWrestler(PageIndex, I);
			for (int32 C = 0; C < 4; ++C)
			{
				Tex(FString::Printf(TEXT("txt_wmw_name_%d_%d"), Id, C));
				Tex(FString::Printf(TEXT("txt_short_%d_%d"), Id, C));
			}
		}
	}
	const auto Name = [&](int32 I, float RowA)
	{
		const int32 Id = ANMFrontEndGameMode::PageWrestler(PageIndex, I);
		const int32 C = I == Focus ? GM->GetCostume() : 0;
		if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_wmw_name_%d_%d"), Id, C)))
		{
			const float HW = FMath::Min(T->GetSizeX() * NameSX, NameMaxW) * 0.5f;
			const FWmBox Q = RowBox(I);
			Put(T, NameCX + DX - HW, Q.T, NameCX + DX + HW, Q.T + NameH, FLinearColor(1.f, 1.f, 1.f, RowA * Alpha));
		}
	};
	for (int32 I = 0; I < N; ++I)
	{
		if (I == Focus)
		{
			continue;
		}
		// the port lists everyone, one it can't pick now at half alpha, as on VPW2's page
		const float RowA = GM->CanPick(ANMFrontEndGameMode::PageWrestler(PageIndex, I)) ? 1.f : 0.5f;
		const FWmBox Q = RowBox(I);
		Put(Bar, Q.L + DX, Q.T, Q.R + DX, Q.B, Half(RowA * Alpha));
		Name(I, RowA);
	}
	if (Focus < 0 || Focus >= N)
	{
		return;
	}
	const int32 T = FMath::Max(0, GM->GetFocusTimer() - 1);
	const FWmBox Q = RowBox(Focus);
	const FWmBox F = WaveFrame(RowFrame(Q), T);
	PutWm2kFrame(F.L + DX, F.T, F.R + DX, F.B, Alpha);
	const FWmBox L = WaveItem(Q, T);
	Put(Bar, L.L + DX, L.T, L.R + DX, L.B, White);
	Name(Focus, GM->CanPick(ANMFrontEndGameMode::PageWrestler(PageIndex, Focus)) ? 1.f : 0.5f);
}

void UNMFrontEndWidget::DrawSelectWm2k(const ANMFrontEndGameMode* GM)
{
	DrawWm2kHeaders(GM, true);
	const int32 Slide = GM->GetSlide();
	DrawWm2kPage(GM, GM->GetPage(), SlideUnit * float(Slide), true, 1.f - FMath::Abs(Slide) / 96.f * 0.99f);

	// The info box, shaded in the picking controller's colour; the short name, height and weight. It comes and goes with the
	// wrestler, as VPW2's costume panel
	const int32 Id = GM->FocusedId();
	const int32 PanelA = GM->GetPanelAlpha();
	if (Id != 0 && PanelA > 0)
	{
		const FLinearColor C(1.f, 1.f, 1.f, PanelA / 255.f);
		const int32 Cur = FMath::Min(GM->GetCurSlot(), GM->NumSlots() - 1);
		const int32 Pad = FMath::Clamp(GM->GetSlotController(Cur) - 1, 0, 3);
		Put(Tex(FString::Printf(TEXT("wm_info_box_%d"), Pad)), 242.f, 169.f, 434.f, 205.f, C);
		if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_short_%d_%d"), Id, GM->GetCostume())))
		{
			const float X0 = FMath::FloorToFloat(338.f - float(T->GetSizeX() / 2));
			Put(T, X0, 173.f, X0 + T->GetSizeX(), 173.f + T->GetSizeY(), C);
		}
		if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_wmw_height_%d"), Id)))
		{
			Put(T, 330.f - T->GetSizeX(), 187.f, 330.f, 187.f + T->GetSizeY(), C);
		}
		if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_wmw_weight_%d"), Id)))
		{
			Put(T, 346.f, 187.f, 346.f + T->GetSizeX(), 187.f + T->GetSizeY(), C);
		}
	}
	if (UTexture2D* T = Tex(TEXT("txt_wmw_random")))
	{
		Put(T, 359.f, 208.f, 359.f + T->GetSizeX(), 208.f + T->GetSizeY());
	}
}

void UNMFrontEndWidget::DrawArenaWm2k(const ANMFrontEndGameMode* GM)
{
	DrawWm2kHeaders(GM, false);
	const int32 Focus = FMath::Clamp(GM->GetArenaRow(), 0, NMArena::WM2000Rows - 1);
	const int32 T = GM->GetArenaRowAge();
	const auto Logo = [&](int32 Row, const FWmBox& Q, const FLinearColor& C, float Tilt)
	{
		const float Mid = Q.L + (Q.R - Q.L) * LogoHalfW / (BoxAt(WmData().ArenaLogos, Row).R - BoxAt(WmData().ArenaLogos, Row).L);
		UTexture2D* LT = Tex(FString::Printf(TEXT("txt_wma_%d_l"), Row));
		UTexture2D* RT = Tex(FString::Printf(TEXT("txt_wma_%d_r"), Row));
		if (FMath::IsNearlyZero(Tilt))
		{
			Put(LT, Q.L, Q.T, Mid, Q.B, C);
			Put(RT, Mid, Q.T, Q.R, Q.B, C);
			return;
		}
		const float CX = (Q.L + Q.R) * 0.5f, CY = (Q.T + Q.B) * 0.5f, Rad = FMath::DegreesToRadians(Tilt);
		const auto Half2 = [&](UTexture2D* H, float X0, float X1)
		{
			const float HX = (X0 + X1) * 0.5f - CX;
			const float NX = CX + HX * FMath::Cos(Rad), NY = CY + HX * FMath::Sin(Rad);
			const float HW = (X1 - X0) * 0.5f, HH = (Q.B - Q.T) * 0.5f;
			PutSpun(H, NX - HW, NY - HH, NX + HW, NY + HH, Tilt, C);
		};
		Half2(LT, Q.L, Mid);
		Half2(RT, Mid, Q.R);
	};
	const int32 K = GM->GetWmFly();
	for (int32 I = 0; I < NMArena::WM2000Rows; ++I)
	{
		if (I != Focus)
		{
			Logo(I, BoxAt(WmData().ArenaLogos, I), Half(K > 0 ? PickOutAlpha(K) : 1.f), 0.f);
		}
	}
	const FWmBox F = WaveFrame(ArenaFrame(BoxAt(WmData().ArenaLogos, Focus)), T);
	PutWm2kFrame(F.L, F.T, F.R, F.B);
	if (K <= 0)
	{
		Logo(Focus, WaveItem(BoxAt(WmData().ArenaLogos, Focus), T), FLinearColor::White, T >= 0 && T < 5 ? ArriveTilt(T) : 0.f);
		return;
	}
	const int32 Kc = FMath::Clamp(K, 1, WmFlyLast) - 1;
	const auto Frame = [](const TArray<FNMWm2kFlightFrame>& L, int32 I, int32 N)
	{
		TArray<FVector2D> P = L.IsValidIndex(I) ? L[I].Corners : TArray<FVector2D>();
		P.SetNumZeroed(FMath::Max(P.Num(), N));
		return P;
	};
	const TArray<FVector2D> Q = Frame(WmData().LogoFlight, Kc, 8);
	const FWmBox Heat = BoxAt(WmData().ArenaLogos, WmData().FlightMeasuredOn);
	const FVector2D C0((Heat.L + Heat.R) * 0.5f, (Heat.T + Heat.B) * 0.5f), E((203.8f + 277.2f) * 0.5f, (20.2f + 35.1f) * 0.5f);
	const auto OffAt = [&](const FVector2D& CK)
	{
		const float Prog = FMath::Clamp(float(FVector2D::DotProduct(CK - C0, E - C0) / FMath::Max(1.0, (E - C0).SizeSquared())), 0.f, 1.f);
		return FVector2D(BoxAt(WmData().ArenaLogos, Focus).L - Heat.L, BoxAt(WmData().ArenaLogos, Focus).T - Heat.T) * (1.f - Prog);
	};
	const TArray<FVector2D> BQ = Frame(WmData().BoxFlight, Kc, 4);
	const FVector2D BOff = OffAt((BQ[0] + BQ[1] + BQ[2] + BQ[3]) * 0.25);
	const FVector2D B[4] = { BQ[0] + BOff, BQ[1] + BOff, BQ[2] + BOff, BQ[3] + BOff };
	PutQuad(Tex(TEXT("wm_box_arena")), B);
	const FVector2D Off = OffAt((Q[0] + Q[2] + Q[5] + Q[6]) * 0.25);
	const FVector2D L[4] = { Q[0] + Off, Q[1] + Off, Q[2] + Off, Q[3] + Off };
	const FVector2D R[4] = { Q[4] + Off, Q[5] + Off, Q[6] + Off, Q[7] + Off };
	PutQuad(Tex(FString::Printf(TEXT("txt_wma_%d_l"), Focus)), L);
	PutQuad(Tex(FString::Printf(TEXT("txt_wma_%d_r"), Focus)), R);
}

void UNMFrontEndWidget::DrawMatchupWm2k(const ANMFrontEndGameMode* GM)
{
	// WM2000's card for a match of two: the arena's pre-match picture behind, the 3D wrestlers at WM2000's places through its menu
	// camera, then the arena's pieces, the match's name, the names round the VS emblem and the players' labels over the wrestlers
	const int32 Row = FMath::Clamp(GM->Wm2kArenaRow(), 0, NMArena::WM2000Rows - 1);
	static const FNMWm2kCard NoCard;
	const FNMWm2kCard& Card = WmData().Cards.IsValidIndex(Row) ? WmData().Cards[Row] : NoCard;
	for (const FNMWm2kCardPiece& P : Card.Pieces)
	{
		if (P.Art.IsNull())
		{
			PutFlat(0.f, 160.f, 480.f, 240.f, FLinearColor(0.f, 0.f, 0.f, 127.f / 255.f));
			continue;
		}
		Put(Tex(P.Art.ToSoftObjectPath().GetAssetName()), P.Place.X - P.Size.X * 0.5f, CardBase + P.Place.Y, P.Place.X + P.Size.X * 0.5f, CardBase + P.Place.Y + P.Size.Y);
	}
	const float VsX = Card.NamesX;
	if (UTexture2D* T = Tex(FString(TEXT("txt_wmw_vs_")) + KindArt(GM)))
	{
		const float HW = T->GetSizeX() * 0.5f;
		Put(T, VsX - HW, 160.f, VsX + HW, 180.f);
	}
	const int32 Age = GM->GetScreenAge();
	const bool bGo = GM->IsFadingToMatch();
	const int32 Go = GM->GetFadeTimer();
	for (int32 K = 0; K < 2; ++K)
	{
		const int32 S = GM->SelectSlotOfMatch(K);
		if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_vsname_%d_%d"), GM->GetSlotId(S), GM->GetSlotCostume(S))))
		{
			const float W = FMath::Min(float(T->GetSizeX()), 200.f);
			const float X0 = K == 0 ? VsX - 24.f - W : VsX + 24.f;
			Put(T, X0, 190.f, X0 + W, 210.f);
		}
	}
	if (Age >= 2)
	{
		const float A = FMath::Min(255.f, 1.5f * float((Age + 1) * (Age + 2))) / 255.f;
		const float B = bGo ? Wv(Go + 3) : 0.f;
		const float HW = 23.f - 2.33f * B, HH = 15.5f - 1.4f * B;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			Put(Tex(TEXT("wm_vs_emblem")), VsX - HW, 200.5f - HH, VsX + HW, 200.5f + HH, FLinearColor(1.f, 1.f, 1.f, A));
		}
	}
	// the players' labels (a CPU has none), each at its own place whatever the arena: they come in from below over 14 updates,
	// growing and fading in, wave as the cursor's frame does, and go over 12 updates as the match starts
	const TArray<FNMMenuBox>& LabelIn = WmData().LabelArrival;
	const FWmBox LabelRest = Box(WmData().LabelRest);
	const float LabelSecondDX = WmData().SecondLabelShift;
	for (int32 K = 0; K < 2; ++K)
	{
		const int32 Pad = GM->GetSlotController(GM->SelectSlotOfMatch(K));
		if (Pad < 1 || Pad > 4 || Age < 2)
		{
			continue;
		}
		const int32 In = Age - 2;
		float A = FMath::Min(255.f, 1.5f * float((In + 3) * (In + 4))) / 255.f;
		if (bGo)
		{
			A = FMath::Max(0.f, 255.f - 1.5f * float((Go + 1) * (Go + 2))) / 255.f;
		}
		if (A <= 0.f)
		{
			continue;
		}
		FWmBox B = In < LabelIn.Num() ? Box(LabelIn[In]) : LabelRest;
		if (K == 1)
		{
			const FWmBox M = { LabelRest.R + LabelRest.L - B.R, B.T, LabelRest.R + LabelRest.L - B.L, B.B };
			B = { M.L + LabelSecondDX, M.T, M.R + LabelSecondDX, M.B };
		}
		const FWmBox Q = WaveFrame(B, Age);
		PutUV(Tex(TEXT("wm_vs_labels")), Q.L, Q.T, Q.R, Q.B, 0.f, 24.f * Pad / 120.f, 1.f, 24.f * (Pad + 1) / 120.f, FLinearColor(1.f, 1.f, 1.f, A));
	}
}
