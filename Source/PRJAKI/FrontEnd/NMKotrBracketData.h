#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "Story/NMStoryData.h"
#include "NMKotrBracketData.generated.h"

/** One match of a bracket. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMKotrBracketMatch
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", meta = (ToolTip = "The entrant (0 = the first seed) on the match's first side; -1: the winner of an earlier match."))
	int32 FirstEntrant = -1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", meta = (ToolTip = "The entrant on the match's second side; -1: the winner of an earlier match."))
	int32 SecondEntrant = -1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", meta = (ToolTip = "The match the winner goes on to (counted from 0); -1: this is the final."))
	int32 WinnerGoesTo = -1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", meta = (ToolTip = "The winner goes to that match's second side (else its first)."))
	bool bWinnerTakesSecondSide = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", meta = (ToolTip = "The bracket view's page that shows the match."))
	int32 Page = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Places", meta = (ToolTip = "The match has its own places on the tree (a final of 9 or more entrants takes its semi-finals' winners' places and the middle)."))
	bool bHasPlaces = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Places", meta = (EditCondition = "bHasPlaces", ToolTip = "The first side's name place, about the tree's middle (menu units)."))
	FIntPoint FirstPlace = FIntPoint::ZeroValue;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Places", meta = (EditCondition = "bHasPlaces", ToolTip = "The second side's name place."))
	FIntPoint SecondPlace = FIntPoint::ZeroValue;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Places", meta = (EditCondition = "bHasPlaces", ToolTip = "Where the winner's name goes."))
	FIntPoint WinnerPlace = FIntPoint::ZeroValue;
};

/** The bracket of one number of entrants. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMKotrBracket
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bracket", meta = (ClampMin = "3", ClampMax = "16", ToolTip = "How many entrants (3 to 16)."))
	int32 Entrants = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bracket", meta = (ToolTip = "Its matches in playing order, one fewer than the entrants (at most 15)."))
	TArray<FNMKotrBracketMatch> Matches;
};

/** Which way a line of the tree runs. */
UENUM(BlueprintType)
enum class ENMKotrLineKind : uint8
{
	LeftHorizontal UMETA(DisplayName = "Across (left half)"),
	RightHorizontal UMETA(DisplayName = "Across (right half)"),
	UpperVertical UMETA(DisplayName = "Down (upper)"),
	LowerVertical UMETA(DisplayName = "Down (lower)")
};

/** One line of the tree. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMKotrTreeLine
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Line", meta = (ToolTip = "Its start, about the tree's middle (menu units)."))
	FIntPoint Start = FIntPoint::ZeroValue;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Line", meta = (ToolTip = "Its end."))
	FIntPoint End = FIntPoint::ZeroValue;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Line")
	ENMKotrLineKind Kind = ENMKotrLineKind::LeftHorizontal;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Line", meta = (ToolTip = "Which joint shape its ends take (an entry of the Line Joints for its kind: 0 to 4 across, 0 or 1 down)."))
	int32 Joint = 0;
};

/** One half of the tree's lines, for one entrant count. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMKotrHalfLines
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lines", meta = (ClampMin = "3", ClampMax = "8", ToolTip = "How many entrants that half holds."))
	int32 Entrants = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lines")
	TArray<FNMKotrTreeLine> Lines;
};

/** A line's eight corner offsets, in menu units. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMKotrLineShape
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shape", meta = (ToolTip = "The eight corners' offsets."))
	TArray<FIntPoint> Corners;
};

/** The joint shapes of one kind of line. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMKotrLineJoints
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Joints", meta = (ToolTip = "Which lines these are for: across or down, in the left or the right half."))
	FString Lines;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Joints", meta = (ToolTip = "Each joint shape: the extra offsets of the line's eight corners (its mitres)."))
	TArray<FNMKotrLineShape> Joints;
};

/** How a skipped match can be decided. */
UENUM(BlueprintType)
enum class ENMKotrSkipMethod : uint8
{
	TimeUp UMETA(DisplayName = "Time up"),
	Submission,
	TKO,
	CountOut UMETA(DisplayName = "Count-out"),
	Pinfall,
	Disqualification
};

/** The title final's logo position, per arena. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMKotrTitleLogo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Logo")
	ENMStoryTitle Title = ENMStoryTitle::WorldHeavyweight;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Logo", meta = (ToolTip = "The logo's left edge for each of No Mercy's ten arenas, in arena-select order (RAW is WAR first)."))
	TArray<int32> LeftByArena;
};

/** King of the Ring's bracket screen and skipped matches. */
UCLASS(BlueprintType)
class PRJAKI_API UNMKotrBracketData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Brackets", meta = (ToolTip = "The bracket for each number of entrants, 3 to 16."))
	TArray<FNMKotrBracket> Brackets;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tree", meta = (ToolTip = "The left half's lines by how many entrants it holds (3 to 8)."))
	TArray<FNMKotrHalfLines> LeftLines;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tree", meta = (ToolTip = "The right half's lines by how many entrants it holds (4 to 8)."))
	TArray<FNMKotrHalfLines> RightLines;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tree", meta = (ToolTip = "A line's eight corners about its start or end: an across line's, then a down line's."))
	TArray<FNMKotrLineShape> LineCorners;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tree", meta = (ToolTip = "The joint shapes: across in the left half, down in the left half, across in the right half, down in the right half."))
	TArray<FNMKotrLineJoints> LineJoints;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tree", meta = (ToolTip = "Each of an across line's eight corners' brightness (0 to 255: the edges dark, the middle light)."))
	TArray<int32> AcrossShades;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tree", meta = (ToolTip = "Each of a down line's eight corners' brightness."))
	TArray<int32> DownShades;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "View", meta = (ToolTip = "How far the view scrolls on each of its seven pages (menu units)."))
	TArray<int32> PageScroll;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "View", meta = (ToolTip = "The winner and loser marks on a match's banner: across and down, the first side's, the second's, then a tag match's two."))
	TArray<FIntPoint> BannerMarks;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "View", meta = (ToolTip = "The title final's logo on its matchup line, per title."))
	TArray<FNMKotrTitleLogo> TitleFinalLogo;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skipped Matches", meta = (ToolTip = "A skipped match's time limit in minutes, by the Time Limit rule (the first: no limit, counted as 60)."))
	TArray<int32> SkipMinutes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skipped Matches", meta = (ToolTip = "The ways a skipped match is decided, shuffled and tried in turn against the rules; a way the rules allow ends it."))
	TArray<ENMKotrSkipMethod> SkipMethods;

	static const UNMKotrBracketData* Get();
};
