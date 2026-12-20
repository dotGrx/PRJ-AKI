
#include "NMStoryViewerModel.h"

#include "Core/NMData.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformProcess.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Story/NMStorySubsystem.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "UObject/Package.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY(LogNMStoryViewer);

namespace
{
	FString MeaningOf(const UNMStoryOutcomeNode& O, uint32 Bits)
	{
		TArray<FString> Parts;
		for (const UNMStoryCondition* C : O.Conditions)
		{
			if (C && (C->Word() & Bits) != 0)
			{
				Parts.Add(C->Describe());
			}
		}
		return Parts.Num() ? FString::Join(Parts, TEXT(" / ")) : FString::Printf(TEXT("bits 0x%X"), Bits);
	}
}

FNMStoryViewerModel::FNMStoryViewerModel()
{
	// A bare UGameInstance, not the game's UNMGameInstance, so the subsystem never takes the game's save and cannot write one.
	Host = NewObject<UGameInstance>(GetTransientPackage(), UGameInstance::StaticClass(), NAME_None, RF_Transient);
	StoryObj = NewObject<UNMStorySubsystem>(Host, UNMStorySubsystem::StaticClass(), NAME_None, RF_Transient);
	EventHandle = StoryObj->OnStoryEventNative.AddRaw(this, &FNMStoryViewerModel::OnStoryEvent);
	Reset();
}

FNMStoryViewerModel::~FNMStoryViewerModel()
{
	if (StoryObj && UObjectInitialized() && !IsEngineExitRequested())
	{
		StoryObj->OnStoryEventNative.Remove(EventHandle);
	}
}

void FNMStoryViewerModel::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(Host);
	Collector.AddReferencedObject(StoryObj);
	Collector.AddReferencedObject(SaveObj);
}

const UNMStoryDatabase* FNMStoryViewerModel::Data() const
{
	return UNMStoryDatabase::Get();
}

FNMStoryBlackboard& FNMStoryViewerModel::BB() const
{
	return StoryObj->GetBlackboard();
}

FString FNMStoryViewerModel::NameOf(int32 Id) const
{
	const FString Row = NMStoryRoster::RowOfId(Id & 0xFFF);
	return Row.IsEmpty() ? FString::Printf(TEXT("0x%03X"), Id & 0xFFF) : Row;
}

FString FNMStoryViewerModel::WhoText(const FNMStoryCast& C)
{
	return FNMStoryBlackboard::CastToText(C);
}

void FNMStoryViewerModel::OnStoryEvent(const FNMStoryEventInfo& Info)
{
	EventLog.Add(FString::Printf(TEXT("%s: chapter %d scene %d value %d (0x%X) %s"), *StaticEnum<ENMStoryEvent>()->GetNameStringByValue(int64(Info.Event)), Info.Chapter,
		Info.Scene, Info.Value, Info.Value, *Info.Text));
	if (EventLog.Num() > 400)
	{
		EventLog.RemoveAt(0, EventLog.Num() - 400);
	}
}

void FNMStoryViewerModel::Reset()
{
	SaveObj = NewObject<UNMSaveGame>(GetTransientPackage(), UNMSaveGame::StaticClass(), NAME_None, RF_Transient);
	SaveObj->Normalize();
	BB() = FNMStoryBlackboard();
	BB().Save = SaveObj;
	StorySource = TEXT("a new blackboard (a new save's globals)");
	EventLog.Add(TEXT("(viewer) the blackboard reset"));
	Changed();
}

