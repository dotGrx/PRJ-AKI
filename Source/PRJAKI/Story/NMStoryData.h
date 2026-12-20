
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Core/NMData.h"
#include "Match/NMMatchRules.h"
#include "Core/NMPaths.h"
#include "NMStoryData.generated.h"

class UNMStoryGraph;
class UNMStoryScene;
class UNMStoryDatabase;
class UNMMusicTrack;
class ULevelSequence;
class UTexture2D;

/** The eight stories. */
UENUM(BlueprintType)
enum class ENMStoryTitle : uint8
{
	WorldHeavyweight UMETA(DisplayName = "World Heavyweight"),
	TagTeam UMETA(DisplayName = "Tag Team"),
	Intercontinental,
	European,
	Hardcore,
	LightHeavyweight UMETA(DisplayName = "Light Heavyweight"),
	Womens UMETA(DisplayName = "Women's"),
	NoMercyGBC UMETA(DisplayName = "No Mercy GBC"),
};

/** A belt, or none. */
UENUM(BlueprintType)
enum class ENMStoryBelt : uint8
{
	None,
	WorldHeavyweight UMETA(DisplayName = "World Heavyweight"),
	TagTeam UMETA(DisplayName = "Tag Team"),
	Intercontinental,
	European,
	Hardcore,
	LightHeavyweight UMETA(DisplayName = "Light Heavyweight"),
	Womens UMETA(DisplayName = "Women's"),
};

/** A title's champion. */
UENUM(BlueprintType)
enum class ENMStoryChampion : uint8
{
	WorldHeavyweight UMETA(DisplayName = "World Heavyweight"),
	TagTeam UMETA(DisplayName = "Tag Team (first)"),
	Intercontinental,
	European,
	Hardcore,
	LightHeavyweight UMETA(DisplayName = "Light Heavyweight"),
	Womens UMETA(DisplayName = "Women's"),
	TagTeamSecond UMETA(DisplayName = "Tag Team (second)"),
};

/** The chapter's match. */
UENUM(BlueprintType)
enum class ENMStoryMatchType : uint8
{
	Single,
	Tag,
	TripleThreat UMETA(DisplayName = "Triple Threat"),
	Handicap,
	Cage,
	LadderSingle UMETA(DisplayName = "Ladder: Single"),
	LadderTag UMETA(DisplayName = "Ladder: Tag"),
	LadderTripleThreat UMETA(DisplayName = "Ladder: Triple Threat"),
	LadderHandicap UMETA(DisplayName = "Ladder: Handicap"),
	RoyalRumbleList UMETA(DisplayName = "Royal Rumble (a list)"),
	RefereeSingle UMETA(DisplayName = "Guest Referee: Single"),
	RefereeTripleThreat UMETA(DisplayName = "Guest Referee: Triple Threat"),
	RefereeHandicap UMETA(DisplayName = "Guest Referee: Handicap"),
	RoyalRumbleFour UMETA(DisplayName = "Royal Rumble (four)"),
	SingleRunIns UMETA(DisplayName = "Single With Run-ins"),
	SingleRunInsB UMETA(DisplayName = "Single With Run-ins (B)"),
	HandicapB UMETA(DisplayName = "Handicap (B)"),
	IronmanSingle UMETA(DisplayName = "Ironman: Single"),
	HandicapRunIns UMETA(DisplayName = "Handicap With Run-ins"),
	HandicapRunInsB UMETA(DisplayName = "Handicap With Run-ins (B)"),
};

/** No Mercy's arenas. */
UENUM(BlueprintType)
enum class ENMStoryArena : uint8
{
	Raw UMETA(DisplayName = "RAW is WAR"),
	NoMercy UMETA(DisplayName = "No Mercy"),
	SmackDown,
	KingOfTheRing UMETA(DisplayName = "King of the Ring"),
	SummerSlam,
	SurvivorSeries UMETA(DisplayName = "Survivor Series"),
	RoyalRumble UMETA(DisplayName = "Royal Rumble"),
	WrestleMania,
	Backlash,
	Armageddon,
};

/** Where in the arena. */
UENUM(BlueprintType)
enum class ENMStoryVenue : uint8
{
	Hallway,
	PoolHall UMETA(DisplayName = "Pool Hall"),
	ParkingLot UMETA(DisplayName = "Parking Lot"),
	BoilerRoom UMETA(DisplayName = "Boiler Room"),
	LockerRoom UMETA(DisplayName = "Locker Room"),
	Ring,
	EntranceStage UMETA(DisplayName = "Entrance Stage"),
};

