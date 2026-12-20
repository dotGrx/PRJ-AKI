
#include "AI/Tree/NMAITree.h"

#include "AI/NMAIBrain.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Misc/CoreDelegates.h"
#include "UObject/StrongObjectPtr.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMAITree, Log, All);

namespace
{
	int32 IdOf(FName Name, const TCHAR* const* Names, int32 Num, TMap<FName, int32>& Cache)
	{
		if (Cache.Num() == 0)
		{
			for (int32 i = 0; i < Num; ++i)
			{
				Cache.Add(FName(Names[i]), i);
			}
		}
		const int32* Id = Cache.Find(Name);
		return Id ? *Id : -1;
	}

	double Apply(const FString& Op, double Acc, double X, ENMAIPrecision Prec)
	{
		if (Prec == ENMAIPrecision::Int)
		{
			const int32 A = int32(Acc), B = int32(X);
			if (Op == TEXT("set")) { return double(B); }
			if (Op == TEXT("mul")) { return double(A * B); }
			if (Op == TEXT("add")) { return double(A + B); }
			if (Op == TEXT("sub")) { return double(A - B); }
			if (Op == TEXT("div")) { return B != 0 ? double(A / B) : 0.0; }
			if (Op == TEXT("mod")) { return B != 0 ? double(A % B) : 0.0; }
			if (Op == TEXT("and")) { return double(A & B); }
			if (Op == TEXT("min")) { return double(FMath::Min(A, B)); }
			if (Op == TEXT("max")) { return double(FMath::Max(A, B)); }
		}
		else if (Prec == ENMAIPrecision::F32)
		{
			const float A = float(Acc), B = float(X);
			if (Op == TEXT("set")) { return double(B); }
			if (Op == TEXT("mul")) { return double(A * B); }
			if (Op == TEXT("add")) { return double(A + B); }
			if (Op == TEXT("sub")) { return double(A - B); }
			if (Op == TEXT("div")) { return double(A / B); }
			if (Op == TEXT("min")) { return double(FMath::Min(A, B)); }
			if (Op == TEXT("max")) { return double(FMath::Max(A, B)); }
			if (Op == TEXT("mod")) { return double(FMath::Fmod(A, B)); }
			if (Op == TEXT("and")) { return double(int32(A) & int32(B)); }
		}
		else
		{
			if (Op == TEXT("set")) { return X; }
			if (Op == TEXT("mul")) { return Acc * X; }
			if (Op == TEXT("add")) { return Acc + X; }
			if (Op == TEXT("sub")) { return Acc - X; }
			if (Op == TEXT("div")) { return Acc / X; }
			if (Op == TEXT("min")) { return FMath::Min(Acc, X); }
			if (Op == TEXT("max")) { return FMath::Max(Acc, X); }
			if (Op == TEXT("mod")) { return FMath::Fmod(Acc, X); }
			if (Op == TEXT("and")) { return double(int64(Acc) & int64(X)); }
		}
		UE_LOG(LogNMAITree, Error, TEXT("NM Compute: no operation %s"), *Op);
		return Acc;
	}

	double Truncate(double V, ENMAITrunc T)
	{
		switch (T)
		{
		case ENMAITrunc::I32: return double(int32(V));
		case ENMAITrunc::I16: return double(int16(int32(V)));
		default: return V;
		}
	}

	const TCHAR* PrecText(ENMAIPrecision P) { return P == ENMAIPrecision::F32 ? TEXT(" (float)") : (P == ENMAIPrecision::Int ? TEXT(" (integer)") : TEXT("")); }
	const TCHAR* TruncText(ENMAITrunc T) { return T == ENMAITrunc::I16 ? TEXT(" as int16") : TEXT(""); }
}

namespace
{
	FString Num(double V)
	{
		const int64 I = int64(V);
		return double(I) == V ? FString::Printf(TEXT("%lld"), I) : FString::SanitizeFloat(V);
	}

	FString PersonalityName(ENMAIPersonality P)
	{
		return StaticEnum<ENMAIPersonality>()->GetDisplayNameTextByValue(int64(P)).ToString();
	}

	FString PlanName(int32 P)
	{
		const FString T = NMAIVocab::PlanText(P);
		return T.IsEmpty() ? FString::Printf(TEXT("Plan %d"), P) : T;
	}

	FString TreeTitle(const UBehaviorTree* T)
	{
		const UNMBTComposite_Steps* R = T ? Cast<UNMBTComposite_Steps>(T->RootNode) : nullptr;
		return R && !R->Title.IsEmpty() ? R->Title : (T ? NMAIVocab::Words(FNMAITreeRunner::NameOf(T).ToString()) : FString(TEXT("(no tree)")));
	}

	FString TreeDoc(const UBehaviorTree* T)
	{
		const UNMBTComposite_Steps* R = T ? Cast<UNMBTComposite_Steps>(T->RootNode) : nullptr;
		return R ? R->Doc : FString();
	}

	FString Percent(int32 P)
	{
		return P <= 0 ? FString(TEXT("0%")) : Num(FMath::Min(P + 1, 1000) / 10.0) + TEXT("%");
	}

	FString ArgText(int32 Set, const FNMAINumber& N)
	{
		return N.Kind == ENMAINumber::Constant && Set >= 0 ? NMAIVocab::CodeName(Set, int64(N.Constant)) : N.Describe();
	}

	FString Fill(const FString& Label, const TArray<FString>& Args)
	{
		FString S = Label;
		for (int32 i = 0; i < Args.Num(); ++i)
		{
			S.ReplaceInline(*FString::Printf(TEXT("{%d}"), i), *Args[i]);
		}
		return S;
	}

	FString ThenWords(ENMAIThen T)
	{
		switch (T)
		{
		case ENMAIThen::Return: case ENMAIThen::ReturnTrue: return TEXT("then this tree answers yes");
		case ENMAIThen::ReturnFalse: return TEXT("then this tree answers no");
		default: return TEXT("then the next step");
		}
	}

