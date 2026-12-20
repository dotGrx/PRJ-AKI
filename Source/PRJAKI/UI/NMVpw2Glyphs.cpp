#include "UI/NMVpw2Glyphs.h"

#include "Core/NMPaths.h"
#include "Engine/Texture2D.h"
#include "UI/NMBitmapFont.h"

namespace NMVpw2Glyphs
{
	static constexpr TCHAR FullWidthSpace = 0x3000;

	static const UNMBitmapFont* Font()
	{
		return UNMBitmapFont::Load(NMPaths::VPW2NameFont);
	}

	const FNMFontGlyph* Find(TCHAR C)
	{
		const UNMBitmapFont* F = Font();
		return F ? F->Find(C) : nullptr;
	}

	bool Has(TCHAR C)
	{
		return C == FullWidthSpace || Find(C) != nullptr;
	}

	int32 Advance(TCHAR C)
	{
		if (C == FullWidthSpace)
		{
			const UNMBitmapFont* F = Font();
			return F ? F->SpaceAdvance : 0;
		}
		const FNMFontGlyph* G = Find(C);
		return G ? G->Width - 1 : 0;
	}

	int32 Height()
	{
		const UNMBitmapFont* F = Font();
		return F ? F->CellHeight : 25;
	}

	UTexture2D* Atlas()
	{
		static TWeakObjectPtr<UTexture2D> Found;
		if (!Found.IsValid())
		{
			const UNMBitmapFont* F = Font();
			UTexture2D* T = F ? F->Atlas.LoadSynchronous() : nullptr;
			UE_CLOG(!T, LogTemp, Error, TEXT("NMVPW2GLYPHS no atlas in DA_Font_Vpw2Names (tools/vpw2export/vpw2_text.py --glyphs, PRJAKI_ONLY=hud then fonts)"));
			Found = T;
		}
		return Found.Get();
	}
}
