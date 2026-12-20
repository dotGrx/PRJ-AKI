#include "Arena/NMCrowd.h"
#include "Arena/NMArena.h"
#include "Audio/NMReverb.h"
#include "Audio/NMSfx.h"
#include "FX/NMMatchFX.h"

#include "Core/NMData.h"
#include "Wrestler/NMWrestler.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"
#include "AudioDevice.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/PackageName.h"
#include "Core/NMPaths.h"

namespace
{
	constexpr int32 NumSfx = 0xB5;
	constexpr int32 SfxChannels = 24;
	constexpr int32 AmbienceSfx = 87;
	constexpr int32 OohSfx = 70;
	constexpr float Tick = 1.f / 96.f;
	constexpr float AudioUpdate = 1.f / 60.f;

	// sfx 87: two layers of the crowd loop, the right one 5 ticks after the left
	constexpr float AmbVolume = 80.f / 127.f;
	constexpr float AmbAttackTime = 30.f * Tick, AmbDecayTime = 124.f * Tick, AmbSustain = 109.f / 127.f;
	const float AmbPitch[2] = { 1.f, 1.122462f };
	const float AmbDelay[2] = { 0.f, 5.f * Tick };
	const float AmbSide[2] = { -1.f, 1.f };
	constexpr float PanDistance = 100.f;
	// the ambience has no base: its layers send 20 wherever play is
	int32 AmbFx() { return NMSfx::StemFx(AmbienceSfx, 0, 0); }

	constexpr int32 PinTicksPerCount = 30;
	constexpr float PinCrowdHealth = 50.f;
}

UWorld* UNMCrowd::GetCrowdWorld() const
{
	return GetOuter() ? GetOuter()->GetWorld() : nullptr;
}

void UNMCrowd::Setup(UWorld* World, const TArray<ANMWrestler*>& InWrestlers, const UNMEngineConfig* InConfig)
{
	Config = InConfig;
	for (ANMWrestler* W : InWrestlers)
	{
		Wrestlers.Add(W);
	}
	// the loop body of the crowd sample, else the whole sample looping
	AmbienceSound = LoadObject<USoundBase>(nullptr, NMPaths::CrowdLoopSound, nullptr, LOAD_NoWarn);
	if (!AmbienceSound)
	{
		AmbienceSound = LoadObject<USoundBase>(nullptr, NMPaths::CrowdSound, nullptr, LOAD_NoWarn);
	}
	PreloadSounds();
	PanAttenuation = NewObject<USoundAttenuation>(this);
	FSoundAttenuationSettings& A = PanAttenuation->Attenuation;
	A.bAttenuate = false;
	A.bSpatialize = true;
	A.bAttenuateWithLPF = false;
	A.bEnableListenerFocus = false;
	A.bEnableOcclusion = false;
	A.bEnableReverbSend = false;
	A.bEnablePriorityAttenuation = false;
	A.bEnableSubmixSends = true;
	A.SpatializationAlgorithm = ESoundSpatializationAlgorithm::SPATIALIZATION_Default;
	A.NonSpatializedRadiusStart = 0.f;
	A.NonSpatializedRadiusEnd = 0.f;
	UE_LOG(LogTemp, Log, TEXT("NMCROWD setup: ambience %s, level 0x%X"), AmbienceSound ? *AmbienceSound->GetName() : TEXT("missing"), CrowdLevel());
}

