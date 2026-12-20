
#include "NMStoryViewerCheck.h"
#include "NMStoryRaw.h"
#include "Story/NMStoryData.h"

#include "Containers/Ticker.h"
#include "Editor.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "NMStoryViewer.h"
#include "NMStoryViewerModel.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Story/NMStorySubsystem.h"
#include "TextureResource.h"

namespace
{
	struct FCase
	{
		const TCHAR* Source;
		int32 Chapter;
		const TCHAR* Partner;
		int32 Choice;
		uint32 Decision;
		int32 Minutes;
		int32 Seconds;
		bool bFacts;
		int32 Venue;
		const TCHAR* Hits;          // "cell=value,..." (attacker x 4 + victim)
		const TCHAR* WeaponHits;
		int32 Expect;
	};

	const FCase Cases[] = {
		{ TEXT("A -feed (cmd_storyfeed): chapter 179, choice 0, no match"), 179, TEXT("SteveAustin"), 0, 0x0, 0, 0, true, -1, TEXT(""), TEXT(""), 390 },
		{ TEXT("A -feed: chapter 179 won 0x4021 at 4 min, choice 1"), 179, TEXT("SteveAustin"), 1, 0x4021, 4, 0, true, -1, TEXT(""), TEXT(""), 391 },
		{ TEXT("A -feed: chapter 1 won 0x4021 at 2 min"), 1, TEXT("SteveAustin"), 0, 0x4021, 2, 0, true, -1, TEXT(""), TEXT(""), 0 },
		{ TEXT("A -feed: chapter 183 won 0x4241 at 6 min, 10 weapon hits on the losing slot 2"), 183, TEXT("SteveAustin"), 0, 0x4241, 6, 0, true, -1, TEXT(""), TEXT("2=10"), 399 },
		{ TEXT("A -feed: chapter 183 0x4221 at 6 min, the 10 weapon hits on a slot that did not lose"), 183, TEXT("SteveAustin"), 0, 0x4221, 6, 0, true, -1, TEXT(""), TEXT("2=10"), 400 },
		{ TEXT("A story_ch211: pin 0x4421 at 0:10 in RAW (venue 0)"), 211, TEXT(""), 0, 0x4421, 0, 10, true, 0, TEXT(""), TEXT(""), 456 },
		{ TEXT("A story_ch68: the Tag Team story (partner Austin), pin 0x4421 at 0:10 in set 24"), 68, TEXT("SteveAustin"), 0, 0x4421, 0, 10, true, 24, TEXT(""), TEXT(""), 145 },
		{ TEXT("A story_ch160: cage escape 0x2000421 at 0:10, arena 4"), 160, TEXT(""), 0, 0x2000421, 0, 10, true, 4, TEXT(""), TEXT(""), 341 },
		{ TEXT("A story_ch179: -NMStoryChoice=0, no match at the boot"), 179, TEXT(""), 0, 0x0, 0, 0, false, -1, TEXT(""), TEXT(""), 390 },
		{ TEXT("A story_walk45: NMStory.Result 4021 3 (the Ironman final)"), 45, TEXT(""), 0, 0x4021, 3, 0, false, -1, TEXT(""), TEXT(""), 89 },
		{ TEXT("C champc_retryno: NMStory.Boot 183, NMStory.Result 4021"), 183, TEXT(""), 0, 0x4021, 0, 0, false, -1, TEXT(""), TEXT(""), 400 },
		{ TEXT("C champc_failed: NMStory.Boot 82 (no partner: the player defends), NMStory.Result 4012"), 82, TEXT(""), 0, 0x4012, 0, 0, false, -1, TEXT(""), TEXT(""), 176 },
		{ TEXT("C champc_p2: chapter 211's match, pin 0x4421 at 0:09, hits 1 by slot 1"), 211, TEXT(""), 0, 0x4421, 0, 9, true, 0, TEXT("4=1,5=1"), TEXT(""), 456 },
	};

	void FillCells(const TCHAR* Text, int32* Cells)
	{
		TArray<FString> Parts;
		FString(Text).ParseIntoArray(Parts, TEXT(","));
		for (const FString& P : Parts)
		{
			FString A, B;
			if (P.Split(TEXT("="), &A, &B))
			{
				Cells[FMath::Clamp(FCString::Atoi(*A), 0, 15)] = FCString::Atoi(*B);
			}
		}
	}

