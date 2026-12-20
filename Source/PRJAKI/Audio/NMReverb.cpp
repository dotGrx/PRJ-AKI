#include "Audio/NMReverb.h"

#include "Audio/NMMusic.h"
#include "Arena/NMArena.h"
#include "Arena/NMCrowd.h"
#include "FX/NMMatchFX.h"
#include "Match/NMMatchGameMode.h"
#include "AudioDevice.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "Serialization/Archive.h"
#include "Sound/SoundSubmix.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(NMReverb)

DEFINE_LOG_CATEGORY_STATIC(LogNMReverb, Log, All);

namespace
{
	// D_80053300
	const int16 EqPower[128] = {
		32767, 32764, 32757, 32744, 32727, 32704, 32677, 32644, 32607, 32564, 32517, 32464, 32407, 32344, 32277, 32205,
		32127, 32045, 31958, 31866, 31770, 31668, 31561, 31450, 31334, 31213, 31087, 30957, 30822, 30682, 30537, 30388,
		30234, 30075, 29912, 29744, 29572, 29395, 29214, 29028, 28838, 28643, 28444, 28241, 28033, 27821, 27605, 27385,
		27160, 26931, 26698, 26461, 26220, 25975, 25726, 25473, 25216, 24956, 24691, 24423, 24151, 23875, 23596, 23313,
		23026, 22736, 22442, 22145, 21845, 21541, 21234, 20924, 20610, 20294, 19974, 19651, 19325, 18997, 18665, 18331,
		17993, 17653, 17310, 16965, 16617, 16266, 15913, 15558, 15200, 14840, 14477, 14113, 13746, 13377, 13006, 12633,
		12258, 11881, 11503, 11122, 10740, 10357, 9971, 9584, 9196, 8806, 8415, 8023, 7630, 7235, 6839, 6442,
		6044, 5646, 5246, 4845, 4444, 4042, 3640, 3237, 2833, 2429, 2025, 1620, 1216, 810, 405, 0 };

	// D_80052F98
	constexpr int32 NMLength = 4000;
}

int32 NMReverb::Eq(int32 I)
{
	return EqPower[FMath::Clamp(I, 0, 127)];
}

int32 NMReverb::Fx(int32 EffectsBase, int32 Send)
{
	const int32 Base = FMath::Clamp(EffectsBase, 0, 127);
	const int32 S = Send & 0xFF;
	return (Base + (((0x80 - Base) * S) >> 7)) & 0xFF;
}

float NMReverb::Dry(int32 InFx)
{
	return float(Eq(InFx)) / 32768.f;
}

float NMReverb::Wet(int32 InFx)
{
	return float(Eq(127 - FMath::Clamp(InFx, 0, 127))) / 32768.f;
}

float NMReverb::SendLevel(int32 InFx)
{
	const float D = Dry(InFx);
	const float W = Wet(InFx);
	if (W <= 0.f || D <= 0.f)
	{
		return 0.f;   // fx 127 is unreachable (the largest is 121)
	}
	return FMath::Min(W / D / SendScale, 1.f);
}

USoundSubmix* NMReverb::Submix()
{
	static TWeakObjectPtr<USoundSubmix> Cached;
	if (!Cached.IsValid())
	{
		Cached = LoadObject<USoundSubmix>(nullptr, SubmixPath(), nullptr, LOAD_NoWarn);
		UE_CLOG(!Cached.IsValid(), LogNMReverb, Error, TEXT("NMREVERB no submix %s (Scripts/prjaki_reverb.py makes it)"), SubmixPath());
	}
	return Cached.Get();
}

void NMReverb::SetSend(UAudioComponent* Comp, int32 InFx)
{
	const float Level = SendLevel(InFx);
	USoundSubmix* S = Level > 0.f ? Submix() : nullptr;
	if (Comp && S)
	{
		Comp->SetSubmixSend(S, Level);
	}
}

FNMReverbSettings::FNMReverbSettings()
{
	Sections.Add(FNMReverbSection::Make(0, 2640, 9830, -9830, 0, 0));
	Sections.Add(FNMReverbSection::Make(880, 2160, 3276, -3276, 16383, 0));
	Sections.Add(FNMReverbSection::Make(2640, 3640, 3276, -3276, 16383, 0));
	Sections.Add(FNMReverbSection::Make(0, 3760, 8000, 0, 0, 20480));
	Length = NMLength;
}