void UNMCrowd::PreloadSounds()
{
	// The whole sound bank stays resident for the match
	TArray<FSoftObjectPath> Paths;
	TArray<int32> Ids;
	for (int32 Sfx = 0; Sfx < NumSfx; ++Sfx)
	{
		// every stem of the id
		for (int32 Stem = 0; Stem < FMath::Max(1, NMSfx::NumStems(Sfx)); ++Stem)
		{
			const FString Path = NMSfx::StemObjectPath(Sfx, Stem);
			if (FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Path)))
			{
				Paths.Emplace(Path);
				Ids.Add(StemKey(Sfx, Stem));
			}
			else
			{
				MissingSounds.Add(StemKey(Sfx, Stem));
				UE_CLOG(NMSfx::IsRendered(Sfx), LogTemp, Error, TEXT("NMCROWD no %s (the import step audio)"), *Path);
			}
		}
	}
	if (Paths.Num() == 0)
	{
		return;
	}
	static FStreamableManager Streamable;
	const double T0 = FPlatformTime::Seconds();
	TWeakObjectPtr<UNMCrowd> WeakThis(this);
	bSoundPreloadPending = true;
	SoundPreload = Streamable.RequestAsyncLoad(Paths, FStreamableDelegate::CreateLambda([WeakThis, Paths, Ids, T0]()
	{
		UNMCrowd* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		UWorld* World = Self->GetCrowdWorld();
		FAudioDeviceHandle Device = World ? World->GetAudioDevice() : FAudioDeviceHandle();
		int32 Loaded = 0;
		for (int32 I = 0; I < Paths.Num(); ++I)
		{
			if (USoundBase* S = Cast<USoundBase>(Paths[I].ResolveObject()))
			{
				Self->Sounds.Add(Ids[I], S);
				++Loaded;
				USoundWave* Wave = Cast<USoundWave>(S);
				if (Wave && Device.IsValid())
				{
					Device->Precache(Wave, false, true, false);
					Self->PrecachingWaves.Add(Wave);
				}
			}
		}
		Self->bSoundPreloadPending = false;
		Self->PreloadDoneAt = FPlatformTime::Seconds();
		UE_LOG(LogTemp, Log, TEXT("NMCROWD preload: %d / %d sfx resident after %.0f ms (audio precache %s)"), Loaded, Paths.Num(),
			(FPlatformTime::Seconds() - T0) * 1000.0, Device.IsValid() ? TEXT("on") : TEXT("no device"));
	}), FStreamableManager::AsyncLoadHighPriority);
}

bool UNMCrowd::IsPreloadPending() const
{
	if (bSoundPreloadPending)
	{
		return true;
	}
	if (PreloadDoneAt > 0.0 && FPlatformTime::Seconds() - PreloadDoneAt < 10.0)
	{
		for (const TWeakObjectPtr<USoundWave>& W : PrecachingWaves)
		{
			if (W.IsValid() && W->GetPrecacheState() == ESoundWavePrecacheState::InProgress)
			{
				return true;
			}
		}
	}
	return false;
}

FString UNMCrowd::DescribePrecache() const
{
	int32 N[3] = { 0, 0, 0 };
	FString Running;
	for (const TWeakObjectPtr<USoundWave>& W : PrecachingWaves)
	{
		if (W.IsValid())
		{
			const ESoundWavePrecacheState S = W->GetPrecacheState();
			++N[int32(S)];
			if (S == ESoundWavePrecacheState::InProgress && N[1] <= 8)
			{
				Running += TEXT(" ") + W->GetName();
			}
		}
	}
	return FString::Printf(TEXT("%d done, %d running, %d not started%s"), N[2], N[1], N[0], *Running);
}

USoundBase* UNMCrowd::SoundFor(int32 Sfx, int32 Stem)
{
	const int32 Key = StemKey(Sfx, Stem);
	if (TObjectPtr<USoundBase>* Found = Sounds.Find(Key))
	{
		return *Found;
	}
	if (MissingSounds.Contains(Key))
	{
		return nullptr;
	}
	USoundBase* S = LoadObject<USoundBase>(nullptr, *NMSfx::StemObjectPath(Sfx, Stem), nullptr, LOAD_NoWarn);
	if (S)
	{
		Sounds.Add(Key, S);
	}
	else
	{
		MissingSounds.Add(Key);
	}
	return S;
}

bool UNMCrowd::IsVoicePlaying(const FNMVoice& V)
{
	if (IsValid(V.Comp) && V.Comp->IsPlaying())
	{
		return true;
	}
	for (const TObjectPtr<UAudioComponent>& S : V.Stems)
	{
		if (IsValid(S) && S->IsPlaying())
		{
			return true;
		}
	}
	return false;
}

