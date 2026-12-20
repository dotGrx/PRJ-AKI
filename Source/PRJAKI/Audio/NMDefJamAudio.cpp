#include "Audio/NMDefJamAudio.h"

#include "Match/NMMatchEvents.h"
#include "FX/NMMatchFX.h"
#include "Wrestler/NMWrestler.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMDefJamAudio, Log, All);

namespace
{
	const TCHAR* const GDefaultAudio = NMPaths::DefJamFaceClubAudio;

	enum ENMDJVoice : int32 { VLoop = 1, VClip, VWalla, VAmbience, VCheer, VReaction, VBoo, VCount, VBlazin, VSting, VHeckle };

	bool IsFighter(const ANMWrestler* W)
	{
		return W && W->IsLegal() && !W->IsOffStage() && W->GetSideRole() == 0;
	}

	float Rand(float A, float B) { return FMath::FRandRange(A, B); }

	TMap<FString, TSet<int32>>& SessionPlayed()
	{
		static TMap<FString, TSet<int32>> Played;
		return Played;
	}

	float Vol(int32 V) { return FMath::Clamp(float(V) / 32767.f, 0.f, 2.f); }
}

UNMDefJamAudioData* UNMDefJamAudioData::LoadDefault()
{
	return LoadObject<UNMDefJamAudioData>(nullptr, GDefaultAudio, nullptr, LOAD_NoWarn);
}

bool FNMDJSpeech::PickLine(const FNMDJSpeechFile& File, const FNMDJSpeechSegment& Seg, const int32 (&Params)[4], int32& OutLine) const
{
	const TSet<int32>* Played = File.bOncePerSession ? SessionPlayed().Find(File.Name) : nullptr;
	TArray<int32> Eligible;
	for (int32 L = 0; L < File.Lines.Num(); ++L)
	{
		const FNMDJSpeechLine& Line = File.Lines[L];
		if (!Line.Sound || (Played && Played->Contains(L)))
		{
			continue;
		}
		bool bOk = true;
		for (int32 K = 0; K < Line.Tags.Num() && bOk; ++K)
		{
			const int32 Bit = 1 << FMath::Clamp(Line.Tags[K], 0, 30);
			const bool bFile = !File.FileMasks.IsValidIndex(K) || (File.FileMasks[K] & Bit) != 0;
			const bool bMask = !Seg.TagMasks.IsValidIndex(K) || (Seg.TagMasks[K] & Bit) != 0;
			const int32 Source = Seg.TagSources.IsValidIndex(K) ? Seg.TagSources[K] : 0;
			const bool bParam = Source <= 0 || Source > 3 || (Params[Source] & Bit) != 0;
			bOk = bFile && bMask && bParam;
		}
		if (bOk)
		{
			Eligible.Add(L);
		}
	}
	if (Eligible.Num() == 0)
	{
		return false;
	}
	const TArray<int32>* Recent = History.Find(File.StreamId);
	const TArray<int32> Fresh = Eligible.FilterByPredicate([Recent](int32 L) { return !Recent || !Recent->Contains(L); });
	if (Fresh.Num() > 0)
	{
		OutLine = Fresh[FMath::RandRange(0, Fresh.Num() - 1)];
		return true;
	}
	for (const int32 L : *Recent)
	{
		if (Eligible.Contains(L))
		{
			OutLine = L;
			return true;
		}
	}
	OutLine = Eligible[0];
	return true;
}

