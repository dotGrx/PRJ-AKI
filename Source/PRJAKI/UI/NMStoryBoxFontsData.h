// Scene boxes' big fonts (PRJAKI_ONLY=fonts).
#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "NMStoryBoxFontsData.generated.h"

/** One big font of the scene boxes. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryBoxFont
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Font", meta = (ToolTip = "The start of its letters' texture names in StoryScenes/UI: a letter is this followed by its character code in hex (txt_ssb0_41 is A)."))
	FString Glyphs;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Font", meta = (ToolTip = "How far a space moves the pen (texels)."))
	int32 SpaceAdvance = 13;
};

/** The scene boxes' big fonts (DA_StoryBoxFonts). */
UCLASS(BlueprintType)
class PRJAKI_API UNMStoryBoxFontsData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fonts")
	TArray<FNMStoryBoxFont> BigFonts;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fonts", meta = (ToolTip = "For each of No Mercy's ten arenas (in arena-select order, RAW is WAR first), which of the Big Fonts its scene boxes use (counted from 0)."))
	TArray<int32> ArenaFonts;

	static const UNMStoryBoxFontsData* Get();
};