/** Every venue a fight can be in. */
UENUM(BlueprintType)
enum class ENMVenue : uint8
{
	RingRaw UMETA(DisplayName = "Ring: RAW is WAR"),
	RingNoMercy UMETA(DisplayName = "Ring: No Mercy"),
	RingSmackDown UMETA(DisplayName = "Ring: SmackDown"),
	RingKingOfTheRing UMETA(DisplayName = "Ring: King of the Ring"),
	RingSummerSlam UMETA(DisplayName = "Ring: SummerSlam"),
	RingSurvivorSeries UMETA(DisplayName = "Ring: Survivor Series"),
	RingRoyalRumble UMETA(DisplayName = "Ring: Royal Rumble"),
	RingWrestleMania UMETA(DisplayName = "Ring: WrestleMania"),
	RingBacklash UMETA(DisplayName = "Ring: Backlash"),
	RingArmageddon UMETA(DisplayName = "Ring: Armageddon"),
	StageRaw UMETA(DisplayName = "Stage: RAW is WAR"),
	StageNoMercy UMETA(DisplayName = "Stage: No Mercy"),
	StageSmackDown UMETA(DisplayName = "Stage: SmackDown"),
	StageKingOfTheRing UMETA(DisplayName = "Stage: King of the Ring"),
	StageSummerSlam UMETA(DisplayName = "Stage: SummerSlam"),
	StageSurvivorSeries UMETA(DisplayName = "Stage: Survivor Series"),
	StageRoyalRumble UMETA(DisplayName = "Stage: Royal Rumble"),
	StageWrestleMania UMETA(DisplayName = "Stage: WrestleMania"),
	StageBacklash UMETA(DisplayName = "Stage: Backlash"),
	StageArmageddon UMETA(DisplayName = "Stage: Armageddon"),
	Hallway,
	PoolHall UMETA(DisplayName = "Pool Hall"),
	ParkingLot UMETA(DisplayName = "Parking Lot"),
	BoilerRoom UMETA(DisplayName = "Boiler Room"),
	LockerRoom UMETA(DisplayName = "Locker Room"),
};

/** The CPU's level. */
UENUM(BlueprintType)
enum class ENMStoryCpuLevel : uint8
{
	Level1 = 0 UMETA(DisplayName = "Level 1"),
	Level2 = 1 UMETA(DisplayName = "Level 2"),
	Level3 = 2 UMETA(DisplayName = "Level 3"),
	Level4 = 3 UMETA(DisplayName = "Level 4"),
	Level5 = 4 UMETA(DisplayName = "Level 5"),
	Top = 15 UMETA(DisplayName = "Top (No Mercy's 15: plays as level 5)"),
};

/** The story's participants. */
UENUM(BlueprintType)
enum class ENMStoryParticipant : uint8
{
	Player,
	Partner,
	Rival UMETA(ToolTip = "The story's champion"),
	RivalsPartner UMETA(DisplayName = "Rival's Partner"),
	PreviousRival UMETA(DisplayName = "Previous Rival"),
	Extra1 UMETA(DisplayName = "Extra 1"),
	Extra2 UMETA(DisplayName = "Extra 2"),
	Extra3 UMETA(DisplayName = "Extra 3"),
};

/** Who a candidate is. */
UENUM(BlueprintType)
enum class ENMStoryCastWho : uint8
{
	Wrestler UMETA(ToolTip = "A wrestler and his costume"),
	Participant UMETA(ToolTip = "One of the story's participants"),
	Champion UMETA(ToolTip = "A title's default champion: the first of its three who is neither the player nor the partner"),
	RandomPool UMETA(DisplayName = "Random From A Pool", ToolTip = "A free wrestler drawn from one of the story's pools"),
	StageResult UMETA(DisplayName = "From A Stage's Match", ToolTip = "Someone from an earlier stage's match"),
	LinkedToSlot UMETA(DisplayName = "Partner Of A Match Slot", ToolTip = "The Story Partner of whoever is in a match slot"),
};

/** Who of a stage's match. */
UENUM(BlueprintType)
enum class ENMStoryStagePick : uint8
{
	Slot1 UMETA(DisplayName = "Match Slot 1"),
	Slot2 UMETA(DisplayName = "Match Slot 2"),
	Slot3 UMETA(DisplayName = "Match Slot 3"),
	Slot4 UMETA(DisplayName = "Match Slot 4"),
	Winner,
	WinnersPartner UMETA(DisplayName = "Winner's Partner"),
	Loser,
	LosersPartner UMETA(DisplayName = "Loser's Partner"),
};

