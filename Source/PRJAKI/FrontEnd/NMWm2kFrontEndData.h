// WWF WrestleMania 2000's front end as an asset (DA_WM_FrontEnd). Places are in the 480 x 240 framebuffer.
#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "Animation/AnimMontage.h"
#include "Engine/Texture2D.h"
#include "NMWm2kFrontEndData.generated.h"

/** A box on the 480 x 240 menu screen. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMMenuBox
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Box") float Left = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Box") float Top = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Box") float Right = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Box") float Bottom = 0.f;
};

/** One wrestler model on the pre-match card. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMWm2kCardModel
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model", meta = (ToolTip = "Where he stands (the menu room's units)."))
	FVector Place = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model", meta = (ToolTip = "His turn (4096 a whole turn, 2048 facing the camera)."))
	float Turn = 2048.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model", meta = (ToolTip = "The clip he holds at its first frame."))
	TSoftObjectPtr<UAnimMontage> Clip;
};

/** The camera points for one frame of the flight shown when choosing an arena. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMWm2kFlightFrame
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Frame", meta = (ToolTip = "The corners: top left, top right, bottom right, bottom left (the logo's left half, then its right half)."))
	TArray<FVector2D> Corners;
};

/** A pre-match card piece; no picture: the half-alpha shade. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMWm2kCardPiece
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece", meta = (ToolTip = "The picture (none: the shade, from the left edge)."))
	TSoftObjectPtr<UTexture2D> Art;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece", meta = (ToolTip = "X: its centre (the shade: its left); Y: its top, below the card's base."))
	FVector2D Place = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Piece")
	FVector2D Size = FVector2D::ZeroVector;
};

/** One arena's pre-match card. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMWm2kCard
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card", meta = (ToolTip = "Its pieces in drawing order."))
	TArray<FNMWm2kCardPiece> Pieces;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card", meta = (ToolTip = "Where the VS emblem and the names centre."))
	float NamesX = 240.f;
};

/** WWF WrestleMania 2000's front end (DA_WM_FrontEnd). */
UCLASS(BlueprintType)
class PRJAKI_API UNMWm2kFrontEndData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cursor", meta = (ToolTip = "The cursor's wave: how far each edge moves out, by updates since the cursor came (16, repeating)."))
	TArray<int32> Wave;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cursor", meta = (ToolTip = "The cursor's item arrives turned and straightens: degrees clockwise, by update (5)."))
	TArray<float> ArriveTilt;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Select", meta = (ToolTip = "The stable's bar, the stable's name over it."))
	FNMMenuBox StableBar;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Headers", meta = (ToolTip = "The mode's box."))
	FNMMenuBox ModeBox;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Headers", meta = (ToolTip = "The match's box."))
	FNMMenuBox MatchBox;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Headers", meta = (ToolTip = "The arena's box (its logo halves in it)."))
	FNMMenuBox ArenaBox;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Headers", meta = (ToolTip = "The player strip."))
	FNMMenuBox PlayerStrip;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Headers", meta = (ToolTip = "The player strip's two cells (who picks)."))
	TArray<FNMMenuBox> PlayerStripCells;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arena Select", meta = (ToolTip = "The seven arenas' logos at rest, in WrestleMania 2000's arena order."))
	TArray<FNMMenuBox> ArenaLogos;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arena Select", meta = (ToolTip = "The chosen logo's flight to the arena box, a frame an update (measured on Sunday Night Heat; another arena's starts from its own logo)."))
	TArray<FNMWm2kFlightFrame> LogoFlight;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arena Select", meta = (ToolTip = "The header's arena box flying with it, an update ahead."))
	TArray<FNMWm2kFlightFrame> BoxFlight;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Arena Select", meta = (ToolTip = "The arena row the flight was measured on (its logo at rest is the flight's start)."))
	int32 FlightMeasuredOn = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card", meta = (ToolTip = "The card's models: 0 and 1 a single's two, 2 to 4 three across, 5 to 8 four."))
	TArray<FNMWm2kCardModel> CardModels;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card", meta = (ToolTip = "Each arena's card, in WrestleMania 2000's arena order."))
	TArray<FNMWm2kCard> Cards;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card", meta = (ToolTip = "The name labels coming in, a box an update, before they rest."))
	TArray<FNMMenuBox> LabelArrival;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card", meta = (ToolTip = "The first name label at rest (the second's is it mirrored, Second Label Shift to the right)."))
	FNMMenuBox LabelRest;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card", meta = (ToolTip = "How far right of the first label the second one rests."))
	float SecondLabelShift = 0.f;

	static const UNMWm2kFrontEndData& Get();
};