	FString CallWords(ENMAIThen T, bool bYes)
	{
		switch (T)
		{
		case ENMAIThen::Return: return bYes ? TEXT("this tree answers yes") : TEXT("this tree answers no");
		case ENMAIThen::ReturnTrue: return TEXT("this tree answers yes");
		case ENMAIThen::ReturnFalse: return TEXT("this tree answers no");
		default: return TEXT("the next step");
		}
	}

	FString TableRows(const FNMAINumber& N)
	{
		static const int32 PersonalityId = NMAIVocab::ValueId(TEXT("Personality"));
		const int32 Set = PersonalityId >= 0 ? NMAIVocab::ValueSet(PersonalityId, int32(N.Param), false) : -1;
		TArray<FString> R;
		for (int32 i = 0; i < N.Rows.Num(); ++i)
		{
			const double V = N.bFloatRows ? double(float(N.Rows[i])) : N.Rows[i];
			R.Add((Set >= 0 ? NMAIVocab::CodeName(Set, i) : Num(i)) + TEXT(" ") + Num(V));
		}
		return PersonalityName(N.Param) + TEXT(": ") + FString::Join(R, TEXT(", "));
	}
}

FString NMAIVocab::Words(const FString& Ident)
{
	FString Out;
	for (int32 i = 0; i < Ident.Len(); ++i)
	{
		const TCHAR C = Ident[i];
		if (i > 0 && FChar::IsUpper(C) && (FChar::IsLower(Ident[i - 1]) || FChar::IsDigit(Ident[i - 1])
			|| (i + 1 < Ident.Len() && FChar::IsUpper(Ident[i - 1]) && FChar::IsLower(Ident[i + 1]))))
		{
			Out.AppendChar(TEXT(' '));
		}
		else if (i > 0 && FChar::IsDigit(C) && FChar::IsAlpha(Ident[i - 1]))
		{
			Out.AppendChar(TEXT(' '));
		}
		Out.AppendChar(C);
	}
	return Out;
}

int32 NMAIVocab::SetId(const TCHAR* Name)
{
	for (int32 i = 0; i < NumCodeSets; ++i)
	{
		if (FCString::Strcmp(CodeSetNames[i], Name) == 0)
		{
			return i;
		}
	}
	return -1;
}

FString NMAIVocab::CodeName(int32 Set, int64 Code)
{
	if (Set < 0 || Set >= NumCodeSets)
	{
		return Num(double(Code));
	}
	for (int32 i = 0; i < NumCodeNames; ++i)
	{
		if (CodeNames[i].Set == Set && CodeNames[i].Code == Code)
		{
			return CodeNames[i].Name;
		}
	}
	if (CodeSetBits[Set] && Code > 0)
	{
		TArray<FString> Parts;
		for (int64 Bit = 1; Bit <= Code && Bit > 0; Bit <<= 1)
		{
			if (Code & Bit)
			{
				Parts.Add(CodeName(Set, Bit));
			}
		}
		return FString::Join(Parts, TEXT(" Or "));
	}
	return Num(double(Code));
}

int32 NMAIVocab::ValueSet(int32 ValueId, int32 Arg, bool bBits)
{
	if (ValueId < 0 || ValueId >= NumValues)
	{
		return -1;
	}
	for (int32 i = 0; i < NumValueSetsByArg; ++i)
	{
		if (ValueSetsByArg[i].Value == ValueId && ValueSetsByArg[i].Arg == Arg && (ValueSetsByArg[i].bBits != 0) == bBits)
		{
			return ValueSetsByArg[i].Set;
		}
	}
	return bBits ? ValueBitSet[ValueId] : ValueCodeSet[ValueId];
}

FString NMAIVocab::Format(const TCHAR* Label, const int8* Sets, const int64* Args, int32 NumArgs)
{
	TArray<FString> A;
	for (int32 i = 0; i < NumArgs; ++i)
	{
		A.Add(Sets && Sets[i] >= 0 ? CodeName(Sets[i], Args[i]) : Num(double(Args[i])));
	}
	return Fill(Label, A);
}


int32 NMAIVocab::FactId(FName Name) { static TMap<FName, int32> C; return IdOf(Name, FactNames, NumFacts, C); }
int32 NMAIVocab::ValueId(FName Name) { static TMap<FName, int32> C; return IdOf(Name, ValueNames, NumValues, C); }
int32 NMAIVocab::ActId(FName Name) { static TMap<FName, int32> C; return IdOf(Name, ActNames, NumActs, C); }
FString NMAIVocab::FactText(FName Name) { const int32 I = FactId(Name); return I >= 0 ? FactTexts[I] : FString(TEXT("(no such fact)")); }
FString NMAIVocab::ValueText(FName Name) { const int32 I = ValueId(Name); return I >= 0 ? ValueTexts[I] : FString(TEXT("(no such value)")); }
FString NMAIVocab::ActText(FName Name) { const int32 I = ActId(Name); return I >= 0 ? ActTexts[I] : FString(TEXT("(no such action)")); }

TArray<FString> UNMAITreeLibrary::GetFactNames() { TArray<FString> R; for (int32 i = 0; i < NMAIVocab::NumFacts; ++i) { R.Add(NMAIVocab::FactNames[i]); } return R; }
TArray<FString> UNMAITreeLibrary::GetValueNames() { TArray<FString> R; for (int32 i = 0; i < NMAIVocab::NumValues; ++i) { R.Add(NMAIVocab::ValueNames[i]); } return R; }
TArray<FString> UNMAITreeLibrary::GetActNames() { TArray<FString> R; for (int32 i = 0; i < NMAIVocab::NumActs; ++i) { R.Add(NMAIVocab::ActNames[i]); } return R; }

