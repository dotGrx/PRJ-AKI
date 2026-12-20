
#include "StoryGraph/NMStoryEdGraph.h"

#include "EdGraph/EdGraphPin.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "SGraphEditorActionMenuAI.h"
#include "Story/NMStoryData.h"
#include "ToolMenu.h"
#include "ToolMenuSection.h"
#include "UObject/UObjectIterator.h"

#define LOCTEXT_NAMESPACE "NMStoryGraph"

const FName UNMStoryEdGraphSchema::PinCategory(TEXT("NMStoryFlow"));
int32 UNMStoryEdGraphSchema::CurrentCacheRefreshID = 0;

namespace
{
	TArray<UNMStoryEdGraphNode*> LinkedFrom(const UNMStoryEdGraphNode* N)
	{
		TArray<UNMStoryEdGraphNode*> Out;
		if (const UEdGraphPin* P = N ? N->GetOutputPin() : nullptr)
		{
			for (const UEdGraphPin* L : P->LinkedTo)
			{
				if (UNMStoryEdGraphNode* T = L ? Cast<UNMStoryEdGraphNode>(L->GetOwningNode()) : nullptr)
				{
					Out.Add(T);
				}
			}
		}
		return Out;
	}

	UNMStoryEdGraphNode* LinkedInto(const UNMStoryEdGraphNode* N)
	{
		const UEdGraphPin* P = N ? N->GetInputPin() : nullptr;
		return P && P->LinkedTo.Num() > 0 && P->LinkedTo[0] ? Cast<UNMStoryEdGraphNode>(P->LinkedTo[0]->GetOwningNode()) : nullptr;
	}

	/** Left to right (the Behavior Tree's order), then top to bottom. */
	void SortByPlace(TArray<UNMStoryEdGraphNode*>& Nodes)
	{
		Nodes.Sort([](const UNMStoryEdGraphNode& A, const UNMStoryEdGraphNode& B)
		{
			return A.NodePosX != B.NodePosX ? A.NodePosX < B.NodePosX : A.NodePosY < B.NodePosY;
		});
	}

	FString EnumText(const UEnum* E, int64 V)
	{
		return E->GetDisplayNameTextByValue(V).ToString();
	}

	int32 HighestNumber(const UNMStoryGraph* Story)
	{
		int32 Max = 0;
		if (const UNMStoryDatabase* Db = UNMStoryDatabase::Get())
		{
			for (const UNMStoryGraph* G : Db->Titles)
			{
				for (const UNMStoryChapterNode* C : G ? G->Chapters() : TArray<const UNMStoryChapterNode*>())
				{
					Max = FMath::Max(Max, C->Number);
				}
			}
		}
		for (const UNMStoryChapterNode* C : Story ? Story->Chapters() : TArray<const UNMStoryChapterNode*>())
		{
			Max = FMath::Max(Max, C->Number);
		}
		return Max;
	}
}

UNMStoryGraph* UNMStoryEdGraph::GetStory() const
{
	return Cast<UNMStoryGraph>(GetOuter());
}

