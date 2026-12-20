#include "UI/NMMatchWidget.h"
#include "UI/NMHudLayout.h"
#include "Match/Types/RoyalRumble/NMRumble.h"

#include "Match/NMMatchGameMode.h"
#include "Wrestler/NMWrestler.h"
#include "Match/NMReferee.h"
#include "Arena/NMArena.h"
#include "UI/NMPauseMenu.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Core/NMAssetIndex.h"
#include "UI/NMRevengeFont.h"

static_assert(NMHudSlot::Num == 16, "UNMMatchWidget::Official holds NMHudSlot::Num images");

namespace
{

	FColor BarColour(int32 V)
	{
		if (V < 40)
		{
			return FColor(0, uint8(255.f * FMath::Sqrt(V * 0.025f)), uint8(255.f * FMath::Sqrt((40 - V) * 0.025f)));
		}
		return FColor(uint8(FMath::Min(255.f, 255.f * FMath::Sqrt((V - 40) * 0.0167f))), uint8(FMath::Min(255.f, 255.f * FMath::Sqrt((100 - V) * 0.0167f))), 0);
	}
}

UTexture2D* UNMMatchWidget::HudTexture(const FString& Name)
{
	return NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::HUD, Name);
}

UImage* UNMMatchWidget::AddImage(UTexture2D* Tex)
{
	UImage* Img = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	if (Tex)
	{
		Img->SetBrushFromTexture(Tex, false);
		Textures.Add(Tex);
	}
	UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(Img);
	CanvasSlot->SetAutoSize(false);
	Img->SetVisibility(ESlateVisibility::HitTestInvisible);
	Images.Add(Img);
	return Img;
}

bool UNMMatchWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return true;
	}
	Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("NMHUD"));
	WidgetTree->RootWidget = Root;
	for (FSide& S : Sides)
	{
		S.Frame = AddImage(nullptr);
		S.Bar = AddImage(nullptr);
		S.Name = AddImage(nullptr);
		S.Special = AddImage(HudTexture(TEXT("text_special")));
		S.Danger = AddImage(HudTexture(TEXT("text_danger")));
		S.LosingIt = AddImage(HudTexture(TEXT("text_losing_it")));
		S.Tap = AddImage(HudTexture(TEXT("prompt_tap_a")));
		S.GetIn = AddImage(HudTexture(TEXT("prompt_get_in")));
		S.GetIn->SetVisibility(ESlateVisibility::Hidden);
	}
	for (int32 N = 1; N <= 10; ++N)
	{
		ComboTex[N] = HudTexture(FString::Printf(TEXT("combo_meter_%02d"), N));
		Textures.Add(ComboTex[N]);
		RvComboTex[0][N] = HudTexture(FString::Printf(TEXT("rv_combo_meter_%02d"), N));
		RvComboTex[1][N] = HudTexture(FString::Printf(TEXT("rv_combo_meter_right_%02d"), N));
		Textures.Add(RvComboTex[0][N]);
		Textures.Add(RvComboTex[1][N]);
	}
	for (FSide& S : Sides)
	{
		S.Combo = AddImage(nullptr);
		S.Combo->SetVisibility(ESlateVisibility::Hidden);
	}
	for (int32 I = 0; I < 10; ++I)
	{
		Digits[I] = HudTexture(FString::Printf(TEXT("timer_%d"), I));
		Textures.Add(Digits[I]);
	}
	Digits[10] = HudTexture(TEXT("timer_colon"));
	Textures.Add(Digits[10]);
	for (int32 I = 0; I < 5; ++I)
	{
		Timer[I] = AddImage(I == 2 ? Digits[10] : Digits[0]);
	}
	for (UImage*& Img : RumbleCount)
	{
		Img = AddImage(Digits[0]);
		Img->SetVisibility(ESlateVisibility::Hidden);
	}
	for (int32 T = 0; T < 4; ++T)
	{
		for (UImage*& Img : TeamCount[T])
		{
			Img = AddImage(Digits[0]);
			Img->SetVisibility(ESlateVisibility::Hidden);
		}
	}
	CountPlate = AddImage(HudTexture(TEXT("rumble_count_plate")));
	CountPlate->SetVisibility(ESlateVisibility::Hidden);
	for (int32 N = 0; N <= 10; ++N)
	{
		CountTex[N] = HudTexture(FString::Printf(TEXT("rumble_count_%02d"), N));
		Textures.Add(CountTex[N]);
	}
	CountNumber = AddImage(CountTex[0]);
	CountNumber->SetVisibility(ESlateVisibility::Hidden);
	NameStrip = AddImage(nullptr);
	NameStrip->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.5f));
	NameStrip->SetVisibility(ESlateVisibility::Hidden);
	NameText = AddImage(nullptr);
	NameText->SetVisibility(ESlateVisibility::Hidden);
	for (int32 I = 0; I < NMHudSlot::Num; ++I)
	{
		Official[I] = AddImage(nullptr);
		Official[I]->SetVisibility(ESlateVisibility::Hidden);
	}
	// Revenge's result text over the official's sprites, under REPLAY and the fades: a box that clips to its bounds
	RvResultBox = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("NMRevengeResult"));
	RvResultBox->SetClipping(EWidgetClipping::ClipToBounds);
	RvResultBox->SetVisibility(ESlateVisibility::Hidden);
	if (UCanvasPanelSlot* BoxSlot = Root->AddChildToCanvas(RvResultBox))
	{
		BoxSlot->SetAutoSize(false);
	}
	ReplayPrompt = AddImage(HudTexture(TEXT("prompt_replay")));
	ReplayPrompt->SetVisibility(ESlateVisibility::Hidden);
	Fade = AddImage(nullptr);
	Fade->SetVisibility(ESlateVisibility::Hidden);
	// load the whole HUD folder now so a pin count or banner never does a synchronous LoadObject mid-match
	{
		for (const TPair<FName, FSoftObjectPath>& A : NMAssetIndex::All(NMAssetIndex::EKind::HUD))
		{
			if (!OfficialTextures.Contains(A.Key))
			{
				if (UTexture2D* T = Cast<UTexture2D>(A.Value.TryLoad()))
				{
					OfficialTextures.Add(A.Key, T);
				}
			}
		}
	}
	return true;
}

