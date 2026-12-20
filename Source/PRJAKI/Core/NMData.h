// Data: moves (MD_*), movesets (MS_*), wrestlers (CH_*), the roster and engine tuning. Docs/PRJAKI_MoveData.md
// Animations are referenced by name and resolved in the performer's own folder, so a move plays on any body.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Engine/DataAsset.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Core/NMTypes.h"
#include "Arena/NMAmbientOcclusion.h"
#include "Match/NMStartPositions.h"
#include "Wrestler/NMAkiAppearance.h"
#include "NMData.generated.h"

class UAnimMontage;
class USkeletalMesh;
class UNMMoveDefinition;

/** One of a move's other reversals (FNMMoveData::ReversalVariants). */
USTRUCT(BlueprintType)
struct FNMReversalVariant
{
	GENERATED_BODY()

	/** The reverser's animation, and the one the wrestler whose move it was plays. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reversal") TObjectPtr<UAnimMontage> AttackerMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reversal") TObjectPtr<UAnimMontage> ReceiverMontage;
	/** Its share of the move's reversals, 0..1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reversal") float Chance = 0.f;
};

/** A move itself: what is true of it whoever does it and whichever slot it sits in. */
USTRUCT(BlueprintType)
struct FNMMoveData : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") FString MoveName;
	/** NM's move id (for reference / debugging). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move") int32 MoveId = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move", meta = (ToolTip = "Strikes: the joint the CPU measures this strike's reach with.")) int32 ReachJoint = 0;

	/** Each role's montage. The events are on the montage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") TObjectPtr<UAnimMontage> AttackerMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") TObjectPtr<UAnimMontage> ReceiverMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation", meta = (ToolTip = "A double-team move's third montage: the man the two attackers do it to (the attackers play the Attacker and Receiver Montages side by side). Empty for every other move.")) TObjectPtr<UAnimMontage> ThirdMontage;

	/** Victim placement at move start in the attacker's frame (NM units: X forward, Y left). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pairing") FVector2D VictimOffset = FVector2D(73.5f, 0.f);
	/** Victim facing relative to the attacker's, degrees (180 = facing each other). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pairing") float VictimYaw = 180.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pairing", meta = (ToolTip = "A strike counter: how far in front of the blocker the countered striker is put, facing him. No Mercy's is 100. Def Jam's counters use 0: the striker is put on the blocker's own spot and his clip carries the gap.")) float CounterDistance = 100.f;

	/** Strikes: first / last active frame of the hit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing") int32 HitFrame = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing") int32 HitFrameEnd = 0;
	/** End postures from the anims' posture codes (20..47 lying, even = face up; 3 dazed; else standing). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Result") bool bEndFromData = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Result") ENMEndState VictimEnd = ENMEndState::DownFaceUp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Result") ENMEndState AttackerEnd = ENMEndState::Standing;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reversal", DisplayName = "Can Be Reversed", meta = (ToolTip = "Off: this move cannot be reversed, and an armed victim just takes it. On, for front grapples: an armed victim reverses it at the attacker animation's reversal frame; the reverser then plays Reversal Attacker Montage and the original attacker Reversal Receiver Montage.")) bool bReversible = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reversal") FString CounterName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reversal") TObjectPtr<UAnimMontage> ReversalAttackerMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reversal") TObjectPtr<UAnimMontage> ReversalReceiverMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reversal", meta = (ToolTip = "Other reversals of this move, each with its share; the rest of the time the two reversal montages above play. Def Jam picks among several clips for one reversal: a front grapple's second clip half the time, a back grapple's one of four a quarter each (a back grapple has none above, so the shares add up to 1). Empty for No Mercy's moves.")) TArray<FNMReversalVariant> ReversalVariants;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reversal", meta = (ToolTip = "Def Jam's held-off reversal: with Reversal Block Chance the attacker plays this and the victim the Receiver one; nobody is hurt, the victim's reversal is spent and the move then goes ahead. None for No Mercy's moves.")) TObjectPtr<UAnimMontage> ReversalBlockAttackerMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reversal") TObjectPtr<UAnimMontage> ReversalBlockReceiverMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reversal") float ReversalBlockChance = 0.f;
	const FNMReversalVariant* PickReversalVariant() const;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Result", meta = (ToolTip = "Strikes: every reaction animation this strike can lead to from the front (React Back: from behind), the list that gets baked. The hit picks one by No Mercy's own rule, from Hit Height and Hit React.")) TArray<TObjectPtr<UAnimMontage>> ReactFront;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Result") TArray<TObjectPtr<UAnimMontage>> ReactBack;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Result", meta = (ToolTip = "Where the strike lands, 0 to 6: picks the victim's family of flinch, daze or knock-down reactions.")) int32 HitHeight = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Result", meta = (ToolTip = "Which reaction the blow sells: a running attack plays this one of the running-attack reactions (4 = the spin); a strong strike with it set plays its matching strong-strike reaction (the from-behind one when hit from behind).")) int32 HitReact = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Result", meta = (ToolTip = "A running attack hitting a victim from behind plays this reaction animation (by its number) instead of the one Hit React picks; No Mercy has one reaction for both sides. 0 = No Mercy's rule. Def Jam's moves set it from the move's reaction class: pitched forward onto his face, or stumbling onto all fours.")) int32 RunHitBehind = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Result", meta = (ToolTip = "A running attack hitting a victim from the front plays this reaction animation (by its number) instead of the one Hit React picks. 0 = No Mercy's rule. Def Jam's moves set it where their front reaction has no No Mercy equivalent: twisted onto his side, a long stagger back onto his front, or flipped forward over the attacker.")) int32 RunHitFront = 0;
	/** Condition the victim loses. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Result") float Damage = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts", meta = (ToolTip = "The move's flags as No Mercy stores them: 1 = it can be reversed or escaped; the bits 512, 1024, 2048 and 4096 mark a multi-part move (512: a pin).")) int32 RecordFlags = 0;
	/** Multi-part moves: 0 none, 1 hold, 2 pin. Part 2 (move id + 1) loops until an exit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") int32 Continuation = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts", meta = (ToolTip = "When the move ends, the performer goes straight on into the move in this slot of his own moveset, whoever he is. 0 = none.")) int32 NextSlot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Timing", meta = (ToolTip = "The striking joints running attacks test their hit with.")) TArray<int32> HitJoints;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") TObjectPtr<UAnimMontage> LoopAttackerMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") TObjectPtr<UAnimMontage> LoopReceiverMontage;
	/** k2/k3: normal exit (attacker R, victim escape timer, rope break / pin kick-out). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") TObjectPtr<UAnimMontage> ExitAttackerMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") TObjectPtr<UAnimMontage> ExitReceiverMontage;
	/** k4/k5: submission / pin win. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") TObjectPtr<UAnimMontage> WinAttackerMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") TObjectPtr<UAnimMontage> WinReceiverMontage;
	/** k6/k7: interrupted. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") TObjectPtr<UAnimMontage> InterruptAttackerMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") TObjectPtr<UAnimMontage> InterruptReceiverMontage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") bool bSubmission = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") bool bRopeBreak = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts", meta = (ToolTip = "Hold loop: the victim may crawl toward the ropes.")) bool bRopeCrawl = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts", meta = (ToolTip = "The loop part's flags: 2 / 4 = the attacker / victim leaves through his end posture, 128 = a submission, 256 = a rope break, 2097152 = no crawl, 4194304 = no pair push (how pins and holds end).")) int32 Part2Flags = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts", meta = (ToolTip = "The hold's loop part, dealt to the victim every 31 updates of the hold: the damage (and, below it, the spirit changes and the body parts).")) float HoldDamage = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") float HoldSpiritAttacker = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") float HoldSpiritVictim = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") int32 HoldOffencePart = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts", meta = (ToolTip = "The body part the submission test reads: 0 head, 1 body, 2 arms, 3 legs, 4 flying.")) int32 HoldDefencePart = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") TArray<float> HoldPartDamage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dive", meta = (ToolTip = "Dives: the dive's range; it reaches at most twice this. Dive Limb: the limb group it hits with (20 hands, 21 feet, else a joint). Dive Aim Joint: the opponent's joint it aims at. Dive Spirit On Miss: the spirit change on a miss.")) float DiveRange = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dive") int32 DiveLimb = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dive", meta = (ToolTip = "The three limb groups the dive's hit test walks (empty = Dive Limb only).")) TArray<int32> DiveLimbGroups;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dive") int32 DiveAimJoint = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dive") float DiveSpiritOnMiss = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spirit", meta = (ToolTip = "The spirit change for the attacker when the move lands (Spirit Victim: for the victim). Offence / Defence Part: the attacking and the target body part (0 head, 1 body, 2 arms, 3 legs, 4 flying). Part Damage: the damage to each body part. Combo Damage / Combo After Def: the damage when it follows another move in a combo, and that move.")) float SpiritAttacker = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spirit") float SpiritVictim = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spirit") int32 OffencePart = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spirit") int32 DefencePart = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spirit") TArray<float> PartDamage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spirit") int32 DefIndex = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spirit") float ComboDamage = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spirit") int32 ComboAfterDef = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "KO", meta = (ToolTip = "Knock-outs and bleeding: how likely the blow cuts (the bleed modifier); Knock Out: the knock-out level, 1 to 5. 0 = the blow cannot cut / knock out.")) int32 BleedMod = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "KO") int32 KnockOut = 0;
};

/** A move in a slot, as the match logic reads it; also a DT_NM_Generic row. */
USTRUCT(BlueprintType)
struct FNMMoveRow : public FNMMoveData
{
	GENERATED_BODY()