void UNMStoryEdGraph::UpdateAsset(int32 UpdateFlags)
{
	UNMStoryGraph* Story = GetStory();
	if (IsLocked() || !Story)
	{
		return;
	}
	bool bChanged = false;
	TArray<TObjectPtr<UNMStoryNode>> All;
	int32 Next = HighestNumber(Story);
	for (UEdGraphNode* EdNode : Nodes)
	{
		UNMStoryEdGraphNode* N = Cast<UNMStoryEdGraphNode>(EdNode);
		UNMStoryNode* I = N ? N->GetStoryNode() : nullptr;
		if (!I)
		{
			continue;
		}
		All.Add(I);
		TArray<UNMStoryEdGraphNode*> Linked = LinkedFrom(N);
		SortByPlace(Linked);
		if (UNMStoryStartNode* S = Cast<UNMStoryStartNode>(I))
		{
			UNMStoryChapterNode* To = Linked.Num() ? Cast<UNMStoryChapterNode>(Linked[0]->GetStoryNode()) : nullptr;
			bChanged |= S->Next != To;
			S->Next = To;
		}
		else if (UNMStoryChapterNode* C = Cast<UNMStoryChapterNode>(I))
		{
			TArray<TObjectPtr<UNMStoryOutcomeNode>> Outcomes;
			for (const UNMStoryEdGraphNode* L : Linked)
			{
				if (UNMStoryOutcomeNode* O = Cast<UNMStoryOutcomeNode>(L->GetStoryNode()))
				{
					Outcomes.Add(O);
				}
			}
			bChanged |= C->Outcomes != Outcomes;
			C->Outcomes = Outcomes;
			if (C->Number == 0)
			{
				C->Number = ++Next;   // a new chapter: the next free save number
				bChanged = true;
			}
		}
		else if (UNMStoryOutcomeNode* O = Cast<UNMStoryOutcomeNode>(I))
		{
			UNMStoryNode* To = Linked.Num() ? Linked[0]->GetStoryNode() : nullptr;
			bChanged |= O->Next != To;
			O->Next = To;
			TArray<TObjectPtr<UNMStoryCondition>> Conds;
			for (const UAIGraphNode* Sub : N->SubNodes)
			{
				if (UNMStoryCondition* Cond = Sub ? Cast<UNMStoryCondition>(Sub->NodeInstance) : nullptr)
				{
					Conds.Add(Cond);
				}
			}
			bChanged |= O->Conditions != Conds;
			O->Conditions = Conds;
		}
	}
	bChanged |= Story->Nodes != All;
	Story->Nodes = All;
	if (bChanged)
	{
		Story->MarkPackageDirty();
		if (const UNMStoryDatabase* Db = UNMStoryDatabase::Get())
		{
			Db->RebuildIndex();
		}
	}
	for (UEdGraphNode* EdNode : Nodes)
	{
		if (UNMStoryEdGraphNode* N = Cast<UNMStoryEdGraphNode>(EdNode))
		{
			N->UpdateErrorMessage();
		}
	}
}

