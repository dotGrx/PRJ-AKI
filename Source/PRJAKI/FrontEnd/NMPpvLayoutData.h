// Pay Per View's menu layout asset (PRJAKI_ONLY=ppvlayout).
#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "NMPpvLayoutData.generated.h"

/** Pay Per View match kind bits. */
UENUM(meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class ENMPpvKindPart : int32
{
	None = 0 UMETA(Hidden),
	Single = 0x1,
	Tag = 0x2,
	TripleThreat = 0x4 UMETA(DisplayName = "Triple Threat"),
	Handicap = 0x8,
	Cage = 0x10,
	Ladder = 0x40,
	GuestReferee = 0x80 UMETA(DisplayName = "Guest Referee"),
	Ironman = 0x100,
	RoyalRumble = 0x200 UMETA(DisplayName = "Royal Rumble"),
	RandomDraw = 0x20000 UMETA(DisplayName = "Random Draw (the Rumble's 40 entrants)")
};

/** A card match kind. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMPpvMatchKind
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kind", meta = (ToolTip = "The kind's name, as MATCH lists it."))
	FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Kind", meta = (Bitmask, BitmaskEnum = "/Script/PRJAKI.ENMPpvKindPart", ToolTip = "What the kind is made of."))
	int32 Parts = 0;
};

/** A menu button. */
UENUM(BlueprintType)
enum class ENMMenuButton : uint8
{
	None UMETA(DisplayName = "(none)"),
	Continue,
	NewGame UMETA(DisplayName = "New Game"),
	Next,
	Quit,
	BlankFirst UMETA(DisplayName = "(blank, never asked for) 1"),
	BlankSecond UMETA(DisplayName = "(blank, never asked for) 2"),
	Complete,
	Match,
	Watch,
	Skip,
	Exit,
	Delete,
	End,
	Decision,
	Cancel
};

/** The card's buttons in a state. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMPpvButtonSet
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Buttons", meta = (ToolTip = "Left to right, three places; (none) leaves a place empty."))
	TArray<ENMMenuButton> Buttons;
};

/** A shape corner. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMPpvShapePoint
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Point", meta = (ToolTip = "About the item's place, in menu units."))
	FIntPoint Position = FIntPoint::ZeroValue;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Point", meta = (ToolTip = "The picture's texel at this corner."))
	FIntPoint Texel = FIntPoint::ZeroValue;
};

/** Pay Per View's menu layout. */
UCLASS(BlueprintType)
class PRJAKI_API UNMPpvLayoutData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card", meta = (ToolTip = "The 17 match kinds in MATCH's order: what each is made of."))
	TArray<FNMPpvMatchKind> MatchKinds;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card", meta = (ToolTip = "The card's button sets (the card's state picks one)."))
	TArray<FNMPpvButtonSet> ButtonSets;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shapes", meta = (ToolTip = "A setup row: its bars, label and value places."))
	TArray<FNMPpvShapePoint> SetupRowShape;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shapes", meta = (ToolTip = "The card's panel."))
	TArray<FNMPpvShapePoint> CardPanelShape;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shapes", meta = (ToolTip = "The keyboard's grid."))
	TArray<FNMPpvShapePoint> KeyboardGridShape;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shapes", meta = (ToolTip = "The keyboard's line: its title, then the typed name's cells."))
	TArray<FNMPpvShapePoint> KeyboardLineShape;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shapes", meta = (ToolTip = "The keyboard's buttons."))
	TArray<FNMPpvShapePoint> KeyboardButtonsShape;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shapes", meta = (ToolTip = "The card's buttons."))
	TArray<FNMPpvShapePoint> CardButtonsShape;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Keyboard", meta = (ToolTip = "The keyboard's six rows of characters, a space between groups of five."))
	TArray<FString> KeyboardRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Keyboard", meta = (ToolTip = "How many characters the event's name may have."))
	int32 EventNameLength = 20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Keyboard", meta = (ToolTip = "How many characters the place's name may have."))
	int32 PlaceNameLength = 20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fonts", meta = (ToolTip = "How far a space moves the pen in the small font (texels)."))
	int32 SmallFontSpace = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fonts", meta = (ToolTip = "How far a space moves the pen in the big font."))
	int32 BigFontSpace = 13;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fonts", meta = (ToolTip = "How far a space moves the pen in the keyboard line's font."))
	int32 KeyboardFontSpace = 14;

	static const UNMPpvLayoutData* Get();
	static int32 ButtonId(ENMMenuButton B);
};