bool FNMDJSpeech::Pick(const UNMDefJamAudioData& Data, const FNMDJSpeechEvent& Event, const int32 (&Params)[4], TArray<USoundBase*>& OutLines)
{
	TArray<int32> Left;
	for (int32 N = 0; N < Event.Nodes.Num(); ++N)
	{
		if (Event.Nodes[N].Weight > 0)
		{
			Left.Add(N);
		}
	}
	while (Left.Num() > 0)
	{
		int32 Total = 0;
		for (const int32 N : Left)
		{
			Total += Event.Nodes[N].Weight;
		}
		int32 R = FMath::RandRange(0, FMath::Max(Total - 1, 0)), Take = Left.Num() - 1;
		for (int32 I = 0; I < Left.Num(); ++I)
		{
			R -= Event.Nodes[Left[I]].Weight;
			if (R < 0)
			{
				Take = I;
				break;
			}
		}
		const FNMDJSpeechNode& Node = Event.Nodes[Left[Take]];
		Left.RemoveAt(Take);
		TArray<TPair<const FNMDJSpeechFile*, int32>, TInlineAllocator<4>> Chosen;
		bool bAll = Node.Segments.Num() > 0;
		for (const FNMDJSpeechSegment& Seg : Node.Segments)
		{
			const FNMDJSpeechFile* File = Data.FindFile(Seg.StreamId);
			int32 Line = -1;
			if (!File || !PickLine(*File, Seg, Params, Line))
			{
				bAll = false;
				break;
			}
			Chosen.Emplace(File, Line);
		}
		if (!bAll)
		{
			continue;
		}
		for (const TPair<const FNMDJSpeechFile*, int32>& C : Chosen)
		{
			TArray<int32>& Recent = History.FindOrAdd(C.Key->StreamId);
			Recent.Remove(C.Value);
			Recent.Add(C.Value);
			while (Recent.Num() > FMath::Max(C.Key->History, 0))
			{
				Recent.RemoveAt(0);
			}
			if (C.Key->bOncePerSession)
			{
				SessionPlayed().FindOrAdd(C.Key->Name).Add(C.Value);
			}
			OutLines.Add(C.Key->Lines[C.Value].Sound);
		}
		return true;
	}
	return false;
}

void UNMDefJamCrowd::Setup(UWorld* World, const TArray<ANMWrestler*>& InWrestlers, const UNMEngineConfig* InConfig)
{
	Super::Setup(World, InWrestlers, InConfig);   // No Mercy's channel pool and sound bank: every sound effect of the match still goes through them
	Data = Audio.IsNull() ? UNMDefJamAudioData::LoadDefault() : Audio.LoadSynchronous();
	Cap = Data ? float(Data->MaxIntensity) : 850.f;
	UE_LOG(LogNMDefJamAudio, Log, TEXT("NMDJCROWD setup: %s (%d calm / %d tense clips, %d heckle files)"), Data ? *Data->GetName() : TEXT("no data: silent"),
		Data ? Data->ClipsCalm.Num() : 0, Data ? Data->ClipsTense.Num() : 0, Data ? Data->Files.Num() : 0);
}

float UNMDefJamCrowd::Mixer() const
{
	const UWorld* World = GetCrowdWorld();
	if (!World || StartedAt < 0.0)
	{
		return 1.f;
	}
	const float A = FMath::Clamp(float(World->GetTimeSeconds() - StartedAt) / 1.4f, 0.f, 1.f);
	return FMath::Lerp(2048.f / 32767.f, 1.f, A);
}

UAudioComponent* UNMDefJamCrowd::Play(USoundBase* Sound, int32 Kind, float Volume, float Pitch, float Azimuth, bool bMutable, float FadeIn)
{
	UWorld* World = GetCrowdWorld();
	if (!World || !Sound)
	{
		return nullptr;
	}
	UAudioComponent* A = UGameplayStatics::CreateSound2D(World, Sound, FMath::Max(Volume, 0.f), Pitch, 0.f, nullptr, false, true);
	if (!A)
	{
		return nullptr;
	}
	A->bIsUISound = true;   // an engine pause (the editor's) doesn't hold it: the crowd's own pause does
	if (Azimuth >= 0.f && PanAttenuation)
	{
		A->bAllowSpatialization = true;
		A->AttenuationSettings = PanAttenuation;
	}
	if (FadeIn > 0.f)
	{
		A->FadeIn(FadeIn, 1.f, 0.f, EAudioFaderCurve::Linear);
	}
	else
	{
		A->Play();
	}
	FDJVoice& V = DJVoices.AddDefaulted_GetRef();
	V.Comp = A;
	V.Kind = Kind;
	V.Azimuth = Azimuth;
	V.Start = World->GetTimeSeconds();
	V.Volume = Volume;
	V.bMuted = bMutable;
	V.PitchFrom = V.PitchTo = Pitch;
	return A;   // Vendetta's own audio, not No Mercy's 24 channels: FadeAllOut takes these itself
}

int32 UNMDefJamCrowd::Count(int32 Kind) const
{
	int32 N = 0;
	for (const FDJVoice& V : DJVoices)
	{
		N += (V.Kind == Kind && V.Comp.IsValid() && V.Comp->IsPlaying()) ? 1 : 0;
	}
	return N;
}