TArray<FString> UNMStoryEdGraph::Validate() const
{
	TArray<FString> Out;
	const UNMStoryGraph* Story = GetStory();
	const UNMStoryDatabase* Db = UNMStoryDatabase::Get();
	if (!Story)
	{
		return Out;
	}
	if (!Story->FindStart(ENMStoryStartSide::Challenger) || !Story->FindStart(ENMStoryStartSide::Challenger)->Next)
	{
		Out.Add(TEXT("The Challenger start is missing or not wired to a chapter."));
	}
	int32 PerStage[10] = {};
	TSet<int32> Numbers;
	for (const UNMStoryChapterNode* C : Story->Chapters())
	{
		const FString Name = FString::Printf(TEXT("Chapter %d \"%s\""), C->Number, *C->Title.ToString());
		PerStage[FMath::Clamp(C->Stage - 1, 0, 9)]++;
		if (Numbers.Contains(C->Number))
		{
			Out.Add(FString::Printf(TEXT("%s: its save number is used twice."), *Name));
		}
		Numbers.Add(C->Number);
		if (C->Outcomes.Num() == 0)
		{
			Out.Add(FString::Printf(TEXT("%s: no outcome."), *Name));
		}
		else if (!C->Outcomes.Last() || !C->Outcomes.Last()->IsOtherwise())
		{
			Out.Add(FString::Printf(TEXT("%s: its last outcome (the rightmost) must be Otherwise (no conditions)."), *Name));
		}
		for (int32 K = 0; K + 1 < C->Outcomes.Num(); ++K)
		{
			if (C->Outcomes[K] && C->Outcomes[K]->IsOtherwise())
			{
				Out.Add(FString::Printf(TEXT("%s: outcome %d is Otherwise but is not the last: the ones after it are never tried."), *Name, K + 1));
			}
		}
		for (int32 K = 0; K < C->Outcomes.Num(); ++K)
		{
			const UNMStoryOutcomeNode* O = C->Outcomes[K];
			if (!O)
			{
				continue;
			}
			if (!O->Next)
			{
				Out.Add(FString::Printf(TEXT("%s: outcome %d leads nowhere (wire it to a chapter or an End)."), *Name, K + 1));
			}
			static const uint32 Groups[5] = { 0x7, 0x3000, 0x70, 0xF00, 0x70000 };
			uint32 Seen = 0;
			for (const UNMStoryCondition* Cond : O->Conditions)
			{
				const uint32 W = Cond ? Cond->Word() : 0;
				for (const uint32 G : Groups)
				{
					if ((W & G) && (Seen & G))
					{
						Out.Add(FString::Printf(TEXT("%s: outcome %d has two conditions of the same kind (%s): No Mercy tests one of each kind."), *Name, K + 1, *Cond->Describe()));
					}
				}
				Seen |= W;
				if (Cond && W == 0)
				{
					Out.Add(FString::Printf(TEXT("%s: outcome %d: \"%s\" is never tested."), *Name, K + 1, *Cond->Describe()));
				}
			}
		}
		const int32 Want = Db ? Db->EntrantsOf(C->Match.Type) : 0;
		if (C->Match.Type == ENMStoryMatchType::RoyalRumbleList)
		{
			if (!Db || Db->RumbleListIndex(C->Match.RumbleList) < 0)
			{
				Out.Add(FString::Printf(TEXT("%s: a Royal Rumble from a list, but no list is picked."), *Name));
			}
		}
		else if (Want > 0 && C->Match.Cast.Num() < Want)
		{
			Out.Add(FString::Printf(TEXT("%s: the match casts %d but has %d cast slots."), *Name, Want, C->Match.Cast.Num()));
		}
		for (int32 K = 0; K < C->Match.Cast.Num(); ++K)
		{
			for (const FNMStoryCandidate& Cand : C->Match.Cast[K].Candidates)
			{
				if (Cand.Who == ENMStoryCastWho::RandomPool && (!Db || Db->PoolIndex(Cand.Pool) < 0))
				{
					Out.Add(FString::Printf(TEXT("%s: cast slot %d draws from a pool that DA_Story has not got."), *Name, K + 1));
				}
			}

		}
		if (C->PreScene && C->PreScene->Sequence.IsNull())
		{
			Out.Add(FString::Printf(TEXT("%s: its pre-match scene has no Level Sequence."), *Name));
		}
		if (C->Card.IsNull())
		{
			Out.Add(FString::Printf(TEXT("%s: no card art (the scenes' chapter card shows no title)."), *Name));
		}
	}
	for (int32 K = 0; K < 10; ++K)
	{
		if (PerStage[K] > 16)
		{
			Out.Add(FString::Printf(TEXT("Stage %d has %d chapters: a save keeps a stage's place in 4 bits, so 16 at most."), K + 1, PerStage[K]));
		}
	}
	return Out;
}

UNMStoryNode* UNMStoryEdGraphNode::GetStoryNode() const
{
	return Cast<UNMStoryNode>(NodeInstance);
}

bool UNMStoryEdGraphNode::IsStart() const { return NodeInstance && NodeInstance->IsA<UNMStoryStartNode>(); }
bool UNMStoryEdGraphNode::IsChapter() const { return NodeInstance && NodeInstance->IsA<UNMStoryChapterNode>(); }
bool UNMStoryEdGraphNode::IsOutcome() const { return NodeInstance && NodeInstance->IsA<UNMStoryOutcomeNode>(); }
bool UNMStoryEdGraphNode::IsEnd() const { return NodeInstance && NodeInstance->IsA<UNMStoryEndNode>(); }

void UNMStoryEdGraphNode::AllocateDefaultPins()
{
	const UClass* C = NodeInstance ? NodeInstance->GetClass() : ClassData.GetClass(true);
	const bool bStart = C && C->IsChildOf(UNMStoryStartNode::StaticClass());
	const bool bEnd = C && C->IsChildOf(UNMStoryEndNode::StaticClass());
	if (!bStart)
	{
		CreatePin(EGPD_Input, UNMStoryEdGraphSchema::PinCategory, TEXT("In"));
	}
	if (!bEnd)
	{
		CreatePin(EGPD_Output, UNMStoryEdGraphSchema::PinCategory, TEXT("Out"));
	}
}

