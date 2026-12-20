// No Mercy's menu screens' layout as assets (PRJAKI_ONLY=menuscreens).
// Labels and pictures are texture picks (file n is tex_<n in hex>).
#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "Engine/Texture2D.h"
#include "Misc/Parse.h"
#include "FrontEnd/NMPpvLayoutData.h"
#include "NMMenuScreensData.generated.h"

/** A rectangle on the 480 x 240 menu screen (pixels). */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMMenuRect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rect") int32 Left = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rect") int32 Top = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rect") int32 Right = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rect") int32 Bottom = 0;
};

/** The matchup's right panel for one layout. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMMatchupPanel
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Panel") TArray<FNMMenuRect> Backs;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Panel") TArray<FNMMenuRect> Portraits;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Panel") TArray<FNMMenuRect> Labels;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Panel", meta = (ToolTip = "The label a slot shows while it waits for its pick.")) TArray<FNMMenuRect> WaitLabels;
};

/** A menu screen model: place and turn (4096 a turn). */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMMenuModel
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") FVector Place = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") float Turn = 2048.f;
};

/** A row of numbers (one per column). */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMMenuNumbers
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Row") TArray<int32> Values;
};

/** A row of floats. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMMenuPlaces
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Row") TArray<float> Values;
};

/** A main menu row. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMMainMenuItem
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (ToolTip = "Its height on the page (item units).")) int32 Y = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (ToolTip = "Its label.")) TSoftObjectPtr<UTexture2D> Label;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (ToolTip = "Its label's half width (item units, 10 high).")) int32 HalfWidth = 40;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (ToolTip = "The port can start it (else darkened, half alpha, no cursor).")) bool bEnabled = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (ToolTip = "The sound its confirm plays (No Mercy's menu sound number).")) int32 ConfirmSound = 0;
};

/** A main menu page's rows. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMMainMenuPage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Page") TArray<FNMMainMenuItem> Items;
};

/** A labelled menu row. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMMenuLabelRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Row") TSoftObjectPtr<UTexture2D> Label;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Row") int32 HalfWidth = 40;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Row", meta = (ToolTip = "Pay Per View: the match kind it is (0 to 16); King of the Ring: the kind word; BELT: the title (-1 none); else unused.")) int32 Kind = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Row", meta = (ToolTip = "King of the Ring: the rule record it remembers; else unused.")) int32 Record = 0;
};

/** A PLAYER row. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMPlayerRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player") int32 ControllersNeeded = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ToolTip = "Each Select slot's controller (0: the CPU).")) TArray<int32> SlotControllers;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ToolTip = "The row's label: each wrestler's controller as written (0 CPU).")) TArray<int32> LabelControllers;
};

/** A Pay Per View card slot. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMCardSlotRects
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") FNMMenuRect Portrait;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") FNMMenuRect Label;
};

/** A card's slot layout. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMCardLayout
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout") TArray<FNMCardSlotRects> Slots;
};

/** A Championship title list entry. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMTitleListItem
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item") FIntPoint Place = FIntPoint::ZeroValue;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (ToolTip = "The item up, down, left and right of it.")) TArray<int32> Links;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item") int32 HalfWidth = 35;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item") TSoftObjectPtr<UTexture2D> Label;
};

/** No Mercy's menu screens' layout. */
UCLASS(BlueprintType)
class PRJAKI_API UNMMenuScreensData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Matchup", meta = (ToolTip = "The right panel by layout: single, referee single, triple threat, handicap, referee triple threat, referee handicap, four slots (tag, Royal Rumble)."))
	TArray<FNMMatchupPanel> Panels;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Matchup", meta = (ToolTip = "The VS by layout 0 to 7."))
	TArray<FNMMenuRect> VsByLayout;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Matchup", meta = (ToolTip = "The guest referee's sign: referee single, triple threat, handicap."))
	TArray<FNMMenuRect> RefereeSigns;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Matchup", meta = (ToolTip = "A single's two models."))
	TArray<FNMMenuModel> SingleModels;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Matchup", meta = (ToolTip = "A referee single's: the two wrestlers, then the referee."))
	TArray<FNMMenuModel> RefereeModels;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Matchup", meta = (ToolTip = "A Royal Rumble's (and a tag's) by ring position; the port's Ring Capacity stands the further starters behind."))
	TArray<FNMMenuModel> RumbleModels;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Matchup", meta = (ToolTip = "The title logo's x beside the match's title, by title (0 to 6) and arena (0 to 9)."))
	TArray<FNMMenuNumbers> TitleLogoX;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menus", meta = (ToolTip = "Superstar Select's nine tiles (item units)."))
	TArray<FIntPoint> SelectTiles;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menus", meta = (ToolTip = "The cursor's breath: how far each edge moves out, by update (16, repeating)."))
	TArray<int32> CursorBreath;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menus", meta = (ToolTip = "The VPW2-style screens' cursor breath."))
	TArray<int32> Vpw2CursorBreath;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menus", meta = (ToolTip = "The main menu's three pages (Multi Play, Single Play, Options)."))
	TArray<FNMMainMenuPage> MainMenuPages;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menus", meta = (ToolTip = "The three page names' places (left, top, right, bottom)."))
	TArray<FNMMenuPlaces> PageNames;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menus", meta = (ToolTip = "Options: how many choices each row has."))
	TArray<int32> OptionChoices;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menus", meta = (ToolTip = "The VPW2-style arena select's rows (item units down)."))
	TArray<float> Vpw2ArenaRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Menus", meta = (ToolTip = "Each title's picture, titles 0 to 6."))
	TArray<TSoftObjectPtr<UTexture2D>> TitlePictures;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs", meta = (ToolTip = "MATCH: Exhibition's rows."))
	TArray<FNMMenuLabelRow> MatchRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs", meta = (ToolTip = "MATCH: the Guest Referee mode's rows (Exhibition's row numbers)."))
	TArray<int32> RefereeMatchRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs", meta = (ToolTip = "MATCH: King of the Ring's rows."))
	TArray<FNMMenuLabelRow> KotrMatchRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs", meta = (ToolTip = "ORDER: the Royal Rumble's rows."))
	TArray<FNMMenuLabelRow> RumbleOrderRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs") TArray<FNMPlayerRow> PlayerRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs") TArray<FNMPlayerRow> RefereePlayerRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs") TArray<FNMPlayerRow> TagPlayerRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs") TArray<FNMPlayerRow> TriplePlayerRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs") TArray<FNMPlayerRow> HandicapPlayerRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs") TArray<FNMPlayerRow> RefereeTriplePlayerRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs") TArray<FNMPlayerRow> RefereeHandicapPlayerRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs") TArray<FNMPlayerRow> RumblePlayerRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs", meta = (ToolTip = "RULES: the rows' rule numbers for a single, the ladder, the Ironman, a tag kind, the Ironman tag, the Royal Rumble."))
	TArray<FNMMenuNumbers> RuleLists;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs", meta = (ToolTip = "BELT: a single's rows: the title each is (-1 Non Title Match), its label, its half width."))
	TArray<FNMMenuLabelRow> BeltRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs", meta = (ToolTip = "BELT: a tag kind's rows."))
	TArray<FNMMenuLabelRow> TagBeltRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs", meta = (ToolTip = "The tab strip's tabs' centres (x)."))
	TArray<float> TabCentres;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs", meta = (ToolTip = "The Royal Rumble's six tabs' centres."))
	TArray<float> RumbleTabCentres;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tabs", meta = (ToolTip = "A row of 3, 4, 5, 6 or 7 tiles: their centres (item units)."))
	TArray<FNMMenuPlaces> CellCentres;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pay Per View", meta = (ToolTip = "The setup's rows (Event, Arena, Place, Number of Matches): their heights."))
	TArray<float> SetupRowHeights;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pay Per View", meta = (ToolTip = "The setup's rows' labels."))
	TArray<TSoftObjectPtr<UTexture2D>> SetupLabels;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pay Per View", meta = (ToolTip = "MATCH: the 17 match rows (label, half width, kind)."))
	TArray<FNMMenuLabelRow> KindRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pay Per View", meta = (ToolTip = "MATCH: each column's first row (and the end)."))
	TArray<int32> KindColumnFirst;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pay Per View", meta = (ToolTip = "MATCH: the columns' x."))
	TArray<float> KindColumnX;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pay Per View", meta = (ToolTip = "The setup's three buttons' x."))
	TArray<float> SetupButtonX;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pay Per View", meta = (ToolTip = "The setup's links: the item up / down of each of its 12."))
	TArray<int32> SetupLinksUp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pay Per View") TArray<int32> SetupLinksDown;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pay Per View", meta = (ToolTip = "The card's slot layouts: two, three, tag, Royal Rumble, referee single, referee triple, referee handicap."))
	TArray<FNMCardLayout> CardLayouts;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pay Per View", meta = (ToolTip = "The result marks' columns A to E (from, to)."))
	TArray<FIntPoint> MarkColumns;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pay Per View", meta = (ToolTip = "The result marks' rows top, middle, low (from, to)."))
	TArray<FIntPoint> MarkRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pay Per View", meta = (ToolTip = "Each match kind's label on the card."))
	TArray<TSoftObjectPtr<UTexture2D>> KindLabels;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pay Per View", meta = (ToolTip = "Each title's name on the card, titles 0 to 6."))
	TArray<TSoftObjectPtr<UTexture2D>> TitleNames;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "King of the Ring", meta = (ToolTip = "MATCH: King of the Ring's rows as the tournament reads them (label, half width, kind word, remembered rule record)."))
	TArray<FNMMenuLabelRow> KotrRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Championship", meta = (ToolTip = "The title list (the last, No Mercy GBC, hidden)."))
	TArray<FNMTitleListItem> TitleList;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Championship", meta = (ToolTip = "The title list's buttons: the one left and right of each."))
	TArray<FIntPoint> TitleListButtonLinks;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Royal Rumble", meta = (ToolTip = "Each ring position's or team's tile (blue, red, green, yellow)."))
	TArray<TSoftObjectPtr<UTexture2D>> TeamTiles;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Royal Rumble", meta = (ToolTip = "The team screen's four teams' heights (item units)."))
	TArray<float> TeamRowHeights;

	static const UNMMenuScreensData& Get();
	static int32 FileOf(const TSoftObjectPtr<UTexture2D>& T)
	{
		const FString N = T.IsNull() ? FString() : T.ToSoftObjectPath().GetAssetName();
		return N.StartsWith(TEXT("tex_")) ? int32(FParse::HexNumber(*N.Mid(4))) : 0;
	}
};

/** Revenge's front end layout. */
UCLASS(BlueprintType)
class PRJAKI_API UNMRevengeFrontEndData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cursor", meta = (ToolTip = "The cursor's wave: how far each corner moves out, by update (16, repeating)."))
	TArray<int32> Wave;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card", meta = (ToolTip = "The card's bar: its segments' colours, lit from the left."))
	TArray<FColor> BarColours;

	static const UNMRevengeFrontEndData& Get();
};
