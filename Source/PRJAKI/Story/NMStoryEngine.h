// Championship mode's engine: No Mercy's story functions on the port's blackboard, data and match set-up. Plain C++, so the
// runner and the check commandlet (NMStoryTest) run the same code. Wrestlers are NM's ids (id | Type << 12) throughout.

#pragma once

#include "CoreMinimal.h"
#include "Story/NMStoryBlackboard.h"
#include "Story/NMStoryConditions.h"
#include "Story/NMStoryData.h"
#include "NMStoryEngine.generated.h"

struct FNMMatchSetup;
class UNMSaveGame;

/** What the story tells its listeners. */
UENUM(BlueprintType)
enum class ENMStoryEvent : uint8
{
	StoryStarted,
	StoryResumed,
	ChapterEntered,
	StateChanged,
	SceneStarted,
	SceneEnded,
	ChoiceMade,
	MatchStarted,
	MatchSkipped,
	MatchEnded,
	BranchTaken,
	TitleChanged,
	Unlocked,
	MissionFailed,
	Retry,
	GameOver,
	PrizeCounted,
	TitleWon,
	StorySaved,
	MoneyChanged,
};

USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryEventInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "NM Story") ENMStoryEvent Event = ENMStoryEvent::StateChanged;
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 Chapter = 0;
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 Scene = 0;
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 Value = 0;
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") FString Text;

	static FNMStoryEventInfo Make(ENMStoryEvent E, int32 Chapter, int32 Scene, int32 Value, const FString& Text = FString())
	{
		FNMStoryEventInfo I;
		I.Event = E;
		I.Chapter = Chapter;
		I.Scene = Scene;
		I.Value = Value;
		I.Text = Text;
		return I;
	}
};

/** NM's generator; the product stays below 2^30, so NM's signed % never sees a negative. */
struct PRJAKI_API FNMStoryRandom
{
	uint32 State = 0;
	void Seed(uint32 S) { State = S ? S : 1u; }
	uint32 Next()
	{
		if (State == 0)
		{
			State = uint32(FPlatformTime::Cycles()) | 1u;
		}
		const uint32 A = State * 4u + 2u, B = State * 4u + 3u;
		State = (A * B) >> 2;
		return State;
	}
};

namespace NMStoryRoster
{
	PRJAKI_API int32 IdOfRow(const FString& Row);
	PRJAKI_API FString RowOfId(int32 Id);
	PRJAKI_API FNMStoryCast CastOf(int32 Packed);
	PRJAKI_API TArray<int32> RosterIds();
}

class PRJAKI_API FNMStoryEngine
{
public:
	FNMStoryEngine(const UNMStoryDatabase* InData, FNMStoryBlackboard& InBB, FNMMatchSetup& InSetup, FNMStoryRandom& InRand)
		: Data(InData), BB(InBB), Setup(InSetup), Rand(InRand) {}

	const UNMStoryDatabase* Data;
	FNMStoryBlackboard& BB;
	FNMMatchSetup& Setup;
	FNMStoryRandom& Rand;
	TArray<FNMStoryEventInfo> Events;
	/** Off: a check run (no roster lookups for the set-up's rows). */
	bool bResolveRows = true;
	const TMap<int32, int32>* TestChampions = nullptr;

	const UNMStoryChapterNode* CurrentChapter() const;
	const UNMStoryGraph* CurrentGraph() const { return Data ? Data->GetTitle(BB.Title) : nullptr; }
	UNMSaveGame* Save() const;

	bool IsSeen(int32 Chapter) const;
	void MarkSeen(int32 Chapter);
	int32 Completion(int32 Title) const;
	bool IsUnlocked(int32 Bit) const;
	void Unlock(int32 Bit);
	int32 ChampionOf(int32 Group) const;

	int32 DefaultChampion(int32 Group) const;
	bool InUse(int32 Packed, int32 Mode) const;
	int32 LinkedMan(int32 Packed, int32 Mode) const;
	static int32 StagePick(int32 Code, const FNMStoryStageResult& Record);
	int32 StageSlot(int32 Code) const;
	bool IsFree(int32 Packed) const;
	int32 RandomPick(int32 Code);
	void SetStartCondition(int32 Slot, const FNMStoryCastSlot* Start, int32 Block);
	void CopyConditionsBack(const FNMBodyCondition End[4]);
	int32 CastSlot(int32 Slot, int32 Code, int32 Controller, int32 Cpu, const FNMStoryCastSlot* Start);
	void CastRow(const FNMStoryCastSlot& Row, int32 Slot, int32 Cpu);
	void SetRival(int32 Winner, int32 Partner, bool bPartner);

	void StartStory(int32 Title, const FNMStoryCast& Pick0, const FNMStoryCast& Pick1);
	void EnterChapter(int32 Chapter);
	void CastScene(int32 Scene);
	bool MatchPlayed() const;
	void SetUpMatch();
	int32 RumbleFromList(int32 List, int32 Cpu);
	int32 Gate(const FNMStoryRunInGate& G) const;
	static int32 VenueOf(int32 Arena, int32 Form) { return Form == 5 ? Arena : Form == 6 ? Arena + 10 : Form + 0x14; }
	FNMStoryMatchView View() const;
	int32 SelectBranch();
	void RumbleStageResult(FNMStoryStageResult& Record) const;
	void TitleChange();
	int32 AfterMatch();
	int32 Advance();
	void WinTitle();
	bool StepCount(bool bSkip, bool& bSound);
	int32 LoadRecord();
	void SaveRecord();

	void SceneSetRival(int32 Operand);
	void SceneSetParticipant(int32 N, int32 CastSlot);
	void SceneMoney(int32 Operand);
	bool StepSceneMoney(bool bA);

	FString RowOf(int32 Packed) const;
	FString NameOf(int32 Packed) const;

private:
	void Event(ENMStoryEvent E, int32 Value = 0, const FString& Text = FString(), int32 Scene = 0);
	FNMStoryCast MakeCast(int32 Packed) const;
	void WritePortSetup(const UNMStoryChapterNode& Ch);
};
