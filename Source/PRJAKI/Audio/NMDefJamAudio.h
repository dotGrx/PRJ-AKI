
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Audio/NMCommentary.h"
#include "Arena/NMCrowd.h"
#include "NMDefJamAudio.generated.h"

class UAudioComponent;
class USoundBase;

/** One line of a speech file: its recording and tags. */
USTRUCT(BlueprintType)
struct FNMDJSpeechLine
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") TObjectPtr<USoundBase> Sound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") TArray<int32> Tags;
};

/** One speech file. */
USTRUCT(BlueprintType)
struct FNMDJSpeechFile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") int32 StreamId = 0;
	/** Recent lines it won't repeat. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") int32 History = 0;
	/** Each line plays once per power-on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") bool bOncePerSession = false;
	/** Per tag: the bits its lines may have. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") TArray<int32> FileMasks;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") TArray<FNMDJSpeechLine> Lines;
};

USTRUCT(BlueprintType)
struct FNMDJSpeechSegment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") int32 StreamId = 0;
	/** Per tag: 0 any, n the event's parameter n. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") TArray<int32> TagSources;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") TArray<int32> TagMasks;
};

USTRUCT(BlueprintType)
struct FNMDJSpeechNode
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") int32 Weight = 100;
	/** The node plays only if every one finds a line. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") TArray<FNMDJSpeechSegment> Segments;
};

/** One event of a speech bank's script. */
USTRUCT(BlueprintType)
struct FNMDJSpeechEvent
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") int32 Bank = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") int32 Id = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") int32 Priority = 500;
	/** Seconds it may wait queued. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") float QueueExpiry = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") bool bNoBackToBack = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") TArray<FNMDJSpeechNode> Nodes;
};

/** A table node of a sound patch. */
USTRUCT(BlueprintType)
struct FNMDJTable
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Table") int32 Min = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Table") int32 Max = 1000;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Table") TArray<int32> Values;

	int32 At(float X) const
	{
		if (Values.Num() == 0)
		{
			return 0;
		}
		const int64 I = (int64(FMath::FloorToInt(X)) - Min) * Values.Num() / FMath::Max(1, Max - Min + 1);
		return Values[FMath::Clamp<int64>(I, 0, Values.Num() - 1)];
	}
};