bool FNMStoryViewerModel::LoadFromSlot(const FString& Slot, FString& OutMessage)
{
	// Read only: the copy the viewer works on is a transient object nothing writes out.
	if (!UGameplayStatics::DoesSaveGameExist(Slot, 0))
	{
		OutMessage = FString::Printf(TEXT("no save slot '%s' (Saved/SaveGames/%s.sav)"), *Slot, *Slot);
		return false;
	}
	const UNMSaveGame* Loaded = Cast<UNMSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
	if (!Loaded)
	{
		OutMessage = FString::Printf(TEXT("the save slot '%s' could not be read as PRJ AKI's save"), *Slot);
		return false;
	}
	SaveObj = DuplicateObject<UNMSaveGame>(Loaded, GetTransientPackage());
	SaveObj->SetFlags(RF_Transient);
	SaveObj->Normalize();
	BB() = FNMStoryBlackboard();
	BB().Save = SaveObj;
	const int32 Screen = StoryObj->EnterMode();
	OutMessage = Screen == 0x16 ? FString::Printf(TEXT("'%s' read (read only): no story in its record (EnterMode -> screen 0x16); its globals are loaded"), *Slot)
		: FString::Printf(TEXT("'%s' read (read only): the story at chapter %d, stage %d (EnterMode -> screen 0x%X, state %d)"), *Slot, BB().Record.Chapter, BB().Stage,
			Screen, BB().ScreenState);
	StorySource = FString::Printf(TEXT("save slot %s (read only)"), *Slot);
	UE_LOG(LogNMStoryViewer, Display, TEXT("NMSTORYVIEW load: %s"), *OutMessage);
	Changed();
	return true;
}

bool FNMStoryViewerModel::SetFromChapter(int32 Chapter, FString& OutMessage)
{
	const UNMStoryDatabase* D = Data();
	if (!D || !D->FindChapter(Chapter))
	{
		OutMessage = FString::Printf(TEXT("no chapter %d"), Chapter);
		return false;
	}
	BB().Save = SaveObj;
	const bool bOk = StoryObj->BootChapter(Chapter, PlayerRow, PartnerRow, RivalText, BootChoice);
	const FNMStoryBlackboard& B = BB();
	OutMessage = FString::Printf(TEXT("chapter %d set (BootChapter: player %s, partner %s, rival %s, choice %d): state %d, kind 0x%X, %d entrants%s"), Chapter,
		*WhoText(B.Cast(0)), *WhoText(B.Cast(1)), *WhoText(B.Cast(2)), B.Choice, B.ScreenState, B.KindWord, B.EntrantCount,
		B.ScreenState == NMStoryState::Match ? TEXT(", the match set up") : *FString::Printf(TEXT(", no match: the branch taken (next %d)"), B.NextChapter));
	StorySource = FString::Printf(TEXT("chapter %d from a story start (BootChapter)"), Chapter);
	Changed();
	return bOk;
}

FNMStoryBranchPreview FNMStoryViewerModel::Preview(int32 Chapter) const
{
	FNMStoryBranchPreview P;
	P.Chapter = Chapter;
	const UNMStoryDatabase* D = Data();
	const UNMStoryChapterNode* Ch = D ? D->FindChapter(Chapter) : nullptr;
	if (!Ch)
	{
		return P;
	}
	P.PreviewRow = StoryObj->PreviewBranch(Chapter, Result);
	// The walk behind the preview, on the same inputs: a failing test ends the row; the default row is taken.
	FNMStoryBlackboard Copy = BB();
	FNMMatchSetup Setup = Result;
	FNMStoryRandom Rand;
	Rand.Seed(RandomSeed);
	FNMStoryEngine E(D, Copy, Setup, Rand);
	E.EnterChapter(Chapter);
	P.View = E.View();
	const FNMStoryMatchView& V = P.View;
	P.ResultCode = NMStoryConditions::ResultCode(V);
	P.PlayerResult = NMStoryConditions::PlayerResult(P.ResultCode, V);
	P.RivalResult = NMStoryConditions::RivalResult(P.ResultCode, V);
	P.Placing = V.Entrants;
	for (int32 K = 0; K < 4; ++K)
	{
		P.Placing -= V.Eliminations[K];
	}
	P.Placing += (V.Decision & 1) == 0 ? 1 : 0;
	bool bDone = false;
	for (int32 I = 0; I < Ch->Outcomes.Num(); ++I)
	{
		if (!Ch->Outcomes[I])
		{
			continue;
		}
		const UNMStoryOutcomeNode& B = *Ch->Outcomes[I];
		FNMStoryRowTrace T;
		T.Index = I;
		T.Row = I + 1;
		T.bDefault = B.IsOtherwise();
		const uint32 Word = B.Word();
		for (int32 G = 0; G < 32 && !T.bDefault; ++G)
		{
			const uint32 Mask = G < 5 ? NMStoryConditions::GroupMasks[G] : G < 0x14 ? 0u : 1u << G;
			if ((Word & Mask) == 0)
			{
				continue;
			}
			FNMStoryCondTrace C;
			C.Group = G;
			C.Value = Word & Mask;
			C.Meaning = MeaningOf(B, C.Value);
			T.Conds.Add(C);
		}
		T.bNothingTested = !T.bDefault && T.Conds.Num() == 0;
		if (!bDone)
		{
			T.bReached = true;
			if (T.bDefault)
			{
				T.bTaken = true;
			}
			else
			{
				int32 Answer = 0;
				bool bFailed = false;
				for (FNMStoryCondTrace& C : T.Conds)
				{
					if (bFailed)
					{
						continue;
					}
					Answer = C.Group == 2 ? NMStoryConditions::TestPlacing(Word & 0x70, V)
						: C.Group == 3 ? NMStoryConditions::TestHits(Word & 0xF00, V)
						: NMStoryConditions::TestGroup(C.Value, P.ResultCode, V);
					C.Answer = Answer;
					bFailed = Answer == 1;
				}
				T.bTaken = !bFailed && Answer < 0;
			}
			if (T.bTaken)
			{
				bDone = true;
				P.WalkRow = T.Row;
			}
		}
		P.Rows.Add(T);
	}
	return P;
}

