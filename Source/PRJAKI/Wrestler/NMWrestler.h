// PRJ AKI - a wrestler: fixed-step (30 Hz) fighter logic + interpolated presentation (Docs/NM_GrappleEngine.md)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Core/NMTypes.h"
#include "Core/NMData.h"
#include "Wrestler/NMAnimNotifies.h"
#include "Arena/NMProps.h"
#include "Wrestler/NMAnimInstance.h"
#include "NMWrestler.generated.h"

/** The prop / object action being played (state ObjectAction). */
enum class EObjAction : uint8 { None, Crowd, PickSteps, PickUp, PutDown, Throw, StepsUp, TableUp, TableDown, Catch, Place, Grab, Discard, StandLadder,
	AisleDraw };
/** How a state change takes effect, after NM's setters. */
enum class ENMSet : uint8 { Rerun, Next, Pair, PairRerun, Same };
enum class EFloorPair : uint8 { None, PullOut, Trip, TossIn, TossOver, ShortWhip, TossOntoTable, TossOffTable, ApronFromFloor };

class USkeletalMeshComponent;
class UNMAnimInstance;
class UNMEngineConfig;
class UAnimMontage;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FNMStateChanged, ANMWrestler*, Wrestler, ENMState, OldState, ENMState, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FNMMoveStarted, ANMWrestler*, Attacker, const FNMMoveRow&, Move);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FNMAnimEvent, ANMWrestler*, Wrestler, ENMEvent, Event, int32, Value);

UCLASS()
class PRJAKI_API ANMWrestler : public APawn
{
	GENERATED_BODY()

public:
	ANMWrestler();
	/** Late in the frame (after the pose is evaluated). */
	virtual void Tick(float DeltaSeconds) override;

	void InitWrestler(const UNMWrestlerData* InData, const UNMEngineConfig* InConfig, const FVector2D& GroundPos, float FacingDeg, int32 InSlot);
	void SetOpponent(ANMWrestler* InOpponent) { Opponent = InOpponent; }
	/** Match start, after SetOpponent. */
	void PreloadMoveAnims();
	bool IsPreloadPending() const { return bMovePreloadPending; }
	bool bMovePreloadPending = false;
	void SetRopes(class ANMRopes* InRopes) { RingRopes = InRopes; }
	void SetRing(class ANMRingActor* InRing);
	class ANMRingActor* GetRing() const { return Ring.Get(); }
	class ANMRopes* GetRopes() const { return RingRopes.Get(); }
	void UpdateRing(const TArray<TObjectPtr<class ANMRingActor>>& Rings);
	void ExpressInRing(const class ANMRingActor* To);
	const class ANMRingActor* GetExpressedRing() const { return ExpressedIn; }
	void SetProps(ANMPropManager* InProps) { Props = InProps; }
	ANMPropManager* GetProps() const { return Props; }
	/** A thrown object reached this wrestler (Height = above his base). */
	void ReceiveThrownObject(ANMObject* O, float Height);
	/** Walking up or down these ring steps. */
	bool IsOnSteps(int32 Index) const;
	/** The bodies a thrown weapon can hit: not busy, elevated or down; the apron guard always. */
	bool IsThrownTarget() const { return !(F80 & 0xD) || (State == ENMState::Apron && ApronStep == 5); }
	ENMLocation GetLocationArea() const { return Location; }
	ENMLocation GetOpponentArea() const;
	ANMObject* GetHeldObject() const { return HeldObject; }
	friend class ANMPropManager;
	friend struct FNMAISense;
	friend class ANMObject;
	/** The posed pelvis on the ground (NM x, z) - effect / sound positions. */
	FVector2D GetPelvisGround() const { return PelvisWorld(); }
	USkeletalMeshComponent* GetBodyMesh() const { return Mesh; }
	void DevForceKnockOut();
	/** The entrances, the logic not stepping. */
	void GetEntranceData(UAnimMontage*& OutWalk, UAnimMontage*& OutIdle, UAnimMontage*& OutPose, UAnimMontage*& OutTaunt, float& OutSpeed, int32& OutTron, int32& OutMusic, bool& bOutVPW2) const;
	/** His moveset's slot MoveSlot's attacker anim; null for none. */
	UAnimMontage* GetSlotMontage(int32 MoveSlot) const;
	void PlayEntranceAnim(UAnimMontage* Anim, bool bCarryPose = false, int32 BlendUpdates = 5);
	void StepEntranceEvents(UAnimMontage* Anim, int32 After, int32 Upto, bool bSounds);
	void EndEntranceHands();
	FVector GetEntrancePelvis() const;
	/** The sequence places him; this shows the frame. */
	void PresentEntranceAnim(float Seconds, float Wrap, float DeltaSeconds);
	void CarryEntrancePose(const FTransform& Before);
	/** Dev: up the corner post now. */
	void DevClimb(int32 Corner);
	void DevWhipRun(float Yaw, bool bStrong);
	ANMWrestler* GetOpponent() const { return Opponent; }

	/** One 30 Hz game update. */
	/** Both wrestlers, before either updates. */
	void BeginUpdate();
	static TArray<int32> UpdateOrder(const TArray<TObjectPtr<ANMWrestler>>& All, int32 Update);
	static void UpdatePairLeader(const TArray<TObjectPtr<ANMWrestler>>& All);
	/** This update's position in the order (0 = first). */
	int32 UpdateRank = 0;
	bool RunsAfter(const ANMWrestler* Other) const { return Other && !bRanThisUpdate; }
	static void RunUpdate(const TArray<TObjectPtr<ANMWrestler>>& All, int32 Update, TFunctionRef<void(int32)> Run,
		TFunctionRef<void()> StepObjects);
	/** This wrestler's handler ran this update, or a pair setter marked it. */
	bool HasRunThisUpdate() const { return bRanThisUpdate; }
	/** A state change asks for another handler pass in this update. */
	bool WantsRerun() const { return bRerun; }
	void FinishUpdate();
	/** The first update a partner I just paired can start in: the next one. */
	int32 NextUpdate(const ANMWrestler* Other) const { return FMath::Max(CurrentUpdate, Other ? Other->CurrentUpdate : 0) + 1; }
	bool IsPairLeaderState() const;
	bool bPairLeader = false;
	UPROPERTY() TObjectPtr<ANMWrestler> PairPartner;
	bool bWasLeaderState = false;
	bool bLeaderClear = false;
	/** The pelvis as posed by the last update's anim advance. */
	FVector2D PosedPelvis = FVector2D::ZeroVector;
	FVector2D BeginGround = FVector2D::ZeroVector;
	float PosedPelvisZ = 0.f, BeginBaseZ = 0.f;
	float PelvisLocalHeight(const UAnimMontage* Seq, float TimeSeconds) const;
	bool bPosedValid = false;
	/** The pose shown when the last update ended: clip, frame, base and facing. Every hit test reads the joints from it, wherever the
	 *  bodies have been moved since. */
	UPROPERTY() TObjectPtr<UAnimMontage> PosedAnim;
	int32 PosedFrame = 0;
	FVector2D PosedGround = FVector2D::ZeroVector;
	float PosedFacing = 0.f;
	/** A bone of that pose in the drawn world. */
	bool PosedBone(const TCHAR* Bone, FTransform& Out) const;
	/** Joint G (1 pelvis .. 19) of that pose in game space. */
	bool PosedJoint(int32 G, FVector& Out) const;
	/** Match over: the winner celebrates (victory taunt 0xEB) once he is free. */
	void StartVictory();
	void StepLogic(const FNMPadFrame& Pad, float CameraYawDeg, int32 Update);
	/** Ring ropes and wrestler-vs-wrestler pushes, after both stepped. */
	static void ResolveBodies(ANMWrestler* A, ANMWrestler* B, const UNMEngineConfig* Config);
	void UpdatePresentation(float Alpha, float DeltaSeconds);
	void TickMeshAfter(AActor* Driver) { Mesh->AddTickPrerequisiteActor(Driver); }

	UFUNCTION(BlueprintPure, Category = "NM") ENMState GetFighterState() const { return State; }
	UFUNCTION(BlueprintPure, Category = "NM") FVector2D GetGroundPos() const { return Ground; }
	UFUNCTION(BlueprintPure, Category = "NM") float GetFacing() const { return Facing; }
	UFUNCTION(BlueprintPure, Category = "NM") const FString& GetDisplayName() const { return Row.DisplayName; }
	/** His character data (CH_*: Attributes). */
	const FNMWrestlerRow& GetRow() const { return Row; }
	/** His Character Data asset (what a weapon row's wrestler lists name). */
	const UNMWrestlerData* GetWrestlerData() const { return Data; }
	bool IsAisleHidden() const { return bAisleHidden; }
	UFUNCTION(BlueprintPure, Category = "NM") float GetCondition() const { return Condition; }
	/** Lying in the looping part of a pin. */
	bool IsPinned() const { return bPinFlag; }
	int32 GetDisplayedSpirit() const;
	float GetSpirit() const { return Spirit; }
	bool IsSpiritFull() const { return (SpiritFlags & 2) != 0; }
	bool IsSpecial() const { return (SpiritFlags & 4) != 0; }
	bool IsDanger() const { return (SpiritFlags & 1) != 0; }
	int32 GetSpiritTimer() const { return SpiritTimer; }
	/** VPW2: the combo attacker's hits left while in the combo, else -1. */
	int32 GetComboHitsLeft() const { return State == ENMState::ComboAttacker ? ComboCount : -1; }
	bool IsRevengeCombo() const { return Row.Combo.Rules == ENMComboRules::Revenge; }
	/** SPECIAL was on when his current grapple began. */
	bool HadSpecialAtGrab() const { return bSpecialAtAttempt; }
	class USoundBase* GetShout(int32 Index) const;
	/** HUD change flash: +1 rise / -1 drop, updates left (6). */
	int32 GetSpiritFlashDir() const { return SpiritFlashDir; }
	int32 GetSpiritFlashLeft() const { return SpiritFlashLeft; }
	float GetMaxHealth() const { return MaxHealth; }
	/** Def Jam: Fight for NY's blood and sweat. */
	bool HasDefJamBloodSweat() const { return Row.bDefJamBloodSweat; }
	int32 GetDefJamBloodType() const { return Row.DefJamBloodType; }
	float GetFullHealth() const;
	float GetCurMoveDamage() const { return CurMove.Damage; }
	int32 GetCurMoveSlot() const { return CurMove.Slot; }
	bool IsCurMoveSubmission() const { return CurMove.bSubmission; }
	/** Playing the reversed side of a move: he reversed it. */
	bool IsCounterSide() const { return bCounterMove; }
	ENMLocation GetLocation() const { return Location; }
	/** A woman by No Mercy's own marks (the Women stance or ring entry). */
	bool IsWomanByStyle() const { return Row.Stance == ENMStance::Women || Row.Stance == ENMStance::VPW2Women || Row.RingEntry == ENMRingEntry::Women; }
	float GetBodyPart(int32 I) const { return BodyPart[FMath::Clamp(I, 0, 4)]; }
	int32 GetTiredPart() const { return TiredPart; }
	/** The wrestler's jump distance on a dive's reach. */
	float JumpScale() const { static const float Scale[5] = { 0.7f, 0.85f, 1.f, 1.15f, 1.3f }; return Scale[FMath::Clamp(Row.JumpDistance, 0, 4)]; }
	void SetDebugInstantFinisher(bool bOn);
	void SetDebugDamage(int32 Option);
	void SetDebugBleeding(bool bOn);
	/** A part's health as the anims and the speed read it. */
	float PartHealth(int32 I) const { return IsSpecial() ? 50.f : BodyPart[FMath::Clamp(I, 0, 4)]; }
	bool IsTired() const { return PartHealth(TiredPart) < 15.f; }
	const FString& GetHudName() const { return Row.HudName; }
	int32 GetRosterIndex() const { return Row.RosterIndex; }
	int32 GetCostume() const { return Costume; }
	UFUNCTION(BlueprintPure, Category = "NM") int32 GetHoldTimer() const { return HoldTimer; }
	float GetLookPitch() const { return LookPitch; }
	/** Name of the animation playing (e.g. "A_3391") and its current frame. */
	FName GetAnimName() const;
	int32 GetAnimFrame() const { return AnimFrame; }
	const TObjectPtr<UAnimMontage>& GetCurAnim() const { return CurAnim; }
	int32 GetShownFrame() const { return ShownFrame; }
	bool IsInHitReaction() const { return State == ENMState::HitReact || State == ENMState::KnockedOut || State == ENMState::Bleeding; }
	bool BoneTravel(const TCHAR* Bone, int32 FromFrame, int32 ToFrame, FVector& Out) const;
	bool BoneLocal(const TCHAR* Bone, int32 Frame, FVector& Out) const;
	/** The same at a time of the anim in seconds (clamped to it). */
	bool BoneLocalAt(const TCHAR* Bone, float Seconds, FVector& Out) const;
	/** World position of the hips (camera framing). */
	FVector GetFocusPoint() const;

