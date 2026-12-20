
#include "NMStoryViewer.h"

#include "Framework/Docking/TabManager.h"
#include "Misc/Parse.h"
#include "Story/NMStorySubsystem.h"
#include "Story/NMStoryData.h"
#include "Editor.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SHeaderRow.h"
#include "Widgets/Views/STableRow.h"

#define LOCTEXT_NAMESPACE "NMStoryViewer"

const FName NMStoryViewerTab::Name(TEXT("NMStoryViewer"));
TWeakPtr<SNMStoryViewer> NMStoryViewerTab::LastViewer;

TSharedRef<SDockTab> NMStoryViewerTab::Spawn(const FSpawnTabArgs& Args)
{
	TSharedRef<SNMStoryViewer> Viewer = SNew(SNMStoryViewer);
	LastViewer = Viewer;
	return SNew(SDockTab).TabRole(ETabRole::NomadTab).Label(LOCTEXT("TabLabel", "Championship Story Viewer"))[Viewer];
}

void NMStoryViewerTab::Open()
{
	FGlobalTabmanager::Get()->TryInvokeTab(FTabId(Name));
}

namespace
{
	const FLinearColor ColText(0.86f, 0.86f, 0.86f);
	const FLinearColor ColHead(0.55f, 0.78f, 1.0f);
	const FLinearColor ColPass(0.36f, 0.86f, 0.42f);
	const FLinearColor ColFail(1.0f, 0.40f, 0.33f);
	const FLinearColor ColGrey(0.50f, 0.50f, 0.50f);
	const FLinearColor ColTaken(1.0f, 0.82f, 0.26f);
	const FLinearColor ColWarn(1.0f, 0.64f, 0.22f);

	FSlateFontInfo Font(int32 Size = 9) { return FCoreStyle::GetDefaultFontStyle("Regular", Size); }
	FSlateFontInfo Bold(int32 Size = 9) { return FCoreStyle::GetDefaultFontStyle("Bold", Size); }
	FSlateFontInfo Mono(int32 Size = 9) { return FCoreStyle::GetDefaultFontStyle("Mono", Size); }

	TSharedPtr<FNMViewLine> Line(const FString& Label, const FString& Value, const FLinearColor& Color = ColText, int32 Indent = 0)
	{
		TSharedPtr<FNMViewLine> L = MakeShared<FNMViewLine>();
		L->Label = Label;
		L->Value = Value;
		L->Color = Color;
		L->Indent = Indent;
		return L;
	}

	TSharedPtr<FNMViewLine> Head(const FString& Text, const FLinearColor& Color = ColHead)
	{
		TSharedPtr<FNMViewLine> L = Line(Text, FString(), Color);
		L->bHeader = true;
		return L;
	}

	FString GroupName(int32 G)
	{
		static const TCHAR* const Names[5] = { TEXT("Result"), TEXT("Clock"), TEXT("Placing"), TEXT("Hits"), TEXT("Choice") };
		return G >= 0 && G < 5 ? FString(Names[G]) : FString(TEXT("Fact"));
	}

	FString Join(const TArray<int32>& V)
	{
		TArray<FString> S;
		for (const int32 X : V)
		{
			S.Add(FString::FromInt(X));
		}
		return S.Num() ? FString::Join(S, TEXT(" ")) : FString(TEXT("none"));
	}

	/** The decision word's bits. */
	struct FBitName
	{
		uint32 Bit;
		const TCHAR* Name;
	};
	const FBitName DecisionBits[] = {
		{ 0x1, TEXT("slot 0 won") }, { 0x2, TEXT("slot 1 won") }, { 0x4, TEXT("slot 2 won") }, { 0x8, TEXT("slot 3 won") },
		{ 0x10, TEXT("slot 0 lost") }, { 0x20, TEXT("slot 1 lost") }, { 0x40, TEXT("slot 2 lost") }, { 0x80, TEXT("slot 3 lost") },
		{ 0x200, TEXT("side A (tag / handicap)") }, { 0x100, TEXT("side B (tag / handicap)") }, { 0x400, TEXT("the end record") },
		{ 0x2000, TEXT("submission") }, { 0x4000, TEXT("pinfall") }, { 0x8000, TEXT("time up") }, { 0x10000, TEXT("TKO") }, { 0x20000, TEXT("DQ") },
		{ 0x40000, TEXT("ladder: the prize reached") }, { 0x80000, TEXT("count-out") }, { 0x1000000, TEXT("Ironman: time up with a winner") },
		{ 0x2000000, TEXT("cage: escaped") },
	};
	/** FNMMatchFacts::EndBits. */
	const FBitName EndBitNames[] = {
		{ 0x4, TEXT("slot 0 bleeding") }, { 0x8, TEXT("slot 1 bleeding") }, { 0x10, TEXT("slot 2 bleeding") }, { 0x20, TEXT("slot 3 bleeding") },
		{ 0x40, TEXT("the announce table broke") }, { 0x1, TEXT("a single: slot 0's run-in came") }, { 0x2, TEXT("a single: slot 1's run-in came") },
	};

	FString TitleText(const UNMStoryDatabase* D, int32 T)
	{
		const UNMStoryGraph* Ti = D ? D->GetTitle(T) : nullptr;
		if (!Ti)
		{
			return FString::Printf(TEXT("%d"), T);
		}
		return FString::Printf(TEXT("%d: %s (%d chapters)%s"), T, *Ti->Name.ToString(), Ti->Chapters().Num(),
			T == 7 ? TEXT(" - hidden in the game (no Game Boy Color import)") : TEXT(""));
	}

	FString ChapterLabel(const UNMStoryChapterNode* Ch)
	{
		return Ch ? FString::Printf(TEXT("%d: %s"), Ch->Number, *Ch->Title.ToString()) : FString();
	}

	FString NextText(const UNMStoryNode* Next)
	{
		if (const UNMStoryChapterNode* C = Cast<UNMStoryChapterNode>(Next))
		{
			return FString::Printf(TEXT("chapter %s"), *ChapterLabel(C));
		}
		return Next ? Next->Describe() : FString(TEXT("(not wired)"));
	}

	FString Outcome(const UNMStoryOutcomeNode& B)
	{
		FString S = FString::Printf(TEXT("%s, %d WF$"), *NextText(B.Next), B.Prize);
		if (B.PostScene)
		{
			S += FString::Printf(TEXT(", scene %s after"), *B.PostScene->GetName());
		}
		if (B.Unlock == ENMStoryUnlock::Wrestler)
		{
			S += FString::Printf(TEXT(", unlocks %s"), *B.UnlockWrestler.GetAssetName());
		}
		else if (B.Unlock == ENMStoryUnlock::Belt)
		{
			S += FString::Printf(TEXT(", unlocks the %s belt"), *StaticEnum<ENMStoryTitle>()->GetDisplayNameTextByValue(int64(B.UnlockBelt)).ToString());
		}
		return S;
	}

	bool IsMissionFailed(const UNMStoryOutcomeNode& B)
	{
		const UNMStoryEndNode* E = Cast<UNMStoryEndNode>(B.Next);
		return !B.Next || (E && E->End == ENMStoryEnd::MissionFailed);
	}

	int32 ParseNumber(const FString& In)
	{
		FString S = In.TrimStartAndEnd();
		return S.StartsWith(TEXT("0x")) || S.StartsWith(TEXT("0X")) ? int32(FParse::HexNumber(*S.Mid(2))) : FCString::Atoi(*S);
	}
}

class SNMKeyRow : public SMultiColumnTableRow<TSharedPtr<FNMStoryKeyInfo>>
{
public:
	SLATE_BEGIN_ARGS(SNMKeyRow) {}
		SLATE_ARGUMENT(TSharedPtr<FNMStoryKeyInfo>, Key)
		SLATE_ARGUMENT(TSharedPtr<FNMStoryViewerModel>, Model)
		SLATE_ARGUMENT(TWeakPtr<SNMStoryViewer>, Viewer)
	SLATE_END_ARGS()

	void Construct(const FArguments& A, const TSharedRef<STableViewBase>& Owner)
	{
		Key = A._Key;
		Model = A._Model;
		Viewer = A._Viewer;
		SMultiColumnTableRow<TSharedPtr<FNMStoryKeyInfo>>::Construct(FSuperRowType::FArguments().Padding(FMargin(1)), Owner);
	}

	virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
	{
		const FName K = Key->Key;
		TSharedPtr<FNMStoryViewerModel> M = Model;
		if (Column == TEXT("Key"))
		{
			return SNew(STextBlock).Text(FText::FromName(K)).Font(Bold()).AutoWrapText(true).ColorAndOpacity(Key->bSaved ? ColHead : ColText).ToolTipText(FText::FromString(Key->Description));
		}
		if (Column == TEXT("Value"))
		{
			TWeakPtr<SNMStoryViewer> V = Viewer;
			return SNew(SMultiLineEditableTextBox)
				.Font(Mono())
				.AutoWrapText(true)
				.ModiferKeyForNewLine(EModifierKey::Shift)
				.SelectAllTextWhenFocused(true)
				.RevertTextOnEscape(true)
				.Text_Lambda([M, K]() { return FText::FromString(M->Story()->GetValue(K)); })
				.OnTextCommitted_Lambda([M, K, V](const FText& T, ETextCommit::Type How)
				{
					const FString New = T.ToString();
					if (How == ETextCommit::OnCleared || New == M->Story()->GetValue(K))
					{
						return;
					}
					const bool bOk = M->Story()->SetValue(K, New);
					if (TSharedPtr<SNMStoryViewer> Pinned = V.Pin())
					{
						Pinned->SetStatus(bOk ? FString::Printf(TEXT("%s = %s (SetValue; GetValue now '%s')"), *K.ToString(), *New, *M->Story()->GetValue(K))
							: FString::Printf(TEXT("%s: '%s' does not read (SetValue false)"), *K.ToString(), *New));
					}
					M->Changed();
				});
		}
		if (Column == TEXT("Type"))
		{
			return SNew(STextBlock).Text(FText::FromString(StaticEnum<ENMStoryKeyType>()->GetNameStringByValue(int64(Key->Type)))).Font(Font());
		}
		if (Column == TEXT("Saved"))
		{
			return SNew(STextBlock).Text(Key->bSaved ? LOCTEXT("Yes", "saved") : FText::GetEmpty()).Font(Font()).ColorAndOpacity(ColHead);
		}
		return SNew(STextBlock).Text(FText::FromString(Key->Description)).Font(Font()).AutoWrapText(true).ColorAndOpacity(ColGrey);
	}

private:
	TSharedPtr<FNMStoryKeyInfo> Key;
	TSharedPtr<FNMStoryViewerModel> Model;
	TWeakPtr<SNMStoryViewer> Viewer;
};

void SNMStoryViewer::Construct(const FArguments& InArgs)
{
	Model = InArgs._Model.IsValid() ? InArgs._Model : MakeShared<FNMStoryViewerModel>();
	ChangedHandle = Model->OnChanged.AddSP(this, &SNMStoryViewer::OnModelChanged);
	const UNMStoryDatabase* D = Model->Data();
	for (int32 T = 0; D && T < D->Titles.Num(); ++T)
	{
		TitleItems.Add(MakeShared<int32>(T));
	}
	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(FMargin(6))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeTopBar()
			]
			+ SVerticalBox::Slot().FillHeight(1.f).Padding(FMargin(0, 6, 0, 4))
			[
				SNew(SSplitter)
				+ SSplitter::Slot().Value(0.25f)
				[
					MakeChapterTree()
				]
				+ SSplitter::Slot().Value(0.75f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
					[
						SNew(SSegmentedControl<int32>)
						.Value_Lambda([this]() { return Panel; })
						.OnValueChanged_Lambda([this](int32 P) { SelectPanel(P); })
						+ SSegmentedControl<int32>::Slot(PanelChapter).Text(LOCTEXT("PChapter", "Chapter"))
						+ SSegmentedControl<int32>::Slot(PanelBlackboard).Text(LOCTEXT("PBlackboard", "Blackboard"))
						+ SSegmentedControl<int32>::Slot(PanelBranch).Text(LOCTEXT("PBranch", "Branch"))
						+ SSegmentedControl<int32>::Slot(PanelScenes).Text(LOCTEXT("PScenes", "Scenes"))
						+ SSegmentedControl<int32>::Slot(PanelPlayable).Text(LOCTEXT("PPlayable", "Playable"))
						+ SSegmentedControl<int32>::Slot(PanelEvents).Text(LOCTEXT("PEvents", "Events"))
					]
					+ SVerticalBox::Slot().FillHeight(1.f).Padding(FMargin(0, 6, 0, 0))
					[
						SNew(SWidgetSwitcher)
						.WidgetIndex_Lambda([this]() { return Panel; })
						+ SWidgetSwitcher::Slot()[MakeLineList(&ChapterLines, ChapterList)]
						+ SWidgetSwitcher::Slot()[MakeBlackboardPanel()]
						+ SWidgetSwitcher::Slot()[MakeBranchPanel()]
						+ SWidgetSwitcher::Slot()[MakeScenesPanel()]
						+ SWidgetSwitcher::Slot()[MakePlayablePanel()]
						+ SWidgetSwitcher::Slot()[MakeLineList(&EventLines, EventList)]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Font(Font())
				.AutoWrapText(true)
				.ColorAndOpacity(ColTaken)
				.Text_Lambda([this]() { return FText::FromString(Status); })
			]
		]
	];
	if (!Model->bHavePlayable)
	{
		Model->LastPlayable = Model->ComputePlayable();
		Model->bHavePlayable = true;
	}
	SelectTitle(0);
}

SNMStoryViewer::~SNMStoryViewer()
{
	if (Model.IsValid())
	{
		Model->OnChanged.Remove(ChangedHandle);
	}
}

void SNMStoryViewer::SetStatus(const FString& Text)
{
	Status = Text;
	UE_LOG(LogNMStoryViewer, Display, TEXT("NMSTORYVIEW %s"), *Text);
}