void UNMStoryEdGraphNode::PostPlacedNewNode()
{
	Super::PostPlacedNewNode();
	if (UNMStoryStartNode* S = Cast<UNMStoryStartNode>(NodeInstance))
	{
		S->Side = Preset == ENMStoryEdNodePreset::StartChampion ? ENMStoryStartSide::DefendingChampion : S->Side;
	}
	if (UNMStoryEndNode* E = Cast<UNMStoryEndNode>(NodeInstance))
	{
		E->End = Preset == ENMStoryEdNodePreset::EndMissionFailed ? ENMStoryEnd::MissionFailed : E->End;
	}
	Preset = ENMStoryEdNodePreset::None;
}

int32 UNMStoryEdGraphNode::OutcomePlace() const
{
	const UNMStoryEdGraphNode* Chapter = IsOutcome() ? LinkedInto(this) : nullptr;
	if (!Chapter)
	{
		return 0;
	}
	TArray<UNMStoryEdGraphNode*> Siblings = LinkedFrom(Chapter);
	SortByPlace(Siblings);
	return Siblings.IndexOfByKey(this) + 1;
}

FText UNMStoryEdGraphNode::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	if (const UNMStoryStartNode* S = Cast<UNMStoryStartNode>(NodeInstance))
	{
		return FText::Format(LOCTEXT("StartTitle", "Start: {0}"), FText::FromString(EnumText(StaticEnum<ENMStoryStartSide>(), int64(S->Side))));
	}
	if (const UNMStoryChapterNode* C = Cast<UNMStoryChapterNode>(NodeInstance))
	{
		return FText::Format(LOCTEXT("ChapterTitle", "Chapter {0}  (stage {1})\n{2}"), FText::AsNumber(C->Number), FText::AsNumber(C->Stage), C->Title);
	}
	if (const UNMStoryOutcomeNode* O = Cast<UNMStoryOutcomeNode>(NodeInstance))
	{
		const int32 Place = OutcomePlace();
		return FText::FromString(FString::Printf(TEXT("%s%s"), Place > 0 ? *FString::Printf(TEXT("#%d  "), Place) : TEXT(""), O->IsOtherwise() ? TEXT("Otherwise") : TEXT("Outcome")));
	}
	if (const UNMStoryEndNode* E = Cast<UNMStoryEndNode>(NodeInstance))
	{
		return FText::FromString(EnumText(StaticEnum<ENMStoryEnd>(), int64(E->End)));
	}
	return LOCTEXT("Unknown", "Story Node");
}

FText UNMStoryEdGraphNode::GetDescription() const
{
	if (const UNMStoryChapterNode* C = Cast<UNMStoryChapterNode>(NodeInstance))
	{
		TArray<FString> Lines;
		Lines.Add(C->Match.Describe());
		if (C->PreScene)
		{
			Lines.Add(FString::Printf(TEXT("Scene first: %s"), *C->PreScene->Summary));
		}
		if (C->Match.Type == ENMStoryMatchType::RoyalRumbleList)
		{
			Lines.Add(FString::Printf(TEXT("Entrants: the list %s"), *C->Match.RumbleList.ToString()));
		}
		else
		{
			for (int32 K = 0; K < C->Match.Cast.Num(); ++K)
			{
				Lines.Add(FString::Printf(TEXT("%d. %s"), K + 1, *C->Match.Cast[K].Describe()));
			}
		}
		return FText::FromString(FString::Join(Lines, TEXT("\n")));
	}
	if (const UNMStoryOutcomeNode* O = Cast<UNMStoryOutcomeNode>(NodeInstance))
	{
		TArray<FString> Lines;
		if (O->Prize)
		{
			Lines.Add(FString::Printf(TEXT("%d WF$"), O->Prize));
		}
		if (O->Unlock == ENMStoryUnlock::Wrestler)
		{
			Lines.Add(FString::Printf(TEXT("Unlocks %s"), *O->UnlockWrestler.GetAssetName()));
		}
		else if (O->Unlock == ENMStoryUnlock::Belt)
		{
			Lines.Add(FString::Printf(TEXT("Unlocks the %s belt"), *EnumText(StaticEnum<ENMStoryTitle>(), int64(O->UnlockBelt))));
		}
		if (O->PostScene)
		{
			Lines.Add(FString::Printf(TEXT("Then: %s"), *O->PostScene->Summary));
		}
		return FText::FromString(FString::Join(Lines, TEXT("\n")));
	}
	return FText::GetEmpty();
}