void UNMDefJamCrowd::StartAmbience()
{
	UWorld* World = GetCrowdWorld();
	if (!World || !Data)
	{
		return;
	}
	bAmbience = true;
	bStarted = true;
	StartedAt = World->GetTimeSeconds();
	Handles.Reset();
	LoopBaseComp = Play(Data->LoopBase, VLoop, 0.f, 1.f, -1.f, true);
	LoopHighComp = Play(Data->LoopHigh, VLoop, 0.f, 1.f, -1.f, true);
	NextClip = Updates + 8 * 30;
	NextWalla = Updates;
	NextAmbience = Updates;
	NextDecay = Updates + Data->BoredTimeMs * 30 / 1000;
	NextTension = Updates + Data->TensionTimeMs * 30 / 1000;
	if (!bFlyover)
	{
		// the match load stands for the venue flyover
		bFlyover = true;
		SetIntensity(900.f);
		ShownIntensity = Intensity;
		Cheer(2, false);
	}
	UE_LOG(LogNMDefJamAudio, Log, TEXT("NMDJCROWD start: intensity %.0f, tension %.0f"), Intensity, Tension);
}

void UNMDefJamCrowd::Cheer(int32 InLevel, bool bReaction)
{
	const int32 Kind = bReaction ? VReaction : VCheer;
	const TArray<TObjectPtr<USoundBase>>& Set = bReaction ? Data->Reactions : Data->Cheers;
	const int32 L = FMath::Clamp(InLevel, 1, 3);
	if (!Set.IsValidIndex(L - 1) || Count(Kind) >= 8)
	{
		return;
	}
	const float A = FMath::Lerp(73.f, 112.f, FMath::Clamp(Intensity / 665.f, 0.f, 1.f)), B = FMath::Max(360.f - A, 270.f);
	const bool bSwap = FMath::RandBool();
	const double Ends = (GetCrowdWorld() ? GetCrowdWorld()->GetTimeSeconds() : 0.0) + (bReaction ? Rand(5.7f, 6.f) : Rand(6.9f, 7.2f));
	for (int32 I = 0; I < 2; ++I)
	{
		const float Pitch = 1.f + (I == 0 ? 1.f : -1.f) * Rand(300.f, 500.f) / 4096.f;
		if (Play(Set[L - 1], Kind, Vol(Data->ReactionVolume), Pitch, (I == 0) != bSwap ? A : B, false))
		{
			DJVoices.Last().EndAt = Ends;
		}
	}
	NextWalla = Updates;
	UE_LOG(LogNMDefJamAudio, Log, TEXT("NMDJCROWD %s %d (intensity %.0f)"), bReaction ? TEXT("reaction") : TEXT("cheer"), L, Intensity);
}

void UNMDefJamCrowd::Heckle()
{
	// No fighter has heckle bits: the generic files.
	const FNMDJSpeechEvent* E = Data ? Data->FindEvent(1, 0x2000) : nullptr;
	if (!E || (HeckleComp.IsValid() && HeckleComp->IsPlaying()))
	{
		return;
	}
	int32 Men = 0, Women = 0;
	for (ANMWrestler* W : Wrestlers)
	{
		if (IsFighter(W))
		{
			(W->IsWomanByStyle() ? Women : Men) += 1;
		}
	}
	const int32 Params[4] = { 0, Women == 0 ? 1 : (Men == 0 ? 2 : 0), 0, 0 };
	TArray<USoundBase*> Lines;
	if (Speech.Pick(*Data, *E, Params, Lines) && Lines.Num() > 0)
	{
		HeckleComp = Play(Lines[0], VHeckle, float(Data->HeckleVolume) / 127.f, 1.f, Rand(-90.f, 90.f) + 360.f, false);
		UE_LOG(LogNMDefJamAudio, Log, TEXT("NMDJCROWD heckle %s"), *Lines[0]->GetName());
	}
	++HeckleTurn;
	const int32 Ms = Data->HeckleIntervalMs + Data->HeckleVaryMs - FMath::RandRange(0, 2 * Data->HeckleVaryMs);
	NextHeckle = Updates + Ms * 30 / 1000;
}

