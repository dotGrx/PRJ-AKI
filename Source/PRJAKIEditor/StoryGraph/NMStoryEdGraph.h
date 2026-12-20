// The Story Graph editor's graph: an AIGraph whose nodes hold the story's runtime nodes; UpdateAsset writes the wires back into them
// on every change and on save.

#pragma once

#include "CoreMinimal.h"
#include "AIGraph.h"
#include "AIGraphNode.h"
#include "AIGraphSchema.h"
#include "NMStoryEdGraph.generated.h"

class UNMStoryGraph;
class UNMStoryNode;

UCLASS()
class UNMStoryEdGraph : public UAIGraph
{
	GENERATED_BODY()

public:
	virtual void UpdateAsset(int32 UpdateFlags = 0) override;
	TArray<FString> Validate() const;
	/** The story graph this edits. */
	UNMStoryGraph* GetStory() const;
};

UENUM()
enum class ENMStoryEdNodePreset : uint8
{
	None,
	StartChampion,
	EndMissionFailed,
};

UCLASS()
class UNMStoryEdGraphNode : public UAIGraphNode
{
	GENERATED_BODY()

public:
	UPROPERTY() ENMStoryEdNodePreset Preset = ENMStoryEdNodePreset::None;

	virtual void AllocateDefaultPins() override;
	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FText GetDescription() const override;
	virtual FText GetTooltipText() const override;
	virtual void PostPlacedNewNode() override;
	virtual void GetNodeContextMenuActions(class UToolMenu* Menu, class UGraphNodeContextMenuContext* Context) const override;
	virtual void UpdateErrorMessage() override;
	virtual bool CanUserDeleteNode() const override;

	UNMStoryNode* GetStoryNode() const;
	bool IsStart() const;
	bool IsChapter() const;
	bool IsOutcome() const;
	bool IsEnd() const;
	int32 OutcomePlace() const;
	FLinearColor GetBodyColor() const;

private:
	void CreateAddConditionSubMenu(class UToolMenu* Menu, UEdGraph* Graph) const;
};

/** A condition, inside an Outcome node. */
UCLASS()
class UNMStoryEdGraphNode_Condition : public UAIGraphNode
{
	GENERATED_BODY()

public:
	UNMStoryEdGraphNode_Condition();
	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FText GetDescription() const override;
	virtual void AllocateDefaultPins() override {}
};

UCLASS()
class UNMStoryEdGraphSchema : public UAIGraphSchema
{
	GENERATED_BODY()

public:
	static const FName PinCategory;

	virtual void CreateDefaultNodesForGraph(UEdGraph& Graph) const override;
	virtual void GetGraphContextActions(FGraphContextMenuBuilder& ContextMenuBuilder) const override;
	virtual const FPinConnectionResponse CanCreateConnection(const UEdGraphPin* A, const UEdGraphPin* B) const override;
	virtual void GetSubNodeClasses(int32 SubNodeFlags, TArray<FGraphNodeClassData>& ClassData, UClass*& GraphNodeClass) const override;
	virtual bool IsCacheVisualizationOutOfDate(int32 InVisualizationCacheID) const override;
	virtual int32 GetCurrentVisualizationCacheID() const override;
	virtual void ForceVisualizationCacheClear() const override;

private:
	static int32 CurrentCacheRefreshID;
};
