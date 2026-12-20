#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "Engine/Texture2D.h"
#include "NMMatchData.generated.h"

/** One of the built-in rule rows (the RULES tab's option numbers). */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMRulePreset
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0", ClampMax = "5", ToolTip = "Time Limit: 0 to 4 the timed options (5 to 60 minutes, Time Limit Minutes below), 5 No Limit. An Ironman row's is its match length."))
	int32 TimeLimit = 5;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0", ClampMax = "3", ToolTip = "Ring Out, as the tab lists it (0 the first option)."))
	int32 RingOut = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ToolTip = "A pinfall wins."))
	bool bPinfall = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ToolTip = "A submission wins."))
	bool bSubmission = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ToolTip = "A TKO wins."))
	bool bTKO = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ToolTip = "A hold or pin on the ropes is broken."))
	bool bRopeBreak = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ToolTip = "Disqualifications are called."))
	bool bDQ = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0", ClampMax = "2", ToolTip = "Bloodshed: 0 on, 1 first blood, 2 off."))
	int32 Blood = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ToolTip = "Run-ins happen."))
	bool bInterference = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0", ClampMax = "5", ToolTip = "A tag kind's Tag Help Time, as the tab lists it (0 the first option)."))
	int32 TagHelpTime = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ToolTip = "A Royal Rumble's Time Count: the entrants come in on a clock."))
	bool bRumbleTimeCount = true;
};

/** A match kind's parts. */
UENUM(meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class ENMMatchKindPart : int32
{
	None = 0 UMETA(Hidden),
	RefereeThirdSlot = 0x400 UMETA(DisplayName = "Guest referee in the third slot"),
	RefereeFourthSlot = 0x800 UMETA(DisplayName = "Guest referee in the fourth slot"),
	Single = 0x1000,
	Tag = 0x2000,
	RoyalRumble = 0x4000 UMETA(DisplayName = "Royal Rumble"),
	TripleThreat = 0x8000 UMETA(DisplayName = "Triple Threat"),
	Cage = 0x10000,
	Handicap = 0x20000,
	GuestReferee = 0x80000 UMETA(DisplayName = "Guest Referee"),
	Ladder = 0x100000,
	Ironman = 0x8000000
};

/** A Championship chapter type's match. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMChapterKind
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chapter", meta = (Bitmask, BitmaskEnum = "/Script/PRJAKI.ENMMatchKindPart", ToolTip = "The match's kind."))
	int32 MatchKind = 0x1000;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chapter", meta = (ToolTip = "How many wrestlers (0: the chapter lists them)."))
	int32 Entrants = 2;
};

/** No Mercy's built-in match rules. */
UCLASS(BlueprintType)
class PRJAKI_API UNMMatchRulesData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ToolTip = "The 15 built-in rule rows, by rule slot: 0 Single, 1 Tag, 2 and 3 the triple threat and handicap, 4 and 5 the ladder's, 6 to 8 the guest referee's, 9 to 12 the Ironman's, 13 the Royal Rumble's, 14 the cage's. Slots 0 to 13 are what the save's custom rules start from."))
	TArray<FNMRulePreset> Presets;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ToolTip = "Each Time Limit option's minutes, options 0 to 5 (0: no limit)."))
	TArray<int32> TimeLimitMinutes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Championship", meta = (ToolTip = "Each chapter type's (0 to 19) match kind and entrants."))
	TArray<FNMChapterKind> ChapterKinds;

	static const UNMMatchRulesData* Get();
};

/** What a banner step does. */
UENUM(BlueprintType)
enum class ENMBannerAction : uint8
{
	ShowSprite UMETA(DisplayName = "Show a sprite (the layer's old one is hidden first)"),
	Move UMETA(DisplayName = "Move (to a place and alpha)"),
	PlaySound UMETA(DisplayName = "Play a sound")
};

/** Whose sound table a banner's sound numbers are in. */
UENUM(BlueprintType)
enum class ENMBannerSounds : uint8
{
	NoMercy UMETA(DisplayName = "No Mercy's"),
	VPW2 UMETA(DisplayName = "VPW2's (SFX_<hex> in VPW2/Voice)"),
	WM2000 UMETA(DisplayName = "WrestleMania 2000's (SFX_WM_<n>)")
};