	UPROPERTY(BlueprintAssignable, Category = "NM") FNMStateChanged OnStateChanged;
	UPROPERTY(BlueprintAssignable, Category = "NM") FNMMoveStarted OnMoveStarted;
	/** Every NM notify event the logic passes (impact, contact, reversal point, posture...). */
	UPROPERTY(BlueprintAssignable, Category = "NM") FNMAnimEvent OnAnimEvent;

	/** Debug: last decided action (HUD / logs). */
	FString LastAction;

	friend class ANMReferee;
	int32 GetLossFlags() const { return LossFlags; }
	void AddLossFlags(int32 F) { LossFlags |= F; }
	void ClearLossFlags(int32 F) { LossFlags &= ~F; }
	/** Pinned with the pinfall rule on (the official counts while it is set). */
	bool IsPinFlag() const { return bPinFlag; }
	/** The DQ winner (slot) after a weapon foul. */
	int32 GetFoulWinner() const { return FoulWinner; }
	/** An active participant (cleared on the loser). */
	bool IsLegal() const { return bLegal; }
	/** The guest referee's record. */
	bool IsGuestRef() const { return bGuestRef; }
	void SetGuestRef(bool bIn) { bGuestRef = bIn; if (bIn) { bLegal = false; } }
	/** Kneeling at a count: ordinary hits and grabs are refused. */
	bool IsRefKneeling() const { return State == ENMState::GuestRef && bRefKneel; }
	uint8 GetSideRole() const { return SideRole; }
	bool IsSecond() const { return SideRole == 1; }
	bool IsRunIn() const { return SideRole == 2; }
	bool IsRunInActive() const { return bRunInActive; }
	/** A run-in who has not come (no model, not in the match). */
	bool IsOffStage() const { return bOffStage; }
	/** On a side's man: his side's run-in has come. */
	bool HasRunInCome() const { return bRunInCame; }
	void MarkRunInCame() { bRunInCame = true; }
	/** This body is a second or a run-in of side Slot & 1. */
	void SetSideRole(uint8 InRole);
	/** The run-in comes. */
	void StartRunIn();
	bool MayStayInRing() const;
	ANMWrestler* PartnerBody() const;
	/** Run-in roll, after every health change. */
	void AfterHealthChange();
	bool IsLost() const { return (LossFlags & 1) != 0; }
	bool IsInMatch() const { return bInMatch; }
	void SetInMatch(bool bIn) { bInMatch = bIn; }
	int32 SwitchPreferSlot = -1;
	bool IsRumblePending() const { return bRumblePending; }
	void SetRumblePending(bool bIn) { bRumblePending = bIn; }
	bool IsRumbleRetiring() const { return bRumbleRetiring; }
	void SetRumbleRetiring(bool bIn) { bRumbleRetiring = bIn; }
	int32 GetNextEntrant() const { return NextEntrant; }
	void SetNextEntrant(int32 I) { NextEntrant = I; }
	int32 GetEntrantIndex() const { return EntrantIndex; }
	void SetEntrantIndex(int32 I) { EntrantIndex = I; }
	int32 GetCreditSlot() const { return CreditSlot; }
	void SetLostFlags90(int32 F) { LostFlags90 = F; }
	int32 GetEntryStep() const { return State == ENMState::Entry ? EntryStep : -1; }
	float GetEntryHeight() const { return State == ENMState::Entry ? BaseZOffset : 0.f; }
	void SetCostumeOverride(int32 C) { CostumeOverride = C; }
	/** His record starts state 0xA3. */
	void StartEntry(bool bCountdown);
	/** Step 10 of the entry, the port's way. */
	void BeginAsEntrant(int32 InSlot, int32 InEntrantIndex, ANMWrestler* InTarget);
	/** The body whose slot was taken: out of the match for good, hidden. */
	void Retire();
	/** May he go to the floor by himself? */
	bool MayGoToFloor() const;
	bool MayEnterRing() const;
	bool MayCrawlUp() const;
	bool AnimEndsOnFloor() const;
	bool RumbleMatch() const;
	class UNMRumble* Rumble() const;
	/** Every body of the match, this one included: C-right's candidates. */
	void SetBodies(const TArray<ANMWrestler*>& In) { Bodies.Reset(); for (ANMWrestler* B : In) { Bodies.Add(B); } }
	/** A foul waiting for the guest referee's call. */
	int32 GetPending8C() const { return Pending8C; }
	/** The referee's start signal 0x329F when FIGHT! comes. */
	void StartRefSignal();
	int32 GetRefState() const { return State == ENMState::GuestRef ? RefState : 0; }
	/** The wrestler whose update is running. */
	static ANMWrestler* Acting;
	void SetLegal(bool bIn) { bLegal = bIn; }
	/** A tag match's partner and team (team B = slots 2 and 3). */
	void SetTagTeam(ANMWrestler* InPartner, bool bInTeamB) { TagPartner = InPartner; bTeamB = bInTeamB; LegalUpdates = 0; LegalHealth = Condition; }
	ANMWrestler* GetTagPartner() const { return TagPartner; }
	bool IsTeamB() const { return bTeamB; }
	/** A tag kind (Tag, Ladder: Tag, Ironman: Tag). */
	bool IsTagKind() const;
	/** A tag kind without rule 0x40: one legal man a team, tags. */
	bool IsTagMatch() const;
	/** The tag flags and the help timer. */
	uint8 GetTagFlags() const { return TagF2; }
	int32 GetTagHelpTimer() const { return TagHelpTimer; }
	int32 GetLegalUpdates() const { return LegalUpdates; }
	float GetLegalHealth() const { return LegalHealth; }
	bool TagAllowedOut() const;
	bool TagHelpWindow() const;
	/** The illegal man may come in now (the HUD's GET IN!, the AI). */
	bool TagMayComeIn() const;
	int32 GetTagStateNumber() const;
	int32 GetTagStep() const { return TagStep; }
	/** His partner is in a pin or hold pair. */
	bool PartnerInPinOrHold() const { return (F96 & 0xC0) != 0 && !(F96 & 0x400); }
	/** The 30-second damage history moves on (each clock second). */
	void AdvanceDamageHistory();
	/** Pins taken this match (the kick-out formula adds 2 per pin). */
	int32 GetPinsTaken() const { return PinsTaken; }
	/** In a hold / pin: the escape / kick-out timer and the exit bits. */
	int32 GetEscapeTimer() const { return EscapeTimer; }
	int32 GetHoldBits() const { return HoldBits; }
	int32 GetSlot() const { return Slot; }
	bool IsOnLadder() const { return bOnLadder; }
	bool IsLadderToppling() const;
	bool IsAtLadderTop() const { return bLadderTop; }
	int32 GetLadderState() const { return State == ENMState::Ladder ? LadderState : 0; }
	int32 GetLadderLevel() const { return LadderLevel; }
	/** State 0xBD step 3: mashing for the prize (the HUD's TAP! prompt). */
	bool IsMashingForPrize() const { return State == ENMState::Ladder && LadderState == 0xBD && LadderStep == 3; }
	static FVector LadderSideNormal(const class ANMObject* L, int32 Side);
	/** State 0x8D: standing the ladder up. */
	bool IsStandingLadder() const { return State == ENMState::ObjectAction && ObjAction == EObjAction::StandLadder; }
	/** On a wall of the cage. */
	bool IsOnCage() const { return Location == ENMLocation::Cage; }
	int32 GetCageState() const { return State == ENMState::Cage ? CageState : 0; }
	int32 GetCageStep() const { return CageStep; }
	/** The wall he is at or last climbed (NM's record side 0..3). */
	int32 GetCageSide() const { return CageSide; }
	int32 GetCageF7() const { return CageF7; }
	/** The presses left at the top (0xC4) / the shaker's threshold (0xC8). */
	int32 GetCageD0() const { return CageD0; }
	/** Mashing at the top of the cage (the HUD's TAP! prompt). */
	bool IsMashingAtCageTop() const { return State == ENMState::Cage && CageState == 0xC4 && CageStep == 2; }
	/** A cage match. */
	bool IsCageMatch() const;
	/** The pelvis' height as last shown. */
	float GetShownPelvisHeight() const { return PosedPelvisZ; }
	FVector2D GetGround() const { return Ground; }
	/** The cage's shake rides the first slot on the cage. */
	float CageDrawnOffset() const;
	FString CageLogPart() const;
	/** The body-type voice flag (FNMWrestlerRow::bBodyTypeUnder6). */
	bool HasBodyTypeFlag() const;
	/** A hold's victim whose hurt part is below 10, else whose health is low. */
	bool RumbleBoost() const;

protected:
	UPROPERTY(VisibleAnywhere, Category = "NM") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "NM") TObjectPtr<USkeletalMeshComponent> Mesh;
	/** The swapped hand / finger models. */
	UPROPERTY(VisibleAnywhere, Category = "NM") TObjectPtr<class UNMHandParts> HandParts;

