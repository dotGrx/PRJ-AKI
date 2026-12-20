// PRJ AKI - the crowd engine (Docs/NM_Crowd.md), ported one to one from WWF No Mercy

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Engine/StreamableManager.h"
#include "NMCrowd.generated.h"

class ANMWrestler;
class UAudioComponent;
class USoundAttenuation;
class USoundBase;
class UNMEngineConfig;

/** One playing sound effect: its component and the channels its script layers hold. */
USTRUCT()
struct FNMVoice
{
	GENERATED_BODY()

	/** The longest stem's component: the handle (its IsPlaying() is the voice's). */
	UPROPERTY() TObjectPtr<UAudioComponent> Comp;
	/** The other stems of an id whose layers mix sends (NMSfx): started, stopped and faded with Comp. */
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Stems;
	int32 Sfx = -1;
	int32 Priority = 0;
	int32 Channels = 1;
	uint64 Serial = 0;
	bool bFading = false;
};

/** No Mercy's crowd sound engine, and the base of every other game's (an arena picks one: UNMArenaData::CrowdSound). */
UCLASS(Blueprintable)
class PRJAKI_API UNMCrowd : public UObject
{
	GENERATED_BODY()

public:
	virtual void Setup(UWorld* World, const TArray<ANMWrestler*>& Wrestlers, const UNMEngineConfig* InConfig);
	void SetWrestlers(const TArray<ANMWrestler*>& InWrestlers) { Wrestlers.Reset(); for (ANMWrestler* W : InWrestlers) { Wrestlers.Add(W); } }
	/** Once per 30 Hz match update, after the wrestlers and their anim events. */
	virtual void Step();
	/** Every rendered frame: the ambience envelope and its hard-panned layers follow the listener. */
	virtual void UpdatePresentation();
	virtual void StepScene();

	/** Crowd reaction for anim-event code 0x45..0x58 (code <= 0 restarts the ambience). */
	virtual void OnCrowdCode(int32 Code);
	virtual void OnMatchEvent(const struct FNMMatchEvent& Event) {}
	/** Stop the ambience and every handle. */
	virtual void StopAll();
	/** Every voice playing fades out over Ticks (a voice already fading is left alone). */
	virtual void FadeAllOut(int32 Ticks);
	/** The match-start sound bank stream or a wave's precache is still running. */
	bool IsPreloadPending() const;
	/** The precache's state for a log line. */
	FString DescribePrecache() const;
	/** While paused the ambience is neither started nor re-volumed. */
	virtual void SetPaused(bool bInPaused);
	bool IsPaused() const { return bPaused; }

	/** Count change n (1..3) on the pinned wrestler. */
	virtual void OnPinCount(ANMWrestler* Pinned, int32 Count);
	/** The pin broke before count 3: Count / Ticks = the referee timer (near fall = 2 / >= 20). */
	virtual void OnPinBroken(ANMWrestler* Pinned, int32 Count, int32 Ticks);

	/** Play an sfx at play volume (0x80 = 1.0). bTrackHandle. */
	UAudioComponent* PlayVoice(int32 Sfx, float PlayVolume, bool bTrackHandle, bool bRetrigger = false, USoundBase* Instead = nullptr, int32 EffectsBase = 0);
	/** The sfx's last tracked handle still plays. */
	bool IsSfxPlaying(int32 Sfx) const;
	void SetEffectsBase(int32 Base) { EffectsBase = FMath::Clamp(Base, 0, 127); }
	int32 GetEffectsBase() const { return EffectsBase; }
	/** The ambience stays off while held (UNMReverbSubsystem::StartProbe). */
	void HoldSilent(bool bHold) { bHeldSilent = bHold; }
	/** The volume by horizontal camera distance (cm), 0..1. */
	static float DistanceVolume(const UWorld* World, const FVector2D& Where);
	/** 0x80 in the arenas, 0x70 at location 0x14, 0x50 above. */
	int32 CrowdLevel() const { return LevelOverride >= 0 ? LevelOverride : AreaLevel >= 0 ? AreaLevel : Location < 0x14 ? 0x80 : (Location == 0x14 ? 0x70 : 0x50); }
	void SetLevelOverride(int32 Level);
	int32 LevelOverride = -1;
	/** A backstage area's own level, -1 the venue's rule; Location = the venue. */
	void SetAreaLevel(int32 Venue, int32 Level) { Location = Venue; AreaLevel = Level; }
	int32 AreaLevel = -1;