FText UNMStoryEdGraphNode::GetTooltipText() const
{
	if (IsOutcome())
	{
		return LOCTEXT("OutcomeTip", "An outcome: taken when all its conditions hold. A chapter's outcomes are tried left to right; the one with no condition is Otherwise and must be last. Right-click it to add a condition.");
	}
	if (IsChapter())
	{
		return LOCTEXT("ChapterTip", "A chapter: its pre-match scene, then its match; wire its output to its outcomes.");
	}
	return Super::GetTooltipText();
}

bool UNMStoryEdGraphNode::CanUserDeleteNode() const
{
	return true;
}

void UNMStoryEdGraphNode::UpdateErrorMessage()
{
	ErrorMessage.Reset();
	if (const UNMStoryStartNode* S = Cast<UNMStoryStartNode>(NodeInstance))
	{
		ErrorMessage = S->Next ? FString() : TEXT("Wire it to the first chapter.");
	}
	else if (const UNMStoryChapterNode* C = Cast<UNMStoryChapterNode>(NodeInstance))
	{
		if (C->Outcomes.Num() == 0)
		{
			ErrorMessage = TEXT("No outcome.");
		}
		else if (!C->Outcomes.Last() || !C->Outcomes.Last()->IsOtherwise())
		{
			ErrorMessage = TEXT("The rightmost outcome must be Otherwise.");
		}
	}
	else if (const UNMStoryOutcomeNode* O = Cast<UNMStoryOutcomeNode>(NodeInstance))
	{
		ErrorMessage = !O->Next ? FString(TEXT("Leads nowhere.")) : !LinkedInto(this) ? FString(TEXT("No chapter.")) : FString();
	}
}

FLinearColor UNMStoryEdGraphNode::GetBodyColor() const
{
	if (IsStart())
	{
		return FLinearColor(0.08f, 0.35f, 0.12f);
	}
	if (IsChapter())
	{
		return FLinearColor(0.07f, 0.16f, 0.36f);
	}
	if (const UNMStoryOutcomeNode* O = Cast<UNMStoryOutcomeNode>(NodeInstance))
	{
		return O->IsOtherwise() ? FLinearColor(0.16f, 0.16f, 0.16f) : FLinearColor(0.3f, 0.2f, 0.06f);
	}
	if (const UNMStoryEndNode* E = Cast<UNMStoryEndNode>(NodeInstance))
	{
		return E->End == ENMStoryEnd::TitleWon ? FLinearColor(0.45f, 0.35f, 0.02f) : FLinearColor(0.4f, 0.05f, 0.05f);
	}
	return FLinearColor(0.1f, 0.1f, 0.1f);
}

void UNMStoryEdGraphNode::CreateAddConditionSubMenu(UToolMenu* Menu, UEdGraph* Graph) const
{
	TSharedRef<SGraphEditorActionMenuAI> Widget = SNew(SGraphEditorActionMenuAI)
		.GraphObj(Graph)
		.GraphNode(const_cast<UNMStoryEdGraphNode*>(this))
		.SubNodeFlags(1)
		.AutoExpandActionMenu(true);
	FToolMenuSection& Section = Menu->FindOrAddSection("Section");
	Section.AddEntry(FToolMenuEntry::InitWidget("ConditionWidget", Widget, FText(), true));
}