TSharedRef<SWidget> SNMStoryViewer::MakeTopBar()
{
	auto Field = [](const FText& Label, float Width, TFunction<FString()> Get, TFunction<void(const FString&)> Set) -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(8, 0, 4, 0))
			[
				SNew(STextBlock).Text(Label).Font(Font())
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(Width)
				[
					SNew(SEditableTextBox)
					.Font(Font())
					.Text_Lambda([Get]() { return FText::FromString(Get()); })
					.OnTextCommitted_Lambda([Set](const FText& T, ETextCommit::Type) { Set(T.ToString().TrimStartAndEnd()); })
				]
			];
	};
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0, 0, 6, 0))
			[
				SNew(STextBlock).Text(LOCTEXT("Title", "Title")).Font(Bold(10))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).MaxWidth(430.f)
			[
				SNew(SBox).MinDesiredWidth(180.f)
				[
					SNew(SComboBox<TSharedPtr<int32>>)
					.OptionsSource(&TitleItems)
					.OnGenerateWidget_Lambda([this](TSharedPtr<int32> T) { return SNew(STextBlock).Text(FText::FromString(TitleText(Model->Data(), *T))).Font(Font()); })
					.OnSelectionChanged_Lambda([this](TSharedPtr<int32> T, ESelectInfo::Type How)
					{
						if (T.IsValid() && How != ESelectInfo::Direct)
						{
							SelectTitle(*T);
						}
					})
					[
						SNew(STextBlock).Font(Font()).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.ToolTipText_Lambda([this]() { return FText::FromString(TitleText(Model->Data(), Title)); })
						.Text_Lambda([this]() { return FText::FromString(TitleText(Model->Data(), Title)); })
					]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(8, 0, 0, 0))
			[
				SNew(SButton).Text(LOCTEXT("OpenGraph", "Open in the Story Graph"))
				.ToolTipText(LOCTEXT("OpenGraphTip", "Opens this title's story graph in its editor"))
				.OnClicked_Lambda([this]()
				{
					const UNMStoryDatabase* D = Model->Data();
					if (UNMStoryGraph* G = D ? const_cast<UNMStoryGraph*>(D->GetTitle(Title)) : nullptr)
					{
						if (GEditor)
						{
							GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(G);
						}
					}
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(12, 0, 0, 0))
			[
				SNew(STextBlock).Font(Bold(11)).AutoWrapText(true).ColorAndOpacity(ColTaken).Text_Lambda([this]()
				{
					const UNMStoryChapterNode* Ch = Model->Data() ? Model->Data()->FindChapter(Chapter) : nullptr;
					return FText::FromString(Ch ? FString::Printf(TEXT("Chapter %s"), *ChapterLabel(Ch)) : FString());
				})
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 6, 0, 0))
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot()
			[
				Field(LOCTEXT("Player", "Player"), 110, [this]() { return Model->PlayerRow; }, [this](const FString& S) { Model->PlayerRow = S; })
			]
			+ SWrapBox::Slot()
			[
				Field(LOCTEXT("Partner", "Partner"), 110, [this]() { return Model->PartnerRow; }, [this](const FString& S) { Model->PartnerRow = S; })
			]
			+ SWrapBox::Slot()
			[
				Field(LOCTEXT("Rival", "Rival"), 110, [this]() { return Model->RivalText; }, [this](const FString& S) { Model->RivalText = S; })
			]
			+ SWrapBox::Slot()
			[
				Field(LOCTEXT("Choice", "Choice"), 34, [this]() { return FString::FromInt(Model->BootChoice); }, [this](const FString& S) { Model->BootChoice = ParseNumber(S); })
			]
			+ SWrapBox::Slot().Padding(FMargin(8, 0, 0, 0))
			[
				SNew(SButton)
				.Text(LOCTEXT("SetFromChapter", "Set from chapter"))
				.ToolTipText(LOCTEXT("SetFromChapterTip", "UNMStorySubsystem::BootChapter on the viewer's story: the chapter's title started as Select would (Player; the Tag Team title's Partner), Rival if given, the chapter at its own stage with Choice, its match set up (or its branch taken when the choice skips it). The globals are kept."))
				.OnClicked_Lambda([this]()
				{
					FString Msg;
					Model->SetFromChapter(Chapter, Msg);
					SetStatus(Msg);
					return FReply::Handled();
				})
			]
			+ SWrapBox::Slot().Padding(FMargin(4, 0, 0, 0))
			[
				SNew(SButton)
				.Text(LOCTEXT("Reset", "Reset"))
				.ToolTipText(LOCTEXT("ResetTip", "A new blackboard and a new save's globals"))
				.OnClicked_Lambda([this]()
				{
					Model->Reset();
					SetStatus(TEXT("the blackboard reset (a new save's globals)"));
					return FReply::Handled();
				})
			]
			+ SWrapBox::Slot()
			[
				Field(LOCTEXT("Slot", "Save slot"), 110, [this]() { return SlotName; }, [this](const FString& S) { SlotName = S; })
			]
			+ SWrapBox::Slot().Padding(FMargin(4, 0, 0, 0))
			[
				SNew(SButton)
				.Text(LOCTEXT("Load", "Load (read only)"))
				.ToolTipText(LOCTEXT("LoadTip", "The save slot read into a copy (UGameplayStatics::LoadGameFromSlot) and its story record taken by EnterMode. The file is never written."))
				.OnClicked_Lambda([this]()
				{
					FString Msg;
					Model->LoadFromSlot(SlotName, Msg);
					SetStatus(Msg);
					return FReply::Handled();
				})
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 6, 0, 0))
		[
			SNew(STextBlock).Font(Font()).ColorAndOpacity(ColHead).AutoWrapText(true).Text_Lambda([this]()
			{
				const FNMStoryBlackboard& B = Model->BB();
				return FText::FromString(FString::Printf(TEXT("The viewer's story (%s): chapter %d, title %d, stage %d, screen state %d, choice %d, retries %d, WF$ %d | player %s, partner %s, rival %s, rival's partner %s | match type %u, %d entrants, slots %d %d %d %d (ids)"),
					*Model->StorySource, B.Record.Chapter, B.Title, B.Stage, B.ScreenState, B.Choice, B.Retries, B.Record.Earnings, *FNMStoryViewerModel::WhoText(B.Cast(0)),
					*FNMStoryViewerModel::WhoText(B.Cast(1)), *FNMStoryViewerModel::WhoText(B.Cast(2)), *FNMStoryViewerModel::WhoText(B.Cast(3)), B.KindWord, B.EntrantCount,
					B.Slots[0].Id, B.Slots[1].Id, B.Slots[2].Id, B.Slots[3].Id));
			})
		];
}

TSharedRef<SWidget> SNMStoryViewer::MakeChapterTree()
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
		.Padding(FMargin(2))
		[
			SAssignNew(Tree, STreeView<TSharedPtr<FNMChapterNode>>)
			.TreeItemsSource(&StageItems)
			.SelectionMode(ESelectionMode::Single)
			.OnGenerateRow(this, &SNMStoryViewer::MakeChapterRow)
			.OnGetChildren(this, &SNMStoryViewer::GetChapterChildren)
			.OnSelectionChanged_Lambda([this](TSharedPtr<FNMChapterNode> N, ESelectInfo::Type How)
			{
				if (N.IsValid() && N->Chapter > 0 && How != ESelectInfo::Direct)
				{
					SelectChapter(N->Chapter);
				}
			})
		];
}

TSharedRef<SWidget> SNMStoryViewer::MakeLineList(TArray<TSharedPtr<FNMViewLine>>* Source, TSharedPtr<SListView<TSharedPtr<FNMViewLine>>>& OutList)
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
		.Padding(FMargin(4))
		[
			SAssignNew(OutList, SListView<TSharedPtr<FNMViewLine>>)
			.ListItemsSource(Source)
			.SelectionMode(ESelectionMode::None)
			.OnGenerateRow(this, &SNMStoryViewer::MakeLineRow)
		];
}

TSharedRef<ITableRow> SNMStoryViewer::MakeLineRow(TSharedPtr<FNMViewLine> L, const TSharedRef<STableViewBase>& Owner)
{
	if (L->bHeader)
	{
		return SNew(STableRow<TSharedPtr<FNMViewLine>>, Owner)
			.Padding(FMargin(2, 7, 2, 2))
			[
				SNew(STextBlock).Text(FText::FromString(L->Label)).Font(Bold(10)).AutoWrapText(true).ColorAndOpacity(L->Color)
			];
	}
	return SNew(STableRow<TSharedPtr<FNMViewLine>>, Owner)
		.Padding(FMargin(2.f + 18.f * L->Indent, 1, 2, 1))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox)
				.WidthOverride(L->Label.IsEmpty() ? 0.f : 150.f)
				.Visibility(L->Label.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
				.Padding(FMargin(0, 0, 6, 0))
				[
					SNew(STextBlock).Text(FText::FromString(L->Label)).Font(Bold()).AutoWrapText(true).ColorAndOpacity(L->Indent ? L->Color : ColHead)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(STextBlock).Text(FText::FromString(L->Value)).Font(Font()).AutoWrapText(true).ColorAndOpacity(L->Color)
			]
		];
}

TSharedRef<ITableRow> SNMStoryViewer::MakeChapterRow(TSharedPtr<FNMChapterNode> Node, const TSharedRef<STableViewBase>& Owner)
{
	FLinearColor Color = Node->Chapter > 0 ? ColText : ColHead;
	FString Text = Node->Text;
	if (Node->Chapter > 0 && Model->bHavePlayable)
	{
		const bool* bFull = Model->LastPlayable.ChapterInFull.Find(Node->Chapter);
		const FNMStoryCastCheck* M = Model->LastPlayable.Match.Find(Node->Chapter);
		if (bFull && *bFull)
		{
			Color = ColPass;
		}
		else if (M && M->InFull())
		{
			Color = ColWarn;
		}
		Text += ChapterTag(Node->Chapter);
	}
	return SNew(STableRow<TSharedPtr<FNMChapterNode>>, Owner)
		[
			SNew(STextBlock).Text(FText::FromString(Text)).Font(Node->Chapter > 0 ? Font() : Bold()).AutoWrapText(true).ColorAndOpacity(Color)
		];
}

void SNMStoryViewer::GetChapterChildren(TSharedPtr<FNMChapterNode> Node, TArray<TSharedPtr<FNMChapterNode>>& Out)
{
	Out = Node->Children;
}

FString SNMStoryViewer::ChapterTag(int32 InChapter) const
{
	const bool* bFull = Model->LastPlayable.ChapterInFull.Find(InChapter);
	const FNMStoryCastCheck* M = Model->LastPlayable.Match.Find(InChapter);
	return bFull && *bFull ? FString(TEXT("   [in full]")) : M && M->InFull() ? FString(TEXT("   [match]")) : FString();
}

int32 SNMStoryViewer::NumChapterItems() const
{
	int32 N = 0;
	for (const TSharedPtr<FNMChapterNode>& S : StageItems)
	{
		N += S->Children.Num();
	}
	return N;
}

