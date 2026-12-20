// Championship's title won: No Mercy's staff credits, played from a Level Sequence (Docs/PRJAKI_Championship.md).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Engine/DataAsset.h"
#include "Entrance/NMEntrance.h"
#include "Match/NMMatchGameMode.h"
#include "GameFramework/Actor.h"
#include "UObject/Object.h"
#include "NMStoryCredits.generated.h"

class ALevelSequenceActor;
class ANMMatchGameMode;
class ANMWrestler;
class UAnimMontage;
class ULevelSequence;
class ULevelSequencePlayer;
class UNMStoryCredits;
class UTexture2D;

/** A row of the credit roll. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMCreditRow
{
	GENERATED_BODY()

	/** String ids (0 none, 0xFFFF the end marker). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Credits") int32 LeftId = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Credits") int32 RightId = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Credits") TObjectPtr<UTexture2D> Left;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Credits") TObjectPtr<UTexture2D> Right;
	/** Y below row 0, in framebuffer rows. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Credits") int32 Offset = 0;
	/** Both strings centred. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Credits") bool bCentred = false;
};

/** The credits' roll and art. */
UCLASS(BlueprintType)
class PRJAKI_API UNMStoryCreditsData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Credits") TArray<FNMCreditRow> Rows;
	/** The black panel's ragged left edge. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Credits") TObjectPtr<UTexture2D> PanelEdge;
	/** Letterbox bars: rows 0..Top and Bottom..239. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Credits") int32 LetterboxTop = 48;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Credits") int32 LetterboxBottom = 170;
	/** "WWF no mercy", drawn at LineX. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Credits") TObjectPtr<UTexture2D> Line;
};

/** Keyed per update on the Credits binding. */
UCLASS()
class PRJAKI_API ANMStoryCreditsState : public AActor
{
	GENERATED_BODY()

public:
	ANMStoryCreditsState();
	/** Above 0 white over the 2D; below 0 black under it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Credits") float Fade = 0.f;
	/** 0 open, 10 closed; below 0 no panel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Credits") float Panel = -1.f;
	/** The roll's scroll; below 0 no roll. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Credits") float Roll = -1.f;
	/** Title line's centre x; below -9999 none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Credits") float LineX = -10000.f;
	/** 1: no set shown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Credits") float Cover = 1.f;
	/** 1: A or Start skips. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Credits") float Skippable = 0.f;
	/** Roll and art. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Credits") TObjectPtr<UNMStoryCreditsData> Data;
};

/** The credits' 2D, in NM's 480 x 240 frame shown 4:3. */
UCLASS()
class PRJAKI_API UNMStoryCreditsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetCredits(UNMStoryCredits* In) { Credits = In; }

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Rect(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, UTexture2D* T, float X0, float Y0, float W, float H, const FLinearColor& C, bool bFull = false,
		float V1 = 1.f) const;
	TWeakObjectPtr<UNMStoryCredits> Credits;
	mutable float OffsetX = 0.f, ScaleX = 1.f, ScaleY = 1.f, ViewW = 1.f, ViewH = 1.f;
};

UCLASS()
class PRJAKI_API UNMStoryCredits : public UObject, public INMSequenceHost
{
	GENERATED_BODY()

public:
	void Start(ANMMatchGameMode* InGM);
	void Tick(float DeltaSeconds);
	bool IsFinished() const { return bFinished; }

	virtual void SequenceStory(const FNMStoryOp& Op) override;
	virtual void SequenceSfx(int32 Id) override;

	const ANMStoryCreditsState* GetState() const { return State; }
	const UNMStoryCreditsData* GetData() const { return Data; }
	int32 GetFade() const;
	bool IsNoSet() const { return Venue < 0; }

private:
	void Step();
	void SetVenue(int32 InVenue);
	FTransform FrameOfVenue(int32 InVenue) const;
	void StartCamera(int32 Id);
	void Present(float Alpha, float DeltaSeconds);
	void Finish();
	void CastActor(int32 Slot, int32 Word);
	void StepActor(int32 Slot, const FNMStoryOp& Op);

	UPROPERTY() TObjectPtr<ANMMatchGameMode> GM;
	UPROPERTY() TObjectPtr<ULevelSequence> Sequence;
	UPROPERTY() TObjectPtr<ULevelSequencePlayer> Player;
	UPROPERTY() TObjectPtr<ALevelSequenceActor> SeqActor;
	UPROPERTY() TObjectPtr<ANMEntranceEvents> Events;
	UPROPERTY() TObjectPtr<ANMStoryCreditsState> State;
	UPROPERTY() TObjectPtr<UNMStoryCreditsData> Data;
	UPROPERTY() TObjectPtr<ANMEntranceCamera> Camera;
	UPROPERTY() TObjectPtr<ULevelSequencePlayer> CamPlayer;
	UPROPERTY() TObjectPtr<ALevelSequenceActor> CamActor;
	UPROPERTY() TObjectPtr<UNMStoryCreditsWidget> Widget;
	/** The credits' one actor. */
	UPROPERTY() TObjectPtr<ANMWrestler> Body;
	UPROPERTY() TObjectPtr<UAnimMontage> Anim;

	TArray<FNMStoryOp> Queue;
	TArray<TPair<int32, FString>> ProbeCmds;
	TArray<FNMPadScriptStep> Script;
	int32 ScriptStep = 0, ScriptFrame = 0, PrevHeld = 0;
	double Accumulator = 0.0;
	int32 Update = -1;
	int32 Length = 0;
	bool bFinished = false;
	bool bLog = false;
	int32 Venue = -1;
	FTransform SetFrame = FTransform::Identity;
	int32 CamId = 0;
	double CamTime = 0.0;
	int32 CamLength = 1;
	bool bFirstCamUpdate = false;
	int32 MusicId = 0, MusicFade = 0;
	bool bSkipping = false;
	int32 SkipFade = 0;
	bool bActorShown = false;
	double ActorX = 0.0, ActorY = 0.0, ActorZ = 0.0, PrevX = 0.0, PrevZ = 0.0;
	int32 ActorFacing = 0, ActorMove = 0, ActorFrames = 1;
	float ActorFrame = 0.f;
	FString ActorRow;
};
