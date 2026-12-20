#include "Core/NMGameInstance.h"
#include "Story/NMStoryData.h"

#include "AssetCompilingManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "PipelineStateCache.h"
#include "ShaderPipelineCache.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "UnrealClient.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UI/NMPauseMenu.h"
#include "Match/NMMatchRules.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Core/NMPaths.h"
#include "Match/NMMatchPlayerController.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMGameInstance, Log, All);

void UNMGameInstance::PreloadMatch()
{
	if (MenuAssets.IsValid())
	{
		return;
	}
	auto EachGame = [](const TCHAR* Sub, TArray<FString>& Out)
	{
		for (const TCHAR* Game : NMPaths::Games)
		{
			Out.Add(FString(Game) + Sub);
		}
	};
	TArray<FString> MenuFolders = { NMPaths::NoMercyFrontEnd, NMPaths::VPW2FrontEnd, NMPaths::MenuRoom, NMPaths::ArenaSelectBuildings };
	EachGame(TEXT("/FrontEnd/Data"), MenuFolders);
	EachGame(TEXT("/HUD"), MenuFolders);
	EachGame(TEXT("/Audio"), MenuFolders);
	EachGame(TEXT("/Music"), MenuFolders);
	MenuFolders.Append({ FString(NMPaths::Core) + TEXT("/Audio"), NMPaths::VPW2Voice,
		NMPaths::StoryFolder });
	// Everything else, Animation as a whole, so nothing loads mid-match. Not Maps: the level load takes the map itself.
	TArray<FString> MatchFolders = { NMPaths::Characters, FString(NMPaths::Core) + TEXT("/Data"), FString(NMPaths::Core) + TEXT("/Animation"),
		NMPaths::AITreeFolder, FString(NMPaths::Core) + TEXT("/Blueprints"), FString(NMPaths::Core) + TEXT("/Surfaces"), NMPaths::Materials };
	EachGame(TEXT("/Animation"), MatchFolders);
	EachGame(TEXT("/Moves"), MatchFolders);
	EachGame(TEXT("/Data"), MatchFolders);
	EachGame(TEXT("/Arenas"), MatchFolders);
	EachGame(TEXT("/Entrances"), MatchFolders);
	EachGame(TEXT("/HandParts"), MatchFolders);
	EachGame(TEXT("/Blueprints"), MatchFolders);
	EachGame(TEXT("/Props"), MatchFolders);
	EachGame(TEXT("/FX"), MatchFolders);
	MatchFolders.Append({ NMPaths::RingFolder,
		FString(NMPaths::NoMercy) + TEXT("/Backstage"),
		NMPaths::StoryScenes });
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	const FString CharacterRoot = FString(NMPaths::Characters) + TEXT("/");
	auto IsCharacterUI = [&CharacterRoot](const FAssetData& A)
	{
		const FString Path = A.PackagePath.ToString();
		return Path.StartsWith(CharacterRoot) && Path.EndsWith(TEXT("/UI"));
	};
	auto Collect = [&Registry, &IsCharacterUI](const TArray<FString>& Folders, int32 Want, TArray<FSoftObjectPath>& Paths)
	{
		for (const FString& Folder : Folders)
		{
#if WITH_EDITOR
			Registry.ScanPathsSynchronous({ Folder });
#endif
			TArray<FAssetData> Assets;
			Registry.GetAssetsByPath(FName(*Folder), Assets, /*bRecursive=*/true);
			for (const FAssetData& A : Assets)
			{
				if (A.AssetClassPath != UWorld::StaticClass()->GetClassPathName() && !A.IsRedirector() && (Want < 0 || IsCharacterUI(A) == (Want == 1)))
				{
					Paths.Add(A.GetSoftObjectPath());
				}
			}
		}
	};
	TArray<FSoftObjectPath> MenuPaths, MatchPaths;
	Collect(MenuFolders, -1, MenuPaths);
	Collect({ NMPaths::Characters }, 1, MenuPaths);
	Collect({ MatchFolders[0] }, 0, MatchPaths);
	Collect(TArray<FString>(MatchFolders.GetData() + 1, MatchFolders.Num() - 1), -1, MatchPaths);
	if (FParse::Param(FCommandLine::Get(), TEXT("NMPreloadDump")))
	{
		for (const FSoftObjectPath& P : MenuPaths)
		{
			UE_LOG(LogNMGameInstance, Log, TEXT("NMPRELOAD menu %s"), *P.ToString());
		}
		for (const FSoftObjectPath& P : MatchPaths)
		{
			UE_LOG(LogNMGameInstance, Log, TEXT("NMPRELOAD match %s"), *P.ToString());
		}
	}
	MenuCount = MenuPaths.Num();
	MatchCount = MatchPaths.Num();
	if (MenuCount == 0)
	{
		return;
	}
	LoadStart = FPlatformTime::Seconds();
	const double T0 = LoadStart;
	const int32 Count = MenuCount + MatchCount;
	// both at once; the menus' art ahead of the rest, so the title's own picture and music are whole first
	MenuAssets = Streamable.RequestAsyncLoad(MoveTemp(MenuPaths), FStreamableDelegate(), FStreamableManager::AsyncLoadHighPriority);
	MatchAssets = Streamable.RequestAsyncLoad(MoveTemp(MatchPaths), FStreamableDelegate::CreateLambda([T0, Count]()
	{
		UE_LOG(LogNMGameInstance, Log, TEXT("NMFE match assets resident: %d in %.1f s"), Count, FPlatformTime::Seconds() - T0);
	}));
	TickLoad(true);
}

