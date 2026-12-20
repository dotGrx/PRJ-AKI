
#include "StoryGraph/NMStoryGraphEditor.h"

#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Framework/Notifications/NotificationManager.h"
#include "GraphEditor.h"
#include "IDetailsView.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Misc/MessageDialog.h"
#include "PropertyEditorModule.h"
#include "Story/NMStoryData.h"
#include "StoryGraph/NMStoryEdGraph.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "NMStoryGraph"

const FName FNMStoryGraphEditor::GraphTab(TEXT("NMStoryGraph_Graph"));
const FName FNMStoryGraphEditor::DetailsTab(TEXT("NMStoryGraph_Details"));

UEdGraph* FNMStoryGraphEditor::EnsureGraph(UNMStoryGraph* InStory)
{
	if (!InStory)
	{
		return nullptr;
	}
	UNMStoryEdGraph* G = Cast<UNMStoryEdGraph>(InStory->EdGraph);
	if (!G)
	{
		G = CastChecked<UNMStoryEdGraph>(FBlueprintEditorUtils::CreateNewGraph(InStory, TEXT("StoryGraph"), UNMStoryEdGraph::StaticClass(), UNMStoryEdGraphSchema::StaticClass()));
		InStory->EdGraph = G;
		G->GetSchema()->CreateDefaultNodesForGraph(*G);
		G->OnCreated();
	}
	else
	{
		G->OnLoaded();
	}
	G->Initialize();
	return G;
}

void FNMStoryGraphEditor::Init(const EToolkitMode::Type Mode, const TSharedPtr<IToolkitHost>& Host, UNMStoryGraph* InStory)
{
	Story = InStory;
	EnsureGraph(Story);
	const TSharedRef<FTabManager::FLayout> Layout = FTabManager::NewLayout("NMStoryGraph_Layout_v1")
		->AddArea
		(
			FTabManager::NewPrimaryArea()->SetOrientation(Orient_Horizontal)
			->Split(FTabManager::NewStack()->SetSizeCoefficient(0.72f)->AddTab(GraphTab, ETabState::OpenedTab)->SetHideTabWell(true))
			->Split(FTabManager::NewStack()->SetSizeCoefficient(0.28f)->AddTab(DetailsTab, ETabState::OpenedTab))
		);
	InitAssetEditor(Mode, Host, FName("NMStoryGraphEditorApp"), Layout, true, true, Story);
	ExtendToolbar();
	RegenerateMenusAndToolbars();
	if (UNMStoryEdGraph* G = Cast<UNMStoryEdGraph>(Story->EdGraph))
	{
		G->UpdateAsset();
	}
}

FText FNMStoryGraphEditor::GetBaseToolkitName() const
{
	return LOCTEXT("AppLabel", "Story Graph");
}

void FNMStoryGraphEditor::RegisterTabSpawners(const TSharedRef<FTabManager>& InTabManager)
{
	WorkspaceMenuCategory = InTabManager->AddLocalWorkspaceMenuCategory(LOCTEXT("Workspace", "Story Graph"));
	FAssetEditorToolkit::RegisterTabSpawners(InTabManager);
	InTabManager->RegisterTabSpawner(GraphTab, FOnSpawnTab::CreateSP(this, &FNMStoryGraphEditor::SpawnGraph))
		.SetDisplayName(LOCTEXT("GraphTab", "Graph"))
		.SetGroup(WorkspaceMenuCategory.ToSharedRef());
	InTabManager->RegisterTabSpawner(DetailsTab, FOnSpawnTab::CreateSP(this, &FNMStoryGraphEditor::SpawnDetails))
		.SetDisplayName(LOCTEXT("DetailsTab", "Details"))
		.SetGroup(WorkspaceMenuCategory.ToSharedRef());
}

void FNMStoryGraphEditor::UnregisterTabSpawners(const TSharedRef<FTabManager>& InTabManager)
{
	FAssetEditorToolkit::UnregisterTabSpawners(InTabManager);
	InTabManager->UnregisterTabSpawner(GraphTab);
	InTabManager->UnregisterTabSpawner(DetailsTab);
}

TSharedRef<SGraphEditor> FNMStoryGraphEditor::MakeGraphEditor(UEdGraph* Graph)
{
	FGraphAppearanceInfo Appearance;
	Appearance.CornerText = LOCTEXT("Corner", "STORY");
	SGraphEditor::FGraphEditorEvents Events;
	Events.OnSelectionChanged = SGraphEditor::FOnSelectionChanged::CreateSP(this, &FNMStoryGraphEditor::OnSelectedNodesChanged);
	CreateCommandList();
	return SNew(SGraphEditor)
		.AdditionalCommands(GraphEditorCommands)
		.Appearance(Appearance)
		.GraphToEdit(Graph)
		.GraphEvents(Events);
}

TSharedRef<SDockTab> FNMStoryGraphEditor::SpawnGraph(const FSpawnTabArgs& Args)
{
	TSharedRef<SGraphEditor> Editor = MakeGraphEditor(Story->EdGraph);
	UpdateGraphEdPtr = Editor;
	return SNew(SDockTab).Label(LOCTEXT("GraphTab", "Graph"))[Editor];
}