FString FNMAINumber::Describe(int32 Set) const
{
	switch (Kind)
	{
	case ENMAINumber::Constant: return Set >= 0 ? NMAIVocab::CodeName(Set, int64(Constant)) : Num(Constant);
	case ENMAINumber::Value:
	{
		const int32 Id = NMAIVocab::ValueId(Value);
		if (Id < 0)
		{
			return NMAIVocab::Words(Value.ToString());
		}
		const int64 A[3] = { Arg, Arg2, 0 };
		return NMAIVocab::Format(NMAIVocab::ValueLabels[Id], NMAIVocab::ValueArgSets[Id], A, 2);
	}
	case ENMAINumber::Register: return NMAIVocab::Words(Register.ToString());
	case ENMAINumber::Table: return Label.IsEmpty() ? TEXT("By ") + PersonalityName(Param) : Label;
	}
	return FString();
}

FString FNMAICondition::Describe() const
{
	if (!bUsed)
	{
		return FString();
	}
	FString S;
	if (!Fact.IsNone())
	{
		const int32 Id = NMAIVocab::FactId(Fact);
		TArray<FString> A;
		for (int32 i = 0; i < Args.Num(); ++i)
		{
			A.Add(Id >= 0 && NMAIVocab::FactArgSets[Id][FMath::Min(i, 2)] >= 0 ? NMAIVocab::CodeName(NMAIVocab::FactArgSets[Id][FMath::Min(i, 2)], Args[i]) : Num(Args[i]));
		}
		S = Fill(Id >= 0 ? NMAIVocab::FactLabels[Id] : NMAIVocab::Words(Fact.ToString()), A);
	}
	else
	{
		const int32 V = Left.Kind == ENMAINumber::Value ? NMAIVocab::ValueId(Left.Value) : -1;
		const int32 Codes = NMAIVocab::ValueSet(V, Left.Arg, false), Bits = NMAIVocab::ValueSet(V, Left.Arg, true);
		S = Left.Describe() + TEXT(" ") + Op + TEXT(" ") + Right.Describe(Op == TEXT("any") || Op == TEXT("none") ? Bits : Codes);
	}
	return bNot ? TEXT("not ") + S : S;
}

double FNMAITreeContext::Number(const FNMAINumber& N)
{
	switch (N.Kind)
	{
	case ENMAINumber::Constant: return N.Constant;
	case ENMAINumber::Value:
	{
		const int32 Id = NMAIVocab::ValueId(N.Value);
		if (Id < 0)
		{
			UE_LOG(LogNMAITree, Error, TEXT("NM tree: no value %s"), *N.Value.ToString());
			return 0.0;
		}
		return Brain.TreeValue(Id, Brain.TreeBody(Body), Body, N.Arg, N.Arg2);
	}
	case ENMAINumber::Register:
	{
		const double* V = Frames.Num() ? Frames.Last().Find(N.Register) : nullptr;
		return V ? *V : 0.0;
	}
	case ENMAINumber::Table:
	{
		const uint8 P = uint8(Brain.TreeParam(int32(N.Param)));
		int32 I = P;
		switch (N.Index)
		{
		case ENMAITableIndex::Level5: I = FMath::Clamp<int32>(int8(P), 0, 4); break;
		case ENMAITableIndex::And3: I = P & 3; break;
		case ENMAITableIndex::Div3: I = P / 3; break;
		case ENMAITableIndex::Cap: I = FMath::Min<int32>(P, N.Cap); break;
		default: break;
		}
		if (!N.Rows.IsValidIndex(I))
		{
			UE_LOG(LogNMAITree, Error, TEXT("NM tree: table %s has no row %d"), *N.TableName, I);
			return 0.0;
		}
		return N.bFloatRows ? double(float(N.Rows[I])) : N.Rows[I];
	}
	}
	return 0.0;
}

bool FNMAITreeContext::Test(const FNMAINumber& L, const FString& Op, const FNMAINumber& R, const TArray<int32>& List)
{
	const double A = Number(L);
	if (Op == TEXT("in"))
	{
		for (const int32 X : List)
		{
			if (A == double(X))
			{
				return true;
			}
		}
		return false;
	}
	const double B = Number(R);
	if (Op == TEXT("<")) { return A < B; }
	if (Op == TEXT("<=")) { return A <= B; }
	if (Op == TEXT("==")) { return A == B; }
	if (Op == TEXT("!=")) { return A != B; }
	if (Op == TEXT(">=")) { return A >= B; }
	if (Op == TEXT(">")) { return A > B; }
	if (Op == TEXT("any")) { return (int64(A) & int64(B)) != 0; }
	if (Op == TEXT("none")) { return (int64(A) & int64(B)) == 0; }
	UE_LOG(LogNMAITree, Error, TEXT("NM Test: no operator %s"), *Op);
	return false;
}

UNMBTComposite_Steps::UNMBTComposite_Steps() { NodeName = TEXT("NM Steps"); }
UNMBTComposite_EachBody::UNMBTComposite_EachBody() { NodeName = TEXT("NM Each Body"); }
UNMBTComposite_WithBody::UNMBTComposite_WithBody() { NodeName = TEXT("NM With Body"); }

// FNMAITreeRunner runs these trees, not UE's search, but the editor's debugger and validation call the handlers.
int32 UNMBTComposite_Steps::GetNextChildHandler(FBehaviorTreeSearchData&, int32 PrevChild, EBTNodeResult::Type) const
{
	return PrevChild + 1 < GetChildrenNum() ? PrevChild + 1 : BTSpecialChild::ReturnToParent;
}
int32 UNMBTComposite_EachBody::GetNextChildHandler(FBehaviorTreeSearchData&, int32 PrevChild, EBTNodeResult::Type) const
{
	return PrevChild + 1 < GetChildrenNum() ? PrevChild + 1 : BTSpecialChild::ReturnToParent;
}
int32 UNMBTComposite_WithBody::GetNextChildHandler(FBehaviorTreeSearchData&, int32 PrevChild, EBTNodeResult::Type) const
{
	return PrevChild + 1 < GetChildrenNum() ? PrevChild + 1 : BTSpecialChild::ReturnToParent;
}