TSharedRef<SWidget> SNMStoryViewer::MakeBlackboardPanel()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 0, 0, 4))
		[
			SNew(STextBlock).Font(Font()).AutoWrapText(true).ColorAndOpacity(ColGrey)
			.Text(LOCTEXT("BBHelp", "Every key of the story's blackboard by name (UNMStorySubsystem::GetKeys / GetValue / SetValue): the saved record, the story's unsaved keys, the match context, the scene's cast, the save's globals and the named flags. Enter commits a value; a value that does not read is refused. Cast keys read Row:Costume or #<hex id>:Costume. Blue keys are kept in the save; the viewer never writes a save file."))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 0, 0, 4))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(LOCTEXT("FlagLabel", "New flag   Flag.")).Font(Font())
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(160)
				[
					SNew(SEditableTextBox).Font(Font())
					.Text_Lambda([this]() { return FText::FromString(NewFlagName); })
					.OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type) { NewFlagName = T.ToString().TrimStartAndEnd(); })
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6, 0))
			[
				SNew(STextBlock).Text(LOCTEXT("FlagEq", "=")).Font(Font())
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(60)
				[
					SNew(SEditableTextBox).Font(Font())
					.Text_Lambda([this]() { return FText::FromString(NewFlagValue); })
					.OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type) { NewFlagValue = T.ToString().TrimStartAndEnd(); })
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(6, 0))
			[
				SNew(SButton)
				.Text(LOCTEXT("SetFlag", "Set flag"))
				.OnClicked_Lambda([this]()
				{
					if (!NewFlagName.IsEmpty())
					{
						const FName K(*(TEXT("Flag.") + NewFlagName));
						const bool bOk = Model->Story()->SetValue(K, NewFlagValue);
						SetStatus(FString::Printf(TEXT("%s = %s (%s)"), *K.ToString(), *Model->Story()->GetValue(K), bOk ? TEXT("SetValue") : TEXT("refused")));
						Model->Changed();
					}
					return FReply::Handled();
				})
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
			[
				SAssignNew(KeyList, SListView<TSharedPtr<FNMStoryKeyInfo>>)
				.ListItemsSource(&KeyItems)
				.SelectionMode(ESelectionMode::None)
				.OnGenerateRow(this, &SNMStoryViewer::MakeKeyRow)
				.HeaderRow
				(
					SNew(SHeaderRow)
					+ SHeaderRow::Column(TEXT("Key")).DefaultLabel(LOCTEXT("ColKey", "Key")).FillWidth(0.21f)
					+ SHeaderRow::Column(TEXT("Value")).DefaultLabel(LOCTEXT("ColValue", "Value")).FillWidth(0.33f)
					+ SHeaderRow::Column(TEXT("Type")).DefaultLabel(LOCTEXT("ColType", "Type")).FillWidth(0.07f)
					+ SHeaderRow::Column(TEXT("Saved")).DefaultLabel(LOCTEXT("ColSaved", "Saved")).FillWidth(0.07f)
					+ SHeaderRow::Column(TEXT("NM")).DefaultLabel(LOCTEXT("ColNM", "No Mercy")).FillWidth(0.32f)
				)
			]
		];
}

TSharedRef<ITableRow> SNMStoryViewer::MakeKeyRow(TSharedPtr<FNMStoryKeyInfo> Key, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(SNMKeyRow, Owner).Key(Key).Model(Model).Viewer(StaticCastSharedRef<SNMStoryViewer>(AsShared()));
}

