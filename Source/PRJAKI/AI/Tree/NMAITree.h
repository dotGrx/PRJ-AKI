// The CPU's decisions as Behavior Trees, run by FNMAITreeRunner, not UE's (Docs/PRJAKI_AITrees.md).

#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTCompositeNode.h"
#include "BehaviorTree/BTDecorator.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BehaviorTree/Tasks/BTTask_RunBehavior.h"
#include "Engine/DataAsset.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Core/NMPaths.h"
#include "NMAITree.generated.h"

class FNMAIBrain;
struct FNMAIW;
class UBehaviorTree;

/** The plans the CPU plays (No Mercy's plan handlers). */
UENUM(BlueprintType)
enum class ENMAIPlan : uint8
{
	None = 0x00 UMETA(DisplayName = "None (Decide)"),
	WeakGrapple = 0x01 UMETA(DisplayName = "Weak Grapple"),
	StrongGrapple = 0x02 UMETA(DisplayName = "Strong Grapple"),
	RunningGrapple = 0x03 UMETA(DisplayName = "Running Grapple"),
	RopeRunGrappleFront = 0x04 UMETA(DisplayName = "Rope Run Grapple (in front)"),
	RopeRunGrappleBehind = 0x05 UMETA(DisplayName = "Rope Run Grapple (behind)"),
	Strike = 0x06 UMETA(DisplayName = "Strike"),
	Block = 0x07 UMETA(DisplayName = "Block"),
	Pin = 0x08 UMETA(DisplayName = "Pin"),
	StrongStrike = 0x09 UMETA(DisplayName = "Strong Strike"),
	RunningStrike = 0x0A UMETA(DisplayName = "Running Strike"),
	WalkAwayRunStrikeB = 0x0B UMETA(DisplayName = "Walk Away, Running Strike (B)"),
	WalkAwayRunStrikeAB = 0x0C UMETA(DisplayName = "Walk Away, Running Strike (A+B)"),
	RopeRunStrike = 0x0D UMETA(DisplayName = "Rope Run Strike"),
	RopeRunStrikeB = 0x0E UMETA(DisplayName = "Rope Run Strike (B)"),
	WhipFollowUp = 0x0F UMETA(DisplayName = "Whip Follow-up"),
	CatchRunnerWeak = 0x10 UMETA(DisplayName = "Catch The Runner (weak)"),
	CatchRunnerStrong = 0x11 UMETA(DisplayName = "Catch The Runner (strong)"),
	CatchRunnerSpecial = 0x12 UMETA(DisplayName = "Catch The Runner (special)"),
	PickUp = 0x13 UMETA(DisplayName = "Pick Up"),
	PressRThenResume = 0x14 UMETA(DisplayName = "R, Then Resume"),
	CounterStance = 0x15 UMETA(DisplayName = "Counter Stance"),
	GroundStrikeThenResume = 0x16 UMETA(DisplayName = "Ground Strike, Then Resume"),
	GroundGrapple = 0x17 UMETA(DisplayName = "Ground Grapple"),
	GroundGrapplePinMove = 0x18 UMETA(DisplayName = "Ground Grapple (pin move)"),
	LockUp = 0x19 UMETA(DisplayName = "Lock-up"),
	LockUpMove = 0x1A UMETA(DisplayName = "Lock-up Move"),
	Plan1B = 0x1B UMETA(DisplayName = "Unused"),
	Plan1C = 0x1C UMETA(DisplayName = "Unused"),
	GrappledReversal = 0x1D UMETA(DisplayName = "Grappled: Reversal Try"),
	WhippedRopeGrab = 0x1E UMETA(DisplayName = "Whipped: Rope Grab"),
	EscapeMash = 0x1F UMETA(DisplayName = "Escape / Kick-out Mash"),
	Wait = 0x20 UMETA(DisplayName = "Wait"),
	BackInWalk = 0x21 UMETA(DisplayName = "Back In (walk)"),
	BackInRun = 0x22 UMETA(DisplayName = "Back In (run)"),
	LeaveRing = 0x23 UMETA(DisplayName = "Leave The Ring"),
	GoOutToHim = 0x24 UMETA(DisplayName = "Go Out To Him"),
	ReachUnderRope = 0x25 UMETA(DisplayName = "Reach Under The Rope"),
	StickTauntOnce = 0x26 UMETA(DisplayName = "Stick Taunt"),
	WalkIn = 0x27 UMETA(DisplayName = "Walk In"),
	RunIn = 0x28 UMETA(DisplayName = "Run In"),
	Circle = 0x29 UMETA(DisplayName = "Circle"),
	TimedCounterStance = 0x2A UMETA(DisplayName = "Timed Counter Stance"),
	TimedCounterGrab = 0x2B UMETA(DisplayName = "Timed Counter Grab"),
	RunAway = 0x2C UMETA(DisplayName = "Run Away"),
	WalkAway = 0x2D UMETA(DisplayName = "Walk Away"),
	HoldBlock = 0x2E UMETA(DisplayName = "Hold Block"),
	TimedBlock = 0x2F UMETA(DisplayName = "Timed Block"),
	Approach = 0x30 UMETA(DisplayName = "Approach"),
	Taunt = 0x31 UMETA(DisplayName = "Taunt"),
	SpecialTaunt = 0x32 UMETA(DisplayName = "Special Taunt"),
	BackOffCornerRun = 0x33 UMETA(DisplayName = "Back Off, Corner Run Attack"),
	Plan34 = 0x34 UMETA(DisplayName = "Ground Roll-Over"),
	HunchedMash = 0x35 UMETA(DisplayName = "Hunched Mash"),
	GetUp = 0x36 UMETA(DisplayName = "Get-up"),
	Watch = 0x37 UMETA(DisplayName = "Watch"),
	BackAwayFromCorner = 0x38 UMETA(DisplayName = "Back Away From His Corner"),
	WalkToHisTurnbuckle = 0x39 UMETA(DisplayName = "Walk To His Turnbuckle"),
	RunToHisTurnbuckle = 0x3A UMETA(DisplayName = "Run To His Turnbuckle"),
	BackElbow = 0x3B UMETA(DisplayName = "Back Elbow"),
	TagBackToCorner = 0x3C UMETA(DisplayName = "Tag: Back To My Corner"),
	TagWalkToTag = 0x3D UMETA(DisplayName = "Tag: Walk To Tag"),
	RunDiveOut = 0x3E UMETA(DisplayName = "Run Dive Out (baseball slide)"),
	SideRunDiveA = 0x3F UMETA(DisplayName = "Side Run Dive (A)"),
	SideRunDiveStick = 0x40 UMETA(DisplayName = "Side Run Dive (stick)"),
	ClimbAndDive = 0x41 UMETA(DisplayName = "Climb And Dive"),
	ClimbAndTaunt = 0x42 UMETA(DisplayName = "Climb And Dive (taunt)"),
	ApronSpringboardIn = 0x43 UMETA(DisplayName = "Apron Springboard In"),
	SaveRunIn = 0x44 UMETA(DisplayName = "Save Run-in"),
	LegCatchFollowUp = 0x45 UMETA(DisplayName = "Leg Catch Follow-up"),
	CaughtLegMash = 0x46 UMETA(DisplayName = "Caught Leg Mash"),
	WalkToRingFromAisle = 0x47 UMETA(DisplayName = "Walk To The Ring From The Aisle"),
	WalkToRingsideHalf = 0x48 UMETA(DisplayName = "Walk To My Ringside Half"),
	GroundStrike1 = 0x49 UMETA(DisplayName = "Ground Strike 1"),
	GroundStrike2 = 0x4A UMETA(DisplayName = "Ground Strike 2"),
	GroundStrike3 = 0x4B UMETA(DisplayName = "Ground Strike 3"),
	GroundStrike4 = 0x4C UMETA(DisplayName = "Ground Strike 4"),
	RunGroundStrike1 = 0x4D UMETA(DisplayName = "Running Ground Strike 1"),
	RunGroundStrike2 = 0x4E UMETA(DisplayName = "Running Ground Strike 2"),
	RunGroundStrike3 = 0x4F UMETA(DisplayName = "Running Ground Strike 3"),
	RunGroundStrike4 = 0x50 UMETA(DisplayName = "Running Ground Strike 4"),
	RunGroundStrike5 = 0x51 UMETA(DisplayName = "Running Ground Strike 5"),
	GroundGrappleLying1 = 0x52 UMETA(DisplayName = "Ground Grapple (lying) 1"),
	GroundGrappleLying2 = 0x53 UMETA(DisplayName = "Ground Grapple (lying) 2"),
	GroundGrappleLying3 = 0x54 UMETA(DisplayName = "Ground Grapple (lying) 3"),
	GroundGrappleLying4 = 0x55 UMETA(DisplayName = "Ground Grapple (lying) 4"),
	Sidestep = 0x56 UMETA(DisplayName = "Sidestep"),
	ApronDiveOut = 0x57 UMETA(DisplayName = "Apron Dive Out"),
	ApronRunAttack = 0x58 UMETA(DisplayName = "Apron Run Attack"),
	SpringboardRising = 0x59 UMETA(DisplayName = "Springboard At A Rising Opponent"),
	SpringboardRunner = 0x5A UMETA(DisplayName = "Springboard At A Runner"),
	RopeSpringboardLying = 0x5B UMETA(DisplayName = "Rope Springboard At A Lying Opponent"),
	CornerDiveLying = 0x5C UMETA(DisplayName = "Corner Dive At A Lying Opponent"),
	Plan5D = 0x5D UMETA(DisplayName = "Unused"),
	CornerPull = 0x5E UMETA(DisplayName = "Corner Pull"),
	WeaponRunnerCounter = 0x5F UMETA(DisplayName = "Weapon Runner Counter"),
	GroundGrappleSitting1 = 0x60 UMETA(DisplayName = "Ground Grapple (sitting) 1"),
	GroundGrappleSitting2 = 0x61 UMETA(DisplayName = "Ground Grapple (sitting) 2"),
	GroundGrappleSitting3 = 0x62 UMETA(DisplayName = "Ground Grapple (sitting) 3"),
	GroundGrappleSitting4 = 0x63 UMETA(DisplayName = "Ground Grapple (sitting) 4"),
	HunchedL = 0x64 UMETA(DisplayName = "L At A Hunched Opponent"),
	FetchCrowdWeapon = 0x65 UMETA(DisplayName = "Fetch A Crowd Weapon"),
	TossOutFromLockUp = 0x66 UMETA(DisplayName = "Toss Out From The Lock-up"),
	TossInFromLockUp = 0x67 UMETA(DisplayName = "Toss In From The Lock-up"),
	ShuffleAlongRopes = 0x68 UMETA(DisplayName = "Shuffle Along The Ropes"),
	RunnerAttack1 = 0x69 UMETA(DisplayName = "Running Attack On The Runner 1"),
	RunnerAttack2 = 0x6A UMETA(DisplayName = "Running Attack On The Runner 2"),
	RunnerAttack3 = 0x6B UMETA(DisplayName = "Running Attack On The Runner 3"),
	RunnerAttack4 = 0x6C UMETA(DisplayName = "Running Attack On The Runner 4"),
	RunnerAttack5 = 0x6D UMETA(DisplayName = "Running Attack On The Runner 5"),
	DragToCentre = 0x6E UMETA(DisplayName = "Drag To The Centre"),
	RearLockUpDown = 0x6F UMETA(DisplayName = "Rear Lock-up (C-down)"),
	RearLockUpUp = 0x70 UMETA(DisplayName = "Rear Lock-up (C-up)"),
	CornerTaunt = 0x71 UMETA(DisplayName = "Corner Taunt"),
	Leapfrog = 0x72 UMETA(DisplayName = "Leapfrog"),
	TargetLandingOnApron = 0x73 UMETA(DisplayName = "Target Landing On The Apron"),
	PeoplesElbowRun = 0x74 UMETA(DisplayName = "People's Elbow Run"),
	CornerWhipAttack = 0x75 UMETA(DisplayName = "Corner Whip Attack"),
	TagApronRunToSave = 0x76 UMETA(DisplayName = "Tag: Apron Run To Save"),
	StopRun = 0x77 UMETA(DisplayName = "Stop The Run"),
	SteerAndWhip = 0x78 UMETA(DisplayName = "Steer And Whip"),
	CageRunAtWallClimb = 0x79 UMETA(DisplayName = "Cage: Run At His Wall (climb)"),
	CageRunAtWall = 0x7A UMETA(DisplayName = "Cage: Run At His Wall"),
	CageShake = 0x7B UMETA(DisplayName = "Cage: Shake"),
	CageUp = 0x7C UMETA(DisplayName = "Cage: Up The Wall"),
	CageDown = 0x7D UMETA(DisplayName = "Cage: Down The Wall"),
	CageWait = 0x7E UMETA(DisplayName = "Cage: Wait On The Wall"),
	CageClimb1 = 0x7F UMETA(DisplayName = "Cage: Climb On"),
	CageClimb2 = 0x80 UMETA(DisplayName = "Cage: Climb On (2)"),
	CageClimb3 = 0x81 UMETA(DisplayName = "Cage: Climb On (3)"),
	CageBackDown = 0x82 UMETA(DisplayName = "Cage: Back Down Into The Ring"),
	CageDiveBlock = 0x83 UMETA(DisplayName = "Cage: Dive Block"),
	CageKickDown = 0x84 UMETA(DisplayName = "Cage: Kick Down"),
	LadderFetch = 0x85 UMETA(DisplayName = "Ladder: Fetch"),
	LadderStand = 0x86 UMETA(DisplayName = "Ladder: Stand It"),
	LadderMount = 0x87 UMETA(DisplayName = "Ladder: Mount"),
	LadderClimb = 0x88 UMETA(DisplayName = "Ladder: Climb"),
	Plan89 = 0x89 UMETA(DisplayName = "Unused"),
	LadderAtTop = 0x8A UMETA(DisplayName = "Ladder: At The Top"),
	LadderAttack = 0x8B UMETA(DisplayName = "Ladder: Attack The Ladder"),
	Plan8C = 0x8C UMETA(DisplayName = "Unused"),
	CarryCrowdWeaponIn = 0x8D UMETA(DisplayName = "Carry A Crowd Weapon In"),
	Plan8E = 0x8E UMETA(DisplayName = "Unused"),
	WalkToSidesGrappler = 0x8F UMETA(DisplayName = "Walk To The Side's Grappler"),
	RumbleLastTwo = 0x90 UMETA(DisplayName = "Royal Rumble: Last Two"),
	WallGrab = 0x91 UMETA(DisplayName = "Wall Grab (Def Jam: Fight for NY)"),
};