FString UNMBTComposite_Steps::GetStaticDescription() const
{
	if (Title.IsEmpty())
	{
		return TEXT("the steps in order; the first that answers ends them");
	}
	return FString::Printf(TEXT("%s%sIf the steps run out, it answers %s"), *Doc, Doc.IsEmpty() ? TEXT("") : TEXT("\n"), bEndValue ? TEXT("yes") : TEXT("no"));
}

FString UNMBTComposite_EachBody::GetStaticDescription() const
{
	return Count > 0 ? FString::Printf(TEXT("for each of the first %d wrestlers in slot order (the body)"), Count)
		: FString(TEXT("for every wrestler in the match, in slot order (the body)"));
}

FString UNMBTComposite_WithBody::GetStaticDescription() const { return TEXT("with the wrestler in this slot as the body: ") + Body.Describe(); }

UNMBTDecorator_Base::UNMBTDecorator_Base()
{
	bAllowAbortNone = true;
	bAllowAbortLowerPri = false;
	bAllowAbortChildNodes = false;
	FlowAbortMode = EBTFlowAbortMode::None;
}

bool UNMBTDecorator_Test::NMCheck(FNMAITreeContext& Ctx) const { return Ctx.Test(Left, Op, Right, List); }

FString UNMBTDecorator_Test::AutoTitle() const
{
	const int32 V = Left.Kind == ENMAINumber::Value ? NMAIVocab::ValueId(Left.Value) : -1;
	const int32 Codes = NMAIVocab::ValueSet(V, Left.Arg, false), Bits = NMAIVocab::ValueSet(V, Left.Arg, true);
	const int32 Named = Codes >= 0 ? Codes : Bits;
	const FString L = Left.Describe();
	FString T;
	if (Op == TEXT("in"))
	{
		TArray<FString> N;
		for (const int32 X : List)
		{
			N.Add(Named >= 0 ? NMAIVocab::CodeName(Named, X) : Num(X));
		}
		T = L + TEXT(": ") + FString::Join(N, TEXT(" Or "));
	}
	else if (Op == TEXT("any"))
	{
		T = L + TEXT(": ") + Right.Describe(Bits);
	}
	else if (Op == TEXT("none"))
	{
		T = L + TEXT(": Not ") + Right.Describe(Bits);
	}
	else if ((Op == TEXT("==") || Op == TEXT("!=")) && Named >= 0 && Right.Kind == ENMAINumber::Constant)
	{
		T = L + (Op == TEXT("==") ? TEXT(": ") : TEXT(": Not ")) + Right.Describe(Named);
	}
	else
	{
		T = L + TEXT(" ") + Op + TEXT(" ") + Right.Describe();
	}
	return IsInversed() ? TEXT("Not: ") + T : T;
}

FString UNMBTDecorator_Test::GetStaticDescription() const
{
	FString S = Left.Kind == ENMAINumber::Value ? NMAIVocab::ValueText(Left.Value) : (Left.Kind == ENMAINumber::Table ? TableRows(Left) : FString());
	if (Right.Kind == ENMAINumber::Value)
	{
		S += TEXT("\nagainst ") + NMAIVocab::ValueText(Right.Value);
	}
	else if (Right.Kind == ENMAINumber::Table)
	{
		S += TEXT("\nagainst ") + TableRows(Right);
	}
	return S;
}

bool UNMBTDecorator_Fact::NMCheck(FNMAITreeContext& Ctx) const
{
	const int32 Id = NMAIVocab::FactId(Fact);
	if (Id < 0)
	{
		UE_LOG(LogNMAITree, Error, TEXT("NM tree: no fact %s"), *Fact.ToString());
		return false;
	}
	return Ctx.Brain.TreeFact(Id, Ctx.Brain.TreeBody(Ctx.Body), Ctx.Body, Args.IsValidIndex(0) ? Args[0] : 0, Args.IsValidIndex(1) ? Args[1] : 0,
		Args.IsValidIndex(2) ? Args[2] : 0);
}

FString UNMBTDecorator_Fact::AutoTitle() const
{
	const int32 Id = NMAIVocab::FactId(Fact);
	TArray<FString> A;
	for (int32 i = 0; i < Args.Num(); ++i)
	{
		const int32 Set = Id >= 0 ? NMAIVocab::FactArgSets[Id][FMath::Min(i, 2)] : -1;
		A.Add(Set >= 0 ? NMAIVocab::CodeName(Set, Args[i]) : Num(Args[i]));
	}
	const FString T = Fill(Id >= 0 ? NMAIVocab::FactLabels[Id] : NMAIVocab::Words(Fact.ToString()), A);
	return IsInversed() ? TEXT("Not: ") + T : T;
}

FString UNMBTDecorator_Fact::GetStaticDescription() const { return NMAIVocab::FactText(Fact); }

bool UNMBTDecorator_Chance::NMCheck(FNMAITreeContext& Ctx) const
{
	double P = Ctx.Number(Base);
	if (bMultiply)
	{
		P = Apply(TEXT("mul"), P, Ctx.Number(Multiplier), Precision);
	}
	return Ctx.Brain.TreeChance(int32(Truncate(P, Trunc == ENMAITrunc::None ? ENMAITrunc::I32 : Trunc)));
}

FString UNMBTDecorator_Chance::AutoTitle() const
{
	const FString T = Base.Kind == ENMAINumber::Constant && !bMultiply ? Percent(int32(Base.Constant)) + TEXT(" Chance")
		: (Base.Describe().StartsWith(TEXT("Chance")) ? FString() : FString(TEXT("Chance: "))) + Base.Describe() + (bMultiply ? TEXT(" x ") + Multiplier.Describe() : FString());
	return IsInversed() ? TEXT("Not: ") + T : T;
}

