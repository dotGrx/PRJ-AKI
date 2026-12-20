
#include "AITree/NMAITreeBuildLibrary.h"

#include "AI/Tree/NMAITree.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTreeGraph.h"
#include "BehaviorTreeGraphNode.h"
#include "BehaviorTreeGraphNode_Root.h"
#include "Dom/JsonObject.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_BehaviorTree.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "ObjectTools.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMAITreeBuild, Log, All);

namespace
{
	const TCHAR* TreeDir = NMPaths::AITreeFolder;

	struct FReport
	{
		TArray<FString> Lines;
		int32 Problems = 0;
		void Say(const FString& S) { Lines.Add(S); UE_LOG(LogNMAITreeBuild, Display, TEXT("NMAITREEBUILD %s"), *S); }
		void Bad(const FString& S) { ++Problems; Lines.Add(TEXT("PROBLEM ") + S); UE_LOG(LogNMAITreeBuild, Warning, TEXT("NMAITREEBUILD PROBLEM %s"), *S); }
		FString Text() const { return (Problems == 0 ? FString(TEXT("OK\n")) : FString::Printf(TEXT("%d PROBLEM(S)\n"), Problems)) + FString::Join(Lines, TEXT("\n")); }
	};

	UPackage* PackageFor(const FString& Name)
	{
		UPackage* P = CreatePackage(*(FString(TreeDir) / Name));
		P->FullyLoad();
		return P;
	}

	template <typename T>
	T* MakeAsset(const FString& Name, bool& bNew)
	{
		UPackage* Package = PackageFor(Name);
		T* A = FindObject<T>(Package, *Name);
		bNew = A == nullptr;
		if (!A)
		{
			if (UObject* Old = FindObject<UObject>(Package, *Name))
			{
				Old->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			}
			A = NewObject<T>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
			FAssetRegistryModule::AssetCreated(A);
		}
		return A;
	}

	bool SaveAsset(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		return UPackage::SavePackage(Package, Asset, *File, Args);
	}

