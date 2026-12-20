#include "Audio/NMMusic.h"

#include "Algo/Find.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Arena/NMArena.h"
#include "Core/NMGameInstance.h"

#include "Audio/NMAudioTablesData.h"
#include "Core/NMData.h"
#include "Core/NMAssetIndex.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMMusic, Log, All);

namespace
{
	constexpr int32 DriverUpdatesPerUpdate = 2;   // the audio thread's 60 Hz (func_8002B5B8) against the game's 30 Hz
	constexpr int32 OutputRate = 28805;
	constexpr int32 VolumeRampFrames = 552;
	constexpr int32 FirstMatchMusic = 1, LastMatchMusic = 6;

	// VPW2's 0x14 and 0x15 are AKI sequences; 0x16..0x1D are streamed themes.
	constexpr int32 VPW2ThemeKobashi = 80, VPW2SongA = 81, VPW2SongB = 89, FirstVPW2Stream = 90, LastVPW2Stream = 96;

	const TArray<int32>& MatchTracks(const UNMMatchMusicData* D)
	{
		static const TArray<int32> None;
		return D ? D->Tracks : None;
	}

	constexpr int32 FirstRevengeTrack = 200, LastRevengeTrack = 220;
	bool IsRevengeTrack(int32 Id) { return Id >= FirstRevengeTrack && Id <= LastRevengeTrack; }

	constexpr int32 FirstRevengeArenaTrack = 208, LastRevengeArenaTrack = 213;

	constexpr int32 FirstWM2000Theme = 230, LastWM2000Theme = 274, FirstWM2000Sequence = 280, LastWM2000Sequence = 295;
	bool IsWM2000Theme(int32 Id) { return Id >= FirstWM2000Theme && Id <= LastWM2000Theme; }
	bool IsWM2000Sequence(int32 Id) { return Id >= FirstWM2000Sequence && Id <= LastWM2000Sequence; }

	bool IsArenaMatchTrack(int32 Id)
	{
		return Id > 0 && (MatchTracks(UNMMatchMusicData::VPW2()).Contains(Id) || MatchTracks(UNMMatchMusicData::DefJam()).Contains(Id)
			|| MatchTracks(UNMMatchMusicData::WM2000()).Contains(Id)
			|| (Id >= FirstRevengeArenaTrack && Id <= LastRevengeArenaTrack));
	}

	int32 TableEntry(int32 Id)
	{
		if (UNMMusicSubsystem::IsVPW2Theme(Id) || Id == UNMMusicSubsystem::VPW2VictoryMusic || IsWM2000Theme(Id))
		{
			return 0;
		}
		if (IsArenaMatchTrack(Id) || IsRevengeTrack(Id) || IsWM2000Sequence(Id))
		{
			return 0x100;
		}
		const UNMMusicTableData* Table = UNMMusicTableData::Get();
		const FNMMusicEntry* E = Table && Table->Music.IsValidIndex(Id) && Table->Music[Id].Id == Id ? &Table->Music[Id] : nullptr;
		if (!E)
		{
			return -1;
		}
		switch (E->Kind)
		{
		case ENMMusicKind::EntranceTheme: return E->Number;
		case ENMMusicKind::Sequence: return E->Number;
		case ENMMusicKind::LayeredStems: return 0x4000 | (E->Number << 8) | E->Part;
		default: return -1;
		}
	}
}

void UNMMusicTrack::Serialize(FArchive& Ar)
{
	Super::Serialize(Ar);
	Pcm.BulkSerialize(Ar);
}