FString UNMBTDecorator_Chance::GetStaticDescription() const
{
	FString S = Base.Kind == ENMAINumber::Constant && !bMultiply
		? FString::Printf(TEXT("a %s chance: a roll of 0 to 999 at most %s (no roll at all at 0)"), *Percent(int32(Base.Constant)), *Num(Base.Constant))
		: FString(TEXT("a roll of 0 to 999 at most this number, in 1000 (no roll at all at 0)"));
	for (const FNMAINumber* N : { &Base, bMultiply ? &Multiplier : nullptr })
	{
		if (N && N->Kind == ENMAINumber::Table)
		{
			S += TEXT("\n") + TableRows(*N);
		}
		else if (N && N->Kind == ENMAINumber::Value)
		{
			S += TEXT("\n") + N->Describe() + TEXT(": ") + NMAIVocab::ValueText(N->Value);
		}
	}
	return S;
}

bool UNMBTDecorator_Ask::NMCheck(FNMAITreeContext& Ctx) const
{
	double A[8];
	const int32 N = FMath::Min(8, Args.Num());
	for (int32 i = 0; i < N; ++i)
	{
		A[i] = Ctx.Number(Args[i]);
	}
	return FNMAITreeRunner::RunTree(Tree, Ctx, TConstArrayView<double>(A, N));
}

FString UNMBTDecorator_Ask::AutoTitle() const
{
	const FString T = TreeTitle(Tree) + TEXT(" Says Yes");
	return IsInversed() ? TEXT("Not: ") + T : T;
}

FString UNMBTDecorator_Ask::GetStaticDescription() const { return TreeDoc(Tree) + TEXT("\n(the tree runs here)"); }

ENMAIResult UNMBTTask_Base::Then(ENMAIThen T)
{
	switch (T)
	{
	case ENMAIThen::Return: case ENMAIThen::ReturnTrue: return ENMAIResult::True;
	case ENMAIThen::ReturnFalse: return ENMAIResult::False;
	default: return ENMAIResult::Continue;
	}
}

FString UNMBTTask_Base::ThenText(ENMAIThen T)
{
	switch (T)
	{
	case ENMAIThen::Return: case ENMAIThen::ReturnTrue: return TEXT(", return true");
	case ENMAIThen::ReturnFalse: return TEXT(", return false");
	default: return FString();
	}
}

ENMAIResult UNMBTTask_SetPlan::NMRun(FNMAITreeContext& Ctx) const
{
	const int32 P = bPlanFromNumber ? int32(Ctx.Number(PlanFrom)) : int32(Plan);
	Ctx.Brain.TreePlan(P, int32(Mode), Mode == ENMAIPlanMode::WithArg ? int32(Ctx.Number(Arg)) : 0);
	return Then(After);
}

FString UNMBTTask_SetPlan::AutoTitle() const
{
	const FString P = bPlanFromNumber ? PlanFrom.Describe(NMAIVocab::SetId(TEXT("Plan"))) : PlanName(int32(Plan));
	switch (Mode)
	{
	case ENMAIPlanMode::Keep: return TEXT("Plan Unless Already: ") + P;
	case ENMAIPlanMode::Mark: return TEXT("Plan: ") + P + TEXT(" (Marked)");
	case ENMAIPlanMode::WithArg: return TEXT("Plan: ") + P + TEXT(" (") + Arg.Describe() + TEXT(")");
	default: return TEXT("Plan: ") + P;
	}
}

FString UNMBTTask_SetPlan::GetStaticDescription() const { return ThenWords(After); }

ENMAIResult UNMBTTask_PickPlan::NMRun(FNMAITreeContext& Ctx) const
{
	if (Rows.Num() == 0)
	{
		return Then(After);
	}
	// One draw; the first row whose threshold is -1 or at least the draw.
	const int32 R = Ctx.Brain.TreeRand1000();
	int32 I = 0;
	while (I + 1 < Rows.Num() && Rows[I].PerMille != -1 && Rows[I].PerMille < R)
	{
		++I;
	}
	Ctx.Brain.TreePlan(int32(Rows[I].Plan), 0, 0);
	Ctx.Note(FString::Printf(TEXT("draw %d -> %s"), R, *PlanName(int32(Rows[I].Plan))));
	return Then(After);
}

FString UNMBTTask_PickPlan::AutoTitle() const { return Label.IsEmpty() ? FString(TEXT("Pick A Plan")) : Label; }

FString UNMBTTask_PickPlan::GetStaticDescription() const
{
	FString S;
	int32 Prev = -1;
	for (const FNMAIPlanRow& R : Rows)
	{
		const int32 Top = FMath::Min(R.PerMille, 999);
		S += FString::Printf(TEXT("%s%s %s"), S.IsEmpty() ? TEXT("") : TEXT("\n"), *Num((Top - Prev) / 10.0), *(TEXT("% ") + PlanName(int32(R.Plan))));
		Prev = Top;
	}
	return S + TEXT("\n") + ThenWords(After);
}

ENMAIResult UNMBTTask_Compute::NMRun(FNMAITreeContext& Ctx) const
{
	double Acc = 0.0;
	for (const FNMAIComputeStep& S : Steps)
	{
		if (S.Only.bUsed)
		{
			bool bHolds;
			if (!S.Only.Fact.IsNone())
			{
				const int32 Id = NMAIVocab::FactId(S.Only.Fact);
				bHolds = Id >= 0 && Ctx.Brain.TreeFact(Id, Ctx.Brain.TreeBody(Ctx.Body), Ctx.Body, S.Only.Args.IsValidIndex(0) ? S.Only.Args[0] : 0,
					S.Only.Args.IsValidIndex(1) ? S.Only.Args[1] : 0, S.Only.Args.IsValidIndex(2) ? S.Only.Args[2] : 0);
			}
			else
			{
				bHolds = Ctx.Test(S.Only.Left, S.Only.Op, S.Only.Right, S.Only.List);
			}
			if (bHolds == S.Only.bNot)
			{
				continue;
			}
		}
		Acc = Truncate(Apply(S.Op, Acc, Ctx.Number(S.Operand), S.Precision), S.Trunc);
	}
	if (Ctx.Frames.Num())
	{
		Ctx.Frames.Last().Add(Register, Acc);
	}
	return ENMAIResult::Continue;
}

