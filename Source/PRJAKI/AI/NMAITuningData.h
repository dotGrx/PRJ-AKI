#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "Animation/AnimMontage.h"
#include "NMAITuningData.generated.h"

/** An N64 pad's buttons, as the CPU presses them. */
UENUM(meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class ENMPadButton : int32
{
	None = 0 UMETA(Hidden),
	CRight = 0x1 UMETA(DisplayName = "C-right"),
	CLeft = 0x2 UMETA(DisplayName = "C-left"),
	CDown = 0x4 UMETA(DisplayName = "C-down"),
	CUp = 0x8 UMETA(DisplayName = "C-up"),
	R = 0x10,
	L = 0x20,
	Right = 0x100 UMETA(DisplayName = "D-pad right"),
	Left = 0x200 UMETA(DisplayName = "D-pad left"),
	Down = 0x400 UMETA(DisplayName = "D-pad down"),
	Up = 0x800 UMETA(DisplayName = "D-pad up"),
	Start = 0x1000,
	Z = 0x2000,
	B = 0x4000,
	A = 0x8000
};

/** A move the CPU asks for by its pad. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMAIPadMove
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move", meta = (ToolTip = "The moveset slot (as MS_<Key> numbers them)."))
	int32 MoveSlot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move", meta = (Bitmask, BitmaskEnum = "/Script/PRJAKI.ENMPadButton", ToolTip = "What the CPU presses for it (all four D-pad directions: toward the opponent)."))
	int32 Buttons = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move", meta = (ToolTip = "Strikes: which of the wrestler's measured reaches decides it (-1 none)."))
	int32 Reach = -1;
};

/** The moves of one strike or grapple kind the CPU picks from. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMAIPadMoveList
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves")
	TArray<FNMAIPadMove> Moves;
};

/** A follow-up the CPU can run into. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMAIFollowUp
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Follow-up", meta = (ToolTip = "The moveset slot the wrestler must have."))
	int32 MoveSlot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Follow-up", meta = (ToolTip = "The plan it starts (as the decision trees number them)."))
	int32 Plan = 0;
};

/** A move that gives the CPU's profile an ability. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMAIAbilityMove
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ToolTip = "The moveset slot; a wrestler with a move there has the ability."))
	int32 MoveSlot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0", ClampMax = "31", ToolTip = "The ability's bit in the profile's word."))
	int32 Bit = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ToolTip = "The bit is in the specials' word (else the moves' word)."))
	bool bSpecials = false;
};

/** The corners a whip may aim at for one facing. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMAIWhipCorners
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Whip", meta = (ToolTip = "Corner octants (1, 3, 5, 7) in the order tried; -1 ends the list."))
	TArray<int32> Octants;
};

/** The rope sides a whip may aim at for one facing. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMAIWhipSides
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Whip", meta = (ToolTip = "Rope sides (0 to 3): the first two are weighed by rope distance, the third taken when neither suits; -1: none."))
	TArray<int32> Sides;
};

/** The CPU's numbers. Chances are per mille; by-personality lists are indexed by a CPU parameter. */
UCLASS(BlueprintType)
class PRJAKI_API UNMAITuningData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Level", meta = (ToolTip = "The CPU's skill by its level (0 to 4); each match adds up to 20 either way."))
	TArray<int32> SkillByLevel;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Level", meta = (ToolTip = "Fight for NY's wall moves: the CPU's difficulty by its level (Fight for NY's easy / normal / hard: 8 / 20 / 75)."))
	TArray<int32> WallDifficultyByLevel;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plans", meta = (ToolTip = "In the ring: the chance to toss him out, by parameter 38 (0 to 5); falls anywhere adds 150."))
	TArray<int32> TossOutChance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plans", meta = (ToolTip = "On the floor: the chance to toss him back in, by parameter 38 (halved with falls anywhere)."))
	TArray<int32> TossInChance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plans", meta = (ToolTip = "Mashing out of a hold: the skill's scale by parameter 36 (0 to 2)."))
	TArray<float> MashScaleA;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plans", meta = (ToolTip = "Mashing out of a hold: a second scale by parameter 37 (0 to 4)."))
	TArray<float> MashScaleB;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plans", meta = (ToolTip = "A caught leg: the wait before the follow-up, its centre (updates) by parameter 35 (0 to 3)."))
	TArray<int32> LegCatchWait;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plans", meta = (ToolTip = "A caught leg: how far the wait varies either way, by parameter 35."))
	TArray<int32> LegCatchWaitSpread;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plans", meta = (ToolTip = "The chance to counter a running opponent, by parameter 35 (twice his spirit is added)."))
	TArray<int32> RunCounterChance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plans", meta = (ToolTip = "Playing to the crowd: the chance to try again, by parameter 6 (0 to 3)."))
	TArray<int32> CrowdRetryChance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plans", meta = (ToolTip = "The lock-up: the wait before pressing (updates), by parameter 21 / 3 (0 to 5)."))
	TArray<int32> LockUpWait;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plans", meta = (ToolTip = "The lock-up: how far the wait varies either way."))
	TArray<int32> LockUpWaitSpread;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plans", meta = (ToolTip = "The taunts the stick taunt prefers, in order (moveset slots: up, down, right, left)."))
	TArray<int32> TauntSlots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Plans", meta = (ToolTip = "Running to a corner to taunt: only a wrestler whose corner taunt is one of these clips."))
	TArray<TSoftObjectPtr<UAnimMontage>> CornerTauntClips;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "The strikes by kind (0 to 7: standing, running, ...)."))
	TArray<FNMAIPadMoveList> Strikes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "Grapples: front weak, front strong, front strong for a nine-move set, back weak, back strong, corner weak, corner strong, corner back weak, corner back strong."))
	TArray<FNMAIPadMoveList> Grapples;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "Whipped him: the follow-ups (the first N by where he is)."))
	TArray<FNMAIFollowUp> WhipFollowUps;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "Whipped him and he rebounds: the follow-ups."))
	TArray<FNMAIFollowUp> WhipReboundFollowUps;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "A lying opponent: the ground move slot by where I stand at him (head / feet, face up / down, special)."))
	TArray<int32> LyingMoveSlots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "A lying opponent: the ground grapples and the plan each starts (the first 8; all 12 when he is special)."))
	TArray<FNMAIFollowUp> GroundGrapplePlans;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "A lying opponent: the ground strikes the CPU draws from (moveset slots)."))
	TArray<int32> GroundStrikeSlots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "A whip into a corner: the corners to try, by my facing's octant (0 to 7)."))
	TArray<FNMAIWhipCorners> WhipCorners;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "A whip at a rope: the sides to weigh, by my facing's octant (0 to 7)."))
	TArray<FNMAIWhipSides> WhipRopeSides;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile", meta = (ToolTip = "Moves that give the profile an ability bit."))
	TArray<FNMAIAbilityMove> AbilityMoves;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile", meta = (ToolTip = "A favourite move is kept only with this ability (its slot, the ability's bit and word)."))
	TArray<FNMAIAbilityMove> FavouriteNeeds;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile", meta = (ToolTip = "The favourite move's class word, by its class (0 to 25)."))
	TArray<int32> FavouriteClasses;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile", meta = (ToolTip = "The strikes whose reach the profile measures, in reach order."))
	TArray<int32> ReachSlots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Profile", meta = (ToolTip = "A dive's reach scale by parameter 20 (0 to 4)."))
	TArray<float> DiveScale;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", meta = (ToolTip = "Revenge's skill by its own three levels."))
	TArray<int32> RevengeSkillByLevel;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", meta = (ToolTip = "The port's five levels to Revenge's three (0 to 2)."))
	TArray<int32> RevengeLevelOf;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", meta = (ToolTip = "The lock-up wait, by parameter 21 / 3."))
	TArray<int32> RevengeLockUpWait;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", meta = (ToolTip = "The lock-up wait's spread."))
	TArray<int32> RevengeLockUpWaitSpread;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", meta = (Bitmask, BitmaskEnum = "/Script/PRJAKI.ENMPadButton", ToolTip = "A whip at a rope: the D-pad for each of the four drawn directions."))
	TArray<int32> RevengeWhipRope;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", meta = (Bitmask, BitmaskEnum = "/Script/PRJAKI.ENMPadButton", ToolTip = "A whip into a corner: the D-pad for each of the four drawn directions."))
	TArray<int32> RevengeWhipCorner;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (ToolTip = "Standing at the ladder: the noise on its distance, by level."))
	TArray<float> LadderStandNoise;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (ToolTip = "Near a climber: the chance (per cent) to attack him, by level."))
	TArray<float> LadderAttackChance;

	static const UNMAITuningData& Get();
};