enum class ENMAIResult : uint8 { True, False, Continue, Break };

/** Where a number a node reads comes from. */
UENUM()
enum class ENMAINumber : uint8
{
	Constant,
	Value UMETA(ToolTip = "A named value of the CPU's world (the spec's VALUES)"),
	Register UMETA(ToolTip = "A number an NM Compute of this tree's call wrote, or a parameter (A0, A1 ...)"),
	Table UMETA(DisplayName = "By Personality", ToolTip = "A row per value of one of the wrestler's personality bytes"),
};

UENUM()
enum class ENMAITableIndex : uint8
{
	Level5 UMETA(DisplayName = "Five Levels (clamp 0..4)"),
	And3 UMETA(DisplayName = "Four Levels (& 3)"),
	Raw UMETA(DisplayName = "The Byte Itself"),
	Div3 UMETA(DisplayName = "Divided By 3"),
	Cap UMETA(DisplayName = "Up To A Cap"),
};

UENUM()
enum class ENMAIPrecision : uint8
{
	F64 UMETA(DisplayName = "double"),
	F32 UMETA(DisplayName = "float"),
	Int UMETA(DisplayName = "integer"),
};

UENUM()
enum class ENMAITrunc : uint8
{
	None,
	I32 UMETA(DisplayName = "int32"),
	I16 UMETA(DisplayName = "int16"),
};