private:
	UAnimMontage* ResolveAnim(FName Name);
	UAnimMontage* BaseAnim(FName Field) const;
	/** Start an animation with No Mercy's blend bits. */
	void PlayAnim(UAnimMontage* Seq, bool bLoop, int32 Blend = 2, bool bForceAnchor = false);
	bool AnimAtLastFrame() const;
	bool AnimFinished() const { return AnimAtLastFrame(); }
	int32 AnimLengthFrames(const UAnimMontage* Seq) const;
	FVector2D PelvisGround(const UAnimMontage* Seq, float TimeSeconds) const;
	void EndPose(const UAnimMontage* Seq, float& OutPelvisHeight, bool& bOutFaceUp) const;
	int32 CommitAnimEnd();
	/** Next state from a posture code. */
	void ApplyPosture(int32 Posture, bool bPostureMap);
	void SettleFromPose(bool bPostureMap);
	bool AnalogDeflected(const FNMPadFrame& Pad) const { return Pad.IsHeld(ENMButton::Taunt); }

	void SetState(ENMState NewState, ENMSet How = ENMSet::Rerun);
	void RerunHandler();
	void ToIdle(bool bRebase = true, ENMSet How = ENMSet::Rerun);
	bool bRanThisUpdate = false;
	bool bRerun = false;
	bool bRunHandlerNow = false;
	bool bRanAfterSet = false;
	int32 EventsUpdate = -1;
	bool bSpiritEnded = false;
	bool bFinished = false;
	static bool LegacyLoop();
	/** Per-call work before the handler (it runs again on every re-run). */
	void HandlerPreamble(bool bFirstOfCall);
	void TickButtons(const FNMPadFrame& Pad);
	ENMDir PadDir(const FNMPadFrame& Pad) const;
	FVector2D StickToWorld(const FVector2D& Stick, float CameraYawDeg) const;

	void StepFree(const FNMPadFrame& Pad, float CameraYawDeg);
	/** The walk primitive, with the idle chain's turn to the target before it. */
	void StepWalk(const FNMPadFrame& Pad, float CameraYawDeg, bool bChangeAnims, const FVector2D* WorldDir = nullptr);
	void StepRun(const FNMPadFrame& Pad, float CameraYawDeg);
	/** Run target: side run at a rope, corner run, or toward the opponent. */
	bool PickRunTarget(const FNMPadFrame& Pad, float CameraYawDeg);
	/** Move by the run velocity, opponents, rope planes. */
	bool RunMove(bool bCanRebound);
	void StepRopes();
	bool WhipSpecialRoll() const;
	float RunSpeed() const;
	void StartRunStop();
	void AnchorBody();
	void StartStrike(ENMGrapple Kind, ENMDir Dir);
	void StepStrike();

	void StepGrappleStart(const FNMPadFrame& Pad, float CameraYawDeg);
	void StepGrappleAttempt();
	bool TryConnect() const;
	void StepLockup();
	void StepGrappleHold(const FNMPadFrame& Pad, float CameraYawDeg);
	void StepGrappleDecode(const FNMPadFrame& Pad, float CameraYawDeg);
	void StepGrappleBreak();
	void StepChangePosition();
	void StepMoveAttacker();
	int32 HoldTimerFor(const ANMWrestler* Victim) const;
	bool TryContinueBackHold();
	void ReceiveLockup(ANMWrestler* Attacker, bool bBack, float AttackerTargetFacing);
	void StepGrappled(const FNMPadFrame& Pad);
	void ReceiveMove(ANMWrestler* Attacker, const FNMMoveRow& Move, int32 StartUpdate, bool bAsCounter, ENMSet How = ENMSet::Next);
	void StepMoveVictim();
	void StartHoldPart();
	void EnterHoldVictim(ANMWrestler* Attacker);
	void StartHoldExit(int32 Bits);
	void StepHoldAttacker(const FNMPadFrame& Pad);
	bool TryTestOfStrength();
	void StepTestOfStrength(const FNMPadFrame& Pad);
	void BeginCarry();
	void StepCarryTurn();
	void StepCarryAttacker();
	void StepCarryVictim();
	class ANMReferee* Referee() const;
	uint32 MatchRuleWord() const;
	bool MatchNoCount() const;
	bool TryPin();
	void StepPinApproach();
	void StepPinCovered();
	void StartCoverPinLoop(int32 LoopAnim);
	void StartPinPart();
	bool TryDivePin(const FNMMoveRow& Dive);
	void StepDivePinAttacker();
	void EnterPinVictim(ANMWrestler* Att, bool bFromDive, ENMSet How = ENMSet::Rerun);
	void StepPinAttacker(const FNMPadFrame& Pad);
	void StepPinVictim(const FNMPadFrame& Pad);
	UAnimMontage* PinAnim(int32 K, bool bVictimHalf);
	void PinPairPush(int32 StepMask, ENMState PartnerPaired);
	int32 PinKickOutTime(const ANMWrestler* Att) const;
	int32 PinMashTick(const FNMPadFrame& Pad);
	void RecordDamage(float Dmg, const FNMMoveRow& Hit);
	int32 RecentHitDamage() const;
	bool SubmissionCounts(const ANMWrestler* Att) const;
	bool HoldRopeBreakAllowed() const;
	void OnHoldRopeBreak();
	void OnWeaponFoul(ANMWrestler* Victim);
	bool StepRefereeHooks(const FNMPadFrame& Pad);
	/** The post-match victory taunt 0x1B steps 4..6. */
	void StepVictoryTaunt();
	int32 VictoryTimer = 0;
	bool bVictoryPart2Done = false;
	bool bVictoryStance = false;
	bool bDevStartDone = false;
	bool bCornerShortWhip = false;
	int32 ShortWhipCorner = 0;
	bool bShortWhipReversed = false;
	bool bCageWhip = false;
	bool bCageRam = false;
	bool StartBackPair(bool bCUp);
	bool StartApronBackHold();
	void GrabConnects(ANMWrestler* V);
	void StepBackDrag(const FNMPadFrame& Pad, float CameraYawDeg);
	void StepBackDragged(const FNMPadFrame& Pad);
	void StepBackCarry(const FNMPadFrame& Pad, float CameraYawDeg);
	void StepBackCarried(const FNMPadFrame& Pad);
	void BackPairEnd(int32 Flags);
	int32 BackStep = 0;
	int32 Back9C = 0;
	                                    // The lift's hit bits: 0x10 a hit on the man he holds up, 4 a hit on him.
	UPROPERTY() TObjectPtr<ANMWrestler> BackHitter;
	FNMMoveRow BackHitRecord;
	bool bBackHitBehind = false;
	float BackDragDist = 0.f;
	FVector2D BackSlide = FVector2D::ZeroVector;
	int32 BackSlideLeft = 0;
	bool bBackApron = false;
	float BackTurn = 0.f;
	bool TryJoinDoubleTeam(ANMWrestler* V);
	bool TryDoubleCatch();
	static bool DoubleTeamOff();
	static void StartDoubleTeam(ANMWrestler* L, ANMWrestler* J, ANMWrestler* V, int32 Kind, bool bCatch);
	void StepDoubleTeamLead();
	void StepDoubleTeamJoin();
	void StepDoubleTeamVictim();
	void DoubleTeamPlace(ANMWrestler* V);
	bool DoubleTeamSlide(ANMWrestler* V);
	FVector2D DoubleTeamPoint(const FVector2D& P, float VFacing) const;
	void DoubleTeamCollide(ANMWrestler* P2, ENMState S2, ANMWrestler* P3, ENMState S3);
	const FNMMoveRow* DoubleTeamRow(int32 Kind, bool bCatch) const;
	UPROPERTY() TObjectPtr<ANMWrestler> TeamLeader;
	UPROPERTY() TObjectPtr<ANMWrestler> TeamJoiner;
	UPROPERTY() TObjectPtr<ANMWrestler> TeamVictim;
	int32 TeamKind = 0;
	bool bTeamSideB = false;
	bool bTeamBehind = false;
	bool bTeamCatch = false;
	int32 TeamStep = 0;
	int32 TeamSlideCount = 0;
	FVector2D TeamOffset = FVector2D::ZeroVector;
	FVector2D TeamSlideVel = FVector2D::ZeroVector;
	float TeamTurn = 0.f;
	float TeamTargetFacing = 0.f;
	FVector2D TeamSavedBase = FVector2D::ZeroVector;
	bool bDoubleCatch = false;
	UPROPERTY() TObjectPtr<ANMWrestler> CatchPartner;
	UPROPERTY() TObjectPtr<ANMWrestler> CatchOwner;
	int32 GrappleStartD0 = 0;
	int32 LockB2 = 0;
	bool IsShootFighter() const { return Row.FighterType == ENMFighterType::Shoot; }
	void StartShootTakedown();
	bool StartMountApproach();
	void StepShootTakedown();
	void StepShootTakedownVictim();
	void StepMountApproach();
	void StepMountApproached();
	void StepMount(const FNMPadFrame& Pad, float CameraYawDeg);
	void StepMounted(const FNMPadFrame& Pad, float CameraYawDeg);
	void EnterMountPair(bool bFaceDown);
	void MountLatch(const FNMPadFrame& Pad, float CameraYawDeg);
	void MountCrawl(const FNMPadFrame& Pad, float CameraYawDeg);
	bool MountStartMove(bool bReversal);
	void MountEnd(bool bPostureMap);
	void MountPlay(int32 Id, int32 Blend);
	const FNMMoveRow* MountRecord(int32 Index) const;
	int32 ShootStep = 0;
	int32 Mount2BA = 0;
	int32 MountTimer = 0;
	int32 MountLanded = 0;
	int32 MountConsec = 0;
	int32 MountDirs = 0;
	int32 MountBlocks = 0;
	int32 MountDir = 0;
	int32 MountClip = 0;
	int32 MountRec = 0;
	bool bMountFaceDown = false;
	bool bShootBack = false;
	bool bMountRoped = false;
	bool bTauntStickHeld = false;
	FVector2D ShootSlide = FVector2D::ZeroVector;
	float ShootTurn = 0.f;
	int32 ShootSlideLeft = 0;
	int32 MountApproachIndex = 0;
	bool CanStartCombo() const;
	void StartCombo();
	void StepComboAttacker(const FNMPadFrame& Pad, float CameraYawDeg);
	void StepComboVictim(const FNMPadFrame& Pad, float CameraYawDeg);
	void ComboLatch(const FNMPadFrame& Pad, float CameraYawDeg);
	void ComboEnd();
	int32 ComboCount = 0;
	int32 ComboGuesses = 0;
	int32 ComboBits = 0;
	int32 ComboLatched = 0;
	int32 ComboLatchDir = 0;
	int32 ComboCode = 0;
	int32 ComboSlot = 0;
	bool bComboFinal = false;
	bool bComboEnder = false;
	bool bComboFinishArmed = false;
	bool bComboReverse = false;
	bool bComboFinishTried = false;
	FVector2D ComboRevStep = FVector2D::ZeroVector;
	float ComboRevTurn = 0.f;
	int32 ComboRevAlignLeft = 0;
	bool bExactChain = false;
	void StepComboReversalAlign();
	int32 ComboSpecial = 0;
	const FNMMoveRow* ComboFinishMove() const;
	const FNMMoveRow* ComboReversalRecord(const ANMWrestler* Striker) const;
	void StartComboReversal(ANMWrestler* Striker);
	void LogComboContact(const ANMWrestler* Victim, const FVector2D& Target, bool bFirst, bool bLast);
	float ComboReach = 0.f;
	int32 ComboReachMine = 0;
	int32 ComboReachHis = 0;
	int32 ComboReachFrame = 0;
	FVector2D ComboStep = FVector2D::ZeroVector;
	float ComboTurn = 0.f;
	int32 ComboAlignLeft = 0;
	float MountTargetFacing = 0.f;
	void StartPostRam(int32 DirBits);
	void StepPostRam();
	void StepPostRammed();
	bool bPostRamApron = false;
	int32 PostRamStep = 0;
	int32 PostRam9C = 0;
	int32 PostRamDir = 0;
	int32 PostRamSide = 0;
	int32 PostRamAnim = 0;
	int32 PostRamSlideLeft = 0;
	FVector2D PostRamVel = FVector2D::ZeroVector;
	FVector2D Vel288 = FVector2D::ZeroVector;
	int32 FaceState = -1;
	void ApplyFaceState(int32 State);
	/** The attacker's impact FX and the victim's face FX. */
	void StepMoveFX();
	TWeakObjectPtr<class ANMMistFX> MoveFX;
	UPROPERTY() TObjectPtr<UAnimMontage> MoveFXAnim;
	int32 MoveFXFrame = -1;
	bool TryKnockOut(ANMWrestler* Att, const FNMMoveRow& Rec, int32 Kind, int32 Posture = -1);
	void StepKnockedOut(const FNMPadFrame& Pad);
	void StepBleeding();
	bool KOStateEnd();
	/** The face / chest textures get the blood decals. */
	void ApplyBloodLook();
	/** The lying loop of a posture code. */
	int32 LyingAnimOf(int32 Posture) const;
	int32 KOFlags = 0;
	int32 KOPosture = 46;
	bool bKOFaceDown = false;
	int32 KOStep = 0;
	int32 KOTimer = 0;
	int32 KOCount = 0;
	int32 KOHitType = 0;
	int32 HitFlags70 = 0;
	bool bKORecoverable = false;
	bool bBleedingFlag = false;
	bool bHeavyDown = false;
	int32 LastMoveTaken = -1;
	UPROPERTY() TArray<TObjectPtr<class UMaterialInstanceDynamic>> BloodMIDs;
	int32 Costume = 0;
	int32 LastBlendArg = 0;
	bool bReplayPose = false;
	bool bReplayPoseEnded = false;
	UPROPERTY() TObjectPtr<UAnimMontage> ReplayShownAnim;
	int32 ReplayFiredFrame = -1;
	int32 ReplaySoundFrame = -1;
	UPROPERTY() TObjectPtr<UAnimMontage> ReplaySoundAnim;
	int32 ReplayHandFrame = -1;
	UPROPERTY() TObjectPtr<UAnimMontage> ReplayHandAnim;
	int32 ObjLandBits = 0;
	UPROPERTY() TObjectPtr<UAnimMontage> ReplayFiredAnim;
