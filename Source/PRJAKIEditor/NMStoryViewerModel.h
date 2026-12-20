// Championship story viewer's model: what the tab shows and does, without the Slate.
// It holds a story of its own inside a bare UGameInstance, so nothing it does can reach the save file.

#pragma once

#include "CoreMinimal.h"
#include "Core/NMGameInstance.h"
#include "Story/NMStoryEngine.h"
#include "UObject/GCObject.h"

class UGameInstance;
class UNMStorySubsystem;
class UNMSaveGame;
class UNMStoryDatabase;

PRJAKIEDITOR_API DECLARE_LOG_CATEGORY_EXTERN(LogNMStoryViewer, Log, All);

struct FNMStoryCondTrace
{
	/** 0..4 the jump table's groups, 20..31 a single bit. */
	int32 Group = 0;
	uint32 Value = 0;
	FString Meaning;
	/** -1 holds, 1 fails (the row ends), 0 not reached. */
	int32 Answer = 0;
};

struct FNMStoryRowTrace
{
	/** Row is the outcome's place (1..). */
	int32 Index = 0;
	int32 Row = 0;
	bool bDefault = false;
	bool bReached = false;
	bool bTaken = false;
	/** Never taken. */
	bool bNothingTested = false;
	TArray<FNMStoryCondTrace> Conds;
};

struct FNMStoryBranchPreview
{
	int32 Chapter = 0;
	/** Outcome place (1..), 0 none. */
	int32 PreviewRow = -1;
	int32 WalkRow = -1;
	int32 ResultCode = 0;
	int32 PlayerResult = 0;
	int32 RivalResult = 0;
	/** Entrants minus eliminations, plus 1 when slot 0 did not win. */
	int32 Placing = 0;
	FNMStoryMatchView View;
	TArray<FNMStoryRowTrace> Rows;
};

struct FNMStoryChapterScene
{
	int32 Scene = 0;
	bool bPost = false;
	TArray<int32> Rows;
};

struct FNMStorySceneSlot
{
	int32 Slot = 0;
	FNMStoryCast Cast;
	FString RowSummary;
	bool bRowNamesSomeone = false;
	int32 Belt = -1;
	/** Slots 0..3 are the scene's actors. */
	bool bActor = false;
	bool bBody = false;
	FString Message;
};

struct FNMStoryCastCheck
{
	bool bAllBodied = true;
	/** A row naming someone resolved to nobody on this story. */
	bool bUnresolved = false;
	TArray<FString> Missing;
	bool InFull() const { return bAllBodied && !bUnresolved; }
};

struct FNMStoryPlayable
{
	TMap<int32, FNMStoryCastCheck> Match;
	TMap<int32, bool> ChapterInFull;
	TMap<int32, bool> SceneInFull;
	TMap<int32, FNMStoryCastCheck> SceneCheck;
	TArray<int32> Chapters;
	TArray<int32> MatchChapters;
	TArray<int32> Scenes;
	int32 NumChapters = 0;
	int32 NumScenes = 0;
	FString Story;
};

class PRJAKIEDITOR_API FNMStoryViewerModel : public FGCObject, public TSharedFromThis<FNMStoryViewerModel>
{
public:
	FNMStoryViewerModel();
	virtual ~FNMStoryViewerModel() override;

	const UNMStoryDatabase* Data() const;
	UNMStorySubsystem* Story() const { return StoryObj; }
	FNMStoryBlackboard& BB() const;

	void Reset();
	/** The file is never written. */
	bool LoadFromSlot(const FString& Slot, FString& OutMessage);
	/** The globals (the save) are kept. */
	bool SetFromChapter(int32 Chapter, FString& OutMessage);
	FString PlayerRow = TEXT("TheRock");
	FString PartnerRow = TEXT("SteveAustin");
	FString RivalText;
	int32 BootChoice = 0;
	uint32 RandomSeed = 7;
	FString StorySource = TEXT("a new blackboard");

	FNMMatchSetup Result;
	FNMStoryBranchPreview Preview(int32 Chapter) const;

	TArray<FNMStoryChapterScene> ScenesOf(int32 Chapter) const;
	/** Worked on a copy: nothing in the story changes. */
	TArray<FNMStorySceneSlot> SceneCast(int32 Chapter, int32 Scene, bool bPost) const;
	static FString SequencePath(int32 Scene);
	static bool SequenceExists(int32 Scene);
	bool OpenInSequencer(int32 Scene, FString& OutMessage) const;
	/** OutSkipped: keys whose value can't ride the command line. */
	TArray<FString> PlayCommands(int32 Chapter, int32 Scene, bool bPost, TArray<FString>* OutSkipped = nullptr) const;
	/** The process runs -unattended, so the save file is neither read nor written. */
	FString PlayArguments(int32 Chapter, int32 Scene, bool bPost, bool bQuitAfter, const FString& Extra) const;
	bool PlayScene(int32 Chapter, int32 Scene, bool bPost, bool bQuitAfter, const FString& Extra, bool bHidden, FString& OutMessage, uint32* OutPid = nullptr);
	FString LastPlayLog;

	FNMStoryPlayable ComputePlayable() const;
	FNMStoryPlayable LastPlayable;
	bool bHavePlayable = false;
	void RecomputePlayable() { LastPlayable = ComputePlayable(); bHavePlayable = true; Changed(); }
	static bool HasBody(const FString& Row, FString* OutWhy = nullptr);
	static FString WhoText(const FNMStoryCast& C);
	FString NameOf(int32 Id) const;

	TArray<FString> EventLog;
	FSimpleMulticastDelegate OnChanged;
	void Changed() { OnChanged.Broadcast(); }

	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("FNMStoryViewerModel"); }

	void PrepareScene(FNMStoryBlackboard& B, int32 Chapter, int32 Scene, bool bPost) const;

private:
	void OnStoryEvent(const FNMStoryEventInfo& Info);
	void PlainStory(FNMStoryEngine& E, int32 Chapter) const;
	FNMStoryCastCheck CheckSceneCast(FNMStoryEngine& E, int32 Scene) const;

	TObjectPtr<UGameInstance> Host = nullptr;
	TObjectPtr<UNMStorySubsystem> StoryObj = nullptr;
	TObjectPtr<UNMSaveGame> SaveObj = nullptr;
	FDelegateHandle EventHandle;
};
