
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Core/NMPaths.h"
#include "NMStoryScreen.generated.h"

/** The story screen's states. */
UENUM(BlueprintType)
enum class ENMStoryScreenState : uint8
{
	Resume UMETA(ToolTip = "Continue / New Game"),
	Overwrite UMETA(ToolTip = "Do you want to overwrite the existing file?"),
	Chapter UMETA(ToolTip = "Continue / Save"),
	Scene UMETA(DisplayName = "Pre-match Scene"),
	MatchSetup UMETA(DisplayName = "Match Set-up"),
	Match UMETA(ToolTip = "The description, then the match"),
	Retry UMETA(ToolTip = "Mission Failed, Retry ?"),
	Prize UMETA(ToolTip = "The prize counted"),
	PrizeDone UMETA(DisplayName = "Prize Counted"),
	Advance,
	GameOver UMETA(DisplayName = "Game Over"),
	TitleWon UMETA(DisplayName = "Title Won"),
	Final UMETA(DisplayName = "After The Title (12)"),
};

/** A story screen element. */
UENUM(BlueprintType)
enum class ENMStoryScreenElement : uint8
{
	TitleName UMETA(DisplayName = "Title Name"),
	ChapterNumber UMETA(DisplayName = "Chapter Number"),
	WrestlerNames UMETA(DisplayName = "Wrestler Names"),
	Money,
	CardChapterNumber UMETA(DisplayName = "Card: Chapter Number"),
	CardTitle UMETA(DisplayName = "Card: Chapter Title"),
	Description,
	Map UMETA(DisplayName = "Story Map"),
	Unused8 UMETA(DisplayName = "(Draws Nothing)"),
	MissionFailed UMETA(DisplayName = "Mission Failed"),
	Retry UMETA(DisplayName = "Retry Question"),
	GameOver UMETA(DisplayName = "Game Over"),
	OverwriteQuestion UMETA(DisplayName = "Overwrite Question"),
};

/** A state's button. */
UENUM(BlueprintType)
enum class ENMStoryButton : uint8
{
	Hidden,
	Invisible UMETA(ToolTip = "No picture, but A still presses it"),
	Continue,
	NewGame UMETA(DisplayName = "New Game"),
	Save,
};

USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryScreenPlacement
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Element") ENMStoryScreenElement Element = ENMStoryScreenElement::TitleName;
	/** Position on the 480 x 240 screen. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Element") FIntPoint Position = FIntPoint(0, 0);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Element", meta = (ToolTip = "Text centred on the position.")) bool bCentred = false;
	/** Right-aligned text. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Element", DisplayName = "Right-Aligned", meta = (ToolTip = "The text ends at the position (right-aligned).")) bool bTextFlag = false;
	/** The money panel's wide form. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Element", DisplayName = "Wide Money Panel", meta = (ToolTip = "The money panel's wide form.")) bool bWide = false;
	/** Unused layout flag. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Element", DisplayName = "Unused Layout Flag", meta = (ToolTip = "A layout flag kept as No Mercy has it; nothing is known to read it.")) bool bFlag2000 = false;

	int32 Flags() const { return (bCentred ? 0x200 : 0) | (bTextFlag ? 0x400 : 0) | (bWide ? 0x8000 : 0) | (bFlag2000 ? 0x2000 : 0); }
};

USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryScreenLayout
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout") FName Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout", meta = (TitleProperty = "Element")) TArray<FNMStoryScreenPlacement> Elements;
};

USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryScreenStateInfo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "State") ENMStoryScreenState State = ENMStoryScreenState::Chapter;
	/** The layout. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "State", meta = (GetOptions = "PRJAKI.NMStoryScreenData.GetLayoutNames", ToolTip = "One of the layouts below, by name.")) FName Layout;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "State", DisplayName = "First Button") ENMStoryButton Button1 = ENMStoryButton::Hidden;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "State", DisplayName = "Second Button") ENMStoryButton Button2 = ENMStoryButton::Hidden;
};

UCLASS(BlueprintType)
class PRJAKI_API UNMStoryScreenData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen", meta = (TitleProperty = "State")) TArray<FNMStoryScreenStateInfo> States;
	/** The layouts, by number. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen", meta = (TitleProperty = "Name")) TArray<FNMStoryScreenLayout> Layouts;

	static constexpr const TCHAR* Path = NMPaths::StoryScreen;
	static UNMStoryScreenData* Get();

	const FNMStoryScreenStateInfo* FindState(int32 State) const;
	int32 LayoutIndex(FName Name) const;
	static int32 ButtonId(ENMStoryButton B);

	UFUNCTION() static TArray<FString> GetLayoutNames();
};
