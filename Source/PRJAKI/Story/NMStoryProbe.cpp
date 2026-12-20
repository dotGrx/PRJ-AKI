// Championship's dev boots: -NMStoryChapter=<n> [-NMStoryPlayer= -NMStoryRival= -NMStoryChoice= -NMStoryExit]; console NMStory.*

#include "Story/NMStorySubsystem.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

bool UNMStorySubsystem::BootChapter(int32 Chapter, const FString& PlayerRow, const FString& PartnerRow, const FString& RivalText, int32 Choice)
{
	const UNMStoryDatabase* Data = UNMStoryDatabase::Get();
	const UNMStoryChapterNode* Ch = Data ? Data->FindChapter(Chapter) : nullptr;
	if (!Ch)
	{
		UE_LOG(LogNMStory, Error, TEXT("NMSTORY boot: no chapter %d (is the story data, /Game/NoMercy/Story, imported? PRJAKI_ONLY=story)"), Chapter);
		return false;
	}
	SelectedTitle = Data->TitleOf(Chapter);
	StartStory(PlayerRow.IsEmpty() ? FString(TEXT("TheRock")) : PlayerRow, 0, PartnerRow, 0);
	const int32 Screen = Run([&](FNMStoryEngine& E)
	{
		if (!RivalText.IsEmpty())
		{
			FNMStoryCast R;
			if (FNMStoryBlackboard::CastFromText(RivalText, R))
			{
				BB.Cast(2) = R;
			}
			else
			{
				UE_LOG(LogNMStory, Warning, TEXT("NMSTORY boot: rival '%s' not read"), *RivalText);
			}
		}
		E.EnterChapter(Chapter);
		int32 Stage = 0;
		BB.Stage = FParse::Value(FCommandLine::Get(), TEXT("NMStoryStage="), Stage) && Stage > 0 ? Stage : (Data->TitleStageOf(Chapter) & 0xF) + 1;
		BB.Choice = Choice;
		BB.Retries = 0;
		if (bBootScreenOnly)
		{
			BB.ScreenState = NMStoryState::Chapter;
			return 0x17;
		}
		BB.ScreenState = NMStoryState::MatchSetup;
		return Proceed(E);
	});
	ProbeChapter = Screen == 0x15 ? Chapter : 0;
	UE_LOG(LogNMStory, Log, TEXT("NMSTORY boot chapter %d (%s): title %d, stage %d, choice %d -> screen 0x%X%s"), Chapter, *Ch->Title.ToString(), BB.Title,
		BB.Stage, BB.Choice, Screen, Screen == 0x15 ? TEXT(" (the match is set up)") : TEXT(" (no match: the branch is taken)"));
	if (Screen != 0x15)
	{
		LogState(TEXT("no match"));
		if (bProbeExit)
		{
			FPlatformMisc::RequestExit(false, TEXT("NMStoryExit"));
		}
	}
	return true;
}

void UNMStorySubsystem::LogState(const TCHAR* Why) const
{
	const FNMMatchSetup& S = MatchSetup();
	UE_LOG(LogNMStory, Log, TEXT("NMSTORY state (%s): chapter %d title %d stage %d screen %d choice %d retries %d earnings %d next %d scene %d gain %d"), Why,
		BB.Record.Chapter, BB.Title, BB.Stage, BB.ScreenState, BB.Choice, BB.Retries, BB.Record.Earnings, BB.NextChapter, BB.PendingScene, BB.Gain);
	UE_LOG(LogNMStory, Log, TEXT("NMSTORY cast: player %s partner %s rival %s rival's partner %s previous %s"), *FNMStoryBlackboard::CastToText(BB.Cast(0)),
		*FNMStoryBlackboard::CastToText(BB.Cast(1)), *FNMStoryBlackboard::CastToText(BB.Cast(2)), *FNMStoryBlackboard::CastToText(BB.Cast(3)),
		*FNMStoryBlackboard::CastToText(BB.Cast(4)));
	UE_LOG(LogNMStory, Log, TEXT("NMSTORY match: kind 0x%X entrants %d belt %d arena %d venue %d rule bits %d"), BB.KindWord, BB.EntrantCount, BB.BeltOnLine,
		BB.Arena, BB.Venue, BB.RuleBits);
	for (int32 K = 0; K < 4; ++K)
	{
		const FNMStoryMatchSlot& M = BB.Slots[K];
		const FNMBodyCondition& C = M.Start;
		UE_LOG(LogNMStory, Log, TEXT("NMSTORY slot %d: id 0x%X type %d ctrl %d cpu %d start {%d %d %d %d %d %d} belt+1 %d gate 0x%X | port row '%s' id %d costume %d ctrl %d"),
			K, M.Id, M.Type, M.Controller, M.CpuLevel, C.Bytes[0], C.Bytes[1], C.Bytes[2], C.Bytes[3], C.Bytes[4], C.Bytes[5], BB.BeltCarried[K], BB.RunInGate[K],
			*S.Row[K], S.WrestlerId[K], S.Costume[K], S.Controller[K]);
	}
	UE_LOG(LogNMStory, Log, TEXT("NMSTORY setup: active %d chapter %d flags 0x%X belt %d arena %d start venue %d doors %d interference %d run-in rule %d cpu %d entrances %d entrants %d ref '%s' rules %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X"),
		S.bActive, S.StoryChapter, S.MatchFlags, S.Belt, S.Arena, S.StartVenue, S.bDoorsClosed, S.bStoryInterference, S.bRunInRule, S.CpuLevel, S.Entrances,
		S.EntrantCount, *S.RefRow, S.Rules[0], S.Rules[1], S.Rules[2], S.Rules[3], S.Rules[4], S.Rules[5], S.Rules[6], S.Rules[7], S.Rules[8], S.Rules[9],
		S.Rules[10], S.Rules[11]);
	UE_LOG(LogNMStory, Log, TEXT("NMSTORY result: decision 0x%X minutes %d facts %d venue %d bits 0x%X"), S.Decision, S.ResultMinutes, S.Facts.bValid,
		S.Facts.EndVenue, S.Facts.EndBits);
}