void UNMGameInstance::SetLoadBudget(float Milliseconds)
{
	// the game thread's share of a frame for async loading; an uncooked run loads on the game thread alone
	static IConsoleVariable* Limit = IConsoleManager::Get().FindConsoleVariable(TEXT("s.AsyncLoadingTimeLimit"));
	if (!Limit)
	{
		return;
	}
	static const float EngineDefault = Limit->GetFloat();
	DefaultBudget = EngineDefault;
	const float Want = Milliseconds > 0.f ? Milliseconds : DefaultBudget;
	if (!FMath::IsNearlyEqual(Want, Budget))
	{
		Budget = Want;
		Limit->Set(Want, ECVF_SetByCode);
	}
}

void UNMGameInstance::TickLoad(bool bWaiting)
{
	if (!MenuAssets.IsValid())
	{
		return;
	}
	if (!bBootLoaded)
	{
		// Zero has to last: a pipeline request is counted only once submitted, a little after its asset has loaded, so the count can
		// read zero for a frame with work still to come.
		const double Now = FPlatformTime::Seconds();
		if (IsMatchPreloaded() && ShadersRemaining() == 0)
		{
			if (QuietSince == 0.0)
			{
				QuietSince = Now;
				QuietFrames = 0;
			}
			if (++QuietFrames >= 3 && Now - QuietSince >= 0.25)
			{
				bBootLoaded = true;
				UE_LOG(LogNMGameInstance, Log, TEXT("NMFE everything loaded: %d assets in %.1f s"), MenuCount + MatchCount, Now - LoadStart);
			}
		}
		else
		{
			QuietSince = 0.0;
		}
	}
	SetLoadBudget(bBootLoaded ? 0.f : bWaiting ? 25.f : 10.f);
}

void UNMGameInstance::Shutdown()
{
	// the loading budget is a console variable of the process, not of this instance: a play session stopped mid-load must give it back
	if (MenuAssets.IsValid())
	{
		SetLoadBudget(0.f);
	}
	if (bSaveDirty)
	{
		WriteSave(true);   // asked for while a write was with the worker, which may not come back before the process ends
	}
	Super::Shutdown();
}

void UNMGameInstance::Init()
{
	Super::Init();
	// an uncooked run's viewport notes; PRESS START waits for that work instead
	if (GEngine)
	{
		GEngine->bSuppressMapWarnings = true;
	}
	BeginReadSave();
}

