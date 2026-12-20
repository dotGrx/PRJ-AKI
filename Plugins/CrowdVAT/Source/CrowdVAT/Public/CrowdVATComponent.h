// CrowdVAT - the crowd: instances of one member type (UCrowdVATAnimSet), each running its own state machine on a crowd clock that
// keeps going in the editor and in game. The material poses every vertex from the bone textures, interpolating between frames and
// crossfading between clips.
//
// Each member's machine runs a clip ahead of what it plays, and its custom data holds the clip before, the clip playing and the next clip
// with its start time, so the GPU changes clip on time by itself. The CPU writes instance data only when some member's next-but-one change
// would come before another write could (UE re-sends and re-culls every instance of the component on any instance change), and then
// writes every member that is due: a few writes a second instead of one every frame.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CrowdVATAnimSet.h"
#include "CrowdVATComponent.generated.h"

/**
 * Per-instance custom data, read by the crowd material (NumCrowdData floats):
 *   0 play rate
 *   1 clip 0 first frame   2 clip 0 frames (negative: plays once, then holds its last frame)   3 clip 0 start (crowd clock, s)
 *   4 clip 1 first frame   5 clip 1 frames                                                       6 clip 1 start
 *   7 clip 2 first frame   8 clip 2 frames                                                       9 clip 2 start (1e9: none decided)
 * Clip 1 fades in over clip 0 from its start, and clip 2 over clip 1 from its start, each across the anim set's BlendTime.
 * Custom primitive data 1 = the blend time (s), set when the crowd starts. The clock is the world's (UCrowdVATClock), which the material
 * reads from the anim set's ClockCollection.
 */