/** Personality traits a by-personality table reads. */
UENUM()
enum class ENMAIPersonality : uint8
{
	CrowdWeapons = 6 UMETA(DisplayName = "Crowd Weapons"),
	Reversals = 0x15,
	WhipEvasion = 0x18 UMETA(DisplayName = "Whip Evasion"),
	StyleVsHunchedFresh = 0x19 UMETA(DisplayName = "Style Against A Hunched Opponent (Fresh)"),
	StyleVsHunchedWorn = 0x1A UMETA(DisplayName = "Style Against A Hunched Opponent (Worn)"),
	StyleVsDownedFresh = 0x1E UMETA(DisplayName = "Style Against A Downed Opponent (Fresh)"),
	StyleVsDownedWorn = 0x1F UMETA(DisplayName = "Style Against A Downed Opponent (Worn)"),
	StrikeGrappleMix = 0x22 UMETA(DisplayName = "Strike And Grapple Mix"),
	StrikeDefence = 0x23 UMETA(DisplayName = "Strike Defence"),
	GrappleDefence = 0x24 UMETA(DisplayName = "Grapple Defence"),
	Aggression = 0x25,
	RingsideStyle = 0x26 UMETA(DisplayName = "Ringside Style"),
	Taunting = 0x27,
};

/** A number a node reads. */
USTRUCT()
struct PRJAKI_API FNMAINumber
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Number") ENMAINumber Kind = ENMAINumber::Constant;
	UPROPERTY(EditAnywhere, Category = "Number", meta = (EditCondition = "Kind == ENMAINumber::Constant", EditConditionHides)) double Constant = 0.0;
	UPROPERTY(EditAnywhere, Category = "Number", meta = (GetOptions = "PRJAKI.NMAITreeLibrary.GetValueNames", EditCondition = "Kind == ENMAINumber::Value", EditConditionHides))
	FName Value;
	/** The value's arguments. */
	UPROPERTY(EditAnywhere, Category = "Number", meta = (EditCondition = "Kind == ENMAINumber::Value", EditConditionHides)) int32 Arg = 0;
	UPROPERTY(EditAnywhere, Category = "Number", meta = (EditCondition = "Kind == ENMAINumber::Value", EditConditionHides)) int32 Arg2 = 0;
	UPROPERTY(EditAnywhere, Category = "Number", meta = (EditCondition = "Kind == ENMAINumber::Register", EditConditionHides)) FName Register;
	/** The trait whose setting picks the row. */
	UPROPERTY(EditAnywhere, Category = "Number", meta = (DisplayName = "Personality", EditCondition = "Kind == ENMAINumber::Table", EditConditionHides))
	ENMAIPersonality Param = ENMAIPersonality::Aggression;
	UPROPERTY(EditAnywhere, Category = "Number", meta = (EditCondition = "Kind == ENMAINumber::Table", EditConditionHides)) ENMAITableIndex Index = ENMAITableIndex::Level5;
	UPROPERTY(EditAnywhere, Category = "Number", meta = (EditCondition = "Kind == ENMAINumber::Table && Index == ENMAITableIndex::Cap", EditConditionHides)) int32 Cap = 0;
	UPROPERTY(EditAnywhere, Category = "Number", meta = (EditCondition = "Kind == ENMAINumber::Table", EditConditionHides)) TArray<double> Rows;
	/** Rows rounded to float, as the original table. */
	UPROPERTY(EditAnywhere, Category = "Number", meta = (EditCondition = "Kind == ENMAINumber::Table", EditConditionHides)) bool bFloatRows = false;
	/** The table's title in the editor. */
	UPROPERTY(EditAnywhere, Category = "Number", meta = (EditCondition = "Kind == ENMAINumber::Table", EditConditionHides)) FString Label;
	UPROPERTY() FString TableName;

	FString Describe(int32 Set = -1) const;
};

