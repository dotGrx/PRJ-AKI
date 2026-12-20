
#include "StoryGraph/SGraphNode_NMStory.h"

#include "NodeFactory.h"
#include "SGraphPanel.h"
#include "StoryGraph/NMStoryEdGraph.h"
#include "Styling/AppStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "NMStoryGraph"

void SGraphNode_NMStory::Construct(const FArguments& InArgs, UNMStoryEdGraphNode* InNode)
{
	SGraphNodeAI::Construct(SGraphNodeAI::FArguments(), InNode);
}

void SGraphNode_NMStory::AddSubNode(TSharedPtr<SGraphNode> SubNodeWidget)
{
	SGraphNodeAI::AddSubNode(SubNodeWidget);
	if (ConditionsBox.IsValid())
	{
		ConditionsBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 2.f))
		[
			SubNodeWidget.ToSharedRef()
		];
	}
}

FSlateColor SGraphNode_NMStory::GetBodyColor() const
{
	const UNMStoryEdGraphNode* N = Cast<UNMStoryEdGraphNode>(GraphNode);
	return N ? N->GetBodyColor() : FLinearColor::Black;
}

FSlateColor SGraphNode_NMStory::GetBorderColor() const
{
	return IsSelectedExclusively() ? FLinearColor(1.f, 0.75f, 0.2f) : FLinearColor(0.02f, 0.02f, 0.02f);
}

FText SGraphNode_NMStory::GetErrorText() const
{
	const UNMStoryEdGraphNode* N = Cast<UNMStoryEdGraphNode>(GraphNode);
	return N ? FText::FromString(N->ErrorMessage) : FText::GetEmpty();
}

EVisibility SGraphNode_NMStory::GetErrorVisibility() const
{
	const UNMStoryEdGraphNode* N = Cast<UNMStoryEdGraphNode>(GraphNode);
	return N && !N->ErrorMessage.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed;
}

void SGraphNode_NMStory::UpdateGraphNode()
{
	InputPins.Empty();
	OutputPins.Empty();
	RightNodeBox.Reset();
	LeftNodeBox.Reset();
	SubNodes.Reset();
	SAssignNew(ConditionsBox, SVerticalBox);

	UNMStoryEdGraphNode* N = Cast<UNMStoryEdGraphNode>(GraphNode);
	if (N && N->IsOutcome())
	{
		for (UAIGraphNode* Sub : N->SubNodes)
		{
			if (!Sub)
			{
				continue;
			}
			TSharedPtr<SGraphNode> W = FNodeFactory::CreateNodeWidget(Sub);
			if (OwnerGraphPanelPtr.IsValid())
			{
				W->SetOwner(OwnerGraphPanelPtr.Pin().ToSharedRef());
				OwnerGraphPanelPtr.Pin()->AttachGraphEvents(W);
			}
			AddSubNode(W);
			W->UpdateGraphNode();
		}
	}

	const float Width = N && N->IsChapter() ? 260.f : N && N->IsOutcome() ? 220.f : 180.f;
	GetOrAddSlot(ENodeZone::Center)
	.HAlign(HAlign_Fill)
	.VAlign(VAlign_Center)
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("Graph.StateNode.Body"))
		.BorderBackgroundColor(this, &SGraphNode_NMStory::GetBorderColor)
		.Padding(2.f)
		.OnMouseButtonDown(this, &SGraphNode_NMStory::OnMouseDown)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).MinDesiredHeight(8.f)
				[
					SAssignNew(LeftNodeBox, SVerticalBox)
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("Graph.StateNode.Body"))
				.BorderBackgroundColor(this, &SGraphNode_NMStory::GetBodyColor)
				.Padding(FMargin(8.f, 6.f))
				[
					SNew(SBox).WidthOverride(Width)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(this, &SGraphNode_NMStory::GetTitle)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
							.ColorAndOpacity(FLinearColor::White)
							.AutoWrapText(true)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
						[
							SNew(STextBlock)
							.Visibility(this, &SGraphNode_NMStory::GetDescriptionVisibility)
							.Text(this, &SGraphNode_NMStory::GetDescription)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
							.ColorAndOpacity(FLinearColor(0.85f, 0.85f, 0.85f))
							.AutoWrapText(true)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
						[
							ConditionsBox.ToSharedRef()
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
						[
							SNew(STextBlock)
							.Visibility(this, &SGraphNode_NMStory::GetErrorVisibility)
							.Text(this, &SGraphNode_NMStory::GetErrorText)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
							.ColorAndOpacity(FLinearColor(1.f, 0.35f, 0.3f))
							.AutoWrapText(true)
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).MinDesiredHeight(8.f)
				[
					SAssignNew(RightNodeBox, SVerticalBox)
				]
			]
		]
	];
	CreatePinWidgets();
}

void SGraphNode_NMStory::CreatePinWidgets()
{
	const UNMStoryEdGraphNode* N = Cast<UNMStoryEdGraphNode>(GraphNode);
	if (!N)
	{
		return;
	}
	for (UEdGraphPin* Pin : N->Pins)
	{
		if (Pin && !Pin->bHidden)
		{
			AddPin(SNew(SGraphPinAI, Pin));
		}
	}
}

void SGraphNode_NMStoryCondition::Construct(const FArguments& InArgs, UNMStoryEdGraphNode_Condition* InNode)
{
	SGraphNodeAI::Construct(SGraphNodeAI::FArguments(), InNode);
}

FSlateColor SGraphNode_NMStoryCondition::GetBorderColor() const
{
	return IsSelectedExclusively() ? FLinearColor(1.f, 0.75f, 0.2f) : FLinearColor(0.12f, 0.1f, 0.25f);
}

void SGraphNode_NMStoryCondition::UpdateGraphNode()
{
	InputPins.Empty();
	OutputPins.Empty();
	GetOrAddSlot(ENodeZone::Center)
	.HAlign(HAlign_Fill)
	.VAlign(VAlign_Center)
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("Graph.StateNode.Body"))
		.BorderBackgroundColor(this, &SGraphNode_NMStoryCondition::GetBorderColor)
		.Padding(FMargin(6.f, 3.f))
		.OnMouseButtonDown(this, &SGraphNode_NMStoryCondition::OnMouseDown)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(this, &SGraphNode_NMStoryCondition::GetTitle).Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
				.ColorAndOpacity(FLinearColor(0.75f, 0.7f, 1.f))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(this, &SGraphNode_NMStoryCondition::GetDescription).Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				.ColorAndOpacity(FLinearColor::White).AutoWrapText(true)
			]
		]
	];
}

TSharedPtr<SGraphNode> FNMStoryGraphNodeFactory::CreateNode(UEdGraphNode* Node) const
{
	if (UNMStoryEdGraphNode_Condition* C = Cast<UNMStoryEdGraphNode_Condition>(Node))
	{
		return SNew(SGraphNode_NMStoryCondition, C);
	}
	if (UNMStoryEdGraphNode* N = Cast<UNMStoryEdGraphNode>(Node))
	{
		return SNew(SGraphNode_NMStory, N);
	}
	return nullptr;
}

#undef LOCTEXT_NAMESPACE