void UNMGameInstance::LogLoadTick(const TCHAR* Where, float DeltaSeconds)
{
	// -NMLoadShots=3,5.5,12: screenshots at these seconds since the process started, on any screen
	static TArray<FString> ShotTimes;
	static const bool bShotsParsed = [] { FString S; if (FParse::Value(FCommandLine::Get(), TEXT("NMLoadShots="), S, false)) S.ParseIntoArray(ShotTimes, TEXT(",")); return true; }();
	if (ShotTimes.Num() > 0 && FPlatformTime::Seconds() - GStartTime >= FCString::Atod(*ShotTimes[0]))
	{
		// a name of its own: the unnamed request wrote the first shot only
		FScreenshotRequest::RequestScreenshot(FPaths::ScreenShotDir() / FString::Printf(TEXT("load_%s.png"), *ShotTimes[0].Replace(TEXT("."), TEXT("_"))), false, false);
		ShotTimes.RemoveAt(0);
	}
	static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("NMLogLoad"));
	if (!bOn)
	{
		return;
	}
	static double Next = 0.0;
	static float Worst = 0.f;
	static int32 Frames = 0;
	Worst = FMath::Max(Worst, DeltaSeconds);
	++Frames;
	const double Now = FPlatformTime::Seconds();
	if (Now < Next)
	{
		return;
	}
	Next = Now + 0.5;
	const FLoadStatus Counted = GetLoadStatus();
	const int32 Done = Counted.bShaders ? MenuCount + MatchCount : Counted.Done, Total = MenuCount + MatchCount;
	int32 Editor = 0;
#if WITH_EDITOR
	Editor = FAssetCompilingManager::Get().GetNumRemainingAssets();
#endif
	UE_LOG(LogNMGameInstance, Log, TEXT("NMLOAD %s t %.1f frames %d worst %.0f ms assets %d / %d precompiles %d tasks %d editor %d"), Where, Now - GStartTime, Frames,
		Worst * 1000.f, Done, Total, int32(FShaderPipelineCache::NumPrecompilesRemaining()), PipelineStateCache::GetNumActivePipelinePrecompileTasks(), Editor);
	Worst = 0.f;
	Frames = 0;
}

int32 UNMGameInstance::PipelinesRemaining() const
{
	return int32(FShaderPipelineCache::NumPrecompilesRemaining()) + PipelineStateCache::GetNumActivePipelinePrecompileTasks();
}

int32 UNMGameInstance::ShadersRemaining() const
{
	int32 N = PipelinesRemaining();
#if WITH_EDITOR
	N += FAssetCompilingManager::Get().GetNumRemainingAssets();
#endif
	return N;
}

float UNMGameInstance::GetLoadProgress() const
{
	if (IsEverythingLoaded())
	{
		return ShownProgress = 1.f;
	}
	const FLoadStatus Counted = GetLoadStatus();
	const float Loading = Counted.bShaders ? 1.f : (Counted.Total > 0 ? float(Counted.Done) / float(Counted.Total) : 0.f);
	const int32 Compiling = ShadersRemaining();
	MostCompiling = FMath::Max(MostCompiling, Compiling);
	const float Compiled = MostCompiling > 0 ? 1.f - float(Compiling) / float(MostCompiling) : (Loading >= 1.f ? 1.f : 0.f);
	const float Progress = 0.6f * Loading + 0.4f * (Loading >= 1.f ? Compiled : 0.f);
	ShownProgress = FMath::Max(ShownProgress, FMath::Min(Progress, 0.99f));
	return ShownProgress;
}