FString UNMBTTask_Compute::AutoTitle() const { return TEXT("Work Out ") + NMAIVocab::Words(Register.ToString()); }

FString UNMBTTask_Compute::GetStaticDescription() const
{
	static const TMap<FString, FString> OpWords = { { TEXT("set"), TEXT("start at") }, { TEXT("mul"), TEXT("times") }, { TEXT("add"), TEXT("plus") },
		{ TEXT("sub"), TEXT("minus") }, { TEXT("div"), TEXT("divided by") }, { TEXT("min"), TEXT("at most") }, { TEXT("max"), TEXT("at least") },
		{ TEXT("mod"), TEXT("remainder by") }, { TEXT("and"), TEXT("only the bits of") } };
	TArray<FString> L;
	for (const FNMAIComputeStep& St : Steps)
	{
		const FString* W = OpWords.Find(St.Op);
		L.Add(FString::Printf(TEXT("%s %s%s%s"), W ? **W : *St.Op, *St.Operand.Describe(), St.Trunc != ENMAITrunc::None ? TEXT(", whole number") : TEXT(""),
			St.Only.bUsed ? *(TEXT(" (when ") + St.Only.Describe() + TEXT(")")) : TEXT("")));
	}
	return FString::Join(L, TEXT("\n"));
}

ENMAIResult UNMBTTask_Act::NMRun(FNMAITreeContext& Ctx) const
{
	const int32 Id = NMAIVocab::ActId(Act);
	if (Id < 0)
	{
		UE_LOG(LogNMAITree, Error, TEXT("NM tree: no action %s"), *Act.ToString());
		return Then(After);
	}
	double A[3] = { 0.0, 0.0, 0.0 };
	for (int32 i = 0; i < FMath::Min(3, Args.Num()); ++i)
	{
		A[i] = Ctx.Number(Args[i]);
	}
	Ctx.Brain.TreeAct(Id, Ctx.Brain.TreeBody(Ctx.Body), Ctx.Body, A[0], A[1], A[2]);
	return Then(After);
}

FString UNMBTTask_Act::AutoTitle() const
{
	const int32 Id = NMAIVocab::ActId(Act);
	TArray<FString> A;
	for (int32 i = 0; i < Args.Num(); ++i)
	{
		A.Add(ArgText(Id >= 0 ? NMAIVocab::ActArgSets[Id][FMath::Min(i, 2)] : -1, Args[i]));
	}
	return Fill(Id >= 0 ? NMAIVocab::ActLabels[Id] : NMAIVocab::Words(Act.ToString()), A);
}

FString UNMBTTask_Act::GetStaticDescription() const
{
	const FString T = NMAIVocab::ActText(Act);
	return After == ENMAIThen::Continue ? T : T + TEXT("\n") + ThenWords(After);
}

FString UNMBTTask_Call::AutoTitle() const
{
	TArray<FString> P;
	for (const FNMAINumber& N : Args)
	{
		P.Add(N.Describe());
	}
	return TreeTitle(BehaviorAsset) + (P.Num() ? TEXT(" (") + FString::Join(P, TEXT(", ")) + TEXT(")") : FString());
}

FString UNMBTTask_Call::GetStaticDescription() const
{
	return FString::Printf(TEXT("%s\nIf it answers yes: %s. If no: %s."), *TreeDoc(BehaviorAsset), *CallWords(OnTrue, true), *CallWords(OnFalse, false));
}

#if WITH_EDITOR
void UNMBTTask_Call::PostEditChangeProperty(FPropertyChangedEvent& E)
{
	Super::PostEditChangeProperty(E);
	if (E.GetPropertyName() == GET_MEMBER_NAME_CHECKED(UBTNode, NodeName))
	{
		bAutoTitle = NodeName.IsEmpty();
	}
	if (bAutoTitle)
	{
		NodeName = AutoTitle();
	}
}

void UNMBTDecorator_Base::PostEditChangeProperty(FPropertyChangedEvent& E)
{
	Super::PostEditChangeProperty(E);
	if (E.GetPropertyName() == GET_MEMBER_NAME_CHECKED(UBTNode, NodeName))
	{
		bAutoTitle = NodeName.IsEmpty();
	}
	if (bAutoTitle)
	{
		NodeName = AutoTitle();
	}
}

void UNMBTTask_Base::PostEditChangeProperty(FPropertyChangedEvent& E)
{
	Super::PostEditChangeProperty(E);
	if (E.GetPropertyName() == GET_MEMBER_NAME_CHECKED(UBTNode, NodeName))
	{
		bAutoTitle = NodeName.IsEmpty();
	}
	if (bAutoTitle)
	{
		NodeName = AutoTitle();
	}
}
#endif

ENMAIResult UNMBTTask_RunPlan::NMRun(FNMAITreeContext& Ctx) const
{
	Ctx.Brain.TreeRunPlan();
	return ENMAIResult::True;
}

ENMAIResult UNMBTTask_Perceive::NMRun(FNMAITreeContext& Ctx) const
{
	Ctx.Brain.TreePerceive();
	return ENMAIResult::Continue;
}

