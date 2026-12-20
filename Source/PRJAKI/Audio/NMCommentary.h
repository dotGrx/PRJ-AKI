// The base every game's commentary derives from (Docs/PRJAKI_Commentary.md). No Mercy has no commentary; an arena names a derived class.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Match/NMMatchEvents.h"
#include "NMCommentary.generated.h"

class ANMWrestler;
class UAudioComponent;
class USoundBase;

/** One commentator's voice: the line playing and the one waiting. */
USTRUCT()
struct FNMCommentarySpeaker
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UAudioComponent> Comp;
	int32 Priority = -1;
	/** Timed on the match's clock, so a -nosound run speaks as a real one does. */
	int32 EndFrame = 0;
	UPROPERTY() TObjectPtr<USoundBase> Waiting;
	int32 WaitingPriority = -1;
	int32 WaitingUntil = 0;
	FString WaitingWhy;
};

UCLASS(Blueprintable)
class PRJAKI_API UNMCommentary : public UObject
{
	GENERATED_BODY()

public:
	virtual void Setup(UWorld* World, const TArray<ANMWrestler*>& InWrestlers);
	void SetWrestlers(const TArray<ANMWrestler*>& InWrestlers);
	virtual void Step(int32 MatchFrame);
	virtual void OnMatchEvent(const FNMMatchEvent& Event) {}
	virtual void SetPaused(bool bInPaused);
	bool IsPaused() const { return bPaused; }
	virtual void StopAll(float Seconds = 0.5f);

	/** The commentary's loudness (1 = as recorded). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Commentary") float Volume = 1.f;

protected:
	/** A higher priority cuts the line playing; an equal or lower one waits up to Patience updates (0: dropped). */
	bool Say(USoundBase* Line, int32 Priority, int32 Speaker = 0, int32 Patience = 0, const TCHAR* Why = nullptr);
	bool IsSpeaking(int32 Speaker = -1) const;
	int32 QuietFor() const { return QuietUpdates; }
	/** Never one of the last Avoid lines given for this Group. */
	USoundBase* PickLine(FName Group, const TArray<TObjectPtr<USoundBase>>& Lines, int32 Avoid = 3);
	UWorld* GetCommentaryWorld() const;
	int32 Frame() const { return CurrentFrame; }

	UPROPERTY() TArray<TObjectPtr<ANMWrestler>> Wrestlers;
	int32 MinGap = 0;
	int32 SpeakerCount = 1;

private:
	bool Start(int32 Speaker, USoundBase* Line, int32 Priority, const TCHAR* Why);

	UPROPERTY() TArray<FNMCommentarySpeaker> Speakers;
	TMap<FName, TArray<int32>> Recent;
	int32 QuietUpdates = 100000;
	int32 CurrentFrame = 0;
	bool bPaused = false;
};
