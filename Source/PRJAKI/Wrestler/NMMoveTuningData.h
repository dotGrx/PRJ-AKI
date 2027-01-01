// The move tables asset (PRJAKI_ONLY=movetuning). Read on the game thread only.
#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "Animation/AnimMontage.h"
#include "Misc/Parse.h"
#include "NMMoveTuningData.generated.h"

/** A row of clips. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMClipRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TArray<TSoftObjectPtr<UAnimMontage>> Clips;
};

/** A row of numbers. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMNumberRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Numbers") TArray<float> Values;
};

/** Fight for NY's armed clips. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMWeaponClips
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TSoftObjectPtr<UAnimMontage> Idle;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TSoftObjectPtr<UAnimMontage> WalkForward;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TSoftObjectPtr<UAnimMontage> WalkBack;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TSoftObjectPtr<UAnimMontage> RunStart;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TSoftObjectPtr<UAnimMontage> Run;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TSoftObjectPtr<UAnimMontage> RunStop;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips", meta = (ToolTip = "Taking it from someone.")) TSoftObjectPtr<UAnimMontage> Take;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TSoftObjectPtr<UAnimMontage> PickUp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TSoftObjectPtr<UAnimMontage> Drop;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips", meta = (ToolTip = "Throwing it away.")) TSoftObjectPtr<UAnimMontage> Discard;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TSoftObjectPtr<UAnimMontage> LightSwing;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TSoftObjectPtr<UAnimMontage> LightKick;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TSoftObjectPtr<UAnimMontage> StrongSwing;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TSoftObjectPtr<UAnimMontage> StrongKick;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TSoftObjectPtr<UAnimMontage> RunningSwing;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TSoftObjectPtr<UAnimMontage> RunningKick;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips", meta = (ToolTip = "At a downed opponent.")) TSoftObjectPtr<UAnimMontage> GroundSwing;
};

/** The move tables. Chances are per mille. */
UCLASS(BlueprintType)
class PRJAKI_API UNMMoveTuningData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "The flinch by the strike's hit height (0 to 6); the next clip is the flinch from behind."))
	TArray<TSoftObjectPtr<UAnimMontage>> FlinchByHitHeight;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "Each hit height's height class (0 to 4) for the daze and the knock-down."))
	TArray<int32> HeightClassOfHitHeight;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "The daze by height class (the next clip: from behind)."))
	TArray<TSoftObjectPtr<UAnimMontage>> DazeByHeightClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "The knock-down by height class (the next clip: from behind; 14 on: under 100 health)."))
	TArray<TSoftObjectPtr<UAnimMontage>> DownByHeightClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "Hit by a thrown body: the daze, high / middle / low."))
	TArray<TSoftObjectPtr<UAnimMontage>> ThrownDaze;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "Hit by a thrown body: the knock-down, high / middle / low."))
	TArray<TSoftObjectPtr<UAnimMontage>> ThrownDown;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "A hunched victim, a strong strike: the chance of the first reaction, by level."))
	TArray<int32> HunchedStrongChance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "A hunched victim, a weak strike: the flinch and daze weights, by level (the rest: knock-down)."))
	TArray<FIntPoint> HunchedWeakWeights;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "A running victim: a strong strike's chance, by level.")) TArray<int32> RunningStrongChance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "A running victim: a weak strike's chance, by level.")) TArray<int32> RunningWeakChance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "A dazed victim: a strong strike re-dazes rather than knocks down, by level.")) TArray<int32> DazedStrongChance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "The strong kick from the apron: the chance in 1000 that he only flinches, by level. Otherwise he is dazed; it never knocks down.")) TArray<int32> ApronKickChance = { 750, 600, 350, 250 };
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "A dazed victim: a weak strike flinches rather than dazes, by level.")) TArray<int32> DazedWeakChance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "A collapse's clip offset (x 2) by the K.O. hit type (0 to 15).")) TArray<int32> HitTypeCollapse;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reactions", meta = (ToolTip = "The hit radius of each of the 20 joints when the wrestler has none of his own (and with -NMOldHitRadii).")) TArray<float> DefaultHitRadii;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ropes", meta = (ToolTip = "A runner hitting the ropes: how far in, by update.")) TArray<float> RopeHitOffsets;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ropes", meta = (ToolTip = "The rebound off the ropes: the offset by update.")) TArray<float> RopeReboundOffsets;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "K.O.", meta = (ToolTip = "Under 25 health: the K.O. chance by the blow's level (0 to 5).")) TArray<float> KOChanceByLevel;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "K.O.", meta = (ToolTip = "The K.O.'s recovery base by level.")) TArray<int32> KORecoveryBase;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pin", meta = (ToolTip = "Where the pinner covers from, by side of the lying man (about his pelvis).")) TArray<FVector2D> CoverSpots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pin", meta = (ToolTip = "The pinner's turn at each cover spot (4096 a whole turn).")) TArray<int32> CoverFacings;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage", meta = (ToolTip = "A submission hold: the part damage added, by the attacker's submission skill (rows) and the victim's (columns).")) TArray<FNMNumberRow> SubmissionDelta;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Damage", meta = (ToolTip = "Bleeding: the spirit each side adds, by the wrestler's bleeding attitude (0 to 2).")) TArray<float> BleedingSpirit;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ground", meta = (ToolTip = "Picking a lying man up flat: the clips by side and face (rows), then the pick-ups (columns).")) TArray<FNMClipRow> PickUpFlat;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ground", meta = (ToolTip = "Picking up a sitting man or one on all fours.")) TArray<FNMClipRow> PickUpSeated;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ground", meta = (ToolTip = "The lying loops a grabbed man may be on.")) TArray<TSoftObjectPtr<UAnimMontage>> LyingLoops;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ground", meta = (ToolTip = "The ground grapple's move slots by position (head / feet), special and face.")) TArray<int32> GroundGrappleSlots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ground", meta = (ToolTip = "Carrying a man from behind: by the weight bands' difference (rows), pairs of his health from which the chance (per mille) applies, highest first.")) TArray<FNMNumberRow> CarryRollChances;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "The opponent's taunts a stick taunt may borrow (move slots).")) TArray<int32> BorrowedTauntSlots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "A VPW2 stance's walks play on to these frames, by direction.")) TArray<int32> Vpw2WalkLastFrame;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "A combo: the chance to read it, by guesses so far (0 to 5).")) TArray<int32> ComboGuessChance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "The shoot mount: the climb-on clips by side and face.")) TArray<TSoftObjectPtr<UAnimMontage>> ShootClimbOn;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "The shoot mount: the knock-off chance by blocks so far.")) TArray<int32> ShootKnockOffChance;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapons", meta = (ToolTip = "A one-handed weapon's clips.")) FNMWeaponClips OneHandedClips;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapons", meta = (ToolTip = "A two-handed weapon's clips.")) FNMWeaponClips TwoHandedClips;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapons", meta = (ToolTip = "The wear a landed swing costs: light, strong, running, at a downed man, running at a downed man.")) TArray<int32> SwingWear;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Walls", meta = (ToolTip = "A backstage wall's sound by its kind (No Mercy's sound numbers).")) TArray<int32> WallSoundOfKind;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Walls", meta = (ToolTip = "How near a wall a grapple pins a man: weak / strong by his health band (Fight for NY's units).")) TArray<float> WallReach;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stances", meta = (ToolTip = "No Mercy's stance sets 0 to 6: the run loop.")) TArray<TSoftObjectPtr<UAnimMontage>> StanceRunLoop;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stances", meta = (ToolTip = "The block by stance set.")) TArray<TSoftObjectPtr<UAnimMontage>> StanceBlock;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stances", meta = (ToolTip = "The block's hit by stance set.")) TArray<TSoftObjectPtr<UAnimMontage>> StanceBlockHit;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stances", meta = (ToolTip = "VPW2's stance sets: the standing loop (none: No Mercy's).")) TArray<TSoftObjectPtr<UAnimMontage>> Vpw2StanceIdle;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stances", meta = (ToolTip = "VPW2's stance sets: the walks forward, left, back, right.")) TArray<FNMClipRow> Vpw2StanceWalks;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cage", meta = (ToolTip = "A cage climber hit: the chance he is stunned, by level.")) TArray<int32> CageStunChance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cage", meta = (ToolTip = "A cage climber grabbed: the chance he is stunned, by level.")) TArray<int32> CageGrabStunChance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (ToolTip = "Each rung's distance out from the ladder.")) TArray<float> LadderRungOut;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (ToolTip = "Each rung's place along the ladder.")) TArray<float> LadderRungAlong;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (ToolTip = "The fall roll's rung value (per cent) by rung, levels 0 to 5.")) TArray<int32> LadderFallChance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tag", meta = (ToolTip = "Team A's apron climb-up points by side.")) TArray<FVector2D> TagApronPointsA;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tag", meta = (ToolTip = "Team B's apron climb-up points by side.")) TArray<FVector2D> TagApronPointsB;

	/** Never null. */
	static const UNMMoveTuningData& Get();
};

namespace NMMoveTuning
{
	inline int32 AnimId(const TSoftObjectPtr<UAnimMontage>& M)
	{
		const FString N = M.IsNull() ? FString() : M.ToSoftObjectPath().GetAssetName();
		return N.StartsWith(TEXT("A_")) ? int32(FParse::HexNumber(*N.Mid(2))) : 0;
	}
}
