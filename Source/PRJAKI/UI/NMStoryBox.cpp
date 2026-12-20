
#include "UI/NMStoryBox.h"

#include "Engine/Texture2D.h"
#include "Misc/PackageName.h"
#include "Rendering/DrawElements.h"
#include "Scenes/NMStoryScenePlayer.h"
#include "Story/NMStoryData.h"
#include "Core/NMPaths.h"
#include "UI/NMStoryBoxFontsData.h"

namespace
{
	constexpr float LinePitch = 16.f;
}

int32 UNMStoryBoxWidget::TypedBytes(const FString& Text)
{
	int32 N = 0;
	for (const TCHAR C : Text)
	{
		N += C == TEXT('\n') ? 0 : 1;
	}
	return N;
}

UNMStoryBoxWidget::FFont UNMStoryBoxWidget::SmallFont(bool bBubble) const
{
	FFont F;
	if (bBubble)
	{
		F.Prefix = FString(NMPaths::StoryScenes) + TEXT("/UI/txt_ssk_");
		F.Advance = -1;
		F.Height = 15;
		F.Margin = 0;
		F.NamePlate = 1;
	}
	else
	{
		F.Prefix = FString(NMPaths::StoryUI) + TEXT("/txt_sch_M_");
		F.Advance = -3;
		F.Height = 17;
		F.Margin = 1;
	}
	F.Space = 4;
	return F;
}

UNMStoryBoxWidget::FFont UNMStoryBoxWidget::BigFont() const
{
	const int32 Arena = Player.IsValid() ? FMath::Clamp(Player->GetArena(), 0, 9) : 0;
	FFont F;
	const UNMStoryBoxFontsData* D = UNMStoryBoxFontsData::Get();
	const int32 Which = D && D->ArenaFonts.IsValidIndex(Arena) ? D->ArenaFonts[Arena] : 0;
	const FNMStoryBoxFont* Big = D && D->BigFonts.IsValidIndex(Which) ? &D->BigFonts[Which] : nullptr;
	F.Prefix = FString::Printf(TEXT("%s/UI/%s"), NMPaths::StoryScenes, Big ? *Big->Glyphs : TEXT("txt_ssb0_"));
	F.Advance = -3;
	F.Space = Big ? Big->SpaceAdvance : 13;
	F.Height = 27;
	F.Margin = 1;
	F.NamePlate = 2;
	return F;
}

UTexture2D* UNMStoryBoxWidget::Tex(const FString& Path) const
{
	if (const TWeakObjectPtr<UTexture2D>* Found = Textures.Find(Path))
	{
		return Found->Get();
	}
	const FString Name = FPackageName::GetShortName(Path);
	UTexture2D* T = LoadObject<UTexture2D>(nullptr, *(Path + TEXT(".") + Name), nullptr, LOAD_NoWarn);
	UE_CLOG(!T, LogNMStoryScene, Warning, TEXT("NMSCENE no texture %s (PRJAKI_ONLY=storyscenes / storyart)"), *Path);
	Textures.Add(Path, T);
	if (T)
	{
		const_cast<UNMStoryBoxWidget*>(this)->Held.Add(T);
	}
	return T;
}