	/** NM moveset slot. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") int32 Slot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") ENMGrapple Grapple = ENMGrapple::Weak;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") ENMButtonSlot Button = ENMButtonSlot::A;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") ENMDir Direction = ENMDir::None;
	/** Strikes: distance band to the opponent (weak strikes have a near and a far slot, split at 100). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") float MinDistance = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") float MaxDistance = 100000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot", meta = (ToolTip = "The reversal's own slot in the attacker's moveset (the move's slot + 1 + rank; 0 = none), from the move's Counter Slot Offset. Its row is the whole move the reverser loads: damage, the pin or hold parts and the chain.")) int32 CounterSlot = 0;
};

/** A slot pointing at one reusable move; in FollowUps, Slot is relative to the move's own. */
USTRUCT(BlueprintType)
struct FNMMoveSlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") int32 Slot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") ENMGrapple Grapple = ENMGrapple::Weak;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") ENMButtonSlot Button = ENMButtonSlot::A;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") ENMDir Direction = ENMDir::None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") float MinDistance = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") float MaxDistance = 100000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot") TObjectPtr<UNMMoveDefinition> Move;
};

/** One move (MD_*); any wrestler can be given it. */
UCLASS(BlueprintType)
class PRJAKI_API UNMMoveDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move", meta = (ShowOnlyInnerProperties)) FNMMoveData Move;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Follow-ups", meta = (ToolTip = "The reversal's move sits this many slots after the move (1 + rank; 0 = none).")) int32 CounterSlotOffset = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Follow-ups", meta = (ToolTip = "The moves that belong to this one in the slots after it, as No Mercy's moveset load makes them from the move: its reversal, a catch's throw, a strong strike's block counter.")) TArray<FNMMoveSlot> FollowUps;
};

/** Which move is in which slot (MS_*). Moves stay reusable and independent of it. */
UCLASS(BlueprintType)
class PRJAKI_API UNMMoveset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moveset") TArray<FNMMoveSlot> Slots;

	void BuildTable(TArray<FNMMoveRow>& Out, const TMap<int32, UNMMoveDefinition*>& Overrides = {}) const;
	const UNMMoveDefinition* FindMove(int32 Slot) const;
};

