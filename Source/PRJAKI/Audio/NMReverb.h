// No Mercy's reverb on a submix, fed by No Mercy's voices; the network is an NM Reverb preset picked per arena or backstage room.

#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundEffectSubmix.h"
#include "Subsystems/WorldSubsystem.h"
#include "Containers/Ticker.h"
#include "Core/NMPaths.h"
#include "NMReverb.generated.h"

class USoundSubmix;
class UAudioComponent;
class UNMReverbPreset;

/** One section of the reverb network: taps in samples at 28805 Hz, coefficients in 32768ths. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMReverbSection
{
	GENERATED_BODY()

	/** Where the section reads its input (a). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Section", meta = (ClampMin = "0", ClampMax = "65535"))
	int32 Input = 0;
	/** Where it reads and writes its output (b). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Section", meta = (ClampMin = "0", ClampMax = "65535"))
	int32 Output = 0;
	/** a += b x Feedback / 32768, written back at Input. 0: none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Section", meta = (DisplayName = "Feedback (x / 32768)", ClampMin = "-32768", ClampMax = "32767"))
	int32 Feedback = 0;
	/** b += a x FeedForward / 32768, written back at Output. 0: none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Section", meta = (DisplayName = "Feed Forward (x / 32768)", ClampMin = "-32768", ClampMax = "32767"))
	int32 FeedForward = 0;
	/** The section's share of the output. 0: it feeds the network only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Section", meta = (DisplayName = "Gain (x / 32768)", ClampMin = "-32768", ClampMax = "32767"))
	int32 Gain = 0;
	/** A one-pole low-pass on b. 0: none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Section", meta = (DisplayName = "Low Pass (coefficient)", ClampMin = "0", ClampMax = "32767"))
	int32 LowPass = 0;

	static FNMReverbSection Make(int32 In, int32 Out, int32 Fb, int32 Ff, int32 G, int32 Lp)
	{
		FNMReverbSection S;
		S.Input = In; S.Output = Out; S.Feedback = Fb; S.FeedForward = Ff; S.Gain = G; S.LowPass = Lp;
		return S;
	}
};

/** An NM Reverb preset's settings. The defaults are No Mercy's one preset. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMReverbSettings
{
	GENERATED_BODY()

	FNMReverbSettings();

	/** The delay line, samples at 28805 Hz (No Mercy: 4000). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Network", meta = (ClampMin = "8", ClampMax = "65536"))
	int32 Length = 4000;
	/** The sections, run in order every sample. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Network")
	TArray<FNMReverbSection> Sections;
	/** How much of the wet bus's left side goes into the network. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Network", meta = (ClampMin = "0", ClampMax = "2"))
	float InputGainLeft = 1.f - 9597.f / 32768.f;
	/** The right side's share. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Network", meta = (ClampMin = "0", ClampMax = "2"))
	float InputGainRight = 23170.f / 32768.f;
	/** Every add saturates to the N64's s16. Off: the network runs unclipped. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Network")
	bool bSaturate = true;

	/** A trim on the reverb's output: 1 = No Mercy's unity. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trim", meta = (ClampMin = "0", ClampMax = "4", UIMax = "2"))
	float OutputGain = 1.f;
	/** Our sounds' level against the N64's mix (the rendered sfx carry -6 dB headroom). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trim", meta = (ClampMin = "0.01", ClampMax = "4"))
	float SourceLevel = 0.5f;
};

namespace NMReverb
{
	constexpr int32 NMRate = 28805;
	/** The engine clamps a send to 0..1, so the effect multiplies its input by this again. */
	constexpr float SendScale = 16.f;
	inline const TCHAR* SubmixPath() { return NMPaths::ReverbSubmix; }

	int32 Eq(int32 I);
	int32 Fx(int32 EffectsBase, int32 Send);
	float Dry(int32 Fx);
	float Wet(int32 Fx);
	float SendLevel(int32 Fx);
	PRJAKI_API USoundSubmix* Submix();
	PRJAKI_API void SetSend(UAudioComponent* Comp, int32 Fx);

	/** Run sample by sample with the sections in order, it gives the N64's 184-sample blocks exactly. */
	class PRJAKI_API FNetwork
	{
	public:
		bool Configure(const FNMReverbSettings& Settings, double Rate);
		void Reset();
		bool IsConfigured() const { return Line.Num() > 0; }
		double Process(double WetL, double WetR);

	private:
		struct FSection
		{
			int32 In = 0, Out = 0;
			double Feedback = 0.0, FeedForward = 0.0, Gain = 0.0;
			bool bLowPass = false;
			double Fc = 0.0, Fg = 1.0, Z = 0.0;
		};
		double Sat(double X) const { return bSaturate ? FMath::Clamp(X, -32768.0, 32767.0) : X; }
		TArray<FSection> Sections;
		TArray<double> Line;
		int32 Pos = 0;
		double GainL = 0.0, GainR = 0.0;
		bool bSaturate = true;
	};
}

class PRJAKI_API FNMReverb : public FSoundEffectSubmix
{
public:
	virtual void Init(const FSoundEffectSubmixInitData& InData) override;
	virtual void OnPresetChanged() override;
	/** The mixer folds the device's layout to stereo first, NM's two buses. */
	virtual uint32 GetDesiredInputChannelCountOverride() const override { return 2; }
	virtual void OnProcessAudio(const FSoundEffectSubmixInputData& InData, FSoundEffectSubmixOutputData& OutData) override;

private:
	float SampleRate = 48000.f;
	NMReverb::FNetwork Network;
	double InScale = 0.0;
	double OutScale = 0.0;
};

/** No Mercy's reverb as a submix effect preset, one asset per place. */
UCLASS(BlueprintType, meta = (DisplayName = "NM Reverb Preset"))
class PRJAKI_API UNMReverbPreset : public USoundEffectSubmixPreset
{
	GENERATED_BODY()

public:
	EFFECT_PRESET_METHODS(NMReverb)

	virtual FColor GetPresetColor() const override { return FColor(120, 96, 200); }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "SubmixEffectPreset", meta = (ShowOnlyInnerProperties))
	FNMReverbSettings Settings;
};

/**
 * Which preset the reverb submix runs: the arena's when play begins, a backstage room's while play is there.
 * Console: NMReverbRecord <seconds> <folder> [name]; NMReverbProbe <sfx> [seconds] [folder] [name].
 */
UCLASS()
class PRJAKI_API UNMReverbSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UNMReverbSubsystem* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	void SetAreaPreset(UNMReverbPreset* AreaPreset, int32 Venue);
	const UNMReverbPreset* GetActivePreset() const { return Active.Get(); }

	void StartRecording(double Seconds, const FString& Folder, const FString& Name);
	void StartProbe(const TArray<int32>& Sfx, double Seconds, const FString& Folder, const FString& Name);

private:
	void Apply(UNMReverbPreset* Preset, const TCHAR* Why);
	bool TickRecording(float DeltaTime);

	TWeakObjectPtr<UNMReverbPreset> ArenaPreset;
	TWeakObjectPtr<UNMReverbPreset> Active;
	bool bOverride = false;
	bool bApplied = false;

	// Audio-clock seconds: under -DeterministicAudio the clock is the rendered audio.
	FTSTicker::FDelegateHandle Ticker;
	TArray<int32> ProbeQueue;
	int32 ProbeSfx = -1;
	FString ProbeName;
	double ProbeSettle = 0.0;
	double RecordSeconds = 0.0;
	double PhaseStart = -1.0;
	int32 Phase = 0;
	FString RecordFolder, RecordName;
};
