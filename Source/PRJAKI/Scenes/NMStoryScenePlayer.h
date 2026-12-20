// Championship scenes: a Level Sequence with one event per record of No Mercy's script, stepped at NM's rate in the chapter's arena
// (Docs/PRJAKI_Championship.md).

#pragma once

#include "CoreMinimal.h"
#include "Entrance/NMEntrance.h"
#include "Match/NMMatchGameMode.h"
#include "Core/NMTypes.h"
#include "Story/NMStoryEngine.h"
#include "Story/NMStorySave.h"
#include "UObject/Object.h"
#include "NMStoryScenePlayer.generated.h"

class ALevelSequenceActor;
class ANMMatchGameMode;
class ANMWrestler;
class UAnimMontage;
class ULevelSequence;
class ULevelSequencePlayer;
class UNMStoryBoxWidget;
class UStaticMeshComponent;
class USceneComponent;

PRJAKI_API DECLARE_LOG_CATEGORY_EXTERN(LogNMStoryScene, Log, All);

/** What a step waits for. */
UENUM()
enum class ENMStoryWait : uint8
{
	Count,        // Updates; a press ends it early.
	CountFixed,   // Updates; presses ignored.
	Dialog,       // A press shows all, another closes it.
	Choice,       // A press picks.
	Anim,         // Anim end, or a press.
	Walk,         // Walk end, or a press.
	Camera,       // Camera curve end, or a press.
	Press,        // A press.
	Money,        // Counted to the target, then a press.
	Entrance,     // Entrance hand-off end.
	None
};

/** One of the scene's four actors. */
USTRUCT()
struct FNMStoryActor
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<ANMWrestler> Body;
	UPROPERTY() TObjectPtr<UAnimMontage> Anim;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Belt;
	UPROPERTY() TObjectPtr<USceneComponent> Item;
	FString Row;
	int32 Costume = 0;
	int32 BeltId = -1;
	bool bShown = false;
	int32 AnimCode = 0;
	int32 ItemType = -1;
	float Frame = 0.f;
	int32 Frames = 1;
	int32 LookHeight = 20;
	bool bLookMatch = false;
	// NM set units; facing in 12 bits.
	double X = 0.0, Y = 0.0, Z = 0.0;
	int32 Facing = 0;
	double PrevX = 0.0, PrevZ = 0.0;
	int32 PrevFacing = 0;
	// 0 still, 1 walking, 2 there.
	int32 WalkState = 0;
	int32 Speed = 0;
	TArray<FIntVector4> Points;
	int32 Segment = 0;
};

UCLASS()
class PRJAKI_API UNMStoryScenePlayer : public UObject, public INMSequenceHost
{
	GENERATED_BODY()

public:
	/** bPostMatch: a post-match scene, which has no chapter card. */
	void Start(ANMMatchGameMode* InGM, int32 Scene, int32 Arena, bool bPostMatch);
	/** A winner's post-match scene: no card, and a press during a wait skips to the end. */
	void StartWinner(ANMMatchGameMode* InGM, int32 WinnerId, int32 WinnerType, int32 Arena);
	void StartCredits(ANMMatchGameMode* InGM);
	/** The match's logic doesn't step in scene mode. */
	void Tick(float DeltaSeconds);
	bool IsFinished() const { return bFinished; }

	virtual void SequenceStory(const FNMStoryOp& Op) override;
	virtual class UNMCrowd* SequenceCrowdSound() override { return CrowdOf(); }

	/** -255 black .. 255 white. */
	int32 GetFade() const { return Fade; }
	int32 GetFlash() const { return Flash; }
	bool IsCovered() const { return bCover; }
	int32 GetCardAlpha() const { return CardAlpha; }
	int32 GetStage() const { return Stage; }
	int32 GetChapter() const { return Chapter; }
	/** Counter: 0..8 opening, 8.. typing, 0x400 all shown, 0x800.. closing. */
	bool IsBoxShown() const { return bBoxShown; }
	int32 GetBoxMode() const { return BoxMode; }
	const FString& GetBoxText() const { return BoxText; }
	int32 GetBoxCounter() const { return BoxCounter; }
	bool IsChoiceShown() const { return bChoiceShown; }
	int32 GetChoiceOptions() const { return ChoiceOptions; }
	const FString& GetChoiceText() const { return ChoiceText; }
	int32 GetChoiceCursor() const { return ChoiceCursor; }
	int32 GetChoicePicked() const { return ChoicePickT; }
	bool IsMoneyShown() const { return bMoneyShown; }
	int32 GetMoneyAlpha() const { return MoneyAlpha; }
	int32 GetMoney() const;
	int32 GetArena() const { return Arena; }
	/** %cNN: false when the slot is empty. */
	bool CastOf(int32 Slot, int32& OutId, int32& OutCostume) const;
	bool MatchWrestlerOf(int32 N, int32& OutId, int32& OutCostume) const;
	bool IsHandingOff() const { return HandOff != nullptr; }
	float GetDissolveAlpha() const { return Flash > 0 ? DissolveAlpha : 0.f; }
	FString ShortNameOf(int32 Id, int32 Costume) const;
	/** A VPW2 wrestler's Japanese name as an image, which No Mercy's fonts can't spell; null when none. */
	class UTexture2D* ShortNamePlateOf(int32 Id, int32 Costume, int32 Plate) const;

private:
	void Step();
	int32 ReadPress(int32& OutHeld);
	void Advance();
	/** Stops at the first control mark; false when it stopped on a hold or jumped. */
	bool EvaluateTo(double Upto);
	void RunOps();
	void RunOp(const FNMStoryOp& Op);
	bool CheckHold(int32 Pressed, int32 Held);
	void StartHold(ENMStoryWait Kind);
	void JumpTo(double Tick);
	void SetVenue(int32 Venue, bool bCage);
	FTransform FrameOfVenue(int32 Venue) const;
	void PlaceActor(int32 Slot);
	void StepActors();
	void StepWalk(FNMStoryActor& A);
	void PresentActors(float Alpha, float DeltaSeconds);
	void StartCamera(int32 Camera, int32 LookMask);
	void StepCamera();
	void PresentCamera();
	void StartEntrance(int32 Slot, bool bPair);
	void EndEntrance();
	void Special(int32 Sub);
	void LoadPreset(int32 Preset);
	void StepEffects();
	bool SkipTest(int32 Sub, int32 Operand) const;
	void Finish();
	ANMWrestler* SpawnBody(int32 Slot);
	class UNMCrowd* CrowdOf();

