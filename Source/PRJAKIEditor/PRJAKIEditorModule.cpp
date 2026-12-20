// Console: NMStoryViewer.Open, NMStoryViewer.Check <out dir>.

#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/IConsoleManager.h"
#include "Modules/ModuleManager.h"
#include "NMStoryViewer.h"
#include "NMStoryViewerCheck.h"
#include "EdGraphUtilities.h"
#include "StoryGraph/SGraphNode_NMStory.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"

#define LOCTEXT_NAMESPACE "PRJAKIEditor"

class FPRJAKIEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		NodeFactory = MakeShared<FNMStoryGraphNodeFactory>();
		FEdGraphUtilities::RegisterVisualNodeFactory(NodeFactory);
		if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
		{
			return;
		}
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(NMStoryViewerTab::Name, FOnSpawnTab::CreateStatic(&NMStoryViewerTab::Spawn))
			.SetDisplayName(LOCTEXT("ViewerTab", "Championship Story Viewer"))
			.SetTooltipText(LOCTEXT("ViewerTabTip", "No Mercy's Championship story: titles, chapters, the blackboard, the branch rows, the scenes"))
			.SetMenuType(ETabSpawnerMenuType::Hidden);
		bTabRegistered = true;
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FPRJAKIEditorModule::RegisterMenus));
		Commands.Add(IConsoleManager::Get().RegisterConsoleCommand(TEXT("NMStoryViewer.Open"), TEXT("Opens Championship's story viewer (Docs/PRJAKI_Championship.md 9)"),
			FConsoleCommandDelegate::CreateStatic(&NMStoryViewerTab::Open)));
		Commands.Add(IConsoleManager::Get().RegisterConsoleCommand(TEXT("NMStoryViewer.Check"),
			TEXT("NMStoryViewer.Check <out dir>: the viewer's check (the tab, its lists, part A's cases, the key edits, the panels rendered), then the editor quits (Docs/PRJAKI_Championship.md 6.E)"),
			FConsoleCommandWithArgsDelegate::CreateStatic(&NMStoryViewerCheck::Start)));
	}

	virtual void ShutdownModule() override
	{
		if (NodeFactory.IsValid())
		{
			FEdGraphUtilities::UnregisterVisualNodeFactory(NodeFactory);
			NodeFactory.Reset();
		}
		for (IConsoleObject* C : Commands)
		{
			IConsoleManager::Get().UnregisterConsoleObject(C);
		}
		Commands.Reset();
		if (UObjectInitialized())
		{
			UToolMenus::UnRegisterStartupCallback(this);
			UToolMenus::UnregisterOwner(this);
		}
		if (bTabRegistered && FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(NMStoryViewerTab::Name);
		}
	}

private:
	void RegisterMenus()
	{
		FToolMenuOwnerScoped Owner(this);
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"));
		FToolMenuSection& Section = Menu->FindOrAddSection(TEXT("PRJAKI"), LOCTEXT("NMSection", "PRJ AKI"));
		Section.AddMenuEntry(TEXT("NMStoryViewer"), LOCTEXT("ViewerEntry", "Championship Story Viewer"),
			LOCTEXT("ViewerEntryTip", "No Mercy's Championship story: pick a title and a chapter, edit the blackboard, see which branch row a result takes, play a scene"),
			FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&NMStoryViewerTab::Open)));
	}

	TArray<IConsoleObject*> Commands;
	bool bTabRegistered = false;
	TSharedPtr<FNMStoryGraphNodeFactory> NodeFactory;
};

IMPLEMENT_MODULE(FPRJAKIEditorModule, PRJAKIEditor);

#undef LOCTEXT_NAMESPACE