	struct FCheckRun
	{
		FString Out;
		int32 Step = 0;
		int32 Ticks = 0;
		TArray<FString> Report;
		FString SavesBefore;
		int32 Failures = 0;
		FTSTicker::FDelegateHandle Handle;
	};
	TSharedPtr<FCheckRun> Run;

	void Say(const FString& S)
	{
		if (Run.IsValid())
		{
			Run->Report.Add(S);
		}
		UE_LOG(LogNMStoryViewer, Display, TEXT("NMSTORYVIEW %s"), *S);
	}

	bool Capture(const TSharedRef<SWidget>& Widget, int32 Width, int32 Height, const FString& Path)
	{
		const FVector2D Size(Width, Height);
		FWidgetRenderer* Renderer = new FWidgetRenderer(true, true);
		UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(Size, TF_Bilinear, true);
		Target->AddToRoot();
		for (int32 I = 0; I < 5; ++I)
		{
			// The lists make their rows in their first paint's tick, so draw a few times.
			Renderer->DrawWidget(Target, Widget, Size, 1.f / 30.f, false);
			FlushRenderingCommands();
		}
		TArray<FColor> Pixels;
		FTextureRenderTargetResource* Res = Target->GameThread_GetRenderTargetResource();
		const bool bRead = Res && Res->ReadPixels(Pixels) && Pixels.Num() == Width * Height;
		bool bSaved = false;
		if (bRead)
		{
			for (FColor& C : Pixels)
			{
				C.A = 255;
			}
			TArray64<uint8> Png;
			FImageUtils::PNGCompressImageArray(Width, Height, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
			bSaved = FFileHelper::SaveArrayToFile(Png, *Path);
		}
		Target->RemoveFromRoot();
		BeginCleanup(Renderer);
		Say(FString::Printf(TEXT("capture %s: %dx%d %s"), *Path, Width, Height, bSaved ? TEXT("written") : bRead ? TEXT("NOT written") : TEXT("NOT read back")));
		return bSaved;
	}

	void Finish()
	{
		const FString SavesAfter = NMStoryViewerCheck::SaveFilesState();
		const bool bSame = SavesAfter == Run->SavesBefore;
		Say(FString::Printf(TEXT("save files after: %s"), *SavesAfter));
		Say(FString::Printf(TEXT("save files %s"), bSame ? TEXT("unchanged (names, sizes, times, MD5)") : TEXT("CHANGED")));
		Run->Failures += bSame ? 0 : 1;
		Say(FString::Printf(TEXT("check done: %d failure(s)"), Run->Failures));
		IFileManager::Get().MakeDirectory(*Run->Out, true);
		FFileHelper::SaveStringArrayToFile(Run->Report, *(Run->Out / TEXT("check.txt")));
		FPlatformMisc::RequestExit(false, TEXT("NMStoryViewer.Check"));
	}

	void DoChecks()
	{
		TSharedPtr<SNMStoryViewer> V = NMStoryViewerTab::LastViewer.Pin();
		TSharedPtr<FNMStoryViewerModel> M = V->GetModel();
		const UNMStoryDatabase* D = M->Data();
		Say(TEXT("the tab opened through its registration (Tools > PRJ AKI > Championship Story Viewer)"));

		int32 Chapters = 0, Rows = 0, DataRows = 0;
		Say(FString::Printf(TEXT("titles listed: %d (DA_Story: %d)"), V->NumTitleItems(), D ? D->Titles.Num() : 0));
		for (int32 T = 0; D && T < V->NumTitleItems(); ++T)
		{
			V->SelectTitle(T);
			const UNMStoryGraph* Ti = D->GetTitle(T);
			const int32 C = V->NumChapterItems();
			int32 R = 0;
			for (const UNMStoryChapterNode* Ch : Ti->Chapters())
			{
				V->SelectChapter(Ch->Number);
				R += V->NumBranchItems();
				DataRows += Ch->Outcomes.Num();
			}
			Chapters += C;
			Rows += R;
			Say(FString::Printf(TEXT("title %d %s: %d stages, %d chapters, %d outcomes listed"), T, *Ti->Name.ToString(), V->NumStageItems(), C, R));
		}
		const bool bCounts = Chapters == 333 && Rows == 745 && V->NumTitleItems() == 8;
		Run->Failures += bCounts ? 0 : 1;
		Say(FString::Printf(TEXT("listed: %d titles, %d chapters, %d outcomes (the data: %d chapters, %d outcomes; NM's counts 8 / 333 / 745): %s"), V->NumTitleItems(),
			Chapters, Rows, D ? D->NumChapters() : 0, DataRows, bCounts ? TEXT("OK") : TEXT("DIFFER")));
		{
			const TArray<FNMStoryKeyInfo> Keys = M->Story()->GetKeys();
			int32 Saved = 0;
			for (const FNMStoryKeyInfo& K : Keys)
			{
				Saved += K.bSaved ? 1 : 0;
			}
			Say(FString::Printf(TEXT("blackboard keys listed: %d (GetKeys: %d, %d saved); first %s, last %s"), V->NumKeyItems(), Keys.Num(), Saved,
				Keys.Num() ? *Keys[0].Key.ToString() : TEXT("-"), Keys.Num() ? *Keys.Last().Key.ToString() : TEXT("-")));
			Run->Failures += V->NumKeyItems() == Keys.Num() && Keys.Num() > 0 ? 0 : 1;
		}

		Run->Failures += NMStoryViewerCheck::RunCases(*M, Run->Report, [V](int32 Chapter)
		{
			V->SelectChapter(Chapter);
			V->SelectPanel(SNMStoryViewer::PanelBranch);
			return V->GetPreview().PreviewRow;
		});

		Run->Failures += NMStoryViewerCheck::RunKeyEdits(*M, Run->Report);

		M->PlayerRow = TEXT("TheRock");
		M->PartnerRow = TEXT("SteveAustin");
		M->RivalText.Reset();
		M->BootChoice = 0;
		M->Reset();
		V->RecomputePlayable();
		const FNMStoryPlayable& P = M->LastPlayable;
		auto JoinRows = [](const TArray<int32>& A)
		{
			TArray<FString> S;
			for (const int32 X : A)
			{
				S.Add(FString::FromInt(X));
			}
			return FString::Join(S, TEXT(" "));
		};
		Say(FString::Printf(TEXT("playable on %s"), *P.Story));
		Say(FString::Printf(TEXT("playable: chapters in full %d of %d: %s"), P.Chapters.Num(), P.NumChapters, *JoinRows(P.Chapters)));
		Say(FString::Printf(TEXT("playable: matches castable %d of %d: %s"), P.MatchChapters.Num(), P.NumChapters, *JoinRows(P.MatchChapters)));
		Say(FString::Printf(TEXT("playable: scenes in full %d of %d: %s"), P.Scenes.Num(), P.NumScenes, *JoinRows(P.Scenes)));
		{
			int32 OnlyUnresolved = 0, NoBody = 0;
			for (const TPair<int32, FNMStoryCastCheck>& S : P.SceneCheck)
			{
				OnlyUnresolved += S.Value.bAllBodied && S.Value.bUnresolved ? 1 : 0;
				NoBody += S.Value.bAllBodied ? 0 : 1;
			}
			Say(FString::Printf(TEXT("playable: scenes played by a chapter %d; not in full: %d cast a wrestler without a body, %d only leave a row empty on this story"), P.SceneInFull.Num(),
				NoBody, OnlyUnresolved));
		}

		for (const TPair<int32, int32>& CS : TArray<TPair<int32, int32>>{ { 179, 211 }, { 209, 241 } })
		{
			FString Msg;
			M->SetFromChapter(CS.Key, Msg);
			V->SelectChapter(CS.Key);
			V->SelectScene(CS.Value, false);
			for (const FNMStorySceneSlot& S : M->SceneCast(CS.Key, CS.Value, false))
			{
				Say(FString::Printf(TEXT("scene %d of chapter %d, slot %d%s: %s%s%s"), CS.Value, CS.Key, S.Slot, S.bActor ? TEXT(" (actor)") : TEXT(""),
					*FNMStoryViewerModel::WhoText(S.Cast), S.bActor && !S.Cast.IsEmpty() ? (S.bBody ? TEXT(", has a body") : TEXT(", no body")) : TEXT(""),
					S.Message.IsEmpty() ? TEXT("") : *(TEXT(" | ") + S.Message)));
			}
			const TArray<FString> Cmds = M->PlayCommands(CS.Key, CS.Value, false);
			Say(FString::Printf(TEXT("scene %d of chapter %d: Play sends %d console commands (%s ... %s)"), CS.Value, CS.Key, Cmds.Num(), Cmds.Num() ? *Cmds[0] : TEXT("-"),
				Cmds.Num() ? *Cmds.Last() : TEXT("-")));
		}

		// New views on the same story: a widget has one parent, and the tab keeps its own.
		const FString Dir = Run->Out;
		IFileManager::Get().MakeDirectory(*Dir, true);
		auto Shot = [&](int32 Chapter, int32 Panel, int32 Scene, const TCHAR* Name)
		{
			TSharedRef<SNMStoryViewer> Cap = SNew(SNMStoryViewer).Model(M);
			Cap->SelectChapter(Chapter);
			Cap->SelectPanel(Panel);
			if (Scene > 0)
			{
				Cap->SelectScene(Scene, false);
			}
			Cap->SetStatus(V->GetStatus());
			Run->Failures += Capture(Cap, 1600, 1000, Dir / Name) ? 0 : 1;
		};
		{
			FString Msg;
			M->Reset();
			M->SetFromChapter(211, Msg);
			M->Result = FNMMatchSetup();
			M->Result.Decision = 0x4421;
			M->Result.ResultSeconds = 10;
			M->Result.Facts.bValid = true;
			M->Result.Facts.EndVenue = 0;
			M->Changed();
			Shot(211, SNMStoryViewer::PanelChapter, 0, TEXT("viewer_1_chapter211.png"));
			Shot(211, SNMStoryViewer::PanelBlackboard, 0, TEXT("viewer_2_blackboard.png"));
			Shot(211, SNMStoryViewer::PanelBranch, 0, TEXT("viewer_3_branch211.png"));
			M->SetFromChapter(209, Msg);
			Shot(209, SNMStoryViewer::PanelScenes, 241, TEXT("viewer_4_scenes209.png"));
			M->SetFromChapter(179, Msg);
			Shot(179, SNMStoryViewer::PanelScenes, 211, TEXT("viewer_5_scenes179.png"));
			Shot(179, SNMStoryViewer::PanelPlayable, 0, TEXT("viewer_6_playable.png"));
			Shot(179, SNMStoryViewer::PanelEvents, 0, TEXT("viewer_7_events.png"));
		}
		{
			FString Msg;
			const bool bLoaded = M->LoadFromSlot(TEXT("PRJAKISave"), Msg);
			Run->Failures += bLoaded ? 0 : 1;
			Say(FString::Printf(TEXT("load (read only) PRJAKISave: %s; then Story.Chapter '%s', Global.Money '%s', Global.TitlesUnlocked '%s', Global.Champion.0 '%s'"), *Msg,
				*M->Story()->GetValue(TEXT("Story.Chapter")), *M->Story()->GetValue(TEXT("Global.Money")), *M->Story()->GetValue(TEXT("Global.TitlesUnlocked")),
				*M->Story()->GetValue(TEXT("Global.Champion.0"))));
			const bool bOpened = M->OpenInSequencer(241, Msg);
			UObject* Seq = LoadObject<UObject>(nullptr, *FNMStoryViewerModel::SequencePath(241));
			UAssetEditorSubsystem* Editors = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr;
			const bool bFound = Seq && Editors && Editors->FindEditorForAsset(Seq, false) != nullptr;
			Run->Failures += bOpened && bFound ? 0 : 1;
			Say(FString::Printf(TEXT("open in Sequencer, scene 241: %s; its asset editor %s"), *Msg, bFound ? TEXT("is open") : TEXT("NOT found")));
			if (Seq && Editors)
			{
				Editors->CloseAllEditorsForAsset(Seq);   // Closed again, so the editor does not reopen it at its next start.
			}
		}
	}

	/** Each panel shows for some frames first: a wrapped text takes its width from the last layout. */
	struct FTabShot
	{
		int32 Chapter;
		int32 Panel;
		int32 Scene;
		const TCHAR* Name;
	};
	const FTabShot TabShots[] = {
		{ 211, SNMStoryViewer::PanelChapter, 0, TEXT("viewer_tab_1_chapter.png") },
		{ 211, SNMStoryViewer::PanelBlackboard, 0, TEXT("viewer_tab_2_blackboard.png") },
		{ 211, SNMStoryViewer::PanelBranch, 0, TEXT("viewer_0_tab.png") },
		{ 179, SNMStoryViewer::PanelScenes, 211, TEXT("viewer_tab_4_scenes.png") },
		{ 179, SNMStoryViewer::PanelPlayable, 0, TEXT("viewer_tab_5_playable.png") },
		{ 179, SNMStoryViewer::PanelEvents, 0, TEXT("viewer_tab_6_events.png") },
	};

	void PrepareTabShot(int32 Index)
	{
		TSharedPtr<SNMStoryViewer> V = NMStoryViewerTab::LastViewer.Pin();
		TSharedPtr<FNMStoryViewerModel> M = V->GetModel();
		const FTabShot& S = TabShots[Index];
		if (Index == 0 || S.Chapter != TabShots[Index - 1].Chapter)
		{
			FString Msg;
			M->SetFromChapter(S.Chapter, Msg);
			M->Result = FNMMatchSetup();
			M->Result.Decision = 0x4421;
			M->Result.ResultSeconds = 10;
			M->Result.Facts.bValid = true;
			M->Result.Facts.EndVenue = 0;
			M->Changed();
		}
		V->SelectChapter(S.Chapter);
		V->SelectPanel(S.Panel);
		if (S.Scene > 0)
		{
			V->SelectScene(S.Scene, false);
		}
	}

	void TakeTabShot(int32 Index)
	{
		TSharedPtr<SNMStoryViewer> V = NMStoryViewerTab::LastViewer.Pin();
		TArray<FColor> Pixels;
		FIntVector Size(0, 0, 0);
		const bool bShot = FSlateApplication::IsInitialized() && FSlateApplication::Get().TakeScreenshot(StaticCastSharedRef<SWidget>(V.ToSharedRef()), Pixels, Size);
		bool bSaved = false;
		if (bShot && Size.X > 0 && Size.Y > 0 && Pixels.Num() == Size.X * Size.Y)
		{
			for (FColor& C : Pixels)
			{
				C.A = 255;
			}
			TArray64<uint8> Png;
			FImageUtils::PNGCompressImageArray(Size.X, Size.Y, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
			bSaved = FFileHelper::SaveArrayToFile(Png, *(Run->Out / TabShots[Index].Name));
		}
		Run->Failures += bSaved ? 0 : 1;
		Say(FString::Printf(TEXT("the tab's own window (as it opened), panel %d, chapter %d: %dx%d %s %s"), TabShots[Index].Panel, TabShots[Index].Chapter, Size.X, Size.Y,
			bSaved ? TEXT("written to") : TEXT("NOT written:"), TabShots[Index].Name));
	}

	bool Tick(float DeltaTime)
	{
		if (!Run.IsValid())
		{
			return false;
		}
		++Run->Ticks;
		if (Run->Step >= 2)
		{
			const int32 Index = Run->Step - 2;
			if (!NMStoryViewerTab::LastViewer.IsValid() || Index >= int32(UE_ARRAY_COUNT(TabShots)))
			{
				Finish();
				return false;
			}
			if (Run->Ticks == 1)
			{
				PrepareTabShot(Index);
			}
			else if (Run->Ticks >= 16)
			{
				TakeTabShot(Index);
				++Run->Step;
				Run->Ticks = 0;
			}
			return true;
		}
		if (Run->Step == 0)
		{
			if (Run->Ticks < 30)
			{
				return true;
			}
			Run->SavesBefore = NMStoryViewerCheck::SaveFilesState();
			Say(FString::Printf(TEXT("save files before: %s"), *Run->SavesBefore));
			NMStoryViewerTab::Open();
			Run->Step = 1;
			Run->Ticks = 0;
			return true;
		}
		if (!NMStoryViewerTab::LastViewer.IsValid())
		{
			if (Run->Ticks > 600)
			{
				Say(TEXT("FAIL: the tab did not open"));
				++Run->Failures;
				Finish();
				return false;
			}
			return true;
		}
		if (Run->Ticks < 20)
		{
			return true;
		}
		DoChecks();
		Run->Step = 2;
		Run->Ticks = 0;
		return true;
	}
}

void NMStoryViewerCheck::Start(const TArray<FString>& Args)
{
	Run = MakeShared<FCheckRun>();
	Run->Out = Args.Num() ? Args[0] : FPaths::ProjectSavedDir() / TEXT("StoryViewerCheck");
	Run->Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick), 0.f);
	UE_LOG(LogNMStoryViewer, Display, TEXT("NMSTORYVIEW check started -> %s"), *Run->Out);
}

