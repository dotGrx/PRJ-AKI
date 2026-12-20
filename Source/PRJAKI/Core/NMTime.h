// Slows or stops the clock of the whole world, or of some actors, without the engine pause, which would freeze TSR's
// history. Requests multiply; each is released by its handle. Code that must run in real time takes GetRealDeltaSeconds.
// Docs/PRJAKI_Time.md

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NMTime.generated.h"

class UNiagaraComponent;

UCLASS()
class PRJAKI_API UNMTimeSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UNMTimeSubsystem* Get(const UObject* WorldContext);

	int32 PushWorldScale(FName Reason, float Scale);
	int32 PushActorScale(FName Reason, const TArray<AActor*>& Actors, float Scale);
	void SetScale(int32 Handle, float Scale);
	void Release(int32& Handle);
	bool IsActive(int32 Handle) const { return Requests.ContainsByPredicate([Handle](const FRequest& R) { return R.Handle == Handle; }); }

	float GetWorldScale() const { return WorldScale; }
	bool IsWorldStopped() const { return WorldScale <= 0.f; }
	/** This frame's undilated delta, at most 0.25 s. */
	float GetRealDeltaSeconds() const;
	/** For game-time code that runs before the world's tick: real x world scale. */
	float GetWorldDeltaSeconds() const { return GetRealDeltaSeconds() * WorldScale; }

	static float RealDelta(const UObject* WorldContext, float Fallback);

	/** Console: nm.TimeScale <x>. */
	void SetConsoleScale(float Scale);

protected:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

private:
	struct FRequest
	{
		int32 Handle = INDEX_NONE;
		FName Reason;
		float Scale = 1.f;
		TArray<TWeakObjectPtr<AActor>> Actors;
	};
	struct FActorBase
	{
		float Actor = 1.f;
		TMap<TWeakObjectPtr<UNiagaraComponent>, float> Fx;
	};

	void Apply();
	void ApplyActor(AActor* Actor, float Scale);

	TArray<FRequest> Requests;
	TMap<TWeakObjectPtr<AActor>, FActorBase> Bases;
	float WorldScale = 1.f;
	int32 NextHandle = 1;
	int32 ConsoleHandle = INDEX_NONE;
};
