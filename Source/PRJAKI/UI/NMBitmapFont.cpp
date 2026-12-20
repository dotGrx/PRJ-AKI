#include "UI/NMBitmapFont.h"

const UNMBitmapFont* UNMBitmapFont::Load(const TCHAR* ObjectPath)
{
	return Cast<UNMBitmapFont>(LoadResident(ObjectPath, StaticClass()));
}

const FNMFontGlyph* UNMBitmapFont::Find(TCHAR C) const
{
	for (const FNMFontGlyph& G : Glyphs)
	{
		if (G.Character.Len() > 0 && G.Character[0] == C)
		{
			return &G;
		}
	}
	return nullptr;
}
