
#include "Scenes/NMStorySceneDirector.h"

#include "Arena/NMArena.h"
#include "Core/NMGameInstance.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Scenes/NMStoryScenePlayer.h"
#include "Story/NMStorySubsystem.h"
#include "UObject/UObjectGlobals.h"
#include "Core/NMPaths.h"

UNMStorySceneDirector* UNMStorySceneDirector::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UNMStorySceneDirector>() : nullptr;
}

void UNMStorySceneDirector::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UNMStorySubsystem* Story = Collection.InitializeDependency<UNMStorySubsystem>();
	if (Story)
	{
		EventHandle = Story->OnStoryEventNative.AddUObject(this, &UNMStorySceneDirector::OnStoryEvent);
		TitleCardHandle = Story->OnTitleCard.AddUObject(this, &UNMStorySceneDirector::OnTitleCard);
	}
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UNMStorySceneDirector::TickDirector));
	LoadHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UNMStorySceneDirector::OnPostLoadMap);
	FParse::Value(FCommandLine::Get(), TEXT("NMStorySceneChapter="), ProbeChapter);
	bProbeExit = FParse::Param(FCommandLine::Get(), TEXT("NMStorySceneExit"));
	bProbeCredits = FParse::Param(FCommandLine::Get(), TEXT("NMStoryCredits"));
}

void UNMStorySceneDirector::Deinitialize()
{
	if (UNMStorySubsystem* Story = GetGameInstance() ? GetGameInstance()->GetSubsystem<UNMStorySubsystem>() : nullptr)
	{
		Story->OnStoryEventNative.Remove(EventHandle);
		Story->OnTitleCard.Remove(TitleCardHandle);
	}
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(LoadHandle);
	Super::Deinitialize();
}

void UNMStorySceneDirector::OnStoryEvent(const FNMStoryEventInfo& Info)
{
	if (Info.Event != ENMStoryEvent::SceneStarted)
	{
		return;
	}
	UNMStorySubsystem* Story = GetGameInstance()->GetSubsystem<UNMStorySubsystem>();
	PendingScene = Info.Scene;
	PendingArena = Story ? FMath::Clamp(Story->GetBlackboard().Arena, 0, 9) : 0;
	bPendingPost = Story && Story->GetBlackboard().ScreenState == NMStoryState::PrizeDone;
	// The front end's white rises 0x10 an update; the level opens the update after it is full.
	WhiteLeft = 17.0 * NM::FrameTime;
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE director: scene %d started (chapter %d, arena %d%s)"), PendingScene, Info.Chapter, PendingArena,
		bPendingPost ? TEXT(", post-match") : TEXT(""));
}

bool UNMStorySceneDirector::TickDirector(float DeltaSeconds)
{
	UGameInstance* GI = GetGameInstance();
	UWorld* World = GI ? GI->GetWorld() : nullptr;
	if (ProbeChapter > 0 && !bProbeStarted && World && World->HasBegunPlay())
	{
		bProbeStarted = true;
		if (UNMStorySubsystem* Story = GI->GetSubsystem<UNMStorySubsystem>())
		{
			FString Player, Partner, Rival;
			FParse::Value(FCommandLine::Get(), TEXT("NMStoryPlayer="), Player);
			FParse::Value(FCommandLine::Get(), TEXT("NMStoryPartner="), Partner);
			FParse::Value(FCommandLine::Get(), TEXT("NMStoryRival="), Rival);
			Story->BootChapterScreen(ProbeChapter, Player, Partner, Rival);
			const int32 Screen = Story->Continue();
			UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE probe: chapter %d, Continue -> screen 0x%X, state %d, scene %d"), ProbeChapter, Screen,
				Story->GetBlackboard().ScreenState, Story->GetPendingScene());
		}
	}
	if (bProbeCredits && !bProbeStarted && World && World->HasBegunPlay())
	{
		bProbeStarted = true;
		bPendingCredits = true;
	}
	if (bPendingCredits)
	{
		bPendingCredits = false;
		OpenCredits();
	}
	if (ExitLeft >= 0.0)
	{
		ExitLeft -= DeltaSeconds;
		if (ExitLeft < 0.0)
		{
			const UNMStorySubsystem* Story = GI ? GI->GetSubsystem<UNMStorySubsystem>() : nullptr;
			UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE probe: exit; story state %d, screen pending 0x%X"), Story ? Story->GetBlackboard().ScreenState : -1,
				Story ? Story->PeekPendingScreen() : -1);
			FPlatformMisc::RequestExit(false, TEXT("NMStorySceneExit"));
		}
	}
	if (WhiteLeft >= 0.0)
	{
		WhiteLeft -= DeltaSeconds;
		if (WhiteLeft < 0.0)
		{
			OpenScene();
		}
	}
	return true;
}