	FString Str(const TSharedPtr<FJsonObject>& O, const TCHAR* F) { FString S; if (O) { O->TryGetStringField(F, S); } return S; }
	double Num(const TSharedPtr<FJsonObject>& O, const TCHAR* F, double Def = 0.0) { double V = Def; if (O) { O->TryGetNumberField(F, V); } return V; }
	bool Bool(const TSharedPtr<FJsonObject>& O, const TCHAR* F) { bool B = false; if (O) { O->TryGetBoolField(F, B); } return B; }
	TSharedPtr<FJsonObject> Obj(const TSharedPtr<FJsonObject>& O, const TCHAR* F)
	{
		const TSharedPtr<FJsonObject>* R = nullptr;
		return O && O->TryGetObjectField(F, R) && R ? *R : nullptr;
	}
	TArray<TSharedPtr<FJsonValue>> Arr(const TSharedPtr<FJsonObject>& O, const TCHAR* F)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		return O && O->TryGetArrayField(F, A) && A ? *A : TArray<TSharedPtr<FJsonValue>>();
	}

	/** As the runtime's descriptions: whole numbers without a fraction; hex for bits and for list members of 16 and up. */
	FString Hex(double V)
	{
		const int64 I = int64(V);
		if (double(I) != V)
		{
			return FString::SanitizeFloat(V);
		}
		return I >= 16 ? FString::Printf(TEXT("0x%llX"), I) : FString::Printf(TEXT("%lld"), I);
	}

	ENMAIThen ThenOf(const FString& S)
	{
		if (S == TEXT("return_true")) { return ENMAIThen::ReturnTrue; }
		if (S == TEXT("return_false")) { return ENMAIThen::ReturnFalse; }
		if (S == TEXT("continue")) { return ENMAIThen::Continue; }
		return ENMAIThen::Return;
	}

	ENMAIPrecision PrecOf(const FString& S) { return S == TEXT("f32") ? ENMAIPrecision::F32 : (S == TEXT("int") ? ENMAIPrecision::Int : ENMAIPrecision::F64); }
	ENMAITrunc TruncOf(const FString& S) { return S == TEXT("i32") ? ENMAITrunc::I32 : (S == TEXT("i16") ? ENMAITrunc::I16 : ENMAITrunc::None); }

	FString PlanName(int32 P)
	{
		return FString::Printf(TEXT("0x%02X %s"), P, NMAIVocab::PlanText(P));
	}

	struct FBuilder
	{
		FReport& Rep;
		TMap<FString, UBehaviorTree*> Trees;
		UBehaviorTree* BT = nullptr;
		FString TreeName;

		explicit FBuilder(FReport& R) : Rep(R) {}

		FNMAINumber Number(const TSharedPtr<FJsonObject>& O)
		{
			FNMAINumber N;
			if (!O)
			{
				return N;
			}
			const FString K = Str(O, TEXT("k"));
			if (K == TEXT("const"))
			{
				N.Kind = ENMAINumber::Constant;
				N.Constant = Num(O, TEXT("v"));
			}
			else if (K == TEXT("value"))
			{
				N.Kind = ENMAINumber::Value;
				N.Value = FName(*Str(O, TEXT("v")));
				N.Arg = int32(Num(O, TEXT("arg")));
				N.Arg2 = int32(Num(O, TEXT("arg2")));
				if (NMAIVocab::ValueId(N.Value) < 0)
				{
					Rep.Bad(FString::Printf(TEXT("%s: the game has no value %s (rebuild the editor after prjaki_ai_trees.py build)"), *TreeName, *N.Value.ToString()));
				}
			}
			else if (K == TEXT("reg"))
			{
				N.Kind = ENMAINumber::Register;
				N.Register = FName(*Str(O, TEXT("v")));
			}
			else if (K == TEXT("table"))
			{
				N.Kind = ENMAINumber::Table;
				N.Param = ENMAIPersonality(uint8(int32(Num(O, TEXT("param")))));
				const FString I = Str(O, TEXT("index"));
				N.Index = I == TEXT("and3") ? ENMAITableIndex::And3 : (I == TEXT("raw") ? ENMAITableIndex::Raw : (I == TEXT("div3") ? ENMAITableIndex::Div3
					: (I == TEXT("cap") ? ENMAITableIndex::Cap : ENMAITableIndex::Level5)));
				N.Cap = int32(Num(O, TEXT("cap")));
				for (const TSharedPtr<FJsonValue>& V : Arr(O, TEXT("rows")))
				{
					N.Rows.Add(V->AsNumber());
				}
				N.bFloatRows = Bool(O, TEXT("float"));
				N.TableName = Str(O, TEXT("name"));
				N.Label = Str(O, TEXT("label"));
			}
			return N;
		}

		FString NumberShort(const FNMAINumber& N, bool bHex = false) const
		{
			return N.Describe();
		}

		UBehaviorTree* TreeRef(const FString& Name)
		{
			UBehaviorTree** T = Trees.Find(Name);
			if (!T)
			{
				Rep.Bad(FString::Printf(TEXT("%s: calls a missing tree %s"), *TreeName, *Name));
				return nullptr;
			}
			return *T;
		}

		UBTDecorator* Decorator(const TSharedPtr<FJsonObject>& C)
		{
			const FString K = Str(C, TEXT("k"));
			const bool bNot = Bool(C, TEXT("not"));
			UNMBTDecorator_Base* D = nullptr;
			FString Name;
			if (K == TEXT("else"))
			{
				D = NewObject<UNMBTDecorator_Else>(BT);
				Name = TEXT("Else");
			}
			else if (K == TEXT("test"))
			{
				UNMBTDecorator_Test* T = NewObject<UNMBTDecorator_Test>(BT);
				T->Left = Number(Obj(C, TEXT("left")));
				T->Op = Str(C, TEXT("op"));
				if (T->Op == TEXT("in"))
				{
					TArray<FString> L;
					for (const TSharedPtr<FJsonValue>& V : Arr(C, TEXT("right")))
					{
						T->List.Add(int32(int64(V->AsNumber())));
						L.Add(Hex(V->AsNumber()));
					}
					Name = FString::Printf(TEXT("%s in {%s}"), *NumberShort(T->Left), *FString::Join(L, TEXT(", ")));
				}
				else
				{
					T->Right = Number(Obj(C, TEXT("right")));
					Name = FString::Printf(TEXT("%s %s %s"), *NumberShort(T->Left), *T->Op, *NumberShort(T->Right, T->Op == TEXT("any") || T->Op == TEXT("none")));
				}
				D = T;
			}
			else if (K == TEXT("fact"))
			{
				UNMBTDecorator_Fact* F = NewObject<UNMBTDecorator_Fact>(BT);
				F->Fact = FName(*Str(C, TEXT("fact")));
				TArray<FString> A;
				for (const TSharedPtr<FJsonValue>& V : Arr(C, TEXT("args")))
				{
					F->Args.Add(int32(int64(V->AsNumber())));
					A.Add(Hex(V->AsNumber()));
				}
				if (NMAIVocab::FactId(F->Fact) < 0)
				{
					Rep.Bad(FString::Printf(TEXT("%s: the game has no fact %s (rebuild the editor)"), *TreeName, *F->Fact.ToString()));
				}
				Name = F->Fact.ToString() + (A.Num() ? TEXT("(") + FString::Join(A, TEXT(", ")) + TEXT(")") : FString());
				D = F;
			}
			else if (K == TEXT("chance"))
			{
				UNMBTDecorator_Chance* Ch = NewObject<UNMBTDecorator_Chance>(BT);
				Ch->Base = Number(Obj(C, TEXT("base")));
				const TSharedPtr<FJsonObject> Mul = Obj(C, TEXT("mul"));
				Ch->bMultiply = Mul.IsValid();
				if (Mul)
				{
					Ch->Multiplier = Number(Mul);
				}
				Ch->Precision = PrecOf(Str(C, TEXT("prec")));
				Ch->Trunc = TruncOf(Str(C, TEXT("trunc")));
				Name = TEXT("Chance ") + NumberShort(Ch->Base) + (Mul ? TEXT(" x ") + NumberShort(Ch->Multiplier) : FString());
				D = Ch;
			}
			else if (K == TEXT("ask"))
			{
				UNMBTDecorator_Ask* A = NewObject<UNMBTDecorator_Ask>(BT);
				const FString T = Str(C, TEXT("tree"));
				A->Tree = TreeRef(T);
				TArray<FString> P;
				for (const TSharedPtr<FJsonValue>& V : Arr(C, TEXT("args")))
				{
					A->Args.Add(Number(V->AsObject()));
					P.Add(NumberShort(A->Args.Last()));
				}
				Name = TEXT("Asks ") + T + (P.Num() ? TEXT("(") + FString::Join(P, TEXT(", ")) + TEXT(")") : FString());
				D = A;
			}
			else
			{
				Rep.Bad(FString::Printf(TEXT("%s: unknown condition %s"), *TreeName, *K));
				return nullptr;
			}
			if (bNot)
			{
				D->NMSetInversed(true);
			}
			D->NodeName = D->AutoTitle();
			return D;
		}

		void Steps(UBTCompositeNode* C, const TArray<TSharedPtr<FJsonValue>>& Steps)
		{
			for (const TSharedPtr<FJsonValue>& SV : Steps)
			{
				const TSharedPtr<FJsonObject> S = SV->AsObject();
				FBTCompositeChild& Ch = C->Children.AddDefaulted_GetRef();
				for (const TSharedPtr<FJsonValue>& CV : Arr(S, TEXT("conds")))
				{
					if (UBTDecorator* D = Decorator(CV->AsObject()))
					{
						Ch.Decorators.Add(D);
					}
				}
				UBTNode* N = Node(Obj(S, TEXT("node")));
				const FString StepName = Str(S, TEXT("name"));
				if (N && !StepName.IsEmpty())
				{
					N->NodeName = StepName;
					if (UNMBTTask_Base* TB = Cast<UNMBTTask_Base>(N))
					{
						TB->bAutoTitle = false;
					}
					if (UNMBTTask_Call* TC = Cast<UNMBTTask_Call>(N))
					{
						TC->bAutoTitle = false;
					}
				}
				if (UBTCompositeNode* Comp = Cast<UBTCompositeNode>(N))
				{
					Ch.ChildComposite = Comp;
				}
				else
				{
					Ch.ChildTask = Cast<UBTTaskNode>(N);
				}
			}
		}

		UBTNode* Node(const TSharedPtr<FJsonObject>& O)
		{
			const FString K = Str(O, TEXT("k"));
			if (K == TEXT("steps"))
			{
				UNMBTComposite_Steps* C = NewObject<UNMBTComposite_Steps>(BT);
				C->NodeName = Str(O, TEXT("name")).IsEmpty() ? FString(TEXT("Steps")) : Str(O, TEXT("name"));
				Steps(C, Arr(O, TEXT("steps")));
				return C;
			}
			if (K == TEXT("each"))
			{
				UNMBTComposite_EachBody* C = NewObject<UNMBTComposite_EachBody>(BT);
				C->NodeName = Str(O, TEXT("name")).IsEmpty() ? FString(TEXT("Each Body")) : Str(O, TEXT("name"));
				C->Count = int32(Num(O, TEXT("count")));
				Steps(C, Arr(O, TEXT("steps")));
				return C;
			}
			if (K == TEXT("with"))
			{
				UNMBTComposite_WithBody* C = NewObject<UNMBTComposite_WithBody>(BT);
				C->NodeName = Str(O, TEXT("name")).IsEmpty() ? FString(TEXT("With Body")) : Str(O, TEXT("name"));
				C->Body = Number(Obj(O, TEXT("body")));
				Steps(C, Arr(O, TEXT("steps")));
				return C;
			}
			if (K == TEXT("call"))
			{
				UNMBTTask_Call* T = NewObject<UNMBTTask_Call>(BT);
				const FString Callee = Str(O, TEXT("tree"));
				T->SetTree(TreeRef(Callee));
				T->OnTrue = ThenOf(Str(O, TEXT("on_true")));
				T->OnFalse = ThenOf(Str(O, TEXT("on_false")));
				TArray<FString> P;
				for (const TSharedPtr<FJsonValue>& V : Arr(O, TEXT("args")))
				{
					T->Args.Add(Number(V->AsObject()));
					P.Add(NumberShort(T->Args.Last()));
				}
				T->NodeName = T->AutoTitle();
				return T;
			}
			if (K == TEXT("plan"))
			{
				UNMBTTask_SetPlan* T = NewObject<UNMBTTask_SetPlan>(BT);
				const TSharedPtr<FJsonObject> PO = Obj(O, TEXT("plan"));
				if (PO)
				{
					T->bPlanFromNumber = true;
					T->PlanFrom = Number(PO);
				}
				else
				{
					const int32 P = int32(Num(O, TEXT("plan")));
					T->Plan = ENMAIPlan(uint8(P));
					if (!StaticEnum<ENMAIPlan>()->IsValidEnumValue(P))
					{
						Rep.Bad(FString::Printf(TEXT("%s: plan 0x%X is not in ENMAIPlan"), *TreeName, P));
					}
				}
				const FString M = Str(O, TEXT("mode"));
				T->Mode = M == TEXT("keep") ? ENMAIPlanMode::Keep : (M == TEXT("mark") ? ENMAIPlanMode::Mark : (M == TEXT("arg") ? ENMAIPlanMode::WithArg : ENMAIPlanMode::Set));
				if (const TSharedPtr<FJsonObject> A = Obj(O, TEXT("arg")))
				{
					T->Arg = Number(A);
				}
				T->After = ThenOf(Str(O, TEXT("then")));
				T->NodeName = T->AutoTitle();
				return T;
			}
			if (K == TEXT("pick"))
			{
				UNMBTTask_PickPlan* T = NewObject<UNMBTTask_PickPlan>(BT);
				for (const TSharedPtr<FJsonValue>& V : Arr(O, TEXT("rows")))
				{
					const TArray<TSharedPtr<FJsonValue>>& R = V->AsArray();
					FNMAIPlanRow Row;
					Row.PerMille = int32(R[0]->AsNumber());
					Row.Plan = ENMAIPlan(uint8(int32(R[1]->AsNumber())));
					T->Rows.Add(Row);
				}
				T->TableName = Str(O, TEXT("name"));
				T->Label = Str(O, TEXT("label"));
				T->After = ThenOf(Str(O, TEXT("then")));
				T->NodeName = T->AutoTitle();
				return T;
			}
			if (K == TEXT("compute"))
			{
				UNMBTTask_Compute* T = NewObject<UNMBTTask_Compute>(BT);
				T->Register = FName(*Str(O, TEXT("reg")));
				for (const TSharedPtr<FJsonValue>& V : Arr(O, TEXT("steps")))
				{
					const TSharedPtr<FJsonObject> SO = V->AsObject();
					FNMAIComputeStep St;
					St.Op = Str(SO, TEXT("op"));
					St.Operand = Number(Obj(SO, TEXT("operand")));
					St.Precision = PrecOf(Str(SO, TEXT("prec")));
					St.Trunc = TruncOf(Str(SO, TEXT("trunc")));
					if (const TSharedPtr<FJsonObject> CO = Obj(SO, TEXT("cond")))
					{
						St.Only.bUsed = true;
						St.Only.bNot = Bool(CO, TEXT("not"));
						if (Str(CO, TEXT("k")) == TEXT("fact"))
						{
							St.Only.Fact = FName(*Str(CO, TEXT("fact")));
							for (const TSharedPtr<FJsonValue>& A : Arr(CO, TEXT("args")))
							{
								St.Only.Args.Add(int32(int64(A->AsNumber())));
							}
						}
						else
						{
							St.Only.Left = Number(Obj(CO, TEXT("left")));
							St.Only.Op = Str(CO, TEXT("op"));
							if (St.Only.Op == TEXT("in"))
							{
								for (const TSharedPtr<FJsonValue>& A : Arr(CO, TEXT("right")))
								{
									St.Only.List.Add(int32(int64(A->AsNumber())));
								}
							}
							else
							{
								St.Only.Right = Number(Obj(CO, TEXT("right")));
							}
						}
					}
					T->Steps.Add(St);
				}
				T->NodeName = T->AutoTitle();
				return T;
			}
			if (K == TEXT("act"))
			{
				UNMBTTask_Act* T = NewObject<UNMBTTask_Act>(BT);
				T->Act = FName(*Str(O, TEXT("act")));
				TArray<FString> P;
				for (const TSharedPtr<FJsonValue>& V : Arr(O, TEXT("args")))
				{
					T->Args.Add(Number(V->AsObject()));
					P.Add(NumberShort(T->Args.Last()));
				}
				T->After = ThenOf(Str(O, TEXT("then")));
				if (NMAIVocab::ActId(T->Act) < 0)
				{
					Rep.Bad(FString::Printf(TEXT("%s: the game has no action %s (rebuild the editor)"), *TreeName, *T->Act.ToString()));
				}
				T->NodeName = T->AutoTitle();
				return T;
			}
			if (K == TEXT("return"))
			{
				UNMBTTask_Return* T = NewObject<UNMBTTask_Return>(BT);
				T->bValue = Bool(O, TEXT("value"));
				T->NodeName = T->AutoTitle();
				return T;
			}
			if (K == TEXT("continue"))
			{
				UNMBTTask_Continue* T = NewObject<UNMBTTask_Continue>(BT);
				T->NodeName = T->AutoTitle();
				return T;
			}
			if (K == TEXT("break"))
			{
				UNMBTTask_Break* T = NewObject<UNMBTTask_Break>(BT);
				T->NodeName = T->AutoTitle();
				return T;
			}
			if (K == TEXT("runplan"))
			{
				UNMBTTask_RunPlan* T = NewObject<UNMBTTask_RunPlan>(BT);
				T->NodeName = T->AutoTitle();
				return T;
			}
			if (K == TEXT("perceive"))
			{
				UNMBTTask_Perceive* T = NewObject<UNMBTTask_Perceive>(BT);
				T->NodeName = T->AutoTitle();
				return T;
			}
			Rep.Bad(FString::Printf(TEXT("%s: unknown node %s"), *TreeName, *K));
			return nullptr;
		}
	};

	void Signature(const UBTCompositeNode* C, int32 Depth, TArray<FString>& Out)
	{
		Out.Add(FString::Printf(TEXT("%d %s %s"), Depth, *C->GetClass()->GetName(), *C->GetNodeName()));
		for (const FBTCompositeChild& Ch : C->Children)
		{
			for (const UBTDecorator* D : Ch.Decorators)
			{
				Out.Add(FString::Printf(TEXT("%d  ? %s %s %d"), Depth + 1, *GetNameSafe(D ? D->GetClass() : nullptr), D ? *D->GetNodeName() : TEXT("-"), D && D->IsInversed() ? 1 : 0));
			}
			if (Ch.ChildComposite)
			{
				Signature(Ch.ChildComposite, Depth + 1, Out);
			}
			else
			{
				Out.Add(FString::Printf(TEXT("%d %s %s"), Depth + 1, *GetNameSafe(Ch.ChildTask ? Ch.ChildTask->GetClass() : nullptr), Ch.ChildTask ? *Ch.ChildTask->GetNodeName() : TEXT("-")));
			}
		}
	}

	FString Props(const UObject* O)
	{
		if (!O)
		{
			return TEXT("null");
		}
		FString Out = O->GetClass()->GetName();
		for (TFieldIterator<FProperty> It(O->GetClass()); It; ++It)
		{
			if (It->HasAnyPropertyFlags(CPF_Edit))
			{
				FString V;
				It->ExportTextItem_InContainer(V, O, nullptr, nullptr, PPF_None);
				Out += TEXT(" ") + It->GetName() + TEXT("=") + V;
			}
		}
		return Out;
	}

	/** Every node's and condition's editable values in order. A tree whose stamp is not the one its build saved was edited. */
	FString Stamp(const UBTCompositeNode* Root)
	{
		TArray<FString> Lines;
		TFunction<void(const UBTCompositeNode*, int32)> Walk = [&](const UBTCompositeNode* C, int32 Depth)
		{
			Lines.Add(FString::Printf(TEXT("%d %s"), Depth, *Props(C)));
			for (const FBTCompositeChild& Ch : C->Children)
			{
				for (const UBTDecorator* D : Ch.Decorators)
				{
					Lines.Add(TEXT("? ") + Props(D));
				}
				if (Ch.ChildComposite)
				{
					Walk(Ch.ChildComposite, Depth + 1);
				}
				else
				{
					Lines.Add(FString::Printf(TEXT("%d %s"), Depth + 1, *Props(Ch.ChildTask)));
				}
			}
		};
		if (Root)
		{
			Walk(Root, 0);
		}
		return FMD5::HashAnsiString(*FString::Join(Lines, TEXT("|")));
	}

	int32 Lines(const FString& S) { int32 N = 1; for (const TCHAR C : S) { N += C == TEXT('\n') ? 1 : 0; } return N; }
	int32 Longest(const FString& S)
	{
		int32 Best = 0, Cur = 0;
		for (const TCHAR C : S) { if (C == TEXT('\n')) { Best = FMath::Max(Best, Cur); Cur = 0; } else { ++Cur; } }
		return FMath::Max(Best, Cur);
	}

	FVector2D NodeSize(const UBehaviorTreeGraphNode* N)
	{
		const UBTNode* I = Cast<UBTNode>(N->NodeInstance);
		const FString Desc = I ? I->GetStaticDescription() : FString();
		const FString Title = I ? I->GetNodeName() : FString();
		int32 Chars = FMath::Max(Longest(Desc), Longest(Title) + 6);
		float H = 64.f + 15.f * Lines(Desc);
		for (const UBehaviorTreeGraphNode* D : N->Decorators)
		{
			const UBTNode* DI = D ? Cast<UBTNode>(D->NodeInstance) : nullptr;
			if (DI)
			{
				const FString DD = DI->GetStaticDescription();
				Chars = FMath::Max(Chars, FMath::Max(Longest(DD), Longest(DI->GetNodeName()) + 6));
				H += 40.f + 14.f * Lines(DD);
			}
		}
		return FVector2D(FMath::Clamp(48.f + 7.4f * Chars, 220.f, 1600.f), H);
	}

	TArray<UBehaviorTreeGraphNode*> ChildrenOf(const UBehaviorTreeGraphNode* N)
	{
		TArray<UBehaviorTreeGraphNode*> Out;
		for (const UEdGraphPin* P : N->Pins)
		{
			if (P && P->Direction == EGPD_Output)
			{
				for (const UEdGraphPin* L : P->LinkedTo)
				{
					if (UBehaviorTreeGraphNode* C = L ? Cast<UBehaviorTreeGraphNode>(L->GetOwningNode()) : nullptr)
					{
						Out.Add(C);
					}
				}
			}
		}
		return Out;
	}

	constexpr float HGap = 70.f, VGap = 100.f;

	float Measure(UBehaviorTreeGraphNode* N, TMap<UBehaviorTreeGraphNode*, float>& Width)
	{
		const float Own = NodeSize(N).X;
		float Sum = 0.f;
		const TArray<UBehaviorTreeGraphNode*> Kids = ChildrenOf(N);
		for (int32 i = 0; i < Kids.Num(); ++i)
		{
			Sum += Measure(Kids[i], Width) + (i ? HGap : 0.f);
		}
		const float W = FMath::Max(Own, Sum);
		Width.Add(N, W);
		return W;
	}

	void Place(UBehaviorTreeGraphNode* N, float X, float Y, const TMap<UBehaviorTreeGraphNode*, float>& Width)
	{
		const FVector2D Size = NodeSize(N);
		const float W = Width.FindRef(N);
		N->NodePosX = int32(X + (W - Size.X) * 0.5f);
		N->NodePosY = int32(Y);
		const TArray<UBehaviorTreeGraphNode*> Kids = ChildrenOf(N);
		float Span = 0.f;
		for (int32 i = 0; i < Kids.Num(); ++i)
		{
			Span += Width.FindRef(Kids[i]) + (i ? HGap : 0.f);
		}
		float CX = X + (W - Span) * 0.5f;
		for (UBehaviorTreeGraphNode* K : Kids)
		{
			Place(K, CX, Y + Size.Y + VGap, Width);
			CX += Width.FindRef(K) + HGap;
		}
	}

	void LayOut(UEdGraph* G)
	{
		for (UEdGraphNode* N : G->Nodes)
		{
			if (UBehaviorTreeGraphNode_Root* Root = Cast<UBehaviorTreeGraphNode_Root>(N))
			{
				TMap<UBehaviorTreeGraphNode*, float> Width;
				Measure(Root, Width);
				Place(Root, 0.f, 0.f, Width);
				return;
			}
		}
	}

	void MakeGraph(UBehaviorTree* BT)
	{
		UBehaviorTreeGraph* G = CastChecked<UBehaviorTreeGraph>(FBlueprintEditorUtils::CreateNewGraph(BT, TEXT("Behavior Tree"), UBehaviorTreeGraph::StaticClass(),
			UEdGraphSchema_BehaviorTree::StaticClass()));
		BT->BTGraph = G;
		G->GetSchema()->CreateDefaultNodesForGraph(*G);
		G->OnCreated();
		G->Initialize();
		UBehaviorTreeGraphNode* Root = nullptr;
		for (UEdGraphNode* N : G->Nodes)
		{
			if (UBehaviorTreeGraphNode_Root* R = Cast<UBehaviorTreeGraphNode_Root>(N))
			{
				Root = R;
			}
		}
		LayOut(G);
		G->UpdateAsset(UBehaviorTreeGraph::ClearDebuggerFlags | UBehaviorTreeGraph::KeepRebuildCounter);
		// The engine's orphan sweep flags sub-node objects transient while the graph is built; put them back in the asset, as a paste does.
		for (UEdGraphNode* N : G->Nodes)
		{
			if (UAIGraphNode* AN = Cast<UAIGraphNode>(N))
			{
				TArray<UAIGraphNode*> All = { AN };
				All.Append(AN->SubNodes);
				for (UAIGraphNode* X : All)
				{
					if (X && X->NodeInstance)
					{
						if (X->NodeInstance->GetOuter() != BT)
						{
							X->NodeInstance->Rename(nullptr, BT, REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
						}
						X->NodeInstance->ClearFlags(RF_Transient);
					}
				}
			}
		}
	}

	void ClearTree(UBehaviorTree* BT)
	{
		TArray<UObject*> Inner;
		GetObjectsWithOuter(BT, Inner, EGetObjectsFlags::None);
		for (UObject* O : Inner)
		{
			O->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			O->MarkAsGarbage();
		}
		BT->RootNode = nullptr;
		BT->RootDecorators.Empty();
		BT->RootDecoratorOps.Empty();
		BT->BTGraph = nullptr;
	}
}