/** The animations a wrestler needs outside paired moves (names in the wrestler's animation folder). */
USTRUCT(BlueprintType)
struct FNMBaseAnims
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName Idle;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base", meta = (ToolTip = "The walk animations: forward, left-back diagonal, left, back, right, right-back (of the wrestler's stance set).")) FName WalkForward;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName WalkLeftBack;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName WalkLeft;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName WalkBack;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName WalkRight;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName WalkRightBack;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName RunStart;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName Run;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName RunStop;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName RopeHit;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName RopeRebound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName RopeBackIn;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName RopeBackHit;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base", meta = (ToolTip = "A whipped runner holding the ropes (B / R / L at his first rope): one clip that plays instead of No Mercy's two, with the ropes held to his body. No Mercy's wrestlers leave it empty and play those two; the engine's Def Jam Anims name Def Jam Vendetta's clip for the Def Jam style.")) FName RopeHold;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base", meta = (ToolTip = "Grapple attempt (reach) animations, weak and strong; their Active window is the connect test.")) FName GrappleAttemptWeak;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName GrappleAttemptStrong;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base", meta = (ToolTip = "The one-frame recover animation.")) FName RecoverQuick;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName LockupFrontAttacker;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName LockupFrontVictim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName LockupBackAttacker;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName LockupBackVictim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base", meta = (ToolTip = "Def Jam's front hold while the pair turns or walks: in-place loops under the code's own turn and step, attacker / victim. No Mercy plays none (its lock-up loop goes on), so its wrestlers leave these empty.")) FName HoldTurnFrontAttacker;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName HoldTurnFrontVictim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName HoldPushFrontAttacker;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName HoldPushFrontVictim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName HoldPullFrontAttacker;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName HoldPullFrontVictim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base", meta = (ToolTip = "Hold timed out or released: the break animations, front and back (attacker / victim).")) FName BreakFrontAttacker;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName BreakFrontVictim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName BreakBackAttacker;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName BreakBackVictim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base", meta = (ToolTip = "L in the hold: the change-of-position animations, front and back (attacker / victim).")) FName ChangePosFrontAttacker;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName ChangePosFrontVictim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName ChangePosBackAttacker;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName ChangePosBackVictim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName Block;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName BlockHit;
	/** Generic reactions (light flinch / daze, front hit) when a strike row has none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName HitLight;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName HitHeavy;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base", meta = (ToolTip = "The dazed standing loop.")) FName DazedLoop;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base", meta = (ToolTip = "The stomp at a man making a cover or holding a hold (standing / running): a gameplay style's own (Def Jam: Vendetta's clips 10655 / 10656). None: the moveset's stomp slots, No Mercy's.")) FName Stomp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName StompRun;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName LyingFaceUp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName LyingFaceDown;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base", meta = (ToolTip = "A gameplay style's lying loops, one per landing: postures 20 to 43 in order, even = face up. No Mercy's own are numbered, so its wrestlers leave this empty.")) TArray<FName> LyingLoops;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base", meta = (ToolTip = "Get-up chain: up off the mat (face up / face down), stand from the crouch, then recover.")) FName GetUpFaceUp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName GetUpFaceDown;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName GetUpStand;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Base") FName Recover;
};

/** The hand an entrance item rides in. */
UENUM(BlueprintType)
enum class ENMItemHand : uint8
{
	Right,
	Left
};

USTRUCT(BlueprintType, meta = (ToolTip = "Something the wrestler carries to the ring in his hand, held as a weapon is; the entrance sequence puts it in his hand, takes it away and plays its particle."))
struct FNMEntranceItem
{
	GENERATED_BODY()

	/** The object: a row of DT_NM_Weapons (its parts are what's drawn). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (RowType = "/Script/PRJAKI.NMWeaponRow")) FDataTableRowHandle Weapon;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item") ENMItemHand Hand = ENMItemHand::Right;
	/** Its place in the hand bone's space. Off: the weapon's own grip. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item") bool bOwnGrip = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (EditCondition = "bOwnGrip")) FTransform Grip;
	/** The Niagara system PlayItemParticle starts on it, and where. None: no particle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Particle") TSoftObjectPtr<class UNiagaraSystem> Particle;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Particle") FTransform ParticleAt;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Anims", meta = (ToolTip = "While he holds it, his entrance walk and pose are these (No Mercy's item-carrying walk and pose replace his own). None: his own.")) FName WalkAnim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Anims") FName PoseAnim;
};

/** A wrestler as data: his Character Data asset and a costume. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMWrestlerRef
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler") TSoftObjectPtr<class UNMWrestlerData> Wrestler;
	/** The costume, 1..4. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler", meta = (ClampMin = 1, ClampMax = 4, UIMin = 1, UIMax = 4)) int32 Costume = 1;

	bool IsSet() const { return !Wrestler.IsNull(); }
	FString Row() const;
	int32 Type() const { return FMath::Clamp(Costume - 1, 0, 3); }
	int32 NMId() const;
	int32 Packed() const;
	static FNMWrestlerRef Make(const FString& InRow, int32 InType);
	static FNMWrestlerRef FromPacked(int32 Packed);
	bool operator==(const FNMWrestlerRef& O) const { return Wrestler == O.Wrestler && Costume == O.Costume; }
};

USTRUCT(BlueprintType, meta = (ToolTip = "One costume of a wrestler. A costume can be a different person (Terri / Debra)."))
struct FNMCostumeStats
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume") FString CostumeName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume") FString ShortName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume") FString Alias;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume", meta = (ToolTip = "The height shown is 60 + this, in inches; 36 to 39 = no real height (shown as ???) and a model scale instead.")) int32 HeightCode = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume") FString HeightDisplay;
	/** This costume's whole-body size when it differs from the wrestler's Body Scale. 0: the wrestler's Body Scale. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume", DisplayName = "Body Scale", meta = (ClampMin = "0.0", ClampMax = "2.0", ToolTip = "This costume's whole body size as drawn, when it differs from the wrestler's Body Scale. 0 uses the wrestler's Body Scale.")) float BodyScale = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume") int32 WeightLbs = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume") int32 MusicId = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume") int32 TitantronCode = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume", meta = (ToolTip = "No Mercy's entrance style for this costume, three settings in one number: the stage lights (the number / 256), the ring-orbit variant ((the number / 16) % 8) and the stage particles' colour (the number % 16). Used by an entrance whose Stage Style is -1.")) int32 EntranceStyle = 0;
	/** How this costume's body is made: whole meshes, or assembled from an AKI game's part library. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume") ENMBodyBuild BuildMethod = ENMBodyBuild::WholeMesh;
	/** The appearance an AkiModular body is assembled from. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume", meta = (EditCondition = "BuildMethod == ENMBodyBuild::AkiModular", EditConditionHides))
	FNMAkiAppearance Appearance;
	/** This attire's body, on the wrestler's skeleton. None: the wrestler's Mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume", meta = (EditCondition = "BuildMethod == ENMBodyBuild::WholeMesh"))
	TSoftObjectPtr<USkeletalMesh> Mesh;
	/** The body he wears for an entrance with gear, on the same skeleton. None: this costume's own. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume", meta = (EditCondition = "BuildMethod == ENMBodyBuild::WholeMesh"))
	TSoftObjectPtr<USkeletalMesh> EntranceMesh;
	/** What he carries in his hand (item 0, 1, ... for the events' Item). Empty: nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Costume") TArray<FNMEntranceItem> EntranceItems;
	/** Championship: who comes with him in this costume. None: the wrestler's Story Partner. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story", DisplayName = "Story Partner (This Costume)", meta = (ToolTip = "Championship: who comes with him in this costume, when it isn't the wrestler's Story Partner (how No Mercy tells Terri's two costumes apart). None: the wrestler's Story Partner.")) FNMWrestlerRef StoryPartner;
	/** Championship's story screen name plates for this costume. None: the plain name. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") TSoftObjectPtr<class UTexture2D> StoryNamePlate;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") TSoftObjectPtr<class UTexture2D> StoryShortNamePlate;
	/** Championship's scenes: the short name as one picture, for a name No Mercy's fonts can't spell. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story", DisplayName = "Story Bubble Name Plate", meta = (ToolTip = "Championship's scenes: the short name in the speech bubble's font, for a name No Mercy's fonts can't spell (a VPW2 wrestler's Japanese one). None: spelt out in the bubble's font.")) TSoftObjectPtr<class UTexture2D> StoryBubbleNamePlate;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story", DisplayName = "Story Big Name Plate", meta = (ToolTip = "Championship's scenes: the short name in the big font, for a name No Mercy's fonts can't spell (a VPW2 wrestler's Japanese one). None: spelt out in the big font.")) TSoftObjectPtr<class UTexture2D> StoryBigNamePlate;
};

/** Another wrestler: a rival or the second who walks in with him. No wrestler = none. */
USTRUCT(BlueprintType)
struct FNMWrestlerLink : public FNMWrestlerRef
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Link", meta = (ToolTip = "Rivals: the chance, in percent, that this one is the rival who runs in (50, 30 or 20).")) int32 ChancePercent = 0;
};

/** Which game a wrestler's stance and grab come from. */
UENUM(BlueprintType)
enum class ENMGameplayStyle : uint8
{
	NoMercy UMETA(DisplayName = "No Mercy"),
	DefJam UMETA(DisplayName = "Def Jam")
};

/** How the CPU goes after a hunched or rising opponent. */
UENUM(BlueprintType)
enum class ENMAIStandingStyle : uint8
{
	Strikes UMETA(ToolTip = "0: strong / weak strikes, a running strike"),
	Grapples UMETA(ToolTip = "1: grapples"),
	Aerial UMETA(ToolTip = "2: up to the top rope or off the ropes; also +200 / +300 per mille on diving at him outside")
};

/** What the CPU does to a downed opponent. */
UENUM(BlueprintType)
enum class ENMAIDownedStyle : uint8
{
	GroundStrikes UMETA(DisplayName = "Ground Strikes", ToolTip = "0: stomps, drops"),
	GroundGrapples UMETA(DisplayName = "Ground Grapples", ToolTip = "1: ground grapples, dragging him to the centre for pins; multi-part ground moves 200 per mille instead of 50"),
	TopRopeDives UMETA(DisplayName = "Top-Rope Dives", ToolTip = "2: climbs and dives on him; aerial tries from range 500 per mille instead of 50"),
	PickUp UMETA(DisplayName = "Pick Him Up", ToolTip = "3: picks him up to keep going")
};

/** How often the CPU strikes rather than grapples a standing opponent. */
UENUM(BlueprintType)
enum class ENMAIStrikeGrappleMix : uint8
{
	Striker UMETA(ToolTip = "0: strikes 800 per mille"),
	StrikeLeaning UMETA(DisplayName = "Strike-Leaning", ToolTip = "1: strikes 600"),
	Balanced UMETA(ToolTip = "2: strikes 500"),
	GrappleLeaning UMETA(DisplayName = "Grapple-Leaning", ToolTip = "3: strikes 400"),
	Grappler UMETA(ToolTip = "4: strikes 200")
};

/** How well he defends, against strikes or against grapples. */
UENUM(BlueprintType)
enum class ENMAIDefence : uint8
{
	Excellent UMETA(ToolTip = "0: blocks a basic strike 950 per mille, counters a grapple attempt 900, escape mash x1.0"),
	Good UMETA(ToolTip = "1: 700 / 600, escape x0.85"),
	Poor UMETA(ToolTip = "2: 500 / 300, escape x0.70"),
	Never UMETA(ToolTip = "3: never (no roster wrestler)")
};

/** How hard the CPU presses. */
UENUM(BlueprintType)
enum class ENMAIAggression : uint8
{
	Relentless UMETA(ToolTip = "0: attack chance x1.1, runs at him from afar 900 per mille, counters x0.85"),
	Aggressive UMETA(ToolTip = "1: x1.0, 700, counters x0.95"),
	Balanced UMETA(ToolTip = "2: x0.9, 500, counters x1.0"),
	Cautious UMETA(ToolTip = "3: x0.8, 300, counters x1.05"),
	Passive UMETA(ToolTip = "4: x0.7, 100, counters x1.1: waits and counter-punches")
};

/** What the CPU does about the outside. */
UENUM(BlueprintType)
enum class ENMAIRingsideStyle : uint8
{
	StaysInRing UMETA(DisplayName = "Stays In The Ring", ToolTip = "0: follows him out 50 per mille, back in at a 10 count's 4"),
	RarelyGoesOut UMETA(DisplayName = "Rarely Goes Out", ToolTip = "1: follows him out 100"),
	BrawlsOutside UMETA(DisplayName = "Brawls Outside", ToolTip = "2: follows him out 400, stays out longer, crowd weapons when both are on the floor"),
	Hardcore UMETA(DisplayName = "Hardcore (Weapons)", ToolTip = "3: follows him out 600, fetches and keeps using weapons"),
	HighFlyer UMETA(DisplayName = "High-Flyer (Dives Out)", ToolTip = "4: rarely follows him out (100) but dives at him outside 600 per mille instead of 200")
};

/** How often the CPU taunts. */
UENUM(BlueprintType)
enum class ENMAITaunting : uint8
{
	Often UMETA(ToolTip = "0: taunts at full chance"),
	Sometimes UMETA(ToolTip = "1: half as often"),
	Never UMETA(ToolTip = "2: never taunts")
};

/** What reaching into the crowd gets him. */
UENUM(BlueprintType)
enum class ENMAICrowdWeapons : uint8
{
	None UMETA(ToolTip = "0: the crowd never hands him one, and the CPU doesn't go for one"),
	Low UMETA(ToolTip = "1: handed one 333 per mille; the CPU's fetch chance x0.3"),
	Medium UMETA(ToolTip = "2: 500; x0.6"),
	Full UMETA(ToolTip = "3: always; x1.0 (every NM wrestler)")
};

/** After a whip, how often he steps over or drops under the returning runner. */
UENUM(BlueprintType)
enum class ENMAIWhipEvasion : uint8
{
	Normal UMETA(ToolTip = "150 per mille (NM's bytes 0, 1, 3, 4, 5)"),
	Often UMETA(ToolTip = "450 per mille (NM's byte 2)")
};

/** One strike of VPW2's grapple combo: the strike, the block (move + 2) and the last hit's variant (move + 4). */
USTRUCT(BlueprintType)
struct FNMComboStrike
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ToolTip = "The base slot: 45 no direction, 50 up, 55 down, 60 left, 65 right.")) int32 Slot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo") FName BlockAnim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo") FName FinalAttackerAnim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ToolTip = "The move row of the last hit, when it has its own (WCW/nWo Revenge's strike + 2). None: the strike's own row.")) FName FinalRecord;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo") FName FinalVictimAnim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ToolTip = "VPW2's flags of the strike (Final Flags: of the last hit): 1 = the defender can guess it, 524288 = it ends the combo.")) int32 Flags = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo") int32 FinalFlags = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ToolTip = "The move row of the block (the strike's move + 2), played by the blocker against the striker. Ogawa's blocks change spirit only.")) FName BlockRecord;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ToolTip = "The reversal class (the slot + 1 + class) by the defender's reversal style (0 to 5).")) TArray<int32> ReversalClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ToolTip = "The rows of the reversal move by class 0 to 3: the reverser plays its attacker animation, the striker its victim animation. Its Next Slot is VPW2's follow-up code: 0 the plain pair, 180 to 185 or an odd 187 to 203 the strike counter, an even 186 or more the reverser's strike.")) TArray<FName> ReversalRecords;
};