void UNMCrowd::StopVoice(FNMVoice& V)
{
	if (IsValid(V.Comp))
	{
		V.Comp->Stop();
	}
	for (TObjectPtr<UAudioComponent>& S : V.Stems)
	{
		if (IsValid(S))
		{
			S->Stop();
		}
	}
}

void UNMCrowd::FadeVoice(FNMVoice& V, float Seconds)
{
	if (IsValid(V.Comp) && V.Comp->IsPlaying())
	{
		V.Comp->FadeOut(Seconds, 0.f, EAudioFaderCurve::Linear);
	}
	for (TObjectPtr<UAudioComponent>& S : V.Stems)
	{
		if (IsValid(S) && S->IsPlaying())
		{
			S->FadeOut(Seconds, 0.f, EAudioFaderCurve::Linear);
		}
	}
}

FNMVoice* UNMCrowd::FindVoice(const UAudioComponent* Comp)
{
	return Comp ? Voices.FindByPredicate([Comp](const FNMVoice& V) { return V.Comp == Comp; }) : nullptr;
}

void UNMCrowd::FadeHandle(UAudioComponent* Comp, float Seconds)
{
	if (FNMVoice* V = FindVoice(Comp))
	{
		FadeVoice(*V, Seconds);
	}
	else if (IsValid(Comp) && Comp->IsPlaying())
	{
		Comp->FadeOut(Seconds, 0.f, EAudioFaderCurve::Linear);
	}
}

void UNMCrowd::Reap()
{
	Voices.RemoveAll([](const FNMVoice& V) { return !IsVoicePlaying(V); });
}

bool UNMCrowd::AllocateChannels(int32 Channels, int32 Priority)
{
	int32 Used = 0;
	for (const FNMVoice& V : Voices)
	{
		Used += V.Channels;
	}
	while (SfxChannels - Used < Channels)
	{
		// func_8002985C: steal the lowest-priority channel whose priority <= the new sound's
		int32 Victim = INDEX_NONE;
		for (int32 I = 0; I < Voices.Num(); ++I)
		{
			const FNMVoice& V = Voices[I];
			if (V.Priority <= Priority && (Victim == INDEX_NONE || V.Priority < Voices[Victim].Priority
				|| (V.Priority == Voices[Victim].Priority && V.Serial < Voices[Victim].Serial)))
			{
				Victim = I;
			}
		}
		if (Victim == INDEX_NONE)
		{
			return SfxChannels - Used > 0;
		}
		UE_LOG(LogTemp, Log, TEXT("NMCROWD channel steal: sfx %d (prio %d) for prio %d"), Voices[Victim].Sfx, Voices[Victim].Priority, Priority);
		StopVoice(Voices[Victim]);
		Used -= Voices[Victim].Channels;
		Voices.RemoveAt(Victim);
	}
	return true;
}

