
#include "AITree/NMAITreeValidator.h"

#include "AI/Tree/NMAITree.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Misc/DataValidation.h"

#define LOCTEXT_NAMESPACE "NMAITreeValidator"

namespace
{
	void CheckNumber(const FNMAINumber& N, const FString& Where, TArray<FString>& Out)
	{
		if (N.Kind == ENMAINumber::Value && NMAIVocab::ValueId(N.Value) < 0)
		{
			Out.Add(FString::Printf(TEXT("%s: the game has no value \"%s\""), *Where, *N.Value.ToString()));
		}
		if (N.Kind == ENMAINumber::Table && N.Rows.Num() == 0)
		{
			Out.Add(FString::Printf(TEXT("%s: a by-personality table without rows"), *Where));
		}
	}

	void CheckTree(const UBTCompositeNode* C, TArray<FString>& Out)
	{
		const FString Here = C->GetNodeName();
		if (!C->IsA<UNMBTComposite_Steps>() && !C->IsA<UNMBTComposite_EachBody>() && !C->IsA<UNMBTComposite_WithBody>())
		{
			Out.Add(FString::Printf(TEXT("%s: %s is not an NM node; the CPU's runner skips it"), *Here, *C->GetClass()->GetName()));
		}
		if (const UNMBTComposite_WithBody* W = Cast<UNMBTComposite_WithBody>(C))
		{
			CheckNumber(W->Body, Here, Out);
		}
		for (const FBTCompositeChild& Ch : C->Children)
		{
			const UBTNode* N = Ch.ChildComposite ? static_cast<const UBTNode*>(Ch.ChildComposite) : static_cast<const UBTNode*>(Ch.ChildTask);
			const FString Step = N ? N->GetNodeName() : FString(TEXT("(empty step)"));
			for (int32 i = 0; i < Ch.Decorators.Num(); ++i)
			{
				const UBTDecorator* D = Ch.Decorators[i];
				const FString Cond = D ? Step + TEXT(" / ") + D->GetNodeName() : Step;
				if (!D || !D->IsA<UNMBTDecorator_Base>())
				{
					Out.Add(FString::Printf(TEXT("%s: %s is not an NM condition; the runner treats it as failing"), *Cond, D ? *D->GetClass()->GetName() : TEXT("null")));
					continue;
				}
				if (D->IsA<UNMBTDecorator_Else>() && i != 0)
				{
					Out.Add(FString::Printf(TEXT("%s: NM Else must be the step's first condition"), *Cond));
				}
				if (const UNMBTDecorator_Fact* F = Cast<UNMBTDecorator_Fact>(D))
				{
					if (NMAIVocab::FactId(F->Fact) < 0)
					{
						Out.Add(FString::Printf(TEXT("%s: the game has no fact \"%s\""), *Cond, *F->Fact.ToString()));
					}
				}
				if (const UNMBTDecorator_Test* T = Cast<UNMBTDecorator_Test>(D))
				{
					CheckNumber(T->Left, Cond, Out);
					CheckNumber(T->Right, Cond, Out);
				}
				if (const UNMBTDecorator_Chance* Ch2 = Cast<UNMBTDecorator_Chance>(D))
				{
					CheckNumber(Ch2->Base, Cond, Out);
					if (Ch2->bMultiply)
					{
						CheckNumber(Ch2->Multiplier, Cond, Out);
					}
				}
				if (const UNMBTDecorator_Ask* A = Cast<UNMBTDecorator_Ask>(D))
				{
					if (!A->Tree)
					{
						Out.Add(FString::Printf(TEXT("%s: NM Asks has no tree"), *Cond));
					}
				}
			}
			if (Ch.ChildComposite)
			{
				CheckTree(Ch.ChildComposite, Out);
				continue;
			}
			const UBTTaskNode* T = Ch.ChildTask;
			if (const UNMBTTask_Call* Call = Cast<UNMBTTask_Call>(T))
			{
				if (!Call->GetTree())
				{
					Out.Add(FString::Printf(TEXT("%s: NM Call has no tree"), *Step));
				}
				continue;
			}
			if (!T || !T->IsA<UNMBTTask_Base>())
			{
				Out.Add(FString::Printf(TEXT("%s: %s is not an NM node; the CPU's runner skips it"), *Step, T ? *T->GetClass()->GetName() : TEXT("null")));
				continue;
			}
			if (const UNMBTTask_Act* Act = Cast<UNMBTTask_Act>(T))
			{
				if (NMAIVocab::ActId(Act->Act) < 0)
				{
					Out.Add(FString::Printf(TEXT("%s: the game has no action \"%s\""), *Step, *Act->Act.ToString()));
				}
				for (const FNMAINumber& Arg : Act->Args)
				{
					CheckNumber(Arg, Step, Out);
				}
			}
			if (const UNMBTTask_PickPlan* P = Cast<UNMBTTask_PickPlan>(T))
			{
				if (P->Rows.Num() == 0)
				{
					Out.Add(FString::Printf(TEXT("%s: NM Pick Plan has no rows"), *Step));
				}
			}
			if (const UNMBTTask_Compute* Cm = Cast<UNMBTTask_Compute>(T))
			{
				for (const FNMAIComputeStep& S : Cm->Steps)
				{
					CheckNumber(S.Operand, Step, Out);
					if (S.Only.bUsed && !S.Only.Fact.IsNone() && NMAIVocab::FactId(S.Only.Fact) < 0)
					{
						Out.Add(FString::Printf(TEXT("%s: the game has no fact \"%s\""), *Step, *S.Only.Fact.ToString()));
					}
				}
			}
			if (const UNMBTTask_SetPlan* SP = Cast<UNMBTTask_SetPlan>(T))
			{
				if (SP->bPlanFromNumber)
				{
					CheckNumber(SP->PlanFrom, Step, Out);
				}
			}
		}
	}
}

bool UNMAITreeValidator::CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const
{
	return InObject && InObject->IsA<UBehaviorTree>() && InObject->GetName().StartsWith(TEXT("BT_NM_"));
}

EDataValidationResult UNMAITreeValidator::ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context)
{
	const UBehaviorTree* BT = Cast<UBehaviorTree>(InAsset);
	TArray<FString> Problems;
	if (!BT || !BT->RootNode || !BT->RootNode->IsA<UNMBTComposite_Steps>())
	{
		Problems.Add(TEXT("the tree's root must be an NM Steps (the function's body)"));
	}
	else
	{
		CheckTree(BT->RootNode, Problems);
	}
	for (const FString& P : Problems)
	{
		AssetFails(InAsset, FText::FromString(P));
	}
	if (Problems.Num() == 0)
	{
		AssetPasses(InAsset);
		return EDataValidationResult::Valid;
	}
	return EDataValidationResult::Invalid;
}

#undef LOCTEXT_NAMESPACE