bool UNMMusicTrack::ImportWav(const FString& Path)
{
	TArray<uint8> B;
	if (!FFileHelper::LoadFileToArray(B, *Path) || B.Num() < 12 || FMemory::Memcmp(B.GetData(), "RIFF", 4) != 0 || FMemory::Memcmp(B.GetData() + 8, "WAVE", 4) != 0)
	{
		UE_LOG(LogNMMusic, Error, TEXT("NMMUSIC %s: not a WAV"), *Path);
		return false;
	}
	const auto U32 = [&B](int32 O) { uint32 V; FMemory::Memcpy(&V, B.GetData() + O, 4); return V; };
	const auto U16 = [&B](int32 O) { uint16 V; FMemory::Memcpy(&V, B.GetData() + O, 2); return V; };
	int32 Channels = 0, Rate = 0, Bits = 0, DataAt = -1, DataSize = 0, Loop = -1;
	for (int32 O = 12; O + 8 <= B.Num();)
	{
		const int32 Size = int32(U32(O + 4));
		if (FMemory::Memcmp(B.GetData() + O, "fmt ", 4) == 0)
		{
			Channels = U16(O + 10);
			Rate = int32(U32(O + 12));
			Bits = U16(O + 22);
		}
		else if (FMemory::Memcmp(B.GetData() + O, "data", 4) == 0)
		{
			DataAt = O + 8;
			DataSize = Size;
		}
		else if (FMemory::Memcmp(B.GetData() + O, "smpl", 4) == 0 && U32(O + 8 + 28) > 0)
		{
			Loop = int32(U32(O + 8 + 36 + 8));
		}
		O += 8 + Size + (Size & 1);
	}
	if (Channels != 2 || Bits != 16 || DataAt < 0 || Loop < 0 || DataAt + DataSize > B.Num())
	{
		UE_LOG(LogNMMusic, Error, TEXT("NMMUSIC %s: wants 16-bit stereo with a smpl loop (channels %d, bits %d, loop %d)"), *Path, Channels, Bits, Loop);
		return false;
	}
	SampleRate = Rate;
	NumFrames = DataSize / 4;
	LoopStartFrame = Loop;
	Pcm.SetNumUninitialized(NumFrames * 2);
	FMemory::Memcpy(Pcm.GetData(), B.GetData() + DataAt, NumFrames * 4);
	MarkPackageDirty();
	UE_LOG(LogNMMusic, Log, TEXT("NMMUSIC import %s: %d frames at %d Hz, loop from %d"), *GetName(), NumFrames, SampleRate, LoopStartFrame);
	return true;
}

void UNMMusicStream::Init(const UNMMusicTrack* InTrack)
{
	Track = InTrack;
	NumChannels = 2;
	SetSampleRate(InTrack->SampleRate);
	Duration = INDEFINITELY_LOOPING_DURATION;
	bLooping = false;   // the wrap is ours
	SoundGroup = SOUNDGROUP_Music;
	VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
	Cursor = 0;
}

void UNMMusicStream::SetPlayVolume(int32 PlayVolume)
{
	const float G = float(FMath::Max(PlayVolume, 0)) / 128.f;
	VolumeGain.store(G * G, std::memory_order_relaxed);
}

void UNMMusicStream::Fill(int16* Out, int32 NumSamples)
{
	const int64 End = int64(Track->NumFrames) * 2;
	const int64 LoopStart = int64(Track->LoopStartFrame) * 2;
	const int16* Src = Track->Pcm.GetData();
	int32 Done = 0;
	while (Done < NumSamples)
	{
		const int32 Run = int32(FMath::Min<int64>(NumSamples - Done, End - Cursor));
		FMemory::Memcpy(Out + Done, Src + Cursor, Run * sizeof(int16));
		Done += Run;
		Cursor += Run;
		if (Cursor >= End)
		{
			Cursor = LoopStart;
		}
	}
	const float Wanted = VolumeGain.load(std::memory_order_relaxed);
	if (Wanted != RampTarget)
	{
		RampTarget = Wanted;
		RampLeft = VolumeRampFrames;
	}
	int32 Left = FadeLeft.load(std::memory_order_relaxed);
	if (Left >= 0 || RampLeft > 0 || Gain != 1.f)   // at unity with no fade the samples go out untouched
	{
		const float Total = float(FMath::Max(1, FadeFrames.load(std::memory_order_relaxed)));
		for (int32 I = 0; I + 1 < NumSamples; I += 2)
		{
			if (RampLeft > 0)
			{
				Gain += (RampTarget - Gain) / float(RampLeft);
				--RampLeft;
			}
			float G = Gain;
			if (Left >= 0)
			{
				const float F = float(Left) / Total;
				G *= F * F;
				Left = FMath::Max(0, Left - 1);
			}
			// the option's Max. (144) is above the level of the WAV: the mixer's saturation
			Out[I] = int16(FMath::Clamp(float(Out[I]) * G, -32768.f, 32767.f));
			Out[I + 1] = int16(FMath::Clamp(float(Out[I + 1]) * G, -32768.f, 32767.f));
		}
		if (Left >= 0)
		{
			// a BeginFade from the game thread meanwhile wins
			int32 Expected = FadeLeft.load(std::memory_order_relaxed);
			FadeLeft.compare_exchange_strong(Expected, Left);
		}
	}
}