UAudioComponent* UNMCrowd::PlayVoice(int32 Sfx, float PlayVolume, bool bTrackHandle, bool bRetrigger, USoundBase* Instead, int32 InEffectsBase)
{
	UWorld* World = GetCrowdWorld();
	if (!World || Sfx < 0 || Sfx >= NumSfx)
	{
		return nullptr;
	}
	// the id's stems (one per distinct send of its layers)
	TArray<USoundBase*> Stems;
	bool bAny = false;
	if (Instead)
	{
		Stems.Add(Instead);
		bAny = true;
	}
	else
	{
		Stems.Init(nullptr, NMSfx::NumStems(Sfx));
		for (int32 Stem = 0; Stem < Stems.Num(); ++Stem)
		{
			Stems[Stem] = SoundFor(Sfx, Stem);
			bAny |= Stems[Stem] != nullptr;
		}
	}
	if (!bAny)
	{
		return nullptr;
	}
	Reap();
	if (bRetrigger)
	{
		// func_80027514 with the retrigger flag
		for (int32 I = Voices.Num() - 1; I >= 0; --I)
		{
			if (Voices[I].Sfx == Sfx)
			{
				StopVoice(Voices[I]);
				Voices.RemoveAt(I);
			}
		}
	}
	if (!AllocateChannels(NMSfx::Channels(Sfx), NMSfx::Priority(Sfx)))
	{
		UE_LOG(LogTemp, Log, TEXT("NMCROWD sfx %d dropped: no channel at prio %d"), Sfx, NMSfx::Priority(Sfx));
		return nullptr;
	}
	// before CreateSound2D: a -nosound run gets no component
	static const bool bLogSfx = FParse::Param(FCommandLine::Get(), TEXT("NMLogReplaySfx"));
	if (bLogSfx)
	{
		FString Fx;
		for (int32 Stem = 0; !Instead && Stem < NMSfx::NumStems(Sfx); ++Stem)
		{
			const int32 F = NMSfx::StemFx(Sfx, Stem, InEffectsBase);
			Fx += FString::Printf(TEXT(" fx %d (%s send %d: dry %.3f, wet %.3f)"), F, NMSfx::StemIsRoot(Sfx, Stem) ? TEXT("root") : TEXT("spawned"),
				NMSfx::StemSend(Sfx, Stem), NMReverb::Dry(F), NMReverb::Wet(F));
		}
		const USoundBase* First = Instead ? Instead : (Stems[0] ? Stems[0] : Stems.Last());
		UE_LOG(LogTemp, Log, TEXT("NMVOICE sfx %d vol %.2f %s base %d%s"), Sfx, PlayVolume, First ? *First->GetName() : TEXT("?"), InEffectsBase,
			Instead ? TEXT(" (another game's sound: no NM reverb)") : *Fx);
	}
	float Pitch = 1.f;
	int32 PitchLow = 0, PitchHigh = 0;
	if (NMSfx::RandomPitch(Sfx, PitchLow, PitchHigh))
	{
		Pitch = FMath::Pow(2.f, float(FMath::RandRange(PitchLow, PitchHigh)) / 12.f);
	}
	TArray<UAudioComponent*> Comps;
	if (Instead)
	{
		if (UAudioComponent* A = UGameplayStatics::CreateSound2D(World, Instead, FMath::Max(0.f, PlayVolume), Pitch, 0.f, nullptr, false, true))
		{
			Comps.Add(A);
			const USoundWave* Wave = Cast<USoundWave>(Instead);
			if (Wave && Wave->bLooping && Wave->Duration > 0.f && Wave->Duration < INDEFINITELY_LOOPING_DURATION)
			{
				A->StopDelayed(Wave->Duration / FMath::Max(Pitch, 0.01f));
			}
		}
	}
	else
	{
		NMSfx::CreateVoice(World, Sfx, Stems, PlayVolume, Pitch, InEffectsBase, Comps);
	}
	if (Comps.Num() == 0)
	{
		return nullptr;
	}
	FNMVoice& V = Voices.AddDefaulted_GetRef();
	for (UAudioComponent* A : Comps)
	{
		A->bIsUISound = true;
		A->Play();
		if (A == Comps[0])
		{
			V.Comp = A;
		}
		else
		{
			V.Stems.Add(A);
		}
	}
	V.Sfx = Sfx;
	V.Priority = NMSfx::Priority(Sfx);
	V.Channels = NMSfx::Channels(Sfx);
	V.Serial = NextSerial++;
	if (bTrackHandle)
	{
		Handles.Add(Sfx, V.Comp);
	}
	return V.Comp;
}

void UNMCrowd::TrackVoice(UAudioComponent* Comp, int32 Priority, int32 Channels)
{
	if (!Comp)
	{
		return;
	}
	FNMVoice& V = Voices.AddDefaulted_GetRef();
	V.Comp = Comp;
	V.Sfx = -1;
	V.Priority = Priority;
	V.Channels = Channels;
	V.Serial = NextSerial++;
}

bool UNMCrowd::IsSfxPlaying(int32 Sfx) const
{
	// the handle is the voice's longest stem; any of its stems still playing counts
	const TObjectPtr<UAudioComponent>* H = Handles.Find(Sfx);
	if (!H || !IsValid(*H))
	{
		return false;
	}
	const UAudioComponent* Comp = *H;
	const FNMVoice* V = Voices.FindByPredicate([Comp](const FNMVoice& X) { return X.Comp == Comp; });
	return V ? IsVoicePlaying(*V) : Comp->IsPlaying();
}

