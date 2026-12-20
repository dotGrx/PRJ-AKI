// The fire puff and mist cloud that fly from the attacker's head to the victim's (Docs/NM_KOBlood.md).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NMMistFX.generated.h"

class ANMWrestler;
class UNiagaraComponent;

UCLASS()
class PRJAKI_API ANMMistFX : public AActor
{
	GENERATED_BODY()

public:
	ANMMistFX();

	/** Kind 1: a random mist cloud, 2: the fire puff. */
	void Launch(const ANMWrestler* Attacker, const ANMWrestler* Victim, int32 Kind);
	/** False once the flip-book is done. */
	bool Step();
	virtual void Tick(float DeltaSeconds) override;
	int32 GetFaceState() const { return State; }
	bool IsDone() const { return bDone; }
	int32 GetSerial() const { return Serial; }
	FVector GetLogicPos() const { return Pos; }
	/** The replay's copy of a recorded row: the flip-book restarts with the recorded state; the position comes from the record. */
	void InitReplay(int32 InSerial, int32 InState);
	void ReplayShow(const FVector& InPos);
	void ReplayHide();
	bool bReplayCopy = false;

private:
	void SetupVisual();
	void StepFlipBook();
	void ShowFrame(int32 Frame);
	UPROPERTY(VisibleAnywhere, Category = "NM") TObjectPtr<UNiagaraComponent> Fx;
	bool bHasSystem = false;
	int32 State = 0;
	int32 FrameShown = 0;
	int32 Timer = 0;
	bool bDone = false;
	FVector Pos = FVector::ZeroVector, PrevPos = FVector::ZeroVector;
	float Yaw = 0.f;
	float Speed = 0.f, Decel = 0.f, VY = 0.f, AY = 0.f;
	float SinceStep = 0.f;
	int32 Serial = 0;
	bool bCacheEmpty = true;
	TWeakObjectPtr<class ANMRingActor> LogicRing;
};
