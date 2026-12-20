// The pause menu's art (PRJAKI_ONLY=pauseart).
#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "NMPauseArtData.generated.h"

class UTexture2D;

/** A menu word, enabled and disabled. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMPauseWord
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Word", meta = (ToolTip = "Drawn normally."))
	TObjectPtr<UTexture2D> Normal;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Word", meta = (ToolTip = "Drawn greyed out (the row can't be chosen in this match)."))
	TObjectPtr<UTexture2D> Greyed;
};

/** The pause menu's art (DA_PauseMenuArt). */
UCLASS(BlueprintType)
class PRJAKI_API UNMPauseArtData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Title", meta = (ToolTip = "\"PAUSE -\" in each controller's colour, controller 1 to 4."))
	TArray<TObjectPtr<UTexture2D>> PauseTitle;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Title", meta = (ToolTip = "\"CONTROLLER 1\" to \"CONTROLLER 4\", each in its colour."))
	TArray<TObjectPtr<UTexture2D>> ControllerNumber;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rows") FNMPauseWord Cursor;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rows") FNMPauseWord ContinueMatch;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rows") FNMPauseWord Rematch;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rows") FNMPauseWord QuitMatch;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rows") FNMPauseWord AttitudeOn;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rows") FNMPauseWord AttitudeOff;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rows") FNMPauseWord CameraOn;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rows") FNMPauseWord CameraOff;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rows") FNMPauseWord ReplayOn;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rows") FNMPauseWord ReplayOff;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rows", meta = (ToolTip = "The port's own row, set from No Mercy's letters.")) FNMPauseWord HighlightReel;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rows", meta = (ToolTip = "The prompt beside a row the A button sets.")) FNMPauseWord Set;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rows", meta = (ToolTip = "The prompt beside a switch.")) FNMPauseWord Change;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Confirm") FNMPauseWord RestartMatchQuestion;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Confirm") FNMPauseWord QuitMatchQuestion;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Confirm") FNMPauseWord Yes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Confirm") FNMPauseWord No;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Prompts") FNMPauseWord Cancel;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Prompts") FNMPauseWord Select;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Prompts", meta = (ToolTip = "The A button.")) TObjectPtr<UTexture2D> ButtonA;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Prompts", meta = (ToolTip = "The START and B buttons.")) TObjectPtr<UTexture2D> ButtonsStartB;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Prompts", meta = (ToolTip = "The up and down arrows.")) TObjectPtr<UTexture2D> Arrows;

	static const UNMPauseArtData* Get();
};