void UNMStorySubsystem::OnPostLoadMap(UWorld* World)
{
	if (ProbeChapter == 0 || !World || !World->GetName().Contains(TEXT("FrontEnd")))
	{
		return;
	}
	const FNMMatchSetup& S = MatchSetup();
	if (S.StoryChapter != ProbeChapter)
	{
		return;
	}
	const int32 Chapter = ProbeChapter;
	ProbeChapter = 0;
	UE_LOG(LogNMStory, Log, TEXT("NMSTORY probe: chapter %d's match left with decision 0x%X at %d:%02d"), Chapter, S.Decision, S.ResultMinutes, S.ResultSeconds);
	const int32 Screen = MatchEnded();
	UE_LOG(LogNMStory, Log, TEXT("NMSTORY probe: chapter %d -> state %d, next chapter %d, screen 0x%X"), Chapter, BB.ScreenState, BB.NextChapter, Screen);
	if (bProbeExit)
	{
		FPlatformMisc::RequestExit(false, TEXT("NMStoryExit"));
	}
}

void UNMStorySubsystem::RegisterConsole()
{
	IConsoleManager& CM = IConsoleManager::Get();
	TWeakObjectPtr<UNMStorySubsystem> Weak(this);
	auto Add = [&](const TCHAR* Name, const TCHAR* Help, TFunction<void(const TArray<FString>&)> Fn)
	{
		if (!CM.FindConsoleObject(Name))
		{
			ConsoleObjects.Add(CM.RegisterConsoleCommand(Name, Help, FConsoleCommandWithArgsDelegate::CreateLambda([Weak, Fn](const TArray<FString>& Args)
			{
				if (Weak.IsValid())
				{
					Fn(Args);
				}
			})));
		}
	};
	Add(TEXT("NMStory.Boot"), TEXT("NMStory.Boot <chapter> [player row] [rival] [choice]: set the chapter's match up (Docs/PRJAKI_Championship.md 4)"),
		[Weak](const TArray<FString>& A)
		{
			if (A.Num() >= 1)
			{
				Weak->BootChapter(FCString::Atoi(*A[0]), A.Num() > 1 ? A[1] : FString(), FString(), A.Num() > 2 ? A[2] : FString(), A.Num() > 3 ? FCString::Atoi(*A[3]) : 0);
			}
		});
	Add(TEXT("NMStory.Result"), TEXT("NMStory.Result <decision hex> [minutes] [end venue] [end bits hex] [choice]: run the chapter's branch on this result"),
		[Weak](const TArray<FString>& A)
		{
			FNMMatchSetup& S = Weak->MatchSetup();
			S.Decision = A.Num() > 0 ? int32(FParse::HexNumber(*A[0])) : 0;
			S.ResultMinutes = A.Num() > 1 ? FCString::Atoi(*A[1]) : 0;
			S.Facts.bValid = A.Num() > 2;
			S.Facts.EndVenue = A.Num() > 2 ? FCString::Atoi(*A[2]) : -1;
			S.Facts.EndBits = A.Num() > 3 ? int32(FParse::HexNumber(*A[3])) : 0;
			if (A.Num() > 4)
			{
				Weak->GetBlackboard().Choice = FCString::Atoi(*A[4]);
			}
			Weak->MatchEnded();
		});
	Add(TEXT("NMStory.Get"), TEXT("NMStory.Get <key>"), [Weak](const TArray<FString>& A)
		{
			if (A.Num() >= 1)
			{
				UE_LOG(LogNMStory, Log, TEXT("NMSTORY %s = %s"), *A[0], *Weak->GetValue(FName(*A[0])));
			}
		});
	Add(TEXT("NMStory.Set"), TEXT("NMStory.Set <key> <value>"), [Weak](const TArray<FString>& A)
		{
			if (A.Num() >= 2)
			{
				TArray<FString> Rest = A;
				Rest.RemoveAt(0);
				const bool bOk = Weak->SetValue(FName(*A[0]), FString::Join(Rest, TEXT(" ")));
				UE_LOG(LogNMStory, Log, TEXT("NMSTORY set %s: %s"), *A[0], bOk ? TEXT("ok") : TEXT("not read"));
			}
		});
	Add(TEXT("NMStory.Keys"), TEXT("NMStory.Keys: every blackboard key and its value"), [Weak](const TArray<FString>&)
		{
			for (const FNMStoryKeyInfo& K : Weak->GetKeys())
			{
				UE_LOG(LogNMStory, Log, TEXT("NMSTORY key %s%s = %s"), *K.Key.ToString(), K.bSaved ? TEXT(" (saved)") : TEXT(""), *Weak->GetValue(K.Key));
			}
		});
	Add(TEXT("NMStory.Dump"), TEXT("NMStory.Dump: the story's state and the match set-up"), [Weak](const TArray<FString>&) { Weak->LogState(TEXT("dump")); });
	Add(TEXT("NMStory.Enter"), TEXT("NMStory.Enter: EnterMode (the Single Play row's action)"), [Weak](const TArray<FString>&)
		{
			UE_LOG(LogNMStory, Log, TEXT("NMSTORY enter -> screen 0x%X"), Weak->EnterMode());
		});
	Add(TEXT("NMStory.Start"), TEXT("NMStory.Start <title> <player row> [partner row]: SelectTitle + StartStory"), [Weak](const TArray<FString>& A)
		{
			if (A.Num() >= 2)
			{
				Weak->SelectTitle(FCString::Atoi(*A[0]));
				Weak->StartStory(A[1], 0, A.Num() > 2 ? A[2] : FString(), 0);
				Weak->LogState(TEXT("started"));
			}
		});
	Add(TEXT("NMStory.Press"), TEXT("NMStory.Press <item 0 / 1>: A on a story screen button"), [Weak](const TArray<FString>& A)
		{
			const int32 S = Weak->PressButton(A.Num() ? FCString::Atoi(*A[0]) : 0);
			UE_LOG(LogNMStory, Log, TEXT("NMSTORY press -> screen 0x%X, state %d"), S, Weak->GetBlackboard().ScreenState);
		});
	Add(TEXT("NMStory.Answer"), TEXT("NMStory.Answer <1 yes / 0 no>: the overwrite or retry prompt"), [Weak](const TArray<FString>& A)
		{
			const bool bYes = A.Num() && FCString::Atoi(*A[0]) != 0;
			const int32 S = Weak->GetBlackboard().ScreenState == NMStoryState::Retry ? Weak->AnswerRetry(bYes) : Weak->AnswerOverwrite(bYes);
			UE_LOG(LogNMStory, Log, TEXT("NMSTORY answer %d -> screen 0x%X, state %d"), bYes, S, Weak->GetBlackboard().ScreenState);
		});
	Add(TEXT("NMStory.Count"), TEXT("NMStory.Count: the prize / title-won count run to its end (an update at a time, no A)"), [Weak](const TArray<FString>&)
		{
			int32 Updates = 0, Sounds = 0;
			bool bSound = false;
			while (!Weak->StepCount(false, bSound) && Updates < 100000)
			{
				++Updates;
				Sounds += bSound ? 1 : 0;
			}
			UE_LOG(LogNMStory, Log, TEXT("NMSTORY count: %d updates, %d sounds -> state %d, WF$ %d"), Updates, Sounds, Weak->GetBlackboard().ScreenState,
				Weak->GetBlackboard().Record.Earnings);
		});
	Add(TEXT("NMStory.SceneEnd"), TEXT("NMStory.SceneEnd [choice]: the scene's choice (if given), then its end"), [Weak](const TArray<FString>& A)
		{
			if (A.Num())
			{
				Weak->SetChoice(FCString::Atoi(*A[0]));
			}
			const int32 S = Weak->SceneEnded();
			UE_LOG(LogNMStory, Log, TEXT("NMSTORY scene end -> screen 0x%X, state %d"), S, Weak->GetBlackboard().ScreenState);
		});

	int32 Chapter = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMStoryChapter="), Chapter) && Chapter > 0)
	{
		uint32 Seed = 0;
		if (FParse::Value(FCommandLine::Get(), TEXT("NMStoryRandSeed="), Seed) || FParse::Value(FCommandLine::Get(), TEXT("NMRandSeed="), Seed))
		{
			Rand.Seed(Seed);
		}
		FString Player, Partner, Rival;
		int32 Choice = 0;
		FParse::Value(FCommandLine::Get(), TEXT("NMStoryPlayer="), Player);
		FParse::Value(FCommandLine::Get(), TEXT("NMStoryPartner="), Partner);
		FParse::Value(FCommandLine::Get(), TEXT("NMStoryRival="), Rival);
		FParse::Value(FCommandLine::Get(), TEXT("NMStoryChoice="), Choice);
		bProbeExit = FParse::Param(FCommandLine::Get(), TEXT("NMStoryExit"));
		BootChapter(Chapter, Player, Partner, Rival, Choice);
	}
}