int32 UNMMusicStream::OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples)
{
	if (!Track || Track->NumFrames <= Track->LoopStartFrame || NumSamples <= 0)
	{
		return 0;
	}
	OutAudio.SetNumUninitialized(NumSamples * sizeof(int16), EAllowShrinking::No);
	Fill(reinterpret_cast<int16*>(OutAudio.GetData()), NumSamples);
	return NumSamples;
}

UNMMusicSubsystem* UNMMusicSubsystem::Get(const UObject* WorldContext)
{
	const UGameInstance* GI = UGameplayStatics::GetGameInstance(WorldContext);
	return GI ? GI->GetSubsystem<UNMMusicSubsystem>() : nullptr;
}

void UNMMusicSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	int32 Seed = 0;
	SeedRand(FParse::Value(FCommandLine::Get(), TEXT("NMMusicSeed="), Seed) ? uint32(Seed) : uint32(FPlatformTime::Cycles64() ^ 0x0A6B99CDull));
}

void UNMMusicSubsystem::Deinitialize()
{
	Stop();
	Super::Deinitialize();
}

int32 UNMMusicSubsystem::TrackNumber(const TSoftObjectPtr<UNMMusicTrack>& Track)
{
	FString Name = Track.GetAssetName();
	return Name.RemoveFromStart(TEXT("MUS_")) && Name.IsNumeric() ? FCString::Atoi(*Name) : 0;
}

bool UNMMusicSubsystem::IsVPW2Theme(int32 Id)
{
	return Id == VPW2ThemeKobashi || Id == VPW2SongA || Id == VPW2SongB || (Id >= FirstVPW2Stream && Id <= LastVPW2Stream);
}

int32 UNMMusicSubsystem::MusicIdOf(const FNMWrestlerRow& Row, int32 Costume)
{
	const int32 C = Costume & 3;
	return Row.Costumes.IsValidIndex(C) ? Row.Costumes[C].MusicId : 0;
}

int32 UNMMusicSubsystem::VictoryMusicId(int32 Decision, const int32* Theme, int32 Num)
{
	int32 Slot = -1;
	for (int32 I = 0; I < 4; ++I)
	{
		if (Decision & (1 << I))
		{
			Slot = I;
		}
	}
	const int32 Id = Slot >= 0 && Slot < FMath::Min(Num, 4) ? Theme[Slot] : 0;
	return Id >= 23 && Id <= 79 ? Id : 22;
}

int32 UNMMusicSubsystem::VPW2VictoryMusicId(int32 WinnerTheme)
{
	const bool bStreamed = WinnerTheme == VPW2ThemeKobashi || (WinnerTheme >= FirstVPW2Stream && WinnerTheme <= LastVPW2Stream) || (WinnerTheme >= 23 && WinnerTheme <= 79);
	return bStreamed ? WinnerTheme : VPW2VictoryMusic;
}