void UNMMatchWidget::ApplyMatchHud()
{
	// WrestleMania 2000's two SPECIAL! pictures are identical, so one image shows either
	const UNMArenaData* Arena = ANMWorldSettings::ArenaOf(this);
	WmHud = Arena && Arena->MatchHud == ENMMatchHud::WM2000 ? 1 : 0;
	if (WmHud != 1)
	{
		return;
	}
	auto Swap = [this](UImage* Img, const TCHAR* Name)
	{
		if (UTexture2D* T = HudTexture(Name))
		{
			Img->SetBrushFromTexture(T, false);
			Textures.Add(T);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("NMHUD no WM2000/HUD/%s (the recomp's tools/wm2kexport/wm2k_match_hud_export.py, PRJAKI_ONLY=hud)"), Name);
		}
	};
	for (int32 I = 0; I < NM::MaxBodies; ++I)
	{
		FSide& S = Sides[I];
		Swap(S.Special, TEXT("wm_text_special"));
		Swap(S.Danger, TEXT("wm_text_danger"));
		Swap(S.Tap, (I >> 1) == 0 ? TEXT("wm_prompt_tap_1") : TEXT("wm_prompt_tap_2"));
		Swap(S.GetIn, TEXT("wm_prompt_get_in"));
		S.bTagSet = false;
	}
	for (int32 I = 0; I < 11; ++I)
	{
		if (UTexture2D* T = HudTexture(I < 10 ? FString::Printf(TEXT("wm_timer_%d"), I) : FString(TEXT("wm_timer_colon"))))
		{
			Digits[I] = T;
			Textures.Add(T);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("NMHUD match HUD: WWF WrestleMania 2000's"));
}

void UNMMatchWidget::BuildRevengeResult(const FString& Text, bool bWm2k)
{
	RvResultShown = Text;
	RvResultBox->ClearChildren();
	RvResultGlyphs.Reset();
	RvResultAt.Reset();
	RvResultSize.Reset();
	const FNMRvTextLayout L = bWm2k ? NMRevengeFont::LayoutWm2k(Text) : NMRevengeFont::Layout(Text, true);
	RvResultBoxSize = L.Size;
	TObjectPtr<UTexture2D>* RvFont = OfficialTextures.Find(bWm2k ? TEXT("wm_font_big") : TEXT("rv_font_big"));
	TObjectPtr<UTexture2D>* JpFont = OfficialTextures.Find(TEXT("vpw2_font_glyphs"));
	UE_CLOG(!RvFont || !*RvFont, LogTemp, Error, TEXT("NMHUD no %s (the recomp's %s --font, PRJAKI_ONLY=hud)"), bWm2k ? TEXT("WM2000/HUD/wm_font_big")
		: TEXT("Revenge/HUD/rv_font_big"), bWm2k ? TEXT("tools/wm2kexport/wm2k_match_hud_export.py") : TEXT("tools/wcwexport/wcw_match_hud_export.py"));
	static const FVector2D Ring[5] = { FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1), FVector2D(0, 0) };
	for (int32 Pass = 0; Pass < 5; ++Pass)
	{
		for (const FNMRvPlacedGlyph& G : L.Glyphs)
		{
			UTexture2D* T = G.bVpw2 ? (JpFont ? JpFont->Get() : nullptr) : (RvFont ? RvFont->Get() : nullptr);
			if (!T)
			{
				continue;
			}
			UImage* Img = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			FSlateBrush Brush;
			Brush.SetResourceObject(T);
			const float TW = FMath::Max(1.f, float(T->GetSizeX())), TH = FMath::Max(1.f, float(T->GetSizeY()));
			Brush.SetUVRegion(FBox2f(FVector2f(G.Cell.Min.X / TW, G.Cell.Min.Y / TH), FVector2f(G.Cell.Max.X / TW, G.Cell.Max.Y / TH)));
			Img->SetBrush(Brush);
			Img->SetColorAndOpacity(Pass < 4 ? FLinearColor::Black : FLinearColor::White);
			Img->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (UCanvasPanelSlot* GlyphSlot = RvResultBox->AddChildToCanvas(Img))
			{
				GlyphSlot->SetAutoSize(false);
			}
			RvResultGlyphs.Add(Img);
			RvResultAt.Add(G.Pos + Ring[Pass]);
			RvResultSize.Add(FVector2D(G.Cell.Max.X - G.Cell.Min.X, G.Cell.Max.Y - G.Cell.Min.Y));
		}
	}
	UE_LOG(LogTemp, Log, TEXT("NMHUD Revenge result text \"%s\": %d glyphs, box %.0f x %.0f"), *Text.Replace(TEXT("\n"), TEXT("|")), L.Glyphs.Num(),
		L.Size.X, L.Size.Y);
}