/** How a match slot starts. */
UENUM(BlueprintType)
enum class ENMStoryStart : uint8
{
	CarriedOver UMETA(DisplayName = "Carried Over", ToolTip = "The player's or the partner's saved condition; anyone else starts fresh"),
	Set UMETA(DisplayName = "Set", ToolTip = "Starts with the health and body parts below"),
};

/** When a run-in comes. */
UENUM(BlueprintType)
enum class ENMStoryRunInWhen : uint8
{
	AtOnce UMETA(DisplayName = "At Once"),
	AfterSeconds UMETA(DisplayName = "After Some Seconds"),
	WhileInVenue UMETA(DisplayName = "While The Fight Is In A Venue"),
	WhileInThisRing UMETA(DisplayName = "While In This Arena's Ring"),
	WhileOnThisStage UMETA(DisplayName = "While On This Arena's Stage"),
};

/** A cast slot's run-in gate. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryRunInGate
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Run-in") ENMStoryRunInWhen When = ENMStoryRunInWhen::AtOnce;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Run-in", meta = (ClampMin = 1, ClampMax = 255, EditCondition = "When == ENMStoryRunInWhen::AfterSeconds", EditConditionHides))
	int32 Seconds = 15;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Run-in", meta = (EditCondition = "When == ENMStoryRunInWhen::WhileInVenue", EditConditionHides))
	ENMVenue Venue = ENMVenue::Hallway;
};

/** A cast slot candidate. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryCandidate
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Candidate") ENMStoryCastWho Who = ENMStoryCastWho::Wrestler;
	/** Nobody: the slot stays empty. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Candidate", meta = (EditCondition = "Who == ENMStoryCastWho::Wrestler", EditConditionHides))
	FNMWrestlerRef Wrestler;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Candidate", meta = (EditCondition = "Who == ENMStoryCastWho::Participant", EditConditionHides))
	ENMStoryParticipant Participant = ENMStoryParticipant::Player;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Candidate", meta = (EditCondition = "Who == ENMStoryCastWho::Champion", EditConditionHides))
	ENMStoryChampion Champion = ENMStoryChampion::WorldHeavyweight;
	/** One of DA_Story's random pools. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Candidate", meta = (GetOptions = "PRJAKI.NMStoryDatabase.GetPoolNames", EditCondition = "Who == ENMStoryCastWho::RandomPool", EditConditionHides))
	FName Pool;
	/** The stage whose result picks this wrestler, from 1 to 10. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Candidate", meta = (ClampMin = 1, ClampMax = 10, EditCondition = "Who == ENMStoryCastWho::StageResult", EditConditionHides))
	int32 Stage = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Candidate", meta = (EditCondition = "Who == ENMStoryCastWho::StageResult", EditConditionHides))
	ENMStoryStagePick StagePick = ENMStoryStagePick::Winner;
	/** The match slot this wrestler is linked to, from 1 to 4. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Candidate", meta = (ClampMin = 1, ClampMax = 4, EditCondition = "Who == ENMStoryCastWho::LinkedToSlot", EditConditionHides))
	int32 MatchSlot = 1;

	bool IsRule() const { return Who != ENMStoryCastWho::Wrestler; }
	int32 Code(const UNMStoryDatabase* Db) const;
	FString Describe() const;
	static FNMStoryCandidate Of(const FNMWrestlerRef& W) { FNMStoryCandidate C; C.Wrestler = W; return C; }
	static FNMStoryCandidate Of(ENMStoryParticipant P) { FNMStoryCandidate C; C.Who = ENMStoryCastWho::Participant; C.Participant = P; return C; }
};

/** One slot of a match or a scene. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryCastSlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cast", meta = (TitleProperty = "Who", ToolTip = "When the first is a rule (a participant, a champion, a pool, a stage's match, a partner), that rule alone finds him. Otherwise the candidates are tried in order and the first who is not the player, the rival (any story but No Mercy GBC) or, in the Tag Team story, the partner or the rival's partner stands here (a rule among them is tried by its No Mercy number, as No Mercy does). Fewer than four that are all passed over leave the slot empty; four that are all passed over give the Fallback.")) TArray<FNMStoryCandidate> Candidates;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cast") FNMStoryCandidate Fallback;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Start") ENMStoryStart Start = ENMStoryStart::CarriedOver;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Start", meta = (ClampMin = 0, ClampMax = 255, EditCondition = "Start == ENMStoryStart::Set", EditConditionHides))
	int32 Health = 255;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Start", meta = (ClampMin = 0, ClampMax = 255, EditCondition = "Start == ENMStoryStart::Set", EditConditionHides))
	int32 BodyParts = 50;
	/** A scene's wrestler: the belt he carries. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scene") ENMStoryBelt Belt = ENMStoryBelt::None;
	/** When the run-in comes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Run-in") FNMStoryRunInGate RunIn;

	int32 Code(int32 K, const UNMStoryDatabase* Db) const { return Candidates.IsValidIndex(K) ? Candidates[K].Code(Db) : 0; }
	int32 FallbackCode(const UNMStoryDatabase* Db) const { return Fallback.Code(Db); }
	FString Describe() const;
};

/** One of the chapter's rules. */
UENUM(BlueprintType)
enum class ENMStoryTimeLimit : uint8
{
	Min5 UMETA(DisplayName = "5 Minutes"),
	Min10 UMETA(DisplayName = "10 Minutes"),
	Min15 UMETA(DisplayName = "15 Minutes"),
	Min30 UMETA(DisplayName = "30 Minutes"),
	Min60 UMETA(DisplayName = "60 Minutes"),
	None UMETA(DisplayName = "No Limit"),
};