UNMMusicTrack* UNMMusicSubsystem::LoadTrack(int32 Id)
{
	if (const TObjectPtr<UNMMusicTrack>* Found = Tracks.Find(Id))
	{
		return *Found;
	}
	const FString Name = FString::Printf(TEXT("MUS_%03d"), Id);
	UNMMusicTrack* T = NMAssetIndex::Load<UNMMusicTrack>(NMAssetIndex::EKind::Music, Name);
	if (T)
	{
		Tracks.Add(Id, T);
	}
	return T;
}

void UNMMusicSubsystem::Preload(const FNMWrestlerRow& Row, int32 Costume)
{
	const int32 Id = MusicIdOf(Row, Costume);
	if (Id >= 23 && !LoadTrack(Id))
	{
		UE_LOG(LogNMMusic, Log, TEXT("NMMUSIC wrestler 0x%X: music %d has no asset (rendered only for the ported wrestlers)"), Row.WrestlerId, Id);
	}
}

uint32 UNMMusicSubsystem::NextRand()
{
	// func_80036110
	RandState = ((RandState * 4 + 2) * (RandState * 4 + 3)) >> 2;
	return RandState;
}

void UNMMusicSubsystem::SeedRand(uint32 Seed)
{
	// NM's rand has run for an unknowable while by the time a match is set up, so the seed is mixed with its start value.
	RandState = Seed ^ 0x0A6B99CDu;
	for (int32 I = 0; I < 256; ++I)
	{
		NextRand();
	}
}

int32 UNMMusicSubsystem::PickMatchMusic()
{
	const UNMGameInstance* GI = Cast<UNMGameInstance>(GetGameInstance());
	const bool bOn = !GI || GI->Debug.bMatchMusic;
	int32 Id = 0;
	if (bOn)
	{
		Id = int32(NextRand() % 6) + 1;
	}
	int32 Forced = -1;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMMatchMusic="), Forced))
	{
		Id = Forced;
	}
	UE_LOG(LogNMMusic, Log, TEXT("NMMUSIC match music pick: id %d (option %s)"), Id, bOn ? TEXT("on") : TEXT("off"));
	return Id;
}

int32 UNMMusicSubsystem::ArenaMatchTrack(ENMMatchMusic Set, int32 Pick, const TSoftObjectPtr<UNMMusicTrack>& OwnTrack)
{
	if (Set == ENMMatchMusic::Revenge)
	{
		const int32 Own = Pick > 0 ? TrackNumber(OwnTrack) : Pick;
		UE_LOG(LogNMMusic, Log, TEXT("NMMUSIC arena match music Revenge: NM's pick %d -> the arena's own %d"), Pick, Own);
		return Own > 0 && LoadTrack(Own) ? Own : Pick;
	}
	TArray<int32> SetTracks;
	if (Set == ENMMatchMusic::VPW2) { SetTracks.Append(MatchTracks(UNMMatchMusicData::VPW2())); }
	if (Set == ENMMatchMusic::DefJam) { SetTracks.Append(MatchTracks(UNMMatchMusicData::DefJam())); }
	if (Set == ENMMatchMusic::WM2000) { SetTracks.Append(MatchTracks(UNMMatchMusicData::WM2000())); }
	SetTracks.RemoveAll([this](int32 Id) { return Id <= 0 || !LoadTrack(Id); });
	// six tracks (VPW2): NM's pick is the game's own roll. More (Def Jam's 18): the game rolls over all of them, so roll again here
	const int32 Index = SetTracks.Num() == 6 ? Pick - 1 : int32(NextRand() % uint32(FMath::Max(1, SetTracks.Num())));
	const int32 Id = Pick > 0 && SetTracks.Num() ? SetTracks[Index % SetTracks.Num()] : Pick;
	UE_CLOG(Set != ENMMatchMusic::NoMercy, LogNMMusic, Log, TEXT("NMMUSIC arena match music %s: NM's pick %d -> id %d (%d tracks)"),
		*UEnum::GetValueAsString(Set), Pick, Id, SetTracks.Num());
	return Id;
}

