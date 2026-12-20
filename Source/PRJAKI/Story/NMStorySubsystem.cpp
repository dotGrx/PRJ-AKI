
#include "Story/NMStorySubsystem.h"
#include "Story/NMStoryScreen.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY(LogNMStory);

UNMStorySubsystem* UNMStorySubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UNMStorySubsystem>() : nullptr;
}

FNMMatchSetup& UNMStorySubsystem::MatchSetup() const
{
	UNMGameInstance* GI = Cast<UNMGameInstance>(GetGameInstance());
	return GI ? GI->Setup : LocalSetup;
}

void UNMStorySubsystem::Broadcast(const TArray<FNMStoryEventInfo>& Events)
{
	bool bWrite = false;
	for (const FNMStoryEventInfo& I : Events)
	{
		UE_LOG(LogNMStory, Log, TEXT("NMSTORY event %s chapter %d scene %d value %d (0x%X) %s"), *StaticEnum<ENMStoryEvent>()->GetNameStringByValue(int64(I.Event)),
			I.Chapter, I.Scene, I.Value, I.Value, *I.Text);
		// what NM writes to the cartridge at once: an unlock, the Save button and a title win
		bWrite |= I.Event == ENMStoryEvent::Unlocked || I.Event == ENMStoryEvent::StorySaved;
		OnStoryEventNative.Broadcast(I);
		OnStoryEvent.Broadcast(I);
	}
	if (bWrite)
	{
		WriteSave();
	}
}

void UNMStorySubsystem::WriteSave()
{
	if (UNMGameInstance* GI = Cast<UNMGameInstance>(GetGameInstance()))
	{
		GI->WriteSave();
	}
}

void UNMStorySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	RegisterConsole();
	PostLoadHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UNMStorySubsystem::OnPostLoadMap);
}

void UNMStorySubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadHandle);
	for (IConsoleObject* C : ConsoleObjects)
	{
		IConsoleManager::Get().UnregisterConsoleObject(C);
	}
	ConsoleObjects.Reset();
	Super::Deinitialize();
}

bool UNMStorySubsystem::IsRowLocked() const
{
	const UNMGameInstance* GI = Cast<UNMGameInstance>(GetGameInstance());
	const UNMSaveGame* S = GI ? const_cast<UNMGameInstance*>(GI)->GetSave() : nullptr;
	if (!S)
	{
		return false;
	}
	for (int32 T = 0; T < UNMSaveGame::NumTitles; ++T)
	{
		const int32 W = S->TitleBusy(T);
		if (W == 0 || (W & 2) != 0)
		{
			return false;
		}
	}
	return !IsGbcRowShown();
}

int32 UNMStorySubsystem::EnterMode()
{
	return Run([this](FNMStoryEngine& E)
	{
		if (E.LoadRecord() == 0)
		{
			BB.ScreenState = NMStoryState::Chapter;
			return 0x16;
		}
		BB.ScreenState = NMStoryState::Resume;
		E.Events.Add(FNMStoryEventInfo::Make(ENMStoryEvent::StoryResumed, BB.Record.Chapter, 0, BB.Title));
		return Proceed(E);
	});
}

int32 UNMStorySubsystem::Completion(int32 Title) const
{
	return const_cast<UNMStorySubsystem*>(this)->Run([Title](FNMStoryEngine& E) { return E.Completion(Title); });
}

void UNMStorySubsystem::SelectTitle(int32 Title)
{
	SelectedTitle = FMath::Clamp(Title, 0, 7);
	MatchSetup().Belt = -1;
}

int32 UNMStorySubsystem::StartStory(const FString& PlayerRow, int32 PlayerCostume, const FString& PartnerRow, int32 PartnerCostume)
{
	return Run([&](FNMStoryEngine& E)
	{
		FNMStoryCast P0, P1;
		P0.Row = PlayerRow;
		P0.Costume = PlayerCostume & 3;
		P1.Row = PartnerRow;
		P1.Costume = PartnerCostume & 3;
		E.StartStory(SelectedTitle, P0, P1);
		SetState(E, NMStoryState::Chapter);
		E.Events.Add(FNMStoryEventInfo::Make(ENMStoryEvent::ChapterEntered, BB.Record.Chapter, 0, BB.Stage));
		return 0x17;
	});
}

void UNMStorySubsystem::SetState(FNMStoryEngine& E, int32 State)
{
	BB.ScreenState = State;
	BB.bSaveHidden = false;
	E.Events.Add(FNMStoryEventInfo::Make(ENMStoryEvent::StateChanged, BB.Record.Chapter, 0, State));
}

