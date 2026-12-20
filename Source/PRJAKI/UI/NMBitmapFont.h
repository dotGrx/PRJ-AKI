// A bitmap font: one atlas and each character's cell in it (DA_Font_*, imported by PRJAKI_ONLY=fonts / djvictoryhud).
#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "NMBitmapFont.generated.h"

class UTexture2D;

/** One character's cell in the atlas. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMFontGlyph
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Glyph", meta = (ToolTip = "The character (one letter)."))
	FString Character;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Glyph", meta = (ToolTip = "The cell's left edge in the atlas (texels)."))
	int32 X = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Glyph", meta = (ToolTip = "The cell's top edge in the atlas (texels)."))
	int32 Y = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Glyph", meta = (ToolTip = "The cell's width (texels); in WCW/nWo Revenge's and WrestleMania 2000's fonts also how far the pen moves past it."))
	int32 Width = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Glyph", meta = (ToolTip = "The cell's height (texels)."))
	int32 Height = 0;
};

/** A bitmap font (DA_Font_*). */
UCLASS(BlueprintType)
class PRJAKI_API UNMBitmapFont : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Font", meta = (ToolTip = "The picture holding every letter."))
	TSoftObjectPtr<UTexture2D> Atlas;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Font", meta = (ToolTip = "How tall a letter's cell is (texels); the letter's ink may start a row below its top."))
	int32 CellHeight = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Font", meta = (ToolTip = "How far a new line starts below the last (texels). 0: the font is only drawn on one line."))
	int32 LineStep = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Font", meta = (ToolTip = "How far a space moves the pen (texels; VPW2's names: the full-width space). 0: a space is the font's own glyph."))
	int32 SpaceAdvance = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Font", meta = (ToolTip = "How far a letter's cell reaches past its width, over the next letter (texels; No Mercy's menu font: its outline). 0: the cell is the width."))
	int32 Overhang = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Font", meta = (ToolTip = "Every letter's cell. In WCW/nWo Revenge's and WrestleMania 2000's fonts the first is the space, drawn for any character the font has not got."))
	TArray<FNMFontGlyph> Glyphs;

	static const UNMBitmapFont* Load(const TCHAR* ObjectPath);
	const FNMFontGlyph* Find(TCHAR C) const;
};