/** Whose rules a grapple combo plays by (FNMComboData::Rules). */
UENUM(BlueprintType)
enum class ENMComboRules : uint8
{
	VPW2 UMETA(DisplayName = "Virtual Pro-Wrestling 2", ToolTip = "VPW2's: B in a strong front lock-up by a Combo fighter, or any by a Shoot fighter. The defender holds the strike's direction just before it lands: a block, or by a growing chance a reversal (always on the last hit). The finisher's reversal: his direction held at the end of the lead-in, 50 %."),
	Revenge UMETA(DisplayName = "WCW/nWo Revenge", ToolTip = "WCW/nWo Revenge's: B in a strong front lock-up, whatever his Fighter Type. The defender presses R in the 2 frames before a strike lands (against SPECIAL only 1 time in 4): a block, or on the last hit the reversal. The finisher's reversal: one try, his first A, B, L or R in the lead-in, by his spirit (3 % to 50 %, doubled when he is in a heavier weight band).")
};

USTRUCT(BlueprintType, meta = (ToolTip = "The wrestler's grapple combo: the move that starts it, the guard while it waits for input, the finisher lead-ins, the strikes, and whose rules it plays by. Empty: no combo."))
struct FNMComboData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ToolTip = "Whose combo rules he plays by: VPW2's, or WCW/nWo Revenge's (B in a strong lock-up starts it whatever his Fighter Type; R defends).")) ENMComboRules Rules = ENMComboRules::VPW2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo") FName EntryAttacker;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo") FName EntryVictim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo") FName IdleAttacker;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo") FName IdleVictim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo") FName FinishAttacker;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo") FName FinishVictim;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo") TArray<FNMComboStrike> Strikes;
	bool IsSet() const { return !EntryAttacker.IsNone() && !IdleAttacker.IsNone(); }
};

/** Which game's swappable hand and finger models his hand shapes use. */
UENUM(BlueprintType)
enum class ENMHandSet : uint8
{
	NoMercy UMETA(DisplayName = "No Mercy", ToolTip = "No Mercy's models, for its one shared hand texture; variant 0 is the wrestler's own part."),
	VPW2 UMETA(DisplayName = "VPW2", ToolTip = "VPW2's models, for its separate hand and finger textures; every variant is a shared model."),
	WM2000 UMETA(DisplayName = "WrestleMania 2000", ToolTip = "WrestleMania 2000's tables and models (byte for byte VPW2's), for its separate hand and finger textures; at rest his own parts.")
};

/** Whose way a wrestler walks out (FNMWrestlerRow::WalkoutStyle). */
UENUM(BlueprintType)
enum class ENMWalkoutStyle : uint8
{
	NoMercy UMETA(DisplayName = "No Mercy", ToolTip = "His costume's theme and No Mercy's walk."),
	VPW2 UMETA(DisplayName = "Virtual Pro-Wrestling 2", ToolTip = "VPW2's walk, then he stands at the ring on his own stance move, to his Walk-out Theme."),
	Revenge UMETA(DisplayName = "WCW/nWo Revenge", ToolTip = "WCW/nWo Revenge's walk or run, to his Walk-out Theme."),
	WM2000 UMETA(DisplayName = "WWF WrestleMania 2000", ToolTip = "WrestleMania 2000's walk-in, to his Walk-out Theme, with his Titantron on the stage's big screen.")
};

UENUM(BlueprintType)
enum class ENMFighterType : uint8
{
	ProWrestler UMETA(DisplayName = "Wrestling", ToolTip = "Pro wrestling: his L counter stance is the wrestling one."),
	Combo UMETA(ToolTip = "The fighter's counter stance and the alternate ability layout; he skips the test of strength's bend, and the CPU strikes out of a lock-up 70 % of the time. VPW2: B in a strong front lock-up starts the grapple combo."),
	Shoot UMETA(ToolTip = "VPW2's shoot fighter: the fighter's counter stance; a strong grapple is the takedown into the mount, a weak lock-up uses the strong moves and B starts the combo; no test of strength.")
};

/** Whose CPU plays a wrestler when the computer controls him. No Mercy's everywhere else. */
UENUM(BlueprintType)
enum class ENMCpuRules : uint8
{
	NoMercy UMETA(DisplayName = "No Mercy", ToolTip = "No Mercy's CPU in every decision."),
	Revenge UMETA(DisplayName = "WCW/nWo Revenge", ToolTip = "WCW/nWo Revenge's CPU where the port has it: its three skill levels, its lock-up (the wait by his weight band, a change of position 1 time in 10, the whip 35 %, a combo fighter's B in a strong lock-up, else A or B with up, down or none), its strong or weak pick up close and at a hunched man, his two moves for a man down chosen by how hurt the man is, and the struggle of a grappled man or a combo's victim (A, B, L and R by his skill and health). No Mercy's in every other decision.")
};