UENUM(BlueprintType)
enum class ENMStoryCountOut : uint8
{
	Count10 UMETA(DisplayName = "10 Counts"),
	Count20 UMETA(DisplayName = "20 Counts"),
	FallsCountAnywhere UMETA(DisplayName = "Falls Count Anywhere"),
	Off UMETA(DisplayName = "No"),
};

UENUM(BlueprintType)
enum class ENMStoryBloodshed : uint8
{
	Yes,
	FirstBlood UMETA(DisplayName = "First Blood (No, in a ladder or cage match)"),
	No,
};

UENUM(BlueprintType)
enum class ENMStoryTagHelp : uint8
{
	Sec5 UMETA(DisplayName = "5 Seconds"),
	Sec10 UMETA(DisplayName = "10 Seconds"),
	Sec20 UMETA(DisplayName = "20 Seconds"),
	Sec30 UMETA(DisplayName = "30 Seconds"),
	Sec60 UMETA(DisplayName = "60 Seconds"),
	NoTag UMETA(DisplayName = "No Tag"),
};

/** The chapter match's rules. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryRules
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", DisplayName = "Time Limit") ENMStoryTimeLimit TimeLimit = ENMStoryTimeLimit::None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", DisplayName = "Count Out") ENMStoryCountOut CountOut = ENMStoryCountOut::Count20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules") bool bPinfall = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules") bool bSubmission = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", DisplayName = "TKO") bool bTKO = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", DisplayName = "Rope Break") bool bRopeBreak = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", DisplayName = "DQ") bool bDQ = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules") ENMStoryBloodshed Bloodshed = ENMStoryBloodshed::Yes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules") bool bInterference = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", DisplayName = "Tag Help") ENMStoryTagHelp TagHelp = ENMStoryTagHelp::Sec5;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", DisplayName = "Time Count") bool bTimeCount = true;

	void ToRecord(ENMStoryMatchType Type, uint8 Out[12]) const;
	static FNMStoryRules FromRecord(const uint8 Bytes[12]);
	FString Describe() const;
};

/** The chapter's match. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryMatch
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match") ENMStoryMatchType Type = ENMStoryMatchType::Single;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match") ENMStoryArena Arena = ENMStoryArena::Raw;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match") ENMStoryVenue Venue = ENMStoryVenue::Ring;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", DisplayName = "Doors Closed", meta = (ToolTip = "The doors are drawn closed.")) bool bDoorsClosed = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", DisplayName = "CPU Level") ENMStoryCpuLevel CpuLevel = ENMStoryCpuLevel::Level2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", DisplayName = "Title On The Line") ENMStoryBelt TitleOnTheLine = ENMStoryBelt::None;
	/** Off: the rival keeps the title whoever wins. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", DisplayName = "Title Changes Hands", meta = (ToolTip = "Off: the rival keeps the title whoever wins.")) bool bTitleChangesHands = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match") bool bEntrances = true;
	/** Damage carries on to the next match. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", DisplayName = "Damage Carries Over") bool bDamageCarriesOver = false;
	/** Skip the match for this scene choice. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", DisplayName = "Skip When The Choice Is", meta = (ClampMin = 0, ClampMax = 4))
	int32 SkipWhenChoice = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match") FNMStoryRules Rules;
	/** The slots, in order. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match") TArray<FNMStoryCastSlot> Cast;
	/** A Royal Rumble's list. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", meta = (GetOptions = "PRJAKI.NMStoryDatabase.GetRumbleListNames", EditCondition = "Type == ENMStoryMatchType::RoyalRumbleList", EditConditionHides))
	FName RumbleList;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Retries", meta = (ClampMin = 0, ClampMax = 15)) int32 Continues = 0;
	/** Prize cut per retry. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Retries", DisplayName = "Prize Cut Per Retry (%)", meta = (ClampMin = 0, ClampMax = 150))
	int32 PrizeCutPercent = 0;

	int32 SkipChoice() const { return SkipWhenChoice >= 1 && SkipWhenChoice <= 4 ? SkipWhenChoice - 1 : -1; }
	int32 ByteA() const { return (int32(Arena) & 0xF) | (int32(Venue) & 7) << 4 | (bDoorsClosed ? 0x80 : 0); }
	FString Describe() const;
};

/** A graph node. */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced, CollapseCategories)
class PRJAKI_API UNMStoryNode : public UObject
{
	GENERATED_BODY()

public:
	virtual FString Describe() const { return FString(); }
	UNMStoryGraph* GetGraph() const;
};