	/** The location: 0 = a normal arena, 0x14..0x18 = the special locations. */
	UPROPERTY(EditAnywhere, Category = "NM") int32 Location = 0;
	// Off: the crowd would count to three while the pin carries on.
	UPROPERTY(EditAnywhere, Category = "NM") bool bObservePins = false;
	/** Also play the pin count's HUD sounds (voices 112..114, near-fall sting 115). */
	UPROPERTY(EditAnywhere, Category = "NM") bool bPinHudSounds = true;
	/** The arena whose count sounds replace NM's crowd counting along (Arena Data: Count Style). */
	void SetCountArena(const class UNMArenaData* InArena) { CountArena = InArena; }
	/** Rendered sfx files carry -6 dB headroom. */
	UPROPERTY(EditAnywhere, Category = "NM") float RenderGain = 0.5f;

protected:
	/** The id's stem. */
	USoundBase* SoundFor(int32 Sfx, int32 Stem = 0);
	static int32 StemKey(int32 Sfx, int32 Stem) { return Sfx | (Stem << 16); }
	/** The pool's voice whose handle is Comp. */
	FNMVoice* FindVoice(const UAudioComponent* Comp);
	static bool IsVoicePlaying(const FNMVoice& V);
	static void StopVoice(FNMVoice& V);
	static void FadeVoice(FNMVoice& V, float Seconds);
	/** Fades the voice whose handle is Comp (or Comp alone when it is not in the pool). */
	void FadeHandle(UAudioComponent* Comp, float Seconds);
	void PreloadSounds();
	void Reap();
	/** Make room for Channels at Priority; false = no channel could be taken. */
	bool AllocateChannels(int32 Channels, int32 Priority);
	virtual void StartAmbience();
	void StartAmbienceLayer(int32 Layer);
	UWorld* GetCrowdWorld() const;
	void TrackVoice(UAudioComponent* Comp, int32 Priority, int32 Channels = 1);

	struct FPinTrack
	{
		bool bActive = false;
		bool bDone = false;
		int32 Count = 0;
		int32 Ticks = 0;
		int32 Shown = 0;
	};

	UPROPERTY() TArray<TObjectPtr<ANMWrestler>> Wrestlers;
	UPROPERTY() TObjectPtr<const UNMEngineConfig> Config;
	/** Every id's stems, keyed by StemKey (stem 0 of an id = the id). */
	UPROPERTY() TMap<int32, TObjectPtr<USoundBase>> Sounds;
	UPROPERTY() TObjectPtr<const class UNMArenaData> CountArena;
	UPROPERTY() TObjectPtr<USoundBase> AmbienceSound;
	UPROPERTY() TObjectPtr<USoundAttenuation> PanAttenuation;
	UPROPERTY() TArray<FNMVoice> Voices;
	/** The last tracked handle per sfx id. */
	UPROPERTY() TMap<int32, TObjectPtr<UAudioComponent>> Handles;
	/** The ooh's 3 rotating handles. */
	UPROPERTY() TObjectPtr<UAudioComponent> OohHandles[3];
	/** The ambience's two layers (left, right). */
	UPROPERTY() TObjectPtr<UAudioComponent> AmbLayers[2];
	TSet<int32> MissingSounds;
	bool bSoundPreloadPending = false;
	TSharedPtr<FStreamableHandle> SoundPreload;
	TArray<TWeakObjectPtr<class USoundWave>> PrecachingWaves;
	double PreloadDoneAt = 0.0;
	FPinTrack Pins[2];
	bool bAmbience = false;
	int32 AmbLevel = -1;
	double AmbStart = 0.0;
	bool AmbLayerStarted[2] = { false, false };
	bool AmbDecay[2] = { false, false };
	int32 OohCooldown = -1;
	int32 OohIndex = 0;
	bool bPaused = false;
	bool bHeldSilent = false;
	int32 EffectsBase = 0;
	uint64 NextSerial = 1;
};