void UNMDefJamCrowd::Step()
{
	Super::Step();
	++Updates;
	if (!Data || IsPaused())
	{
		return;   // FUN_001c6178 runs only while the audio isn't paused
	}
	UWorld* World = GetCrowdWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	// No Mercy's spirit stands for Vendetta's momentum meter.
	for (ANMWrestler* W : Wrestlers)
	{
		if (!IsFighter(W))
		{
			continue;
		}
		const FVector2D Now2(W->GetCondition(), W->GetSpirit());
		const TWeakObjectPtr<ANMWrestler> Key(W);
		FVector2D* Was = Seen.Find(Key);
		if (!Was)
		{
			Seen.Add(Key, Now2);
			continue;
		}
		const float Lost = (Was->X - Now2.X) / FMath::Max(W->GetMaxHealth(), 1.f) * 1000.f;
		if (Lost > 0.f)
		{
			SetIntensity(Intensity + Lost / 100.f * float(Data->DamagePct));
			Tension = FMath::Max(0.f, Tension - float(Data->TensionDec));
		}
		const float Gain = (Now2.Y - Was->Y) * 10.f;
		if (Gain > float(Data->CheerBoostHigh))
		{
			Cheer(3, false);
			Heckle();
		}
		else if (Gain > float(Data->CheerBoostMed))
		{
			Cheer(2, false);
		}
		else if (Gain > float(Data->CheerBoostLow))
		{
			Cheer(1, false);
		}
		*Was = Now2;
	}
	if (Updates >= NextDecay)
	{
		SetIntensity(Intensity - float(Data->LowerAmount));
		NextDecay = Updates + Data->BoredTimeMs * 30 / 1000;
	}
	if (Updates >= NextTension)
	{
		Tension = FMath::Min(999.f, Tension + float(Data->TensionInc));
		NextTension = Updates + Data->TensionTimeMs * 30 / 1000;
	}
	if (bStarted)
	{
		if (Updates >= NextClip)
		{
			const TArray<TObjectPtr<USoundBase>>& Pool = Tension < 104.f ? Data->ClipsCalm : Data->ClipsTense;
			if (Pool.Num() > 0)
			{
				const float V = Vol(Data->ClipVolumeScale) * float(Data->ClipVolume.At(FMath::Min(Intensity, Cap) + Tension)) / 32767.f;
				Play(Pool[FMath::RandRange(0, Pool.Num() - 1)], VClip, V, 1.f, float(90 * (ClipTurn++ & 3)), true);
			}
			NextClip = Updates + 8 * 30;
		}
		if (Updates >= NextWalla && Data->Walla.Num() > 0)
		{
			int32 Pick = FMath::RandRange(0, Data->Walla.Num() - 1);
			if (Data->Walla.Num() > 1 && Pick == WallaLast)
			{
				Pick = (Pick + 1) % Data->Walla.Num();
			}
			WallaLast = Pick;
			if (Play(Data->Walla[Pick], VWalla, Vol(Data->WallaVolume), 1.f, (Updates / 60) & 1 ? 90.f : 270.f, true, 0.34f))
			{
				FDJVoice& V = DJVoices.Last();
				V.FadeAt = Now + Rand(1.4f, 3.f);
				V.FadeTime = FMath::Max(0.2f, float(3.6 - (V.FadeAt - Now)));
			}
			NextWalla = Updates + 2 * 30;
		}
		if (Updates >= NextAmbience && Data->Ambience.Num() > 0 && !bVenueOff)
		{
			Play(Data->Ambience[FMath::RandRange(0, Data->Ambience.Num() - 1)], VAmbience, Vol(Data->AmbienceVolume), 1.f, float(90 * (AmbienceTurn++ & 3)), true);
			NextAmbience = Updates + 49 * 30;
		}
		// the loops run on: one that ended starts again (the patch re-triggers its streams)
		if (LoopBaseComp.IsValid() && !LoopBaseComp->IsPlaying())
		{
			LoopBaseComp->Play();
		}
		if (LoopHighComp.IsValid() && !LoopHighComp->IsPlaying())
		{
			LoopHighComp->Play();
		}
		if (BlazinCount > 0 && BlazinComp.IsValid() && !BlazinComp->IsPlaying())
		{
			BlazinComp->Play();
		}
	}
	if (bHeckles && BlazinCount == 0 && Updates >= NextHeckle)
	{
		Heckle();
	}
	for (int32 I = DJVoices.Num() - 1; I >= 0; --I)
	{
		FDJVoice& V = DJVoices[I];
		UAudioComponent* C = V.Comp.Get();
		if (!C || (!C->IsPlaying() && Now - V.Start > 0.5))
		{
			DJVoices.RemoveAt(I);
			continue;
		}
		if (V.FadeAt >= 0.0 && Now >= V.FadeAt)
		{
			C->FadeOut(FMath::Max(V.FadeTime, 0.05f), 0.f, EAudioFaderCurve::Linear);
			V.FadeAt = -1.0;
		}
		if (V.EndAt >= 0.0 && Now >= V.EndAt)
		{
			C->FadeOut(0.05f, 0.f, EAudioFaderCurve::Linear);
			V.EndAt = -1.0;
		}
	}
}