int32 UNMMusicSubsystem::OptionVolume() const
{
	static const int32 Levels[3] = { 96, 128, 144 };
	const UNMGameInstance* GI = Cast<UNMGameInstance>(GetGameInstance());
	return Levels[GI ? FMath::Clamp(GI->Debug.BgmVolume, 0, 2) : 1];
}

void UNMMusicSubsystem::SetVolume(int32 Volume)
{
	if (Volume < 1)
	{
		PlayVolume = 0x100;
		Volume = 0;
	}
	else
	{
		Volume = FMath::Min(Volume, 0x100);
	}
	if (Volume != PlayVolume)
	{
		PlayVolume = Volume;
		UE_LOG(LogNMMusic, Verbose, TEXT("NMMUSIC volume %d"), Volume);
		if (bPlaying && Stream)
		{
			Stream->SetPlayVolume(Volume);
		}
	}
	if (LoggedVolume != Volume)
	{
		LoggedVolume = Volume;
		UE_CLOG(bPlaying, LogNMMusic, Log, TEXT("NMMUSIC volume of id %d: %d at music update %d"), PlayingId, Volume, Updates);
	}
}

void UNMMusicSubsystem::ApplyOptionVolume()
{
	if (bPlaying && PlayingId >= FirstMatchMusic && PlayingId <= LastMatchMusic)
	{
		SetVolume(OptionVolume());
	}
}

void UNMMusicSubsystem::NoteMenuStemsPlaying()
{
	bStemsPlaying = true;
	Current = 16; CurrentCue = 0;
}

void UNMMusicSubsystem::TickFade()
{
	if (bPlaying && FadeLeft >= 0)
	{
		FadeLeft -= DriverUpdatesPerUpdate;
		if (FadeLeft < 0)
		{
			UE_LOG(LogNMMusic, Log, TEXT("NMMUSIC stopped id %d (fade done) at music update %d"), PlayingId, Updates);
			Stop();
		}
	}
}

void UNMMusicSubsystem::TickDriver()
{
	++Updates;
	TickFade();
	if (Wait >= 0)
	{
		--Wait;
	}
}

void UNMMusicSubsystem::Step(int32 Id, int32 Fade, int32 Flag, int32 Cue)
{
	TickDriver();
	if (Id < 0 || (Id >= 0x50 && !IsVPW2Theme(Id) && Id != VPW2VictoryMusic && !IsArenaMatchTrack(Id) && !IsRevengeTrack(Id) && !IsWM2000Theme(Id)
		&& !IsWM2000Sequence(Id)))
	{
		return;
	}
	if (Flag == 0)
	{
		Id = 0;
	}
	if (Id == 0)
	{
		Cue = 0;   // silence is silence, whoever asks
	}
	Fade = FMath::Max(Fade, 2);
	if (Id == Current && Cue == CurrentCue)
	{
		return;
	}
	if (Id == Current)
	{
		UE_LOG(LogNMMusic, Log, TEXT("NMMUSIC id %d asked again as cue %d (playing as cue %d): from the top at music update %d"), Id, Cue, CurrentCue, Updates);
	}
	const int32 Entry = TableEntry(Id);
	if (bStemsPlaying)
	{
		bStemsPlaying = false;
		Current = -1;
		CurrentCue = 0;
		Wait = 0xF;
		UE_LOG(LogNMMusic, Log, TEXT("NMMUSIC the menu's stems stopped: D_80048508 = 15 at music update %d"), Updates);
	}
	if (!bPlaying)
	{
		if (Entry < 0)
		{
			Current = Id;
			CurrentCue = Cue;
			UE_CLOG(Id >= 22, LogNMMusic, Log, TEXT("NMMUSIC id %d: nothing to play at music update %d"), Id, Updates);
			return;
		}
		if (Wait < 0)
		{
			Current = Id;
			CurrentCue = Cue;
			Start(Id);
			return;
		}
		Current = 0;
		CurrentCue = 0;
		return;
	}
	Current = -1;
	CurrentCue = 0;
	Wait = 0xF;
	StartFade(Fade);
}