public:
	/** The replay record of this update. */
	void CaptureReplayPose(struct FNMReplayPose& Out) const;
	void PresentReplayPose(const struct FNMReplayPose& A, const struct FNMReplayPose* B, float T, float DeltaSeconds, float Rate,
		bool bCut, class UNMMatchFX* FX);
	void PlayReplayPoseSounds(const struct FNMReplayPose& A, bool bCut, bool bMatchOver, bool bAnimSounds, class UNMMatchFX* FX);
	void BeginReplayPose();
	/** The replay ended: back to the logic pose (a cut). */
	void EndReplayPose();
	bool IsInReplayPose() const { return bReplayPose; }
	void SetEntranceBody(bool bOn);
	void SaveReelPresentation();
	void RestoreReelPresentation();
	/** LOSING IT! on the HUD. */
	bool IsLosingIt() const { return bHeavyDown; }
	bool IsBleeding() const { return bBleedingFlag; }
	/** Dev (console NMFFNYStick <slot>): stuck on the nearest barricade wall. */
	bool DevWallStick(bool bPost = false);
	int32 GetKOFlags() const { return KOFlags; }
	/** NM A2 (frames left of the anim) for the official's replay window. */
	int32 GetAnimFramesLeftNM() const { return AnimA2(); }
	/** The in-match replay frame of the current anim. */
	int32 ReplayCueFrame() const;
	bool ReplayEligible() const;
	/** The yaw being presented (the replayed body's facing during a replay). */
	float GetPresentedYaw() const;
	static FTransform DrawnActorTransform(const FVector2D& Ground, float Z, float GameYaw);
	int32 GetAnimFrameNM() const { return bAnimLoop ? AnimFrame : FMath::Min(AnimAge, AnimLengthFrames(CurAnim)); }
private:
	void StepHoldVictim(const FNMPadFrame& Pad, float CameraYawDeg);
	const FNMMoveRow* PickDiveRow() const;
	bool TryClimb(const FNMPadFrame& Pad, float CameraYawDeg);
	void StartClimb(int32 InCorner);
	void StepTurnbuckle(const FNMPadFrame& Pad);
	void StepDive();
	FVector DiveLimbPoint() const;
	bool DiveHitsStanding() const;
	/** An empty-handed strike's reach: one of the record's joints over the victim's head or pelvis. */
	bool StrikeContact() const;
	void LogHitTest(int32 Mode, const TArray<int32>& G, float Gap, bool bHit) const;
	/** The bodies a standing strike or a weapon swing can land on. */
	bool IsStrikeCandidate(const ANMWrestler* B) const;
	/** Guarding on the apron (R or L held there). */
	bool IsApronGuard() const;
	void StartApronGuard();
	/** The striking joints of the record in use. */
	TArray<int32> StrikeJoints() const;
	bool StrikeJoint(int32 G, FVector& Out, float& Radius) const;
	bool bRunCornerForce = false;
	bool bRunApronForce = false;
	ANMWrestler* RunGrappleReach() const;
	bool DiveContact() const;
	void StartDiveEscape(const FNMMoveRow& Dive);
	void ReceiveDiveHit(ANMWrestler* Attacker, const FNMMoveRow& Dive);
	void ReceiveBreak();
	void ReceiveChangePosition();

	void ReceiveHit(ANMWrestler* Attacker, const FNMMoveRow& Strike);
	/** Lying state 0x31 for a posture code 20..47: lying loop, down timer. */
	void GoDown(int32 Posture);
	/** Lying again after a hit, a roll or a drag while down: no new knock-down. */
	void ReturnToLying(int32 Posture);
	void PlayLyingLoop();
	void StartGetUp(bool bFromLying);
	/** Updates to stay down. */
	int32 DownTime() const;
	int32 DazeTime() const;
	int32 MashTick(const FNMPadFrame& Pad);
	UAnimMontage* NMAnim(int32 Id);
	const FNMMoveRow* FindMoveBySlot(int32 Slot) const;
	bool TryGroundStrike();
	void ReceiveGroundHit(ANMWrestler* Attacker, int32 AttackerFramesLeft, const FNMMoveRow& Hit);
	void ChangeSpirit(float Delta, bool bFromHit);
	void StepSpirit();
	/** Action 2: the DANGER / full / SPECIAL timer. */
	void StepSpiritTimer();
	/** Iron Man: health back to 60 at least, action 7. */
	void IronManFallReset();
	float HealthForRolls() const { return IsSpecial() ? MaxHealth : Condition; }
	float ComputeDamage(const ANMWrestler* Attacker, const FNMMoveRow& Hit) const;
	float ApplyHit(ANMWrestler* Attacker, const FNMMoveRow& Hit, bool bBlow = true);
	void StartTaunt(const FNMPadFrame& Pad);
	bool BeginTaunt(int32 TauntSlot, int32 Blend, bool bActivate);
	/** Action 5: FULL -> SPECIAL for 600 updates. */
	void ActivateSpecial(int32 TauntFrames);
	void StartCornerTaunt(int32 InCorner);
	bool TryCornerTaunt(const FNMPadFrame& Pad, float CameraYawDeg);
	void StepTaunt(const FNMPadFrame& Pad, float CameraYawDeg);
	void StartBlock();
	void StepBlock(const FNMPadFrame& Pad);
	/** A strike met the block from the front. */
	void BlockStrike(ANMWrestler* Attacker, const FNMMoveRow& Strike);
	void StepLegCaught(const FNMPadFrame& Pad);
	/** Start a paired move with this wrestler as attacker. */
	void StartPairMove(ANMWrestler* Victim, const FNMMoveRow& Move, int32 AttackerBlend, int32 VictimBlend, float Distance, bool bKeepAnim,
		ENMSet How = ENMSet::Pair);
	bool ReversalRoll(int32 Kind, const ANMWrestler* Att) const;
	/** The reversal-skill byte from the roster params. */
	int32 ReversalParam() const;
	/** Pair 0x64 / 0x65: the blocker's timed counter. */
	void StartStrikeCounter(ANMWrestler* Striker, const FNMMoveRow& Counter);
	/** Pair 0x69 / 0x6A: the leg catch. */
	void StartLegCatch(ANMWrestler* Kicker);
	/** The timed-block / struggle-R counter dispatch by the striker's slot. */
	bool TimedCounter(ANMWrestler* Attacker, const FNMMoveRow& Strike);
	/** His back is to the attack. */
	bool IsFacedAwayFrom(const ANMWrestler* From) const;
	void StartSidestep(ANMWrestler* From);
	/** A dazed man's counter to a strike from behind. */
	bool TrySidestep(ANMWrestler* Attacker, const FNMMoveRow& Strike);
	/** A dive met by a timed block or a daze counter: true when it misses. */
	bool CounterDive(ANMWrestler* Diver);
	/** Pair 0x66 / 0x67: a timed block of an object swing. */
	void StartWeaponBlock(ANMWrestler* Striker, bool bHoldSwing);
	void StepWeaponBlock();
	/** A timed block of the apron strike pulls the striker off the apron. */
	void StartApronYank(ANMWrestler* Striker);
	void StepApronYank();
	bool TryTableStrike();
	bool bTableStrike = false;
	bool bTableYanked = false;
	void StartTableYank(ANMWrestler* Striker);
	void StepTableYank();
	int32 WeaponBlockAnim = 0x308B;
	void BeginPairSlide(const FVector2D& Target, float TargetFacing, int32 Updates, bool bFirstStepNow = true);
	bool StepPairSlide();
	/** The victim side of an immediate counter (back escape, apron). */
	void StartImmediateCounter(ANMWrestler* Reverser, const FNMMoveRow& Rev, const TCHAR* What, int32 MyBlend = 1, int32 RevBlend = 1);
	int32 PickWhipDir(const FNMPadFrame& Pad, float CameraYawDeg) const;
	void StartWhip(const FNMPadFrame& Pad, float CameraYawDeg);
	void StepWhip();
	void StepWhipped();
	void WhipPlacePair();
	void StartCornerCrash();
	void StartCornerDaze(int32 C, bool bBack);
	bool TryDazeRingExit(int32 TouchedFaces);
	void StartRopeStagger(int32 Side);
	void StepRopeStagger(const FNMPadFrame& Pad);
	void StepCornerDazed(const FNMPadFrame& Pad);
	/** Posture 7 / 8: back into the corner daze loop at the corner base. */
	void EnterCornerPosture(int32 Posture, bool bKeepTimer);
	/** The base of corner C for the front / back variant. */
	FVector2D CornerBaseOf(int32 C, bool bBack) const;
	FVector2D CornerInset(int32 C, float Inset) const;
	/** A swing's sound and, for swings and thrown hits, the DQ check. */
	void WeaponHitEffects(ANMWrestler* Attacker);
	bool CornerRollFalls() const;
	void StartOverTop(bool bFromHang, bool bBehind, int32 Side);
	void StepOverTop();
	/** C-up + D-pad toward the touched rope / skirt / apron edge. */
	bool TryRingTransit(const FNMPadFrame& Pad, float CameraYawDeg);
	void StartRingExit(int32 Side);
	void StartClimbFromFloor(int32 Side);
	void StepRingTransit(const FNMPadFrame& Pad);
	void StepApron(const FNMPadFrame& Pad, float CameraYawDeg);
	void SettleOnApron(bool bHunch);
	void ApronCollide();
	bool CanStrike(const ANMWrestler* Attacker, const FNMMoveRow& Strike) const;
	void StartApronKnockOff(int32 ReactFlags);
	void StepApronRun(const FNMPadFrame& Pad, float CameraYawDeg);
	bool ApronRunMove(bool bCanStop);
	void StartApronRunStop();
	void StartApronRecoil();
	bool TryApronRunDive(const FNMPadFrame& Pad);
	void StepApronRunDive();
	bool bApronRunDive = false;
	bool TrySpringboard(const FNMPadFrame& Pad);
	void StepSpringboard();
	bool bSpringboard = false;
	/** A pressed standing against a rope with the opponent outside. */
	bool TryRopeOutside(const FNMPadFrame& Pad, float CameraYawDeg);
	bool TryApronDiveOut(const FNMPadFrame& Pad, float CameraYawDeg);
	bool TryApronDiveIn(const FNMPadFrame& Pad, float CameraYawDeg);
	void StepApronDiveIn();
	bool bApronDiveIn = false;
	/** Steered travel inside the dive's window. */
	void StepDiveTravel(int32 WFirst, int32 WLast);
	void StepRopeOutside();
	bool bRopeOutside = false;
	bool bRopeOutsideDive = false;
	FVector2D RopePlaceVel = FVector2D::ZeroVector;
	float RopePlaceTurn = 0.f;
	int32 RopePlaceLeft = 0;
	int32 ApronDiveTurnLeft = 0;
	bool bApronRunStopAfterStart = false;
	bool bApronRunMinus = false;
	/** Climbing the corner from the apron: the apron anims, no slide. */
	void StartApronClimb(int32 InCorner, bool bMinus, bool bFromRun);
	/** Nobody dazed in that corner, on its turnbuckle, or climbing it. */
	bool CornerFree(int32 C) const;
	bool bApronClimb = false, bApronClimbMinus = false, bApronClimbFast = false;
	UAnimMontage* ClimbDownAnim();
	int32 HeldClass() const { return HeldObject ? HeldObject->GetClassIndex() : -1; }
	UAnimMontage* HeldBaseAnim(FName Field) const;
	void ReleaseHeld(int32 Mode);
	void TakeObject(ANMObject* O);
	bool TryPropActions(const FNMPadFrame& Pad, float CameraYawDeg);
	bool TryHeldActions(const FNMPadFrame& Pad);
	bool TryAisleDraw(const FNMPadFrame& Pad, float CameraYawDeg);
	/** Broad action 0x8D, steps 1 and 2. */
	void StepAisleDraw(const FNMPadFrame& Pad);
	void ShowAfterAisle();
	bool TryMountLadder(const FNMPadFrame& Pad);
	void StartLadderState(int32 NMState);
	void StepLadderState(const FNMPadFrame& Pad);
	void StepLadderReach(const FNMPadFrame& Pad, bool bDown);
	bool AttachToLadder();
	void ReceiveLadderHit(ANMWrestler* Attacker, const FNMMoveRow& Strike);
	void StartLadderPull();
	void StartLadderFall(int32 NMState);
	void StepLadderFight(const FNMPadFrame& Pad);
	bool LadderStrikeReaches() const;
	bool StrikeLadder();
	int32 LadderAttachLevel = -1;
	bool bDiveLadderSlot = false;
	void ReleaseDiveLadderSlot();
	bool LadderFallLanded(bool bFoot) const;
	void DiveAtLadder();
	TWeakObjectPtr<UAnimMontage> LadderStruckAnim;
	int32 LadderStruckFrame = 0;
	int32 LadderHitBits = 0;
	TWeakObjectPtr<ANMWrestler> LadderHitBy;
	FNMMoveRow LadderHitRecord;
	int32 LadderPrevState = 0;
	int32 LadderCount = 0;
	int32 LadderDiveSlot = 0;
	int32 LadderRoll = 0, LadderPitch = 0;
	FQuat LadderLeanQ = FQuat::Identity, PrevLadderLeanQ = FQuat::Identity;
	float LadderDiveScale = 1.f;
	bool RunIntoLadder();
	void LadderRunCrash(int32 DownChance = 100);
	class ANMObject* LadderBodyTouched() const;
	void LeaveLadder();
	void LadderToGround();
	/** The upright ladder as a body circle. */
	void LadderPush(float Divisor);
	TWeakObjectPtr<class ANMObject> LadderTouched;
	int32 BodyTouch = -1;
	TWeakObjectPtr<class ANMObject> LadderObj;
	int32 LadderSide = 0;
	int32 LadderLevel = 0;
	int32 LadderState = 0;
	int32 LadderStep = 0;
	int32 LadderHold = 0;
	int32 LadderPresses = 0;
	bool bOnLadder = false, bLadderTop = false;
	float LadderTurnYaw = 0.f;
	float LadderFallVel = 0.f;
	bool TryCageClimbOn(const FNMPadFrame& Pad, float CameraYawDeg, bool bRun);
	bool TryCageShake(const FNMPadFrame& Pad, float CameraYawDeg, bool bRun);
	/** A tapped strike at a climber within 100, facing his wall: the leg grab. */
	bool TryCageLegGrab();
	/** B in a run with the opponent on the cage. */
	bool TryCageRunStrike();
	bool TryCagePull();
	void StartCagePull(ANMWrestler* Victim);
	void StartCageState(int32 NMState);
	void StepCageState(const FNMPadFrame& Pad);
	void StepCageClimbOn();
	void StepCageWall(const FNMPadFrame& Pad);
	void StepCageTop(const FNMPadFrame& Pad);
	void StepCageEscape();
	void StepCageStunned(const FNMPadFrame& Pad);
	void StepCageFall();
	void StepCageShake(const FNMPadFrame& Pad);
	void StepCageLegGrab();
	void StepCageHoldsOn();
	void StepCageRunStrike();
	void StepCageKick();
	void StepCagePuller();
	void StepCagePulled();
	void StepCageDive();
	void StepCageClimbDown();
	void StepCageRun();
	void StartCageRun(ANMWrestler* Victim, int32 Side);
	int32 CageClimbAnim(int32 Dir);
	/** The climb box collision: the pelvis sphere held inside. */
	int32 CageCollide(float Div);
	bool CageReaction(int32 Moving);
	int32 CageStunAnim() const;
	void CageToWall(bool bNewBase);
	void CageLanded();
	void CageApplyRecord(int32 Index, ANMWrestler* By);
	UAnimMontage* CageAnim(int32 Id);
	int32 CageState = 0, CageStep = 0;
	int32 CageSide = 0;
	FVector CageVel = FVector::ZeroVector;
	int32 CageE0 = 0;
	int32 CageD0 = 0, CageD2 = 0;
	int32 CageCC = -1;
	uint8 CageF7 = 0;
	int32 Cage84 = 0;
	int32 CageTimer = 0;
	int32 CageTouch = 0;
	int32 CageSlideLeft = 0;
	FVector2D CageSlideVel = FVector2D::ZeroVector;
	float CageSlideTurn = 0.f;