bool NMReverb::FNetwork::Configure(const FNMReverbSettings& Settings, double Rate)
{
	const double Ratio = Rate > 0.0 ? Rate / double(NMRate) : 1.0;
	const bool bScale = FMath::Abs(Ratio - 1.0) > 1e-9;
	const auto Scale = [&](int32 Taps) { return bScale ? int32(FMath::RoundToDouble(double(Taps) * Ratio)) : Taps; };

	TArray<FSection> New;
	int32 MaxTap = 0;
	for (const FNMReverbSection& S : Settings.Sections)
	{
		FSection& N = New.AddDefaulted_GetRef();
		N.In = Scale(FMath::Max(S.Input, 0) & ~7);    // the N64 aligns its taps to 8 samples
		N.Out = Scale(FMath::Max(S.Output, 0) & ~7);
		N.Feedback = double(S.Feedback) / 32768.0;
		N.FeedForward = double(S.FeedForward) / 32768.0;
		N.Gain = double(S.Gain) / 32768.0;
		N.bLowPass = S.LowPass != 0;
		if (N.bLowPass)
		{
			// func_800308F0
			const double Fc = double(S.LowPass >> 1) / 16384.0;
			N.Fc = bScale ? FMath::Pow(Fc, 1.0 / Ratio) : Fc;
			N.Fg = 1.0 - N.Fc;
		}
		MaxTap = FMath::Max3(MaxTap, N.In, N.Out);
	}
	const int32 Len = FMath::Max(Scale(FMath::Max(Settings.Length, 8)), MaxTap + 1);

	bool bShape = Line.Num() != Len || New.Num() != Sections.Num();
	for (int32 I = 0; !bShape && I < New.Num(); ++I)
	{
		bShape = New[I].In != Sections[I].In || New[I].Out != Sections[I].Out || New[I].bLowPass != Sections[I].bLowPass;
	}
	if (!bShape)
	{
		for (int32 I = 0; I < New.Num(); ++I)
		{
			New[I].Z = Sections[I].Z;   // a gain change keeps the tail and the filters' state
		}
	}
	Sections = MoveTemp(New);
	GainL = Settings.InputGainLeft;
	GainR = Settings.InputGainRight;
	bSaturate = Settings.bSaturate;
	if (bShape)
	{
		Line.SetNumZeroed(Len);
		Reset();
	}
	return bShape;
}

void NMReverb::FNetwork::Reset()
{
	for (double& V : Line)
	{
		V = 0.0;
	}
	for (FSection& S : Sections)
	{
		S.Z = 0.0;
	}
	Pos = 0;
}

double NMReverb::FNetwork::Process(double WetL, double WetR)
{
	const int32 N = Line.Num();
	if (N == 0)
	{
		return 0.0;
	}
	// func_8002D240
	Line[Pos] = Sat(Sat(WetL * GainL) + WetR * GainR);
	double Acc = 0.0;
	for (FSection& S : Sections)
	{
		int32 II = Pos - S.In % N;
		int32 OI = Pos - S.Out % N;
		II += II < 0 ? N : 0;
		OI += OI < 0 ? N : 0;
		double A = Line[II];
		double B = Line[OI];
		if (S.FeedForward != 0.0)
		{
			B = Sat(B + A * S.FeedForward);
			if (!S.bLowPass)
			{
				Line[OI] = B;
			}
		}
		if (S.Feedback != 0.0)
		{
			A = Sat(A + B * S.Feedback);
			Line[II] = A;
		}
		if (S.bLowPass)
		{
			S.Z = S.Fg * B + S.Fc * S.Z;
			B = S.Z;
		}
		Line[OI] = B;
		if (S.Gain != 0.0)
		{
			Acc = Sat(Acc + B * S.Gain);
		}
	}
	Pos = Pos + 1 < N ? Pos + 1 : 0;
	return Acc;
}

void FNMReverb::Init(const FSoundEffectSubmixInitData& InData)
{
	SampleRate = InData.SampleRate > 0.f ? InData.SampleRate : 48000.f;
}

void FNMReverb::OnPresetChanged()
{
	GET_EFFECT_SETTINGS(NMReverb);
	const bool bShape = Network.Configure(Settings, SampleRate);
	const double Source = FMath::Max(double(Settings.SourceLevel), 0.01);
	// Our levels are the N64's x SourceLevel; the network works in its s16.
	InScale = double(NMReverb::SendScale) * 32768.0 / Source;
	OutScale = double(Settings.OutputGain) * Source / 32768.0;
	UE_LOG(LogNMReverb, Log, TEXT("NMREVERB effect %s at %.0f Hz: %d sections, line %d%s"), Preset.IsValid() ? *Preset->GetName() : TEXT("?"),
		SampleRate, Settings.Sections.Num(), Settings.Length, bShape ? TEXT(" (cleared)") : TEXT(""));
}