int32 UNMStorySubsystem::Proceed(FNMStoryEngine& E)
{
	int32 Next = BB.ScreenState;
	switch (BB.ScreenState)
	{
	case NMStoryState::MatchSetup:
		BB.ScreenState = NMStoryState::Match;
		if (E.MatchPlayed())
		{
			E.SetUpMatch();
			LogState(TEXT("match set up"));
			return 0x15;
		}
		E.Events.Add(FNMStoryEventInfo::Make(ENMStoryEvent::MatchSkipped, BB.Record.Chapter, 0, BB.Choice));
		E.Setup.Decision = 0;
		Next = E.AfterMatch();
		break;
	case NMStoryState::Resume:
		Next = NMStoryState::Resume;
		E.EnterChapter(BB.Record.Chapter);
		break;
	case NMStoryState::Match:
		Next = NMStoryState::Chapter;
		if (E.Setup.Decision != 0)
		{
			Next = E.AfterMatch();
		}
		break;
	case NMStoryState::Advance:
		Next = E.Advance();
		if (Next == NMStoryState::TitleWon && BB.Title >= 7)
		{
			return 0x1A;
		}
		break;
	default:
		break;
	}
	SetState(E, Next);
	return 0x17;
}

int32 UNMStorySubsystem::PressButton(int32 Item)
{
	return Run([this, Item](FNMStoryEngine& E)
	{
		switch (BB.ScreenState)
		{
		case NMStoryState::Resume:
			if (Item != 0)
			{
				BB.Cursor = 1;
				SetState(E, NMStoryState::Overwrite);
				return 0x17;
			}
			SetState(E, NMStoryState::Chapter);
			BB.bSaveHidden = true;
			E.Events.Add(FNMStoryEventInfo::Make(ENMStoryEvent::ChapterEntered, BB.Record.Chapter, 0, BB.Stage));
			return 0x17;
		case NMStoryState::Overwrite:
			if (BB.Cursor != 0)
			{
				SetState(E, NMStoryState::Resume);
				return 0x17;
			}
			return 0x16;
		case NMStoryState::Chapter:
			if (Item != 0)
			{
				E.SaveRecord();
				BB.bSaveHidden = true;
				return 0x17;
			}
			BB.ScreenState = NMStoryState::Scene;
			BB.Retries = 0;
			if (const UNMStoryChapterNode* Ch = E.CurrentChapter())
			{
				BB.PendingScene = Ch->PreScene ? Ch->PreScene->Number : 0;
			}
			E.CastScene(BB.PendingScene);
			return 0x17;
		case NMStoryState::Retry:
			if (BB.Cursor != 0)
			{
				E.Events.Add(FNMStoryEventInfo::Make(ENMStoryEvent::GameOver, BB.Record.Chapter, 0, 0));
				return 0x2A;
			}
			BB.ScreenState = NMStoryState::MatchSetup;
			BB.Retries += 1;
			E.Events.Add(FNMStoryEventInfo::Make(ENMStoryEvent::Retry, BB.Record.Chapter, 0, BB.Retries));
			return Proceed(E);
		case NMStoryState::PrizeDone:
			if (BB.PendingScene == 0)
			{
				BB.ScreenState = NMStoryState::Advance;
				return Proceed(E);
			}
			E.CastScene(BB.PendingScene);
			return 0x17;
		case NMStoryState::GameOver:
			E.Events.Add(FNMStoryEventInfo::Make(ENMStoryEvent::GameOver, BB.Record.Chapter, 0, 0));
			return 0x2A;
		default:
			return 0x17;
		}
	});
}

void UNMStorySubsystem::ToggleCursor()
{
	if (BB.ScreenState == NMStoryState::Overwrite || BB.ScreenState == NMStoryState::Retry)
	{
		BB.Cursor ^= 1;
	}
}

int32 UNMStorySubsystem::AnswerOverwrite(bool bYes)
{
	if (BB.ScreenState != NMStoryState::Overwrite)
	{
		return 0x17;
	}
	BB.Cursor = bYes ? 0 : 1;
	return PressButton(0);
}

int32 UNMStorySubsystem::AnswerRetry(bool bYes)
{
	if (BB.ScreenState != NMStoryState::Retry)
	{
		return 0x17;
	}
	BB.Cursor = bYes ? 0 : 1;
	return PressButton(0);
}

bool UNMStorySubsystem::StepCount(bool bA, bool& bSound)
{
	bSound = false;
	if (BB.ScreenState != NMStoryState::Prize && BB.ScreenState != NMStoryState::TitleWon)
	{
		return true;
	}
	return Run([this, bA, &bSound](FNMStoryEngine& E)
	{
		const bool bDone = E.StepCount(bA, bSound);
		if (bDone && BB.ScreenState == NMStoryState::Prize)
		{
			E.Events.Add(FNMStoryEventInfo::Make(ENMStoryEvent::PrizeCounted, BB.Record.Chapter, 0, BB.Gain));
			SetState(E, NMStoryState::PrizeDone);
		}
		return bDone;
	});
}

void UNMStorySubsystem::GameOverDone()
{
	// Game Over: nothing saved since the last Save
	BB.ScreenState = NMStoryState::Chapter;
}