TArray<FNMStoryChapterScene> FNMStoryViewerModel::ScenesOf(int32 Chapter) const
{
	TArray<FNMStoryChapterScene> Out;
	const UNMStoryDatabase* D = Data();
	const UNMStoryChapterNode* Ch = D ? D->FindChapter(Chapter) : nullptr;
	if (!Ch)
	{
		return Out;
	}
	if (Ch->PreScene)
	{
		FNMStoryChapterScene U;
		U.Scene = Ch->PreScene->Number;
		Out.Add(U);
	}
	for (int32 I = 0; I < Ch->Outcomes.Num(); ++I)
	{
		const UNMStoryOutcomeNode* B = Ch->Outcomes[I];
		if (!B || !B->PostScene)
		{
			continue;
		}
		const int32 Scene = B->PostScene->Number;
		FNMStoryChapterScene* Found = Out.FindByPredicate([Scene](const FNMStoryChapterScene& U) { return U.bPost && U.Scene == Scene; });
		if (!Found)
		{
			Found = &Out.AddDefaulted_GetRef();
			Found->Scene = Scene;
			Found->bPost = true;
		}
		Found->Rows.Add(I + 1);
	}
	return Out;
}

void FNMStoryViewerModel::PrepareScene(FNMStoryBlackboard& B, int32 Chapter, int32 Scene, bool bPost) const
{
	const UNMStoryDatabase* D = Data();
	const UNMStoryChapterNode* Ch = D ? D->FindChapter(Chapter) : nullptr;
	B.Record.Chapter = Chapter;
	B.Title = D ? FMath::Max(D->TitleOf(Chapter), 0) : 0;
	B.Stage = D ? (D->TitleStageOf(Chapter) & 0xF) + 1 : 1;
	if (!bPost)
	{
		B.ScreenState = NMStoryState::Chapter;
		return;
	}
	B.ScreenState = NMStoryState::PrizeDone;
	B.PendingScene = Scene;
	if (Ch)
	{
		for (const UNMStoryOutcomeNode* R : Ch->Outcomes)
		{
			if (R && R->PostScene && R->PostScene->Number == Scene)
			{
				const UNMStoryEndNode* End = Cast<UNMStoryEndNode>(R->Next);
				const UNMStoryChapterNode* Next = Cast<UNMStoryChapterNode>(R->Next);
				B.NextChapter = End ? (End->End == ENMStoryEnd::TitleWon ? 0xFFFF : 0) : Next ? Next->Number : 0;
				break;
			}
		}
	}
}

