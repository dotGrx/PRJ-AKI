#include "UI/NMRevengeFont.h"

#include "Core/NMPaths.h"
#include "UI/NMBitmapFont.h"
#include "UI/NMVpw2Glyphs.h"

namespace NMRevengeFont
{
	const FNMFontGlyph* Find(TCHAR C)
	{
		const UNMBitmapFont* F = UNMBitmapFont::Load(NMPaths::RevengeBigFont);
		return F ? F->Find(C) : nullptr;
	}

	FNMRvTextLayout Layout(const FString& S, bool bOutline)
	{
		FNMRvTextLayout Out;
		const UNMBitmapFont* Font = UNMBitmapFont::Load(NMPaths::RevengeBigFont);
		if (!Font || Font->Glyphs.Num() == 0)
		{
			return Out;
		}
		int32 Pen = 0, Line = 0, Widest = 0;
		for (int32 I = 0; I < S.Len(); ++I)
		{
			const TCHAR C = S[I];
			if (C == TEXT('\n'))
			{
				Widest = FMath::Max(Widest, Pen);
				Pen = 0;
				++Line;
				continue;
			}
			if (C == TEXT('#') && I + 1 < S.Len())
			{
				const TCHAR D = FChar::ToLower(S[++I]);
				Pen += D >= TEXT('0') && D <= TEXT('9') ? D - TEXT('0') : D >= TEXT('a') && D <= TEXT('z') ? D - TEXT('a') + 10 : 0;
				continue;
			}
			const FNMFontGlyph* G = Font->Find(C);
			if (!G && NMVpw2Glyphs::Has(C))
			{
				if (const FNMFontGlyph* J = NMVpw2Glyphs::Find(C))
				{
					FNMRvPlacedGlyph& P = Out.Glyphs.AddDefaulted_GetRef();
					P.bVpw2 = true;
					P.Pos = FVector2D(Pen, Line * Font->LineStep);
					P.Cell = FBox2f(FVector2f(J->X, J->Y), FVector2f(J->X + J->Width, J->Y + J->Height));
				}
				Pen += NMVpw2Glyphs::Advance(C);
				continue;
			}
			if (!G)
			{
				G = &Font->Glyphs[0];
			}
			FNMRvPlacedGlyph& P = Out.Glyphs.AddDefaulted_GetRef();
			P.Pos = FVector2D(Pen, Line * Font->LineStep);
			P.Cell = FBox2f(FVector2f(G->X, G->Y), FVector2f(G->X + G->Width, G->Y + Font->CellHeight));
			Pen += G->Width;
		}
		Widest = FMath::Max(Widest, Pen);
		Out.Size = FVector2D(Widest + (bOutline ? 2 : 1), 24 * Line + 25);
		return Out;
	}

	FNMRvTextLayout LayoutWm2k(const FString& S)
	{
		constexpr int32 Pad = 1;
		FNMRvTextLayout Out;
		const UNMBitmapFont* Font = UNMBitmapFont::Load(NMPaths::WM2000BigFont);
		if (!Font || Font->Glyphs.Num() == 0)
		{
			return Out;
		}
		int32 Pen = 0, Line = 0, Widest = 0;
		auto Origin = [&]() { return FVector2D((Line == 0 ? Pad : 0) + Pen, Pad + Line * Font->LineStep); };
		for (int32 I = 0; I < S.Len(); ++I)
		{
			const TCHAR C = S[I];
			if (C == TEXT('\n'))
			{
				Widest = FMath::Max(Widest, Pen);
				Pen = 0;
				++Line;
				continue;
			}
			if (C == TEXT('#') && I + 1 < S.Len())
			{
				const TCHAR D = FChar::ToLower(S[++I]);
				Pen += D >= TEXT('0') && D <= TEXT('9') ? D - TEXT('0') : D >= TEXT('a') && D <= TEXT('z') ? D - TEXT('a') + 10 : 0;
				continue;
			}
			const FNMFontGlyph* G = Font->Find(C);
			if (!G && NMVpw2Glyphs::Has(C))
			{
				if (const FNMFontGlyph* J = NMVpw2Glyphs::Find(C))
				{
					FNMRvPlacedGlyph& P = Out.Glyphs.AddDefaulted_GetRef();
					P.bVpw2 = true;
					P.Pos = Origin();
					P.Cell = FBox2f(FVector2f(J->X, J->Y), FVector2f(J->X + J->Width, J->Y + J->Height));
				}
				Pen += NMVpw2Glyphs::Advance(C);
				continue;
			}
			if (!G)
			{
				G = &Font->Glyphs[0];
			}
			FNMRvPlacedGlyph& P = Out.Glyphs.AddDefaulted_GetRef();
			P.Pos = Origin();
			P.Cell = FBox2f(FVector2f(G->X, G->Y), FVector2f(G->X + G->Width, G->Y + Font->CellHeight));
			Pen += G->Width;
		}
		Widest = FMath::Max(Widest, Pen);
		Out.Size = FVector2D(Widest + 1 + 2 * Pad, Font->LineStep * (Line + 1) + 1 + 2 * Pad);
		return Out;
	}
}