/** A condition inside an NM Compute step. */
USTRUCT()
struct PRJAKI_API FNMAICondition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Condition") bool bUsed = false;
	/** A fact's name; empty tests Left Op Right. */
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (GetOptions = "PRJAKI.NMAITreeLibrary.GetFactNames")) FName Fact;
	UPROPERTY(EditAnywhere, Category = "Condition") TArray<int32> Args;
	UPROPERTY(EditAnywhere, Category = "Condition") FNMAINumber Left;
	UPROPERTY(EditAnywhere, Category = "Condition") FString Op;
	UPROPERTY(EditAnywhere, Category = "Condition") FNMAINumber Right;
	UPROPERTY(EditAnywhere, Category = "Condition") TArray<int32> List;
	UPROPERTY(EditAnywhere, Category = "Condition") bool bNot = false;

	FString Describe() const;
};

USTRUCT()
struct PRJAKI_API FNMAIComputeStep
{
	GENERATED_BODY()

	/** set, mul, add, sub, div, min, max, mod, and. */
	UPROPERTY(EditAnywhere, Category = "Step") FString Op = TEXT("set");
	UPROPERTY(EditAnywhere, Category = "Step") FNMAINumber Operand;
	/** Only when this holds. */
	UPROPERTY(EditAnywhere, Category = "Step") FNMAICondition Only;
	UPROPERTY(EditAnywhere, Category = "Step") ENMAIPrecision Precision = ENMAIPrecision::F64;
	UPROPERTY(EditAnywhere, Category = "Step") ENMAITrunc Trunc = ENMAITrunc::None;
};