float UNMCrowd::DistanceVolume(const UWorld* World, const FVector2D& Where)
{
	const APlayerCameraManager* Cam = World ? UGameplayStatics::GetPlayerCameraManager(World, 0) : nullptr;
	if (!Cam)
	{
		return 1.f;
	}
	// Where is a game-space point and the camera sits in drawn space
	const FVector C = Cam->GetCameraLocation();
	const float D = FVector2D::Distance(FVector2D(C.X, C.Y), NM::GameToDrawn(Where));
	return FMath::Max(0.f, FMath::Min(128.f, 96.f + FMath::TruncToFloat(32.f * (1.f - (D - 500.f) * 0.0004f)))) / 128.f;
}

void UNMCrowd::OnCrowdCode(int32 Code)
{
	if (Code <= 0)
	{
		if (!bAmbience && !bHeldSilent)
		{
			StartAmbience();
		}
		return;
	}
	const int32 Sfx = Config && Config->SoundCodeToSfx.IsValidIndex(Code) ? Config->SoundCodeToSfx[Code] : -1;
	if (Sfx < 0)
	{
		return;
	}
	const float Level = float(CrowdLevel()) / 128.f;
	if (Sfx == OohSfx)
	{
		if (OohCooldown >= 0)
		{
			UE_LOG(LogTemp, Log, TEXT("NMCROWD code 0x%X ooh held (cooldown %d)"), Code, OohCooldown);
			return;
		}
		OohHandles[OohIndex] = PlayVoice(OohSfx, Level, false);
		OohIndex = (OohIndex + 1) % 3;
		OohCooldown = 20;
		UE_LOG(LogTemp, Log, TEXT("NMCROWD code 0x%X -> ooh (sfx 70)"), Code);
		return;
	}
	if (IsSfxPlaying(Sfx))
	{
		UE_LOG(LogTemp, Log, TEXT("NMCROWD code 0x%X -> sfx %d skipped (still playing)"), Code, Sfx);
		return;
	}
	PlayVoice(Sfx, Level, true);
	UE_LOG(LogTemp, Log, TEXT("NMCROWD code 0x%X -> sfx %d"), Code, Sfx);
}

void UNMCrowd::StartAmbience()
{
	UWorld* World = GetCrowdWorld();
	if (!World)
	{
		return;
	}
	bAmbience = true;
	AmbStart = World->GetTimeSeconds();
	AmbLevel = CrowdLevel();
	for (int32 L = 0; L < 2; ++L)
	{
		AmbLayerStarted[L] = false;
		AmbDecay[L] = false;
	}
	Handles.Reset();
	StartAmbienceLayer(0);
	AmbLayerStarted[0] = true;
	UE_LOG(LogTemp, Log, TEXT("NMCROWD ambience start (sfx 87, level 0x%X)"), AmbLevel);
}

void UNMCrowd::StartAmbienceLayer(int32 L)
{
	UWorld* World = GetCrowdWorld();
	if (!World || !AmbienceSound || !AllocateChannels(1, NMSfx::Priority(AmbienceSfx)))
	{
		return;
	}
	const float Volume = RenderGain * AmbVolume * float(CrowdLevel()) / 128.f * NMReverb::Dry(AmbFx());
	UAudioComponent* A = UGameplayStatics::CreateSound2D(World, AmbienceSound, Volume, AmbPitch[L], 0.f, nullptr, false, true);
	if (!A)
	{
		return;
	}
	A->bIsUISound = true;
	A->bAllowSpatialization = true;
	A->AttenuationSettings = PanAttenuation;
	NMReverb::SetSend(A, AmbFx());
	FVector Loc = FVector::ZeroVector, Front = FVector::ForwardVector, Right = FVector::RightVector;
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
	{
		PC->GetAudioListenerPosition(Loc, Front, Right);
	}
	A->SetWorldLocation(Loc + Right * (AmbSide[L] * PanDistance));
	A->FadeIn(AmbAttackTime, 1.f, 0.f, EAudioFaderCurve::Linear);
	AmbLayers[L] = A;
	FNMVoice& V = Voices.AddDefaulted_GetRef();
	V.Comp = A;
	V.Sfx = AmbienceSfx;
	V.Priority = NMSfx::Priority(AmbienceSfx);
	V.Channels = 1;
	V.Serial = NextSerial++;
}