UENUM(BlueprintType)
enum class ENMStoryStartSide : uint8
{
	Challenger,
	DefendingChampion UMETA(DisplayName = "Defending Champion"),
};

/** Where a new story starts. */
UCLASS(meta = (DisplayName = "Start"))
class PRJAKI_API UNMStoryStartNode : public UNMStoryNode
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Start") ENMStoryStartSide Side = ENMStoryStartSide::Challenger;
	/** The first chapter. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Start") TObjectPtr<class UNMStoryChapterNode> Next;
	virtual FString Describe() const override;
};

class UNMStoryOutcomeNode;

/** A chapter: its card, scene, match and outcomes. */
UCLASS(meta = (DisplayName = "Chapter"))
class PRJAKI_API UNMStoryChapterNode : public UNMStoryNode
{
	GENERATED_BODY()

public:
	/** The chapter's number in saves. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chapter", DisplayName = "Save Number") int32 Number = 0;
	/** 1..10: the stage on the story map. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chapter", meta = (ClampMin = 1, ClampMax = 10)) int32 Stage = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chapter") FText Title;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chapter", meta = (MultiLine = true)) FText Description;
	/** The chapter's title card. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chapter") TSoftObjectPtr<UTexture2D> Card;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chapter", DisplayName = "Pre-match Scene") TObjectPtr<UNMStoryScene> PreScene;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chapter", meta = (ShowOnlyInnerProperties)) FNMStoryMatch Match;
	/** The outcomes, in the order they are tried. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chapter") TArray<TObjectPtr<UNMStoryOutcomeNode>> Outcomes;

	virtual FString Describe() const override;
};

/** An outcome's condition. */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced, CollapseCategories, meta = (ToolTip = "One of an outcome's conditions: a test of how the match went."))
class PRJAKI_API UNMStoryCondition : public UObject
{
	GENERATED_BODY()

public:
	virtual uint32 Word() const { return 0; }
	virtual FString Describe() const { return FString(); }
};

UENUM(BlueprintType)
enum class ENMStoryResult : uint8
{
	PlayerWon UMETA(DisplayName = "The Player's Side Won"),
	PlayerLost UMETA(DisplayName = "The Player's Side Lost"),
	PlayerDidNotLose UMETA(DisplayName = "The Player's Side Did Not Lose"),
	RivalDidNotLose UMETA(DisplayName = "The Rival's Side Did Not Lose"),
	RivalLostByCountOutOrDQ UMETA(DisplayName = "The Rival's Side Lost By Count-out Or DQ"),
};

UCLASS(meta = (DisplayName = "Match Result"))
class PRJAKI_API UNMStoryCondResult : public UNMStoryCondition
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Condition") ENMStoryResult Result = ENMStoryResult::PlayerWon;
	virtual uint32 Word() const override;
	virtual FString Describe() const override;
};