void FNMReverb::OnProcessAudio(const FSoundEffectSubmixInputData& InData, FSoundEffectSubmixOutputData& OutData)
{
	const int32 Frames = InData.NumFrames;
	const int32 InCh = InData.NumChannels;
	const int32 OutCh = OutData.NumChannels;
	const float* In = InData.AudioBuffer->GetData();
	float* Out = OutData.AudioBuffer->GetData();
	FMemory::Memzero(Out, sizeof(float) * OutData.AudioBuffer->Num());
	if (!Network.IsConfigured() || InCh <= 0 || OutCh <= 0)
	{
		return;
	}
	for (int32 F = 0; F < Frames; ++F)
	{
		const double L = double(In[F * InCh]) * InScale;
		const double R = double(In[F * InCh + (InCh > 1 ? 1 : 0)]) * InScale;
		const float Y = float(Network.Process(L, R) * OutScale);
		Out[F * OutCh] = Y;
		if (OutCh > 1)
		{
			Out[F * OutCh + 1] = Y;
		}
	}
}

UNMReverbSubsystem* UNMReverbSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UNMReverbSubsystem>() : nullptr;
}

bool UNMReverbSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UNMReverbSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const UNMArenaData* Arena = ANMWorldSettings::ArenaOf(&InWorld);
	ArenaPreset = Arena ? Arena->ReverbPreset.Get() : nullptr;
	Apply(ArenaPreset.Get(), TEXT("play begins"));
}

void UNMReverbSubsystem::Deinitialize()
{
	if (Ticker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
		Ticker.Reset();
	}
	// the menus (and the next map) start from the submix's own chain
	if (bOverride)
	{
		if (USoundSubmix* S = NMReverb::Submix())
		{
			UAudioMixerBlueprintLibrary::ClearSubmixEffectChainOverride(GetWorld(), S, 0.f);
		}
		bOverride = false;
	}
	Super::Deinitialize();
}

void UNMReverbSubsystem::SetAreaPreset(UNMReverbPreset* AreaPreset, int32 Venue)
{
	Apply(AreaPreset ? AreaPreset : ArenaPreset.Get(), *FString::Printf(TEXT("venue %d"), Venue));
}

void UNMReverbSubsystem::Apply(UNMReverbPreset* Preset, const TCHAR* Why)
{
	USoundSubmix* S = NMReverb::Submix();
	UWorld* World = GetWorld();
	if (!S || !World)
	{
		return;
	}
	// Naming the game's preset, or nothing, runs the submix's own chain.
	const USoundEffectSubmixPreset* Own = S->SubmixEffectChain.Num() > 0 ? S->SubmixEffectChain[0].Get() : nullptr;
	UNMReverbPreset* Want = (Preset && Preset != Own) ? Preset : nullptr;
	if (bApplied && Want == Active.Get() && (Want != nullptr) == bOverride)
	{
		return;
	}
	if (Want)
	{
		// An area change happens under the fade to black: the old preset's tail fades out as the new one fades in.
		TArray<USoundEffectSubmixPreset*> Chain;
		Chain.Add(Want);
		UAudioMixerBlueprintLibrary::SetSubmixEffectChainOverride(World, S, Chain, bApplied ? 0.25f : 0.f);
		bOverride = true;
	}
	else
	{
		UAudioMixerBlueprintLibrary::ClearSubmixEffectChainOverride(World, S, bApplied ? 0.25f : 0.f);
		bOverride = false;
	}
	Active = Want;
	bApplied = true;
	UE_LOG(LogNMReverb, Log, TEXT("NMREVERB %s: %s"), Why, Want ? *Want->GetName() : (Own ? *FString::Printf(TEXT("%s (the submix's own)"), *Own->GetName()) : TEXT("the submix's own chain (empty)")));
}

namespace
{
	bool WriteFloatWav(const FString& Path, const TArray<float>& Samples, int32 Channels, int32 Rate)
	{
		TUniquePtr<FArchive> Ar(IFileManager::Get().CreateFileWriter(*Path));
		if (!Ar)
		{
			return false;
		}
		const uint32 DataBytes = uint32(Samples.Num()) * sizeof(float);
		auto U32 = [&](uint32 V) { Ar->Serialize(&V, 4); };
		auto U16 = [&](uint16 V) { Ar->Serialize(&V, 2); };
		Ar->Serialize((void*)"RIFF", 4); U32(36 + DataBytes); Ar->Serialize((void*)"WAVE", 4);
		Ar->Serialize((void*)"fmt ", 4); U32(16); U16(3); U16(uint16(Channels)); U32(uint32(Rate)); U32(uint32(Rate * Channels * 4)); U16(uint16(Channels * 4)); U16(32);
		Ar->Serialize((void*)"data", 4); U32(DataBytes);
		Ar->Serialize((void*)Samples.GetData(), DataBytes);
		return Ar->Close();
	}