namespace
{
	void PressContinue(FNMStoryEngine& E)
	{
		FNMStoryBlackboard& B = E.BB;
		if (B.ScreenState == NMStoryState::Chapter)
		{
			B.ScreenState = NMStoryState::Scene;
			B.Retries = 0;
			if (const UNMStoryChapterNode* Ch = E.CurrentChapter())
			{
				B.PendingScene = Ch->PreScene ? Ch->PreScene->Number : 0;
			}
		}
		E.CastScene(B.PendingScene);
	}
}

namespace
{
	FString ShortWhy(const FString& Why)
	{
		return Why.Contains(TEXT("no body")) ? FString(TEXT("no body yet")) : Why;
	}
}

bool FNMStoryViewerModel::HasBody(const FString& Row, FString* OutWhy)
{
	const UNMRosterData* Table = UNMRosterData::Get();
	const UNMWrestlerData* WData = Table && !Row.IsEmpty() ? Table->FindWrestler(Row) : nullptr;
	const bool bBody = WData && WData->Moveset && WData->Attributes.HasBody();
	if (!bBody && OutWhy)
	{
		*OutWhy = WData ? TEXT("stats but no body or moveset yet (Docs/PRJAKI_Championship.md 1, the roster)") : TEXT("not in the port's roster");
	}
	return bBody;
}

TArray<FNMStorySceneSlot> FNMStoryViewerModel::SceneCast(int32 Chapter, int32 Scene, bool bPost) const
{
	TArray<FNMStorySceneSlot> Out;
	const UNMStoryDatabase* D = Data();
	const UNMStoryScene* Entry = D ? D->FindScene(Scene) : nullptr;
	if (!Entry)
	{
		return Out;
	}
	FNMStoryBlackboard Copy = BB();
	FNMMatchSetup Setup;
	FNMStoryRandom Rand;
	Rand.Seed(RandomSeed);
	FNMStoryEngine E(D, Copy, Setup, Rand);
	PrepareScene(Copy, Chapter, Scene, bPost);
	PressContinue(E);
	for (int32 K = 0; K < FMath::Min(Entry->Cast.Num(), 8); ++K)
	{
		FNMStorySceneSlot S;
		S.Slot = K;
		S.Cast = Copy.SceneCast[K];
		S.RowSummary = Entry->Cast[K].Describe();
		S.bRowNamesSomeone = Entry->Cast[K].Code(0, D) != 0;
		S.Belt = K < 4 ? Copy.BeltCarried[K] - 1 : -1;
		S.bActor = K < 4;
		FString Why;
		S.bBody = !S.Cast.IsEmpty() && HasBody(S.Cast.Row, &Why);
		if (S.bActor && !S.Cast.IsEmpty() && !S.bBody)
		{
			S.Message = FString::Printf(TEXT("NMSCENE %d: cast slot %d is %s (id 0x%X type %d): %s - left out of the scene"), Scene, K,
				S.Cast.Row.IsEmpty() ? TEXT("-") : *S.Cast.Row, S.Cast.Id, S.Cast.Costume + 1, *Why);
		}
		Out.Add(S);
	}
	return Out;
}

FString FNMStoryViewerModel::SequencePath(int32 Scene)
{
	const UNMStoryDatabase* D = UNMStoryDatabase::Get();
	const UNMStoryScene* S = D ? D->FindScene(Scene) : nullptr;
	return S ? S->Sequence.ToSoftObjectPath().ToString() : FString();
}

bool FNMStoryViewerModel::SequenceExists(int32 Scene)
{
	const FString Path = SequencePath(Scene);
	return !Path.IsEmpty() && FPackageName::DoesPackageExist(FSoftObjectPath(Path).GetLongPackageName());
}