void UNMStoryEdGraphNode::GetNodeContextMenuActions(UToolMenu* Menu, UGraphNodeContextMenuContext* Context) const
{
	Super::GetNodeContextMenuActions(Menu, Context);
	if (IsOutcome())
	{
		FToolMenuSection& Section = Menu->FindOrAddSection("NMStoryOutcome");
		Section.AddSubMenu("AddCondition", LOCTEXT("AddCondition", "Add Condition..."), LOCTEXT("AddConditionTip", "Adds a condition the outcome needs"),
			FNewToolMenuDelegate::CreateUObject(this, &UNMStoryEdGraphNode::CreateAddConditionSubMenu, const_cast<UEdGraph*>(Context->Graph.Get())));
	}
}

UNMStoryEdGraphNode_Condition::UNMStoryEdGraphNode_Condition()
{
	bIsSubNode = true;
}

FText UNMStoryEdGraphNode_Condition::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	const UClass* C = NodeInstance ? NodeInstance->GetClass() : nullptr;
	return C ? C->GetDisplayNameText() : LOCTEXT("Condition", "Condition");
}

FText UNMStoryEdGraphNode_Condition::GetDescription() const
{
	const UNMStoryCondition* C = Cast<UNMStoryCondition>(NodeInstance);
	return C ? FText::FromString(C->Describe()) : FText::GetEmpty();
}

void UNMStoryEdGraphSchema::CreateDefaultNodesForGraph(UEdGraph& Graph) const
{
	FGraphNodeCreator<UNMStoryEdGraphNode> Creator(Graph);
	UNMStoryEdGraphNode* Start = Creator.CreateNode();
	Start->ClassData = FGraphNodeClassData(UNMStoryStartNode::StaticClass(), FString());
	Creator.Finalize();
}

void UNMStoryEdGraphSchema::GetGraphContextActions(FGraphContextMenuBuilder& Builder) const
{
	const UNMStoryEdGraphNode* From = Builder.FromPin ? Cast<UNMStoryEdGraphNode>(Builder.FromPin->GetOwningNode()) : nullptr;
	struct FEntry
	{
		UClass* Class;
		ENMStoryEdNodePreset Preset;
		FText Name;
		FText Tip;
	};
	const FEntry Entries[] = {
		{ UNMStoryChapterNode::StaticClass(), ENMStoryEdNodePreset::None, LOCTEXT("NewChapter", "Chapter"), LOCTEXT("NewChapterTip", "A chapter: a scene, a match, its outcomes") },
		{ UNMStoryOutcomeNode::StaticClass(), ENMStoryEdNodePreset::None, LOCTEXT("NewOutcome", "Outcome"), LOCTEXT("NewOutcomeTip", "An outcome of a chapter: its conditions, its prize, where it leads") },
		{ UNMStoryEndNode::StaticClass(), ENMStoryEdNodePreset::None, LOCTEXT("NewWon", "End: Title Won"), LOCTEXT("NewWonTip", "The story is won") },
		{ UNMStoryEndNode::StaticClass(), ENMStoryEdNodePreset::EndMissionFailed, LOCTEXT("NewFailed", "End: Mission Failed"), LOCTEXT("NewFailedTip", "Retry while continues are left, else Game Over") },
		{ UNMStoryStartNode::StaticClass(), ENMStoryEdNodePreset::None, LOCTEXT("NewStart", "Start: Challenger"), LOCTEXT("NewStartTip", "Where a new story starts") },
		{ UNMStoryStartNode::StaticClass(), ENMStoryEdNodePreset::StartChampion, LOCTEXT("NewStartChamp", "Start: Defending Champion"), LOCTEXT("NewStartChampTip", "Where a story starts when the player already holds the title") },
	};
	for (const FEntry& E : Entries)
	{
		if (From)
		{
			// dragged from a pin: only what that pin can wire to
			const bool bOk = From->IsStart() ? E.Class == UNMStoryChapterNode::StaticClass()
				: From->IsChapter() ? E.Class == UNMStoryOutcomeNode::StaticClass()
				: From->IsOutcome() ? (E.Class == UNMStoryChapterNode::StaticClass() || E.Class == UNMStoryEndNode::StaticClass()) : false;
			if (!bOk)
			{
				continue;
			}
		}
		TSharedPtr<FAISchemaAction_NewNode> Action = AddNewNodeAction(Builder, LOCTEXT("Category", "Story"), E.Name, E.Tip);
		UNMStoryEdGraphNode* Template = NewObject<UNMStoryEdGraphNode>(Builder.OwnerOfTemporaries);
		Template->ClassData = FGraphNodeClassData(E.Class, FString());
		Template->Preset = E.Preset;
		Action->NodeTemplate = Template;
	}
}

