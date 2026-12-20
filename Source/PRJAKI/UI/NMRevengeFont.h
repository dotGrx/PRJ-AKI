#pragma once

#include "CoreMinimal.h"

struct FNMFontGlyph;

struct FNMRvPlacedGlyph
{
	bool bVpw2 = false;
	FVector2D Pos = FVector2D::ZeroVector;
	FBox2f Cell;
};

struct FNMRvTextLayout
{
	TArray<FNMRvPlacedGlyph> Glyphs;
	FVector2D Size = FVector2D::ZeroVector;
};

/** Revenge's big font layout: each glyph advances its width; a missing character draws as the space. */
namespace NMRevengeFont
{
	PRJAKI_API const FNMFontGlyph* Find(TCHAR C);
	PRJAKI_API FNMRvTextLayout Layout(const FString& S, bool bOutline);
	/** WrestleMania 2000's result text layout; glyph positions include the pad. */
	PRJAKI_API FNMRvTextLayout LayoutWm2k(const FString& S);
}