FString UNMAITreeBuildLibrary::BuildTrees(const FString& JsonPath, bool bForce)
{
	FReport Rep;
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *JsonPath) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		Rep.Bad(TEXT("cannot read ") + JsonPath);
		return Rep.Text();
	}
	const TArray<TSharedPtr<FJsonValue>> TreeList = Arr(Root, TEXT("trees"));
	FBuilder B(Rep);
	TSet<FString> Names;
	TSet<FString> Kept;
	for (const TSharedPtr<FJsonValue>& V : TreeList)
	{
		const FString Name = Str(V->AsObject(), TEXT("name"));
		bool bNew = false;
		UBehaviorTree* BT = MakeAsset<UBehaviorTree>(TEXT("BT_NM_") + Name, bNew);
		const UNMBTComposite_Steps* Old = Cast<UNMBTComposite_Steps>(BT->RootNode);
		if (!bNew && !bForce && Old && !Old->BuildStamp.IsEmpty() && Stamp(Old) != Old->BuildStamp)
		{
			Kept.Add(Name);
			Rep.Say(TEXT("kept BT_NM_") + Name + TEXT(": edited in the Behavior Tree editor since its build (PRJAKI_AI_FORCE=1 rebuilds it from the spec)"));
		}
		else
		{
			ClearTree(BT);
		}
		B.Trees.Add(Name, BT);
		Names.Add(TEXT("BT_NM_") + Name);
	}
	int32 Nodes = 0;
	TArray<UBehaviorTree*> Built;
	for (const TSharedPtr<FJsonValue>& V : TreeList)
	{
		const TSharedPtr<FJsonObject> T = V->AsObject();
		B.TreeName = Str(T, TEXT("name"));
		B.BT = B.Trees[B.TreeName];
		if (Kept.Contains(B.TreeName))
		{
			continue;
		}
		UNMBTComposite_Steps* R = Cast<UNMBTComposite_Steps>(B.Node(Obj(T, TEXT("root"))));
		if (!R)
		{
			Rep.Bad(B.TreeName + TEXT(": no root"));
			continue;
		}
		R->bEndValue = Bool(T, TEXT("end"));
		R->Title = Str(T, TEXT("title"));
		for (const TSharedPtr<FJsonValue>& PV : Arr(T, TEXT("params")))
		{
			R->Params.Add(FName(*PV->AsString()));
		}
		R->Doc = Str(T, TEXT("doc"));
		R->NodeName = R->Title;
		B.BT->RootNode = R;
		TArray<FString> Before, After;
		Signature(R, 0, Before);
		MakeGraph(B.BT);
		if (!B.BT->RootNode)
		{
			Rep.Bad(B.TreeName + TEXT(": the editor's pass lost the root"));
			continue;
		}
		Signature(B.BT->RootNode, 0, After);
		{
			TMap<FString, int32> Empty;
			for (const UEdGraphNode* N : B.BT->BTGraph->Nodes)
			{
				const UAIGraphNode* AN = Cast<UAIGraphNode>(N);
				if (!AN)
				{
					continue;
				}
				if (!AN->NodeInstance && AN->HasErrors())
				{
					Empty.FindOrAdd(AN->GetClass()->GetName())++;
				}
				for (const UAIGraphNode* Sub : AN->SubNodes)
				{
					if (Sub && !Sub->NodeInstance)
					{
						Empty.FindOrAdd(TEXT("sub ") + Sub->GetClass()->GetName())++;
					}
				}
			}
			for (const TPair<FString, int32>& E : Empty)
			{
				Rep.Bad(FString::Printf(TEXT("%s: %d graph nodes %s without a runtime node"), *B.TreeName, E.Value, *E.Key));
			}
		}
		if (Before != After)
		{
			int32 At = 0;
			while (At < Before.Num() && At < After.Num() && Before[At] == After[At]) { ++At; }
			Rep.Bad(FString::Printf(TEXT("%s: the Behavior Tree editor's pass changed the tree at line %d: %s / %s"), *B.TreeName, At,
				Before.IsValidIndex(At) ? *Before[At] : TEXT("-"), After.IsValidIndex(At) ? *After[At] : TEXT("-")));
		}
		Nodes += Before.Num();
		{
			int32 Lost = 0;
			FString First;
			TFunction<void(const UBTCompositeNode*)> Check = [&](const UBTCompositeNode* C)
			{
				auto Test = [&](const UObject* O)
				{
					if (!O || O->GetOuter() != B.BT || O->HasAnyFlags(RF_Transient) || !IsValid(O))
					{
						if (Lost++ == 0)
						{
							First = O ? FString::Printf(TEXT("%s outer %s%s"), *O->GetName(), *GetNameSafe(O->GetOuter()), O->HasAnyFlags(RF_Transient) ? TEXT(" transient") : TEXT(""))
								: FString(TEXT("null"));
						}
					}
				};
				Test(C);
				for (const FBTCompositeChild& Ch : C->Children)
				{
					for (const UBTDecorator* D : Ch.Decorators)
					{
						Test(D);
					}
					if (Ch.ChildComposite)
					{
						Check(Ch.ChildComposite);
					}
					else
					{
						Test(Ch.ChildTask);
					}
				}
			};
			Check(B.BT->RootNode);
			if (Lost)
			{
				Rep.Bad(FString::Printf(TEXT("%s: %d nodes outside the asset (first: %s)"), *B.TreeName, Lost, *First));
			}
		}
		Built.Add(B.BT);
	}
	{
		TFunction<void(UBTCompositeNode*)> Retitle = [&Retitle](UBTCompositeNode* C)
		{
			for (FBTCompositeChild& Ch : C->Children)
			{
				for (UBTDecorator* D : Ch.Decorators)
				{
					if (UNMBTDecorator_Ask* A = Cast<UNMBTDecorator_Ask>(D); A && A->bAutoTitle)
					{
						A->NodeName = A->AutoTitle();
					}
				}
				if (Ch.ChildComposite)
				{
					Retitle(Ch.ChildComposite);
				}
				else if (UNMBTTask_Call* Call = Cast<UNMBTTask_Call>(Ch.ChildTask); Call && Call->bAutoTitle)
				{
					Call->NodeName = Call->AutoTitle();
				}
			}
		};
		for (UBehaviorTree* BT : Built)
		{
			Retitle(BT->RootNode);
		}
		for (UBehaviorTree* BT : Built)
		{
			LayOut(BT->BTGraph);
		}
		for (UBehaviorTree* BT : Built)
		{
			Cast<UNMBTComposite_Steps>(BT->RootNode)->BuildStamp = Stamp(BT->RootNode);
			if (!SaveAsset(BT))
			{
				Rep.Bad(BT->GetName() + TEXT(": not saved"));
			}
		}
	}
	{
		bool bNew = false;
		UNMAITreeSet* Set = MakeAsset<UNMAITreeSet>(TEXT("DA_AI_Trees"), bNew);
		Set->Trees.Reset();
		for (const TPair<FString, UBehaviorTree*>& P : B.Trees)
		{
			Set->Trees.Add(FName(*P.Key), P.Value);
		}
		Set->Update = B.Trees.FindRef(TEXT("CPU"));
		if (!Set->Update)
		{
			Rep.Bad(TEXT("no tree CPU (the update)"));
		}
		SaveAsset(Set);
	}
	{
		const IAssetRegistry& AR = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		TArray<FAssetData> Found;
		AR.GetAssetsByPath(FName(TreeDir), Found, false);
		TArray<UObject*> Stale;
		for (const FAssetData& A : Found)
		{
			const FString N = A.AssetName.ToString();
			if (N.StartsWith(TEXT("BT_NM_")) && !Names.Contains(N))
			{
				if (UObject* O = A.GetAsset())
				{
					Stale.Add(O);
					Rep.Say(TEXT("deleted ") + N);
				}
			}
		}
		if (Stale.Num())
		{
			TArray<FString> Files;
			for (const UObject* O : Stale)
			{
				Files.Add(FPackageName::LongPackageNameToFilename(O->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension()));
			}
			ObjectTools::ForceDeleteObjects(Stale, false);
			// A tree another loaded tree still pointed at can survive the delete: its file goes too.
			for (const FString& F : Files)
			{
				if (IFileManager::Get().FileExists(*F) && !IFileManager::Get().Delete(*F, false, true))
				{
					Rep.Bad(TEXT("could not delete ") + F);
				}
			}
		}
	}
	Rep.Say(FString::Printf(TEXT("%d trees, %d nodes and conditions -> %s"), TreeList.Num(), Nodes, TreeDir));
	return Rep.Text();
}