bool UNMMusicSubsystem::StepMenuRequest(int32 Fade)
{
	TickDriver();
	if (bPlaying)
	{
		Current = -1; CurrentCue = 0;
		Wait = 0xF;
		StartFade(FMath::Max(Fade, 2));
		return false;
	}
	return Wait < 0;
}

void UNMMusicSubsystem::Start(int32 Id)
{
	UNMMusicTrack* T = LoadTrack(Id);
	if (!T || T->NumFrames <= T->LoopStartFrame || T->Pcm.Num() < T->NumFrames * 2)
	{
		UE_LOG(LogNMMusic, Warning, TEXT("NMMUSIC id %d: no asset MUS_%03d in any game's Music folder, silence (Scripts/prjaki_import.py PRJAKI_ONLY=music)"), Id, Id);
		return;
	}
	Stream = NewObject<UNMMusicStream>(this);
	Stream->Init(T);
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	// Play volume 0x80, not the option level: the WAV holds the N64's level.
	Comp = World ? UGameplayStatics::CreateSound2D(World, Stream, 1.f, 1.f, 0.f, nullptr, /*bPersistAcrossLevelTransition=*/true, /*bAutoDestroy=*/false) : nullptr;
	if (Comp)
	{
		Comp->bIsUISound = true;   // NM's music has no engine pause
		Comp->Play();
	}
	bPlaying = true;
	PlayingId = Id;
	FadeLeft = -1;
	if (TableEntry(Id) >= 0x100)
	{
		PlayVolume = 0x80;
		LoggedVolume = 0x80;
		SetVolume((Id >= FirstMatchMusic && Id <= LastMatchMusic) || IsArenaMatchTrack(Id) ? OptionVolume() : 0x80);
	}
	UE_LOG(LogNMMusic, Log, TEXT("NMMUSIC start id %d (table 0x%X, %s): %.2f s + loop %.2f s, at music update %d, audio %s"), Id, TableEntry(Id), *T->GetName(),
		float(T->LoopStartFrame) / T->SampleRate, float(T->NumFrames - T->LoopStartFrame) / T->SampleRate, Updates, Comp ? TEXT("on") : TEXT("OFF (-nosound)"));
}

void UNMMusicSubsystem::StartFade(int32 Fade)
{
	// only the first fade of a channel counts
	if (bPlaying && FadeLeft < 0)
	{
		FadeLeft = Fade;
		if (Stream)
		{
			Stream->BeginFade(Fade * OutputRate / 60);
		}
		UE_LOG(LogNMMusic, Log, TEXT("NMMUSIC fade id %d over %d driver updates (%.2f s) at music update %d"), PlayingId, Fade, Fade / 60.f, Updates);
	}
}

void UNMMusicSubsystem::Stop()
{
	if (Comp)
	{
		Comp->Stop();
	}
	Comp = nullptr;
	Stream = nullptr;
	bPlaying = false;
	FadeLeft = -1;
	PlayingId = -1;
}

