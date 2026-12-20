// Def Jam Vendetta's end-of-match HUD fonts and text styles.
#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "NMDefJamVictoryHudData.generated.h"

class UNMBitmapFont;

/** A size the menu font is drawn at. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMDefJamTextStyle
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", meta = (ToolTip = "The style's name, as the code asks for it (menu, label, big, figure, name)."))
	FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", meta = (ToolTip = "How wide a letter is drawn: its cell width + 1, times this, in 16ths of a field pixel (then 1.25 to the 640-wide HUD)."))
	float WidthScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", meta = (ToolTip = "How tall a letter is drawn, in the 640 x 480 HUD."))
	float Height = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", meta = (ToolTip = "How far a space (or a letter the font has not got) moves the pen, in the 640 x 480 HUD."))
	float SpaceAdvance = 0.f;
};

/** Def Jam Vendetta's end-of-match HUD text. */
UCLASS(BlueprintType)
class PRJAKI_API UNMDefJamVictoryHudData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fonts", meta = (ToolTip = "The winner banner's font: a letter moves the pen its width + 1, a missing one 16 + 1."))
	TObjectPtr<UNMBitmapFont> BannerFont;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fonts", meta = (ToolTip = "The results card's font."))
	TObjectPtr<UNMBitmapFont> MenuFont;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fonts", meta = (ToolTip = "The sizes the results card's font is drawn at. The first is used for a name the code doesn't find."))
	TArray<FNMDefJamTextStyle> TextStyles;

	/** Null when not imported. */
	static const UNMDefJamVictoryHudData* Get();
};
