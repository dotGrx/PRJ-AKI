// NMStoryGraph.Snap / NMAITree.Snap <out dir> [name ...]: graphs drawn offscreen to PNGs; the editor then quits.

#include "Containers/Ticker.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GraphEditor.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "AI/Tree/NMAITree.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Story/NMStoryData.h"
#include "StoryGraph/NMStoryGraphEditor.h"
#include "TextureResource.h"
#include "Widgets/Layout/SBox.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMStoryGraphSnap, Log, All);

namespace NMStoryGraphSnap
{
	struct FShot
	{
		int32 Title = 0;
		bool bOverview = true;
		FString Tree;
	};

	struct FRun
	{
		FString Out;
		TArray<FShot> Shots;
		int32 Index = 0;
		int32 Frame = 0;
		TSharedPtr<SGraphEditor> Editor;
		TSharedPtr<SWidget> Root;
		FWidgetRenderer* Renderer = nullptr;
		UTextureRenderTarget2D* Target = nullptr;
		FTSTicker::FDelegateHandle Handle;
	};
	TSharedPtr<FRun> Run;
	const FVector2D Size(2400, 1350);

	void Draw()
	{
		Run->Renderer->DrawWidget(Run->Target, Run->Root.ToSharedRef(), Size, 1.f / 30.f, false);
		FlushRenderingCommands();
	}

	bool Save(const FString& Path)
	{
		TArray<FColor> Pixels;
		FTextureRenderTargetResource* Res = Run->Target->GameThread_GetRenderTargetResource();
		if (!Res || !Res->ReadPixels(Pixels) || Pixels.Num() != int32(Size.X * Size.Y))
		{
			return false;
		}
		for (FColor& C : Pixels)
		{
			C.A = 255;
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(int32(Size.X), int32(Size.Y), TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
		return FFileHelper::SaveArrayToFile(Png, *Path);
	}

	bool Tick(float)
	{
		if (!Run.IsValid())
		{
			return false;
		}
		if (Run->Index >= Run->Shots.Num())
		{
			UE_LOG(LogNMStoryGraphSnap, Display, TEXT("NMSTORYGRAPHSNAP done: %d pictures"), Run->Shots.Num());
			Run->Target->RemoveFromRoot();
			BeginCleanup(Run->Renderer);
			Run.Reset();
			FPlatformMisc::RequestExit(false, TEXT("NMStoryGraph.Snap"));
			return false;
		}
		const FShot& S = Run->Shots[Run->Index];
		if (Run->Frame == 0)
		{
			UEdGraph* Ed = nullptr;
			if (!S.Tree.IsEmpty())
			{
				const UBehaviorTree* BT = FNMAITreeRunner::Find(FName(*S.Tree));
				Ed = BT ? BT->BTGraph.Get() : nullptr;
			}
			else
			{
				const UNMStoryDatabase* Db = UNMStoryDatabase::Get();
				UNMStoryGraph* G = Db ? const_cast<UNMStoryGraph*>(Db->GetTitle(S.Title)) : nullptr;
				Ed = FNMStoryGraphEditor::EnsureGraph(G);
			}
			if (!Ed)
			{
				UE_LOG(LogNMStoryGraphSnap, Error, TEXT("NMSTORYGRAPHSNAP %s: no graph"), S.Tree.IsEmpty() ? *FString::Printf(TEXT("title %d"), S.Title) : *S.Tree);
				++Run->Index;
				return true;
			}
			FGraphAppearanceInfo Appearance;
			Appearance.CornerText = FText::FromString(S.Tree.IsEmpty() ? TEXT("STORY") : TEXT("BEHAVIOR TREE"));
			SAssignNew(Run->Editor, SGraphEditor).GraphToEdit(Ed).Appearance(Appearance).IsEditable(false);
			Run->Root = SNew(SBox).WidthOverride(Size.X).HeightOverride(Size.Y)[Run->Editor.ToSharedRef()];
		}
		Draw();
		++Run->Frame;
		if (Run->Frame == 4)
		{
			if (S.bOverview)
			{
				Run->Editor->ZoomToFit(false);
			}
			else
			{
				Run->Editor->SetViewLocation(S.Tree.IsEmpty() ? FVector2D(-700.0, -500.0) : FVector2D(-200.0, -100.0), S.Tree.IsEmpty() ? 0.6f : 0.75f);
			}
		}
		if (Run->Frame >= 14)
		{
			const FString Path = Run->Out / (S.Tree.IsEmpty() ? FString::Printf(TEXT("story_%d_%s.png"), S.Title, S.bOverview ? TEXT("overview") : TEXT("closeup"))
				: FString::Printf(TEXT("ai_%s_%s.png"), *S.Tree, S.bOverview ? TEXT("overview") : TEXT("closeup")));
			const bool bOk = Save(Path);
			UE_LOG(LogNMStoryGraphSnap, Display, TEXT("NMSTORYGRAPHSNAP %s %s"), *Path, bOk ? TEXT("written") : TEXT("NOT written"));
			Run->Editor.Reset();
			Run->Root.Reset();
			Run->Frame = 0;
			++Run->Index;
		}
		return true;
	}

	void Begin()
	{
		Run->Renderer = new FWidgetRenderer(true, true);
		Run->Target = FWidgetRenderer::CreateTargetFor(Size, TF_Bilinear, true);
		Run->Target->AddToRoot();
		Run->Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick), 0.f);
		UE_LOG(LogNMStoryGraphSnap, Display, TEXT("NMSTORYGRAPHSNAP started -> %s"), *Run->Out);
	}

	void Start(const TArray<FString>& Args)
	{
		Run = MakeShared<FRun>();
		Run->Out = Args.Num() ? Args[0] : FPaths::ProjectSavedDir() / TEXT("StoryGraphSnap");
		TArray<int32> Titles;
		for (int32 I = 1; I < Args.Num(); ++I)
		{
			Titles.Add(FCString::Atoi(*Args[I]));
		}
		if (Titles.Num() == 0)
		{
			Titles = { 0, 6 };
		}
		for (const int32 T : Titles)
		{
			Run->Shots.Add({ T, true });
			Run->Shots.Add({ T, false });
		}
		Begin();
	}

	void StartTrees(const TArray<FString>& Args)
	{
		Run = MakeShared<FRun>();
		Run->Out = Args.Num() ? Args[0] : FPaths::ProjectSavedDir() / TEXT("AITreeSnap");
		TArray<FString> Trees;
		for (int32 I = 1; I < Args.Num(); ++I)
		{
			Trees.Add(Args[I]);
		}
		if (Trees.Num() == 0)
		{
			Trees = { TEXT("CPU"), TEXT("Decide"), TEXT("DecideRing") };
		}
		for (const FString& T : Trees)
		{
			Run->Shots.Add({ 0, true, T });
			Run->Shots.Add({ 0, false, T });
		}
		Begin();
	}

	FAutoConsoleCommand TreeCommand(TEXT("NMAITree.Snap"), TEXT("NMAITree.Snap <out dir> [tree ...]: each CPU decision tree's Behavior Tree graph drawn offscreen as PNGs, then the editor quits"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&StartTrees));

	FAutoConsoleCommand Command(TEXT("NMStoryGraph.Snap"), TEXT("NMStoryGraph.Snap <out dir> [title ...]: each title's Story Graph drawn offscreen as PNGs, then the editor quits"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Start));
}