const UNMAITreeSet* UNMAITreeSet::Get()
{
	static TStrongObjectPtr<UNMAITreeSet> Set;
	if (!Set.IsValid())
	{
		Set.Reset(LoadObject<UNMAITreeSet>(nullptr, Path));
		if (!Set.IsValid())
		{
			UE_LOG(LogNMAITree, Error, TEXT("NM trees: %s is missing (Scripts/prjaki_import.py PRJAKI_ONLY=aitrees)"), Path);
		}
		FString Dump;
		if (Set.IsValid() && FParse::Value(FCommandLine::Get(), TEXT("NMAITreeDump="), Dump))
		{
			// -NMAITreeDump=CPU,ForcedPlans logs the loaded trees as the runner sees them.
			TArray<FString> Names;
			Dump.ParseIntoArray(Names, TEXT(","));
			TFunction<void(const UBTCompositeNode*, int32)> Walk = [&Walk](const UBTCompositeNode* C, int32 Depth)
			{
				for (const FBTCompositeChild& Ch : C->Children)
				{
					FString Conds;
					for (const TObjectPtr<UBTDecorator>& D : Ch.Decorators)
					{
						Conds += FString::Printf(TEXT(" [%s %s]"), *GetNameSafe(D ? D->GetClass() : nullptr), D ? *D->GetNodeName() : TEXT("NULL"));
					}
					const UBTNode* N = Ch.ChildComposite ? static_cast<const UBTNode*>(Ch.ChildComposite) : static_cast<const UBTNode*>(Ch.ChildTask);
					UE_LOG(LogNMAITree, Display, TEXT("NMAITREEDUMP %s%s ->%s %s"), *FString::ChrN(Depth * 2, TEXT(' ')), *Conds, *GetNameSafe(N ? N->GetClass() : nullptr),
						N ? *N->GetNodeName() : TEXT("NULL"));
					if (Ch.ChildComposite)
					{
						Walk(Ch.ChildComposite, Depth + 1);
					}
				}
			};
			for (const FString& N : Names)
			{
				const TObjectPtr<UBehaviorTree>* T = Set->Trees.Find(FName(*N));
				const UBehaviorTree* BT = T ? T->Get() : nullptr;
				UE_LOG(LogNMAITree, Display, TEXT("NMAITREEDUMP tree %s root %s, %d children"), *N, *GetNameSafe(BT ? BT->RootNode : nullptr),
					BT && BT->RootNode ? BT->RootNode->Children.Num() : -1);
				if (BT && BT->RootNode)
				{
					Walk(BT->RootNode, 1);
				}
			}
		}
	}
	return Set.Get();
}

namespace
{
	ENMAIResult RunComposite(const UBTCompositeNode* C, FNMAITreeContext& Ctx, int32 Depth);

	/** Logged once per class. */
	void Foreign(const UObject* N)
	{
		static TSet<const UClass*> Said;
		const UClass* C = N ? N->GetClass() : nullptr;
		if (!Said.Contains(C))
		{
			Said.Add(C);
			UE_LOG(LogNMAITree, Error, TEXT("NM tree: %s (%s) is not an NM node: the CPU's runner skips it (Docs/PRJAKI_AITrees.md 3)"), *GetNameSafe(N), *GetNameSafe(C));
		}
	}

	/** -NMAICoverage: logs step and tree counts as NMAICOVERAGE lines at game end. */
	struct FCoverage
	{
		bool bOn = false;
		TMap<const UObject*, int32> Hits;
		FDelegateHandle Handle;
		FCoverage()
		{
			bOn = FParse::Param(FCommandLine::Get(), TEXT("NMAICoverage"));
			if (bOn)
			{
				Handle = FCoreDelegates::OnEnginePreExit.AddLambda([this]() { Dump(); });
			}
		}
		void Hit(const UObject* O) { if (bOn && O) { ++Hits.FindOrAdd(O); } }
		void Dump()
		{
			const UNMAITreeSet* Set = UNMAITreeSet::Get();
			if (!Set)
			{
				return;
			}
			int32 AllSteps = 0, AllRun = 0, Trees = 0, TreesRun = 0;
			for (const TPair<FName, TObjectPtr<UBehaviorTree>>& P : Set->Trees)
			{
				const UBehaviorTree* BT = P.Value;
				if (!BT || !BT->RootNode)
				{
					continue;
				}
				int32 Steps = 0, Run = 0;
				TFunction<void(const UBTCompositeNode*)> Walk = [&](const UBTCompositeNode* C)
				{
					for (const FBTCompositeChild& Ch : C->Children)
					{
						const UObject* N = Ch.ChildComposite ? static_cast<const UObject*>(Ch.ChildComposite) : static_cast<const UObject*>(Ch.ChildTask);
						++Steps;
						Run += Hits.Contains(N) ? 1 : 0;
						if (Ch.ChildComposite)
						{
							Walk(Ch.ChildComposite);
						}
					}
				};
				Walk(BT->RootNode);
				const int32 Entered = Hits.FindRef(BT->RootNode);
				++Trees;
				TreesRun += Entered > 0 ? 1 : 0;
				AllSteps += Steps;
				AllRun += Run;
				UE_LOG(LogNMAITree, Display, TEXT("NMAICOVERAGE tree %s entered %d steps %d/%d"), *P.Key.ToString(), Entered, Run, Steps);
			}
			UE_LOG(LogNMAITree, Display, TEXT("NMAICOVERAGE total trees %d/%d steps %d/%d"), TreesRun, Trees, AllRun, AllSteps);
		}
	};
	FCoverage& Coverage() { static FCoverage C; return C; }