USTRUCT()
struct PRJAKI_API FNMAIPlanRow
{
	GENERATED_BODY()

	/** Taken when the 0..999 draw is at most this. */
	UPROPERTY(EditAnywhere, Category = "Row") int32 PerMille = 1000;
	UPROPERTY(EditAnywhere, Category = "Row") ENMAIPlan Plan = ENMAIPlan::Wait;
};

struct PRJAKI_API FNMAITreeContext
{
	FNMAIBrain& Brain;
	int32 Body = -1;
	TArray<TMap<FName, double>, TInlineAllocator<8>> Frames;
	TArray<FString>* Trace = nullptr;

	explicit FNMAITreeContext(FNMAIBrain& InBrain) : Brain(InBrain) {}
	double Number(const FNMAINumber& N);
	bool Test(const FNMAINumber& L, const FString& Op, const FNMAINumber& R, const TArray<int32>& List);
	void Note(const FString& S) { if (Trace && Trace->Num() < 96) { Trace->Add(S); } }
};

/** NM Steps: the children in order until one returns; a tree's root. */
UCLASS(meta = (DisplayName = "NM Steps"))
class PRJAKI_API UNMBTComposite_Steps : public UBTCompositeNode
{
	GENERATED_BODY()

public:
	UNMBTComposite_Steps();
	/** Root: the return value when the steps run out. */
	UPROPERTY(EditAnywhere, Category = "NM") bool bEndValue = true;
	/** Root: the tree's name in the editor. */
	UPROPERTY(EditAnywhere, Category = "NM") FString Title;
	/** Root: parameter names, in the callers' order. */
	UPROPERTY(EditAnywhere, Category = "NM") TArray<FName> Params;
	UPROPERTY(EditAnywhere, Category = "NM", meta = (MultiLine = true)) FString Doc;
	/** Build stamp; PRJAKI_AI_FORCE=1 rebuilds an edited tree. */
	UPROPERTY() FString BuildStamp;
	virtual int32 GetNextChildHandler(struct FBehaviorTreeSearchData& SearchData, int32 PrevChild, EBTNodeResult::Type LastResult) const override;
	virtual FString GetStaticDescription() const override;
};

/** NM Each Body: the children for each match record, until one returns. */
UCLASS(meta = (DisplayName = "NM Each Body"))
class PRJAKI_API UNMBTComposite_EachBody : public UBTCompositeNode
{
	GENERATED_BODY()

public:
	UNMBTComposite_EachBody();
	/** How many records (0: the match's whole table). */
	UPROPERTY(EditAnywhere, Category = "NM") int32 Count = 0;
	virtual int32 GetNextChildHandler(struct FBehaviorTreeSearchData& SearchData, int32 PrevChild, EBTNodeResult::Type LastResult) const override;
	virtual FString GetStaticDescription() const override;
};

/** NM With Body: the children with one record as the body. */
UCLASS(meta = (DisplayName = "NM With Body"))
class PRJAKI_API UNMBTComposite_WithBody : public UBTCompositeNode
{
	GENERATED_BODY()

public:
	UNMBTComposite_WithBody();
	UPROPERTY(EditAnywhere, Category = "NM") FNMAINumber Body;
	virtual int32 GetNextChildHandler(struct FBehaviorTreeSearchData& SearchData, int32 PrevChild, EBTNodeResult::Type LastResult) const override;
	virtual FString GetStaticDescription() const override;
};

namespace NMAIVocab
{
	inline FString ClassTitle(const UClass* Class)
	{
#if WITH_EDITOR
		return Class->GetDisplayNameText().ToString();
#else
		return Class->GetName();
#endif
	}
}