FNMStoryScreen UNMStorySubsystem::GetScreen() const
{
	FNMStoryScreen S;
	S.State = BB.ScreenState;
	S.Layout = 3;
	const UNMStoryDatabase* Data = UNMStoryDatabase::Get();
	if (const UNMStoryScreenData* Screen = UNMStoryScreenData::Get())
	{
		if (const FNMStoryScreenStateInfo* St = Screen->FindState(BB.ScreenState))
		{
			const int32 L = Screen->LayoutIndex(St->Layout);
			S.Layout = L >= 0 ? L : 3;
			S.Item9 = UNMStoryScreenData::ButtonId(St->Button1);
			S.Item10 = BB.bSaveHidden ? 0 : UNMStoryScreenData::ButtonId(St->Button2);
		}
	}
	S.Music = BB.ScreenState == NMStoryState::Resume ? 0xF : 8;
	S.Cursor = BB.Cursor;
	S.Title = BB.Title;
	S.Chapter = BB.Record.Chapter;
	S.Stage = BB.Stage;
	S.Earnings = BB.Record.Earnings;
	S.DisplayStart = BB.DisplayStart;
	S.Gain = BB.Gain;
	S.PlayerRow = BB.Cast(0).Row;
	S.PartnerRow = BB.Title == 1 ? BB.Cast(1).Row : FString();
	if (const UNMStoryChapterNode* Ch = Data ? Data->FindChapter(BB.Record.Chapter) : nullptr)
	{
		S.ContinuesLeft = Ch->Match.Continues - BB.Retries;
		S.ChapterTitle = Ch->Title;
		S.Description = Ch->Description;
	}
	return S;
}

void UNMStorySubsystem::SetChoice(int32 Choice)
{
	BB.Choice = Choice & 0xFF;
	FNMStoryEventInfo I;
	I.Event = ENMStoryEvent::ChoiceMade;
	I.Chapter = BB.Record.Chapter;
	I.Scene = BB.Scene;
	I.Value = BB.Choice;
	Broadcast({ I });
}

void UNMStorySubsystem::SceneSetRival(int32 Operand)
{
	Run([Operand](FNMStoryEngine& E) { E.SceneSetRival(Operand); });
}

void UNMStorySubsystem::SceneSetParticipant(int32 N, int32 CastSlot)
{
	Run([N, CastSlot](FNMStoryEngine& E) { E.SceneSetParticipant(N, CastSlot); });
}

void UNMStorySubsystem::SceneMoney(int32 Operand)
{
	Run([Operand](FNMStoryEngine& E) { E.SceneMoney(Operand); });
}

bool UNMStorySubsystem::StepSceneMoney(bool bA)
{
	return Run([bA](FNMStoryEngine& E) { return E.StepSceneMoney(bA); });
}

int32 UNMStorySubsystem::SceneEnded()
{
	return Run([this](FNMStoryEngine& E)
	{
		E.Events.Add(FNMStoryEventInfo::Make(ENMStoryEvent::SceneEnded, BB.Record.Chapter, BB.Scene, BB.Scene));
		if (BB.ScreenState == NMStoryState::Scene)
		{
			BB.ScreenState = NMStoryState::MatchSetup;
		}
		else if (BB.ScreenState == NMStoryState::PrizeDone)
		{
			BB.ScreenState = NMStoryState::Advance;
		}
		return Proceed(E);
	});
}

int32 UNMStorySubsystem::MatchEnded()
{
	return Run([this](FNMStoryEngine& E)
	{
		E.Events.Add(FNMStoryEventInfo::Make(ENMStoryEvent::MatchEnded, BB.Record.Chapter, 0, E.Setup.Decision));
		BB.ScreenState = NMStoryState::Match;
		const int32 Screen = Proceed(E);
		LogState(TEXT("after the match"));
		return Screen;
	});
}

FString UNMStorySubsystem::GetValue(FName Key) const
{
	FString V;
	BB.GetValue(Key, V);
	return V;
}

bool UNMStorySubsystem::SetValue(FName Key, const FString& Value)
{
	if (UNMGameInstance* GI = Cast<UNMGameInstance>(GetGameInstance()))
	{
		BB.Save = GI->GetSave();
	}
	return BB.SetValue(Key, Value);
}

int32 UNMStorySubsystem::PreviewBranch(int32 Chapter, const FNMMatchSetup& Result) const
{
	FNMStoryBlackboard Copy = BB;
	FNMMatchSetup SetupCopy = Result;
	FNMStoryRandom R = Rand;
	FNMStoryEngine E(UNMStoryDatabase::Get(), Copy, SetupCopy, R);
	E.EnterChapter(Chapter);
	const int32 I = E.SelectBranch();
	const UNMStoryChapterNode* Ch = E.CurrentChapter();
	return Ch && Ch->Outcomes.IsValidIndex(I) ? I + 1 : 0;
}