UENUM(BlueprintType)
enum class ENMStoryMatchTime : uint8
{
	Under3 UMETA(DisplayName = "Over Before Minute 3"),
	Under5 UMETA(DisplayName = "Over Before Minute 5"),
};

UCLASS(meta = (DisplayName = "Match Time"))
class PRJAKI_API UNMStoryCondTime : public UNMStoryCondition
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Condition") ENMStoryMatchTime Time = ENMStoryMatchTime::Under3;
	virtual uint32 Word() const override;
	virtual FString Describe() const override;
};

UENUM(BlueprintType)
enum class ENMStoryPlacing : uint8
{
	Slot1Won UMETA(DisplayName = "Match Slot 1 Won"),
	Better13 UMETA(DisplayName = "Royal Rumble Placing Better Than 13"),
	Better16 UMETA(DisplayName = "Royal Rumble Placing Better Than 16"),
	Better25 UMETA(DisplayName = "Royal Rumble Placing Better Than 25"),
};

UCLASS(meta = (DisplayName = "Placing"))
class PRJAKI_API UNMStoryCondPlacing : public UNMStoryCondition
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Condition") ENMStoryPlacing Placing = ENMStoryPlacing::Better13;
	virtual uint32 Word() const override;
	virtual FString Describe() const override;
};

UENUM(BlueprintType)
enum class ENMStoryHitsKind : uint8
{
	Hits,
	WeaponHits UMETA(DisplayName = "Weapon Hits"),
};

UENUM(BlueprintType)
enum class ENMStoryHitsOver : uint8
{
	Least UMETA(DisplayName = "On The Least Hit Loser"),
	Sum UMETA(DisplayName = "Summed Over The Losers"),
};

UENUM(BlueprintType)
enum class ENMStoryHitsCount : uint8
{
	None UMETA(DisplayName = "None"),
	Some UMETA(DisplayName = "At Least One"),
	FiveOrMore UMETA(DisplayName = "5 Or More"),
	TenOrMore UMETA(DisplayName = "10 Or More"),
};

UCLASS(meta = (ToolTip = "The hits the player landed on the losers. \"Hits, On The Least Hit Loser, None\" is never tested.", DisplayName = "Hits"))
class PRJAKI_API UNMStoryCondHits : public UNMStoryCondition
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Condition") ENMStoryHitsKind Kind = ENMStoryHitsKind::Hits;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Condition") ENMStoryHitsOver Over = ENMStoryHitsOver::Least;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Condition") ENMStoryHitsCount Count = ENMStoryHitsCount::Some;
	virtual uint32 Word() const override;
	virtual FString Describe() const override;
};

