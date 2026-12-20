// Championship story viewer tab: Tools > PRJ AKI > Championship Story Viewer.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STreeView.h"
#include "NMStoryViewerModel.h"

struct FNMViewLine
{
	FString Label;
	FString Value;
	FLinearColor Color = FLinearColor(0.85f, 0.85f, 0.85f);
	int32 Indent = 0;
	bool bHeader = false;
};

struct FNMChapterNode
{
	int32 Stage = -1;
	int32 Chapter = 0;
	FString Text;
	TArray<TSharedPtr<FNMChapterNode>> Children;
};

class SNMStoryViewer : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SNMStoryViewer) {}
		/** Several views can share one; a new one when none. */
		SLATE_ARGUMENT(TSharedPtr<FNMStoryViewerModel>, Model)
	SLATE_END_ARGS()

	enum EPanel : int32 { PanelChapter, PanelBlackboard, PanelBranch, PanelScenes, PanelPlayable, PanelEvents, PanelCount };

	void Construct(const FArguments& InArgs);
	virtual ~SNMStoryViewer() override;

	TSharedPtr<FNMStoryViewerModel> GetModel() const { return Model; }

	// The check drives these handlers too.
	void SelectTitle(int32 Title);
	void SelectChapter(int32 Chapter);
	void SelectPanel(int32 Panel);
	void SelectScene(int32 Scene, bool bPost);
	int32 GetTitle() const { return Title; }
	int32 GetChapter() const { return Chapter; }

	// Read by the check.
	int32 NumTitleItems() const { return TitleItems.Num(); }
	int32 NumChapterItems() const;
	int32 NumStageItems() const { return StageItems.Num(); }
	int32 NumBranchItems() const { return BranchItemCount; }
	int32 NumKeyItems() const { return KeyItems.Num(); }
	const TArray<TSharedPtr<FNMViewLine>>& GetBranchLines() const { return BranchLines; }
	const TArray<TSharedPtr<FNMViewLine>>& GetSceneLines() const { return SceneLines; }
	const FNMStoryBranchPreview& GetPreview() const { return LastPreview; }
	const FNMStoryPlayable& GetPlayable() const { return Model->LastPlayable; }
	void SetStatus(const FString& Text);
	FString GetStatus() const { return Status; }
	void RecomputePlayable();
	void Refresh();

private:
	TSharedRef<SWidget> MakeTopBar();
	TSharedRef<SWidget> MakeChapterTree();
	TSharedRef<SWidget> MakeLineList(TArray<TSharedPtr<FNMViewLine>>* Source, TSharedPtr<SListView<TSharedPtr<FNMViewLine>>>& OutList);
	TSharedRef<SWidget> MakeBlackboardPanel();
	TSharedRef<SWidget> MakeBranchPanel();
	TSharedRef<SWidget> MakeResultEditor();
	TSharedRef<SWidget> MakeScenesPanel();
	TSharedRef<SWidget> MakePlayablePanel();
	TSharedRef<ITableRow> MakeLineRow(TSharedPtr<FNMViewLine> Line, const TSharedRef<STableViewBase>& Owner);
	TSharedRef<ITableRow> MakeChapterRow(TSharedPtr<FNMChapterNode> Node, const TSharedRef<STableViewBase>& Owner);
	void GetChapterChildren(TSharedPtr<FNMChapterNode> Node, TArray<TSharedPtr<FNMChapterNode>>& Out);
	TSharedRef<ITableRow> MakeKeyRow(TSharedPtr<FNMStoryKeyInfo> Key, const TSharedRef<STableViewBase>& Owner);
	TSharedRef<ITableRow> MakeSceneRow(TSharedPtr<FNMStoryChapterScene> Use, const TSharedRef<STableViewBase>& Owner);

	void RebuildTree();
	void RebuildChapterLines();
	void RebuildKeys();
	void RebuildBranch();
	void RebuildScenes();
	void RebuildPlayableLines();
	void RebuildEvents();
	FString ChapterTag(int32 InChapter) const;
	void OnModelChanged();

	TSharedPtr<FNMStoryViewerModel> Model;
	FDelegateHandle ChangedHandle;
	int32 Title = 0;
	int32 Chapter = 0;
	int32 Panel = PanelChapter;
	int32 Scene = 0;
	bool bScenePost = false;
	bool bQuitAfterScene = true;
	FString Status;
	FString SlotName = TEXT("PRJAKISave");
	FString NewFlagName;
	FString NewFlagValue = TEXT("1");

	TArray<TSharedPtr<int32>> TitleItems;
	TArray<TSharedPtr<FNMChapterNode>> StageItems;
	TSharedPtr<STreeView<TSharedPtr<FNMChapterNode>>> Tree;
	TArray<TSharedPtr<FNMViewLine>> ChapterLines, BranchLines, SceneLines, PlayableLines, EventLines;
	TSharedPtr<SListView<TSharedPtr<FNMViewLine>>> ChapterList, BranchList, SceneList, PlayableList, EventList;
	int32 BranchItemCount = 0;
	TArray<TSharedPtr<FNMStoryKeyInfo>> KeyItems;
	TSharedPtr<SListView<TSharedPtr<FNMStoryKeyInfo>>> KeyList;
	TArray<TSharedPtr<FNMStoryChapterScene>> SceneItems;
	TSharedPtr<SListView<TSharedPtr<FNMStoryChapterScene>>> SceneUseList;
	FNMStoryBranchPreview LastPreview;
	bool bRefreshing = false;
};

/** Read by the check. */
namespace NMStoryViewerTab
{
	extern const FName Name;
	extern TWeakPtr<SNMStoryViewer> LastViewer;
	TSharedRef<class SDockTab> Spawn(const class FSpawnTabArgs& Args);
	void Open();
}
