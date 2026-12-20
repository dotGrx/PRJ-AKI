// Pay Per View's opening and closing scenes: a Level Sequence in the card's arena, stepped at NM's 30 Hz (Docs/PRJAKI_PayPerView.md).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/GameModeBase.h"
#include "Entrance/NMEntrance.h"
#include "Match/NMMatchGameMode.h"
#include "Core/NMTypes.h"
#include "NMPpvScene.generated.h"

class ALevelSequenceActor;
class ULevelSequencePlayer;
class UCanvasPanel;
class UImage;
class UNMCrowd;
class UTexture2D;

UCLASS()
class PRJAKI_API ANMPpvSceneGameMode : public AGameModeBase, public INMSequenceHost
{
	GENERATED_BODY()

public:
	ANMPpvSceneGameMode();
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	virtual void SequenceFade(const FLinearColor& Color, bool bIn, int32 Updates) override;
	virtual void SequenceMusic(int32 Id) override;
	virtual void SequenceCrowd() override;
	/** Made by the StartCrowd event; the crowd's other events need it first. */
	virtual class UNMCrowd* SequenceCrowdSound() override { return Crowd.Get(); }
	virtual void SequenceSfx(int32 Id) override;

	struct FText
	{
		TWeakObjectPtr<ANMSequenceText> Actor;
		FString Typed;
		FString Texture;
	};
	const TArray<FText>& GetTexts() const { return Texts; }
	FLinearColor GetFade() const;

private:
	void Step();
	int32 ReadPress();
	void BindSequence();

	int32 Scene = 3;                    // 3 the opening, 4 the closing.
	int32 Update = 0;
	int32 Length = 0;                   // In updates.
	double Accumulator = 0.0;
	bool bLeaving = false;
	bool bTravelling = false;
	int32 White = 0;
	FLinearColor FadeColor = FLinearColor::Black;
	float FadeFrom = 1.f, FadeTo = 1.f;
	int32 FadeLength = 0, FadeUpdates = 0;
	int32 MusicId = 0;
	bool bCrowd = false;
	TArray<FText> Texts;
	TArray<FNMPadScriptStep> Script;
	int32 ScriptStep = 0, ScriptFrame = 0, PrevHeld = 0;
	FTransform RingPlace = FTransform::Identity;

	UPROPERTY() TObjectPtr<ANMEntranceCamera> Camera;
	UPROPERTY() TObjectPtr<ANMEntranceEvents> Events;
	UPROPERTY() TArray<TObjectPtr<ANMSequenceText>> TextActors;
	UPROPERTY() TObjectPtr<class ULevelSequence> Sequence;
	UPROPERTY() TObjectPtr<ULevelSequencePlayer> Player;
	UPROPERTY() TObjectPtr<ALevelSequenceActor> SeqActor;
	UPROPERTY() TObjectPtr<UNMCrowd> Crowd;
	UPROPERTY() TObjectPtr<class UNMPpvSceneWidget> Widget;
	UPROPERTY() TObjectPtr<class UMaterialParameterCollection> CrowdFrames;
};

/** The scene's titles and fade, in NM's 480 x 240 frame shown 4:3. */
UCLASS()
class PRJAKI_API UNMPpvSceneWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UTexture2D* Tex(const FString& Name);
	void Put(UTexture2D* T, float X0, float Y0, float X1, float Y1, const FLinearColor& Color, bool bFullWidth = false);

	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TArray<TObjectPtr<UImage>> Pool;
	UPROPERTY() TObjectPtr<UImage> FadeImage;
	UPROPERTY() TMap<FString, TObjectPtr<UTexture2D>> Cache;
	int32 Used = 0;
	float OffsetX = 0.f, ScaleX = 1.f, ScaleY = 1.f, ViewW = 1.f;
};