public:
	int32 GetAreaState() const { return State == ENMState::Backstage ? AreaState : 0; }
	int32 GetAreaStep() const { return AreaStep; }
	bool IsInAreaTransit() const { return State == ENMState::Backstage && (AreaState == 0xD0 || AreaState == 0xD1 || AreaState == 0xBE); }
	/** In 0xD0, or leaving through a door (0xBE step 0). */
	bool IsAreaPairOrLeaving() const { return State == ENMState::Backstage && (AreaState == 0xD0 || (AreaState == 0xBE && AreaStep == 0)); }
	void StartAreaLeave(int32 HideTimer, bool bRunner);
	void PlaceAtArrival(const FVector2D& Spot, float FacingDeg, int32 OrderRole, const FVector2D& RecordZeroVel);
	FVector2D GetAreaVel() const { return AreaVel; }
	/** Faces his target after an arrival. */
	void SetFacingNow(float Deg) { Facing = PrevFacing = Deg; }
	/** Shown at once where the area change put him. */
	void SnapAfterArrival();
	void DevPlaceAt(const FVector2D& At, float FacingDeg);
	/** Into a door wall: the run's or a knock-back's slam. */
	void StartWallSlam(const FNMFace& Face, bool bRun);
	/** At an area change for an entrant or run-in still coming. */
	void RestartEntryAtArea(const FVector2D& DoorSpot, float DoorFacingDeg);
	bool PlaceEntryInArea();
	void StepEntryInArea();