UCLASS(Abstract)
class PRJAKI_API UNMBTDecorator_Base : public UBTDecorator
{
	GENERATED_BODY()

public:
	UNMBTDecorator_Base();
	virtual bool NMCheck(FNMAITreeContext& Ctx) const { return true; }
	virtual FString AutoTitle() const { return NMAIVocab::ClassTitle(GetClass()); }
	/** Title follows the fields until typed by hand. */
	UPROPERTY() bool bAutoTitle = true;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& E) override;
#endif
	bool Holds(FNMAITreeContext& Ctx) const { return NMCheck(Ctx) != IsInversed(); }
	void NMSetInversed(bool b) { SetIsInversed(b); }
protected:
	virtual bool CalculateRawConditionValue(class UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) const override { return true; }
};

/** NM Test: compares a number with a number, bits or a list. */
UCLASS(meta = (DisplayName = "NM Test"))
class PRJAKI_API UNMBTDecorator_Test : public UNMBTDecorator_Base
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "NM") FNMAINumber Left;
	/** < <= == != >= > any none in */
	UPROPERTY(EditAnywhere, Category = "NM") FString Op = TEXT(">=");
	UPROPERTY(EditAnywhere, Category = "NM") FNMAINumber Right;
	/** For "in". */
	UPROPERTY(EditAnywhere, Category = "NM") TArray<int32> List;
	virtual bool NMCheck(FNMAITreeContext& Ctx) const override;
	virtual FString AutoTitle() const override;
	virtual FString GetStaticDescription() const override;
};

/** NM Fact: a named predicate; no draw, nothing changed. */
UCLASS(meta = (DisplayName = "NM Fact"))
class PRJAKI_API UNMBTDecorator_Fact : public UNMBTDecorator_Base
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "NM", meta = (GetOptions = "PRJAKI.NMAITreeLibrary.GetFactNames")) FName Fact;
	UPROPERTY(EditAnywhere, Category = "NM") TArray<int32> Args;
	virtual bool NMCheck(FNMAITreeContext& Ctx) const override;
	virtual FString AutoTitle() const override;
	virtual FString GetStaticDescription() const override;
};

/** NM Chance: a 0..999 roll at most Base (x Multiplier). */
UCLASS(meta = (DisplayName = "NM Chance"))
class PRJAKI_API UNMBTDecorator_Chance : public UNMBTDecorator_Base
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "NM") FNMAINumber Base;
	UPROPERTY(EditAnywhere, Category = "NM") bool bMultiply = false;
	UPROPERTY(EditAnywhere, Category = "NM", meta = (EditCondition = "bMultiply")) FNMAINumber Multiplier;
	UPROPERTY(EditAnywhere, Category = "NM") ENMAIPrecision Precision = ENMAIPrecision::F64;
	UPROPERTY(EditAnywhere, Category = "NM") ENMAITrunc Trunc = ENMAITrunc::I32;
	virtual bool NMCheck(FNMAITreeContext& Ctx) const override;
	virtual FString AutoTitle() const override;
	virtual FString GetStaticDescription() const override;
};

/** NM Asks: another tree as a condition; holds when it answers true. */
UCLASS(meta = (DisplayName = "NM Asks"))
class PRJAKI_API UNMBTDecorator_Ask : public UNMBTDecorator_Base
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "NM") TObjectPtr<UBehaviorTree> Tree;
	/** Its parameters (A0, A1 ... there). */
	UPROPERTY(EditAnywhere, Category = "NM") TArray<FNMAINumber> Args;
	virtual bool NMCheck(FNMAITreeContext& Ctx) const override;
	virtual FString AutoTitle() const override;
	virtual FString GetStaticDescription() const override;
};

/** NM Else: runs only if no earlier step of its chain ran. */
UCLASS(meta = (DisplayName = "NM Else"))
class PRJAKI_API UNMBTDecorator_Else : public UNMBTDecorator_Base
{
	GENERATED_BODY()

public:
	virtual FString AutoTitle() const override { return TEXT("Otherwise"); }
	virtual FString GetStaticDescription() const override { return TEXT("only when the steps before it in this chain did not run"); }
};

UENUM()
enum class ENMAIThen : uint8
{
	Return UMETA(ToolTip = "Return true"),
	ReturnTrue UMETA(DisplayName = "Return True"),
	ReturnFalse UMETA(DisplayName = "Return False"),
	Continue UMETA(ToolTip = "Go on with the next step"),
};

UCLASS(Abstract)
class PRJAKI_API UNMBTTask_Base : public UBTTaskNode
{
	GENERATED_BODY()

public:
	virtual ENMAIResult NMRun(FNMAITreeContext& Ctx) const { return ENMAIResult::Continue; }
	virtual FString AutoTitle() const { return NMAIVocab::ClassTitle(GetClass()); }
	UPROPERTY() bool bAutoTitle = true;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& E) override;
#endif
	static ENMAIResult Then(ENMAIThen T);
	static FString ThenText(ENMAIThen T);
protected:
	virtual EBTNodeResult::Type ExecuteTask(class UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override { return EBTNodeResult::Succeeded; }
};