UCLASS(meta = (DisplayName = "Scene Choice"))
class PRJAKI_API UNMStoryCondChoice : public UNMStoryCondition
{
	GENERATED_BODY()
public:
	/** 1..4: the pre-match scene's answer. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Condition", meta = (ClampMin = 1, ClampMax = 4)) int32 Choice = 1;
	virtual uint32 Word() const override;
	virtual FString Describe() const override;
};

UENUM(BlueprintType)
enum class ENMStoryFact : uint8
{
	Slot1Won UMETA(DisplayName = "Match Slot 1 Won"),
	Slot1Lost UMETA(DisplayName = "Match Slot 1 Lost"),
	Slot2Won UMETA(DisplayName = "Match Slot 2 Won"),
	Slot3Won UMETA(DisplayName = "Match Slot 3 Won"),
	Slot3Lost UMETA(DisplayName = "Match Slot 3 Lost"),
	LoserBled UMETA(DisplayName = "A Loser Was Bleeding"),
	AnnounceTableBroke UMETA(DisplayName = "The Announce Table Broke"),
	EndedInBoilerRoom UMETA(DisplayName = "It Ended In The Boiler Room"),
	Pinfall UMETA(DisplayName = "It Ended By Pinfall"),
	Completed UMETA(DisplayName = "The Title's Story Is 100 % Seen"),
	NotCompleted UMETA(DisplayName = "The Title's Story Is Not 100 % Seen"),
};

UCLASS(meta = (DisplayName = "Match Fact"))
class PRJAKI_API UNMStoryCondFact : public UNMStoryCondition
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Condition") ENMStoryFact Fact = ENMStoryFact::Pinfall;
	virtual uint32 Word() const override;
	virtual FString Describe() const override;
};

/** What a won outcome unlocks. */
UENUM(BlueprintType)
enum class ENMStoryUnlock : uint8
{
	Nothing,
	Wrestler,
	Belt UMETA(DisplayName = "A Belt In The BELT Tab"),
};

UCLASS(meta = (ToolTip = "An outcome of a chapter: taken when all its conditions hold; the one without conditions is Otherwise.", DisplayName = "Outcome"))
class PRJAKI_API UNMStoryOutcomeNode : public UNMStoryNode
{
	GENERATED_BODY()

public:
	/** All must hold; none = Otherwise. */
	UPROPERTY(Instanced, EditAnywhere, BlueprintReadOnly, Category = "Outcome") TArray<TObjectPtr<UNMStoryCondition>> Conditions;
	/** WF$ won. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Outcome", meta = (ClampMin = 0)) int32 Prize = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Outcome") ENMStoryUnlock Unlock = ENMStoryUnlock::Nothing;
	/** A wrestler to unlock. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Outcome", meta = (EditCondition = "Unlock == ENMStoryUnlock::Wrestler", EditConditionHides))
	TSoftObjectPtr<UNMWrestlerData> UnlockWrestler;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Outcome", meta = (EditCondition = "Unlock == ENMStoryUnlock::Belt", EditConditionHides))
	ENMStoryTitle UnlockBelt = ENMStoryTitle::WorldHeavyweight;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Outcome", DisplayName = "Post-match Scene") TObjectPtr<UNMStoryScene> PostScene;
	/** The next chapter, or an End. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Outcome") TObjectPtr<UNMStoryNode> Next;

	bool IsOtherwise() const { return Conditions.Num() == 0; }
	uint32 Word() const;
	int32 UnlockBit() const;
	virtual FString Describe() const override;
};

UENUM(BlueprintType)
enum class ENMStoryEnd : uint8
{
	TitleWon UMETA(DisplayName = "Title Won"),
	MissionFailed UMETA(DisplayName = "Mission Failed", ToolTip = "Retry (while continues are left) or Game Over"),
};

UCLASS(meta = (DisplayName = "End"))
class PRJAKI_API UNMStoryEndNode : public UNMStoryNode
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "End") ENMStoryEnd End = ENMStoryEnd::TitleWon;
	virtual FString Describe() const override;
};

/** One title's story. */
UCLASS(BlueprintType)
class PRJAKI_API UNMStoryGraph : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") ENMStoryTitle Title = ENMStoryTitle::WorldHeavyweight;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FText Name;
	/** Default champions. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story", DisplayName = "Default Champions", meta = (ToolTip = "The title's default champions: the first who is neither the player nor the partner holds it when the save has nobody.")) TArray<FNMWrestlerRef> DefaultChampions;
	/** Second holders' defaults. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story", DisplayName = "Default Champions (Second Holder)") TArray<FNMWrestlerRef> DefaultSecondChampions;
	/** Every node. */
	UPROPERTY(Instanced, VisibleAnywhere, BlueprintReadOnly, Category = "Story") TArray<TObjectPtr<UNMStoryNode>> Nodes;

#if WITH_EDITORONLY_DATA
	/** The editor's graph. */
	UPROPERTY() TObjectPtr<class UEdGraph> EdGraph;
#endif