UNMGameInstance::FLoadStatus UNMGameInstance::GetLoadStatus() const
{
	FLoadStatus S;
	if (!IsMatchPreloaded())
	{
		int32 Done = 0, Total = 0;
		if (MenuAssets.IsValid())
		{
			MenuAssets->GetLoadedCount(Done, Total);
			S.Done += Done;
		}
		if (MatchAssets.IsValid())
		{
			MatchAssets->GetLoadedCount(Done, Total);
			S.Done += Done;
		}
		S.Total = MenuCount + MatchCount;
		return S;
	}
	S.bShaders = true;
	const int32 Remaining = ShadersRemaining();
	MostCompiling = FMath::Max(MostCompiling, Remaining);
	S.Total = MostCompiling;
	S.Done = MostCompiling - Remaining;
	return S;
}

namespace
{
	/** A save written under the project's old name (NMRSave) is copied once to the new slot; the old file is left as it was. */
	void AdoptOldSlot(const FString& Slot)
	{
		const FString Dir = FPaths::ProjectSavedDir() / TEXT("SaveGames");
		TArray<FString> OldDirs = { Dir };
		if (FPaths::ShouldSaveToUserDir())
		{
			OldDirs.Add(FPaths::Combine(FPlatformProcess::UserSettingsDir(), TEXT("NMR"), TEXT("Saved"), TEXT("SaveGames")));
		}
		IFileManager& Files = IFileManager::Get();
		if (Files.FileExists(*(Dir / Slot + TEXT(".sav"))) || Files.FileExists(*(Dir / Slot + TEXT("Backup.sav"))))
		{
			return;
		}
		for (const FString& Old : OldDirs)
		{
			if (!Files.FileExists(*(Old / TEXT("NMRSave.sav"))) && !Files.FileExists(*(Old / TEXT("NMRSaveBackup.sav"))))
			{
				continue;
			}
			for (const TCHAR* Suffix : { TEXT(""), TEXT("Backup") })
			{
				const FString From = Old / FString::Printf(TEXT("NMRSave%s.sav"), Suffix);
				if (Files.FileExists(*From))
				{
					Files.Copy(*(Dir / FString::Printf(TEXT("%s%s.sav"), *Slot, Suffix)), *From);
				}
			}
			UE_LOG(LogNMGameInstance, Log, TEXT("NMSAVE copied the save from %s to the %s slot"), *Old, *Slot);
			return;
		}
	}

	/** The slot: Saved/SaveGames/PRJAKISave.sav. -NMSaveSlot=<name>: another one, so a test run with -NMSave keeps the player's save untouched. */
	const TCHAR* SlotName(bool bBackup)
	{
		static const FString Main = []
		{
			FString S = TEXT("PRJAKISave");
			if (!FParse::Value(FCommandLine::Get(), TEXT("NMSaveSlot="), S))
			{
				AdoptOldSlot(S);
			}
			return S;
		}();
		static const FString Backup = Main + TEXT("Backup");
		return bBackup ? *Backup : *Main;
	}
#define NMSaveSlot SlotName(false)
#define NMSaveBackupSlot SlotName(true)

	bool SaveInUse()
	{
		static const bool bUse = !FParse::Param(FCommandLine::Get(), TEXT("unattended")) || FParse::Param(FCommandLine::Get(), TEXT("NMSave"));
		return bUse;
	}
}

void UNMGameInstance::ApplyOptions()
{
	UNMPauseMenu::SetOptions(Options.Attitude == 0, Options.Replay == 0);
	Debug.bMatchMusic = Options.Music == 0;
	Debug.BgmVolume = Options.Bgm;
	if (const UWorld* World = GetWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(It->Get()))
			{
				PC->RebuildMapping();
			}
		}
	}
}