TSharedRef<SDockTab> FNMStoryGraphEditor::SpawnDetails(const FSpawnTabArgs& Args)
{
	FPropertyEditorModule& PE = FModuleManager::GetModuleChecked<FPropertyEditorModule>("PropertyEditor");
	FDetailsViewArgs DA;
	DA.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	Details = PE.CreateDetailView(DA);
	Details->SetObject(Story);
	Details->OnFinishedChangingProperties().AddSP(this, &FNMStoryGraphEditor::OnPropertiesChanged);
	return SNew(SDockTab).Label(LOCTEXT("DetailsTab", "Details"))[Details.ToSharedRef()];
}

void FNMStoryGraphEditor::OnSelectedNodesChanged(const TSet<UObject*>& NewSelection)
{
	TArray<UObject*> Picked;
	for (UObject* O : NewSelection)
	{
		if (const UAIGraphNode* N = Cast<UAIGraphNode>(O))
		{
			if (N->NodeInstance)
			{
				Picked.Add(N->NodeInstance);
			}
		}
	}
	if (Details.IsValid())
	{
		// with nothing picked, the story's own fields
		if (Picked.Num() == 1)
		{
			Details->SetObjects(Picked);
		}
		else
		{
			Details->SetObject(Story);
		}
	}
}

void FNMStoryGraphEditor::OnPropertiesChanged(const FPropertyChangedEvent& Event)
{
	if (UNMStoryEdGraph* G = Story ? Cast<UNMStoryEdGraph>(Story->EdGraph) : nullptr)
	{
		G->UpdateAsset();
		G->NotifyGraphChanged();
	}
	Story->MarkPackageDirty();
}

void FNMStoryGraphEditor::SaveAsset_Execute()
{
	if (UNMStoryEdGraph* G = Story ? Cast<UNMStoryEdGraph>(Story->EdGraph) : nullptr)
	{
		G->UpdateAsset();
	}
	FAssetEditorToolkit::SaveAsset_Execute();
}

void FNMStoryGraphEditor::Validate()
{
	const UNMStoryEdGraph* G = Story ? Cast<UNMStoryEdGraph>(Story->EdGraph) : nullptr;
	const TArray<FString> Problems = G ? G->Validate() : TArray<FString>();
	if (Problems.Num() == 0)
	{
		FNotificationInfo Info(LOCTEXT("Valid", "The story has no problems."));
		Info.ExpireDuration = 4.f;
		FSlateNotificationManager::Get().AddNotification(Info);
		return;
	}
	FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(FString::Printf(TEXT("%d problem(s):\n\n%s"), Problems.Num(), *FString::Join(Problems, TEXT("\n")))),
		LOCTEXT("ValidateTitle", "Story Graph: Validate"));
}

void FNMStoryGraphEditor::ExtendToolbar()
{
	TSharedPtr<FExtender> Extender = MakeShared<FExtender>();
	Extender->AddToolBarExtension("Asset", EExtensionHook::After, GetToolkitCommands(), FToolBarExtensionDelegate::CreateLambda([this](FToolBarBuilder& B)
	{
		B.BeginSection("NMStory");
		B.AddToolBarButton(FUIAction(FExecuteAction::CreateSP(this, &FNMStoryGraphEditor::Validate)), NAME_None, LOCTEXT("Validate", "Validate"),
			LOCTEXT("ValidateTip", "Lists every problem of the story: unwired outcomes, a missing Otherwise, a stage too big for a save, a cast too small..."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Check"));
		B.EndSection();
	}));
	AddToolbarExtender(Extender);
}

FText UAssetDefinition_NMStoryGraph::GetAssetDisplayName() const
{
	return LOCTEXT("AssetName", "Story Graph");
}

TSoftClassPtr<UObject> UAssetDefinition_NMStoryGraph::GetAssetClass() const
{
	return UNMStoryGraph::StaticClass();
}

TConstArrayView<FAssetCategoryPath> UAssetDefinition_NMStoryGraph::GetAssetCategories() const
{
	static const FAssetCategoryPath Categories[] = { FAssetCategoryPath(LOCTEXT("Category", "No Mercy")) };
	return Categories;
}

EAssetCommandResult UAssetDefinition_NMStoryGraph::OpenAssets(const FAssetOpenArgs& OpenArgs) const
{
	for (UNMStoryGraph* S : OpenArgs.LoadObjects<UNMStoryGraph>())
	{
		TSharedRef<FNMStoryGraphEditor> Editor = MakeShared<FNMStoryGraphEditor>();
		Editor->Init(OpenArgs.GetToolkitMode(), OpenArgs.ToolkitHost, S);
	}
	return EAssetCommandResult::Handled;
}

UNMStoryGraphFactory::UNMStoryGraphFactory()
{
	SupportedClass = UNMStoryGraph::StaticClass();
	bCreateNew = true;
	bEditAfterNew = true;
}

UObject* UNMStoryGraphFactory::FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	UNMStoryGraph* S = NewObject<UNMStoryGraph>(InParent, Class, Name, Flags | RF_Transactional);
	FNMStoryGraphEditor::EnsureGraph(S);
	return S;
}

FText UNMStoryGraphFactory::GetDisplayName() const
{
	return LOCTEXT("FactoryName", "Story Graph");
}

#undef LOCTEXT_NAMESPACE