UENUM()
enum class ENMAIPlanMode : uint8
{
	Set UMETA(ToolTip = "Start the plan from its first step"),
	Keep UMETA(DisplayName = "Unless Already", ToolTip = "Start it only when it is not the plan already"),
	Mark UMETA(DisplayName = "Marked", ToolTip = "Start it and mark it as chosen this way"),
	WithArg UMETA(DisplayName = "With Argument", ToolTip = "Start it with an argument (a direction, a move)"),
};

/** NM Set Plan: sets the next plan. */
UCLASS(meta = (DisplayName = "NM Set Plan"))
class PRJAKI_API UNMBTTask_SetPlan : public UNMBTTask_Base
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "NM") ENMAIPlan Plan = ENMAIPlan::Wait;
	/** The plan is a number the tree computed (Plan From). */
	UPROPERTY(EditAnywhere, Category = "NM") bool bPlanFromNumber = false;
	UPROPERTY(EditAnywhere, Category = "NM", meta = (EditCondition = "bPlanFromNumber", EditConditionHides)) FNMAINumber PlanFrom;
	UPROPERTY(EditAnywhere, Category = "NM") ENMAIPlanMode Mode = ENMAIPlanMode::Set;
	UPROPERTY(EditAnywhere, Category = "NM", meta = (EditCondition = "Mode == ENMAIPlanMode::WithArg", EditConditionHides)) FNMAINumber Arg;
	UPROPERTY(EditAnywhere, Category = "NM") ENMAIThen After = ENMAIThen::Return;
	virtual ENMAIResult NMRun(FNMAITreeContext& Ctx) const override;
	virtual FString AutoTitle() const override;
	virtual FString GetStaticDescription() const override;
};

/** NM Pick Plan: one 0..999 roll picks a row. */
UCLASS(meta = (DisplayName = "NM Pick Plan"))
class PRJAKI_API UNMBTTask_PickPlan : public UNMBTTask_Base
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "NM") TArray<FNMAIPlanRow> Rows;
	/** The pick's title in the editor. */
	UPROPERTY(EditAnywhere, Category = "NM") FString Label;
	UPROPERTY() FString TableName;
	UPROPERTY(EditAnywhere, Category = "NM") ENMAIThen After = ENMAIThen::Return;
	virtual ENMAIResult NMRun(FNMAITreeContext& Ctx) const override;
	virtual FString AutoTitle() const override;
	virtual FString GetStaticDescription() const override;
};

/** NM Compute: a number into a register, with the original's float math. */
UCLASS(meta = (DisplayName = "NM Compute"))
class PRJAKI_API UNMBTTask_Compute : public UNMBTTask_Base
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "NM") FName Register;
	UPROPERTY(EditAnywhere, Category = "NM") TArray<FNMAIComputeStep> Steps;
	virtual ENMAIResult NMRun(FNMAITreeContext& Ctx) const override;
	virtual FString AutoTitle() const override;
	virtual FString GetStaticDescription() const override;
};

/** NM Act: a named action. */
UCLASS(meta = (DisplayName = "NM Act"))
class PRJAKI_API UNMBTTask_Act : public UNMBTTask_Base
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "NM", meta = (GetOptions = "PRJAKI.NMAITreeLibrary.GetActNames")) FName Act;
	UPROPERTY(EditAnywhere, Category = "NM") TArray<FNMAINumber> Args;
	UPROPERTY(EditAnywhere, Category = "NM") ENMAIThen After = ENMAIThen::Continue;
	virtual ENMAIResult NMRun(FNMAITreeContext& Ctx) const override;
	virtual FString AutoTitle() const override;
	virtual FString GetStaticDescription() const override;
};

/** NM Call: another tree; its answer becomes this step's. */
UCLASS(meta = (DisplayName = "NM Call"))
class PRJAKI_API UNMBTTask_Call : public UBTTask_RunBehavior
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "NM") ENMAIThen OnTrue = ENMAIThen::Return;
	UPROPERTY(EditAnywhere, Category = "NM") ENMAIThen OnFalse = ENMAIThen::Continue;
	/** Its parameters (A0, A1 ... there). */
	UPROPERTY(EditAnywhere, Category = "NM") TArray<FNMAINumber> Args;
	void SetTree(UBehaviorTree* T) { BehaviorAsset = T; }
	const UBehaviorTree* GetTree() const { return BehaviorAsset; }
	FString AutoTitle() const;
	UPROPERTY() bool bAutoTitle = true;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& E) override;
#endif
	virtual FString GetStaticDescription() const override;
};

UCLASS(meta = (DisplayName = "NM Return"))
class PRJAKI_API UNMBTTask_Return : public UNMBTTask_Base
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "NM") bool bValue = true;
	virtual ENMAIResult NMRun(FNMAITreeContext& Ctx) const override { return bValue ? ENMAIResult::True : ENMAIResult::False; }
	virtual FString AutoTitle() const override { return bValue ? TEXT("Answer Yes") : TEXT("Answer No"); }
	virtual FString GetStaticDescription() const override { return bValue ? TEXT("this tree answers yes and stops") : TEXT("this tree answers no and stops"); }
};