FString NMStoryViewerCheck::SaveFilesState()
{
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("SaveGames");
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.sav")), true, false);
	Files.Sort();
	TArray<FString> Out;
	for (const FString& F : Files)
	{
		const FString Path = Dir / F;
		const FMD5Hash Hash = FMD5Hash::HashFile(*Path);
		Out.Add(FString::Printf(TEXT("%s %lld %s %s"), *F, IFileManager::Get().FileSize(*Path), *IFileManager::Get().GetTimeStamp(*Path).ToString(), *LexToString(Hash)));
	}
	return Out.Num() ? FString::Join(Out, TEXT("; ")) : FString(TEXT("(none)"));
}

int32 NMStoryViewerCheck::RunCases(FNMStoryViewerModel& Model, TArray<FString>& Report, TFunction<int32(int32 Chapter)> ViewRow)
{
	int32 Differ = 0;
	for (const FCase& C : Cases)
	{
		Model.PlayerRow = TEXT("TheRock");
		Model.PartnerRow = C.Partner;
		Model.RivalText.Reset();
		Model.BootChoice = C.Choice;
		Model.Reset();
		FString Msg;
		Model.SetFromChapter(C.Chapter, Msg);
		Model.Result = FNMMatchSetup();
		Model.Result.Decision = int32(C.Decision);
		Model.Result.ResultMinutes = C.Minutes;
		Model.Result.ResultSeconds = C.Seconds;
		Model.Result.Facts.bValid = C.bFacts;
		Model.Result.Facts.EndVenue = C.bFacts ? C.Venue : -1;
		FillCells(C.Hits, Model.Result.Facts.Hits);
		FillCells(C.WeaponHits, Model.Result.Facts.WeaponHits);
		Model.Changed();
		const FNMStoryBranchPreview PV = Model.Preview(C.Chapter);
		FNMStoryBranchPreview P = PV;
		P.PreviewRow = NMStoryRaw::RowOf(C.Chapter, PV.PreviewRow - 1);
		P.WalkRow = NMStoryRaw::RowOf(C.Chapter, PV.WalkRow - 1);
		const int32 Shown = NMStoryRaw::RowOf(C.Chapter, (ViewRow ? ViewRow(C.Chapter) : PV.PreviewRow) - 1);
		const bool bOk = P.PreviewRow == C.Expect && P.WalkRow == C.Expect && Shown == C.Expect;
		Differ += bOk ? 0 : 1;
		const FString CaseLine = FString::Printf(TEXT("case %s -> PreviewBranch row %d, the walk's row %d, the tab shows row %d; the run logged %d: %s  [%s]"), C.Source, P.PreviewRow,
			P.WalkRow, Shown, C.Expect, bOk ? TEXT("same") : TEXT("DIFFERENT"), *Msg);
		Report.Add(CaseLine);
		UE_LOG(LogNMStoryViewer, Display, TEXT("NMSTORYVIEW %s"), *CaseLine);
	}
	const FString Sum = FString::Printf(TEXT("cases: %d of %d give the row the runs logged"), int32(UE_ARRAY_COUNT(Cases)) - Differ, int32(UE_ARRAY_COUNT(Cases)));
	Report.Add(Sum);
	UE_LOG(LogNMStoryViewer, Display, TEXT("NMSTORYVIEW %s"), *Sum);
	return Differ;
}