bool UNMSaveGame::Normalize()
{
	bool bChanged = false;
	if (Remembered.Num() != NumRemembered)
	{
		Remembered.SetNum(NumRemembered);
		bChanged = true;
	}
	constexpr int32 RB = FNMMatchRules::RecordBytes;
	if (RuleSets.Num() == NumRuleSets * 12)
	{
		const TArray<uint8> Old = RuleSets;
		RuleSets.SetNumZeroed(NumRuleSets * RB);
		for (int32 Slot = 0; Slot < NumRuleSets; ++Slot)
		{
			FMemory::Memcpy(&RuleSets[Slot * RB], &Old[Slot * 12], 12);
		}
		RuleSets[13 * RB + 12] = uint8(FMath::Clamp<int32>(Old[13 * 12 + 10], 0, NM::MaxBodies - 4));
		RuleSets[13 * RB + 10] = 0;
		UE_LOG(LogTemp, Log, TEXT("NMSAVE rule sets brought to 13 bytes: the Royal Rumble's Ring Capacity %d moved from byte 10 to byte 12"), 4 + RuleSets[13 * RB + 12]);
		bChanged = true;
	}
	else if (RuleSets.Num() != NumRuleSets * RB)
	{
		RuleSets.SetNumZeroed(NumRuleSets * RB);
		for (int32 Slot = 0; Slot < NumRuleSets; ++Slot)
		{
			FMemory::Memcpy(&RuleSets[Slot * RB], FNMMatchRules::BuiltInRow(Slot), 12);
		}
		bChanged = true;
	}
	if (Champions.Num() != NumTitles)
	{
		// Every title starts unlocked and vacant; the first holder is whoever wins the first match for it.
		Champions.SetNum(NumTitles);
		TitlesUnlocked = 0x7F;
		bChanged = true;
	}
	if (Kotr.Rules.Num() != 12 || Kotr.Entrants.Num() != KotrMax || Kotr.Records.Num() != KotrMax)
	{
		if (Version >= 3 && Kotr.Kind != 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("NMSAVE the King of the Ring block is damaged: the tournament is dropped"));
		}
		ClearKotr();
		bChanged = true;
	}
	bool bPpvWhole = Ppv.Records.Num() == PpvMax;
	for (const FNMPpvRecord& R : Ppv.Records)
	{
		bPpvWhole = bPpvWhole && R.Rules.Num() == 12;
	}
	if (!bPpvWhole)
	{
		if (Version >= 4 && !Ppv.Event.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("NMSAVE the Pay Per View block is damaged: the card is dropped"));
		}
		ClearPpv();
		bChanged = true;
	}
	if (Version < 6 || ChaptersSeen.Num() != NumChaptersSeenBytes)
	{
		if (Version >= 6)
		{
			if (ChaptersSeen.Num() != 0)
			{
				UE_LOG(LogTemp, Warning, TEXT("NMSAVE the chapters-seen bits are damaged (%d bytes): resized"), ChaptersSeen.Num());
			}
		}
		else
		{
			ClearStory();
			Money = 0;
			WrestlerUnlocks = 0;
		}
		ChaptersSeen.SetNumZeroed(NumChaptersSeenBytes);
		bChanged = true;
	}
	Money = FMath::Clamp(Money, 0, MoneyCap);
	if (Version != CurrentVersion)
	{
		Version = CurrentVersion;
		bChanged = true;
	}
	return bChanged;
}

void UNMSaveGame::ClearKotr()
{
	Kotr = FNMKotrSave();
	Kotr.Rules.SetNumZeroed(12);
	Kotr.Entrants.SetNum(KotrMax);
	Kotr.Records.SetNum(KotrMax);
	Kotr.Belt = -1;
}

void UNMSaveGame::ClearPpv()
{
	Ppv = FNMPpvSave();
	Ppv.Arena = -1;
	Ppv.Records.SetNum(PpvMax);
	for (FNMPpvRecord& R : Ppv.Records)
	{
		R.Belt = -1;
		R.Rules.SetNumZeroed(12);
	}
}

int32 UNMSaveGame::StoryTitleOf(int32 Chapter)
{
	const UNMStoryDatabase* Db = Chapter > 0 ? UNMStoryDatabase::Get() : nullptr;
	return Db ? Db->TitleOf(Chapter) : -1;
}

void UNMSaveGame::ClearStory()
{
	Story = FNMStorySave();
}

UNMSaveGame* UNMGameInstance::GetSave()
{
	if (!Save)
	{
		Save = Cast<UNMSaveGame>(UGameplayStatics::CreateSaveGameObject(UNMSaveGame::StaticClass()));
		Save->Normalize();
	}
	return Save;
}