void UNMDefJamCrowd::UpdatePresentation()
{
	UWorld* World = GetCrowdWorld();
	if (!World || !Data)
	{
		return;
	}
	const float Dt = World->GetDeltaSeconds();
	const double Now = World->GetTimeSeconds();
	const float Target = FMath::Min(Intensity, Cap);
	ShownIntensity = FMath::FInterpConstantTo(ShownIntensity, Target, Dt, FMath::Max(FMath::Abs(Target - ShownIntensity), 1.f));
	Mute = FMath::FInterpConstantTo(Mute, BlazinCount > 0 ? 0.f : 1.f, Dt, 2.f);
	const float Master = Mixer();
	const float I = ShownIntensity;
	if (UAudioComponent* B = LoopBaseComp.Get())
	{
		const float Gate = Data->LoopBaseGate.Values.Num() ? float(Data->LoopBaseGate.At(I) != 0) : 1.f;
		const float V = Vol(Data->LoopVolume) * FMath::Clamp(float(Data->LoopBaseVolumeByTension.At(Tension) + Data->LoopBaseVolume.At(I)), 0.f, 32767.f) / 32767.f;
		B->SetVolumeMultiplier(FMath::Max(V * Gate * Master * Mute, 0.001f));
		B->SetPitchMultiplier(FMath::Clamp(float(Data->LoopBasePitch.At(I) + Data->LoopBasePitchByTension.At(Tension)) / 4096.f, 0.4f, 2.f));
	}
	if (UAudioComponent* H = LoopHighComp.Get())
	{
		const float Gate = Data->LoopHighGate.Values.Num() ? float(Data->LoopHighGate.At(I) != 0) : 1.f;
		const float V = Vol(Data->LoopVolume) * float(Data->LoopHighVolume.At(I)) / 32767.f;
		H->SetVolumeMultiplier(FMath::Max(V * Gate * Master * Mute, 0.001f));
		H->SetPitchMultiplier(FMath::Clamp(float(Data->LoopHighPitch.At(I)) / 4096.f, 0.4f, 2.f));
	}
	FVector Loc = FVector::ZeroVector, Front = FVector::ForwardVector, Right = FVector::RightVector;
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
	{
		PC->GetAudioListenerPosition(Loc, Front, Right);
	}
	for (FDJVoice& V : DJVoices)
	{
		UAudioComponent* C = V.Comp.Get();
		if (!C || V.Kind == VLoop)
		{
			continue;
		}
		C->SetVolumeMultiplier(FMath::Max(V.Volume * Master * (V.bMuted ? Mute : 1.f), 0.001f));
		if (V.PitchTime > 0.f)
		{
			C->SetPitchMultiplier(FMath::Lerp(V.PitchFrom, V.PitchTo, FMath::Clamp(float(Now - V.Start) / V.PitchTime, 0.f, 1.f)));
		}
		if (V.Azimuth >= 0.f)
		{
			const float R = FMath::DegreesToRadians(V.Azimuth);
			C->SetWorldLocation(Loc + (Front * FMath::Cos(R) + Right * FMath::Sin(R)) * 100.f);
		}
	}
}

void UNMDefJamCrowd::OnCrowdCode(int32 Code)
{
	// Def Jam's crowd reacts to damage and momentum, not per-move codes; a code <= 0 still restarts the ambience.
	if (Code <= 0 && !bAmbience)
	{
		StartAmbience();
	}
}

