// Championship mode's runner: a game instance subsystem, so the story lives across the level loads between menus, scenes and matches.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Core/NMGameInstance.h"
#include "Story/NMStoryEngine.h"
#include "NMStorySubsystem.generated.h"

PRJAKI_API DECLARE_LOG_CATEGORY_EXTERN(LogNMStory, Log, All);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FNMStoryEventSignature, const FNMStoryEventInfo&, Info);
DECLARE_MULTICAST_DELEGATE_OneParam(FNMStoryEventNative, const FNMStoryEventInfo&);

/** What the story screen shows now: the state, its layout, its two buttons and its music. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryScreen
{
	GENERATED_BODY()

	/** The screen's state (NMStoryState). */
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 State = 0;
	/** The layout for the state. */
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 Layout = 0;
	/** The two buttons' string ids, 0 = hidden. */
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 Item9 = 0;
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 Item10 = 0;
	/** The music id. */
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 Music = 8;
	/** The Yes / No cursor, 0 Yes. */
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 Cursor = 0;
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 Title = 0;
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 Chapter = 0;
	/** "Chapter n": the stage. */
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 Stage = 1;
	/** The money panel's WF$. */
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 Earnings = 0;
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 DisplayStart = 0;
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 Gain = 0;
	/** "Continues Left" / "Left n". */
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") int32 ContinuesLeft = 0;
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") FText ChapterTitle;
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") FText Description;
	/** The player's (and the Tag Team partner's) roster rows. */
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") FString PlayerRow;
	UPROPERTY(BlueprintReadOnly, Category = "NM Story") FString PartnerRow;
};

