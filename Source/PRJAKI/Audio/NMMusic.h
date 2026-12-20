// NM's music request for the in-match music and the wrestler themes. The subsystem lives on the game instance because NM's theme
// outlives the match. A track loops sample-exact in the audio render: UE's whole-wave looping can't hold an intro.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Sound/SoundWaveProcedural.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include <atomic>
#include "NMMusic.generated.h"

class UAudioComponent;
enum class ENMMatchMusic : uint8;

/** One rendered piece of NM music: interleaved stereo at the driver's 28805 Hz. */
UCLASS()
class PRJAKI_API UNMMusicTrack : public UDataAsset
{
	GENERATED_BODY()

public:
	/** The import (PRJAKI_ONLY=music): a 16-bit stereo WAV with its 'smpl' loop. */
	UFUNCTION(BlueprintCallable, Category = "NM")
	bool ImportWav(const FString& Path);

	virtual void Serialize(FArchive& Ar) override;

	UPROPERTY(VisibleAnywhere, Category = "NM") int32 SampleRate = 28805;
	UPROPERTY(VisibleAnywhere, Category = "NM") int32 LoopStartFrame = 0;
	UPROPERTY(VisibleAnywhere, Category = "NM") int32 NumFrames = 0;

	TArray<int16> Pcm;   // bulk-serialized: 7 .. 11 MB, far too big for a tagged array property
};

/** The running theme. The audio render pulls samples: [0, end) once, then the loop region for ever. */
UCLASS()
class PRJAKI_API UNMMusicStream : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	void Init(const UNMMusicTrack* InTrack);

	void BeginFade(int32 Frames) { FadeFrames.store(FMath::Max(1, Frames)); FadeLeft.store(FMath::Max(1, Frames)); }

	void SetPlayVolume(int32 PlayVolume);

	void Fill(int16* Out, int32 NumSamples);

	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
	UPROPERTY() TObjectPtr<const UNMMusicTrack> Track;
	int64 Cursor = 0;   // the audio render's only
	std::atomic<int32> FadeFrames{ 0 };
	std::atomic<int32> FadeLeft{ -1 };
	std::atomic<float> VolumeGain{ 1.f };
	float Gain = 1.f;
	float RampTarget = 1.f;
	int32 RampLeft = 0;
};

UCLASS()
class PRJAKI_API UNMMusicSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UNMMusicSubsystem* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/**
	 * One request per update. The same id and Cue as the one playing carries on; another fades what plays and starts from the top.
	 * A wrestler's entrance theme gets its own Cue, so it restarts.
	 */
	void Step(int32 Id, int32 Fade, int32 Flag, int32 Cue = 0);

	int32 NewCue() { CueSerial = CueSerial == MAX_int32 ? 1 : CueSerial + 1; return CueSerial; }

	void TickFade();

	void NoteMenuStemsPlaying();

	/** Kept on UNMGameInstance; REMATCH doesn't pick again. Dev switches: -NMMusicSeed=<n>, -NMMatchMusic=<id>. */
	int32 PickMatchMusic();

	int32 ArenaMatchTrack(ENMMatchMusic Set, int32 Pick, const TSoftObjectPtr<UNMMusicTrack>& OwnTrack = TSoftObjectPtr<UNMMusicTrack>());

	static constexpr int32 VPW2VictoryMusic = 88;
	static int32 VPW2VictoryMusicId(int32 WinnerTheme);
	static constexpr int32 RevengeReplayMusic = 203;

	int32 OptionVolume() const;

	void SetVolume(int32 Volume);

	void ApplyOptionVolume();

	bool StepMenuRequest(int32 Fade);

	static int32 MusicIdOf(const struct FNMWrestlerRow& Row, int32 Costume);
	static int32 TrackNumber(const TSoftObjectPtr<UNMMusicTrack>& Track);
	static bool IsVPW2Theme(int32 Id);

	static int32 VictoryMusicId(int32 Decision, const int32* Theme, int32 Num = 2);

	/** Loads a track now and keeps it, so its start can't hitch. */
	UNMMusicTrack* LoadTrack(int32 Id);

	void Preload(const struct FNMWrestlerRow& Row, int32 Costume);

	bool IsBusy() const { return bPlaying; }

	/** -NMMusicTest: pulls the stream's samples through 2 loop wraps and compares them with the track; logs the result. */
	void SelfTest(int32 Id);

	/** -NMMusicPicks: logs the first pick of 24 seeds and 6000 picks' distribution. */
	void PickTest();

private:
	void Start(int32 Id);
	void StartFade(int32 Fade);
	void Stop();
	void TickDriver();
	uint32 NextRand();
	void SeedRand(uint32 Seed);

	UPROPERTY() TObjectPtr<UAudioComponent> Comp;
	UPROPERTY() TObjectPtr<UNMMusicStream> Stream;
	UPROPERTY() TMap<int32, TObjectPtr<UNMMusicTrack>> Tracks;

	int32 Current = -1;
	int32 CurrentCue = 0;
	int32 CueSerial = 0;
	int32 Wait = -1;
	bool bPlaying = false;   // logical, so a -nosound run runs the same state machine
	int32 FadeLeft = -1;
	int32 PlayingId = -1;
	int32 Updates = 0;
	int32 PlayVolume = 0x80;
	int32 LoggedVolume = 0x80;
	bool bStemsPlaying = false;
	uint32 RandState = 0;
};