void UNMDefJamCrowd::OnMatchEvent(const FNMMatchEvent& E)
{
	if (!Data)
	{
		return;
	}
	switch (E.Type)
	{
	case ENMMatchEvent::MatchStart:
		Play(Data->StingStartMatch, VSting, 1.f, 1.f, -1.f, false);
		bHeckles = true;
		NextHeckle = Updates + (Data->HeckleIntervalMs + Data->HeckleVaryMs - FMath::RandRange(0, 2 * Data->HeckleVaryMs)) * 30 / 1000;
		break;
	case ENMMatchEvent::MatchEnd:
		Cap = 999.f;
		SetIntensity(999.f);
		Cheer(3, false);
		bHeckles = false;
		bOver = true;
		break;
	case ENMMatchEvent::VictoryScene:
		Cheer(3, false);
		bVenueOff = true;
		for (FDJVoice& V : DJVoices)
		{
			if (V.Kind == VAmbience && V.Comp.IsValid())
			{
				V.Comp->FadeOut(0.1f, 0.f, EAudioFaderCurve::Linear);
			}
		}
		UE_LOG(LogNMDefJamAudio, Log, TEXT("NMDJCROWD ENDMATCH: cheer 3, the venue loops off"));
		break;
	case ENMMatchEvent::Reversal:
		Cheer(Level(), false);
		break;
	case ENMMatchEvent::SubmissionEscape:
		Cheer(1, true);
		break;
	case ENMMatchEvent::RingOut:
	{
		int32 Out = 0;
		for (ANMWrestler* W : Wrestlers)
		{
			Out += IsFighter(W) && W->GetLocation() != ENMLocation::Ring ? 1 : 0;
		}
		if (E.Value == 1 && Out == 1)
		{
			if (Count(VBoo) < 4 && Data->Boo)
			{
				for (int32 V = 0; V < 2; ++V)
				{
					if (Play(Data->Boo, VBoo, Vol(Data->ReactionVolume), 3200.f / 4096.f, V == 0 ? 90.f : 271.f, false, 0.38f))
					{
						FDJVoice& DV = DJVoices.Last();
						DV.PitchFrom = (3200.f + 200.f * V) / 4096.f;
						DV.PitchTo = (4096.f + 200.f * V) / 4096.f;
						DV.PitchTime = 0.33f;
						DV.FadeAt = DV.Start + 3.65;
						DV.FadeTime = 1.15f;
					}
				}
				UE_LOG(LogNMDefJamAudio, Log, TEXT("NMDJCROWD boo: %s left the ring"), E.Who ? *E.Who->GetDisplayName() : TEXT("?"));
			}
		}
		else if (E.Value == 1 || Out == 0)
		{
			Cheer(Level(), false);
		}
		break;
	}
	case ENMMatchEvent::Special:
		if (const UNMMatchFX* FX = Cast<UNMMatchFX>(GetOuter()))
		{
			const int32 Slot = Wrestlers.IndexOfByKey(E.Who);
			if (FX->IsHumanSlot(Slot))
			{
				Play(Data->StingBlazinReady, VSting, 1.f, 1.f, -1.f, false);
			}
		}
		break;
	case ENMMatchEvent::SpecialMove:
		if (E.Value == 1)
		{
			Play(Data->StingBlazinStart, VSting, 1.f, 1.f, -1.f, false);
			Cheer(3, false);
			Cap = 999.f;
			SetIntensity(999.f);
			if (BlazinCount++ == 0 && Data->Blazin.Num() > 0)
			{
				BlazinComp = Play(Data->Blazin[FMath::RandRange(0, Data->Blazin.Num() - 1)], VBlazin, Vol(Data->BlazinVolume), 1.f, -1.f, false, 0.15f);
			}
			UE_LOG(LogNMDefJamAudio, Log, TEXT("NMDJCROWD Blazin' (%s's special move)"), E.Who ? *E.Who->GetDisplayName() : TEXT("?"));
		}
		else if (BlazinCount > 0 && --BlazinCount == 0)
		{
			Cap = bOver ? 999.f : float(Data->MaxIntensity);
			if (BlazinComp.IsValid())
			{
				BlazinComp->FadeOut(0.15f, 0.f, EAudioFaderCurve::Linear);
			}
			BlazinComp = nullptr;
		}
		break;
	default:
		break;
	}
}

void UNMDefJamCrowd::OnPinCount(ANMWrestler* Pinned, int32 InCount)
{
	if (InCount < 1 || InCount > 3)
	{
		return;
	}
	if (bPinHudSounds)
	{
		PlayVoice(111 + InCount, 1.f, false, true);   // No Mercy's HUD count voice (func_800E01A4): the HUD's, not the crowd's
	}
	if (Data && Data->Counts.IsValidIndex(InCount - 1) && Count(VCount) < 8)
	{
		for (int32 I = 0; I < 2; ++I)
		{
			Play(Data->Counts[InCount - 1], VCount, Vol(Data->CountVolume), 1.f + (I == 0 ? 1.f : -1.f) * Rand(300.f, 500.f) / 4096.f, I == 0 ? 60.f : 300.f, false);
		}
		UE_LOG(LogNMDefJamAudio, Log, TEXT("NMDJCROWD count %d"), InCount);
	}
}