	const UNMStoryStartNode* FindStart(ENMStoryStartSide Side) const;
	TArray<const UNMStoryChapterNode*> Chapters() const;
	int32 PathIndex(int32 Chapter) const;
	int32 ChapterAt(int32 Stage, int32 Index) const;
	int32 StageSize(int32 Stage) const;
};

UCLASS(BlueprintType, meta = (ToolTip = "A scene of the story: its Level Sequence and its cast."))
class PRJAKI_API UNMStoryScene : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** The scene's number. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Scene") int32 Number = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scene") TSoftObjectPtr<ULevelSequence> Sequence;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scene") TArray<FNMStoryCastSlot> Cast;
	/** A one-line summary. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scene") FString Summary;
};

USTRUCT(BlueprintType, meta = (ToolTip = "A named pool of wrestlers a cast slot draws from."))
struct PRJAKI_API FNMStoryPool
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pool") FName Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pool") TArray<FNMWrestlerRef> Wrestlers;
};

UENUM(BlueprintType)
enum class ENMStoryRumbleWho : uint8
{
	Wrestler,
	Rival UMETA(ToolTip = "The story's rival, at the CPU's level 3"),
};

USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryRumbleEntrant
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrant") ENMStoryRumbleWho Who = ENMStoryRumbleWho::Wrestler;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrant", meta = (EditCondition = "Who == ENMStoryRumbleWho::Wrestler", EditConditionHides))
	FNMWrestlerRef Wrestler;
	/** Level 1..4. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrant", DisplayName = "CPU Level", meta = (EditCondition = "Who == ENMStoryRumbleWho::Wrestler", EditConditionHides))
	ENMStoryCpuLevel CpuLevel = ENMStoryCpuLevel::Level1;
	int32 Word() const;
};

USTRUCT(BlueprintType, meta = (ToolTip = "A Royal Rumble's entrants after the player (the player is always first)."))
struct PRJAKI_API FNMStoryRumbleList
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "List") FName Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "List") TArray<FNMStoryRumbleEntrant> Entrants;
};

USTRUCT(BlueprintType, meta = (ToolTip = "A match type: how many wrestlers it takes."))
struct PRJAKI_API FNMStoryMatchTypeInfo
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match") ENMStoryMatchType Type = ENMStoryMatchType::Single;
	/** How many the match casts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match") int32 Entrants = 2;
};

USTRUCT(BlueprintType, meta = (ToolTip = "A winner's scene after the match: who it is for, the scene, its music and its cast."))
struct PRJAKI_API FNMWinnerScene
{
	GENERATED_BODY()

	/** Who it plays for. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Winner") TArray<TSoftObjectPtr<UNMWrestlerData>> Winners;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Winner") TObjectPtr<UNMStoryScene> Scene;
	/** The scene's music. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Winner") TSoftObjectPtr<UNMMusicTrack> Music;
	/** The cast; none: the winner alone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Winner") TArray<FNMWrestlerRef> Cast;
	/** The theme is cut as the scene starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Winner", DisplayName = "Cuts The Theme") bool bCutsTheme = false;

	int32 MusicId() const;
};

/** The root of the story data (DA_Story). */
UCLASS(BlueprintType)
class PRJAKI_API UNMStoryDatabase : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** The eight stories, in title order. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stories") TArray<TObjectPtr<UNMStoryGraph>> Titles;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cast", meta = (TitleProperty = "Name")) TArray<FNMStoryPool> Pools;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cast", meta = (TitleProperty = "Name")) TArray<FNMStoryRumbleList> RumbleLists;
	/** The partner for anyone with no Story Partner. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cast", DisplayName = "Unlinked Partner", meta = (ToolTip = "Whoever has no Story Partner is linked to this one, or, when he is already in the match, to Unlinked Partner (In Use).")) FNMWrestlerRef UnlinkedPartner;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cast", DisplayName = "Unlinked Partner (In Use)") FNMWrestlerRef UnlinkedPartnerInUse;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match", meta = (TitleProperty = "Type")) TArray<FNMStoryMatchTypeInfo> MatchTypes;
	/** Every scene the stories play. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scenes") TArray<TObjectPtr<UNMStoryScene>> Scenes;
	/** The first that names the winner plays. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scenes", meta = (TitleProperty = "Scene")) TArray<FNMWinnerScene> WinnerScenes;

	static constexpr const TCHAR* Path = NMPaths::StoryData;
	static UNMStoryDatabase* Get();

	const UNMStoryGraph* GetTitle(int32 Title) const { return Titles.IsValidIndex(Title) ? Titles[Title].Get() : nullptr; }
	const UNMStoryChapterNode* FindChapter(int32 Chapter) const;
	int32 TitleStageOf(int32 Chapter) const;
	int32 TitleOf(int32 Chapter) const;
	int32 NumChapters() const;
	int32 EntrantsOf(ENMStoryMatchType Type) const;
	int32 PoolIndex(FName Name) const;
	int32 RumbleListIndex(FName Name) const;
	const UNMStoryScene* FindScene(int32 Number) const;
	const FNMWinnerScene* FindWinnerScene(int32 WrestlerId) const;
	static int32 StoryPartnerOf(int32 Packed);

	UFUNCTION() static TArray<FString> GetPoolNames();
	UFUNCTION() static TArray<FString> GetRumbleListNames();

	void RebuildIndex() const;

	virtual void PostLoad() override;

private:
	mutable TMap<int32, const UNMStoryChapterNode*> ChapterIndex;
	mutable TMap<int32, int32> ChapterTitle;
	mutable TMap<int32, const UNMStoryScene*> SceneIndex;
	mutable bool bIndexed = false;
};