void UNMGameInstance::GetRuleSet(int32 Slot, uint8* Out)
{
	constexpr int32 RB = FNMMatchRules::RecordBytes;
	FMemory::Memcpy(Out, &GetSave()->RuleSets[FMath::Clamp(Slot, 0, UNMSaveGame::NumRuleSets - 1) * RB], RB);
}

void UNMGameInstance::SetRuleSet(int32 Slot, const uint8* In)
{
	constexpr int32 RB = FNMMatchRules::RecordBytes;
	Slot = FMath::Clamp(Slot, 0, UNMSaveGame::NumRuleSets - 1);
	FMemory::Memcpy(&GetSave()->RuleSets[Slot * RB], In, RB);
	GetSave()->RuleSets[Slot * RB] = uint8(Slot);
}

void UNMGameInstance::BeginReadSave()
{
	// The file is read by a worker with the rest of the boot's load, so the title never stalls on the disk.
	if (bSaveLoaded || bSaveReading || bSaveReadDone || !SaveInUse())
	{
		return;
	}
	if (!UGameplayStatics::DoesSaveGameExist(NMSaveSlot, 0) && !UGameplayStatics::DoesSaveGameExist(NMSaveBackupSlot, 0))
	{
		bSaveReadDone = true;
		return;
	}
	bSaveReading = true;
	const TCHAR* Slot = UGameplayStatics::DoesSaveGameExist(NMSaveSlot, 0) ? NMSaveSlot : NMSaveBackupSlot;
	UGameplayStatics::AsyncLoadGameFromSlot(Slot, 0, FAsyncLoadGameFromSlotDelegate::CreateUObject(this, &UNMGameInstance::OnSaveRead));
}

void UNMGameInstance::OnSaveRead(const FString& Slot, const int32 UserIndex, USaveGame* Loaded)
{
	bSaveReading = false;
	if (bSaveLoaded)
	{
		return;
	}
	ReadSave = Cast<UNMSaveGame>(Loaded);
	if (!ReadSave && Slot == FString(NMSaveSlot) && UGameplayStatics::DoesSaveGameExist(NMSaveBackupSlot, 0))
	{
		// the first slot can't be read: the copy made after the last good save
		UE_LOG(LogTemp, Warning, TEXT("NMSAVE %s can't be read: trying %s"), NMSaveSlot, NMSaveBackupSlot);
		bSaveReading = true;
		UGameplayStatics::AsyncLoadGameFromSlot(NMSaveBackupSlot, 0, FAsyncLoadGameFromSlotDelegate::CreateUObject(this, &UNMGameInstance::OnSaveRead));
		return;
	}
	bSaveReadDone = true;
	UE_LOG(LogTemp, Log, TEXT("NMSAVE read from %s: %s"), *Slot, ReadSave ? TEXT("ok") : TEXT("nothing usable"));
}

void UNMGameInstance::AdoptSave(UNMSaveGame* Loaded, const TCHAR* From)
{
	const int32 Was = Loaded->Version;
	if (Was > UNMSaveGame::CurrentVersion)
	{
		// written by a newer build: what this one knows is read, the rest is lost at the next write
		UE_LOG(LogTemp, Warning, TEXT("NMSAVE version %d is newer than this build's %d"), Was, UNMSaveGame::CurrentVersion);
	}
	const bool bUpgraded = Loaded->Normalize();
	Save = Loaded;
	Options = Save->Options;
	ApplyOptions();
	int32 Held = 0;
	for (const FNMChampion& C : Save->Champions)
	{
		Held += C.Row.IsEmpty() ? 0 : 1;
	}
	UE_LOG(LogTemp, Log, TEXT("NMSAVE loaded (%s, version %d%s): difficulty %d attitude %d replay %d camera %d sound %d music %d bgm %d, titles unlocked %02X, champions %d"),
		From, Was, bUpgraded ? TEXT(" brought up") : TEXT(""), Options.Difficulty, Options.Attitude, Options.Replay, Options.Camera, Options.Sound, Options.Music, Options.Bgm,
		Save->TitlesUnlocked, Held);
	if (bUpgraded)
	{
		WriteSave();
	}
}