void UNMDefJamCrowd::OnPinBroken(ANMWrestler* Pinned, int32 InCount, int32 Ticks)
{
	if (bPinHudSounds && InCount == 2 && Ticks >= 20)
	{
		PlayVoice(115, 1.f, false, true);   // No Mercy's near-fall sting (func_800E14C8): the HUD's
	}
	if (Data && InCount < 3)
	{
		Cheer(Level(), true);
	}
}

void UNMDefJamCrowd::FadeAllOut(int32 Ticks)
{
	Super::FadeAllOut(Ticks);
	for (FDJVoice& V : DJVoices)
	{
		if (UAudioComponent* C = V.Comp.Get())
		{
			C->FadeOut(float(Ticks) / 60.f, 0.f, EAudioFaderCurve::Linear);
		}
	}
}

void UNMDefJamCrowd::StopAll()
{
	Super::StopAll();
	for (FDJVoice& V : DJVoices)
	{
		if (UAudioComponent* C = V.Comp.Get())
		{
			C->FadeOut(V.Kind == VLoop || V.Kind == VBlazin ? 0.5f : 2.f / 60.f, 0.f, EAudioFaderCurve::Linear);
		}
	}
	DJVoices.Reset();
	LoopBaseComp = LoopHighComp = BlazinComp = HeckleComp = nullptr;
	bAmbience = false;
	bStarted = false;
	UE_LOG(LogNMDefJamAudio, Log, TEXT("NMDJCROWD stop all"));
}

float UNMDefJamCommentary::Speech() const
{
	return Data ? float(Data->SpeechVolume) / 127.f : 1.f;
}

void UNMDefJamCommentary::Setup(UWorld* World, const TArray<ANMWrestler*>& InWrestlers)
{
	Super::Setup(World, InWrestlers);
	Data = Audio.IsNull() ? UNMDefJamAudioData::LoadDefault() : Audio.LoadSynchronous();
	Volume = Speech();
	if (Data)
	{
		Queue(0x11, 1 << FMath::Clamp(Data->VenueTag, 0, 30));
	}
	UE_LOG(LogTemp, Log, TEXT("NMDJCOMM setup: %s, %d events"), Data ? *Data->GetName() : TEXT("no data: silent"), Data ? Data->Events.Num() : 0);
}

int32 UNMDefJamCommentary::GenderMix() const
{
	int32 Men = 0, Women = 0;
	for (ANMWrestler* W : Wrestlers)
	{
		if (IsFighter(W))
		{
			(W->IsWomanByStyle() ? Women : Men) += 1;
		}
	}
	return Women == 0 ? 2 : (Men == 0 ? 4 : 1);
}

void UNMDefJamCommentary::Queue(int32 Id, int32 P1, int32 P2)
{
	const FNMDJSpeechEvent* E = Data ? Data->FindEvent(0, Id) : nullptr;
	if (!E || IsPaused())
	{
		return;
	}
	// FUN_001c2b08: with more than two fighters only 0xF and 0x11 speak
	int32 Fighters = 0;
	for (ANMWrestler* W : Wrestlers)
	{
		Fighters += IsFighter(W) ? 1 : 0;
	}
	if (Fighters > 2 && Id != 0xF && Id != 0x11)
	{
		return;
	}
	if (Slots.Num() >= 16)
	{
		Slots.RemoveAt(0);
	}
	FQueued& Q = Slots.AddDefaulted_GetRef();
	Q.Event = E;
	Q.Params[1] = P1 >= 0 ? P1 : GenderMix();
	Q.Params[2] = P2;
	Q.Frame = Frame();
	Q.Serial = NextSerial++;
	UE_LOG(LogTemp, Log, TEXT("NMDJCOMM event 0x%02X %s queued (params %d, %d)"), Id, *E->Name, Q.Params[1], Q.Params[2]);
}