UCLASS(meta = (DisplayName = "NM Break"))
class PRJAKI_API UNMBTTask_Break : public UNMBTTask_Base
{
	GENERATED_BODY()

public:
	virtual ENMAIResult NMRun(FNMAITreeContext& Ctx) const override { return ENMAIResult::Break; }
	virtual FString AutoTitle() const override { return TEXT("Leave The Loop"); }
	virtual FString GetStaticDescription() const override { return TEXT("stop going through the wrestlers"); }
};

/** NM Continue: goes on to the next step. */
UCLASS(meta = (DisplayName = "NM Continue"))
class PRJAKI_API UNMBTTask_Continue : public UNMBTTask_Base
{
	GENERATED_BODY()

public:
	virtual FString AutoTitle() const override { return TEXT("Go On"); }
	virtual FString GetStaticDescription() const override { return TEXT("nothing: the next step"); }
};

/** NM Run Plan: runs the current plan's script. */
UCLASS(meta = (DisplayName = "NM Run Plan"))
class PRJAKI_API UNMBTTask_RunPlan : public UNMBTTask_Base
{
	GENERATED_BODY()

public:
	virtual ENMAIResult NMRun(FNMAITreeContext& Ctx) const override;
	virtual FString AutoTitle() const override { return TEXT("Play The Plan"); }
	virtual FString GetStaticDescription() const override { return TEXT("the current plan's buttons for this update (C++)"); }
};

/** NM Perceive: the CPU reads the match. */
UCLASS(meta = (DisplayName = "NM Perceive"))
class PRJAKI_API UNMBTTask_Perceive : public UNMBTTask_Base
{
	GENERATED_BODY()

public:
	virtual ENMAIResult NMRun(FNMAITreeContext& Ctx) const override;
	virtual FString AutoTitle() const override { return TEXT("Look At The Match"); }
	virtual FString GetStaticDescription() const override { return TEXT("distances, bars and situations, with the CPU's perception error (C++)"); }
};

/** Every CPU tree by name. */
UCLASS()
class PRJAKI_API UNMAITreeSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	static constexpr const TCHAR* Path = NMPaths::AITrees;
	UPROPERTY(EditAnywhere, Category = "Trees") TObjectPtr<UBehaviorTree> Update;
	UPROPERTY(EditAnywhere, Category = "Trees") TMap<FName, TObjectPtr<UBehaviorTree>> Trees;
	static const UNMAITreeSet* Get();
};

namespace FNMAITreeRunner
{
	PRJAKI_API bool RunTree(const UBehaviorTree* Tree, FNMAITreeContext& Ctx, TConstArrayView<double> Args = {});
	PRJAKI_API bool RunNamed(FName Name, FNMAITreeContext& Ctx, TConstArrayView<double> Args = {});
	PRJAKI_API const UBehaviorTree* Find(FName Name);
	PRJAKI_API FName NameOf(const UBehaviorTree* Tree);
}

struct FNMAICodeName { int32 Set; int64 Code; const TCHAR* Name; };
struct FNMAIArgSet { int32 Value; int32 Arg; int32 Set; int32 bBits; };

namespace NMAIVocab
{
	extern const TCHAR* const CodeSetNames[];
	extern const bool CodeSetBits[];
	extern const int32 NumCodeSets;
	extern const FNMAICodeName CodeNames[];
	extern const int32 NumCodeNames;
	extern const TCHAR* const FactLabels[];
	extern const int8 FactArgSets[][3];
	extern const TCHAR* const ValueLabels[];
	extern const int8 ValueArgSets[][3];
	extern const int8 ValueCodeSet[];
	extern const int8 ValueBitSet[];
	extern const FNMAIArgSet ValueSetsByArg[];
	extern const int32 NumValueSetsByArg;
	extern const TCHAR* const ActLabels[];
	extern const int8 ActArgSets[][3];
	PRJAKI_API FString CodeName(int32 Set, int64 Code);
	PRJAKI_API int32 SetId(const TCHAR* Name);
	PRJAKI_API int32 ValueSet(int32 ValueId, int32 Arg, bool bBits);
	PRJAKI_API FString Format(const TCHAR* Label, const int8* Sets, const int64* Args, int32 NumArgs);
	PRJAKI_API FString Words(const FString& Ident);
	extern const TCHAR* const FactNames[];
	extern const TCHAR* const FactTexts[];
	extern const int32 NumFacts;
	extern const TCHAR* const ValueNames[];
	extern const TCHAR* const ValueTexts[];
	extern const int32 NumValues;
	extern const TCHAR* const ActNames[];
	extern const TCHAR* const ActTexts[];
	extern const int32 NumActs;
	PRJAKI_API const TCHAR* PlanText(int32 Plan);
	PRJAKI_API int32 FactId(FName Name);
	PRJAKI_API int32 ValueId(FName Name);
	PRJAKI_API int32 ActId(FName Name);
	PRJAKI_API FString FactText(FName Name);
	PRJAKI_API FString ValueText(FName Name);
	PRJAKI_API FString ActText(FName Name);
}

UCLASS()
class PRJAKI_API UNMAITreeLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION() static TArray<FString> GetFactNames();
	UFUNCTION() static TArray<FString> GetValueNames();
	UFUNCTION() static TArray<FString> GetActNames();
};