	FAudioDeviceHandle DeviceOf(const UWorld* World)
	{
		return World ? World->GetAudioDevice() : FAudioDeviceHandle();
	}
}

void UNMReverbSubsystem::StartRecording(double Seconds, const FString& Folder, const FString& Name)
{
	FAudioDeviceHandle Dev = DeviceOf(GetWorld());
	if (!Dev.IsValid())
	{
		UE_LOG(LogNMReverb, Warning, TEXT("NMREVERBREC no audio device (-nosound): nothing recorded"));
		return;
	}
	RecordSeconds = FMath::Max(Seconds, 0.1);
	RecordFolder = Folder;
	RecordName = Name;
	Dev->StartRecording(nullptr, float(RecordSeconds + 1.0));
	if (USoundSubmix* S = NMReverb::Submix())
	{
		Dev->StartRecording(S, float(RecordSeconds + 1.0));
	}
	Phase = 2;
	PhaseStart = Dev->GetAudioClock();
	UE_LOG(LogNMReverb, Log, TEXT("NMREVERBREC start at audio %.3f s for %.2f s (device %.0f Hz)"), PhaseStart, RecordSeconds, Dev->GetSampleRate());
	if (!Ticker.IsValid())
	{
		Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UNMReverbSubsystem::TickRecording));
	}
}

void UNMReverbSubsystem::StartProbe(const TArray<int32>& Sfx, double Seconds, const FString& Folder, const FString& Name)
{
	UWorld* World = GetWorld();
	const ANMMatchGameMode* GM = World ? World->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
	UNMCrowd* Crowd = GM && GM->GetMatchFX() ? GM->GetMatchFX()->GetCrowd() : nullptr;
	FAudioDeviceHandle Dev = DeviceOf(World);
	if (!Crowd || !Dev.IsValid() || Sfx.Num() == 0)
	{
		UE_LOG(LogNMReverb, Warning, TEXT("NMREVERBPROBE needs a match with an audio device and an id (crowd %d)"), Crowd ? 1 : 0);
		return;
	}
	Crowd->HoldSilent(true);
	Crowd->StopAll();
	const UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(World);
	UE_CLOG(Music && Music->IsBusy(), LogNMReverb, Warning, TEXT("NMREVERBPROBE music is playing: run the probe with -NMMatchMusic=0"));
	ProbeQueue = Sfx;
	ProbeSfx = ProbeQueue[0];
	ProbeQueue.RemoveAt(0);
	ProbeName = Name;
	ProbeSettle = 2.0;
	RecordSeconds = FMath::Max(Seconds, 0.5);
	RecordFolder = Folder;
	RecordName = FString::Printf(TEXT("%s_%03d"), *ProbeName, ProbeSfx);
	Phase = 1;
	PhaseStart = Dev->GetAudioClock();
	UE_LOG(LogNMReverb, Log, TEXT("NMREVERBPROBE sfx %d (%d more): silencing at audio %.3f s"), ProbeSfx, ProbeQueue.Num(), PhaseStart);
	if (!Ticker.IsValid())
	{
		Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UNMReverbSubsystem::TickRecording));
	}
}