private:
	int32 BackstageProbe(const FNMPadFrame& Pad, float CameraYawDeg, FNMFace& OutDoor);
	bool TryBackstagePair(const FNMPadFrame& Pad, float CameraYawDeg);
	void StepBackstageState(const FNMPadFrame& Pad);
	void StepAreaPair();
	void StepAreaPaired();
	void StepAreaTransit();
	void StepWallSlam();
	int32 AreaState = 0, AreaStep = 0;
	int32 AreaTimer = 0;
	FVector2D AreaVel = FVector2D::ZeroVector;
	float AreaPairDist = 0.f;
	FNMFace AreaDoor;
	bool bAreaRunner = false;
	bool bSlamRun = false;
	int32 SlamAnimBase = 0;
	float CageClampHalf = 0.f;
	int32 CageClampSide = 0;
	int32 CageRun9C = 0;
	TWeakObjectPtr<ANMWrestler> CagePartner;
	bool TryIdleActions(const FNMPadFrame& Pad, float CameraYawDeg, bool bFromTaunt, bool bRPressEdge);
	void TryMockTaunt(const FNMPadFrame& Pad);
	void TauntForceOpponentCrawl();
	void StartCrawlToKnees();
	void StartObjectAction(EObjAction Action);
	void StepObjectAction(const FNMPadFrame& Pad);
	bool TryWeaponStrike(int32 K, bool bGround);
	bool WeaponSwingHits() const;
	bool WeaponSweepHits(const struct FNMWeaponHitNote& Note);
	UAnimMontage* WeaponSetAnim(int32 Clip) const;
	/** My swing landed (the attacker's side of the hit). */
	void WeaponSwingLanded(ANMWrestler* Victim);
	void BreakWeaponOnKnockOut(ANMWrestler* Victim);
	int32 WeaponSwingKind = 0;
	bool bWeaponKick = false;
	float LastBlowDamage = 0.f;
	float LastHealthLoss = 0.f;
	void LoseHealth(float Amount);
	FVector SweepPrev[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float SweepPrevTime = -1.f;
	const UAnimMontage* SweepPrevAnim = nullptr;
	void TryBreakTable();
	void BreakTableAtDamageFrame();
	void StepFall();
	int32 AnimFramesLeft() const { return CurAnim ? AnimLengthFrames(CurAnim) - 1 - AnimFrame : 0; }
	bool ProbeSegment(const FVector2D& V, FNMFace& Out) const;
	bool TryReachUnder();
	bool ReachUnderConnects() const;
	bool TryToss(const FNMPadFrame& Pad, float CameraYawDeg);
	bool TryShortWhip(int32 Dir);
	void StartFloorPair(EFloorPair Kind, const FNMFace& Face);
	void SetupFloorPair(EFloorPair Kind, const FNMFace& Face);
	FNMFace PendingFloorFace;
	void StepFloorPair();
	void StartWallCrash(const FNMFace& Face);
	static int32 SurfaceSfx(const FNMFace& Face);
	void PlaySurfaceImpact(const FNMFace& Face);
	void StepWallCrash(const FNMPadFrame& Pad);
	bool FFNYEnvironment() const;
	/** The game's state 0x37: thrown into a sticky wall. */
	void StartWallStick(const FNMFace& Face, bool bPost = false);
	void StepWallStick(const FNMPadFrame& Pad);
	void WallStuckHit(ANMWrestler* Attacker, const FNMMoveRow& Strike);
	/** My strong grab connected on an opponent stuck on a wall. */
	bool TryWallMove();
	const FNMMoveRow* PickWallMove(bool bPost, const FNMFace& Face, const FVector2D& OnPlane, float& OutShift);
	bool WallMoveFits(const FNMMoveRow& Move, const FNMFace& Face, const FVector2D& OnPlane, bool bPost, float MaxShift, float& OutShift) const;
	void WallMoveCloud(const UAnimMontage* Seq, bool bAttacker, bool bPelvisOnly, TArray<FVector2D>& Out) const;
	bool MeasureWallMove(const FNMMoveRow& Move) const;
	/** Measures one of my wall moves not measured yet. */
	void WarmWallMoves() const;
	int32 WallMoveMask(bool bPost) const;
	FNMFace PostWallFace(const FVector2D& From, const FNMFace* Met = nullptr) const;
	float WallStunRatio() const;
	enum : int32 { WallStuckHitStep = 20, WallStuckLoop, WallStuckRecover, WallStuckStruck, WallStuckKnockedOff };
	/** Stuck and open to the wall move. */
	bool IsWallStuck() const { return State == ENMState::WallCrash && (CrashStep == WallStuckLoop || CrashStep == WallStuckStruck); }
	/** In any step of the wall stick where a grab can reach him. */
	bool IsOnWall() const { return State == ENMState::WallCrash && (CrashStep == WallStuckHitStep || CrashStep == WallStuckLoop || CrashStep == WallStuckStruck); }
	const FNMFace* NearestStickyWall(const FVector2D& From, float& OutDist) const;
	/** The CPU's reader for the game's hold situation 5. */
	bool WallShoveYaw(float& OutYaw) const;
	static constexpr int32 WallMoveSlot = 0x300;
	static constexpr int32 WallMoveCount = 12;
	static constexpr int32 HotspotMoveSlot = 0x310;
	static constexpr int32 HotspotMoveCount = 8;
	bool TryHotspotAttack(const FNMPadFrame& Pad, float CameraYawDeg);
	float StuckTimer = 0.f;
	bool bStuckOnPost = false;
	TWeakObjectPtr<class ANMFFNYEntity> StuckEntity;
	TWeakObjectPtr<class UNMFFNYHotspotComponent> StuckHotspot;
	bool bWallEntityUsed = false;
	bool bHotspotMove = false;
	int32 LastHotspotSlot = 0;
	int32 LastWallSlot = 0;
	int32 StuckHits = 0;
	int32 StuckSlideLeft = 0;
	FVector2D StuckSlideStep = FVector2D::ZeroVector;
	float StuckTurnStep = 0.f;
	bool bWallMove = false;
	void StartPlaneSlide(const FNMFace& Face, int32 N, float AngOff, float Dist);
	/** The two rope planes perpendicular to the crossed side, out to +-530. */
	void SetTossFaceOverride(int32 CrossedSide);
	void SetCrossingOverride(int32 CrossedSide, float Plane);
	EFloorPair FloorPair = EFloorPair::None;
	bool bFloorPairAttacker = false;
	int32 FloorPairStep = 0;
	float FloorPairDist = 0.f;
	int32 FloorPairAxis = 0;
	FNMMoveRow FloorPairRow;
	bool bReachUnder = false;
	TArray<FNMFace> FaceOverride;
	FNMFace LastFace;
	bool bHasLastFace = false;
	bool TryRunEntry(const FNMPadFrame& Pad, float Heading);
	/** C-down beside a downed opponent steps over him. */
	bool TryStepOver(const FNMPadFrame& Pad, float CameraYawDeg);
	void StartRunEntry(int32 Kind, const FNMFace& Face, float Heading);
	void StepRunEntry();
	bool ProbeSphere(const FVector2D& V, float R, FNMFace& Out) const;
	/** The one-step face probe that refuses a run into a non-entry wall. */
	bool RunStartAllowed() const;
	int32 RunnerLyingContact() const;
	bool IsBehindBody(const ANMWrestler* Other) const;
	/** Every other present body, my target first. */
	TArray<ANMWrestler*, TInlineAllocator<8>> OtherBodies() const;
	/** The nearest body, standing or lying, that I touch in my own area. */
	ANMWrestler* RunContact();
	/** The run meets this body; true when that ends the run move. */
	bool RunMeetsBody(ANMWrestler* Body);
	/** A body or a standing ladder one run step ahead refuses the run. */
	bool RunBlocked();
	/** Every man on the apron within 66 of my pelvis is knocked off it. */
	void KnockApronMen(int32 ReactFlags);
	UAnimMontage* RunLoopAnim() const;
	int32 TransitAnimId = 0x2F4D;
	int32 RingExitAnim() const;
	int32 ApronEntryAnim() const;
	bool StepOverBody(const FNMPadFrame& Pad, float CameraYawDeg);
	/** The rope the walk touches with the direction held into it, or -1. */
	int32 RopeSideHeld(const FNMPadFrame& Pad, float CameraYawDeg) const;
	bool TryCornerDive(const FNMPadFrame& Pad, float CameraYawDeg);
	bool TryRopeMoonsault(const FNMPadFrame& Pad, float CameraYawDeg);
	bool TryTableDive(const FNMPadFrame& Pad, float CameraYawDeg);
	void StartRingDive(const FNMMoveRow& Dive, const FVector2D& Target, float Yaw, float InwardYaw);
	void StepRingDive();
	/** The flight of a dive that lands with his back to where he came from; a target angle past the limit is held at it. */
	void StepDiveFlight(TOptional<float> InwardYaw, float MinDistance, bool bDownOnly);
	bool bRingDive = false;
	float RingDiveInward = 0.f;
	bool bClimbTaunt = false;
	int32 EntryKind = 0;
	int32 EntryTurnLeft = 0;
	float EntryHeading = 0.f;
	bool bEntryCollide = false;
	float EntryDiv = 6.f;
	bool bHoppedOpponent = false;
	int32 CrashStep = 0;
	int32 CrashTurnLeft = 0;
	float CrashTurn = 0.f;
	bool bCrashTried = false, bCrashEscape = false;
	int32 OutsideCollide(float Div, uint32 JointMask);
	/** Both wrestlers in the same area (ring / outside). */
	bool SameArea() const;
	/** The announce table this wrestler is on (location 0x40). */
	class ANMAnnounceTable* TableUnderMe() const;
	float BaseZ() const;
	/** The base height at this update's start. */
	float PrevBaseZ = 0.f;
	FVector2D DiveLimbGround() const;
	void StartTreeOfWoe();
	void StepTreeOfWoe(const FNMPadFrame& Pad);
	void StartForcedRun();
	bool TryRunGroundStrike(const FNMPadFrame& Pad);
	/** The lying body ellipse: centre and the polar radius toward a point. */
	void LyingEllipse(const FVector2D& From, FVector2D& Centre, float& Radius) const;
	bool IsRunnerAtMe(float MinFacingDiff) const;
	void StartCatch(int32 CatchSlot);
	void StepCatchAttempt();
	bool IsRunFlag() const;
	/** A whipped runner, or one who took the first rope with A. */
	bool IsWhipLike() const { return bWhipped || bRopeHoldA; }
	int32 Params34() const { return int32(Row.Params34Word()); }
	/** The 0x22 strike router: Act 1 tap, 2 hold. */
	void RouteStrike(const FNMPadFrame& Pad, int32 Act);
	/** State 5: a runner's bump - 0x2E55 from behind. */
	void StartBump(bool bBehind);
	void StartEvade(const FNMPadFrame& Pad);
	void StepEvade();
	void StartRunUnder();
	void StepRunUnder();
	void StartCounterStance();
	void StepCounterStance();
	void StartCornerFlip(int32 C, bool bBoot);
	bool IsGroundStrikeTarget() const;
	/** The lying dives or the standing ones at this wrestler. */
	bool IsDiveLyingTarget() const;
	static bool DiveSlotLying(int32 Slot);
	void StartSlotStrike(const FNMMoveRow& Move);
	bool TryRunAttack(const FNMPadFrame& Pad);
	bool TryGroundGrapple(const FNMPadFrame& Pad, float CameraYawDeg);
	void StepGroundGrapple(const FNMPadFrame& Pad, float CameraYawDeg);
	void PathBegin(const FVector2D& Target);
	bool PathAdvance();
	int32 PathCollide(float Div, uint32 JointMask);
	bool TryPickUp();
	void StartPickUp();
	void StepPickUp(const FNMPadFrame& Pad);
	void StepPickedUp();
	/** Posture 4 in the ring / on the floor: state 0x32. */
	void StartHunched();
	void StepHunched(const FNMPadFrame& Pad, float CameraYawDeg);
	void StartCornerPull(bool bTree);
	void StepCornerPull();
	void StepCornerPulled();
	/** Closest point of a lying body (foot -> head segment) to a ground point. */
	FVector2D LyingBodyPoint(const FVector2D& From) const;
	void StepDown(const FNMPadFrame& Pad);
	void StepGetUp(const FNMPadFrame& Pad, float CameraYawDeg);
	void StartDazed();
	int32 ConditionLevel() const;

	const FNMMoveRow* FindMove(ENMGrapple Grapple, ENMButtonSlot Button, ENMDir Dir, float Distance = 0.f) const;
	float DistanceToOpponent() const;
	float YawToOpponent() const;
	bool OpponentInReach(float Range, float HalfAngleDeg) const;
	bool IsBehindOpponent() const;
	bool CanBeGrabbed(const ANMWrestler* By = nullptr) const;
	/** A grab from the floor at a man in the ring or on a table goes for his legs, whatever the reach looks like. */
	bool GrabsUnder() const;
	/** Whether my reach touches my current target in this update. */
	bool GrabTouches() const;
	/** The failed lift that replaces a move which cannot lift a heavyweight; false when the move may be done to him. */
	bool FailedLift(const FNMMoveRow& Picked, bool bBehind, FNMMoveRow& Out) const;
	bool TryCornerTurn();
	bool TryStepsDown(const FNMPadFrame& Pad, float CameraYawDeg);
	bool bTransitSteps = false;
	bool TryRollOver();
	/** The runner my catch takes in this update. */
	ANMWrestler* CatchReach() const;
	void TurnToward(float TargetYaw, float MaxStep);
	float WalkSpeed(bool bBackward) const;
	/** Per-axis walk step for a stick direction. */
	FVector2D WalkVelocity(const FVector2D& Move) const;
	/** The stride gate after the stick is released. */
	bool IsStrideHeld() const;
	void FireEvents(const FNMFrameNotifies& Notes);
	/** Pelvis on the ground (world) for the frame being shown. */
	FVector2D PelvisWorld() const;
	void BodyPush(float Divisor);
	void BodyPushAll(float Divisor);
	void PushAgainst(ANMWrestler* Other, float Divisor);
	/** Push divisor of the current state, 0 = no push. */
	float PushDivisor() const;
	bool IsStrikeTarget() const;
	float ShapeRadius(const FVector2D& Dir, FVector2D& OutCentre) const;
	/** The length and direction of a lying body, measured once an update. */
	void BodySpan(FVector2D& Centre, FVector2D& Axis, float& HalfLen) const;
	mutable FVector2D SpanCentre = FVector2D::ZeroVector, SpanAxis = FVector2D(1.f, 0.f);
	mutable float SpanHalf = 29.7f;
	mutable int32 SpanUpdate = -1;
	bool IsLyingShape() const;
	/** World collision against the ring. */
	int32 WorldCollide(float Div, uint32 JointMask, int32 AxisMask, ANMWrestler* DragPartner, bool bDragCutoff);
	/** The per-state world collision call. */
	void StateWorldCollide();
	void JointsAtFrame(const UAnimMontage* Seq, int32 Frame, TArray<FVector2D>& Out, bool bIndexed = false, TArray<float>* OutHeights = nullptr) const;
	/** Head look at the opponent's head (pitch only in the ring). */
	void UpdateHeadLook();

	FNMWrestlerRow Row;
	UPROPERTY() TObjectPtr<const UNMEngineConfig> Config;
	UPROPERTY() TObjectPtr<ANMWrestler> Opponent;
	/** The wrestler's asset; Row is its attributes, MoveTable its moveset as rows. */
	UPROPERTY() TObjectPtr<const UNMWrestlerData> Data;
	TArray<FNMMoveRow> MoveTable;
	TMap<int32, int32> MoveSlotIndex;
	UPROPERTY() TObjectPtr<UNMAnimInstance> AnimInst;
	struct FReelSaved
	{
		FNMAnimSnapshot Anim;
		FTransform Actor;
		FVector2D PrevGround = FVector2D::ZeroVector;
		float PrevFacing = 0.f, PrevBaseZ = 0.f;
		bool bBlendCorrectionPending = false;
	};
	FReelSaved ReelSaved;
	/** No Mercy's floor shadow: one flat ellipse per body part. */
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ShadowParts;
	void CreateShadows();
	void UpdateShadows();
	UPROPERTY() TMap<FName, TObjectPtr<UAnimMontage>> Base;
	/** The gameplay style's lying loops. */
	UPROPERTY() TArray<TObjectPtr<UAnimMontage>> StyleLoops;
	UPROPERTY() TArray<TObjectPtr<UAnimMontage>> StyleSitLoops;
	UPROPERTY() TMap<FName, TObjectPtr<UAnimMontage>> AnimCache;

	int32 Slot = 0;
	int32 CurrentUpdate = 0;
	int32 StateSetUpdate = -1;
	ENMState State = ENMState::Idle;
	int32 StateFrame = 0;

	FVector2D Ground = FVector2D::ZeroVector;
	/** The table he got on. */
	mutable TWeakObjectPtr<class ANMAnnounceTable> CurTable;
	FVector2D PrevGround = FVector2D::ZeroVector;
	float Facing = 0.f;
	float PrevFacing = 0.f;

	UPROPERTY() TObjectPtr<UAnimMontage> CurAnim;
	int32 AnimFrame = 0;
	int32 ShownFrame = 0;
	bool bAnimLoop = false;
	/** The loop's handler restarts it anchored at its end. */
	bool bLoopWrapAnchored = false;
	int32 WalkDir = -1;
	bool bPushWalk = false;
	bool bBlendCorrectionPending = false;
	float PendingTurn = 0.f;
	/** This update's notifies for the frame being shown. */
	FNMFrameNotifies Notes;
	/** Body anchor for the next re-based animation (set by CommitAnimEnd). */
	bool bRebaseAnchorSet = false;
	FVector2D RebaseAnchor = FVector2D::ZeroVector;

	int32 HoldA = 0, HoldB = 0;
	bool bFiredA = false, bFiredB = false;
	int32 ActA = 0, ActB = 0;
	bool bCombo = false;
	int32 PrevPressed = 0;
	int32 Buffered = 0;
	int32 HeldABUpdates = 0;


	int32 LatchUpdates = 0;
	bool bStrongGrapple = false;
	bool bBackGrapple = false;
	int32 HoldTimer = 0;
	int32 DirHoldUpdates = 0;
	float LockTargetFacing = 0.f;
	FVector2D SlideStep = FVector2D::ZeroVector;
	float FacingStep = 0.f;
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> EntranceBody;
	FNMMoveRow CurMove;
	bool bCounterMove = false;
	UPROPERTY() TObjectPtr<UAnimMontage> PairAnim;
	int32 PairBlend = -1;
	bool bInExit = false;
	int32 HoldBits = 0;
	int32 EscapeTimer = 0;
	bool bTos = false;
	bool bTosPrimary = false;
	bool bTosUsed = false;
	int32 TosStep = 0;
	int32 TosTimer = 0;
	int32 TosBits = 0;
	int32 TosScore = 0;
	float TosHeading = 0.f;
	float TosTurn = 0.f;
	FVector2D TosSlide = FVector2D::ZeroVector;
	bool bCarryPart1 = false;
	bool bCarry = false;
	FVector2D CarryDir = FVector2D::ZeroVector;
	int32 CarryRopeBit = 0;
	float CarryDist = 0.f;
	float CarryYaw = 0.f;
	float CarryTurnStep = 0.f;
	bool bDirLatched = false;
	int32 HoldBranch = 0;
	void HoldShuffle(int32 Branch);
	int32 ChangePosCount = 0;
	float LookPitch = 0.f, LookYaw = 0.f, PrevLookPitch = 0.f, PrevLookYaw = 0.f;
	bool bLookEnabled = false;
	int32 Corner = 0;
	int32 TurnStep = 0;
	int32 HoldTop = 0;
	bool bBackwardDive = false;
	FVector2D ClimbVel = FVector2D::ZeroVector;
	float ClimbTurn = 0.f;
	int32 ClimbSlideLeft = 0;
	FNMMoveRow DiveRow;
	int32 DiveStep = 0;
	FVector2D DiveLanding = FVector2D::ZeroVector;
	float DiveFace = 0.f;
	int32 DiveTravelLeft = 0;
	bool bDiveLying = false, bDiveHit = false, bDiveCrash = false;
	bool bDiveOutOfRange = false;
	bool bDiveEscape = false;
	bool bRollingAway = false;
	bool bCDownHeld = false;
	bool bAnalogHeld = false;
	int32 DazedStep = 0;
	float MaxHealth = 255.f;
	float BodyPart[5] = { 50.f, 50.f, 50.f, 50.f, 50.f };
	int8 TiredPart = 0;
	bool bDebugFinisher = false;
	bool bDebugDamaged = false;
	float DebugPartsBefore[5] = { 50.f, 50.f, 50.f, 50.f, 50.f };
	UAnimMontage* StanceAnim() const;
	/** VPW2's far-apart rule for a VPW2 stance set. */
	UAnimMontage* Vpw2FarAnim(FName Field) const;
	UAnimMontage* Vpw2FarIdleAnim() const;
	UAnimMontage* TiredIdleAnim() const;
	int32 SpiritFlags = 0;
	int32 SpiritTimer = 120;
	int32 DriftTimer = 120;
	int32 RegenTimer = 60;
	int32 SpiritFlashDir = 0, SpiritFlashLeft = 0;
	int32 LastDefTaken = 0;
	FNMMoveRow TauntRow;
	bool bSpecialTaunt = false;
	bool bGrappleVictimDummy = false;
	bool bVictimLastSeen = false;
	bool bReversalTried = false;
	bool bReversalArmed = false;
	int32 VictimStartUpdate = 0;
	bool bVictimAnimStarted = false;
	bool bPastContact = false;

	bool bHitDone = false;
	bool bKnockedDown = false;
	bool bDownFaceUp = true;
	int32 GetUpPhase = 0;
	int32 DownPosture = 20;
	int32 DownStep = 0;
	int32 DownTimer = 0;
	int32 DownCount = 0;
	float LastDamage = 0.f;
	float Spirit = 50.f;
	int32 MashCount = 0, MashCooldown = 2;
	bool bDownReact = false;
	bool bDownHitStep1 = false;
	int32 DownHitSlot = 0;
	void PlayDownHitAnim(ANMWrestler* Attacker, int32 HitSlot);
	bool bClimbDownQueued = false;
	bool bHoldStick = false;
	bool bGroundStrike = false;
	bool bGetUpEndSeen = false;
	float StandTurn = 0.f;
	int32 HitOutcome = 0;
	bool bHitFromBehind = false;
	float Condition = 255.f;
	float PendingDamage = 0.f;
	int32 HitsTaken = 0;
	int32 CalmFrames = 0;
	UPROPERTY() TObjectPtr<class ANMRopes> RingRopes;
	UPROPERTY() TObjectPtr<class ANMRingActor> Ring;
	const class ANMRingActor* ExpressedIn = nullptr;
	int32 RunStep = 0;
	int32 RunSide = 0;
	bool bCornerRun = false;
	bool bBackedIntoRope = false;
	float RunTarget = 0.f;
	float RunTurn = 0.f;
	int32 RunTurnLeft = 0;
	FVector2D RunVel = FVector2D::ZeroVector;
	bool bStickWasActive = false;
	int32 RopeHits = 0;
	bool bNoInputRun = false;
	int32 BlockStep = 0, BlockTimer = 0, CatchTimer = 0;
	bool bBlockHitSpirit = false;
	int32 TauntStep = 0;
	bool bSeatOnStart = false;
	FVector2D SeatGround = FVector2D::ZeroVector;
	float SeatFacing = 0.f;
	bool bSpecialAtAttempt = false;
	bool bStickSpecial = false;
	bool bBreakFlinch = false;
	int32 WhipStep = 0, WhipDir = 0;
	int32 WhipEntryUpdate = -1;
	int32 WhipAnimId = 0;
	bool bWhipCorner = false;
	bool bWhipNoAbility = false;
	bool bWhipRefused = false;
	float WhipDist = 0.f, WhipRate = 0.f;
	bool bWhipped = false, bStrongWhip = false;
	int32 HoldTick = 0;
	int32 PressedNow = 0;
	bool bRopeHoldA = false;
	int32 CornerFlip = 0;
	int32 RopeStep = 0;
	int32 RopeSide = 0;
	int32 CornerStep = 0;
	int32 CornerEntries = 0;
	int32 HangCount = 0;
	ENMLocation Location = ENMLocation::Ring;
	ENMLocation HeightLevel = ENMLocation::Ring;
	ENMLocation PendingHeight = ENMLocation::Ring;
	bool bHeightPending = false;
	bool bComboHit = false;
	int32 TransitStep = 0;
	int32 TransitSide = 0;
	bool bTransitIn = false;
	bool bFromHang = false;
	int32 ApronStep = 0;
	bool bDownFrozen = false;
	bool bFreezeRequest = false;
	bool bPreMove = false;
	int32 ForcedRunLeft = 0;
	float ForcedRunTurn = 0.f;
	int32 RunRopesLeft = 0;
	bool bHitRunning = false;
	float BaseZOffset = 0.f;
	float BaseZStep = 0.f;
	bool bDiveOutside = false;
	bool bDiveFromLadder = false;
	float LadderDiveDrop = 0.f;
	bool LadderDiveToFloor = false;
	bool bSlideDive = false;
	int32 ApronBusy = 0;
	int32 ApronPostPush = 0;
	bool bApronGrab = false;
	bool bApronGrapple = false;
	bool bApronAttack = false;
	FVector2D ApronSlide = FVector2D::ZeroVector;
	UPROPERTY() TObjectPtr<ANMPropManager> Props;
	UPROPERTY() TObjectPtr<ANMObject> HeldObject;
	EObjAction ObjAction = EObjAction::None;
	int32 ObjStep = 0;
	FNMFace ObjFace;
	int32 ObjStepsIndex = 0;
	int32 ObjReachAnim = 0x3056;
	bool bObjUprightLadder = false;
	TWeakObjectPtr<ANMObject> ObjTarget;
	int32 ObjCatchAnim = 0x30AA;
	float ObjTurnYaw = 0.f;
	TWeakObjectPtr<class ANMAisleWeaponDraw> AisleSpot;
	FVector2D AisleVel = FVector2D::ZeroVector;
	int32 AisleTimer = 0;
	bool bAisleRolled = false;
	bool bAisleFound = false;
	bool bAisleHidden = false;
	bool bWeaponSwing = false;
	float FallVel = 0.f;
	int32 HeldNow = 0;
	UPROPERTY() TObjectPtr<UAnimMontage> EventsAnim;
	static constexpr float HoldTurnTimeScale = 22.f / 30.f;
	bool bCornerBack = false;
	bool bCornerGrapple = false;
	int32 CatchSlot = 0;
	int32 GroundStep = 0;
	FVector2D GroundTarget = FVector2D::ZeroVector;
	const FNMMoveRow* GroundRowPtr = nullptr;
	FVector2D PathP[3] = { FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector };
	float PathT = 0.f;
	float PathDT = 1.f;
	int32 PickStep = 0;
	int32 PickFlags = 0;
	int32 PickAnims[5] = { 0, 0, 0, 0, 0 };
	int32 PickIndex = 0;
	int32 PickAnimId = 0;
	float PickFacingTarget = 0.f;
	int32 EscapeSlot = 0;
	int32 HunchStep = 0;
	bool bHunchBusy = false;
	int32 PullAnimId = 0;
	int32 PullStep = 0;
	bool bPullBack = false;

	int32 PullSlideLeft = 0;
	FVector2D PullSlideStep = FVector2D::ZeroVector;
	float PullSlideTurn = 0.f;
	bool bRunUnderActive = false;
	bool bRanUnder = false;
	int32 RunUnders = 0;
	bool bEvadeActive = false;
	bool bEvadePassed = false;
	bool bCornerTryUsed = false;
	int32 StanceTimer = 0;
	bool bStrikeLatch = false;
	bool bRunGrapple = false;
	bool bCornerBoot = false;
	float CornerBootYaw = 0.f;
	bool bCatchSlide = false;
	int32 CatchSlideLeft = 0;
	FVector2D CatchSlideStep = FVector2D::ZeroVector;
	float CatchSlideTurn = 0.f;
	bool bRunGrappleSlide = false;
	bool bSnapBaseOnStart = false;
	bool bShovePair = false;
	bool bTopGrab = false;
	bool bTopGrabIdle = false;
	bool bTopGrabBack = false;
	uint8 F4Bits = 0;
	bool IsTopGrabTarget() const;
	void StartTopGrab();
	void BeginTopGrabAttacker();
	FVector2D TopGrabVictimTarget(float& OutFacing) const;
	bool bCounterSlide = false;
	/** A runner ducked under this strike. */
	bool bStrikeDucked = false;
	bool bGuestRef = false;
	int32 Pending8C = 0;
	UPROPERTY() TArray<TObjectPtr<ANMWrestler>> Bodies;
	UPROPERTY() TObjectPtr<ANMWrestler> RefVic;
	int32 RefState = 0;
	int32 RefStep = 0;
	int32 RefCount = 0;
	int32 RefBase = 0x328D;
	int32 RefGesture = 0;
	float RefDist = 0.f;
	bool bRefBuffered = false;
	bool bRefNearFall = false;
	bool bRefKneel = false;
	bool bRefSettled = false;
	bool bRefCounted = false;
	uint8 SideRole = 0;
	bool bRunInActive = false;
	bool bOffStage = false;
	bool bRunInCame = false;
	int32 LeaveStep = 0, LeaveSide = 0;
	uint16 F96 = 0;
	void StepRunInEntry();
	void StepRunInJob();
	bool SideBodyIdle();
	bool SideBodyApronIdle();
	void StartEntrySlide(int32 Side = -1);
	TWeakObjectPtr<const class ANMRunInMarker> EntryMarker;
	int32 EntrySide = -1;
	FVector2D EntryApproach = FVector2D::ZeroVector;
	/** The run's look ahead (game space). */
	int32 RunInPathAhead(const FVector2D& From, const FVector2D& Dir, float Reach, int32& OutSide) const;
	/** The apron side to go round to from P. */
	int32 RunInApproach(const FVector2D& P, FVector2D& OutPoint) const;
	void StepLeaveRing();
	UPROPERTY() TObjectPtr<ANMWrestler> TagPartner;
	bool bTeamB = false;
	uint8 TagF2 = 0;
	int32 TagHelpTimer = 0;
	int32 LegalUpdates = 0;
	float LegalHealth = 0.f;
	int32 TagStep = 0;
	bool bTagTop = false;
	FVector2D TagSlideVel = FVector2D::ZeroVector;
	float TagSlideTurn = 0.f;
	int32 TagSlideLeft = 0;
	int32 WalkBackAim = 0;
	int32 TagTickedUpdate = -1;
	int32 TagAnimLen = 0;
	void StepTagWalkBack();
	void StepTagIn();
	void StepTagOut();
	void StepTagReach(const FNMPadFrame& Pad);
	void TagReadyFlags();
	void TagHelpTick();
	bool TagOutOfPlace(bool bEnter = true);
	bool InTagSpot() const;
	bool TryTag(const FNMPadFrame& Pad, float CameraYawDeg, bool bFromTop);
	void StartTagPair(ANMWrestler* Partner, bool bTop);
	void TagSwap();
	void TagRetargetAtRopes();
	bool TagApronInput(const FNMPadFrame& Pad, float CameraYawDeg);
	bool TagTopInput(const FNMPadFrame& Pad, float CameraYawDeg);
	bool StartTagReach(bool bTop);
	int32 TagDPadBits(const FNMPadFrame& Pad, float CameraYawDeg) const;
	bool TagWinnerClimbIn();
	/** The apron's taunt: state 0x1B with slot 0xEA (0x4301) on the apron. */
	bool StartApronTaunt();
	void StepApronTaunt(const FNMPadFrame& Pad, float CameraYawDeg);
	bool bInMatch = true;
	bool bRumblePending = false;
	bool bRumbleRetiring = false;
	bool bRumbleEntered = false;
	bool bEntrySliding = false;
	bool bEntryNameShown = false;
	int32 NextEntrant = -1;
	int32 EntrantIndex = -1;
	int32 CreditSlot = 0;
	int32 LostFlags90 = 0;
	int32 CostumeOverride = -1;
	int32 EntryStep = 0;
	int32 EntryWait = 0;
	int32 EntryTimer = 0;
	int32 LostWait = 0;
	int32 LostSide = 0, LostStep = 0, LostAnim = 0;
	float LostTurn = 0.f;
	FVector2D LostVel = FVector2D::ZeroVector;
	bool RumbleIdle(const FNMPadFrame& Pad, float CameraYawDeg, bool& bZeroPad);
	bool bRumbleZeroed = false;
	void StartLostWalk();
	void StepLostWalk();
	bool RumbleApronIdle();
	/** A Triple Threat before its decision. */
	bool TripleLostLeaves() const;
	bool RumbleDown();
	void StartLostRoll();
	void StepLostRoll();
	void StepEntry();
	void EntryCamera();
	void FinishEntry();
	float EntryFloorHeight() const;
	bool bRefKnockedOff = false;
	bool bStompRun = false;
	int32 StompStep = 0;
	bool TryStomp(bool bRun);
	void StepStomp();
	bool GuestRefMatch() const;
	void LinkPair();
	void RetargetGrab();
	bool HitCandidate(int32 Mode, const ANMWrestler* B, int32 MyArea = 0) const;
	bool FindBodyHit(int32 Mode, TFunctionRef<bool()> Test, int32 MyArea = 0, bool bKeepFound = false);
	void EndBodyHit(bool bPairStarted = false);
	UPROPERTY() TObjectPtr<ANMWrestler> HitKeepTarget;
	bool TryTargetSwitch(const FNMPadFrame& Pad);
	bool TryGuestRefCLeft(const FNMPadFrame& Pad);
	bool StartRefWatch();
	void StartRefState(int32 NMState);
	void StepGuestRef(const FNMPadFrame& Pad);
	bool RefNear(ANMWrestler* Body, float Reach) const;
	void RefEnd();
	/** State 0x50 at step 5: no reach, no connect. */
	bool bAttemptWhiff = false;
	void DuckUnderStrike();
	bool bCounterPending = false;
	int32 LossFlags = 0;
	bool bPinFlag = false;
	int32 FoulWinner = -1;
	bool bLegal = true;
	uint8 DamageHist[30][2] = {};
	int32 DamageIdx = 0;
	int32 PinsTaken = 0;
	int32 PinStep = 0;
	bool bPinStep0 = false;
	int32 PinSide = 0;
	int32 PinCoverAnim = 0;
	int32 PinLoopAnim = 0;
	bool bCoverPin = false;
	int32 PinTick = 0;
	float PinFacingTarget = 0.f;
	FNMMoveRow PinDiveRow;
	bool bSubmitCounts = false;
	bool bVictoryTaunted = false;
	int32 LegStep = 0;
	int32 LegFlags = 0;
	int32 LegSlot = 0;
	bool bGroundTried = false;
	bool bGroundArmed = false;
	bool bSimulGrab = false;
	bool bSimulDone = false;
	float FaceTestYaw = 0.f;
	int32 FaceTestHold = -1;
	int32 StruggleType = 0;
	int32 StruggleCount = 0;
	int32 StruggleBits = 0;
	void RecordStruggle(const FNMPadFrame& Pad);
	bool StruggleCounter(int32 Type) const;
	/** The body shapes overlap, same location - the runner / evader contact. */
	bool TouchesOpponent() const;
	bool Touches(const ANMWrestler* Other) const;
	const ANMWrestler* FirstBodyTouched() const;
	bool bThrownHit = false;
	int32 ThrownHeight = 0;
	bool bHeldTaunt = false;
	bool bTauntLatch = false;
	bool bTauntPause = false;
	bool bTauntNoMock = false;
	bool bTauntPart2 = false;
	float TauntStickAngle = 0.f;
	bool bCrawlRequest = false;
	bool bCrawlAlternate = false;
	float SpecialHitDamage = 0.f;
	int32 SpecialHits = 0;
	bool bStayedUp = false;

public:
	/** Dev switch -NMHunch<n>=<update>,<timer>: hunched with that timer. */
	void DevHunch(int32 Updates) { DownTimer = Updates; StartHunched(); }
	/** Dev switch -NMCornerDaze<n>=<update>,<corner>,<back>. */
	void DevCornerDaze(int32 C, bool bBack) { StartCornerDaze(C, bBack); }
	void DevWoe(int32 C) { Corner = C; StartTreeOfWoe(); DownTimer = 900; UE_LOG(LogTemp, Log, TEXT("NMWOE probe: %s hangs in corner %d at (%.0f, %.0f)"), *GetDisplayName(), C, Ground.X, Ground.Y); }
	void DevHold(int32 Type);
	/** Dev switch -NMFace<n>=<from>,<to>,<yaw>. */
	void DevFace(float Yaw) { Facing = PrevFacing = Yaw; }
	void DevPutOnFloor();
	bool IsCornerEC1() const;
	/** The busy bits as this wrestler's last update left them. */
	uint16 GetF80() const { return F80; }
	int32 GetCollideBits() const { return CollideBits; }
	/** State 0x4F (or 0x4E when IsQuickGetUp) step 0..5 while GetUp. */
	int32 GetGetUpStep() const { return GetUpStep; }
	bool IsQuickGetUp() const { return bQuickGetUp; }
	int32 GetGroundStep() const { return GroundStep; }
	/** The anim playing is a Def Jam clip. */
	bool PlayingDefJamClip() const
	{
		const FString N = GetNameSafe(CurAnim);
		return N.StartsWith(TEXT("A_")) && FParse::HexNumber(*N.Mid(2)) >= 0xC000;
	}
private:
	uint16 F80 = 0;
	int32 CollideBits = 0;
	int32 AnimAge = 0;
	ENMState F80PreState = ENMState::Idle;
	int32 F80PreTurnStep = 0;
	int32 F80PrePinStep = 0;
	int32 AnimA2() const;
	int32 CurAnimId() const;
	void PlayNM(int32 Id, int32 Blend, bool bRestart = false);
	int32 DPadBits(const FNMPadFrame& Pad, float CameraYawDeg) const;
	int32 MashTickN(const FNMPadFrame& Pad, int32 Threshold);
	bool InputsFree() const;
	int32 GroundPairCollide(float PairDiv, uint32 Mask, float SoloDiv, ENMState PartnerState);
	void BackToLying(int32 Posture);
	bool SettleLyingLoop();
	float GroundPushDivisor(bool& bHandled) const;
	void BeginF80(bool bSavePre = true);
	void PostureF80(int32 Posture);
	void EndF80();
	int32 GetUpStep = 0;
	bool bQuickGetUp = false;
	int32 GetUpB2 = 0;
	int32 StandTurnNM = 0;
	bool bRise8A10 = false;
	int32 RecoverPosture = -1;
	bool bCrouchGrab = false;
	bool HoldDraggable() const { return !bCornerGrapple && !bApronGrapple && !bApronAttack; }
	bool bCrouched8 = false;
	int32 GetUpAnimId() const;
	void StartQuickGetUp(int32 Step);
	void GetUpFinish(const FNMPadFrame& Pad, float CameraYawDeg);
	void StartCrouchStrike();
	void StartCrouchGrab();
	void StepRecover(const FNMPadFrame& Pad, float CameraYawDeg);
	void PlayRecoverAnim(int32 Id, int32 Blend);
	int32 GroundEB = 0;
	int32 Ground9C = 0;
	int32 GroundAnimId = 0;
	float DragDist = 0.f;
	int32 DragAngleNM = 0;
	int32 RollStep = 0, RollSide = 0, RollAnimId = 0;
	int32 HunchTurnStep = 0, HunchTurnCount = 0, HunchTurnNM = 0, HunchTargetNM = 0;
	void StepGroundVictim(const FNMPadFrame& Pad);
	void StepRollOver();
	float RollFacing = 0.f;
	void StepRolledOver();
	bool TryHunchTurn();
	void StepHunchTurn();
	void StepHunchTurned(const FNMPadFrame& Pad, float CameraYawDeg);
};

struct PRJAKI_API FNMWrestlerScope
{
	FNMWrestlerScope(const ANMWrestler* W, const TArray<TObjectPtr<ANMWrestler>>& All);
	~FNMWrestlerScope();
private:
	NM::FRingScope RingScope;
	TArray<ANMWrestler*, TInlineAllocator<4>> Moved;
};
