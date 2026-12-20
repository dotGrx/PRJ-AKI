// Championship's scene director: whites out the front end, opens the chapter's arena in scene mode for the scene, then returns to the
// front end (Docs/PRJAKI_Championship.md).
// -NMStorySceneChapter=<n> plays chapter n's pre-match scene at boot (-NMStorySceneExit quits after); -NMStoryCredits plays the credits.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "NMStorySceneDirector.generated.h"

struct FNMStoryEventInfo;

UCLASS()
class PRJAKI_API UNMStorySceneDirector : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UNMStorySceneDirector* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	void SceneFinished(int32 Scene);
	void WinnerSceneFinished(int32 Scene);
	void CreditsFinished();
	/** The title screen, which no NM screen number names. */
	static constexpr int32 PendingTitle = 0x100;

private:
	void OnStoryEvent(const FNMStoryEventInfo& Info);
	bool TickDirector(float DeltaSeconds);
	void OpenScene();
	void OnPostLoadMap(class UWorld* World);
	void OnTitleCard();
	void OpenCredits();

	FTSTicker::FDelegateHandle TickHandle;
	FDelegateHandle EventHandle, LoadHandle;
	int32 PendingScene = 0;
	int32 PendingArena = 0;
	bool bPendingPost = false;
	double WhiteLeft = -1.0;
	int32 ProbeChapter = 0;      // -NMStorySceneChapter
	bool bProbeStarted = false;
	bool bProbeExit = false;
	bool bAwaitFrontEnd = false;
	int32 LastScreen = 0;
	double ExitLeft = -1.0;
	FDelegateHandle TitleCardHandle;
	bool bPendingCredits = false;  // Not opened from inside the front end's update.
	bool bProbeCredits = false;    // -NMStoryCredits

};