bool UNMReverbSubsystem::TickRecording(float DeltaTime)
{
	UWorld* World = GetWorld();
	FAudioDeviceHandle Dev = DeviceOf(World);
	if (!Dev.IsValid() || Phase == 0)
	{
		Ticker.Reset();
		return false;
	}
	const double Now = Dev->GetAudioClock();
	if (Phase == 1)
	{
		// The settle counts once the bank is resident and precached, as in play.
		const ANMMatchGameMode* GM = World->GetAuthGameMode<ANMMatchGameMode>();
		const UNMCrowd* Crowd = GM && GM->GetMatchFX() ? GM->GetMatchFX()->GetCrowd() : nullptr;
		if (Crowd && Crowd->IsPreloadPending())
		{
			PhaseStart = Now;
			return true;
		}
	}
	if (Phase == 1 && Now - PhaseStart >= ProbeSettle)
	{
		StartRecording(RecordSeconds, RecordFolder, RecordName);
		const ANMMatchGameMode* GM = World->GetAuthGameMode<ANMMatchGameMode>();
		UNMCrowd* Crowd = GM && GM->GetMatchFX() ? GM->GetMatchFX()->GetCrowd() : nullptr;
		if (Crowd)
		{
			UE_CLOG(Crowd->IsPreloadPending(), LogNMReverb, Warning, TEXT("NMREVERBPROBE the sound bank's precache still runs: %s"), *Crowd->DescribePrecache());
			const UAudioComponent* A = Crowd->PlayVoice(ProbeSfx, 1.f, true, true, nullptr, Crowd->GetEffectsBase());
			UE_LOG(LogNMReverb, Log, TEXT("NMREVERBPROBE play sfx %d, base %d, preset %s: %s"), ProbeSfx, Crowd->GetEffectsBase(),
				Active.IsValid() ? *Active->GetName() : TEXT("the submix's own"), A ? TEXT("playing") : TEXT("no voice"));
		}
		return true;
	}
	if (Phase == 2 && Now - PhaseStart >= RecordSeconds)
	{
		Phase = 0;
		IFileManager::Get().MakeDirectory(*RecordFolder, true);
		for (int32 Which = 0; Which < 2; ++Which)
		{
			USoundSubmix* S = Which == 0 ? nullptr : NMReverb::Submix();
			if (Which == 1 && !S)
			{
				continue;
			}
			float Channels = 0.f, Rate = 0.f;
			const TArray<float> Copy(Dev->StopRecording(S, Channels, Rate));
			const FString Path = FPaths::Combine(RecordFolder, FString::Printf(TEXT("%s_%s.wav"), *RecordName, Which == 0 ? TEXT("main") : TEXT("wet")));
			const bool bOK = Channels > 0.f && WriteFloatWav(Path, Copy, int32(Channels), int32(Rate));
			UE_LOG(LogNMReverb, Log, TEXT("NMREVERBREC %s: %d frames, %d channels, %.0f Hz -> %s%s"), Which == 0 ? TEXT("main") : TEXT("wet"),
				Channels > 0.f ? Copy.Num() / int32(Channels) : 0, int32(Channels), Rate, *Path, bOK ? TEXT("") : TEXT(" (not written)"));
		}
		if (ProbeQueue.Num() > 0)
		{
			ProbeSfx = ProbeQueue[0];
			ProbeQueue.RemoveAt(0);
			RecordName = FString::Printf(TEXT("%s_%03d"), *ProbeName, ProbeSfx);
			Phase = 1;
			PhaseStart = Now;
			UE_LOG(LogNMReverb, Log, TEXT("NMREVERBPROBE sfx %d (%d more): silencing at audio %.3f s"), ProbeSfx, ProbeQueue.Num(), PhaseStart);
			return true;
		}
		UE_LOG(LogNMReverb, Log, TEXT("NMREVERBPROBE done"));
		Ticker.Reset();
		return false;
	}
	return true;
}

static FAutoConsoleCommandWithWorldAndArgs GNMReverbRecordCmd(
	TEXT("NMReverbRecord"),
	TEXT("NMReverbRecord <seconds> <folder> [name]: record the main mix and No Mercy's reverb submix to float WAVs"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UNMReverbSubsystem* R = UNMReverbSubsystem::Get(World))
		{
			R->StartRecording(Args.Num() > 0 ? FCString::Atod(*Args[0]) : 3.0, Args.Num() > 1 ? Args[1] : FPaths::ProjectSavedDir() / TEXT("Reverb"),
				Args.Num() > 2 ? Args[2] : TEXT("rec"));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GNMReverbProbeCmd(
	TEXT("NMReverbProbe"),
	TEXT("NMReverbProbe <sfx>[,<sfx>...] [seconds] [folder] [name]: silence the crowd, then play each sfx through the crowd's pool at the area's base and record it"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UNMReverbSubsystem* R = UNMReverbSubsystem::Get(World);
		if (!R)
		{
			return;
		}
		TArray<int32> Ids;
		TArray<FString> Parts;
		(Args.Num() > 0 ? Args[0] : FString(TEXT("13"))).ParseIntoArray(Parts, TEXT(","));
		for (const FString& P : Parts)
		{
			Ids.Add(FCString::Atoi(*P));
		}
		R->StartProbe(Ids, Args.Num() > 1 ? FCString::Atod(*Args[1]) : 3.0, Args.Num() > 2 ? Args[2] : FPaths::ProjectSavedDir() / TEXT("Reverb"),
			Args.Num() > 3 ? Args[3] : TEXT("probe"));
	}));
