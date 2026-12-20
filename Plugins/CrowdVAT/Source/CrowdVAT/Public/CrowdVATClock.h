// CrowdVAT - the crowd clock: one per world, shared by every crowd in it, and sent to the crowd materials through a material parameter
// collection (a uniform buffer). The clock used to be each crowd's custom primitive data, and changing that every frame made UE upload
// every instance of the crowd to the GPU scene every frame (about 2.2 ms of worker time for 20,000 members). The collection costs the
// same whatever the crowd's size.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "CrowdVATClock.generated.h"

class UMaterialParameterCollection;

UCLASS()
class CROWDVAT_API UCrowdVATClock : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The scalars a crowd material reads from the collection: the clock now, and a frame ago (for motion vectors). */
	static const FName ClockParameter;
	static const FName PrevClockParameter;

	double GetClock() const { return Clock; }
	double GetPrevClock() const { return PrevClock; }
	float GetTimeScale() const { return TimeScale; }
	/** 0 holds every crowd in the world where it is. */
	void SetTimeScale(float InTimeScale) { TimeScale = FMath::Max(InTimeScale, 0.f); }

	/** Runs the clock on by DeltaTime (times the time scale), once per engine frame however many crowds call it, and sends it to the
	 *  collections. */
	void Advance(float DeltaTime);
	/** A collection a crowd material reads the clock from. Gets the clock from now on. */
	void AddCollection(UMaterialParameterCollection* Collection);

private:
	double Clock = 0.0;
	double PrevClock = 0.0;
	float TimeScale = 1.f;
	uint64 LastFrame = MAX_uint64;
	UPROPERTY() TArray<TObjectPtr<UMaterialParameterCollection>> Collections;

	void Push(UMaterialParameterCollection* Collection) const;
};
