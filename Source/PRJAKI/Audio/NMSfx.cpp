#include "Audio/NMSfx.h"

#include "Audio/NMReverb.h"
#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"
#include "Core/NMPaths.h"
#include "Audio/NMAudioTablesData.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMSfx, Log, All);

namespace
{
	struct FNMSfxSendsRow
	{
		int32 Num = 0;
		bool bRendered = false;
		int32 Sends[NMSfx::MaxStems] = { -1, -1, -1, -1 };
		bool bRoot[NMSfx::MaxStems] = { false, false, false, false };
		int32 Priority = 0, Channels = 0;
		bool bRandomPitch = false;
		int32 PitchLow = 0, PitchHigh = 0;
	};
	struct FNMSfxSendsTable
	{
		FNMSfxSendsRow Rows[NMSfx::NumIds];
	};

	const FNMSfxSendsRow& SendsRow(int32 Sfx)
	{
		static TNMTableCache<FNMSfxSendsTable> Cache;
		return Cache.Get([](FNMSfxSendsTable& T)
		{
			const UNMSfxStemsData* D = UNMSfxStemsData::Get();
			for (const FNMSfxStems& S : D ? D->Sounds : TArray<FNMSfxStems>())
			{
				if (S.Id < 0 || S.Id >= NMSfx::NumIds)
				{
					continue;
				}
				FNMSfxSendsRow& R = T.Rows[S.Id];
				R.Num = FMath::Min(S.Stems.Num(), NMSfx::MaxStems);
				R.bRendered = S.bRendered;
				R.Priority = S.Priority;
				R.Channels = S.Channels;
				R.bRandomPitch = S.bRandomPitch;
				R.PitchLow = S.RandomPitchLow;
				R.PitchHigh = S.RandomPitchHigh;
				for (int32 I = 0; I < R.Num; ++I)
				{
					R.Sends[I] = S.Stems[I].ReverbSend;
					R.bRoot[I] = S.Stems[I].bOwnChannel;
				}
			}
		}).Rows[Sfx];
	}
}

int32 NMSfx::NumStems(int32 Sfx)
{
	return Sfx >= 0 && Sfx < NumIds ? SendsRow(Sfx).Num : 0;
}

int32 NMSfx::StemSend(int32 Sfx, int32 Stem)
{
	return Stem >= 0 && Stem < NumStems(Sfx) ? SendsRow(Sfx).Sends[Stem] : 0;
}

bool NMSfx::StemIsRoot(int32 Sfx, int32 Stem)
{
	return Stem >= 0 && Stem < NumStems(Sfx) && SendsRow(Sfx).bRoot[Stem];
}

int32 NMSfx::StemFx(int32 Sfx, int32 Stem, int32 EffectsBase)
{
	// A 0xA7 spawn runs on a zeroed channel, so the base reaches the root script's layers only.
	return NMReverb::Fx(StemIsRoot(Sfx, Stem) ? EffectsBase : 0, StemSend(Sfx, Stem));
}

int32 NMSfx::Priority(int32 Sfx)
{
	return Sfx >= 0 && Sfx < NumIds ? SendsRow(Sfx).Priority : 0;
}

int32 NMSfx::Channels(int32 Sfx)
{
	return Sfx >= 0 && Sfx < NumIds ? SendsRow(Sfx).Channels : 0;
}

bool NMSfx::RandomPitch(int32 Sfx, int32& Low, int32& High)
{
	if (Sfx < 0 || Sfx >= NumIds || !SendsRow(Sfx).bRandomPitch)
	{
		return false;
	}
	Low = SendsRow(Sfx).PitchLow;
	High = SendsRow(Sfx).PitchHigh;
	return true;
}

bool NMSfx::IsRendered(int32 Sfx)
{
	return Sfx >= 0 && Sfx < NumIds && SendsRow(Sfx).bRendered;
}

FString NMSfx::StemObjectPath(int32 Sfx, int32 Stem)
{
	const FString Name = NumStems(Sfx) > 1 ? FString::Printf(TEXT("SFX_%03d_%c%03d"), Sfx, StemIsRoot(Sfx, Stem) ? TEXT('R') : TEXT('S'), StemSend(Sfx, Stem))
		: FString::Printf(TEXT("SFX_%03d"), Sfx);
	return NMPaths::Object(NMPaths::NoMercyAudio, *Name);
}

bool NMSfx::CreateVoice(UObject* WorldContext, int32 Sfx, const TArray<USoundBase*>& Sounds, float Volume, float Pitch, int32 EffectsBase,
	TArray<UAudioComponent*>& Out)
{
	Out.Reset();
	float Longest = -1.f;
	// A stem whose first buffer isn't decoded yet starts an audio update late.
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	FAudioDeviceHandle Device = World ? World->GetAudioDevice() : FAudioDeviceHandle();
	int32 NotReady = 0;
	for (int32 Stem = 0; Device.IsValid() && NumStems(Sfx) > 1 && Stem < Sounds.Num(); ++Stem)
	{
		if (USoundWave* W = Cast<USoundWave>(Sounds[Stem]))
		{
			if (W->GetPrecacheState() == ESoundWavePrecacheState::NotStarted)
			{
				Device->Precache(W, false, false, false);
			}
			NotReady += W->GetPrecacheState() != ESoundWavePrecacheState::Done ? 1 : 0;
		}
	}
	UE_CLOG(NotReady > 0, LogNMSfx, Log, TEXT("NMSFX sfx %d: %d of its %d stems still precaching (they may start an audio update apart)"), Sfx, NotReady, NumStems(Sfx));
	for (int32 Stem = 0; Stem < Sounds.Num() && Stem < NumStems(Sfx); ++Stem)
	{
		USoundBase* S = Sounds[Stem];
		if (!S)
		{
			continue;
		}
		const int32 Fx = StemFx(Sfx, Stem, EffectsBase);
		UAudioComponent* A = UGameplayStatics::CreateSound2D(WorldContext, S, FMath::Max(0.f, Volume) * NMReverb::Dry(Fx), Pitch, 0.f, nullptr, false, true);
		if (!A)
		{
			continue;
		}
		NMReverb::SetSend(A, Fx);
		const float D = S->GetDuration();
		if (D > Longest)
		{
			Longest = D;
			Out.Insert(A, 0);
		}
		else
		{
			Out.Add(A);
		}
	}
	return Out.Num() > 0;
}

UAudioComponent* NMSfx::Play2D(UObject* WorldContext, int32 Sfx, float Volume, int32 EffectsBase)
{
	TArray<USoundBase*> Sounds;
	for (int32 Stem = 0; Stem < NumStems(Sfx); ++Stem)
	{
		USoundBase* S = LoadObject<USoundBase>(nullptr, *StemObjectPath(Sfx, Stem), nullptr, LOAD_NoWarn);
		UE_CLOG(!S && IsRendered(Sfx), LogNMSfx, Error, TEXT("NMSFX no %s (the import step audio)"), *StemObjectPath(Sfx, Stem));
		Sounds.Add(S);
	}
	TArray<UAudioComponent*> Comps;
	if (!CreateVoice(WorldContext, Sfx, Sounds, Volume, 1.f, EffectsBase, Comps))
	{
		return nullptr;
	}
	for (UAudioComponent* A : Comps)
	{
		A->bIsUISound = true;   // play under the engine pause
		A->Play();
	}
	return Comps[0];
}