void UNMCrowd::Step()
{
	Reap();
	if (!bPaused)
	{
		// func_8001749C every unpaused update
		const int32 Level = CrowdLevel();
		if (bAmbience && Level != AmbLevel)
		{
			AmbLevel = Level;
			for (UAudioComponent* A : AmbLayers)
			{
				if (IsValid(A))
				{
					A->SetVolumeMultiplier(RenderGain * AmbVolume * float(Level) / 128.f * NMReverb::Dry(AmbFx()));
				}
			}
		}
		if (!bAmbience && !bHeldSilent)
		{
			StartAmbience();
		}
	}
	// func_801163C4
	for (int32 I = 0; bObservePins && I < Wrestlers.Num() && I < 2; ++I)
	{
		ANMWrestler* W = Wrestlers[I];
		FPinTrack& P = Pins[I];
		if (W && W->IsPinned())
		{
			if (!P.bActive)
			{
				P = FPinTrack();
				P.bActive = true;
				continue;
			}
			if (P.bDone)
			{
				continue;
			}
			if (++P.Ticks >= PinTicksPerCount)
			{
				P.Ticks = 0;
				++P.Count;
			}
			if (P.Count != P.Shown)
			{
				P.Shown = P.Count;
				OnPinCount(W, P.Count);
				P.bDone = P.Count >= 3;
			}
		}
		else if (P.bActive)
		{
			if (!P.bDone)
			{
				OnPinBroken(W, P.Count, P.Ticks);
			}
			P = FPinTrack();
		}
	}
	// func_80017C64: the ooh cooldown ticks down to -1 after the update
	if (OohCooldown >= 0)
	{
		--OohCooldown;
	}
}