/** A Vendetta venue's crowd and speech sounds. */
UCLASS(BlueprintType)
class PRJAKI_API UNMDefJamAudioData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** The base crowd loops, crossfaded by intensity. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TObjectPtr<USoundBase> LoopBase;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TObjectPtr<USoundBase> LoopHigh;
	/** One clip every 8 s, by tension. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TArray<TObjectPtr<USoundBase>> ClipsCalm;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TArray<TObjectPtr<USoundBase>> ClipsTense;
	/** The walla layer. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TArray<TObjectPtr<USoundBase>> Walla;
	/** The venue's ambience: one clip every 49 s. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TArray<TObjectPtr<USoundBase>> Ambience;
	/** Cheers by level 1..3. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TArray<TObjectPtr<USoundBase>> Cheers;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TArray<TObjectPtr<USoundBase>> Reactions;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TArray<TObjectPtr<USoundBase>> Counts;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TObjectPtr<USoundBase> Boo;
	/** The Blazin' crowd, one stream at random. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TArray<TObjectPtr<USoundBase>> Blazin;
	// The stings.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stings") TObjectPtr<USoundBase> StingStartMatch;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stings") TObjectPtr<USoundBase> StingBlazinStart;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stings") TObjectPtr<USoundBase> StingBlazinReady;

	// The loop patch's tables.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") FNMDJTable LoopBaseVolume;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") FNMDJTable LoopBaseVolumeByTension;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") FNMDJTable LoopBasePitch;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") FNMDJTable LoopBasePitchByTension;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") FNMDJTable LoopBaseGate;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") FNMDJTable LoopHighVolume;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") FNMDJTable LoopHighPitch;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") FNMDJTable LoopHighGate;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") FNMDJTable ClipVolume;

	// VOLUMES.TXT's values (of 32767; speech of 127).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Volumes") int32 LoopVolume = 18000;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Volumes") int32 WallaVolume = 7733;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Volumes") int32 ReactionVolume = 19189;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Volumes") int32 ClipVolumeScale = 20500;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Volumes") int32 AmbienceVolume = 15000;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Volumes") int32 BlazinVolume = 30000;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Volumes") int32 CountVolume = 30000;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Volumes") int32 SpeechVolume = 90;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Volumes") int32 HeckleVolume = 79;

	// The crowd model's numbers.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") int32 BoredTimeMs = 3850;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") int32 LowerAmount = 90;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") int32 DamagePct = 130;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") int32 MaxIntensity = 850;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") int32 TensionTimeMs = 3000;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") int32 TensionInc = 20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") int32 TensionDec = 75;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") int32 CheerBoostLow = 50;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") int32 CheerBoostMed = 100;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") int32 CheerBoostHigh = 150;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") int32 HeckleIntervalMs = 20000;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") int32 HeckleVaryMs = 5000;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") int32 FlexBoredomMs = 20000;
	/** The venue's tag in Flex's files. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Model") int32 VenueTag = 10;

	// The speech banks: 0 Flex, 1 the heckles.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") TArray<FNMDJSpeechFile> Files;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speech") TArray<FNMDJSpeechEvent> Events;

	const FNMDJSpeechEvent* FindEvent(int32 Bank, int32 Id) const
	{
		return Events.FindByPredicate([Bank, Id](const FNMDJSpeechEvent& E) { return E.Bank == Bank && E.Id == Id; });
	}
	const FNMDJSpeechFile* FindFile(int32 StreamId) const
	{
		return Files.FindByPredicate([StreamId](const FNMDJSpeechFile& F) { return F.StreamId == StreamId; });
	}

	static UNMDefJamAudioData* LoadDefault();
};

struct PRJAKI_API FNMDJSpeech
{
	bool Pick(const UNMDefJamAudioData& Data, const FNMDJSpeechEvent& Event, const int32 (&Params)[4], TArray<USoundBase*>& OutLines);

private:
	bool PickLine(const FNMDJSpeechFile& File, const FNMDJSpeechSegment& Seg, const int32 (&Params)[4], int32& OutLine) const;
	TMap<int32, TArray<int32>> History;
};

/** Def Jam Vendetta's crowd on a No Mercy match. */
UCLASS(Blueprintable, meta = (DisplayName = "NM Def Jam Crowd"))
class PRJAKI_API UNMDefJamCrowd : public UNMCrowd
{
	GENERATED_BODY()

public:
	/** Unset: the Face Club's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam") TSoftObjectPtr<UNMDefJamAudioData> Audio;

	virtual void Setup(UWorld* World, const TArray<ANMWrestler*>& InWrestlers, const UNMEngineConfig* InConfig) override;
	virtual void Step() override;
	virtual void UpdatePresentation() override;
	virtual void OnCrowdCode(int32 Code) override;
	virtual void OnMatchEvent(const FNMMatchEvent& Event) override;
	virtual void OnPinCount(ANMWrestler* Pinned, int32 Count) override;
	virtual void OnPinBroken(ANMWrestler* Pinned, int32 Count, int32 Ticks) override;
	virtual void StopAll() override;
	virtual void FadeAllOut(int32 Ticks) override;

protected:
	virtual void StartAmbience() override;

private:
	struct FDJVoice
	{
		TWeakObjectPtr<UAudioComponent> Comp;
		int32 Kind = 0;
		float Azimuth = -1.f;
		double Start = 0.0;
		double FadeAt = -1.0;
		float FadeTime = 0.f;
		double EndAt = -1.0;
		float PitchFrom = 1.f, PitchTo = 1.f, PitchTime = 0.f;
		float Volume = 1.f;
		bool bMuted = true;
	};

	UAudioComponent* Play(USoundBase* Sound, int32 Kind, float Volume, float Pitch, float Azimuth, bool bMutable, float FadeIn = 0.f);
	int32 Count(int32 Kind) const;
	void Cheer(int32 Level, bool bReaction);
	int32 Level() const { return Intensity < 330.f ? 1 : (Intensity < 660.f ? 2 : 3); }
	void Heckle();
	void SetIntensity(float V) { Intensity = FMath::Clamp(V, 0.f, 999.f); }
	float Seconds() const { return float(Updates) / 30.f; }
	float Mixer() const;

	UPROPERTY() TObjectPtr<UNMDefJamAudioData> Data;
	TArray<FDJVoice> DJVoices;
	TWeakObjectPtr<UAudioComponent> LoopBaseComp, LoopHighComp, BlazinComp, HeckleComp;
	FNMDJSpeech Speech;
	TMap<TWeakObjectPtr<ANMWrestler>, FVector2D> Seen;
	float Intensity = 0.f, Tension = 0.f, Cap = 850.f, ShownIntensity = 0.f;
	int64 Updates = 0;
	int64 NextDecay = 0, NextTension = 0, NextClip = 0, NextAmbience = 0, NextWalla = 0, NextHeckle = 0;
	int32 ClipTurn = 0, AmbienceTurn = 0, WallaLast = -1;
	int32 BlazinCount = 0;
	float Mute = 1.f;
	double StartedAt = -1.0;
	bool bStarted = false, bFlyover = false, bHeckles = false, bOver = false;
	bool bVenueOff = false;
	int32 HeckleTurn = 0;
};

/** Funkmaster Flex on a No Mercy match. */
UCLASS(Blueprintable, meta = (DisplayName = "NM Def Jam Commentary"))
class PRJAKI_API UNMDefJamCommentary : public UNMCommentary
{
	GENERATED_BODY()

public:
	/** Unset: the Face Club's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam") TSoftObjectPtr<UNMDefJamAudioData> Audio;

	virtual void Setup(UWorld* World, const TArray<ANMWrestler*>& InWrestlers) override;
	virtual void Step(int32 MatchFrame) override;
	virtual void OnMatchEvent(const FNMMatchEvent& Event) override;

private:
	struct FQueued
	{
		const FNMDJSpeechEvent* Event = nullptr;
		int32 Params[4] = { 0, 0, 0, 0 };
		int32 Frame = 0;
		int64 Serial = 0;
	};
	void Queue(int32 Id, int32 P1 = -1, int32 P2 = 0);
	int32 GenderMix() const;
	float Speech() const;

	UPROPERTY() TObjectPtr<UNMDefJamAudioData> Data;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> PlayList;
	TArray<FQueued> Slots;
	int32 PlayPriority = 0;
	int32 LastEvent = -1;
	int64 NextSerial = 1;
	FNMDJSpeech Picker;
	TMap<TWeakObjectPtr<ANMWrestler>, int32> MomentumState;
	TMap<TWeakObjectPtr<ANMWrestler>, bool> MomentumAlternate;
	TMap<TWeakObjectPtr<ANMWrestler>, float> LastHealth;
	int32 QuietSince = 0;
	int32 BlazinSince = -1;
	bool bBlazinSaid = false, bBlazinLongSaid = false;
};