int32 NMStoryViewerCheck::RunKeyEdits(FNMStoryViewerModel& Model, TArray<FString>& Report)
{
	int32 Fail = 0;
	auto Say2 = [&Report](const FString& S)
	{
		Report.Add(S);
		UE_LOG(LogNMStoryViewer, Display, TEXT("NMSTORYVIEW %s"), *S);
	};
	UNMStorySubsystem* Story = Model.Story();
	FString Msg;
	Model.PlayerRow = TEXT("TheRock");
	Model.PartnerRow = TEXT("SteveAustin");
	Model.RivalText.Reset();
	Model.BootChoice = 1;
	Model.Reset();
	Model.SetFromChapter(179, Msg);
	Model.Result = FNMMatchSetup();
	Model.Result.Decision = 0x4021;
	Model.Result.ResultMinutes = 4;
	Model.Result.Facts.bValid = true;
	{
		const FString Before = Story->GetValue(TEXT("Story.Choice"));
		const int32 RowBefore = NMStoryRaw::RowOf(179, Model.Preview(179).PreviewRow - 1);
		const bool bSet = Story->SetValue(TEXT("Story.Choice"), TEXT("0"));
		Model.Changed();
		const FString After = Story->GetValue(TEXT("Story.Choice"));
		const int32 RowAfter = NMStoryRaw::RowOf(179, Model.Preview(179).PreviewRow - 1);
		const bool bOk = bSet && Before == TEXT("1") && After == TEXT("0") && RowBefore == 391 && RowAfter == 390;
		Fail += bOk ? 0 : 1;
		Say2(FString::Printf(TEXT("key edit Story.Choice: GetValue '%s' -> SetValue('0') %s -> GetValue '%s'; chapter 179 won 0x4021: PreviewBranch row %d -> %d: %s"), *Before,
			bSet ? TEXT("true") : TEXT("false"), *After, RowBefore, RowAfter, bOk ? TEXT("OK") : TEXT("FAIL")));
	}
	Model.BootChoice = 0;
	Model.Reset();
	Model.SetFromChapter(45, Msg);
	Model.Result = FNMMatchSetup();
	Model.Result.Decision = 0x4021;
	Model.Result.ResultMinutes = 3;
	{
		const UNMStoryGraph* T = Model.Data()->GetTitle(0);
		TArray<FString> All;
		const TArray<const UNMStoryChapterNode*> TitleChapters = T->Chapters();
		for (const UNMStoryChapterNode* C : TitleChapters)
		{
			All.Add(FString::FromInt(C->Number));
		}
		const FString Before = Story->GetValue(TEXT("Global.ChaptersSeen"));
		const int32 RowBefore = NMStoryRaw::RowOf(45, Model.Preview(45).PreviewRow - 1);
		const bool bSet = Story->SetValue(TEXT("Global.ChaptersSeen"), FString::Join(All, TEXT(" ")));
		Model.Changed();
		const FString After = Story->GetValue(TEXT("Global.ChaptersSeen"));
		FNMStoryBranchPreview P = Model.Preview(45);
		P.PreviewRow = NMStoryRaw::RowOf(45, P.PreviewRow - 1);
		const bool bOk = bSet && Before.IsEmpty() && After == FString::Join(All, TEXT(" ")) && RowBefore == 89 && P.PreviewRow != 89 && P.View.Completion == 100;
		Fail += bOk ? 0 : 1;
		Say2(FString::Printf(TEXT("key edit Global.ChaptersSeen: GetValue '%s' -> SetValue(chapters %d..%d) %s -> GetValue has %d chapters; completion %d %%; chapter 45 won 0x4021 at 3: PreviewBranch row %d -> %d: %s"),
			*Before, TitleChapters[0]->Number, TitleChapters.Last()->Number, bSet ? TEXT("true") : TEXT("false"), All.Num(), P.View.Completion, RowBefore, P.PreviewRow, bOk ? TEXT("OK") : TEXT("FAIL")));
	}
	{
		const FString Before = Story->GetValue(TEXT("Cast.Rival"));
		const bool bSet = Story->SetValue(TEXT("Cast.Rival"), TEXT("SteveAustin:1"));
		const FString After = Story->GetValue(TEXT("Cast.Rival"));
		const bool bBad = Story->SetValue(TEXT("Cast.Rival"), TEXT("NoSuchWrestler:0"));
		const FString AfterBad = Story->GetValue(TEXT("Cast.Rival"));
		const bool bFlag = Story->SetValue(TEXT("Flag.ViewerTest"), TEXT("5"));
		bool bListed = false;
		for (const FNMStoryKeyInfo& K : Story->GetKeys())
		{
			bListed |= K.Key == FName(TEXT("Flag.ViewerTest"));
		}
		const bool bOk = bSet && After == TEXT("SteveAustin:1") && !bBad && AfterBad == After && bFlag && bListed && Story->GetValue(TEXT("Flag.ViewerTest")) == TEXT("5");
		Fail += bOk ? 0 : 1;
		Say2(FString::Printf(TEXT("key edit Cast.Rival: '%s' -> 'SteveAustin:1' (%s) -> GetValue '%s'; 'NoSuchWrestler:0' refused (%s), still '%s'; Flag.ViewerTest = 5: listed by GetKeys %s, GetValue '%s': %s"),
			*Before, bSet ? TEXT("true") : TEXT("false"), *After, bBad ? TEXT("NOT refused") : TEXT("false"), *AfterBad, bListed ? TEXT("yes") : TEXT("no"),
			*Story->GetValue(TEXT("Flag.ViewerTest")), bOk ? TEXT("OK") : TEXT("FAIL")));
	}
	Model.Changed();
	return Fail;
}