UNMStoryBoxWidget::FLine UNMStoryBoxWidget::Layout(const FString& Line, const FFont& Font) const
{
	// %cNN / %pN expand to the short name, but typing counts them 4 pixels
	FLine L;
	L.Margin = Font.Margin;
	float X = 0.f;
	const auto Glyph = [&](TCHAR C, int32 First, int32 Bytes, float TypedW)
	{
		FPiece P;
		P.X = X;
		P.FirstByte = First;
		P.Bytes = Bytes;
		if (C == TEXT(' '))
		{
			X += float(Font.Space);
			P.TypedWidth = TypedW >= 0.f ? TypedW : float(Font.Space);
		}
		else if (UTexture2D* T = Tex(Font.Prefix + FString::Printf(TEXT("%02X"), int32(C) & 0xFF)))
		{
			P.Tex = T;
			const float Adv = float(T->GetSizeX() + Font.Advance);
			X += Adv;
			P.TypedWidth = TypedW >= 0.f ? TypedW : Adv;
		}
		L.Pieces.Add(P);
	};
	int32 B = 0;
	for (int32 I = 0; I < Line.Len();)
	{
		const TCHAR C = Line[I];
		if (C == TEXT('%') && I + 1 < Line.Len() && FChar::ToLower(Line[I + 1]) == TEXT('%'))
		{
			Glyph(TEXT('%'), B, 2, -1.f);
			I += 2;
			B += 2;
			continue;
		}
		if (C == TEXT('%') && I + 3 < Line.Len() && (FChar::ToLower(Line[I + 1]) == TEXT('c') || FChar::ToLower(Line[I + 1]) == TEXT('p')) && FChar::IsDigit(Line[I + 3]))
		{
			const int32 K = (Line[I + 3] - TEXT('0') - 1);
			int32 Id = 0, Costume = 0;
			const bool bCast = FChar::ToLower(Line[I + 1]) == TEXT('c');
			FString Name;
			const bool bWho = Player.IsValid() && (bCast ? Player->CastOf(K & 7, Id, Costume) : Player->MatchWrestlerOf(K & 3, Id, Costume));
			if (bWho)
			{
				Name = Player->ShortNameOf(Id, Costume);
			}
			const int32 First = B;
			bool bFirst = true;
			// a name No Mercy's fonts can't spell is drawn whole, advancing as one glyph
			UTexture2D* Whole = nullptr;
			for (const TCHAR N : Name)
			{
				Whole = (bWho && N > 0x7F && !Whole) ? Player->ShortNamePlateOf(Id, Costume, Font.NamePlate) : Whole;
			}
			if (Whole)
			{
				const_cast<UNMStoryBoxWidget*>(this)->Held.AddUnique(Whole);
				FPiece P;
				P.Tex = Whole;
				P.X = X;
				P.FirstByte = First;
				P.Bytes = 4;
				P.TypedWidth = 4.f;
				X += float(Whole->GetSizeX() + Font.Advance);
				L.Pieces.Add(P);
				bFirst = false;
				Name.Empty();
			}
			for (const TCHAR N : Name)
			{
				Glyph(N, First, 4, bFirst ? 4.f : 0.f);
				bFirst = false;
			}
			if (bFirst)
			{
				FPiece P;
				P.FirstByte = First;
				P.Bytes = 4;
				P.TypedWidth = 4.f;
				P.X = X;
				L.Pieces.Add(P);
			}
			I += 4;
			B += 4;
			continue;
		}
		if ((C == TEXT('$') || C == TEXT('#') || C == TEXT('@')) && I + 1 < Line.Len())
		{
			if (Line[I + 1] == C)
			{
				Glyph(C, B, 2, -1.f);
			}
			else if (C == TEXT('#'))
			{
				const float Gap = float(int32(Line[I + 1]) & 0xFF);
				X += Gap;
			}
			I += 2;
			B += 2;
			continue;
		}
		Glyph(C, B, 1, -1.f);
		++I;
		++B;
	}
	L.Width = X + 1.f + 2.f * float(Font.Margin);
	L.Stride = (int32(L.Width) + 0x11) & ~0xF;
	L.Bytes = B;
	return L;
}

void UNMStoryBoxWidget::Draw(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, UTexture2D* T, float X0, float Y0, float W, float H,
	const FLinearColor& C, float U1) const
{
	if (W <= 0.f || H <= 0.f || C.A <= 0.f)
	{
		return;
	}
	FSlateBrush B;
	if (T)
	{
		B.SetResourceObject(T);
		B.ImageSize = FVector2D(T->GetSizeX(), T->GetSizeY());
		B.DrawAs = ESlateBrushDrawType::Image;
		B.SetUVRegion(FBox2f(FVector2f(0.f, 0.f), FVector2f(FMath::Clamp(U1, 0.f, 1.f), 1.f)));
	}
	else
	{
		B.DrawAs = ESlateBrushDrawType::Image;
		B.TintColor = FSlateColor(FLinearColor::White);
	}
	const FVector2f Pos(OffsetX + X0 * ScaleX, Y0 * ScaleY);
	FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(W * ScaleX, H * ScaleY), FSlateLayoutTransform(Pos)), &B, ESlateDrawEffect::None, C);
}