void UNMCrowd::SetLevelOverride(int32 Level)
{
	LevelOverride = Level < 0 ? -1 : FMath::Min(Level, 0x7F * 2);
	const int32 Now = CrowdLevel();
	if (bAmbience && Now != AmbLevel)
	{
		AmbLevel = Now;
		for (UAudioComponent* A : AmbLayers)
		{
			if (IsValid(A))
			{
				A->SetVolumeMultiplier(RenderGain * AmbVolume * float(Now) / 128.f * NMReverb::Dry(AmbFx()));
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("NMCROWD level %d (a sequence's CrowdLevel; -1 the location's rule): now 0x%X"), Level, Now);
}

void UNMCrowd::StepScene()
{
	Reap();
	if (OohCooldown >= 0)
	{
		--OohCooldown;
	}
}

void UNMCrowd::UpdatePresentation()
{
	UWorld* World = GetCrowdWorld();
	if (!World || !bAmbience)
	{
		return;
	}
	const double T = World->GetTimeSeconds() - AmbStart;
	for (int32 L = 0; L < 2; ++L)
	{
		if (!AmbLayerStarted[L] && T >= AmbDelay[L])
		{
			AmbLayerStarted[L] = true;
			StartAmbienceLayer(L);
		}
		if (AmbLayerStarted[L] && !AmbDecay[L] && T >= AmbDelay[L] + AmbAttackTime)
		{
			AmbDecay[L] = true;
			if (IsValid(AmbLayers[L]))
			{
				AmbLayers[L]->AdjustVolume(AmbDecayTime, AmbSustain, EAudioFaderCurve::Linear);
			}
		}
	}
	FVector Loc, Front, Right;
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
	{
		PC->GetAudioListenerPosition(Loc, Front, Right);
		for (int32 L = 0; L < 2; ++L)
		{
			if (IsValid(AmbLayers[L]))
			{
				AmbLayers[L]->SetWorldLocation(Loc + Right * (AmbSide[L] * PanDistance));
			}
		}
	}
}

void UNMCrowd::SetPaused(bool bInPaused)
{
	// func_80018338: pausing stops every rumble motor
	if (bInPaused && !bPaused)
	{
		if (UNMMatchFX* FX = Cast<UNMMatchFX>(GetOuter()))
		{
			FX->StopRumbleMotors();
		}
	}
	if (bInPaused != bPaused)
	{
		if (UNMMatchFX* FX = Cast<UNMMatchFX>(GetOuter()))
		{
			FX->SetCommentaryPaused(bInPaused);
		}
	}
	bPaused = bInPaused;
}

void UNMCrowd::StopAll()
{
	// func_800176E8: the ambience fades over 0x1E, every tracked handle and the ooh handles over 2
	for (int32 L = 0; L < 2; ++L)
	{
		if (IsValid(AmbLayers[L]))
		{
			AmbLayers[L]->FadeOut(30.f * AudioUpdate, 0.f, EAudioFaderCurve::Linear);
		}
		AmbLayers[L] = nullptr;
		AmbLayerStarted[L] = false;
		AmbDecay[L] = false;
	}
	bAmbience = false;
	for (TPair<int32, TObjectPtr<UAudioComponent>>& H : Handles)
	{
		FadeHandle(H.Value, 2.f * AudioUpdate);
	}
	for (TObjectPtr<UAudioComponent>& H : OohHandles)
	{
		FadeHandle(H, 2.f * AudioUpdate);
	}
	UE_LOG(LogTemp, Log, TEXT("NMCROWD stop all"));
}

void UNMCrowd::FadeAllOut(int32 Ticks)
{
	if (UNMMatchFX* FX = Cast<UNMMatchFX>(GetOuter()))
	{
		FX->StopCommentary(float(Ticks) * AudioUpdate);
	}
	for (FNMVoice& V : Voices)
	{
		if (!V.bFading && IsVoicePlaying(V))
		{
			V.bFading = true;
			FadeVoice(V, float(Ticks) * AudioUpdate);
		}
	}
}

void UNMCrowd::OnPinCount(ANMWrestler* Pinned, int32 Count)
{
	if (Count < 1 || Count > 3)
	{
		return;
	}
	if (bPinHudSounds)
	{
		PlayVoice(111 + Count, 1.f, false, true);
	}
	const bool bCrowd = Pinned && Pinned->GetCondition() < PinCrowdHealth;
	if (bCrowd)
	{
		// crowd counting along, sfx 84 / 85 / 86
		if (!(CountArena && CountArena->IsCountSoundSilent(83 + Count)))
		{
			PlayVoice(83 + Count, DistanceVolume(GetCrowdWorld(), Pinned->GetPelvisGround()), true, false, CountArena ? CountArena->CountSoundFor(83 + Count) : nullptr,
				EffectsBase);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("NMCROWD pin count %d on %s (health %.0f, crowd %d)"), Count, Pinned ? *Pinned->GetDisplayName() : TEXT("?"),
		Pinned ? Pinned->GetCondition() : 0.f, bCrowd ? 1 : 0);
}

void UNMCrowd::OnPinBroken(ANMWrestler* Pinned, int32 Count, int32 Ticks)
{
	// a kick-out late in the two count is a near fall
	if (Count != 2 || Ticks < 20)
	{
		UE_LOG(LogTemp, Log, TEXT("NMCROWD pin broken at %d + %d (no near fall)"), Count, Ticks);
		return;
	}
	if (bPinHudSounds)
	{
		PlayVoice(115, 1.f, false, true);
	}
	const bool bCrowd = Pinned && Pinned->GetCondition() < PinCrowdHealth;
	if (bCrowd)
	{
		// the area's reverb base (Silent Count Sounds: none)
		if (!(CountArena && CountArena->IsCountSoundSilent(73)))
		{
			PlayVoice(73, DistanceVolume(GetCrowdWorld(), Pinned->GetPelvisGround()), true, false, CountArena ? CountArena->CountSoundFor(73) : nullptr, EffectsBase);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("NMCROWD near fall at %d + %d on %s (crowd %d)"), Count, Ticks, Pinned ? *Pinned->GetDisplayName() : TEXT("?"), bCrowd ? 1 : 0);
}
