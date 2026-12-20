// CrowdVAT - one crowd member type: its baked mesh and material, its clips (rows of the bone animation texture) and how it moves
// between them. Made by Scripts/prjaki_crowd_spike.py from an AnimToTexture bake (Docs/PRJAKI_Crowd3D.md).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "CrowdVATAnimSet.generated.h"

class UStaticMesh;
class UMaterialInterface;

/** How a member picks its next clip. */
UENUM(BlueprintType)
enum class ECrowdVATMode : uint8
{
	/** Loops one clip forever. */
	Single,
	/** At the end of each clip, a weighted pick from the anim set's random list. */
	RandomLoops,
	/** The anim set's state machine: idle, then sets of intro, loop and outro, picked by the mood (Def Jam Vendetta's audience). */
	StateMachine
};

/** A baked clip: a run of rows in the bone textures. */
USTRUCT(BlueprintType)
struct CROWDVAT_API FCrowdVATClip
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clip") FName Name;
	/** First baked frame (the texture row is this + 1: row 0 is the reference pose). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clip") int32 StartFrame = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clip", meta = (ClampMin = "1")) int32 NumFrames = 1;
};

/** A loop with its way in and out. Indices into Clips; -1 = none (go straight to / from the loop). */
USTRUCT(BlueprintType)
struct CROWDVAT_API FCrowdVATSet
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Set") FName Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Set") int32 Loop = INDEX_NONE;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Set") int32 Intro = INDEX_NONE;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Set") int32 Outro = INDEX_NONE;
};

/** One mood's chances, in percent, of going into each set when the idle or an outro ends (same order as Sets). The rest stays idle. */
USTRUCT(BlueprintType)
struct CROWDVAT_API FCrowdVATMood
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mood") FName Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mood") TArray<float> SetChance;
};

UCLASS(BlueprintType)
class CROWDVAT_API UCrowdVATAnimSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** The member: the static mesh AnimToTexture converted (its bake UV channel holds each vertex's texel in the weights texture). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Member") TObjectPtr<UStaticMesh> Mesh;
	/** A material instance of the crowd master with this member's bone textures and bake parameters. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Member") TObjectPtr<UMaterialInterface> Material;
	/** Which way the mesh faces in its own space, as a yaw in degrees: 0 = +X (UE's usual), 90 = +Y (Def Jam's people as imported).
	 *  The crowd editing tools use it to turn members toward their target. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Member") float ForwardYaw = 0.f;
	/** The material parameter collection the material reads the crowd clock from (scalars CrowdClock and CrowdClockPrev, UCrowdVATClock). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Member") TObjectPtr<class UMaterialParameterCollection> ClockCollection;

	/** Baked frames per second. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips", meta = (ClampMin = "1")) float SampleRate = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips") TArray<FCrowdVATClip> Clips;

	/** Crossfade from one clip into the next, in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Clips", meta = (ClampMin = "0")) float BlendTime = 0.2f;

	/** State machine: the base idle (a loop). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "State Machine") int32 IdleClip = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "State Machine") TArray<FCrowdVATSet> Sets;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "State Machine") TArray<FCrowdVATMood> Moods;
	/** Percent chance that a loop plays its outro when it ends; otherwise it repeats. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "State Machine", meta = (ClampMin = "0", ClampMax = "100")) float LoopExitChance = 30.f;

	/** Random loops: the clips and their weights. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Random Loops") TArray<int32> RandomClips;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Random Loops") TArray<float> RandomWeights;

	bool IsValidClip(int32 Index) const { return Clips.IsValidIndex(Index); }
	/** Seconds the clip lasts at play rate 1. */
	float ClipSeconds(int32 Index) const { return IsValidClip(Index) ? Clips[Index].NumFrames / FMath::Max(SampleRate, 1.f) : 1.f; }
};