void UNMStoryBoxWidget::Fill(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FLinearColor& C) const
{
	if (C.A <= 0.f)
	{
		return;
	}
	FSlateBrush B;
	B.DrawAs = ESlateBrushDrawType::Image;
	FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(ViewW, ViewH), FSlateLayoutTransform(FVector2f(0.f, 0.f))), &B, ESlateDrawEffect::None, C);
}

void UNMStoryBoxWidget::DrawLine(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FLine& L, float X, float Y, float Height,
	int32 Typed, const FLinearColor& C) const
{
	float Clip = TNumericLimits<float>::Max();
	if (Typed >= 0)
	{
		Clip = 0.f;
		bool bAny = false;
		for (const FPiece& P : L.Pieces)
		{
			if (P.FirstByte < Typed)
			{
				Clip += P.TypedWidth;
				bAny = true;
			}
		}
		if (!bAny)
		{
			return;
		}
		Clip += 1.f + 2.f * float(L.Margin);
	}
	for (const FPiece& P : L.Pieces)
	{
		if (!P.Tex || P.X >= Clip)
		{
			continue;
		}
		const float W = float(P.Tex->GetSizeX());
		const float Shown = FMath::Min(W, Clip - P.X);
		Draw(Out, Layer, G, P.Tex, X + P.X, Y, Shown, Height > 0.f ? Height : float(P.Tex->GetSizeY()), C, Shown / W);
	}
}

void UNMStoryBoxWidget::DrawBubble(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, float X0, float Y0, float W, float H, int32 T) const
{
	const float S = float(T) / 8.f;
	const float Cx = X0 + W * 0.5f, Cy = Y0 + H * 0.5f;
	const float Hw = W * 0.5f * S, Hh = H * 0.5f * S;
	const float Ix0 = Cx - Hw, Iy0 = Cy - Hh, Ix1 = Cx + Hw, Iy1 = Cy + Hh;
	const float E = float(T);
	const FLinearColor White = FLinearColor::White;
	UTexture2D* EdgeL = Tex(FString(NMPaths::StoryScenes) + TEXT("/UI/tex_ssbubble_l"));
	UTexture2D* EdgeR = Tex(FString(NMPaths::StoryScenes) + TEXT("/UI/tex_ssbubble_r"));
	UTexture2D* EdgeT = Tex(FString(NMPaths::StoryScenes) + TEXT("/UI/tex_ssbubble_t"));
	UTexture2D* EdgeB = Tex(FString(NMPaths::StoryScenes) + TEXT("/UI/tex_ssbubble_b"));
	Draw(Out, Layer, G, nullptr, Ix0, Iy0, Ix1 - Ix0, Iy1 - Iy0, White);
	Draw(Out, Layer, G, EdgeL, Ix0 - E, Iy0, E, Iy1 - Iy0, White);
	Draw(Out, Layer, G, EdgeR, Ix1, Iy0, E, Iy1 - Iy0, White);
	Draw(Out, Layer, G, EdgeT, Ix0, Iy0 - E, Ix1 - Ix0, E, White);
	Draw(Out, Layer, G, EdgeB, Ix0, Iy1, Ix1 - Ix0, E, White);
	Draw(Out, Layer, G, Tex(FString(NMPaths::StoryScenes) + TEXT("/UI/tex_ssbubble_tl")), Ix0 - E, Iy0 - E, E, E, White);
	Draw(Out, Layer, G, Tex(FString(NMPaths::StoryScenes) + TEXT("/UI/tex_ssbubble_tr")), Ix1, Iy0 - E, E, E, White);
	Draw(Out, Layer, G, Tex(FString(NMPaths::StoryScenes) + TEXT("/UI/tex_ssbubble_bl")), Ix0 - E, Iy1, E, E, White);
	Draw(Out, Layer, G, Tex(FString(NMPaths::StoryScenes) + TEXT("/UI/tex_ssbubble_br")), Ix1, Iy1, E, E, White);
	Draw(Out, Layer + 1, G, Tex(FString(NMPaths::StoryScenes) + TEXT("/UI/tex_ssbubble_tail")), Cx - E, Iy1, 2.f * E, 2.f * E, White);
}