void UNMDefJamCommentary::Step(int32 MatchFrame)
{
	Super::Step(MatchFrame);
	if (!Data || IsPaused())
	{
		return;
	}
	const UNMMatchFX* FX = Cast<UNMMatchFX>(GetOuter());
	for (int32 I = 0; I < Wrestlers.Num(); ++I)
	{
		ANMWrestler* W = Wrestlers[I];
		if (!IsFighter(W))
		{
			continue;
		}
		const TWeakObjectPtr<ANMWrestler> Key(W);
		float& Was = LastHealth.FindOrAdd(Key, W->GetCondition());
		if (W->GetCondition() < Was)
		{
			QuietSince = MatchFrame;
		}
		Was = W->GetCondition();
		if (!FX || !FX->IsHumanSlot(I))
		{
			continue;
		}
		const float M = W->GetSpirit() * 10.f;
		int32& S = MomentumState.FindOrAdd(Key, 0);
		bool& bAlt = MomentumAlternate.FindOrAdd(Key, false);
		if (S == 0 && M >= 400.f)
		{
			S = 1;
			Queue(6);
		}
		else if (S == 1 && M >= 750.f)
		{
			S = 2;
			Queue(bAlt ? 2 : 6);
			bAlt = !bAlt;
		}
		else if (S == 2 && M >= 990.f)
		{
			S = 3;
			Queue(5);
		}
		else if ((S == 1 && M < 200.f) || (S == 2 && M < 575.f) || (S == 3 && M < 870.f))
		{
			--S;
		}
	}
	if (BlazinSince < 0 && MatchFrame - QuietSince >= Data->FlexBoredomMs * 30 / 1000)
	{
		Queue(3);
		QuietSince = MatchFrame;
	}
	if (BlazinSince >= 0 && !bBlazinSaid && !bBlazinLongSaid && MatchFrame - BlazinSince > 375)
	{
		Queue(7);
		bBlazinLongSaid = true;
	}
	// When the play list has run out, the highest priority wins (the newest on a tie); an event blocked by its no-back-to-back rule waits.
	Slots.RemoveAll([MatchFrame](const FQueued& Q) { return MatchFrame - Q.Frame > FMath::CeilToInt(Q.Event->QueueExpiry * 30.f); });
	if (PlayList.Num() == 0 && Slots.Num() > 0)
	{
		int32 Best = INDEX_NONE;
		for (int32 I = 0; I < Slots.Num(); ++I)
		{
			const FQueued& Q = Slots[I];
			if (Q.Event->bNoBackToBack && Q.Event->Id == LastEvent)
			{
				continue;
			}
			if (Best == INDEX_NONE || Q.Event->Priority > Slots[Best].Event->Priority
				|| (Q.Event->Priority == Slots[Best].Event->Priority && Q.Serial > Slots[Best].Serial))
			{
				Best = I;
			}
		}
		if (Best != INDEX_NONE)
		{
			const FQueued Q = Slots[Best];
			Slots.RemoveAll([&Q](const FQueued& O) { return O.Serial <= Q.Serial; });
			TArray<USoundBase*> Lines;
			if (Picker.Pick(*Data, *Q.Event, Q.Params, Lines))
			{
				for (USoundBase* L : Lines)
				{
					PlayList.Add(L);
				}
				PlayPriority = Q.Event->Priority;
				LastEvent = Q.Event->Id;
				bBlazinSaid = bBlazinSaid || Q.Event->Id == 8;
				UE_LOG(LogTemp, Log, TEXT("NMDJCOMM event 0x%02X %s: %d line(s)"), Q.Event->Id, *Q.Event->Name, Lines.Num());
			}
			else
			{
				UE_LOG(LogTemp, Log, TEXT("NMDJCOMM event 0x%02X %s: no line fits (params %d, %d)"), Q.Event->Id, *Q.Event->Name, Q.Params[1], Q.Params[2]);
			}
		}
	}
	// the play list in order: a new event never cuts the line playing
	if (PlayList.Num() > 0 && !IsSpeaking())
	{
		USoundBase* Line = PlayList[0];
		PlayList.RemoveAt(0);
		Say(Line, PlayPriority, 0, 0, TEXT("Flex"));
	}
}

void UNMDefJamCommentary::OnMatchEvent(const FNMMatchEvent& E)
{
	switch (E.Type)
	{
	case ENMMatchEvent::MatchStart:
		Queue(1, 0, 0);
		QuietSince = Frame();
		break;
	case ENMMatchEvent::PinStart:
		if (E.Value == 1)
		{
			Queue(0xC, -1, 0);
		}
		else
		{
			Queue(0xB);
		}
		break;
	case ENMMatchEvent::KickOut:
		if (E.Value < 3)
		{
			Queue(0xE, -1, 1);
		}
		break;
	case ENMMatchEvent::SubmissionHold:
		Queue(0xD);
		break;
	case ENMMatchEvent::SpecialMove:
		if (E.Value == 1)
		{
			BlazinSince = Frame();
			bBlazinSaid = bBlazinLongSaid = false;
			Queue(8);
		}
		else if (BlazinSince >= 0)
		{
			if (!bBlazinSaid)
			{
				Queue(9);
			}
			BlazinSince = -1;
		}
		break;
	default:
		break;   // MatchEnd's event 0xF reads file O, which is silent on the PS2: nothing
	}
}