// The Instances category (the per-member transform and custom data arrays) is hidden: the details panel builds an entry per member and
// checks them all every frame, which took 120 ms a frame with a 20,000-member crowd selected. Members are edited in the Crowd mode.
UCLASS(ClassGroup = Rendering, meta = (BlueprintSpawnableComponent), hidecategories = (Physics, Collision, Navigation, Instances))
class CROWDVAT_API UCrowdVATComponent : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	UCrowdVATComponent(const FObjectInitializer& ObjectInitializer);

	static constexpr int32 NumCrowdData = 10;

	/** The member type: mesh, material, clips and behaviour. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TObjectPtr<UCrowdVATAnimSet> AnimSet;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") ECrowdVATMode Mode = ECrowdVATMode::StateMachine;
	/** State machine: which row of the anim set's Moods the members draw from. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd", meta = (ClampMin = "0")) int32 Mood = 1;
	/** Single mode: the clip every member loops. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd", meta = (ClampMin = "0")) int32 SingleClip = 0;
	/** Each member's play rate, drawn once in this range. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") FVector2D PlayRate = FVector2D(0.95, 1.05);
	/** Members start as if they had been running this many seconds at most (each its own amount), so the crowd starts mid-motion. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd", meta = (ClampMin = "0")) float PreRoll = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") int32 Seed = 1;
	/** Animate in editor viewports too (the clock ticks with the editor). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") bool bAnimateInEditor = true;
	/** Lighting channels whose lights the crowd throws shadows from without being lit by them (in game, with Cast Shadow on). A light only
	 *  takes shadows from what it also lights, so a crowd that should shadow a floor lit by lights it must not be lit by itself (a ring's own
	 *  key lights, say) gets a hidden copy on these channels that only casts. Leave the crowd's own Lighting Channels off these. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lighting") FLightingChannels ShadowOnlyChannels;

	/** Changes the mood. A member's clip playing and the next one (already on the GPU) play out; it draws from the new mood after those. */
	UFUNCTION(BlueprintCallable, Category = "Crowd") void SetMood(int32 NewMood);
	/** Takes the mesh and material from the anim set. */
	UFUNCTION(BlueprintCallable, Category = "Crowd") void ApplyAnimSet();
	/** Starts every member over (new draws from the seed). Runs by itself when instances are removed; added ones just join in. */
	UFUNCTION(BlueprintCallable, Category = "Crowd") void RestartCrowd();
	/** The world's crowd clock as this crowd last saw it (UCrowdVATClock). */
	UFUNCTION(BlueprintPure, Category = "Crowd") double GetCrowdClock() const { return Clock; }
	/** Members whose data the last write sent to the GPU. */
	UFUNCTION(BlueprintPure, Category = "Crowd") int32 GetLastClipChanges() const { return LastClipChanges; }
	/** Frames since the last restart on which instance data went to the GPU, and frames in all. */
	UFUNCTION(BlueprintPure, Category = "Crowd") int32 GetInstanceWrites() const { return InstanceWrites; }
	UFUNCTION(BlueprintPure, Category = "Crowd") int32 GetFramesAdvanced() const { return FramesAdvanced; }
	/** Members the clock has taken past what is on the GPU (their next change isn't written yet). Always 0 unless something is wrong. */
	UFUNCTION(BlueprintPure, Category = "Crowd") int32 CountLateMembers() const;
	UFUNCTION(BlueprintCallable, Category = "Crowd") void SetShadowOnlyChannels(bool bChannel0, bool bChannel1, bool bChannel2);
	/** The hidden copy that casts on the Shadow Only Channels (game worlds, from the crowd's first tick; none when it isn't needed). */
	UFUNCTION(BlueprintPure, Category = "Crowd") UInstancedStaticMeshComponent* GetShadowProxy() const { return ShadowProxy; }

	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
	enum class EPhase : uint8 { Idle, Intro, Loop, Outro, Single, Random };

	/** A clip in a member's timeline: from Start on the crowd clock. */
	struct FSlot
	{
		double Start = 0.0;
		int16 Clip = 0;
		bool bOnce = false;
	};

	/** One member's state machine: the clip it decided last, when that ends, and where it is in its sets. */
	struct FMachine
	{
		double ClipStart = 0.0;
		double NextEvent = 0.0;
		uint32 Rng = 1;
		int16 Clip = 0;
		int16 Set = INDEX_NONE;
		EPhase Phase = EPhase::Idle;
		bool bOnce = false;
	};

	struct FMember
	{
		/** On the GPU: the clip before, the clip playing (from W[1].Start), the next (from W[2].Start). */
		FSlot W[3];
		/** Decided, not yet on the GPU: the change after W[2]. What is on the GPU is good until N.Start. */
		FSlot N;
		/** The machine as of N, and as of W[2] (SetMood decides N again from there). */
		FMachine Machine;
		FMachine BeforeN;
		float Rate = 1.f;
	};

	TArray<FMember> Members;
	double Clock = 0.0;
	double PrevClock = 0.0;
	/** The earliest N.Start: instance data must be written before the clock gets there. */
	double Deadline = 0.0;
	int32 LastClipChanges = 0;
	int32 InstanceWrites = 0;
	int32 FramesAdvanced = 0;
	/** Editor worlds: the core ticker, which runs every engine frame. The world's own tick skips components and tickables whenever no
	 *  viewport is realtime (LEVELTICK_TimeOnly), and the crowd would stop. Game worlds use the component tick, which pauses with the game. */
	FTSTicker::FDelegateHandle EditorTicker;
	/** The members again, hidden, on ShadowOnlyChannels, casting only. Every write of a member's data goes to it too, so it plays the same. */
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> ShadowProxy;

	bool WantsShadowProxy() const;
	/** Makes, rebuilds (member count changed) or removes the shadow proxy, as the settings ask. */
	void SyncShadowProxy();
	void DestroyShadowProxy();

	bool EditorTick(float DeltaTime);
	/** Runs the clock forward; writes the members that are due when the deadline is near. */
	void Advance(float DeltaTime);
	/** Moves every member whose blend into its playing clip is over a clip on (and any that would run out before Margin), and writes them. */
	void WriteDue(double Margin);

	bool HasClips() const;
	bool ShouldAnimate() const;
	void InitMember(int32 Index);
	/** W moves a clip on: the next becomes the playing one, N the next, and the machine decides a new N. */
	void Shift(FMember& M) const;
	/** Runs the machine to its next change of clip (loops that go round again aren't changes). Start = Never when there is none. */
	FSlot NextChange(FMachine& Mc, float Rate) const;
	void Play(FMachine& Mc, float Rate, int32 Clip, double At, bool bOnce) const;
	/** Mc's clip has ended at Mc.NextEvent: what comes next. Returns false when the member simply carries on (no change). */
	bool Step(FMachine& Mc, float Rate) const;
	/** The idle or an outro ended: draw a set from the mood, or stay idle. */
	bool Choose(FMachine& Mc, float Rate, double At) const;
	int32 PickRandomClip(uint32& Rng) const;
	void Write(int32 Index, const FMember& M);
	/** The world clock, with the anim set's collection registered to receive it. */
	class UCrowdVATClock* WorldClock() const;
	void UpdateDeadline();

	static float Rand01(uint32& State);
};