void UNMMatchWidget::Place(UImage* Image, float X, float Y, float W, float H, float Anchor) const
{
	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Image->Slot))
	{
		// 16:9: each group moves with its screen edge (Anchor 0 left, 1 right, 0.5 centre); sizes keep the 4:3 pixel scale, so nothing stretches
		CanvasSlot->SetPosition(FVector2D(Spare * Anchor + X * ScaleX, Y * ScaleY));
		CanvasSlot->SetSize(FVector2D(W * ScaleX, H * ScaleY));
	}
}

void UNMMatchWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const ANMMatchGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
	if (!GM || !Root)
	{
		return;
	}
	const FVector2D Size = MyGeometry.GetLocalSize();
	const float Width43 = Size.Y * 4.f / 3.f;
	Spare = Size.X - Width43;
	ScaleX = Width43 / 480.f;
	ScaleY = Size.Y / 240.f;

	const bool bFrozen = GM->IsPausedByMenu();   // paused: the HUD holds its last frame
	if (!bFrozen)
	{
		PulseClock += InDeltaTime;
		bAttitude = UNMPauseMenu::IsAttitudeOn();
	}
	const bool bStep = PulseClock >= 1.0 / 30.0;
	if (bStep)
	{
		PulseClock = FMath::Fmod(PulseClock, 1.0 / 30.0);
	}

	const ANMReferee* Ref = GM->GetReferee();
	if (WmHud < 0)
	{
		ApplyMatchHud();
	}
	const bool bWmHud = WmHud == 1;
	const bool bBoxes = (!Ref || Ref->AreSpiritBoxesShown()) && !(Ref && Ref->IsReplayPlaying()) && bAttitude;
	const UNMRumble* Rumble = GM->GetRumble();
	if (!Layout)
	{
		Layout = UNMHudLayout::ForMatch(GM);
	}
	const bool bTagHud = GM->IsTagMatch();
	const bool bThreeHud = GM->IsThreeWayMatch();
	const bool bHandicapHud = GM->IsHandicapMatch();
	const int32 NumSlots = Rumble ? GM->GetRumbleSlots() : (bTagHud || bThreeHud) ? 4 : 3;
	const float HudWidth = 480.f + (ScaleX > 0.f ? Spare / ScaleX : 0.f);
	for (int32 I = 0; I < NM::MaxBodies; ++I)
	{
		FSide& S = Sides[I];
		const ANMWrestler* W = I < NumSlots ? GM->GetWrestler(I) : nullptr;
		if (W && W->GetSideRole() != 0)
		{
			W = nullptr;   // a single's second or run-in: no box, no name
		}
		const FNMHudBox Cn = Layout->GetBox(I, NumSlots, HudWidth);
		if (W != S.Shown)
		{
			S.Shown = W;
			S.bTagSet = false;
		}
		if (!W)
		{
			for (UImage* Img : { S.Frame, S.Bar, S.Name, S.Special, S.Danger, S.LosingIt, S.Tap, S.Combo, S.GetIn })
			{
				if (Img)
				{
					Img->SetVisibility(ESlateVisibility::Hidden);
				}
			}
			continue;
		}
		for (UImage* Img : { S.Frame, S.Bar, S.Name })
		{
			Img->SetVisibility(bBoxes && !(bWmHud && Img == S.Name) ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		}
		if (!bBoxes)
		{
			S.Special->SetVisibility(ESlateVisibility::Hidden);
			S.Danger->SetVisibility(ESlateVisibility::Hidden);
			S.LosingIt->SetVisibility(ESlateVisibility::Hidden);
			S.Tap->SetVisibility(ESlateVisibility::Hidden);
			S.Combo->SetVisibility(ESlateVisibility::Hidden);
			S.GetIn->SetVisibility(ESlateVisibility::Hidden);
			continue;
		}
		{
			const int32 Hits = W->GetComboHitsLeft();
			const bool bRv = W->IsRevengeCombo();
			UTexture2D* const Tex = Hits >= 1 && Hits <= 10 ? (bRv ? RvComboTex[Cn.bRight ? 1 : 0][Hits] : ComboTex[Hits]) : nullptr;
			const bool bCombo = Tex != nullptr;
			const int32 Shown = Hits + (bRv ? (Cn.bRight ? 200 : 100) : 0);
			if (bCombo && S.ComboShown != Shown)
			{
				S.Combo->SetBrushFromTexture(Tex, false);
			}
			S.ComboShown = bCombo ? Shown : -1;
			S.Combo->SetVisibility(bCombo ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
			if (bCombo)
			{
				const bool bTopBox = Cn.Name.Y > Cn.Frame.Y;
				Place(S.Combo, Cn.Frame.X + (Cn.bRight ? 0.f : 1.f), bTopBox ? Cn.Frame.Y + 28.f : Cn.Frame.Y - 18.f, 128.f, 16.f, Cn.Anchor);
			}
		}
		const FNMHudBox& C = Cn;
		if (S.NameLoaded != W->GetHudName())
		{
			S.NameLoaded = W->GetHudName();
			if (UTexture2D* T = HudTexture(TEXT("name_") + S.NameLoaded))
			{
				S.Name->SetBrushFromTexture(T, false);
				Textures.Add(T);
			}
		}
		if (!S.bTagSet)
		{
			S.bTagSet = true;
			const int32 Pad = GM->GetSlotController(I);
			FString Tag = FString::Printf(TEXT("%s%s"), Pad == 0 ? TEXT("C") : Pad == 2 ? TEXT("2") : TEXT("1"), I == 0 ? TEXT("L") : TEXT("R"));
			FString Pal = I == 2 ? TEXT("grey") : I == 0 ? TEXT("blue") : TEXT("red");
			bool bOwnFlash = I != 2;
			if (Rumble)
			{
				// the pad is the menus': a Z + C toggle does not change it
				static const TCHAR* const PadPal[5] = { TEXT("grey"), TEXT("blue"), TEXT("red"), TEXT("green"), TEXT("gold") };
				const int32 P = FMath::Clamp(Pad, 0, 4);
				Tag = FString::Printf(TEXT("%s%s"), P == 0 ? TEXT("C") : *FString::FromInt(P), C.bRight ? TEXT("R") : TEXT("L"));
				Pal = PadPal[P];
				bOwnFlash = true;
			}
			S.bForceDark = false;
			if (bTagHud)
			{
				const int32 P = FMath::Clamp(Pad, 0, 4);
				Tag = FString::Printf(TEXT("%s%s"), P == 0 ? TEXT("C") : *FString::FromInt(P), I < 2 ? TEXT("L") : TEXT("R"));
				Pal = I < 2 ? TEXT("blue") : TEXT("red");
				if (Ref && Ref->IsIronMan() && P == 1)
				{
					Pal = TEXT("grey");
					S.bForceDark = true;
				}
				bOwnFlash = true;
			}
			if (bThreeHud && I < 3)
			{
				static const TCHAR* const PadPal[5] = { TEXT("grey"), TEXT("blue"), TEXT("red"), TEXT("green"), TEXT("gold") };
				const int32 P = FMath::Clamp(Pad, 0, 4);
				const bool bIron = Ref && Ref->IsIronMan();
				Tag = FString::Printf(TEXT("%s%s"), P == 0 ? TEXT("C") : *FString::FromInt(P), I < 2 ? TEXT("L") : TEXT("R"));
				if (bHandicapHud)
				{
					Pal = I < 2 ? TEXT("blue") : TEXT("red");
					if (bIron && P == 1)
					{
						Pal = TEXT("grey");
						S.bForceDark = true;
					}
				}
				else
				{
					Pal = PadPal[bIron && P > 0 ? P - 1 : P];
				}
				bOwnFlash = true;
			}
			else if (bThreeHud && I == 3)
			{
				Tag = FString::Printf(TEXT("%sR"), Pad == 0 ? TEXT("C") : Pad == 2 ? TEXT("2") : TEXT("1"));
				Pal = TEXT("grey");
				bOwnFlash = false;
			}
			const TCHAR* const Pre = bWmHud ? TEXT("wm_") : TEXT("");
			S.FrameTex = HudTexture(FString::Printf(TEXT("%sframe_%s_%s"), Pre, *Tag, *Pal));
			S.FrameDarkTex = (Rumble || bTagHud || (bThreeHud && I < 3)) ? HudTexture(FString::Printf(TEXT("%sframe_%s_%s_dark"), Pre, *Tag, *Pal)) : nullptr;
			Textures.Add(S.FrameDarkTex);
			S.FrameFlashTex = !bOwnFlash ? S.FrameTex : HudTexture(FString::Printf(TEXT("%sframe_%s_%s_flash"), Pre, *Tag, *Pal));
			if (!S.FrameFlashTex)
			{
				S.FrameFlashTex = S.FrameTex;
			}
			Textures.Add(S.FrameTex);
			Textures.Add(S.FrameFlashTex);
		}
		const int32 V = W->GetDisplayedSpirit();
		const bool bFlashing = W->GetSpiritFlashLeft() > 0;
		const int32 Period = V < 100 ? FMath::TruncToInt((100 - V) * 0.5f + 3.f) : 5;
		if (bStep && !bFlashing)
		{
			S.Phase = S.Phase + 1 > Period ? 0 : S.Phase + 1;
		}
		const float Rise = 0.15f * Period;
		const int32 S0 = S.Phase <= Rise ? FMath::TruncToInt(10.f * S.Phase / FMath::Max(0.01f, Period * 0.15f))
			: FMath::TruncToInt(10.f * (Period - S.Phase) / FMath::Max(0.01f, Period * 0.85f));
		const bool bLosingIt = W->IsLosingIt() && !bWmHud;
		const int32 Pulse = bLosingIt ? 0 : W->IsSpecial() ? 10 : (W->IsDanger() ? 0 : S0);

		const float BarW = (V + Pulse) * 0.5f + 5.f;
		FColor Col = BarColour(V);
		if (bFlashing)
		{
			const float F = W->GetSpiritFlashLeft() * 0.1667f;
			const FColor Target = W->GetSpiritFlashDir() > 0 ? FColor(255, 223, 191) : FColor(64, 64, 127);
			Col = FColor(uint8(Col.R * (1.f - F) + Target.R * F), uint8(Col.G * (1.f - F) + Target.G * F), uint8(Col.B * (1.f - F) + Target.B * F));
		}
		S.Bar->SetColorAndOpacity(FLinearColor::FromSRGBColor(Col));
		Place(S.Bar, C.bRight ? C.Bar.X - BarW : C.Bar.X, C.Bar.Y, BarW, 4.f, C.Anchor);

		const bool bDark = ((Rumble && W->IsLost()) || ((bTagHud || (bThreeHud && I < 3)) && (!W->IsLegal() || W->IsLost() || S.bForceDark))) && S.FrameDarkTex;
		const bool bFlashNow = (W->IsSpiritFull() || V == 100) && S.Phase < 2;
		UTexture2D* FrameTex = bDark ? (bFlashNow ? S.FrameTex : S.FrameDarkTex) : bFlashNow ? S.FrameFlashTex : S.FrameTex;
		if (FrameTex)
		{
			S.Frame->SetBrushFromTexture(FrameTex, false);
		}
		Place(S.Frame, C.Frame.X, C.Frame.Y, 128.f, 16.f, C.Anchor);
		Place(S.Name, C.Name.X, C.Name.Y, 128.f * 0.95f, 16.f * 0.6f, C.Anchor);

		static constexpr int32 BlinkWrap[5] = { 1, 3, 3, 9, 11 };
		const bool bSpecial = W->IsSpecial() && !bLosingIt;
		bool bShowSpecial = bSpecial;
		if (bSpecial && W->GetSpiritTimer() < 150)
		{
			bShowSpecial = S.SpecialBlink != 0;
			if (bStep && ++S.SpecialBlink > BlinkWrap[FMath::Clamp(W->GetSpiritTimer() / 30, 0, 4)])
			{
				S.SpecialBlink = 0;
			}
		}
		S.Special->SetVisibility(bShowSpecial ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		if (UTexture2D* T = Cast<UTexture2D>(S.Special->GetBrush().GetResourceObject()))
		{
			const float SX = 1.4f + 0.04f * S0, SY = 0.8f + 0.02f * S0;
			const float TW = T->GetSizeX() * SX, TH = T->GetSizeY() * SY;
			Place(S.Special, C.Text.X - TW * 0.5f, C.Text.Y + 2.f - TH * 0.5f, TW, TH, C.Anchor);
		}
		S.LosingIt->SetVisibility(bLosingIt ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		{
			const bool bTap = (W->IsMashingForPrize() || W->IsMashingAtCageTop()) && GM->GetMatchFrame() % 6 >= 4 && !(Ref && Ref->IsHudLocked());
			S.Tap->SetVisibility(bTap ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
			if (bTap)
			{
				if (bThreeHud)
				{
					Place(S.Tap, C.bRight ? C.Frame.X - 59.f : C.Frame.X + 94.f, C.Frame.Y, 64.f, 16.f, C.Anchor);
				}
				else
				{
					Place(S.Tap, I == 0 ? 142.f : 276.f, 203.f, 64.f, 16.f, C.Anchor);
				}
			}
			const bool bGetIn = bTagHud && !GM->MatchRules.IsLadder() && W->TagMayComeIn() && !(GM->GetMatchFrame() & 8) && !(Ref && Ref->IsHudLocked());
			S.GetIn->SetVisibility(bGetIn ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
			if (bGetIn)
			{
				Place(S.GetIn, C.bRight ? C.Frame.X - 59.f : C.Frame.X + 94.f, C.Frame.Y, 64.f, 16.f, C.Anchor);
			}
		}
		if (UTexture2D* T = Cast<UTexture2D>(S.LosingIt->GetBrush().GetResourceObject()))
		{
			const float TW = T->GetSizeX() * 1.1f, TH = T->GetSizeY() * 0.7f;
			Place(S.LosingIt, C.Text.X - TW * 0.47f, C.Text.Y - 5.f, TW, TH, C.Anchor);
		}
		S.Danger->SetVisibility(W->IsDanger() && !bLosingIt && !bSpecial ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		if (UTexture2D* T = Cast<UTexture2D>(S.Danger->GetBrush().GetResourceObject()))
		{
			const float SX = 1.1f + 0.02f * S0, SY = 0.7f + 0.02f * S0;
			const float TW = T->GetSizeX() * SX, TH = T->GetSizeY() * SY;
			Place(S.Danger, C.Text.X - TW * 0.47f, C.Text.Y - 5.f, TW, TH, C.Anchor);
		}
	}

	const int32 Seconds = Ref ? Ref->GetElapsedSeconds() : GM->GetMatchFrame() / 30;
	int32 Min = FMath::Min(Seconds / 60, 60), Sec = Min >= 60 ? 0 : Seconds % 60;
	if (Ref && Ref->IsIronMan())
	{
		Ref->GetShownClock(Min, Sec);
	}
	const bool bClock = !Ref || Ref->IsClockShown();
	const int32 Glyph[5] = { Min / 10, Min % 10, 10, Sec / 10, Sec % 10 };
	for (int32 I = 0; I < 5; ++I)
	{
		if (Digits[Glyph[I]])
		{
			Timer[I]->SetBrushFromTexture(Digits[Glyph[I]], false);
		}
		Place(Timer[I], Layout->GetClockX().IsValidIndex(I) ? Layout->GetClockX()[I] : 204.f + 14.f * I, Layout->GetClockY(), 16.f, 16.f, 0.5f);
		Timer[I]->SetVisibility(bClock ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		if (I == 4)
		{
			const bool bTeams = Rumble && Rumble->IsTeamBattle();
			const bool bCounters = Rumble && bBoxes && !(Ref && Ref->IsReplayPlaying());
			const bool bIron = Ref && Ref->IsIronMan();
			const bool bIronShown = bIron && Ref->AreSpiritBoxesShown() && !Ref->IsReplayPlaying();
			for (int32 T = 0; T < 4; ++T)
			{
				const bool bThis = bIron ? (bIronShown && (bTagHud ? (T == 1 || T == 3) : bHandicapHud ? (T == 1 || T == 2) : bThreeHud ? T < 3 : T < FMath::Min(NumSlots, 2)))
					: (bTeams && bCounters);
				const int32 Members = bIron ? FMath::Clamp(bTagHud ? Ref->GetFalls(T - 1) + Ref->GetFalls(T) : (bHandicapHud && T == 1) ? Ref->GetFalls(0) + Ref->GetFalls(1)
					: Ref->GetFalls(T), 0, 99) : bTeams ? FMath::Clamp(Rumble->TeamLeft(T), 0, 99) : 0;
				const FNMHudBox TB = Layout->GetBox(T, NumSlots, HudWidth);
				const bool bTopBox = TB.Name.Y > TB.Frame.Y;
				const float OnesX = TB.bRight ? TB.Frame.X - 24.f : TB.Frame.X + 115.f, Y = bTopBox ? TB.Frame.Y + 14.f : TB.Frame.Y - 18.f;
				for (int32 K = 0; K < 2; ++K)
				{
					UImage* Img = TeamCount[T][K];
					Img->SetVisibility(bThis ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
					if (bThis)
					{
						Img->SetBrushFromTexture(Digits[K == 0 ? Members / 10 : Members % 10], false);
						Place(Img, K == 0 ? OnesX - 14.f : OnesX, Y, 16.f, 16.f, TB.Anchor);
					}
				}
			}
			const int32 Left = Rumble ? FMath::Min(Rumble->Remaining(), 999) : 0;
			const int32 D3[3] = { (Left / 100) % 10, (Left / 10) % 10, Left % 10 };
			const FVector2D CountAt = Layout->GetCounter(NumSlots, HudWidth);
			for (int32 K = 0; K < 3; ++K)
			{
				RumbleCount[K]->SetVisibility(Rumble && !bTeams && bCounters ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
				if (Rumble && Digits[D3[K]])
				{
					RumbleCount[K]->SetBrushFromTexture(Digits[D3[K]], false);
					Place(RumbleCount[K], CountAt.X + 14.f * K, CountAt.Y, 16.f, 16.f, 0.f);
				}
			}
			const int32 N = Rumble ? Rumble->GetCountdown() : -1;
			const float Off = Rumble ? float(Rumble->GetCountdownOffset()) : 110.f;
			const bool bCount = Rumble && N >= 0 && N <= 10 && Off < 110.f;
			CountPlate->SetVisibility(bCount ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
			CountNumber->SetVisibility(bCount ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
			if (bCount)
			{
				Place(CountPlate, 370.f + Off, 190.f - 64.f, 64.f, 64.f, 1.f);
				if (CountTex[N])
				{
					CountNumber->SetBrushFromTexture(CountTex[N], false);
				}
				Place(CountNumber, 370.f + Off, 186.f - 32.f, 64.f, 32.f, 1.f);
			}
			if (Rumble && !bEntrantNamesFound)
			{
				bEntrantNamesFound = true;
				for (int32 E = 0; E < Rumble->GetCount(); ++E)
				{
					const FNMRumbleEntrant* Ent = Rumble->GetEntrant(E);
					if (Ent && Ent->Actor)
					{
						const FString Tex = FString::Printf(TEXT("txt_rbname_%d_%d"), GM->RosterIdOf(Ent->Actor), Ent->Costume & 3);
						if (UTexture2D* T = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, Tex))
						{
							EntrantNames.Add(Ent->Actor, T);
							Textures.Add(T);
						}
						else
						{
							UE_LOG(LogTemp, Warning, TEXT("NMHUD no name strip art %s"), *Tex);
						}
					}
				}
			}
			const int32 Open = Rumble ? Rumble->GetNameOpen() : 0;
			NameStrip->SetVisibility(Open > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
			if (Open > 0)
			{
				const float D = Open >= 10 ? 239.f : 24.f * float(Open);
				const float Bottom = Rumble->IsNameClosing() ? 206.f : 198.f;
				Place(NameStrip, 239.f - D, 178.f, 1.f + 2.f * D, Bottom - 178.f, 0.5f);
			}
			const ANMWrestler* Named = Rumble ? Rumble->GetNamed() : nullptr;
			bool bName = Open >= 10 && Named != nullptr && !Rumble->IsNameClosing();
			if (bName && NameShownFor != Named)
			{
				NameShownFor = Named;
				UTexture2D* const* Found = EntrantNames.Find(Named);
				NameText->SetBrushFromTexture(Found ? *Found : nullptr, false);
			}
			UTexture2D* NameTex = Cast<UTexture2D>(NameText->GetBrush().GetResourceObject());
			bName = bName && NameTex != nullptr;
			NameText->SetVisibility(bName ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
			if (bName)
			{
				const float W2 = float(NameTex->GetSizeX());
				Place(NameText, FMath::TruncToFloat(240.f - W2 * 0.5f), 180.f, W2, float(NameTex->GetSizeY()), 0.5f);
			}
		}
	}
	if (Ref)
	{
		for (int32 I = 0; I < NMHudSlot::Num; ++I)
		{
			const FNMHudSprite& Sp = Ref->GetHudSprite(I);
			UImage* Img = Official[I];
			if (!Sp.bVisible || (Sp.Texture.IsNone() && !Sp.Direct))
			{
				Img->SetVisibility(ESlateVisibility::Hidden);
				continue;
			}
			TObjectPtr<UTexture2D>* Found = Sp.Direct ? nullptr : OfficialTextures.Find(Sp.Texture);
			UTexture2D* Tex = Sp.Direct ? Sp.Direct.Get() : Found ? Found->Get() : nullptr;
			if (!Sp.Direct && !Found)
			{
				Tex = HudTexture(Sp.Texture.ToString());
				OfficialTextures.Add(Sp.Texture, Tex);
			}
			if (!Tex)
			{
				Img->SetVisibility(ESlateVisibility::Hidden);
				continue;
			}
			if (Img->GetBrush().GetResourceObject() != Tex)
			{
				Img->SetBrushFromTexture(Tex, false);
			}
			const FColor C(uint8(FMath::Clamp(Sp.Color.R, 0.f, 1.f) * 255.f), uint8(FMath::Clamp(Sp.Color.G, 0.f, 1.f) * 255.f),
				uint8(FMath::Clamp(Sp.Color.B, 0.f, 1.f) * 255.f));
			FLinearColor L = FLinearColor::FromSRGBColor(C);
			L.A = Sp.Color.A;
			Img->SetColorAndOpacity(L);
			Place(Img, Sp.TopLeft.X, Sp.TopLeft.Y, Sp.Size.X, Sp.Size.Y, Sp.Anchor);
			Img->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		{
			const bool bRvText = Ref->IsRevengeResultShown();
			if (bRvText && RvResultShown != Ref->GetRevengeResultText())
			{
				BuildRevengeResult(Ref->GetRevengeResultText(), Ref->GetVictoryType() == ENMVictoryType::WM2000);
			}
			RvResultBox->SetVisibility(bRvText ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
			if (bRvText)
			{
				if (UCanvasPanelSlot* BoxSlot = Cast<UCanvasPanelSlot>(RvResultBox->Slot))
				{
					BoxSlot->SetPosition(FVector2D(Spare * 0.5f + (240.f - RvResultBoxSize.X * 0.5f) * ScaleX, Ref->GetRevengeResultTop() * ScaleY));
					BoxSlot->SetSize(FVector2D(RvResultBoxSize.X * ScaleX, RvResultBoxSize.Y * ScaleY));
				}
				for (int32 I = 0; I < RvResultGlyphs.Num(); ++I)
				{
					if (UCanvasPanelSlot* GlyphSlot = Cast<UCanvasPanelSlot>(RvResultGlyphs[I]->Slot))
					{
						GlyphSlot->SetPosition(FVector2D(RvResultAt[I].X * ScaleX, RvResultAt[I].Y * ScaleY));
						GlyphSlot->SetSize(FVector2D(RvResultSize[I].X * ScaleX, RvResultSize[I].Y * ScaleY));
					}
				}
			}
		}
		const ENMVictoryType VicType = Ref->GetVictoryType();
		if (int32(VicType) != ReplayPromptType)
		{
			ReplayPromptType = int32(VicType);
			bReplayPromptVPW2 = VicType == ENMVictoryType::VPW2 || VicType == ENMVictoryType::Revenge || VicType == ENMVictoryType::WM2000;
			TObjectPtr<UTexture2D>* Found = OfficialTextures.Find(VicType == ENMVictoryType::VPW2 ? TEXT("vpw2_prompt_replay")
				: VicType == ENMVictoryType::Revenge ? TEXT("rv_prompt_replay") : VicType == ENMVictoryType::WM2000 ? TEXT("wm_prompt_replay")
				: TEXT("prompt_replay"));
			if (Found && *Found)
			{
				ReplayPrompt->SetBrushFromTexture(*Found, false);
			}
		}
		ReplayPrompt->SetVisibility(Ref->IsReplayPromptShown() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		Place(ReplayPrompt, 64.f, 24.f, (bReplayPromptVPW2 ? 64.f : 128.f) * 2.f, 32.f, 0.f);
		const float F = Ref->GetWhiteFade();
		Fade->SetVisibility(F > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		if (F > 0.f)
		{
			Fade->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, F));
			if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Fade->Slot))
			{
				CanvasSlot->SetPosition(FVector2D::ZeroVector);
				CanvasSlot->SetSize(Size);
			}
		}
	}
	if (GM->GetAreaFade() > 0.f)
	{
		Fade->SetVisibility(ESlateVisibility::HitTestInvisible);
		Fade->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, GM->GetAreaFade()));
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Fade->Slot))
		{
			CanvasSlot->SetPosition(FVector2D::ZeroVector);
			CanvasSlot->SetSize(Size);
		}
	}
	if (GM->GetStartFade() > 0.f)
	{
		Fade->SetVisibility(ESlateVisibility::HitTestInvisible);
		Fade->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, GM->GetStartFade()));
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Fade->Slot))
		{
			CanvasSlot->SetPosition(FVector2D::ZeroVector);
			CanvasSlot->SetSize(Size);
		}
	}
	if (GM->IsMatchHudBannersOnly())
	{
		for (UImage* Img : Images)
		{
			bool bBanner = false;
			for (int32 I = NMHudSlot::Banner0; I < NMHudSlot::Num; ++I)
			{
				bBanner |= Img == Official[I];
			}
			if (!bBanner)
			{
				Img->SetVisibility(ESlateVisibility::Hidden);
			}
		}
	}
	// the match-start hold: black, as the N64's load before the bell, so the frozen first frame is never shown
	if (GM->IsHoldingForPreload())
	{
		Fade->SetVisibility(ESlateVisibility::HitTestInvisible);
		Fade->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 1.f));
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Fade->Slot))
		{
			CanvasSlot->SetPosition(FVector2D::ZeroVector);
			CanvasSlot->SetSize(Size);
		}
	}
}
