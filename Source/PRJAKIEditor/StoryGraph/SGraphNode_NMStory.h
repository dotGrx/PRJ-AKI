// The Story Graph editor's node and condition widgets.

#pragma once

#include "CoreMinimal.h"
#include "EdGraphUtilities.h"
#include "SGraphNodeAI.h"

class UNMStoryEdGraphNode;
class UNMStoryEdGraphNode_Condition;
class SVerticalBox;

class SGraphNode_NMStory : public SGraphNodeAI
{
public:
	SLATE_BEGIN_ARGS(SGraphNode_NMStory) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, UNMStoryEdGraphNode* InNode);
	virtual void UpdateGraphNode() override;
	virtual void CreatePinWidgets() override;
	virtual void AddSubNode(TSharedPtr<SGraphNode> SubNodeWidget) override;

private:
	FSlateColor GetBodyColor() const;
	FSlateColor GetBorderColor() const;
	FText GetErrorText() const;
	EVisibility GetErrorVisibility() const;
	TSharedPtr<SVerticalBox> ConditionsBox;
};

class SGraphNode_NMStoryCondition : public SGraphNodeAI
{
public:
	SLATE_BEGIN_ARGS(SGraphNode_NMStoryCondition) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, UNMStoryEdGraphNode_Condition* InNode);
	virtual void UpdateGraphNode() override;

private:
	FSlateColor GetBorderColor() const;
};

class FNMStoryGraphNodeFactory : public FGraphPanelNodeFactory
{
public:
	virtual TSharedPtr<SGraphNode> CreateNode(UEdGraphNode* Node) const override;
};