/** How a wrestler stands: every stance of No Mercy, VPW2 and the two Def Jam games. */
UENUM(BlueprintType)
enum class ENMStance : uint8
{
	Wrestling UMETA(DisplayName = "No Mercy: Wrestling", ToolTip = "Animation set 0."),
	Shoot UMETA(DisplayName = "No Mercy: Shoot (MMA)", ToolTip = "Animation set 1: the shoot fighters' stance (VPW2's 8 shooters, such as its Naoya Ogawa)."),
	MartialArts UMETA(DisplayName = "No Mercy: Martial Arts", ToolTip = "Animation set 2."),
	Normal UMETA(DisplayName = "No Mercy: Normal", ToolTip = "Animation set 4."),
	Women UMETA(DisplayName = "No Mercy: Women", ToolTip = "Animation set 6; the women's run animations."),
	NMSet3 UMETA(DisplayName = "No Mercy: Unused set 3 (guard up)", ToolTip = "Animation set 3: fists raised, weight forward. In the game's files with no edit option, and no wrestler has it. VPW2's set 3 is the same files."),
	NMSet5 UMETA(DisplayName = "No Mercy: Unused set 5 (standing upright)", ToolTip = "Animation set 5: no edit option, no wrestler. The relaxed upright stand the menus show, and one walk for every direction. VPW2's set 5 is the same files."),
	VPW2Wrestling UMETA(DisplayName = "VPW2: Pro-wrestling", ToolTip = "VPW2's edit: Puroresu. Animation set 0: VPW2's own idle and four walks; the run and the block are the files No Mercy kept."),
	VPW2Shoot UMETA(DisplayName = "VPW2: Shoot", ToolTip = "VPW2's edit: Shuuto. Animation set 1: VPW2's own idle and side walks; No Mercy kept its forward and back walks."),
	VPW2MartialArts UMETA(DisplayName = "VPW2: Martial Arts (Kakutou)", ToolTip = "VPW2's edit: Kakutou. Animation set 2: VPW2's own idle and four walks."),
	VPW2Normal UMETA(DisplayName = "VPW2: King's Road (Oudou)", ToolTip = "VPW2's edit: Oudou, the option No Mercy calls Normal. Animation set 4: VPW2's own idle and one walk for every direction."),
	VPW2Women UMETA(DisplayName = "VPW2: Women", ToolTip = "VPW2's edit: Josei. Animation set 6: the idle is No Mercy's Women; one walk for every direction where No Mercy has six (No Mercy keeps VPW2's file)."),
	DJV0 UMETA(DisplayName = "Def Jam Vendetta 1: Method Man, Ludacris, Tank", ToolTip = "Clip A101 (A_D000). Stood in by Chukklez, Cruz, Dan G, Drake, Funkmaster Flex, Ghostface Killah, House, Ludacris, Manny, Method Man, Moses, N.O.R.E., Peewee, Scarface, Sketch, Snowman, Tank, WC, Zaheer. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	DJV1 UMETA(DisplayName = "Def Jam Vendetta 2: Proof, Joe Budden", ToolTip = "Clip A102 (A_D001). Stood in by Joe Budden, Proof. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	DJV2 UMETA(DisplayName = "Def Jam Vendetta 3: D-Mob, Steel, Deebo", ToolTip = "Clip A103 (A_D002). Stood in by Arii, D-Mob, Deebo, Omar, Steel. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	DJV3 UMETA(DisplayName = "Def Jam Vendetta 4: Redman, Ruffneck, Razor", ToolTip = "Clip A104 (A_D003). Stood in by Nyne, Pockets, Razor, Redman, Ruffneck. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	DJV4 UMETA(DisplayName = "Def Jam Vendetta 5: DMX, Spider, Iceberg", ToolTip = "Clip A105 (A_D004). Stood in by DMX, Headache, Iceberg, Spider. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	DJV5 UMETA(DisplayName = "Def Jam Vendetta 6: Briggs, Masa, Capone", ToolTip = "Clip A106 (A_D005). Stood in by Briggs, Capone, Keith Murray, Masa. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	DJV6 UMETA(DisplayName = "Def Jam Vendetta 7: unused (A107)", ToolTip = "Clip A107 (A_D006). In the game's files, but none of its 59 fighters stands in it. The standing loop only"),
	DJV7 UMETA(DisplayName = "Def Jam Vendetta 8: unused (A108)", ToolTip = "Clip A108 (A_D007). In the game's files, but none of its 59 fighters stands in it. The standing loop only"),
	DJV8 UMETA(DisplayName = "Def Jam Vendetta 9: unused (A109)", ToolTip = "Clip A109 (A_D008). In the game's files, but none of its 59 fighters stands in it. The standing loop only"),
	DJV9 UMETA(DisplayName = "Def Jam Vendetta 10: Deja, Carla, Opal", ToolTip = "Clip A110 (A_D009). Stood in by Carla, Deja, Opal, Penny, T'ai Monique. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY0 UMETA(DisplayName = "Fight for NY: Streetfighting 1 (Scarface, Manny, Trick)", ToolTip = "Clip A101 (A_B000). Stood in by Trick, Checho, Kimora, Scarface, O.E., Shadowy Figure, Starks, Manny. A created fighter with these styles, in the order learnt: Streetfighting; Streetfighting + Submissions; Streetfighting + Submissions + Wrestling; Streetfighting + Submissions + Martial Arts; Streetfighting + Wrestling; Streetfighting + Wrestling + Martial Arts. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY1 UMETA(DisplayName = "Fight for NY: Streetfighting 2 (Capone, N.O.R.E., Sticky)", ToolTip = "Clip A102 (A_B001). Stood in by Trejo, Capone, N.O.R.E., Sticky, Jervis. A created fighter with these styles, in the order learnt: Streetfighting + Kickboxing; Streetfighting + Kickboxing + Submissions; Streetfighting + Kickboxing + Wrestling; Streetfighting + Kickboxing + Martial Arts; Streetfighting + Martial Arts. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY2 UMETA(DisplayName = "Fight for NY: Kickboxing (Ludacris, Xzibit, Meca)", ToolTip = "Clip A103 (A_B002). Stood in by Meca, Chris, Xzibit, Santos, Ludacris, Shawnna, Teck. A created fighter with these styles, in the order learnt: Kickboxing; Kickboxing + Streetfighting; Kickboxing + Streetfighting + Submissions; Kickboxing + Streetfighting + Wrestling; Kickboxing + Streetfighting + Martial Arts; Kickboxing + Submissions; Kickboxing + Submissions + Wrestling; Kickboxing + Submissions + Martial Arts; Kickboxing + Wrestling; Kickboxing + Wrestling + Martial Arts; Kickboxing + Martial Arts. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY3 UMETA(DisplayName = "Fight for NY: unused (A104)", ToolTip = "Clip A104 (A_B003). In the game's files, but none of its 141 fighter records stands in it. The standing loop only"),
	FFNY4 UMETA(DisplayName = "Fight for NY: Submissions 1 (Masa, Slick Rick)", ToolTip = "Clip A105 (A_B004). Stood in by Masa, Slick Rick. A created fighter with these styles, in the order learnt: Submissions; Submissions + Streetfighting; Submissions + Streetfighting + Kickboxing; Submissions + Streetfighting + Wrestling; Submissions + Streetfighting + Martial Arts; Submissions + Martial Arts. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY5 UMETA(DisplayName = "Fight for NY: Submissions 2 (Ice-T, Skull)", ToolTip = "Clip A106 (A_B005). Stood in by Skull, Ice-T. A created fighter with these styles, in the order learnt: Submissions + Kickboxing; Submissions + Kickboxing + Wrestling; Submissions + Kickboxing + Martial Arts; Submissions + Wrestling; Submissions + Wrestling + Martial Arts. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY6 UMETA(DisplayName = "Fight for NY: Wrestling 1 (Cruz, Magic, Memphis Bleek)", ToolTip = "Clip A107 (A_B006). Stood in by Cruz, Magic, Memphis Bleek. A created fighter with these styles, in the order learnt: Wrestling; Wrestling + Martial Arts. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY7 UMETA(DisplayName = "Fight for NY: Wrestling 2 (D-Mob, Bonecrusher, Ghostface Killah)", ToolTip = "Clip A108 (A_B007). Stood in by House, Bubba Sparxxx, David Banner, Bonecrusher, Ghostface Killah, Comp, D-Mob, Snowman. A created fighter with these styles, in the order learnt: Wrestling + Streetfighting; Wrestling + Streetfighting + Kickboxing; Wrestling + Kickboxing; Wrestling + Submissions; Wrestling + Submissions + Martial Arts. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY8 UMETA(DisplayName = "Fight for NY: Martial Arts 1 (WC, Bless, Freeway)", ToolTip = "Clip A109 (A_B008). Stood in by Nyne, Elephant Man, WC, Bless, Rome, Warren G, Freeway, Lauren, Rollins, Prodigy. A created fighter with these styles, in the order learnt: Martial Arts; Martial Arts + Streetfighting; Martial Arts + Kickboxing; Martial Arts + Submissions; Martial Arts + Wrestling; the story's hero. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY9 UMETA(DisplayName = "Fight for NY: Martial Arts 2 (Havoc, Baxter)", ToolTip = "Clip A110 (A_B009). Stood in by Baxter, Havoc. A created fighter with these styles, in the order learnt: Martial Arts + Kickboxing + Wrestling. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY11 UMETA(DisplayName = "Fight for NY: Wrestling 3 (Crack, Blaze, Mack 10)", ToolTip = "Clip A112 (A_B00B). Stood in by Crack, Mack 10, Blaze, Shaniqua, Stingray, Jacob, Erick Sermon. A created fighter with these styles, in the order learnt: Wrestling + Streetfighting + Submissions; Wrestling + Streetfighting + Martial Arts; Wrestling + Kickboxing + Submissions; Wrestling + Kickboxing + Martial Arts. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY12 UMETA(DisplayName = "Fight for NY: Martial Arts 3 (Sean Paul, Crazy Legs, Lil' Flip)", ToolTip = "Clip A113 (A_B00C). Stood in by Sean Paul, Dan G, Crazy Legs, Lil' Flip. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY13 UMETA(DisplayName = "Fight for NY: Martial Arts 4 (Joe Budden, Solo, Carmen Electra)", ToolTip = "Clip A114 (A_B00D). Stood in by Solo, Joe Budden, Cindy Johnson, Carmen Electra. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY14 UMETA(DisplayName = "Fight for NY: Martial Arts 5 (Fam-Lay)", ToolTip = "Clip A115 (A_B00E). Stood in by Fam-Lay. A created fighter with these styles, in the order learnt: Martial Arts + Streetfighting + Submissions; Martial Arts + Streetfighting + Wrestling. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY15 UMETA(DisplayName = "Fight for NY: Martial Arts 6 (Crow, Lil' Kim, Flava Flav)", ToolTip = "Clip A116 (A_B00F). Stood in by Flava Flav, Crow, Lil' Kim, Pockets. A created fighter with these styles, in the order learnt: Martial Arts + Kickboxing + Submissions. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set"),
	FFNY16 UMETA(DisplayName = "Fight for NY: Martial Arts 7 (Doc, Bo, Chiang)", ToolTip = "Clip A117 (A_B010). Stood in by Bo, Chiang, Doc. A created fighter with these styles, in the order learnt: Martial Arts + Streetfighting + Kickboxing; Martial Arts + Submissions + Wrestling. The standing loop only: he walks, runs and blocks in No Mercy's Wrestling set")
};

/** Which game a stance comes from, and its number there. */
enum class ENMStanceGame : uint8 { NoMercy, VPW2, Vendetta, FightForNY };
struct FNMStanceSource
{
	ENMStanceGame Game = ENMStanceGame::NoMercy;
	int32 Index = 0;
};
PRJAKI_API FNMStanceSource NMStanceSource(ENMStance Stance);

/** His weight class, set from his weight when the match starts. */
UENUM(BlueprintType)
enum class ENMWeightClass : uint8
{
	Light UMETA(ToolTip = "The light bump off a run."),
	Medium UMETA(ToolTip = "The middle weight class."),
	Heavy UMETA(ToolTip = "Lifts not marked as able to lift a heavyweight fail on him; in a lock-up he tries the reversal without a button press, at 500 - 10 x the attacker's spirit lead per mille.")
};

/** How he gets into the ring (the edit's Ring Entry). */
UENUM(BlueprintType)
enum class ENMRingEntry : uint8
{
	Normal UMETA(ToolTip = "The normal ring entry."),
	Jump UMETA(ToolTip = "Jumps in (the normal entry while his health is under 128)."),
	OverTheTop UMETA(DisplayName = "Over the Top", ToolTip = "Over the top rope."),
	LeapFrog UMETA(DisplayName = "Leap Frog", ToolTip = "Leap frogs in (the normal entry while his health is under 128)."),
	FlipOver UMETA(DisplayName = "Flip Over", ToolTip = "Flips over (the normal entry while his health is under 128)."),
	Women UMETA(ToolTip = "The women's ring entry.")
};

/** The edit's Irish Whip Evasion: what L does as a whipped opponent runs at him. */
UENUM(BlueprintType)
enum class ENMWhipEvasionMove : uint8
{
	None UMETA(ToolTip = "No bit: L doesn't evade (the edit's No)"),
	Leapfrog UMETA(ToolTip = "Always the leapfrog (the edit's Yes)."),
	DropDown UMETA(DisplayName = "Drop Down", ToolTip = "Always the drop down."),
	Either UMETA(ToolTip = "The leapfrog with a direction held, else the drop down; the CPU holds one half the time.")
};

/** The edit's Turnbuckle Climbing. */
UENUM(BlueprintType)
enum class ENMClimbStyle : uint8
{
	Climb UMETA(ToolTip = "Climbs up the turnbuckle."),
	Jump UMETA(ToolTip = "Leaps up the turnbuckle.")
};

USTRUCT(BlueprintType)
struct PRJAKI_API FNMWrestlerRow
{
	GENERATED_BODY()

	FName StyledAnim(FName Field) const;
	int32 StanceSet() const;
	int32 StanceBitSet() const;
	FName StanceAnim(FName Field) const;
	FName StyledLying(int32 Posture) const;

	/** Def Jam: the idle stance and the front grab come from Def Jam. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gameplay", DisplayName = "Gameplay Style") ENMGameplayStyle GameplayStyle = ENMGameplayStyle::NoMercy;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity") FString ShortName;
	/** Nickname, e.g. STONE COLD. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity") FString Alias;
	/** No Mercy's wrestler id (high byte = group): what rivals point at. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity") int32 WrestlerId = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity") int32 RosterGroup = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity") int32 RosterIndex = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity") int32 SelectPage = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity", meta = (ToolTip = "The save's unlock bit for this wrestler; -1 = always available.")) int32 UnlockBit = -1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Identity") TArray<FNMCostumeStats> Costumes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rivals", meta = (ToolTip = "Who runs in against this wrestler (Ally / Enemy), with chances of 50, 30 and 20 percent. No Mercy's fight code never reads them.")) TArray<FNMWrestlerLink> Rivals;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rivals", meta = (ToolTip = "The second who walks in with him.")) FNMWrestlerLink AccompaniedBy;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story", meta = (ToolTip = "Championship's linked wrestler: the Women's title's partner of the player and of the rival, and a cast slot's Linked To Slot. A costume's own Story Partner wins. None: the story's Unlinked Partner (DA_Story).")) FNMWrestlerRef StoryPartner;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", meta = (ToolTip = "Which row of the reversal tables he uses (Heavy, Light-Heavy or Martial Arts).")) int32 CounterStyle = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", meta = (ToolTip = "0 to 4: his dive reach x 0.7, 0.85, 1, 1.15 or 1.3.")) int32 JumpDistance = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", meta = (ToolTip = "Set when the match starts: his weight / 42.")) int32 WeightBand = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", meta = (ToolTip = "0 expert, 1 normal, 2 novice: scales the damage a hold does to the body parts.")) int32 SubmissionSkill = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", meta = (ToolTip = "The object he fetches from the crowd 80 % of the time, + 1; 0 = random.")) int32 FavouriteObject = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style") int32 FavouriteSlot1 = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style") int32 FavouriteSlot2 = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", meta = (ToolTip = "Not 0: he has an entrance prop. 0 for the whole roster.")) int32 EntranceProp = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AI", DisplayName = "Strike / Grapple Mix", meta = (ToolTip = "The CPU's mix of strikes and grapples against a standing opponent.")) ENMAIStrikeGrappleMix StrikeGrappleMix = ENMAIStrikeGrappleMix::Balanced;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AI", meta = (ToolTip = "How hard the CPU presses: its attack chance, running at him from afar, and how often it counters.")) ENMAIAggression Aggression = ENMAIAggression::Passive;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AI", DisplayName = "Blocking & Counters", meta = (ToolTip = "The CPU blocking strikes and dives, and countering strikes.")) ENMAIDefence StrikeDefence = ENMAIDefence::Poor;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AI", DisplayName = "Grapple Reversals & Escapes", meta = (ToolTip = "The CPU countering grapple attempts and escaping holds.")) ENMAIDefence GrappleDefence = ENMAIDefence::Poor;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AI", DisplayName = "Ringside Style", meta = (ToolTip = "The CPU following him out, how long it stays out, weapons, diving outside.")) ENMAIRingsideStyle RingsideStyle = ENMAIRingsideStyle::StaysInRing;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AI", meta = (ToolTip = "How often the CPU taunts.")) ENMAITaunting Taunting = ENMAITaunting::Never;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AI|Style vs Opponent", DisplayName = "Hunched Opponent, Fresh", meta = (ToolTip = "What the CPU does to a hunched or rising opponent who is still fresh (health 100 or more of 255).")) ENMAIStandingStyle StyleVsHunchedFresh = ENMAIStandingStyle::Grapples;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AI|Style vs Opponent", DisplayName = "Hunched Opponent, Worn Down", meta = (ToolTip = "What the CPU does to a hunched or rising opponent who is worn down (health under 100 of 255).")) ENMAIStandingStyle StyleVsHunchedWorn = ENMAIStandingStyle::Grapples;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AI|Style vs Opponent", DisplayName = "Downed Opponent, Fresh", meta = (ToolTip = "What the CPU does to a downed opponent who is still fresh (health 100 or more of 255).")) ENMAIDownedStyle StyleVsDownedFresh = ENMAIDownedStyle::PickUp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AI|Style vs Opponent", DisplayName = "Downed Opponent, Worn Down", meta = (ToolTip = "What the CPU does to a downed opponent who is worn down (health under 100 of 255).")) ENMAIDownedStyle StyleVsDownedWorn = ENMAIDownedStyle::PickUp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AI", DisplayName = "Crowd Weapons", meta = (ToolTip = "The crowd's weapons: how often he is handed one, and how much the CPU wants one.")) ENMAICrowdWeapons CrowdWeapons = ENMAICrowdWeapons::Full;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AI", DisplayName = "Step Over Whipped Runner", meta = (ToolTip = "How often he steps over or drops under the opponent he just whipped, as he runs back.")) ENMAIWhipEvasion WhipEvasion = ENMAIWhipEvasion::Normal;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler", meta = (ToolTip = "Each joint's collision radius: half a per-joint factor times the larger horizontal size of that body part's model.")) TArray<float> JointRadii;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler", meta = (ToolTip = "Body type under 6 (set for Rock and Austin). Clear: sound 33 becomes 35, sound 32 gets the extra voice 180, and sounds above 170 are dropped.")) bool bBodyTypeUnder6 = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler", meta = (ToolTip = "Which body's swapped hand models the wrestler uses (Rock and Austin: 1).")) int32 HandBody = 1;
	/** Whose hand / finger swap models: a VPW2 wrestler's textures need VPW2's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler") ENMHandSet HandSet = ENMHandSet::NoMercy;
	/** No Mercy walk speed class 0..3 (index into the engine's walk speed tables). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler") int32 SpeedClass = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler", meta = (ToolTip = "His entrance walk's speed on No Mercy's stage, in No Mercy units per update (Rock 4, Austin 6, the women 3). His entrance's walk sequences are keyed at it; 0: not one of No Mercy's.")) int32 EntranceWalkSpeed = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrance", DisplayName = "Walk-out Style", meta = (ToolTip = "How he walks out: No Mercy's way (his costume's theme and walk), VPW2's (VPW2's walk, then he stands at the ring on his own stance move) or WCW/nWo Revenge's. A style other than No Mercy's walks out to his Walk-out Theme.")) ENMWalkoutStyle WalkoutStyle = ENMWalkoutStyle::NoMercy;
	/** The legacy "VPW2 Walk-out" box, read into Walk-out Style on load. */
	UPROPERTY() bool bVPW2Walkout = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrance", DisplayName = "Walk-out Theme", meta = (ToolTip = "The theme he walks out to when his Walk-out Style is VPW2's or Revenge's. None: he walks out in silence.")) TSoftObjectPtr<class UNMMusicTrack> WalkoutTheme;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ToolTip = "His voice on the clips that call for it: the first and the second shout (the clip's NM Event: Shout, Value 0 or 1). WCW/nWo Revenge's wrestlers have their own. Empty or None: silent.")) TArray<TSoftObjectPtr<class USoundBase>> Shouts;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrance", DisplayName = "Victory Poses", meta = (ToolTip = "His pose when he wins, picked as WCW/nWo Revenge picks its winner's: the fourth in SPECIAL; else by the last blow he took (15 to 21 the second, 22 or more the third) or, after a smaller one, by his health (128 or more the first, 64 to 127 the second, less the third). Empty: his victory taunt.")) TArray<FName> VictoryPoses;
	/** His whole body's size about his soles; a costume's own Body Scale wins. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler", DisplayName = "Body Scale", meta = (ClampMin = "0.5", ClampMax = "2.0", ToolTip = "His whole body's size as drawn, from his game's height rule: No Mercy 0.97 to 1.09, WCW/nWo Revenge 0.96 to 1.08, WrestleMania 2000 0.98 to 1.06, Virtual Pro Wrestling 2 0.98 to 1.06. Taller wrestlers get the larger numbers. 1 draws him as built. A costume's own Body Scale, when set, is used instead.")) float BodyScale = 1.f;
	float BodyScaleFor(int32 Costume) const
	{
		const float C = Costumes.IsValidIndex(Costume) ? Costumes[Costume].BodyScale : 0.f;
		return C > 0.f ? C : BodyScale > 0.f ? BodyScale : 1.f;
	}
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrance (VPW2)", DisplayName = "Name Call", meta = (ToolTip = "The ring announcer's call of his name in VPW2's hall. None: the announcer calls the corner without a name.")) TSoftObjectPtr<class USoundWave> HallNameCall;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", DisplayName = "Fighter Type", meta = (ToolTip = "His fighting style: Wrestling, Combo, or Shoot (VPW2's shoot fighter).")) ENMFighterType FighterType = ENMFighterType::ProWrestler;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", DisplayName = "CPU Rules", meta = (ToolTip = "Whose computer opponent plays him when the CPU controls him: No Mercy's, or WCW/nWo Revenge's (its lock-up, its strong or weak grapple pick, his moves for a man down, and the struggle when grappled or in a combo). No Mercy's in every other decision.")) ENMCpuRules CpuRules = ENMCpuRules::NoMercy;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style") ENMStance Stance = ENMStance::Wrestling;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", DisplayName = "Weight Class") ENMWeightClass WeightClass = ENMWeightClass::Medium;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", DisplayName = "Irish Whip Ability", meta = (ToolTip = "Every No Mercy wrestler has it. Whipping: with it he swings the opponent round first; without it he lets go with no turn. Whipped: without it he won't run unless the whipper has SPECIAL and he doesn't; with it he can hold the ropes or counter out of the corner, and reverse a whip.")) bool bIrishWhipAbility = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", DisplayName = "Ring Entry") ENMRingEntry RingEntry = ENMRingEntry::Normal;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", DisplayName = "Irish Whip Evasion") ENMWhipEvasionMove WhipEvasionMove = ENMWhipEvasionMove::Either;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", DisplayName = "Turnbuckle Climbing") ENMClimbStyle ClimbStyle = ENMClimbStyle::Climb;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", DisplayName = "Mount Instead Of Pin", meta = (ToolTip = "VPW2: the pin button at a lying opponent climbs on for the mount instead of the cover. All 18 of VPW2's shoot fighters and 5 others have it.")) bool bMountInsteadOfPin = false;
	/** VPW2's grapple combo: B in a front lock-up (a Shoot fighter's, or a Combo fighter's strong one). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style") FNMComboData Combo;
	uint32 Params34Word() const;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler") TSoftObjectPtr<USkeletalMesh> Mesh;
	TSoftObjectPtr<USkeletalMesh> MeshForCostume(int32 Costume) const
	{
		return Costumes.IsValidIndex(Costume) && !Costumes[Costume].Mesh.IsNull() ? Costumes[Costume].Mesh : Mesh;
	}
	bool IsModular(int32 Costume) const;
	bool HasBody() const;
	int32 AkiBodyType(int32 Costume, const class UNMAkiLibrary** OutLibrary = nullptr) const;
	int32 HandBodyFor(int32 Costume) const;
	USkeletalMesh* BodyForCostume(int32 Costume, bool bEntrance = false) const;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AI", meta = (ToolTip = "The moveset slots whose move is marked as preferred.")) TArray<int32> AIPreferredSlots;
	/** The base animations outside paired moves. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler") FNMBaseAnims Anims;	/* Offence / defence per body part and health regen. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spirit", meta = (ToolTip = "Offence per body part (head, body, arms, legs, flying). Defence: the same for defence. Regen: the health he regains.")) TArray<int32> Offence;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spirit") TArray<int32> Defence;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spirit") int32 Regen = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "KO", meta = (ToolTip = "Whether he can bleed (taken off the cut chance; 0 = never bleeds). Regen Bleeding: health regained every 90 idle updates while bleeding. Bloody Spirit: 0, 1 or 2 adds -1, 0 or +1 to every spirit change while bleeding. KO Recovery: 0 to 3, recovering at 17, 17, 12 or 8.")) int32 Bleed = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "KO") int32 RegenBleeding = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "KO") int32 BloodySpirit = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "KO") int32 KORecovery = 2;
	/** Def Jam: Fight for NY's blood and sweat on this wrestler. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "KO", DisplayName = "Def Jam Fight for NY Blood and Sweat") bool bDefJamBloodSweat = false;
	/** Fight for NY's blood column: 0 sweats but never bleeds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "KO", DisplayName = "Def Jam Blood Type", meta = (ClampMin = 0, ClampMax = 3, EditCondition = "bDefJamBloodSweat")) int32 DefJamBloodType = 2;
	/** HUD name plate (name_<HudName>). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "HUD") FString HudName;
};

/** One wrestler (CH_*). */
UCLASS(BlueprintType)
class PRJAKI_API UNMWrestlerData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** The key the front end and -NMP1= use (TheRock). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler") FName CharacterId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler", meta = (ShowOnlyInnerProperties)) FNMWrestlerRow Attributes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves") TObjectPtr<UNMMoveset> Moveset;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Front End", meta = (ToolTip = "WrestleMania 2000's select screen: his stand, then the two clips it plays now and then."))
	TArray<TSoftObjectPtr<UAnimMontage>> SelectScreenClips;

	virtual void PostLoad() override;
};

/** Every wrestler the game knows (DA_NM_Roster). */
UCLASS(BlueprintType)
class PRJAKI_API UNMRosterData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Roster") TArray<TSoftObjectPtr<UNMWrestlerData>> Wrestlers;

	static UNMRosterData* Get();
	UNMWrestlerData* FindWrestler(const FString& CharacterId) const;
};

/** Fills a data asset's properties from JSON (Scripts/prjaki_import.py). */
UCLASS()
class PRJAKI_API UNMDataImportLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "NM") static bool FillFromJson(UObject* Asset, const FString& Json);
	/** Takes the fingers' joints from each mesh's own bind. Returns the bones set. */
	UFUNCTION(BlueprintCallable, Category = "NM") static int32 UseMeshFingerJoints(USkeleton* Skeleton);
	/** Joins the mesh's extra bones (a Def Jam face's) to the skeleton. Returns how many, -1 if it doesn't fit. */
	UFUNCTION(BlueprintCallable, Category = "NM") static int32 MergeMeshBones(USkeletalMesh* Mesh, USkeleton* Skeleton);
	/** Gives a remade parameter collection back the ids its materials still hold, so they compile. Returns the parameters changed. */
	UFUNCTION(BlueprintCallable, Category = "NM") static int32 MatchCollectionIds(class UMaterialParameterCollection* Collection, class UMaterial* From);
	/** Adds the champion's belt socket to every roster body that lacks it. Returns the meshes to save. */
	UFUNCTION(BlueprintCallable, Category = "NM") static TArray<USkeletalMesh*> AddBeltSockets();
	/** Adds the entrance item sockets to every roster body that lacks them. Returns the meshes to save. */
	UFUNCTION(BlueprintCallable, Category = "NM") static TArray<USkeletalMesh*> AddItemSockets();
	/** A body mesh's sockets as JSON, so a re-import keeps sockets nudged in the editor. */
	UFUNCTION(BlueprintCallable, Category = "NM") static FString SaveMeshSockets(USkeletalMesh* Mesh);
	/** Puts back what SaveMeshSockets wrote. Returns how many sockets it set; the caller saves the mesh. */
	UFUNCTION(BlueprintCallable, Category = "NM") static int32 RestoreMeshSockets(USkeletalMesh* Mesh, const FString& Saved);
};

/** One recording a weapon can play, with its pitch and volume ranges. */
USTRUCT(BlueprintType)
struct FNMWeaponSound
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound") TSoftObjectPtr<class USoundBase> Sound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound") float PitchMin = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound") float PitchMax = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound") float VolumeMin = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound") float VolumeMax = 1.f;
};

/** The game a weapon comes from; an arena ticks the games whose weapons its crowd hands out. */
UENUM(BlueprintType, meta = (Bitflags))
enum class ENMWeaponPool : uint8
{
	NoMercy UMETA(DisplayName = "WWF No Mercy"),
	VPW2 UMETA(DisplayName = "Virtual Pro Wrestling 2"),
	FightForNY UMETA(DisplayName = "Def Jam: Fight for NY"),
	Revenge UMETA(DisplayName = "WCW/nWo Revenge"),
	WM2000 UMETA(DisplayName = "WWF WrestleMania 2000"),
};

USTRUCT(BlueprintType, meta = (ToolTip = "A kind of object that can be picked up and used: its class, its contact points, whether the crowd hands it over."))
struct FNMWeaponRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Object") int32 Type = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Object") FString WeaponName;
	/** Anim class: every object anim is base + class (or + 3 / 5 / 7 class). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Object") int32 ClassIndex = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Object") int32 ContactPoints = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Object", meta = (ToolTip = "The contact points, in the object's own frame (x, y up, z): the swing's hit circle runs through the nearest and farthest of them.")) TArray<FVector> ContactRaw;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Object") bool bCrowd = false;
	/** The game it comes from: handed out only in arenas that tick it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Object") ENMWeaponPool Pool = ENMWeaponPool::NoMercy;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Object", meta = (ToolTip = "Where the held object sits relative to the hand (No Mercy's units).")) FVector GripOffset = FVector::ZeroVector;
	/** Generic records FirstRecord + k: swing, strong swing, running swing, ground strike, thrown. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Object") int32 FirstRecord = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Object", meta = (ToolTip = "For a weapon of another game: the move row for each use (0 swing, 1 strong swing, 2 running swing, 3 ground strike, 4 thrown). An entry that is None or missing falls back to First Record + its number, and with no First Record to the swing's: VPW2 has no thrown record.")) TArray<FName> Records;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ToolTip = "The No Mercy weapon type whose sounds it plays (swing hit, thrown hit, lands, kicked, a body lands on it); -1 = its own type.")) int32 SoundType = -1;
	/** Its own recordings, one picked at random per play; an empty set uses the sound row's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound") TArray<FNMWeaponSound> StrikeSounds;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound") TArray<FNMWeaponSound> DropSounds;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound") TArray<FNMWeaponSound> GrabSounds;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound") TArray<FNMWeaponSound> BreakSounds;

	/** Hit points when new; each landed swing costs some and a knock-out blow breaks it. 0: it never breaks. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wear") int32 Durability = 0;
	/** Swing damage factor, scaled down as hit points run out. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wear") float DamageFactor = 1.f;
	/** The broken weapon's model parts: shown in place of Meshes once it breaks. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wear") TArray<TSoftObjectPtr<class UStaticMesh>> BrokenMeshes;
	/** Effects started when it breaks. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wear") TArray<TSoftObjectPtr<class UNiagaraSystem>> BreakEffects;

	/** On: held by HandGrip in the hand.R bone's space, not by No Mercy's GripOffset. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hand") bool bBoneGrip = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hand") FTransform HandGrip;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hand") FTransform HandGripBroken;
	/** The holder's clips with it in hand: 0 No Mercy's object anims, 1 / 2 Fight for NY's one- / two-handed set. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hand") int32 AnimSet = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Owners", DisplayName = "Always Given To", meta = (ToolTip = "These wrestlers get this object every time the crowd or an Aisle Weapon Draw gives them one, in an arena that ticks its game (WCW/nWo Revenge: Ken Dake's mallet).")) TArray<TSoftObjectPtr<class UNMWrestlerData>> AlwaysGivenTo;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Owners", DisplayName = "Runs In With It", meta = (ToolTip = "A run-in who is one of these wrestlers brings this object with him, in an arena that ticks its game (WCW/nWo Revenge: Sting's bat, La Parka's chair).")) TArray<TSoftObjectPtr<class UNMWrestlerData>> RunsInWith;
	/** The model's parts, one static mesh per part. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Object") TArray<TSoftObjectPtr<class UStaticMesh>> Meshes;
	/** The object's Blueprint: a crowd weapon spawns as this. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Object") TSoftClassPtr<class AActor> ActorClass;
};

/** Engine constants; the defaults are No Mercy's values. */
UCLASS(BlueprintType)
class PRJAKI_API UNMEngineConfig : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gameplay", meta = (ToolTip = "The Def Jam gameplay style's base animations. A field left None keeps the wrestler's own.")) FNMBaseAnims DefJamAnims;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match Start", meta = (ToolTip = "Each match type's start positions, No Mercy's by default; an arena may override a type's (its Start Position Overrides). Edit them around a ring with an NM Start Position Preview.")) TMap<ENMMatchKind, TObjectPtr<class UNMStartPositions>> StartPositions;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input") int32 HoldFrames = 8;
	/** Analog deflection counted as a D-pad direction (0..1). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input") float StickThreshold = 0.35f;

	/** The ambient occlusion look every arena uses unless its data names its own. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient Occlusion", DisplayName = "Ambient Occlusion Material")
	TSoftObjectPtr<class UMaterialInterface> AmbientOcclusionMaterial = TSoftObjectPtr<class UMaterialInterface>(FSoftObjectPath(NMAmbientOcclusion::DefaultLook()));

	/** Walk speeds per speed class (units / frame). Diagonals are x0.7071. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locomotion") TArray<float> WalkForward = { 4.5f, 5.25f, 6.f, 6.75f };
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locomotion") TArray<float> WalkBackward = { 3.4f, 3.7f, 4.f, 4.3f };
	/** Running = 2 x walk forward. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locomotion") float RunMultiplier = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locomotion", meta = (ToolTip = "How fast he turns toward the opponent, in degrees per frame.")) float TurnRate = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locomotion") float BodyRadius = 24.f;
	/** Rope line (wrestlers' centres stay within +-(RopeHalf - BodyRadius)). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ring") float RopeHalf = 230.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ring") float MatHeight = 90.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", meta = (ToolTip = "Animation sound event code to sound effect id (-1 = silent).")) TArray<int32> SoundCodeToSfx;

	/** A held this many updates makes a strong grapple. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple") int32 GrappleHoldUpdates = 9;
	/** Fallback when bones are unavailable: centre distance / half angle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple") float GrappleRange = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple") float GrappleHalfAngle = 35.f;
	/** The attacker's most turn toward the opponent per update in the reach. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple") float AttemptTurnRate = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple", meta = (ToolTip = "How long a weak hold lasts, in updates (Hold Timer Strong: a strong one).")) int32 HoldTimerWeak = 150;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple") int32 HoldTimerStrong = 210;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple", meta = (ToolTip = "The direction held this many updates while more than Turn Hold Min Angle off his facing turns both wrestlers, by Turn Hold Rate each update.")) int32 TurnHoldUpdates = 7;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple") float TurnHoldMinAngle = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple") float TurnHoldRate = 3.955f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple", meta = (ToolTip = "The victim's single reversal try (his first press of A, B, L or R in the hold): its success chance. Provisional: the game's own roll for it is not decoded yet.")) float ReversalChance = 0.25f;
	/** Pair push radius during a move: before / after the victim anim's contact frame. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple") float PairRadiusBefore = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple") float PairRadiusAfter = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple", meta = (ToolTip = "Lock-up: the attacker slides over Lockup Slide Frames to this distance from the victim (from the front; Lockup Back Distance from behind).")) float LockupFrontDistance = 73.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple") float LockupBackDistance = 53.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple") int32 LockupSlideFrames = 6;
	/** Frames a held lock-up waits for a command before it breaks. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Grapple") int32 GrappleHoldFrames = 90;
	/** Weak strikes: near slot below this distance, far slot at or beyond. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Strike") float StrikeNearDistance = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Strike") float StrikeRange = 110.f;
	/** Strike connects when the two animated pelvises are this close during the hit window. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Strike") float StrikeReach = 85.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Down") int32 DownFrames = 75;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Down") int32 DazedFrames = 40;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Strike", meta = (ToolTip = "Strike outcome weights by the victim's condition level 0 to 3, for strong hits. Weak Hit W0: for weak hits, row 1 (the first hit) to row 4 (the fourth or later hit in a row).")) TArray<int32> StrongHitW0 = { 900, 700, 500, 350 };
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Strike") TArray<int32> WeakHitW0 = {
		900, 800, 700, 550,   800, 700, 550, 450,   700, 550, 450, 400,   550, 450, 400, 200 };
	/** Condition thresholds for levels 0..3 (victim condition >= 128 / 64 / 32). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Strike") float ConditionMax = 255.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ToolTip = "No Mercy's singles camera: its vertical field of view.")) float CameraVerticalFOV = 33.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera") float CameraEase = 0.1f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera") float CameraDeadZone = 80.f;
};