TSharedRef<SWidget> SNMStoryViewer::MakeResultEditor()
{
	auto NumBox =[this](const FText& Label, TFunction<int32()> Get, TFunction<void(int32)> Set, float Width) -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0, 0, 4, 0))
			[
				SNew(STextBlock).Text(Label).Font(Font())
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0, 0, 10, 0))
			[
				SNew(SBox).WidthOverride(Width)
				[
					SNew(SNumericEntryBox<int32>)
					.AllowSpin(false)
					.Font(Font())
					.Value_Lambda([Get]() { return TOptional<int32>(Get()); })
					.OnValueCommitted_Lambda([this, Set](int32 V, ETextCommit::Type) { Set(V); Model->Changed(); })
				]
			];
	};
	auto HexBox = [this](TFunction<uint32()> Get, TFunction<void(uint32)> Set) -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride(120)
			[
				SNew(SEditableTextBox)
				.Font(Mono())
				.Text_Lambda([Get]() { return FText::FromString(FString::Printf(TEXT("%u"), Get())); })
				.OnTextCommitted_Lambda([this, Set](const FText& T, ETextCommit::Type)
				{
					Set(uint32(ParseNumber(T.ToString().StartsWith(TEXT("0x")) ? T.ToString() : TEXT("0x") + T.ToString())));
					Model->Changed();
				})
			];
	};
	auto BitBoxes = [this](const FBitName* Table, int32 Count, TFunction<uint32()> Get, TFunction<void(uint32)> Set) -> TSharedRef<SWidget>
	{
		TSharedRef<SWrapBox> Box = SNew(SWrapBox).UseAllottedSize(true);
		for (int32 I = 0; I < Count; ++I)
		{
			const uint32 Bit = Table[I].Bit;
			Box->AddSlot().Padding(FMargin(2, 1, 10, 1)).FillLineWhenSizeLessThan(200.f)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([Get, Bit]() { return (Get() & Bit) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this, Get, Set, Bit](ECheckBoxState S)
				{
					Set(S == ECheckBoxState::Checked ? (Get() | Bit) : (Get() & ~Bit));
					Model->Changed();
				})
				[
					SNew(STextBlock).Font(Font()).AutoWrapText(true).Text(FText::FromString(FString(Table[I].Name)))
				]
			];
		}
		return Box;
	};
	auto HitGrid = [this](int32* Cells) -> TSharedRef<SWidget>
	{
		TSharedRef<SGridPanel> G = SNew(SGridPanel);
		for (int32 V = 0; V < 4; ++V)
		{
			G->AddSlot(V + 1, 0).Padding(FMargin(2)).HAlign(HAlign_Center)
			[
				SNew(STextBlock).Font(Font()).ColorAndOpacity(ColGrey).Text(FText::FromString(FString::Printf(TEXT("on slot %d"), V)))
			];
		}
		for (int32 A = 0; A < 4; ++A)
		{
			G->AddSlot(0, A + 1).Padding(FMargin(2, 2, 8, 2)).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Font()).ColorAndOpacity(ColGrey).Text(FText::FromString(FString::Printf(TEXT("slot %d"), A)))
			];
			for (int32 V = 0; V < 4; ++V)
			{
				int32* Cell = Cells + A * 4 + V;
				G->AddSlot(V + 1, A + 1).Padding(FMargin(1))
				[
					SNew(SBox).WidthOverride(44)
					[
						SNew(SNumericEntryBox<int32>)
						.AllowSpin(false)
						.Font(Font())
						.Value_Lambda([Cell]() { return TOptional<int32>(*Cell); })
						.OnValueCommitted_Lambda([this, Cell](int32 X, ETextCommit::Type) { *Cell = X; Model->Changed(); })
					]
				];
			}
		}
		return G;
	};
	auto Heading = [](const FText& T) -> TSharedRef<SWidget>
	{
		return SNew(STextBlock).Text(T).Font(Bold(10)).AutoWrapText(true).ColorAndOpacity(ColHead);
	};
	FNMStoryViewerModel* M = Model.Get();
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			Heading(LOCTEXT("ResultHead", "The match result: what the outcomes' conditions read"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 4))
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot().VAlign(VAlign_Center).Padding(FMargin(0, 2, 6, 2))
			[
				SNew(STextBlock).Font(Font()).Text(LOCTEXT("Decision", "Decision (D_800A10EC)"))
			]
			+ SWrapBox::Slot().Padding(FMargin(0, 2, 10, 2))
			[
				HexBox([M]() { return uint32(M->Result.Decision); }, [M](uint32 V) { M->Result.Decision = int32(V); })
			]
			+ SWrapBox::Slot().Padding(FMargin(0, 2))
			[
				SNew(SButton).Text(LOCTEXT("Clear", "Clear the result")).OnClicked_Lambda([this, M]()
				{
					M->Result = FNMMatchSetup();
					M->Result.Decision = 0;
					M->Changed();
					return FReply::Handled();
				})
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			BitBoxes(DecisionBits, int32(UE_ARRAY_COUNT(DecisionBits)), [M]() { return uint32(M->Result.Decision); }, [M](uint32 V) { M->Result.Decision = int32(V); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 6))
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot()[NumBox(LOCTEXT("WinnerTeam", "WinnerTeam"), [M]() { return M->Result.WinnerTeam; }, [M](int32 V) { M->Result.WinnerTeam = FMath::Clamp(V, -1, 1); }, 44)]
			+ SWrapBox::Slot()[NumBox(LOCTEXT("Minutes", "Minutes (D_8009FDF2)"), [M]() { return M->Result.ResultMinutes; }, [M](int32 V) { M->Result.ResultMinutes = FMath::Max(V, 0); }, 44)]
			+ SWrapBox::Slot()[NumBox(LOCTEXT("Seconds", "Seconds"), [M]() { return M->Result.ResultSeconds; }, [M](int32 V) { M->Result.ResultSeconds = FMath::Clamp(V, 0, 59); }, 44)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 6, 0, 2))
		[
			Heading(LOCTEXT("FactsHead", "The match's facts (FNMMatchFacts; without them the conditions read no hits, no venue, no end bits)"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot().Padding(FMargin(0, 0, 12, 0))
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([M]() { return M->Result.Facts.bValid ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([M](ECheckBoxState S) { M->Result.Facts.bValid = S == ECheckBoxState::Checked; M->Changed(); })
				[
					SNew(STextBlock).Font(Font()).Text(LOCTEXT("Valid", "bValid (a decided match)"))
				]
			]
			+ SWrapBox::Slot()[NumBox(LOCTEXT("EndVenue", "Ended in venue (D_8009FDF1; 0x17 = 23)"), [M]() { return M->Result.Facts.EndVenue; }, [M](int32 V) { M->Result.Facts.EndVenue = V; }, 44)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 4))
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot().VAlign(VAlign_Center).Padding(FMargin(0, 2, 6, 2))
			[
				SNew(STextBlock).Font(Font()).Text(LOCTEXT("EndBits", "End bits (D_8009FE68)"))
			]
			+ SWrapBox::Slot().Padding(FMargin(0, 2))
			[
				HexBox([M]() { return uint32(M->Result.Facts.EndBits); }, [M](uint32 V) { M->Result.Facts.EndBits = int32(V); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			BitBoxes(EndBitNames, int32(UE_ARRAY_COUNT(EndBitNames)), [M]() { return uint32(M->Result.Facts.EndBits); }, [M](uint32 V) { M->Result.Facts.EndBits = int32(V); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 6, 0, 0))
		[
			SNew(STextBlock).Font(Bold()).AutoWrapText(true).Text(LOCTEXT("Hits", "Hits (D_8009FDF8), attacker by victim"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SScrollBox).Orientation(Orient_Horizontal)
			+ SScrollBox::Slot()[HitGrid(M->Result.Facts.Hits)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 6, 0, 0))
		[
			SNew(STextBlock).Font(Bold()).AutoWrapText(true).Text(LOCTEXT("WHits", "Weapon hits (D_8009FE38), attacker by victim"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SScrollBox).Orientation(Orient_Horizontal)
			+ SScrollBox::Slot()[HitGrid(M->Result.Facts.WeaponHits)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 8, 0, 2))
		[
			Heading(LOCTEXT("RumbleHead", "A Royal Rumble's placing"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot()[NumBox(LOCTEXT("Elim0", "Eliminations made: slot 0"), [M]() { return M->Result.Facts.RumbleEliminationsMade[0]; }, [M](int32 V) { M->Result.Facts.RumbleEliminationsMade[0] = V; }, 44)]
			+ SWrapBox::Slot()[NumBox(LOCTEXT("Elim1", "slot 1"), [M]() { return M->Result.Facts.RumbleEliminationsMade[1]; }, [M](int32 V) { M->Result.Facts.RumbleEliminationsMade[1] = V; }, 44)]
			+ SWrapBox::Slot()[NumBox(LOCTEXT("Elim2", "slot 2"), [M]() { return M->Result.Facts.RumbleEliminationsMade[2]; }, [M](int32 V) { M->Result.Facts.RumbleEliminationsMade[2] = V; }, 44)]
			+ SWrapBox::Slot()[NumBox(LOCTEXT("Elim3", "slot 3"), [M]() { return M->Result.Facts.RumbleEliminationsMade[3]; }, [M](int32 V) { M->Result.Facts.RumbleEliminationsMade[3] = V; }, 44)]
			+ SWrapBox::Slot()[NumBox(LOCTEXT("RumbleEntrants", "Facts' entrants"), [M]() { return M->Result.Facts.RumbleEntrants; }, [M](int32 V) { M->Result.Facts.RumbleEntrants = V; }, 44)]
			+ SWrapBox::Slot()[NumBox(LOCTEXT("MatchEntrants", "Match.Entrants (the key the placing reads)"), [M]() { return M->BB().EntrantCount; }, [M](int32 V) { M->Story()->SetValue(TEXT("Match.Entrants"), FString::FromInt(V)); }, 44)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 8, 0, 2))
		[
			Heading(LOCTEXT("KeysHead", "The story's keys the conditions read (the Blackboard panel edits them all)"))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot()[NumBox(LOCTEXT("ChoiceKey", "Story.Choice (D_80097ED2)"), [M]() { return M->BB().Choice; }, [M](int32 V) { M->Story()->SetValue(TEXT("Story.Choice"), FString::FromInt(V)); }, 44)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 2))
		[
			SNew(STextBlock).Font(Font()).AutoWrapText(true).ColorAndOpacity(ColGrey).Text_Lambda([M]()
			{
				const FNMStoryBlackboard& B = M->BB();
				TArray<FString> S;
				for (int32 K = 0; K < 4; ++K)
				{
					S.Add(B.Slots[K].Id > 0 ? FString::Printf(TEXT("slot %d %s"), K, *M->NameOf(B.Slots[K].Id)) : FString::Printf(TEXT("slot %d -"), K));
				}
				return FText::FromString(FString::Printf(TEXT("match type %u; %s; the player %s, the rival %s (Cast.*); completion from Global.ChaptersSeen"), B.KindWord,
					*FString::Join(S, TEXT(", ")), *M->NameOf(B.Player()), *M->NameOf(B.Rival())));
			})
		];
}

TSharedRef<SWidget> SNMStoryViewer::MakeBranchPanel()
{
	return SNew(SSplitter)
		+ SSplitter::Slot().Value(0.45f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
			.Padding(FMargin(6))
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					MakeResultEditor()
				]
			]
		]
		+ SSplitter::Slot().Value(0.55f)
		[
			MakeLineList(&BranchLines, BranchList)
		];
}

TSharedRef<ITableRow> SNMStoryViewer::MakeSceneRow(TSharedPtr<FNMStoryChapterScene> Use, const TSharedRef<STableViewBase>& Owner)
{
	const FString Text = Use->bPost ? FString::Printf(TEXT("Scene %d: after the match (rows %s)"), Use->Scene, *Join(Use->Rows))
		: FString::Printf(TEXT("Scene %d: before the match"), Use->Scene);
	const bool bFull = Model->LastPlayable.SceneInFull.FindRef(Use->Scene);
	return SNew(STableRow<TSharedPtr<FNMStoryChapterScene>>, Owner)
		[
			SNew(STextBlock).Text(FText::FromString(Text + (bFull ? TEXT("   [in full]") : TEXT("")))).Font(Font()).AutoWrapText(true).ColorAndOpacity(bFull ? ColPass : ColText)
		];
}

TSharedRef<SWidget> SNMStoryViewer::MakeScenesPanel()
{
	return SNew(SSplitter)
		+ SSplitter::Slot().Value(0.3f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
			[
				SAssignNew(SceneUseList, SListView<TSharedPtr<FNMStoryChapterScene>>)
				.ListItemsSource(&SceneItems)
				.SelectionMode(ESelectionMode::Single)
				.OnGenerateRow(this, &SNMStoryViewer::MakeSceneRow)
				.OnSelectionChanged_Lambda([this](TSharedPtr<FNMStoryChapterScene> U, ESelectInfo::Type How)
				{
					if (U.IsValid() && How != ESelectInfo::Direct)
					{
						SelectScene(U->Scene, U->bPost);
					}
				})
			]
		]
		+ SSplitter::Slot().Value(0.7f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 0, 0, 4))
			[
				SNew(SWrapBox).UseAllottedSize(true)
				+ SWrapBox::Slot().Padding(FMargin(0, 0, 6, 0))
				[
					SNew(SButton)
					.Text(LOCTEXT("Play", "Play the scene (game process)"))
					.ToolTipText(LOCTEXT("PlayTip", "Starts the game on the front end with the viewer's blackboard set key by key (NMStory.Set) and presses Continue (NMStory.Press 0): the game's own SceneStarted, director (the chapter's arena map with ?NMScene=) and scene player. The process runs -unattended: no save file is read or written."))
					.IsEnabled_Lambda([this]() { return Scene > 0 && FNMStoryViewerModel::SequenceExists(Scene); })
					.OnClicked_Lambda([this]()
					{
						FString Msg;
						Model->PlayScene(Chapter, Scene, bScenePost, bQuitAfterScene, FString(), false, Msg);
						SetStatus(Msg);
						RebuildScenes();
						return FReply::Handled();
					})
				]
				+ SWrapBox::Slot().Padding(FMargin(0, 0, 6, 0))
				[
					SNew(SButton)
					.Text(LOCTEXT("Sequencer", "Open in Sequencer"))
					.IsEnabled_Lambda([this]() { return Scene > 0 && FNMStoryViewerModel::SequenceExists(Scene); })
					.OnClicked_Lambda([this]()
					{
						FString Msg;
						Model->OpenInSequencer(Scene, Msg);
						SetStatus(Msg);
						return FReply::Handled();
					})
				]
				+ SWrapBox::Slot().Padding(FMargin(6, 2)).FillLineWhenSizeLessThan(420.f)
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([this]() { return bQuitAfterScene ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this](ECheckBoxState S) { bQuitAfterScene = S == ECheckBoxState::Checked; })
					[
						SNew(STextBlock).Font(Font()).AutoWrapText(true).Text(LOCTEXT("QuitAfter", "Quit the game when the scene has ended (-NMStorySceneExit)"))
					]
				]
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				MakeLineList(&SceneLines, SceneList)
			]
		];
}

TSharedRef<SWidget> SNMStoryViewer::MakePlayablePanel()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0, 0, 0, 4))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("Recompute", "Compute again"))
				.ToolTipText(LOCTEXT("RecomputeTip", "For every chapter: a story started as Set from chapter would (Player, Partner, Rival, Choice; the viewer's save's champions), its match set up and each of its scenes cast on copies; a cast is in full when every wrestler it names has a body and a moveset"))
				.OnClicked_Lambda([this]()
				{
					RecomputePlayable();
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(8, 0))
			[
				SNew(STextBlock).Font(Font()).ColorAndOpacity(ColGrey).AutoWrapText(true)
				.Text(LOCTEXT("PlayableHelp", "Green chapters in the tree are in full (the match and every scene); orange ones have a castable match."))
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			MakeLineList(&PlayableLines, PlayableList)
		];
}

void SNMStoryViewer::SelectTitle(int32 InTitle)
{
	const UNMStoryDatabase* D = Model->Data();
	if (!D || !D->GetTitle(InTitle))
	{
		return;
	}
	Title = InTitle;
	RebuildTree();
	const TArray<const UNMStoryChapterNode*> Chapters = D->GetTitle(InTitle)->Chapters();
	SelectChapter(Chapters.Num() ? Chapters[0]->Number : 0);
}

void SNMStoryViewer::SelectChapter(int32 InChapter)
{
	const UNMStoryDatabase* D = Model->Data();
	if (!D || !D->FindChapter(InChapter))
	{
		return;
	}
	Chapter = InChapter;
	const int32 T = D->TitleOf(InChapter);
	if (T != Title)
	{
		Title = T;
		RebuildTree();
	}
	for (const TSharedPtr<FNMChapterNode>& S : StageItems)
	{
		for (const TSharedPtr<FNMChapterNode>& N : S->Children)
		{
			if (N->Chapter == InChapter && Tree.IsValid())
			{
				Tree->SetSelection(N, ESelectInfo::Direct);
				Tree->RequestScrollIntoView(N);
			}
		}
	}
	const TArray<FNMStoryChapterScene> Uses = Model->ScenesOf(InChapter);
	Scene = Uses.Num() ? Uses[0].Scene : 0;
	bScenePost = Uses.Num() ? Uses[0].bPost : false;
	Refresh();
}

void SNMStoryViewer::SelectPanel(int32 InPanel)
{
	Panel = FMath::Clamp(InPanel, 0, PanelCount - 1);
}

void SNMStoryViewer::SelectScene(int32 InScene, bool bPost)
{
	Scene = InScene;
	bScenePost = bPost;
	RebuildScenes();
}

void SNMStoryViewer::RecomputePlayable()
{
	Model->RecomputePlayable();
	const FNMStoryPlayable& P = Model->LastPlayable;
	SetStatus(FString::Printf(TEXT("playable in full today: %d of %d chapters (%d with a castable match), %d of %d scenes"), P.Chapters.Num(), P.NumChapters,
		P.MatchChapters.Num(), P.Scenes.Num(), P.NumScenes));
}

void SNMStoryViewer::OnModelChanged()
{
	Refresh();
}

void SNMStoryViewer::Refresh()
{
	if (bRefreshing)
	{
		return;
	}
	TGuardValue<bool> Guard(bRefreshing, true);
	RebuildChapterLines();
	RebuildKeys();
	RebuildBranch();
	RebuildScenes();
	RebuildPlayableLines();
	RebuildEvents();
	if (Tree.IsValid())
	{
		Tree->RebuildList();
	}
}

void SNMStoryViewer::RebuildTree()
{
	StageItems.Reset();
	const UNMStoryDatabase* D = Model->Data();
	const UNMStoryGraph* T = D ? D->GetTitle(Title) : nullptr;
	if (T)
	{
		// Each chapter by its stage, in save-number order, as the story map lays them out.
		const TArray<const UNMStoryChapterNode*> Chapters = T->Chapters();
		for (int32 K = 0; K < 10; ++K)
		{
			TSharedPtr<FNMChapterNode> S = MakeShared<FNMChapterNode>();
			S->Stage = K;
			for (const UNMStoryChapterNode* Ch : Chapters)
			{
				if (Ch->Stage - 1 != K)
				{
					continue;
				}
				TSharedPtr<FNMChapterNode> N = MakeShared<FNMChapterNode>();
				N->Stage = K;
				N->Chapter = Ch->Number;
				N->Text = ChapterLabel(Ch);
				S->Children.Add(N);
			}
			if (S->Children.Num() == 0)
			{
				break;
			}
			S->Text = FString::Printf(TEXT("Stage %d (%d chapters)"), K + 1, S->Children.Num());
			StageItems.Add(S);
		}
	}
	if (Tree.IsValid())
	{
		Tree->RequestTreeRefresh();
		for (const TSharedPtr<FNMChapterNode>& S : StageItems)
		{
			Tree->SetItemExpansion(S, true);
		}
	}
}

void SNMStoryViewer::RebuildChapterLines()
{
	ChapterLines.Reset();
	BranchItemCount = 0;
	const UNMStoryDatabase* D = Model->Data();
	const UNMStoryChapterNode* Ch = D ? D->FindChapter(Chapter) : nullptr;
	if (!Ch)
	{
		ChapterLines.Add(Head(TEXT("No story data (/Game/NoMercy/Story: prjaki_import.py PRJAKI_ONLY=story)"), ColFail));
		if (ChapterList.IsValid())
		{
			ChapterList->RequestListRefresh();
		}
		return;
	}
	const UNMStoryGraph* T = D->GetTitle(D->TitleOf(Chapter));
	const FNMStoryMatch& M = Ch->Match;
	const auto EnumText = [](const UEnum* E, int64 V) { return E->GetDisplayNameTextByValue(V).ToString(); };
	ChapterLines.Add(Head(FString::Printf(TEXT("Chapter %s"), *ChapterLabel(Ch)), ColTaken));
	ChapterLines.Add(Line(TEXT("Story, stage"), FString::Printf(TEXT("%s; stage %d (save number %d)"), T ? *T->Name.ToString() : TEXT("?"), Ch->Stage, Ch->Number)));
	ChapterLines.Add(Line(TEXT("Description"), Ch->Description.ToString().Replace(TEXT("\n"), TEXT(" / "))));
	ChapterLines.Add(Line(TEXT("Card"), Ch->Card.IsNull() ? FString(TEXT("none")) : Ch->Card.GetAssetName(), Ch->Card.IsNull() ? ColWarn : ColText));
	ChapterLines.Add(Head(TEXT("The match")));
	ChapterLines.Add(Line(TEXT("Match"), M.Describe()));
	ChapterLines.Add(Line(TEXT("Rules"), M.Rules.Describe()));
	ChapterLines.Add(Line(TEXT("Title"), M.TitleOnTheLine == ENMStoryBelt::None ? FString(TEXT("none on the line"))
		: FString::Printf(TEXT("%s on the line; %s"), *EnumText(StaticEnum<ENMStoryBelt>(), int64(M.TitleOnTheLine)),
			M.bTitleChangesHands ? TEXT("the winner becomes the rival") : TEXT("it never changes hands"))));
	ChapterLines.Add(Line(TEXT("Doors, entrances"), FString::Printf(TEXT("doors %s; entrances %s; damage %s"), M.bDoorsClosed ? TEXT("closed") : TEXT("open"),
		M.bEntrances ? TEXT("on") : TEXT("off"), M.bDamageCarriesOver ? TEXT("carries over") : TEXT("does not carry over"))));
	ChapterLines.Add(Line(TEXT("Retries"), FString::Printf(TEXT("%d continues; the prize cut %d %% a retry"), M.Continues, M.PrizeCutPercent)));
	if (M.SkipChoice() >= 0)
	{
		ChapterLines.Add(Line(TEXT("Skipped"), FString::Printf(TEXT("no match when the scene's choice was %d"), M.SkipWhenChoice)));
	}
	if (M.Type == ENMStoryMatchType::RoyalRumbleList)
	{
		ChapterLines.Add(Head(FString::Printf(TEXT("Royal Rumble list %s (the player first)"), *M.RumbleList.ToString())));
		const int32 L = D->RumbleListIndex(M.RumbleList);
		for (int32 I = 0; D->RumbleLists.IsValidIndex(L) && I < D->RumbleLists[L].Entrants.Num(); ++I)
		{
			const FNMStoryRumbleEntrant& E = D->RumbleLists[L].Entrants[I];
			ChapterLines.Add(Line(FString::Printf(TEXT("entrant %d"), I + 1), E.Who == ENMStoryRumbleWho::Rival ? FString(TEXT("the rival"))
				: FString::Printf(TEXT("%s, CPU %s"), *E.Wrestler.Row(), *EnumText(StaticEnum<ENMStoryCpuLevel>(), int64(E.CpuLevel)))));
		}
	}
	else
	{
		ChapterLines.Add(Head(TEXT("The cast")));
		for (int32 K = 0; K < M.Cast.Num(); ++K)
		{
			ChapterLines.Add(Line(FString::Printf(TEXT("slot %d"), K + 1), M.Cast[K].Describe()));
		}
	}
	ChapterLines.Add(Head(TEXT("Scenes")));
	for (const FNMStoryChapterScene& U : Model->ScenesOf(Chapter))
	{
		const UNMStoryScene* E = D->FindScene(U.Scene);
		ChapterLines.Add(Line(U.bPost ? FString(TEXT("after the match")) : FString(TEXT("before the match")),
			FString::Printf(TEXT("%s%s: %s%s; %d in the cast"), E ? *E->GetName() : *FString::FromInt(U.Scene), U.bPost ? *FString::Printf(TEXT(" (outcomes %s)"), *Join(U.Rows)) : TEXT(""),
				E ? *E->Summary : TEXT(""), FNMStoryViewerModel::SequenceExists(U.Scene) ? TEXT("") : TEXT(" (no sequence)"), E ? E->Cast.Num() : 0)));
	}
	ChapterLines.Add(Head(TEXT("Outcomes: tried in order, the first whose conditions all hold is taken; Otherwise ends the list")));
	for (int32 I = 0; I < Ch->Outcomes.Num(); ++I)
	{
		const UNMStoryOutcomeNode* B = Ch->Outcomes[I];
		if (!B)
		{
			continue;
		}
		++BranchItemCount;
		ChapterLines.Add(Line(FString::Printf(TEXT("outcome %d"), I + 1), FString::Printf(TEXT("%s -> %s"), *B->Describe(), *Outcome(*B)), B->IsOtherwise() ? ColTaken : ColText));
	}
	if (ChapterList.IsValid())
	{
		ChapterList->RequestListRefresh();
	}
}

void SNMStoryViewer::RebuildKeys()
{
	KeyItems.Reset();
	for (const FNMStoryKeyInfo& K : Model->Story()->GetKeys())
	{
		KeyItems.Add(MakeShared<FNMStoryKeyInfo>(K));
	}
	if (KeyList.IsValid())
	{
		KeyList->RequestListRefresh();
	}
}

void SNMStoryViewer::RebuildBranch()
{
	BranchLines.Reset();
	const UNMStoryDatabase* D = Model->Data();
	const UNMStoryChapterNode* Ch = D ? D->FindChapter(Chapter) : nullptr;
	if (!Ch)
	{
		return;
	}
	LastPreview = Model->Preview(Chapter);
	const FNMStoryBranchPreview& P = LastPreview;
	const UNMStoryOutcomeNode* Taken = Ch->Outcomes.IsValidIndex(P.PreviewRow - 1) ? Ch->Outcomes[P.PreviewRow - 1].Get() : nullptr;
	BranchLines.Add(Head(FString::Printf(TEXT("PreviewBranch(%d): outcome %d"), Chapter, P.PreviewRow), ColTaken));
	if (Taken)
	{
		const int32 Tenths = Ch->Match.PrizeCutPercent / 10;
		BranchLines.Add(Line(TEXT("It leads to"), Outcome(*Taken), ColTaken));
		if (IsMissionFailed(*Taken))
		{
			BranchLines.Add(Line(TEXT("Then"), FString::Printf(TEXT("state 6 (retry) while the retries (%d) are below the continues (%d), else 10 (Game Over)"), Model->BB().Retries, Ch->Match.Continues)));
		}
		else
		{
			BranchLines.Add(Line(TEXT("Then"), FString::Printf(TEXT("state 7: the gain %d (= %d x (10 - %d retries x %d) / 10)"), Taken->Prize * (10 - Model->BB().Retries * Tenths) / 10,
				Taken->Prize, Model->BB().Retries, Tenths)));
		}
	}
	BranchLines.Add(Line(TEXT("The walk"), P.WalkRow == P.PreviewRow ? FString::Printf(TEXT("outcome %d: the same as PreviewBranch"), P.WalkRow)
		: FString::Printf(TEXT("outcome %d: NOT the one PreviewBranch took"), P.WalkRow), P.WalkRow == P.PreviewRow ? ColPass : ColFail));
	const FNMStoryMatchView& V = P.View;
	BranchLines.Add(Line(TEXT("Result code"), FString::Printf(TEXT("%d, the match result (1 won, 2 lost) for this kind of match; as the player saw it %d, as the rival saw it %d"), P.ResultCode,
		P.PlayerResult, P.RivalResult)));
	BranchLines.Add(Line(TEXT("Inputs"), FString::Printf(TEXT("decision %u, winner team %d, minutes %d, venue %d, end bits %u, choice %d, completion %d %%, entrants %d, placing %d; slots %d %d %d %d; player %u, rival %u"),
		V.Decision, V.WinnerTeam, V.Minutes, V.EndVenue, V.EndBits, V.Choice, V.Completion, V.Entrants, P.Placing, V.SlotId[0], V.SlotId[1], V.SlotId[2], V.SlotId[3], V.Player, V.Rival), ColGrey));
	BranchLines.Add(Head(TEXT("The outcomes in order (the first whose tests all pass is taken)")));
	for (const FNMStoryRowTrace& T : P.Rows)
	{
		const UNMStoryOutcomeNode& B = *Ch->Outcomes[T.Index];
		FString State = T.bTaken ? (T.bDefault ? FString(TEXT("TAKEN (Otherwise)")) : FString(TEXT("TAKEN"))) : !T.bReached ? FString(TEXT("not reached"))
			: T.bNothingTested ? FString(TEXT("never (nothing tested)")) : FString(TEXT("fails"));
		BranchLines.Add(Line(FString::Printf(TEXT("outcome %d"), T.Row), FString::Printf(TEXT("%s -> %s"), *State, *Outcome(B)), T.bTaken ? ColTaken : T.bReached ? ColText : ColGrey));
		for (const FNMStoryCondTrace& C : T.Conds)
		{
			const FString Ans = C.Answer < 0 ? TEXT("pass") : C.Answer > 0 ? TEXT("FAIL") : TEXT("not reached");
			BranchLines.Add(Line(FString::Printf(TEXT("%s %u"), *GroupName(C.Group), C.Value), FString::Printf(TEXT("%s: %s"), *Ans, *C.Meaning),
				C.Answer < 0 ? ColPass : C.Answer > 0 ? ColFail : ColGrey, 1));
		}
	}
	if (BranchList.IsValid())
	{
		BranchList->RequestListRefresh();
	}
}

void SNMStoryViewer::RebuildScenes()
{
	SceneItems.Reset();
	SceneLines.Reset();
	const UNMStoryDatabase* D = Model->Data();
	const UNMStoryChapterNode* Ch = D ? D->FindChapter(Chapter) : nullptr;
	TSharedPtr<FNMStoryChapterScene> Picked;
	for (const FNMStoryChapterScene& U : Model->ScenesOf(Chapter))
	{
		SceneItems.Add(MakeShared<FNMStoryChapterScene>(U));
		if (U.Scene == Scene && U.bPost == bScenePost)
		{
			Picked = SceneItems.Last();
		}
	}
	if (SceneUseList.IsValid())
	{
		SceneUseList->RequestListRefresh();
		if (Picked.IsValid())
		{
			SceneUseList->SetSelection(Picked, ESelectInfo::Direct);
		}
	}
	const UNMStoryScene* E = D ? D->FindScene(Scene) : nullptr;
	if (!Ch || !E || !Picked.IsValid())
	{
		SceneLines.Add(Head(Ch ? TEXT("This chapter plays no scene") : TEXT("No chapter"), ColGrey));
		if (SceneList.IsValid())
		{
			SceneList->RequestListRefresh();
		}
		return;
	}
	SceneLines.Add(Head(FString::Printf(TEXT("Scene %s: %s"), *E->GetName(), *E->Summary), ColTaken));
	const bool bSeq = FNMStoryViewerModel::SequenceExists(Scene);
	SceneLines.Add(Line(TEXT("Sequence"), FString::Printf(TEXT("%s%s"), *FNMStoryViewerModel::SequencePath(Scene), bSeq ? TEXT("") : TEXT(" - missing (PRJAKI_ONLY=storyscenes)")), bSeq ? ColText : ColFail));
	SceneLines.Add(Line(TEXT("Cast"), FString::Printf(TEXT("%d slots"), E->Cast.Num())));
	SceneLines.Add(Line(TEXT("Starts from"), bScenePost
		? FString::Printf(TEXT("state 8: Continue after outcomes %s (the post-match scene); its end goes on to state 9 (next chapter or the title won)"), *Join(Picked->Rows))
		: FString::Printf(TEXT("state 2: Continue on chapter %d's screen (the pre-match scene); its end goes on to state 4 (the match, or its skip)"), Chapter)));
	SceneLines.Add(Line(TEXT("The director opens"), FString::Printf(TEXT("the map of arena %d with ?NMScene=%d?NMSceneArena=%d?NMScenePost=%d (UNMStorySceneDirector::OpenScene)"), int32(Ch->Match.Arena), Scene,
		int32(Ch->Match.Arena), bScenePost ? 1 : 0)));
	SceneLines.Add(Head(TEXT("The cast now (slots 0 to 3 are the actors)")));
	int32 Missing = 0;
	for (const FNMStorySceneSlot& S : Model->SceneCast(Chapter, Scene, bScenePost))
	{
		FString WhoLine;
		FLinearColor Color = ColText;
		if (S.Cast.IsEmpty())
		{
			WhoLine = S.bRowNamesSomeone ? TEXT("nobody: this story has not set whom the row names") : TEXT("nobody (the row is empty)");
			Color = S.bRowNamesSomeone ? ColWarn : ColGrey;
		}
		else
		{
			WhoLine = FString::Printf(TEXT("%s [%s]%s"), *Model->NameOf(S.Cast.Id), *FNMStoryViewerModel::WhoText(S.Cast), S.Belt >= 0 ? *FString::Printf(TEXT(", belt %d"), S.Belt) : TEXT(""));
			if (S.bActor)
			{
				WhoLine += S.bBody ? TEXT(": has a body") : TEXT(": NO BODY");
				Color = S.bBody ? ColPass : ColFail;
			}
		}
		SceneLines.Add(Line(FString::Printf(TEXT("slot %d%s"), S.Slot, S.bActor ? TEXT(" (actor)") : TEXT("")), WhoLine, Color));
		SceneLines.Add(Line(FString(), FString::Printf(TEXT("cast slot: %s"), *S.RowSummary), ColGrey, 1));
		if (!S.Message.IsEmpty())
		{
			++Missing;
			SceneLines.Add(Line(FString(), S.Message, ColFail, 1));
		}
	}
	SceneLines.Add(Line(TEXT("In full today"), Missing ? FString::Printf(TEXT("no: %d actor(s) left out (the lines above are the scene player's own)"), Missing)
		: TEXT("every actor has a body"), Missing ? ColFail : ColPass));
	SceneLines.Add(Head(TEXT("Play")));
	TArray<FString> Skipped;
	const TArray<FString> Cmds = Model->PlayCommands(Chapter, Scene, bScenePost, &Skipped);
	SceneLines.Add(Line(TEXT("The game process"), FString::Printf(TEXT("UnrealEditor -game on NM_FrontEnd, -unattended (no save read or written); -ExecCmds: %d NMStory.Set commands (the blackboard by name), then NMStory.Press 0 (Continue)%s"),
		Cmds.Num() - 1, Skipped.Num() ? *FString::Printf(TEXT("; %d keys can't ride the command line: %s"), Skipped.Num(), *FString::Join(Skipped, TEXT("; "))) : TEXT(""))));
	if (!Model->LastPlayLog.IsEmpty())
	{
		SceneLines.Add(Line(TEXT("Last run's log"), Model->LastPlayLog));
	}
	if (SceneList.IsValid())
	{
		SceneList->RequestListRefresh();
	}
}

void SNMStoryViewer::RebuildPlayableLines()
{
	PlayableLines.Reset();
	const FNMStoryPlayable& P = Model->LastPlayable;
	const UNMStoryDatabase* D = Model->Data();
	PlayableLines.Add(Head(TEXT("What can be played in full today (every wrestler cast has a body and a moveset)"), ColTaken));
	PlayableLines.Add(Line(TEXT("Computed on"), P.Story, ColGrey));
	PlayableLines.Add(Line(TEXT("Chapters in full"), FString::Printf(TEXT("%d of %d: %s"), P.Chapters.Num(), P.NumChapters, *Join(P.Chapters)), ColPass));
	PlayableLines.Add(Line(TEXT("Matches castable"), FString::Printf(TEXT("%d of %d: %s"), P.MatchChapters.Num(), P.NumChapters, *Join(P.MatchChapters)), ColWarn));
	PlayableLines.Add(Line(TEXT("Scenes in full"), FString::Printf(TEXT("%d of %d scenes with a sequence: %s"), P.Scenes.Num(), P.NumScenes, *Join(P.Scenes)), ColPass));
	TArray<int32> Unplayed;
	for (const UNMStoryScene* S : D ? D->Scenes : TArray<TObjectPtr<UNMStoryScene>>())
	{
		if (S && !S->Sequence.IsNull() && !P.SceneInFull.Contains(S->Number))
		{
			Unplayed.Add(S->Number);
		}
	}
	PlayableLines.Add(Line(TEXT("Scenes no chapter plays"), Join(Unplayed), ColGrey));
	for (int32 T = 0; D && T < D->Titles.Num(); ++T)
	{
		const UNMStoryGraph* Ti = D->GetTitle(T);
		if (!Ti)
		{
			continue;
		}
		TArray<int32> Full;
		const TArray<const UNMStoryChapterNode*> Chapters = Ti->Chapters();
		for (const UNMStoryChapterNode* Ch : Chapters)
		{
			if (P.ChapterInFull.FindRef(Ch->Number))
			{
				Full.Add(Ch->Number);
			}
		}
		PlayableLines.Add(Line(FString::Printf(TEXT("%d: %s"), T, *Ti->Name.ToString()), FString::Printf(TEXT("%d of %d chapters in full: %s"), Full.Num(), Chapters.Num(), *Join(Full))));
	}
	PlayableLines.Add(Head(TEXT("Why the others are not (the wrestlers without a body, or a cast row this story leaves empty)")));
	for (int32 T = 0; D && T < D->Titles.Num(); ++T)
	{
		const UNMStoryGraph* Ti = D->GetTitle(T);
		if (!Ti)
		{
			continue;
		}
		for (const UNMStoryChapterNode* ChNode : Ti->Chapters())
		{
			const UNMStoryChapterNode& Ch = *ChNode;
			if (P.ChapterInFull.FindRef(Ch.Number))
			{
				continue;
			}
			TArray<FString> Why;
			if (const FNMStoryCastCheck* M = P.Match.Find(Ch.Number))
			{
				if (!M->InFull())
				{
					Why.Add(TEXT("match: ") + FString::Join(M->Missing, TEXT(", ")));
				}
			}
			const FString ChapterPrefix = FString::Printf(TEXT("(chapter %d) "), Ch.Number);
			for (const FNMStoryChapterScene& U : Model->ScenesOf(Ch.Number))
			{
				const FNMStoryCastCheck* C = P.SceneCheck.Find(U.Scene);
				TArray<FString> Mine;
				for (int32 I = 0; C && I < C->Missing.Num(); ++I)
				{
					if (C->Missing[I].StartsWith(ChapterPrefix))
					{
						Mine.Add(C->Missing[I].Mid(ChapterPrefix.Len()));
					}
				}
				if (Mine.Num())
				{
					Why.Add(FString::Printf(TEXT("scene %d: %s"), U.Scene, *FString::Join(Mine, TEXT(", "))));
				}
			}
			PlayableLines.Add(Line(FString::Printf(TEXT("chapter %d"), Ch.Number), FString::Join(Why, TEXT("; ")), ColGrey));
		}
	}
	if (PlayableList.IsValid())
	{
		PlayableList->RequestListRefresh();
	}
}

void SNMStoryViewer::RebuildEvents()
{
	EventLines.Reset();
	EventLines.Add(Head(TEXT("The viewer's story's events (OnStoryEventNative), newest first")));
	for (int32 I = Model->EventLog.Num() - 1; I >= 0; --I)
	{
		EventLines.Add(Line(FString(), Model->EventLog[I]));
	}
	if (EventList.IsValid())
	{
		EventList->RequestListRefresh();
	}
}

#undef LOCTEXT_NAMESPACE