UCLASS()
class PRJAKI_API UNMStorySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UNMStorySubsystem* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UPROPERTY(BlueprintAssignable, Category = "NM Story") FNMStoryEventSignature OnStoryEvent;
	FNMStoryEventNative OnStoryEventNative;

	/** The Single Play row is dimmed when every title is busy. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") bool IsRowLocked() const;
	/** The title list's No Mercy GBC row is never shown. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") bool IsGbcRowShown() const { return false; }
	/** Reads the record; returns NM's screen. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 EnterMode();
	/** The title list's "Complete" bar, 0..100. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 Completion(int32 Title) const;
	/** The title picked on the list (then Superstar Select). */
	UFUNCTION(BlueprintCallable, Category = "NM Story") void SelectTitle(int32 Title);
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 GetSelectedTitle() const { return SelectedTitle; }
	/** Select's picks for the title (2 for the Tag Team title). */
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 PicksNeeded() const { return SelectedTitle == 1 ? 2 : 1; }
	/** Starts the story from Select's picks. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 StartStory(const FString& PlayerRow, int32 PlayerCostume, const FString& PartnerRow, int32 PartnerCostume);

	/** Returns what the story screen currently shows. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") FNMStoryScreen GetScreen() const;
	/** A on item 0 or 1; returns NM's screen. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 PressButton(int32 Item);
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 Continue() { return PressButton(0); }
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 NewGame() { return BB.ScreenState == NMStoryState::Resume ? PressButton(1) : 0x17; }
	/** The Save button: the record written, Save hidden. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 SaveStory() { return BB.ScreenState == NMStoryState::Chapter ? PressButton(1) : 0x17; }
	/** Up / down in the prompt states. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") void ToggleCursor();
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 AnswerOverwrite(bool bYes);
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 AnswerRetry(bool bYes);
	/** Once an update while money counts; true when done. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") bool StepCount(bool bA, bool& bSound);
	/** Game Over is over: the story is left. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") void GameOverDone();

	/** The scene to play: set when SceneStarted is broadcast. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 GetPendingScene() const { return BB.Scene; }
	/** The scene's cast by slot. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") FNMStoryCast GetSceneCast(int32 Slot) const { return BB.SceneCast[Slot & 7]; }
	/** The belt a scene actor carries (-1 none). */
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 GetSceneBelt(int32 Slot) const { return Slot >= 0 && Slot < 4 ? BB.BeltCarried[Slot] - 1 : -1; }
	/** The scene's CHOICE. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") void SetChoice(int32 Choice);
	/** The scene's SET_RIVAL op (operand 0xF: no rival). */
	UFUNCTION(BlueprintCallable, Category = "NM Story") void SceneSetRival(int32 Operand);
	/** The scene's SET_PARTICIPANT op. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") void SceneSetParticipant(int32 N, int32 CastSlot);
	/** The scene's MONEY op; then StepSceneMoney every update until true. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") void SceneMoney(int32 Operand);
	UFUNCTION(BlueprintCallable, Category = "NM Story") bool StepSceneMoney(bool bA);
	/** The scene's END; returns NM's screen. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 SceneEnded();

	/** After the match; returns NM's screen. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 MatchEnded();

	FNMStoryBlackboard& GetBlackboard() { return BB; }
	const FNMStoryBlackboard& GetBlackboard() const { return BB; }
	UFUNCTION(BlueprintCallable, Category = "NM Story") TArray<FNMStoryKeyInfo> GetKeys() const { return BB.Keys(); }
	UFUNCTION(BlueprintCallable, Category = "NM Story") FString GetValue(FName Key) const;
	UFUNCTION(BlueprintCallable, Category = "NM Story") bool SetValue(FName Key, const FString& Value);
	UFUNCTION(BlueprintCallable, Category = "NM Story") bool IsStoryActive() const { return BB.Record.Chapter != 0; }

	/** The NM screen the front end opens on after a level load. */
	UFUNCTION(BlueprintCallable, Category = "NM Story") void SetPendingScreen(int32 Screen) { PendingScreen = Screen; }
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 TakePendingScreen() { const int32 S = PendingScreen; PendingScreen = 0; return S; }
	UFUNCTION(BlueprintCallable, Category = "NM Story") int32 PeekPendingScreen() const { return PendingScreen; }
	FSimpleMulticastDelegate OnTitleCard;
	bool StartTitleCard()
	{
		if (!OnTitleCard.IsBound())
		{
			return false;
		}
		OnTitleCard.Broadcast();
		return true;
	}
	int32 PreviewBranch(int32 Chapter, const FNMMatchSetup& Result) const;

	bool BootChapter(int32 Chapter, const FString& PlayerRow, const FString& PartnerRow, const FString& RivalText, int32 Choice);
	bool BootChapterScreen(int32 Chapter, const FString& PlayerRow, const FString& PartnerRow, const FString& RivalText)
	{
		bBootScreenOnly = true;
		const bool bOk = BootChapter(Chapter, PlayerRow, PartnerRow, RivalText, 0);
		bBootScreenOnly = false;
		return bOk;
	}
	void LogState(const TCHAR* Why) const;

private:
	template <typename F> auto Run(F&& Fn) -> decltype(Fn(DeclVal<FNMStoryEngine&>()))
	{
		if (UNMGameInstance* GI = Cast<UNMGameInstance>(GetGameInstance()))
		{
			BB.Save = GI->GetSave();
		}
		FNMStoryEngine E(UNMStoryDatabase::Get(), BB, MatchSetup(), Rand);
		struct FAfter
		{
			UNMStorySubsystem* Self;
			FNMStoryEngine& Engine;
			~FAfter() { Self->Broadcast(Engine.Events); }
		} After{ this, E };
		return Fn(E);
	}
	void SetState(FNMStoryEngine& E, int32 State);
	int32 Proceed(FNMStoryEngine& E);
	void Broadcast(const TArray<FNMStoryEventInfo>& Events);
	void WriteSave();
	FNMMatchSetup& MatchSetup() const;
	void OnPostLoadMap(UWorld* World);
	void RegisterConsole();

	UPROPERTY() FNMStoryBlackboard BB;
	FNMStoryRandom Rand;
	int32 SelectedTitle = 0;
	int32 PendingScreen = 0;
	int32 ProbeChapter = 0;
	bool bProbeExit = false;
	bool bBootScreenOnly = false;
	FDelegateHandle PostLoadHandle;
	TArray<IConsoleObject*> ConsoleObjects;
	mutable FNMMatchSetup LocalSetup;
};