bool UNMGameInstance::LoadSave(bool bWait)
{
	if (bSaveLoaded)
	{
		return true;
	}
	if (bSaveReading)
	{
		if (!bWait)
		{
			return false;
		}
		bSaveReadDone = false;
		ReadSave = nullptr;
	}
	bSaveLoaded = true;
	if (!SaveInUse())
	{
		GetSave();
		UE_LOG(LogTemp, Log, TEXT("NMSAVE not used in this run (-unattended without -NMSave)"));
		return true;
	}
	if (!bSaveReadDone)
	{
		ReadSave = Cast<UNMSaveGame>(UGameplayStatics::LoadGameFromSlot(NMSaveSlot, 0));
		if (!ReadSave)
		{
			ReadSave = Cast<UNMSaveGame>(UGameplayStatics::LoadGameFromSlot(NMSaveBackupSlot, 0));
		}
		bSaveReadDone = true;
	}
	if (ReadSave)
	{
		AdoptSave(ReadSave, TEXT("file"));
		ReadSave = nullptr;
		return true;
	}
	if (UGameplayStatics::DoesSaveGameExist(NMSaveSlot, 0))
	{
		const FString Dir = FPaths::ProjectSavedDir() / TEXT("SaveGames");
		const FString Bad = Dir / FString::Printf(TEXT("%s_unreadable_%s.sav"), NMSaveSlot, *FDateTime::Now().ToString());
		IFileManager::Get().Move(*Bad, *(Dir / FString::Printf(TEXT("%s.sav"), NMSaveSlot)), true, true);
		UE_LOG(LogTemp, Warning, TEXT("NMSAVE the saved data can't be read: kept as %s, a new one is written"), *Bad);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("NMSAVE no saved data: written from the defaults"));
	}
	GetSave();
	WriteSave();
	return true;
}

void UNMGameInstance::WriteSave(bool bNow)
{
	if (!SaveInUse())
	{
		return;
	}
	UNMSaveGame* S = GetSave();
	S->Options = Options;
	S->Version = UNMSaveGame::CurrentVersion;
	if (bNow)
	{
		const bool bOk = UGameplayStatics::SaveGameToSlot(S, NMSaveSlot, 0);
		UE_LOG(LogTemp, Log, TEXT("NMSAVE written now: %s"), bOk ? TEXT("ok") : TEXT("FAILED"));
		bSaveDirty = false;
		return;
	}
	if (bSaveWriting)
	{
		bSaveDirty = true;
		return;
	}
	bSaveWriting = true;
	bBackupNext = true;
	UGameplayStatics::AsyncSaveGameToSlot(S, NMSaveSlot, 0, FAsyncSaveGameToSlotDelegate::CreateUObject(this, &UNMGameInstance::OnSaveWritten));
}

void UNMGameInstance::OnSaveWritten(const FString& Slot, const int32 UserIndex, bool bOk)
{
	UE_LOG(LogTemp, Log, TEXT("NMSAVE written (%s): %s"), *Slot, bOk ? TEXT("ok") : TEXT("FAILED"));
	if (bBackupNext && bOk && !bSaveDirty)
	{
		// the first slot is whole: the same state to the copy. Never both at once, so a crash mid-write leaves one of them good
		bBackupNext = false;
		UGameplayStatics::AsyncSaveGameToSlot(GetSave(), NMSaveBackupSlot, 0, FAsyncSaveGameToSlotDelegate::CreateUObject(this, &UNMGameInstance::OnSaveWritten));
		return;
	}
	bSaveWriting = false;
	bBackupNext = false;
	if (bSaveDirty)
	{
		bSaveDirty = false;
		WriteSave();
	}
}
