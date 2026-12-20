// Scene mode: ?NMScene=<row>?NMSceneArena=<0..9>?NMScenePost=<0|1> makes no match, only the sets and the scene's player.

#include "Match/NMMatchGameMode.h"

#include "Audio/NMMusic.h"
#include "Backstage/NMBackstageMatch.h"
#include "Kismet/GameplayStatics.h"
#include "Scenes/NMStoryScenePlayer.h"

bool ANMMatchGameMode::StartSceneMode()
{
	const FString SceneOpt = UGameplayStatics::ParseOption(OptionsString, TEXT("NMScene"));
	const bool bCredits = UGameplayStatics::ParseOption(OptionsString, TEXT("NMCredits")) == TEXT("1");
	if (bCredits)
	{
		SetupRings();
		Backstage = NewObject<UNMBackstageMatch>(this);
		Backstage->LoadAreas(this, FMath::Clamp(FCString::Atoi(*UGameplayStatics::ParseOption(OptionsString, TEXT("NMSceneArena"))), 0, 9));
		Backstage->Begin(-1, false);
		StoryScene = NewObject<UNMStoryScenePlayer>(this);
		StoryScene->StartCredits(this);
		UE_LOG(LogTemp, Log, TEXT("NMSCENE scene mode: the title won's credits"));
		return true;
	}
	if (SceneOpt.IsEmpty())
	{
		return false;
	}
	const int32 SceneRow = FCString::Atoi(*SceneOpt);
	const int32 SceneArena = FMath::Clamp(FCString::Atoi(*UGameplayStatics::ParseOption(OptionsString, TEXT("NMSceneArena"))), 0, 9);
	const bool bPost = UGameplayStatics::ParseOption(OptionsString, TEXT("NMScenePost")) == TEXT("1");
	const FString WinnerOpt = UGameplayStatics::ParseOption(OptionsString, TEXT("NMSceneWinner"));
	const int32 WinnerId = WinnerOpt.IsEmpty() ? 0 : FCString::Atoi(*WinnerOpt);
	const int32 WinnerType = FCString::Atoi(*UGameplayStatics::ParseOption(OptionsString, TEXT("NMSceneWinnerType"))) & 3;
	SetupRings();
	// Every set is in the world from the start; the scene's SET records show them.
	Backstage = NewObject<UNMBackstageMatch>(this);
	Backstage->LoadAreas(this, SceneArena);
	Backstage->Begin(-1, false);
	if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(this))
	{
		Music->Step(0, 2, 0);
	}
	StoryScene = NewObject<UNMStoryScenePlayer>(this);
	if (WinnerId > 0)
	{
		StoryScene->StartWinner(this, WinnerId, WinnerType, SceneArena);
	}
	else
	{
		StoryScene->Start(this, SceneRow, SceneArena, bPost);
	}
	UE_LOG(LogTemp, Log, TEXT("NMSCENE scene mode: scene %d, arena %d%s%s"), SceneRow, SceneArena, bPost ? TEXT(", post-match") : TEXT(""),
		WinnerId > 0 ? *FString::Printf(TEXT(", the winner's scene for 0x%X type %d"), WinnerId, WinnerType + 1) : TEXT(""));
	return true;
}