const FPinConnectionResponse UNMStoryEdGraphSchema::CanCreateConnection(const UEdGraphPin* A, const UEdGraphPin* B) const
{
	if (A->GetOwningNode() == B->GetOwningNode())
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("SameNode", "Both are on the same node"));
	}
	const UEdGraphPin* Out = A->Direction == EGPD_Output ? A : B;
	const UEdGraphPin* In = A->Direction == EGPD_Output ? B : A;
	if (Out->Direction != EGPD_Output || In->Direction != EGPD_Input)
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("Direction", "Wire an output to an input"));
	}
	const UNMStoryEdGraphNode* From = Cast<UNMStoryEdGraphNode>(Out->GetOwningNode());
	const UNMStoryEdGraphNode* To = Cast<UNMStoryEdGraphNode>(In->GetOwningNode());
	if (!From || !To)
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, FText::GetEmpty());
	}
	const ECanCreateConnectionResponse BreakOut = Out == A ? CONNECT_RESPONSE_BREAK_OTHERS_A : CONNECT_RESPONSE_BREAK_OTHERS_B;
	const ECanCreateConnectionResponse BreakIn = In == A ? CONNECT_RESPONSE_BREAK_OTHERS_A : CONNECT_RESPONSE_BREAK_OTHERS_B;
	if (From->IsStart())
	{
		return To->IsChapter() ? FPinConnectionResponse(BreakOut, LOCTEXT("StartOk", "The story starts here"))
			: FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("StartBad", "A start leads to a chapter"));
	}
	if (From->IsChapter())
	{
		return To->IsOutcome() ? FPinConnectionResponse(BreakIn, LOCTEXT("ChapterOk", "An outcome of this chapter"))
			: FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("ChapterBad", "A chapter leads to its outcomes"));
	}
	if (From->IsOutcome())
	{
		return To->IsChapter() || To->IsEnd() ? FPinConnectionResponse(BreakOut, LOCTEXT("OutcomeOk", "The story goes on here"))
			: FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("OutcomeBad", "An outcome leads to a chapter or an End"));
	}
	return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, FText::GetEmpty());
}

void UNMStoryEdGraphSchema::GetSubNodeClasses(int32 SubNodeFlags, TArray<FGraphNodeClassData>& ClassData, UClass*& GraphNodeClass) const
{
	for (TObjectIterator<UClass> It; It; ++It)
	{
		if (It->IsChildOf(UNMStoryCondition::StaticClass()) && !It->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
		{
			ClassData.Add(FGraphNodeClassData(*It, FString()));
		}
	}
	GraphNodeClass = UNMStoryEdGraphNode_Condition::StaticClass();
}

bool UNMStoryEdGraphSchema::IsCacheVisualizationOutOfDate(int32 InVisualizationCacheID) const
{
	return CurrentCacheRefreshID != InVisualizationCacheID;
}

int32 UNMStoryEdGraphSchema::GetCurrentVisualizationCacheID() const
{
	return CurrentCacheRefreshID;
}

void UNMStoryEdGraphSchema::ForceVisualizationCacheClear() const
{
	++CurrentCacheRefreshID;
}

#undef LOCTEXT_NAMESPACE
