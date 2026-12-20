// No Mercy's ring effects ("pyro", Docs/NM_StageFX.md).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Core/NMPaths.h"
#include "NMRingFx.generated.h"

class UNiagaraSystem;
class UNiagaraComponent;

/** A counter value's flash and sound. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMRingFxCue
{
	GENERATED_BODY()

	/** 0 at the fire, +1 an update. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring Fx") int32 Counter = 1;
	/** Added to the scene's tint (0x80 neutral). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring Fx") FIntVector Flash = FIntVector::ZeroValue;
	/** A sound effect, SFX_<id>; -1 none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring Fx") int32 Sfx = -1;
};

/** One of No Mercy's ring-effect types. */
UCLASS(BlueprintType)
class PRJAKI_API UNMRingFxType : public UDataAsset
{
	GENERATED_BODY()

public:
	/** The picture and its smoke. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring Fx") TObjectPtr<UNiagaraSystem> System;
	/** The counter's end. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring Fx") int32 EndsAt = 28;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring Fx") TArray<FNMRingFxCue> Cues;
	/** Its colour comes from its pool slot. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring Fx") bool bSlotColour = false;
};

/** An arena ring-effect record. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMRingFxRecord
{
	GENERATED_BODY()

	/** Index into the arena's Ring Fx Emitters. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring Fx") int32 Emitter = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring Fx") TObjectPtr<UNMRingFxType> Type;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring Fx") int32 Set = 0;
};

/** One record list of an arena. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMRingFxList
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring Fx") TArray<FNMRingFxRecord> Records;
};

/** A particle preset. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMRingFxPreset
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring Fx") TArray<FVector> Emitters;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring Fx") FNMRingFxList List;
};

/** No Mercy's particle presets 0..9 (DA_RingFxPresets). */
UCLASS(BlueprintType)
class PRJAKI_API UNMRingFxPresets : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring Fx") TArray<FNMRingFxPreset> Presets;

	static constexpr const TCHAR* Path = NMPaths::RingFxPresets;
	static UNMRingFxPresets* Get();
};

struct PRJAKI_API FNMRingFxRunner
{
	/** The data must outlive the runner's use. */
	void Load(const FNMRingFxList* InList, const TArray<FVector>* InEmitters, const FTransform& InPlace);
	int32 Fire(UWorld* World, int32 Set);
	void Stop();
	int32 Step(int32 Tint[3]);
	bool IsLoaded() const { return List != nullptr; }
	int32 RunningCount() const;

	static FColor SlotColours[32];

private:
	struct FLive
	{
		const FNMRingFxRecord* Record = nullptr;
		int32 Counter = 0;
		TWeakObjectPtr<UNiagaraComponent> Fx;
	};
	const FNMRingFxList* List = nullptr;
	const TArray<FVector>* Emitters = nullptr;
	FTransform Place;
	TArray<FLive> Live;
};