/** One banner step: a sprite, a move or a sound. A step on a layer still moving waits. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMBannerStep
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Step", meta = (ClampMin = "0", ClampMax = "3", ToolTip = "Which of the banner's four layers the step drives; a later layer draws over an earlier one."))
	int32 Layer = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Step")
	ENMBannerAction Action = ENMBannerAction::Move;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sprite", meta = (EditCondition = "Action == ENMBannerAction::ShowSprite", ToolTip = "The sprite the layer shows (none: an empty layer)."))
	TSoftObjectPtr<UTexture2D> Sprite;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move", meta = (EditCondition = "Action == ENMBannerAction::Move", ClampMin = "0", ClampMax = "7", ToolTip = "How long the move takes: 0 at once, n: 4 x (n - 1) + 1 updates."))
	int32 Time = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move", meta = (EditCondition = "Action == ENMBannerAction::Move", ClampMin = "0", ClampMax = "255", ToolTip = "Where it goes across, in two-pixel steps of the 480-wide screen (120 = the middle)."))
	int32 X = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move", meta = (EditCondition = "Action == ENMBannerAction::Move", ClampMin = "0", ClampMax = "255", ToolTip = "Where it goes down, in pixels of the 240-high screen."))
	int32 Y = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move", meta = (EditCondition = "Action == ENMBannerAction::Move", ClampMin = "0", ClampMax = "255", ToolTip = "Its alpha at the end of the move (255 solid)."))
	int32 Alpha = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move", meta = (EditCondition = "Action == ENMBannerAction::Move", ToolTip = "From this move on the layer is drawn four times as wide."))
	bool bWide = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move", meta = (EditCondition = "Action == ENMBannerAction::Move", ToolTip = "From this move on the layer is drawn three times as tall."))
	bool bTall = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (EditCondition = "Action == ENMBannerAction::PlaySound", ToolTip = "The sound's number in the banner's sound table."))
	int32 Sound = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (EditCondition = "Action == ENMBannerAction::PlaySound", ToolTip = "No Mercy's sounds only: it goes to the arena's reverb (base 30)."))
	bool bReverb = false;
};

/** A banner's steps and whose sounds they play. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMBannerScript
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banner")
	ENMBannerSounds Sounds = ENMBannerSounds::NoMercy;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banner")
	TArray<FNMBannerStep> Steps;
};

/** WCW/nWo Revenge's decision banner. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMShownDecision
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Decision", meta = (ToolTip = "The text, after the glow."))
	TSoftObjectPtr<UTexture2D> Text;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Decision", meta = (ToolTip = "The glow it opens with."))
	TSoftObjectPtr<UTexture2D> Glow;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Decision", meta = (ToolTip = "No Mercy's sound it plays as the text comes up (0: none)."))
	int32 Sound = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Decision", meta = (ToolTip = "The referee's animation (Referee Animations' index)."))
	int32 RefereeAnimation = 0;
};

/** One 2D referee animation: frames and hold times. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMRefereeAnim
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation", meta = (ToolTip = "The referee's frames, in order."))
	TArray<int32> Frames;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation", meta = (ToolTip = "How many updates each frame is held, one per frame."))
	TArray<int32> Updates;
};

/** A game's match calls on screen (DA_<Game>_MatchHud). What a game leaves empty is No Mercy's or not shown. */
UCLASS(BlueprintType)
class PRJAKI_API UNMMatchHudData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banners", meta = (ToolTip = "FIGHT! at the bell."))
	FNMBannerScript Fight;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banners", meta = (ToolTip = "ROPE BREAK."))
	FNMBannerScript RopeBreak;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banners", meta = (ToolTip = "The near fall's two count."))
	FNMBannerScript CountTwo;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banners", meta = (ToolTip = "A Royal Rumble's ELIMINATED."))
	FNMBannerScript Eliminated;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banners", meta = (ToolTip = "The ladder match's YOU GOT IT!"))
	FNMBannerScript YouGotIt;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Banners", meta = (ToolTip = "The decision's banner, by decision: pinfall, submission, count-out, TKO, time up, double count-out, draw, DQ."))
	TArray<FNMBannerScript> Decisions;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Decisions", meta = (ToolTip = "WCW/nWo Revenge's decision banners, in its order: three count fall, give up, count-out, TKO, time up, double count-out, draw."))
	TArray<FNMShownDecision> ShownDecisions;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Referee", meta = (ToolTip = "The 2D referee's animations by number (0 unused, 9 FIGHT!)."))
	TArray<FNMRefereeAnim> RefereeAnimations;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Royal Rumble", meta = (ToolTip = "The countdown plate sliding in, one place an update (pixels to its right of where it rests; 110 is off screen)."))
	TArray<int32> RumbleCountdownSlide;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Royal Rumble", meta = (ToolTip = "The countdown's sounds at 0, 1, 2 and 3 (No Mercy's sound numbers)."))
	TArray<int32> RumbleCountdownSounds;

	static const UNMMatchHudData& NoMercy();
	static const UNMMatchHudData& VPW2();
	static const UNMMatchHudData& Revenge();
	static const UNMMatchHudData& WM2000();
};