bool FNMStoryViewerModel::OpenInSequencer(int32 Scene, FString& OutMessage) const
{
	UObject* Seq = SequenceExists(Scene) ? LoadObject<UObject>(nullptr, *SequencePath(Scene)) : nullptr;
	UAssetEditorSubsystem* Editors = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr;
	if (!Seq || !Editors)
	{
		OutMessage = FString::Printf(TEXT("no sequence %s (Scripts/prjaki_story_scenes.py, PRJAKI_ONLY=storyscenes)"), *SequencePath(Scene));
		return false;
	}
	Editors->OpenEditorForAsset(Seq);
	OutMessage = FString::Printf(TEXT("%s opened in Sequencer (the generator remakes it on its next run unless left out with PRJAKI_STORY_ONLY)"), *Seq->GetName());
	return true;
}

TArray<FString> FNMStoryViewerModel::PlayCommands(int32 Chapter, int32 Scene, bool bPost, TArray<FString>* OutSkipped) const
{
	// The game process runs the story's own path to the scene.
	FNMStoryBlackboard Copy = BB();
	PrepareScene(Copy, Chapter, Scene, bPost);
	TArray<FString> Out;
	for (const FNMStoryKeyInfo& K : Copy.Keys())
	{
		FString V;
		Copy.GetValue(K.Key, V);
		V.TrimStartAndEndInline();
		if (V.IsEmpty())
		{
			continue;
		}
		if (V.Contains(TEXT(",")) || V.Contains(TEXT("'")) || V.Contains(TEXT("\"")) || K.Key.ToString().Contains(TEXT(",")))
		{
			if (OutSkipped)
			{
				OutSkipped->Add(FString::Printf(TEXT("%s = %s"), *K.Key.ToString(), *V));
			}
			continue;   // -ExecCmds cuts at commas and rewrites quotes.
		}
		Out.Add(FString::Printf(TEXT("NMStory.Set %s %s"), *K.Key.ToString(), *V));
	}
	Out.Add(TEXT("NMStory.Press 0"));
	return Out;
}

FString FNMStoryViewerModel::PlayArguments(int32 Chapter, int32 Scene, bool bPost, bool bQuitAfter, const FString& Extra) const
{
	const FString Project = FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath());
	FString Args = FString::Printf(TEXT("\"%s\" %s -game -windowed -ResX=1280 -ResY=720 -unattended"), *Project, NMPaths::FrontEndMap);
	if (bQuitAfter)
	{
		Args += TEXT(" -NMStorySceneExit");
	}
	Args += FString::Printf(TEXT(" \"-ExecCmds=%s\""), *FString::Join(PlayCommands(Chapter, Scene, bPost), TEXT(",")));
	if (!Extra.IsEmpty())
	{
		Args += TEXT(" ") + Extra;
	}
	return Args;
}

bool FNMStoryViewerModel::PlayScene(int32 Chapter, int32 Scene, bool bPost, bool bQuitAfter, const FString& Extra, bool bHidden, FString& OutMessage, uint32* OutPid)
{
	if (!SequenceExists(Scene))
	{
		OutMessage = FString::Printf(TEXT("no sequence %s: the scene can't play"), *SequencePath(Scene));
		return false;
	}
	FString Log;
	FString More = Extra;
	if (!FParse::Value(*Extra, TEXT("abslog="), Log))
	{
		Log = FPaths::ConvertRelativePathToFull(FPaths::ProjectLogDir() / TEXT("NMStoryViewerPlay.log"));
		More += FString::Printf(TEXT(" \"-abslog=%s\""), *Log);
	}
	const FString Exe = FPlatformProcess::GenerateApplicationPath(TEXT("UnrealEditor"), FApp::GetBuildConfiguration());
	const FString Args = PlayArguments(Chapter, Scene, bPost, bQuitAfter, More.TrimStartAndEnd());
	TArray<FString> Skipped;
	PlayCommands(Chapter, Scene, bPost, &Skipped);
	uint32 Pid = 0;
	FProcHandle Proc = FPlatformProcess::CreateProc(*Exe, *Args, true, bHidden, bHidden, &Pid, 0, nullptr, nullptr);
	if (!Proc.IsValid())
	{
		OutMessage = FString::Printf(TEXT("could not start %s"), *Exe);
		return false;
	}
	FPlatformProcess::CloseProc(Proc);
	LastPlayLog = Log;
	if (OutPid)
	{
		*OutPid = Pid;
	}
	OutMessage = FString::Printf(TEXT("scene %d of chapter %d (%s) started in a game process (pid %u): the front end, the blackboard set key by key, Continue -> the director -> ?NMScene=%d?NMSceneArena=%d?NMScenePost=%d. Its log: %s%s"),
		Scene, Chapter, bPost ? TEXT("post-match") : TEXT("pre-match"), Pid, Scene, Data() && Data()->FindChapter(Chapter) ? int32(Data()->FindChapter(Chapter)->Match.Arena) : 0, bPost ? 1 : 0,
		*Log, Skipped.Num() ? *FString::Printf(TEXT(" (%d keys could not ride the command line: %s)"), Skipped.Num(), *FString::Join(Skipped, TEXT("; "))) : TEXT(""));
	UE_LOG(LogNMStoryViewer, Display, TEXT("NMSTORYVIEW play: %s"), *OutMessage);
	UE_LOG(LogNMStoryViewer, Display, TEXT("NMSTORYVIEW play command: %s %s"), *Exe, *Args);
	return true;
}