void UNMMusicSubsystem::SelfTest(int32 Id)
{
	UNMMusicTrack* T = LoadTrack(Id);
	if (!T)
	{
		UE_LOG(LogNMMusic, Error, TEXT("NMMUSIC selftest id %d: no asset"), Id);
		return;
	}
	UNMMusicStream* S = NewObject<UNMMusicStream>(this);
	S->Init(T);
	const int32 Loop = T->NumFrames - T->LoopStartFrame;
	const int64 Total = int64(T->NumFrames + 2 * Loop + 1000) * 2;
	TArray<int16> Buf;
	Buf.SetNumUninitialized(1 << 14);
	int64 Pos = 0, Bad = 0, Peak = 0;
	int64 Wraps = 0;
	while (Pos < Total)
	{
		const int32 N = int32(FMath::Min<int64>(Total - Pos, 1021 * 2));   // an odd block size, so the wraps land mid-block
		S->Fill(Buf.GetData(), N);
		for (int32 I = 0; I < N; ++I)
		{
			const int64 At = Pos + I;
			const int64 Frames = int64(T->NumFrames) * 2;
			const int64 Want = At < Frames ? At : int64(T->LoopStartFrame) * 2 + (At - Frames) % (int64(Loop) * 2);
			Bad += Buf[I] != T->Pcm[Want] ? 1 : 0;
			Peak = FMath::Max<int64>(Peak, FMath::Abs(int32(Buf[I])));
		}
		Pos += N;
	}
	Wraps = (Total / 2 - T->LoopStartFrame) / Loop;
	S->BeginFade(32 * OutputRate / 60);
	Buf.SetNumZeroed(32 * OutputRate / 60 * 2);
	S->Fill(Buf.GetData(), Buf.Num());
	int32 AfterPeak = 0;
	Buf.SetNumUninitialized(4096);
	S->Fill(Buf.GetData(), 4096);
	for (int16 V : Buf)
	{
		AfterPeak = FMath::Max(AfterPeak, FMath::Abs(int32(V)));
	}
	UNMMusicStream* V = NewObject<UNMMusicStream>(this);
	V->Init(T);
	const int32 Quiet = 8 * OutputRate * 2;
	TArray<int16> Mute;
	Mute.SetNumUninitialized(Quiet);
	V->SetPlayVolume(0);
	V->Fill(Mute.GetData(), Quiet);
	int32 MutePeak = 0;
	for (int32 I = VolumeRampFrames * 2; I < Quiet; ++I)
	{
		MutePeak = FMath::Max(MutePeak, FMath::Abs(int32(Mute[I])));
	}
	V->SetPlayVolume(0x80);
	V->Fill(Mute.GetData(), VolumeRampFrames * 2);
	V->Fill(Mute.GetData(), 2048);
	int64 VolBad = 0;
	for (int32 I = 0; I < 2048; ++I)
	{
		VolBad += Mute[I] != T->Pcm[Quiet + VolumeRampFrames * 2 + I] ? 1 : 0;
	}
	UE_LOG(LogNMMusic, Log, TEXT("NMMUSIC selftest id %d: %d frames at %d Hz, intro %.2f s, loop %.2f s, %lld samples, %lld loop wraps, %lld wrong, peak %lld, after a 32-update fade peak %d; volume 0 peak %d, back at 0x80 %lld wrong: %s"),
		Id, T->NumFrames, T->SampleRate, float(T->LoopStartFrame) / T->SampleRate, float(Loop) / T->SampleRate, Total, Wraps, Bad, Peak, AfterPeak, MutePeak, VolBad,
		Bad == 0 && AfterPeak == 0 && Wraps >= 2 && MutePeak == 0 && VolBad == 0 ? TEXT("OK") : TEXT("FAILED"));
}

void UNMMusicSubsystem::PickTest()
{
	const uint32 Saved = RandState;
	FString First;
	for (int32 Seed = 0; Seed < 24; ++Seed)
	{
		SeedRand(uint32(Seed));
		First += FString::Printf(TEXT(" %d"), PickMatchMusic());
	}
	int32 Count[7] = { 0, 0, 0, 0, 0, 0, 0 };
	RandState = Saved;
	for (int32 I = 0; I < 6000; ++I)
	{
		++Count[int32(NextRand() % 6) + 1];
	}
	RandState = Saved;
	UE_LOG(LogNMMusic, Log, TEXT("NMMUSIC picks: first pick of seeds 0..23:%s; 6000 picks: 1:%d 2:%d 3:%d 4:%d 5:%d 6:%d"), *First, Count[1], Count[2], Count[3], Count[4], Count[5], Count[6]);
}