int32 UNMStoryBoxWidget::NativePaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& MyCullingRect, FSlateWindowElementList& Out, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const UNMStoryScenePlayer* P = Player.Get();
	if (!P || P->IsHandingOff())
	{
		return LayerId;
	}
	const FVector2f Size = FVector2f(G.GetLocalSize());
	ViewW = Size.X;
	ViewH = Size.Y;
	const float Width43 = Size.Y * 4.f / 3.f;
	OffsetX = (Size.X - Width43) * 0.5f;
	ScaleX = Width43 / 480.f;
	ScaleY = Size.Y / 240.f;
	int32 L = LayerId + 1;
	if (P->IsCovered())
	{
		Fill(Out, L, G, FLinearColor::Black);
	}
	if (P->GetFade() < 0)
	{
		Fill(Out, ++L, G, FLinearColor(0.f, 0.f, 0.f, float(-P->GetFade()) / 255.f));
	}
	if (P->IsBoxShown())
	{
		const int32 Counter = P->GetBoxCounter();
		const int32 T = Counter < 0x800 ? FMath::Min(Counter, 8) : FMath::Max(0, 0x808 - Counter);
		const int32 Mode = P->GetBoxMode();
		const bool bBubble = Mode == 0;
		const FFont Font = SmallFont(bBubble);
		TArray<FString> Lines;
		P->GetBoxText().ParseIntoArray(Lines, TEXT("\n"), false);
		if (Lines.Num() > 10)
		{
			Lines.SetNum(10);
		}
		TArray<FLine> Laid;
		int32 Stride = 0;
		for (const FString& S : Lines)
		{
			Laid.Add(Layout(S, Font));
			Stride = FMath::Max(Stride, Laid.Last().Stride);
		}
		const int32 N = Laid.Num();
		if (Mode == 4)
		{
			Fill(Out, ++L, G, FLinearColor(0.f, 0.f, 0.f, float(FMath::Min(128, 16 * T)) / 255.f));
		}
		const float BoxX = (480.f - float(Stride)) * 0.5f;
		const float Y0 = bBubble || Mode == 1 ? 24.f : (Mode == 3 || Mode == 4) ? 216.f - LinePitch * N : (240.f - LinePitch * N) * 0.5f;
		if (bBubble && T > 0)
		{
			DrawBubble(Out, ++L, G, BoxX, Y0, float(Stride), LinePitch * N, T);
			++L;
		}
		if (Counter >= 8 && Counter < 0x800)
		{
			int32 Shown = Counter >= 0x400 ? -1 : Counter - 8 + 1;
			const FLinearColor Ink = bBubble ? FLinearColor::White : FLinearColor::White;
			for (int32 I = 0; I < N; ++I)
			{
				const float X = bBubble ? BoxX : (480.f - float(Laid[I].Stride)) * 0.5f;
				const int32 Typed = Shown < 0 ? -1 : FMath::Max(0, Shown);
				DrawLine(Out, ++L, G, Laid[I], X, Y0 + LinePitch * I, 0.f, Typed, Ink);
				if (Shown >= 0)
				{
					Shown = FMath::Max(0, Shown - Laid[I].Bytes);
				}
			}
		}
	}
	if (P->IsChoiceShown())
	{
		TArray<FString> Lines;
		P->GetChoiceText().ParseIntoArray(Lines, TEXT("\n"), false);
		const int32 Options = FMath::Min(P->GetChoiceOptions(), Lines.Num());
		const int32 Prompt = Lines.Num() - Options;
		const FFont Small = SmallFont(false), Big = BigFont();
		for (int32 I = 0; I < Prompt; ++I)
		{
			const FLine Ln = Layout(Lines[I], Small);
			DrawLine(Out, ++L, G, Ln, (480.f - float(Ln.Stride)) * 0.5f, 104.f - LinePitch * Prompt + LinePitch * I, 0.f, -1, FLinearColor::White);
		}
		TArray<FLine> Opts;
		int32 Widest = 0;
		for (int32 I = 0; I < Options; ++I)
		{
			Opts.Add(Layout(Lines[Prompt + I], Big));
			Widest = FMath::Max(Widest, Opts.Last().Stride);
		}
		const float X = 240.f - float(Widest) * 0.5f;
		const int32 Picked = P->GetChoicePicked();
		for (int32 I = 0; I < Options; ++I)
		{
			if (Picked < 0)
			{
				DrawLine(Out, ++L, G, Opts[I], X, 120.f + 24.f * I, 0.f, -1, FLinearColor::White);
			}
			else if (I == P->GetChoiceCursor())
			{
				const float H = 27.f * (256.f + float(Picked)) / 256.f;
				DrawLine(Out, ++L, G, Opts[I], X, 120.f + 24.f * I + 12.f - H * 0.5f, H, -1, FLinearColor(1.f, 1.f, 1.f, float(0xF0 - Picked) / 255.f));
			}
		}
		if (Picked < 0)
		{
			const FLine Arrow = Layout(TEXT(">"), Big);
			DrawLine(Out, ++L, G, Arrow, X - 24.f, 120.f + 24.f * P->GetChoiceCursor(), 0.f, -1, FLinearColor::White);
		}
	}
	if (P->IsMoneyShown())
	{
		const FLinearColor A(1.f, 1.f, 1.f, float(P->GetMoneyAlpha()) / 255.f);
		Draw(Out, ++L, G, Tex(FString(NMPaths::StoryUI) + TEXT("/tex_01D9")), 192.f, 146.f, 72.f, 48.f, A);
		const FLine Num = Layout(FString::FromInt(P->GetMoney()), BigFont());
		DrawLine(Out, ++L, G, Num, 276.f, 154.f, 40.f, -1, A);
	}
	const float CardA = P->GetCardAlpha() > 0 ? float(P->GetCardAlpha()) / 255.f : P->GetDissolveAlpha();
	if (CardA > 0.f)
	{
		const FLinearColor A(1.f, 1.f, 1.f, CardA);
		if (UTexture2D* Ch = Tex(FString::Printf(TEXT("%s/UI/txt_sscard_ch_%d"), NMPaths::StoryScenes, P->GetStage())))
		{
			const float W = Ch->GetSizeX() * 1.3125f, H = Ch->GetSizeY() * 1.3125f;
			Draw(Out, ++L, G, Ch, 240.f - W * 0.5f, 64.f, W, H, A);
		}
		const UNMStoryDatabase* Db = UNMStoryDatabase::Get();
		const UNMStoryChapterNode* Chapter = Db ? Db->FindChapter(P->GetChapter()) : nullptr;
		if (UTexture2D* Ti = Chapter ? Chapter->Card.LoadSynchronous() : nullptr)
		{
			const float W = float(Ti->GetSizeX()), H = float(Ti->GetSizeY());
			const float Wd = FMath::Min(W, 384.f);
			Draw(Out, ++L, G, Ti, W > 384.f ? 48.f : 240.f - W * 0.5f, 120.f, Wd, H, A);
		}
	}
	if (P->GetFade() > 0)
	{
		Fill(Out, ++L, G, FLinearColor(1.f, 1.f, 1.f, float(P->GetFade()) / 255.f));
	}
	return L;
}