void FNMStoryViewerModel::PlainStory(FNMStoryEngine& E, int32 Chapter) const
{
	const UNMStoryDatabase* D = Data();
	FNMStoryCast P0, P1;
	P0.Row = PlayerRow.IsEmpty() ? FString(TEXT("TheRock")) : PlayerRow;
	P1.Row = PartnerRow;
	E.StartStory(D->TitleOf(Chapter), P0, P1);
	if (!RivalText.IsEmpty())
	{
		FNMStoryCast R;
		if (FNMStoryBlackboard::CastFromText(RivalText, R))
		{
			E.BB.Cast(2) = R;
		}
	}
	E.EnterChapter(Chapter);
	E.BB.Stage = (D->TitleStageOf(Chapter) & 0xF) + 1;
	E.BB.Choice = BootChoice;
	E.BB.Retries = 0;
}

FNMStoryCastCheck FNMStoryViewerModel::CheckSceneCast(FNMStoryEngine& E, int32 Scene) const
{
	FNMStoryCastCheck C;
	const UNMStoryScene* Entry = E.Data ? E.Data->FindScene(Scene) : nullptr;
	for (int32 K = 0; Entry && K < FMath::Min(Entry->Cast.Num(), 4); ++K)
	{
		const FNMStoryCast& W = E.BB.SceneCast[K];
		if (W.IsEmpty())
		{
			if (Entry->Cast[K].Code(0, E.Data) != 0)
			{
				C.bUnresolved = true;
				C.Missing.Add(FString::Printf(TEXT("slot %d (%s): nobody on this story"), K, *Entry->Cast[K].Describe()));
			}
			continue;
		}
		FString Why;
		if (!HasBody(W.Row, &Why))
		{
			C.bAllBodied = false;
			C.Missing.Add(FString::Printf(TEXT("slot %d %s: %s"), K, *NameOf(W.Id), *ShortWhy(Why)));
		}
	}
	return C;
}