	ENMAIResult RunList(const UBTCompositeNode* C, FNMAITreeContext& Ctx, int32 Depth)
	{
		bool bChainRan = false;
		for (const FBTCompositeChild& Ch : C->Children)
		{
			bool bElse = false;
			bool bPass = true;
			for (const TObjectPtr<UBTDecorator>& D : Ch.Decorators)
			{
				if (D && D->IsA<UNMBTDecorator_Else>())
				{
					bElse = true;
					if (bChainRan)
					{
						bPass = false;
						break;
					}
					continue;
				}
				const UNMBTDecorator_Base* NMD = Cast<UNMBTDecorator_Base>(D);
				if (!NMD)
				{
					Foreign(D);
				}
				if (!NMD || !NMD->Holds(Ctx))
				{
					if (Ctx.Trace && NMD)
					{
						Ctx.Note(TEXT("  x ") + NMD->GetNodeName());
					}
					bPass = false;
					break;
				}
			}
			if (!bElse)
			{
				bChainRan = false;
			}
			if (!bPass)
			{
				continue;
			}
			bChainRan = true;
			Coverage().Hit(Ch.ChildComposite ? static_cast<const UObject*>(Ch.ChildComposite) : static_cast<const UObject*>(Ch.ChildTask));
			ENMAIResult R = ENMAIResult::Continue;
			if (Ch.ChildComposite)
			{
				if (Ctx.Trace)
				{
					Ctx.Note(Ch.ChildComposite->GetNodeName());
				}
				R = RunComposite(Ch.ChildComposite, Ctx, Depth + 1);
			}
			else if (const UNMBTTask_Call* Call = Cast<UNMBTTask_Call>(Ch.ChildTask))
			{
				double A[8];
				const int32 N = FMath::Min(8, Call->Args.Num());
				for (int32 i = 0; i < N; ++i)
				{
					A[i] = Ctx.Number(Call->Args[i]);
				}
				const bool bAnswer = FNMAITreeRunner::RunTree(Call->GetTree(), Ctx, TConstArrayView<double>(A, N));
				const ENMAIThen T = bAnswer ? Call->OnTrue : Call->OnFalse;
				R = T == ENMAIThen::Return ? (bAnswer ? ENMAIResult::True : ENMAIResult::False) : UNMBTTask_Base::Then(T);
			}
			else if (const UNMBTTask_Base* T = Cast<UNMBTTask_Base>(Ch.ChildTask))
			{
				if (Ctx.Trace)
				{
					Ctx.Note(T->GetNodeName());
				}
				R = T->NMRun(Ctx);
			}
			else
			{
				Foreign(Ch.ChildTask);
			}
			if (R != ENMAIResult::Continue)
			{
				return R;
			}
		}
		return ENMAIResult::Continue;
	}

	ENMAIResult RunComposite(const UBTCompositeNode* C, FNMAITreeContext& Ctx, int32 Depth)
	{
		if (Depth > 64)
		{
			UE_LOG(LogNMAITree, Error, TEXT("NM tree: nested too deep at %s"), *C->GetNodeName());
			return ENMAIResult::Continue;
		}
		if (const UNMBTComposite_EachBody* Each = Cast<UNMBTComposite_EachBody>(C))
		{
			const int32 Saved = Ctx.Body;
			const int32 N = Each->Count > 0 ? Each->Count : NM::MaxBodies;
			for (int32 i = 0; i < N; ++i)
			{
				Ctx.Body = i;
				const ENMAIResult R = RunList(C, Ctx, Depth);
				if (R == ENMAIResult::Break)
				{
					break;
				}
				if (R != ENMAIResult::Continue)
				{
					Ctx.Body = Saved;
					return R;
				}
			}
			Ctx.Body = Saved;
			return ENMAIResult::Continue;
		}
		if (const UNMBTComposite_WithBody* With = Cast<UNMBTComposite_WithBody>(C))
		{
			const int32 Saved = Ctx.Body;
			Ctx.Body = int32(Ctx.Number(With->Body));
			const ENMAIResult R = RunList(C, Ctx, Depth);
			Ctx.Body = Saved;
			return R;
		}
		if (!C->IsA<UNMBTComposite_Steps>())
		{
			Foreign(C);
			return ENMAIResult::Continue;
		}
		return RunList(C, Ctx, Depth);
	}
}

bool FNMAITreeRunner::RunTree(const UBehaviorTree* Tree, FNMAITreeContext& Ctx, TConstArrayView<double> Args)
{
	const UNMBTComposite_Steps* Root = Tree ? Cast<UNMBTComposite_Steps>(Tree->RootNode) : nullptr;
	if (!Root)
	{
		UE_LOG(LogNMAITree, Error, TEXT("NM tree: %s has no NM Steps root"), *GetNameSafe(Tree));
		return false;
	}
	if (Ctx.Frames.Num() >= 48)
	{
		UE_LOG(LogNMAITree, Error, TEXT("NM tree: calls nested too deep at %s"), *Tree->GetName());
		return false;
	}
	TMap<FName, double>& Frame = Ctx.Frames.AddDefaulted_GetRef();
	static const FName ArgNames[8] = { TEXT("A0"), TEXT("A1"), TEXT("A2"), TEXT("A3"), TEXT("A4"), TEXT("A5"), TEXT("A6"), TEXT("A7") };
	for (int32 i = 0; i < FMath::Min(8, Args.Num()); ++i)
	{
		Frame.Add(Root->Params.IsValidIndex(i) ? Root->Params[i] : ArgNames[i], Args[i]);
	}
	if (Ctx.Trace)
	{
		Ctx.Note(TEXT("[") + NameOf(Tree).ToString() + TEXT("]"));
	}
	Coverage().Hit(Root);
	const int32 SavedBody = Ctx.Body;
	Ctx.Body = -1;   // A called function does not see its caller's loop.
	const ENMAIResult R = RunComposite(Root, Ctx, 0);
	Ctx.Body = SavedBody;
	Ctx.Frames.Pop(EAllowShrinking::No);
	return R == ENMAIResult::True ? true : (R == ENMAIResult::False ? false : Root->bEndValue);
}

const UBehaviorTree* FNMAITreeRunner::Find(FName Name)
{
	const UNMAITreeSet* Set = UNMAITreeSet::Get();
	const TObjectPtr<UBehaviorTree>* T = Set ? Set->Trees.Find(Name) : nullptr;
	return T ? T->Get() : nullptr;
}

bool FNMAITreeRunner::RunNamed(FName Name, FNMAITreeContext& Ctx, TConstArrayView<double> Args)
{
	const UBehaviorTree* T = Find(Name);
	if (!T)
	{
		UE_LOG(LogNMAITree, Error, TEXT("NM trees: no tree %s"), *Name.ToString());
		return false;
	}
	return RunTree(T, Ctx, Args);
}

FName FNMAITreeRunner::NameOf(const UBehaviorTree* Tree)
{
	if (!Tree)
	{
		return NAME_None;
	}
	FString N = Tree->GetName();
	N.RemoveFromStart(TEXT("BT_NM_"));
	return FName(*N);
}