void UNMStorySceneDirector::OpenScene()
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World || PendingScene <= 0)
	{
		return;
	}
	const FString Options = FString::Printf(TEXT("NMScene=%d?NMSceneArena=%d?NMScenePost=%d"), PendingScene, PendingArena, bPendingPost ? 1 : 0);
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE director: opening %s with %s"), NMArena::MapOf(PendingArena), *Options);
	UGameplayStatics::OpenLevel(World, NMArena::MapOf(PendingArena), true, Options);
}

void UNMStorySceneDirector::OnTitleCard()
{
	// The white is already full, so the credits open at once.
	bPendingCredits = true;
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE director: the title won: the credits"));
}

void UNMStorySceneDirector::OpenCredits()
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	// The sets are backstage areas, loaded with the match map as a match loads them.
	const FString Options = TEXT("NMCredits=1?NMSceneArena=0");
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE director: opening %s with %s"), NMArena::MapOf(0), *Options);
	UGameplayStatics::OpenLevel(World, NMArena::MapOf(0), true, Options);
}

void UNMStorySceneDirector::CreditsFinished()
{
	// Then the menus open on the title screen, under the opening white.
	if (UNMStorySubsystem* Story = GetGameInstance()->GetSubsystem<UNMStorySubsystem>())
	{
		Story->SetPendingScreen(PendingTitle);
	}
	LastScreen = PendingTitle;
	bAwaitFrontEnd = true;
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE director: the credits ended -> the title screen"));
	if (UWorld* World = GetGameInstance()->GetWorld())
	{
		UGameplayStatics::OpenLevel(World, NMPaths::FrontEndMap);
	}
}

void UNMStorySceneDirector::SceneFinished(int32 Scene)
{
	UNMStorySubsystem* Story = GetGameInstance()->GetSubsystem<UNMStorySubsystem>();
	if (!Story)
	{
		return;
	}
	const int32 Screen = Story->SceneEnded();
	Story->SetPendingScreen(Screen);
	LastScreen = Screen;
	bAwaitFrontEnd = true;
	const FNMStoryBlackboard& BB = Story->GetBlackboard();
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE director: scene %d ended -> screen 0x%X, state %d, choice %d, chapter %d, next %d"), Scene, Screen, BB.ScreenState,
		BB.Choice, BB.Record.Chapter, BB.NextChapter);
	if (UWorld* World = GetGameInstance()->GetWorld())
	{
		UGameplayStatics::OpenLevel(World, NMPaths::FrontEndMap);
	}
}

void UNMStorySceneDirector::WinnerSceneFinished(int32 Scene)
{
	LastScreen = 0x1D;
	bAwaitFrontEnd = true;
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE director: the winner's scene %d ended -> the menus"), Scene);
	if (UWorld* World = GetGameInstance()->GetWorld())
	{
		UGameplayStatics::OpenLevel(World, NMPaths::FrontEndMap);
	}
}

void UNMStorySceneDirector::OnPostLoadMap(UWorld* World)
{
	if (!bAwaitFrontEnd || !World || !World->GetName().Contains(TEXT("FrontEnd")))
	{
		return;
	}
	bAwaitFrontEnd = false;
	const UNMStorySubsystem* Story = GetGameInstance()->GetSubsystem<UNMStorySubsystem>();
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE director: the front end is open (screen 0x%X asked, %s)"), LastScreen,
		Story && Story->PeekPendingScreen() == 0 ? TEXT("taken by the front end") : TEXT("not taken yet"));
	if (bProbeExit)
	{
		ExitLeft = 2.0;   // The front end's start and first updates are logged, then the run quits.
	}
}