FNMStoryPlayable FNMStoryViewerModel::ComputePlayable() const
{
	FNMStoryPlayable P;
	const UNMStoryDatabase* D = Data();
	if (!D || D->Scenes.Num() == 0)
	{
		return P;
	}
	P.Story = FString::Printf(TEXT("a story started for each chapter's title: player %s%s%s, choice %d, %s, NM's generator seeded %u"),
		PlayerRow.IsEmpty() ? TEXT("TheRock") : *PlayerRow, PartnerRow.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(", the Tag Team partner %s"), *PartnerRow),
		RivalText.IsEmpty() ? TEXT(", the rival by the story's rule") : *FString::Printf(TEXT(", rival %s"), *RivalText), BootChoice, *StorySource, RandomSeed);
	for (const UNMStoryScene* S : D->Scenes)
	{
		P.NumScenes += S && !S->Sequence.IsNull() ? 1 : 0;
	}
	for (const UNMStoryGraph* T : D->Titles)
	{
		if (!T)
		{
			continue;
		}
		for (const UNMStoryChapterNode* ChNode : T->Chapters())
		{
			const UNMStoryChapterNode& Ch = *ChNode;
			++P.NumChapters;
			FNMStoryBlackboard B;
			B.Save = SaveObj;
			FNMMatchSetup S;
			FNMStoryRandom R;
			R.Seed(RandomSeed);
			FNMStoryEngine E(D, B, S, R);
			PlainStory(E, Ch.Number);
			FNMStoryCastCheck M;
			{
				FNMStoryBlackboard B2 = B;
				FNMMatchSetup S2;
				FNMStoryRandom R2 = R;
				FNMStoryEngine E2(D, B2, S2, R2);
				E2.SetUpMatch();
				const int32 N = B2.EntrantCount;
				if ((B2.KindWord & 0x200) && N > 4)
				{
					for (int32 I = 0; I < N && I < B2.Entrants.Num(); ++I)
					{
						const int32 Id = B2.Entrants[I].Id;
						FString Why;
						if (Id == 0xFFFF || !HasBody(NMStoryRoster::RowOfId(Id), &Why))
						{
							M.bAllBodied = false;
							M.Missing.AddUnique(FString::Printf(TEXT("%s: %s"), *NameOf(Id), Id == 0xFFFF ? TEXT("nobody") : *ShortWhy(Why)));
						}
					}
				}
				else
				{
					for (int32 K = 0; K < FMath::Min(N, 4); ++K)
					{
						const FNMStoryMatchSlot& Sl = B2.Slots[K];
						if (Sl.Id <= 0)
						{
							if (Ch.Match.Cast.IsValidIndex(K) && Ch.Match.Cast[K].Code(0, D) != 0)
							{
								M.bUnresolved = true;
								M.Missing.Add(FString::Printf(TEXT("slot %d (%s): nobody on this story"), K, *Ch.Match.Cast[K].Describe()));
							}
							continue;
						}
						FString Why;
						if (!HasBody(NMStoryRoster::RowOfId(Sl.Id), &Why))
						{
							M.bAllBodied = false;
							M.Missing.Add(FString::Printf(TEXT("slot %d %s: %s"), K, *NameOf(Sl.Id), *ShortWhy(Why)));
						}
					}
				}
			}
			P.Match.Add(Ch.Number, M);
			if (M.InFull())
			{
				P.MatchChapters.Add(Ch.Number);
			}
			bool bScenes = true;
			for (const FNMStoryChapterScene& U : ScenesOf(Ch.Number))
			{
				FNMStoryBlackboard B3 = B;
				FNMMatchSetup S3;
				FNMStoryRandom R3 = R;
				FNMStoryEngine E3(D, B3, S3, R3);
				PrepareScene(B3, Ch.Number, U.Scene, U.bPost);
				PressContinue(E3);
				const FNMStoryCastCheck C = CheckSceneCast(E3, U.Scene);
				bScenes &= C.InFull();
				bool& bIn = P.SceneInFull.FindOrAdd(U.Scene, true);
				bIn &= C.InFull();
				FNMStoryCastCheck& Kept = P.SceneCheck.FindOrAdd(U.Scene);
				Kept.bAllBodied &= C.bAllBodied;
				Kept.bUnresolved |= C.bUnresolved;
				for (const FString& X : C.Missing)
				{
					Kept.Missing.AddUnique(FString::Printf(TEXT("(chapter %d) %s"), Ch.Number, *X));
				}
			}
			const bool bFull = M.InFull() && bScenes;
			P.ChapterInFull.Add(Ch.Number, bFull);
			if (bFull)
			{
				P.Chapters.Add(Ch.Number);
			}
		}
	}
	for (const TPair<int32, bool>& S : P.SceneInFull)
	{
		if (S.Value)
		{
			P.Scenes.Add(S.Key);
		}
	}
	P.Scenes.Sort();
	return P;
}