	UPROPERTY() TObjectPtr<ANMMatchGameMode> GM;
	UPROPERTY() TObjectPtr<ULevelSequence> Sequence;
	UPROPERTY() TObjectPtr<ULevelSequencePlayer> Player;
	UPROPERTY() TObjectPtr<ALevelSequenceActor> SeqActor;
	UPROPERTY() TObjectPtr<ANMEntranceEvents> Events;
	UPROPERTY() TObjectPtr<ANMEntranceCamera> Camera;
	UPROPERTY() TObjectPtr<ULevelSequence> CamSequence;
	UPROPERTY() TObjectPtr<ULevelSequencePlayer> CamPlayer;
	UPROPERTY() TObjectPtr<ALevelSequenceActor> CamActor;
	UPROPERTY() TObjectPtr<UNMStoryBoxWidget> Widget;
	UPROPERTY() TObjectPtr<UNMEntrance> HandOff;
	UPROPERTY() FNMStoryActor Actors[4];
	UPROPERTY() TObjectPtr<class UNMCrowd> Crowd;
	UPROPERTY() TObjectPtr<class UNMStoryCredits> Credits;

	int32 Scene = 0;
	int32 Arena = 0;
	bool bWinner = false;
	FNMStoryCast WinnerCast[4];
	int32 WinnerMusic = 0;
	bool bSkipAsked = false;
	FNMRingFxRunner RingFx;
	UPROPERTY() TObjectPtr<class UNMRingFxPresets> Presets;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> TintMat;
	int32 Tint[3] = { 0x80, 0x80, 0x80 };
	int32 LightValue = 4;
	FNMStoryRandom Random;
	int32 Chapter = 0;
	int32 Stage = 1;
	bool bPostMatch = false;
	bool bFinished = false;
	double Accumulator = 0.0;
	int32 Update = 0;
	int32 PrevHeld = 0;
	TArray<FNMPadScriptStep> Script;
	TArray<TPair<int32, FString>> ProbeCmds;
	int32 ScriptStep = 0, ScriptFrame = 0;

	// In ticks, 800 an update.
	double Pos = -0.5;
	double EndTicks = 0.0;
	TArray<int32> ControlTicks;
	TMap<FName, int32> Labels;
	TArray<FNMStoryOp> Queue;
	bool bJumped = false;

	ENMStoryWait Wait = ENMStoryWait::None;
	bool bHolding = false;
	int32 WaitUpdates = 0;
	int32 WaitEndTick = 0;
	int32 Counter = 0;
	int32 WaitSlot = -1;
	int32 LastSpecial = -1;
	int32 SpecialCounter = 0;
	bool bEndStep = false;
	int32 Closing = 0;

	int32 Fade = 0xFF;
	int32 FadeTarget = 0;
	int32 FadeSpeed = 0x10;
	int32 Flash = 0;
	int32 FlashStep = 1;
	float DissolveAlpha = 0.f;
	bool bOpeningFlash = false;
	bool bCover = true;
	int32 CoverUpdates = 0;
	int32 CardAlpha = 0;
	bool bCardOn = false;

	bool bBoxPending = false, bBoxShown = false;
	int32 BoxMode = 0;
	FString BoxText;
	int32 BoxCounter = 0;
	bool bChoiceShown = false;
	int32 ChoiceOptions = 0;
	FString ChoiceText;
	int32 ChoiceCursor = 0;
	int32 ChoicePickT = -1;
	bool bMoneyShown = false;
	int32 MoneyAlpha = 0;

	int32 Venue = -1;
	bool bCage = false;
	FTransform SetFrame = FTransform::Identity;
	int32 CamId = -1;
	int32 CamLook = 0;
	int32 CamK = 0;
	double CamTime = 0.0;
	int32 CamLength = 0;
	bool bCamPending = false;
	FQuat PrevCamRot = FQuat::Identity, CamRot = FQuat::Identity;
	FVector PrevCamLoc = FVector::ZeroVector, CamLoc = FVector::ZeroVector;

	// -1 untouched, 0 off, else an id.
	int32 MusicId = 0;
	int32 MusicCue = 0;
	bool bEnding = false;
	int32 EndWhite = 0;
	bool bLog = false;
};
