#pragma once

#include "CoreMinimal.h"

class UTexture2D;
struct FNMFontGlyph;

/** VPW2's own letters for its wrestlers' Japanese names. */
namespace NMVpw2Glyphs
{
	PRJAKI_API const FNMFontGlyph* Find(TCHAR C);
	PRJAKI_API bool Has(TCHAR C);
	PRJAKI_API int32 Advance(TCHAR C);
	PRJAKI_API int32 Height();
	PRJAKI_API UTexture2D* Atlas();
}
