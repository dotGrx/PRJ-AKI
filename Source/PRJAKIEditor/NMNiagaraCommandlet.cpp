
#include "NMNiagaraCommandlet.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NiagaraEmitter.h"
#include "NiagaraExternalSystemEditorUtilities.h"
#include "NiagaraRendererProperties.h"
#include "NiagaraScript.h"
#include "NiagaraSystem.h"
#include "NiagaraTypes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMNiagara, Log, All);

namespace NMNiagara
{
	using FJsonPtr = TSharedPtr<FJsonObject>;

	const TCHAR* const ScriptNames[] = { TEXT("EmitterSpawnScript"), TEXT("EmitterUpdateScript"), TEXT("ParticleSpawnScript"), TEXT("ParticleUpdateScript") };

	bool TypeByName(const FString& Name, FNiagaraTypeDefinition& Out)
	{
		if (Name == TEXT("float")) { Out = FNiagaraTypeDefinition::GetFloatDef(); }
		else if (Name == TEXT("int")) { Out = FNiagaraTypeDefinition::GetIntDef(); }
		else if (Name == TEXT("bool")) { Out = FNiagaraTypeDefinition::GetBoolDef(); }
		else if (Name == TEXT("vec2")) { Out = FNiagaraTypeDefinition::GetVec2Def(); }
		else if (Name == TEXT("vec3")) { Out = FNiagaraTypeDefinition::GetVec3Def(); }
		else if (Name == TEXT("vec4")) { Out = FNiagaraTypeDefinition::GetVec4Def(); }
		else if (Name == TEXT("color")) { Out = FNiagaraTypeDefinition::GetColorDef(); }
		else if (Name == TEXT("position")) { Out = FNiagaraTypeDefinition::GetPositionDef(); }
		else if (Name == TEXT("quat")) { Out = FNiagaraTypeDefinition::GetQuatDef(); }
		else if (Name == TEXT("material")) { Out = FNiagaraTypeDefinition(UMaterialInterface::StaticClass()); }
		else { return false; }
		return true;
	}

	bool Numbers(const TSharedPtr<FJsonValue>& Value, TArray<float>& Out)
	{
		if (!Value.IsValid())
		{
			return false;
		}
		if (Value->Type == EJson::Number)
		{
			Out.Add(float(Value->AsNumber()));
			return true;
		}
		if (Value->Type == EJson::Boolean)
		{
			Out.Add(Value->AsBool() ? 1.f : 0.f);
			return true;
		}
		if (Value->Type == EJson::Array)
		{
			for (const TSharedPtr<FJsonValue>& Element : Value->AsArray())
			{
				if (!Element.IsValid() || Element->Type != EJson::Number)
				{
					return false;
				}
				Out.Add(float(Element->AsNumber()));
			}
			return Out.Num() > 0;
		}
		return false;
	}

	bool Literal(const FNiagaraTypeDefinition& Type, const TSharedPtr<FJsonValue>& Value, FInstancedStruct& Out, FString& Why)
	{
		TArray<float> N;
		if (!Numbers(Value, N))
		{
			Why = TEXT("not a number, a bool or an array of numbers");
			return false;
		}
		if (Type == FNiagaraTypeDefinition::GetFloatDef() && N.Num() == 1)
		{
			FNiagaraFloat F;
			F.Value = N[0];
			Out.InitializeAs<FNiagaraFloat>(F);
			return true;
		}
		if ((Type == FNiagaraTypeDefinition::GetIntDef() || Type.IsEnum()) && N.Num() == 1)
		{
			FNiagaraInt32 I;
			I.Value = FMath::RoundToInt(N[0]);
			Out.InitializeAs<FNiagaraInt32>(I);
			return true;
		}
		if (Type == FNiagaraTypeDefinition::GetBoolDef() && N.Num() == 1)
		{
			FNiagaraBool B;
			B.SetValue(N[0] != 0.f);
			Out.InitializeAs<FNiagaraBool>(B);
			return true;
		}
		const bool bFloats = Type == FNiagaraTypeDefinition::GetVec2Def() || Type == FNiagaraTypeDefinition::GetVec3Def() || Type == FNiagaraTypeDefinition::GetVec4Def()
			|| Type == FNiagaraTypeDefinition::GetColorDef() || Type == FNiagaraTypeDefinition::GetPositionDef() || Type == FNiagaraTypeDefinition::GetQuatDef();
		const UScriptStruct* Struct = Type.GetScriptStruct();
		if (bFloats && Struct && Struct->GetStructureSize() == N.Num() * int32(sizeof(float)))
		{
			Out.InitializeAs(Struct, reinterpret_cast<const uint8*>(N.GetData()));
			return true;
		}
		Why = FString::Printf(TEXT("%d number(s) do not make a %s"), N.Num(), *Type.GetName());
		return false;
	}

	void Merge(const FJsonPtr& Into, const FJsonPtr& From)
	{
		for (const auto& Pair : From->Values)
		{
			const FString Key(*Pair.Key);
			const FJsonPtr* Sub = nullptr;
			const FJsonPtr* Existing = nullptr;
			if (Pair.Value.IsValid() && Pair.Value->TryGetObject(Sub) && Into->TryGetObjectField(Key, Existing))
			{
				Merge(*Existing, *Sub);
			}
			else
			{
				Into->SetField(Key, Pair.Value);
			}
		}
	}

	FJsonPtr Parse(const FString& Text)
	{
		FJsonPtr Object;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Object);
		return Object;
	}

	FString Write(const FJsonPtr& Object, bool bPretty)
	{
		FString Out;
		if (bPretty)
		{
			FJsonSerializer::Serialize(Object.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
		}
		else
		{
			FJsonSerializer::Serialize(Object.ToSharedRef(), TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out));
		}
		return Out;
	}

	FString ValueText(const FInstancedStruct& Value)
	{
		const UScriptStruct* Type = Value.GetScriptStruct();
		if (!Type)
		{
			return TEXT("<none>");
		}
		if (const FNiagaraExt_StackInputData_Enum* Enum = Value.GetPtr<FNiagaraExt_StackInputData_Enum>())
		{
			return FString::Printf(TEXT("\"%s\""), *Enum->DisplayName.ToString());
		}
		FString Text;
		Type->ExportText(Text, Value.GetMemory(), nullptr, nullptr, PPF_None, nullptr);
		return FString::Printf(TEXT("%s %s"), *Type->GetName(), *Text);
	}

	FString TypeText(const FNiagaraTypeDefinition& Type)
	{
		FString Out = Type.IsValid() ? Type.GetName() : FString(TEXT("?"));
		if (Type.IsValid() && Type.IsEnum())
		{
			if (const UEnum* Enum = Type.GetEnum())
			{
				Out += TEXT(" {");
				for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
				{
					Out += (Index ? TEXT(" | ") : TEXT("")) + Enum->GetDisplayNameTextByIndex(Index).ToString();
				}
				Out += TEXT("}");
			}
		}
		return Out;
	}

	int32 Drain(FNiagaraExternalEditContext& Context, const FString& What)
	{
		const int32 Count = Context.Errors.Num();
		for (const FText& Error : Context.Errors)
		{
			UE_LOG(LogNMNiagara, Warning, TEXT("%s: %s"), *What, *Error.ToString());
		}
		Context.Errors.Reset();
		return Count;
	}

	FString Describe(UNiagaraSystem* System, FName EmitterName, FNiagaraExternalEditContext& Context)
	{
		FString Out = FString::Printf(TEXT("=== emitter %s ===\n"), *EmitterName.ToString());
		const FNiagaraExt_StackItemReference EmitterRef(System, EmitterName);
		FNiagaraExt_EmitterTopology Topology;
		UNiagaraExternalEditUtilities::GetEmitterTopology(EmitterRef, Topology, Context);
		const FNiagaraExt_ScriptStackTopology* Scripts[] = { &Topology.EmitterSpawnScript, &Topology.EmitterUpdateScript, &Topology.ParticleSpawnScript, &Topology.ParticleUpdateScript };
		for (const FNiagaraExt_ScriptStackTopology* Script : Scripts)
		{
			Out += FString::Printf(TEXT("[%s]\n"), *Script->ScriptName.ToString());
			for (const FNiagaraExt_ModuleTopology& Module : Script->Modules)
			{
				Out += FString::Printf(TEXT("  %s%s  <%s>%s\n"), *Module.ModuleName.ToString(), Module.Enabled ? TEXT("") : TEXT(" (off)"),
					Module.ModuleScript ? *Module.ModuleScript->GetPathName() : TEXT("-"), Module.bIsSetParametersModule ? TEXT(" set-parameters") : TEXT(""));
				FNiagaraExt_ModuleInputValues Values;
				UNiagaraExternalEditUtilities::GetModuleInputValues(FNiagaraExt_StackItemReference(System, EmitterName, Script->ScriptName, Module.ModuleName), Values, Context);
				for (const FNiagaraExt_StackInputTopology& Input : Module.Inputs)
				{
					FString Value = TEXT("?");
					for (const FNiagaraExt_StackInputValueEntry& Entry : Values.Inputs)
					{
						if (Entry.Name == Input.Name)
						{
							Value = ValueText(Entry.Value);
							break;
						}
					}
					Out += FString::Printf(TEXT("      %s : %s%s%s%s = %s\n"), *Input.Name.ToString(), *TypeText(Input.Type), Input.bIsStaticSwitch ? TEXT(" [switch]") : TEXT(""),
						Input.bIsVisible ? TEXT("") : TEXT(" [hidden]"), Input.bIsDynamic ? TEXT(" [dynamic]") : TEXT(""), *Value.Left(600));
				}
			}
		}
		for (const FNiagaraExt_RendererRef& Renderer : Topology.Renderers)
		{
			FNiagaraExt_StackItemReference Ref(System, EmitterName);
			Ref.RendererIndex = Renderer.RendererIndex;
			FNiagaraExt_RendererData Data;
			UNiagaraExternalEditUtilities::GetRendererData(Ref, Data, Context);
			const FJsonPtr Object = Parse(Data.PropertyValues);
			Out += FString::Printf(TEXT("[renderer %d: %s]\n%s\n"), Renderer.RendererIndex, Renderer.RendererClass ? *Renderer.RendererClass->GetPathName() : TEXT("?"),
				Object ? *Write(Object, true) : *Data.PropertyValues);
		}
		FNiagaraExt_EmitterData EmitterData;
		UNiagaraExternalEditUtilities::GetEmitterData(EmitterRef, EmitterData, Context);
		const FJsonPtr Object = Parse(EmitterData.PropertyValues);
		Out += FString::Printf(TEXT("[emitter properties]\n%s\n"), Object ? *Write(Object, true) : *EmitterData.PropertyValues);
		Drain(Context, FString::Printf(TEXT("describe %s"), *EmitterName.ToString()));
		return Out;
	}

	/** Problems are logged and counted, not fatal. */
	struct FEmitterBuilder
	{
		UNiagaraSystem* System = nullptr;
		FName Emitter;
		TUniquePtr<FNiagaraExternalEditContext>& Holder;
		int32& Problems;
		TMap<FString, FName> Aliases;

		FEmitterBuilder(UNiagaraSystem* InSystem, FName InEmitter, TUniquePtr<FNiagaraExternalEditContext>& InHolder, int32& InProblems)
			: System(InSystem), Emitter(InEmitter), Holder(InHolder), Problems(InProblems)
		{
		}

		FNiagaraExternalEditContext& Ctx() { return *Holder; }

		bool Check(const FString& What)
		{
			const int32 Count = Drain(Ctx(), FString::Printf(TEXT("%s.%s: %s"), *System->GetName(), *Emitter.ToString(), *What));
			Problems += Count;
			return Count == 0;
		}

		void Problem(const FString& What, const FString& Why)
		{
			UE_LOG(LogNMNiagara, Warning, TEXT("%s.%s: %s: %s"), *System->GetName(), *Emitter.ToString(), *What, *Why);
			++Problems;
		}

		FName Module(const FString& Name) const
		{
			const FName* Alias = Aliases.Find(Name);
			return Alias ? *Alias : FName(*Name);
		}

		FNiagaraExt_StackItemReference ModuleRef(const FJsonPtr& Op, const TCHAR* ModuleField = TEXT("module")) const
		{
			FString Script, ModuleName;
			Op->TryGetStringField(TEXT("script"), Script);
			Op->TryGetStringField(ModuleField, ModuleName);
			return FNiagaraExt_StackItemReference(System, Emitter, Script.IsEmpty() ? NAME_None : FName(*Script), ModuleName.IsEmpty() ? NAME_None : Module(ModuleName));
		}

		bool InputType(const FNiagaraExt_StackItemReference& Ref, FNiagaraTypeDefinition& Out, const FString& What, bool* bOutSwitch = nullptr)
		{
			FNiagaraExt_StackInputTopology Topology;
			UNiagaraExternalEditUtilities::GetStackInputTopology(Ref, Topology, Ctx());
			if (!Check(What))
			{
				return false;
			}
			Out = Topology.Type;
			if (bOutSwitch)
			{
				*bOutSwitch = Topology.bIsStaticSwitch;
			}
			if (!Out.IsValid())
			{
				Problem(What, TEXT("no such input"));
				return false;
			}
			return true;
		}

		bool Apply(const FNiagaraExt_StackItemReference& Ref, const FNiagaraExt_StackInputValue& Data, const FString& What)
		{
			UNiagaraExternalEditUtilities::SetStackInputData(Ref, Data, Ctx());
			return Check(What);
		}

		bool SetDynamic(const FNiagaraExt_StackItemReference& Ref, const FString& Asset, const FString& What)
		{
			UNiagaraScript* Script = LoadObject<UNiagaraScript>(nullptr, *Asset);
			if (!Script)
			{
				Problem(What, FString::Printf(TEXT("no dynamic input %s"), *Asset));
				return false;
			}
			FNiagaraExt_StackInputData_DynamicInput Dynamic;
			Dynamic.DynamicInputAsset = Script;
			FNiagaraExt_StackInputValue Data;
			Data.InitializeAs<FNiagaraExt_StackInputData_DynamicInput>(Dynamic);
			return Apply(Ref, Data, What);
		}

		bool SetInput(const FNiagaraExt_StackItemReference& Ref, const TSharedPtr<FJsonValue>& Value, const FString& What)
		{
			if (!Value.IsValid() || Value->Type == EJson::Null)
			{
				Problem(What, TEXT("no value"));
				return false;
			}
			FNiagaraExt_StackInputValue Data;
			const FJsonPtr* ObjectPtr = nullptr;
			if (Value->TryGetObject(ObjectPtr))
			{
				const FJsonObject& Object = **ObjectPtr;
				FString Text;
				if (Object.TryGetStringField(TEXT("hlsl"), Text))
				{
					FNiagaraExt_StackInputData_HlslExpression Expression;
					Expression.HlslExpression = Text;
					Data.InitializeAs<FNiagaraExt_StackInputData_HlslExpression>(Expression);
					return Apply(Ref, Data, What);
				}
				if (Object.TryGetStringField(TEXT("link"), Text))
				{
					FNiagaraExt_StackInputData_Linked Linked;
					Linked.LinkedVariable.Name = FName(*Text);
					FString TypeName;
					if (Object.TryGetStringField(TEXT("type"), TypeName))
					{
						if (!TypeByName(TypeName, Linked.LinkedVariable.Type))
						{
							Problem(What, FString::Printf(TEXT("unknown type %s"), *TypeName));
							return false;
						}
					}
					else if (!InputType(Ref, Linked.LinkedVariable.Type, What))
					{
						return false;
					}
					Data.InitializeAs<FNiagaraExt_StackInputData_Linked>(Linked);
					return Apply(Ref, Data, What);
				}
				if (Object.TryGetStringField(TEXT("dynamic"), Text))
				{
					if (!SetDynamic(Ref, Text, What))
					{
						return false;
					}
					bool bAll = true;
					const TArray<TSharedPtr<FJsonValue>>* Inputs = nullptr;
					if (Object.TryGetArrayField(TEXT("inputs"), Inputs))
					{
						for (const TSharedPtr<FJsonValue>& Entry : *Inputs)
						{
							const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
							if (!Entry.IsValid() || !Entry->TryGetArray(Pair) || Pair->Num() != 2 || (*Pair)[0]->Type != EJson::String)
							{
								Problem(What, TEXT("a dynamic input's inputs are [name, value] pairs"));
								bAll = false;
								continue;
							}
							FNiagaraExt_StackItemReference Sub = Ref;
							Sub.InputNameStack.Add(FName(*(*Pair)[0]->AsString()));
							bAll &= SetInput(Sub, (*Pair)[1], What + TEXT(".") + (*Pair)[0]->AsString());
						}
					}
					return bAll;
				}
				const TArray<TSharedPtr<FJsonValue>>* Range = nullptr;
				if (Object.TryGetArrayField(TEXT("range"), Range) && Range->Num() == 2)
				{
					FNiagaraTypeDefinition Type;
					if (!InputType(Ref, Type, What))
					{
						return false;
					}
					const TCHAR* Asset = nullptr;
					if (Type == FNiagaraTypeDefinition::GetFloatDef()) { Asset = TEXT("/Niagara/DynamicInputs/UniformRange/V2/RandomRangeFloat.RandomRangeFloat"); }
					else if (Type == FNiagaraTypeDefinition::GetIntDef()) { Asset = TEXT("/Niagara/DynamicInputs/UniformRange/V2/RandomRangeInt.RandomRangeInt"); }
					else if (Type == FNiagaraTypeDefinition::GetVec2Def()) { Asset = TEXT("/Niagara/DynamicInputs/UniformRange/V2/RandomRangeVector2D.RandomRangeVector2D"); }
					else if (Type == FNiagaraTypeDefinition::GetVec3Def()) { Asset = TEXT("/Niagara/DynamicInputs/UniformRange/V2/RandomRangeVector.RandomRangeVector"); }
					else if (Type == FNiagaraTypeDefinition::GetVec4Def()) { Asset = TEXT("/Niagara/DynamicInputs/UniformRange/V2/RandomRangeVector4.RandomRangeVector4"); }
					else if (Type == FNiagaraTypeDefinition::GetColorDef()) { Asset = TEXT("/Niagara/DynamicInputs/UniformRange/V2/UniformRangedLinearColor.UniformRangedLinearColor"); }
					if (!Asset)
					{
						Problem(What, FString::Printf(TEXT("no random range for a %s"), *Type.GetName()));
						return false;
					}
					if (!SetDynamic(Ref, Asset, What))
					{
						return false;
					}
					FNiagaraExt_StackItemReference Min = Ref, Max = Ref;
					Min.InputNameStack.Add(TEXT("Minimum"));
					Max.InputNameStack.Add(TEXT("Maximum"));
					const bool bMin = SetInput(Min, (*Range)[0], What + TEXT(".Minimum"));
					const bool bMax = SetInput(Max, (*Range)[1], What + TEXT(".Maximum"));
					return bMin && bMax;
				}
				Problem(What, TEXT("an object value is {hlsl}, {link}, {range} or {dynamic}"));
				return false;
			}

			FNiagaraTypeDefinition Type;
			bool bSwitch = false;
			if (!InputType(Ref, Type, What, &bSwitch))
			{
				return false;
			}
			// A switch's inputs only show in a stack built after it.
			auto Applied = [this, bSwitch](bool bOk)
			{
				if (bOk && bSwitch)
				{
					Holder = MakeUnique<FNiagaraExternalEditContext>(System);
				}
				return bOk;
			};
			if (Value->Type == EJson::String)
			{
				// Niagara's enums are NewEnumeratorN underneath: match by display name.
				UEnum* Enum = Type.IsEnum() ? Type.GetEnum() : nullptr;
				if (!Enum)
				{
					Problem(What, FString::Printf(TEXT("a string for a %s (strings name enum values; an expression is {\"hlsl\": ...})"), *Type.GetName()));
					return false;
				}
				const FString Wanted = Value->AsString();
				int32 Found = INDEX_NONE;
				for (int32 Index = 0; Index < Enum->NumEnums() - 1 && Found == INDEX_NONE; ++Index)
				{
					if (Enum->GetDisplayNameTextByIndex(Index).ToString().Equals(Wanted, ESearchCase::IgnoreCase) || Enum->GetNameStringByIndex(Index).Equals(Wanted, ESearchCase::IgnoreCase))
					{
						Found = Index;
					}
				}
				if (Found == INDEX_NONE)
				{
					Problem(What, FString::Printf(TEXT("'%s' is not one of %s"), *Wanted, *TypeText(Type)));
					return false;
				}
				FNiagaraExt_StackInputData_Enum EnumValue;
				EnumValue.Enum = Enum;
				EnumValue.EnumName = Enum->GetNameByIndex(Found);
				Data.InitializeAs<FNiagaraExt_StackInputData_Enum>(EnumValue);
				return Applied(Apply(Ref, Data, What));
			}
			FString Why;
			if (!Literal(Type, Value, Data, Why))
			{
				Problem(What, Why);
				return false;
			}
			return Applied(Apply(Ref, Data, What));
		}

		void MergeProperties(const FJsonPtr& Op, int32 RendererIndex, const FString& What)
		{
			const FJsonPtr* Json = nullptr;
			if (!Op->TryGetObjectField(TEXT("json"), Json))
			{
				return;
			}
			FNiagaraExt_StackItemReference Ref(System, Emitter);
			FString Text;
			if (RendererIndex != INDEX_NONE)
			{
				Ref.RendererIndex = RendererIndex;
				FNiagaraExt_RendererData Data;
				UNiagaraExternalEditUtilities::GetRendererData(Ref, Data, Ctx());
				Text = Data.PropertyValues;
			}
			else
			{
				FNiagaraExt_EmitterData Data;
				UNiagaraExternalEditUtilities::GetEmitterData(Ref, Data, Ctx());
				Text = Data.PropertyValues;
			}
			const FJsonPtr Object = Parse(Text);
			if (!Check(What) || !Object)
			{
				Problem(What, TEXT("properties not read"));
				return;
			}
			Merge(Object, *Json);
			if (RendererIndex != INDEX_NONE)
			{
				FNiagaraExt_RendererData Data;
				Data.PropertyValues = Write(Object, false);
				UNiagaraExternalEditUtilities::SetRendererData(Ref, Data, Ctx());
			}
			else
			{
				FNiagaraExt_EmitterData Data;
				Data.PropertyValues = Write(Object, false);
				UNiagaraExternalEditUtilities::SetEmitterData(Ref, Data, Ctx());
			}
			Check(What);
		}

		void Run(const FJsonPtr& Op, int32 Index)
		{
			FString Kind;
			Op->TryGetStringField(TEXT("op"), Kind);
			FString ModuleName, Script;
			Op->TryGetStringField(TEXT("module"), ModuleName);
			Op->TryGetStringField(TEXT("script"), Script);
			const FString What = FString::Printf(TEXT("op %d %s %s %s"), Index, *Kind, *Script, *ModuleName);

			if (Kind == TEXT("emitter"))
			{
				MergeProperties(Op, INDEX_NONE, What);
			}
			else if (Kind == TEXT("renderer"))
			{
				int32 RendererIndex = 0;
				Op->TryGetNumberField(TEXT("index"), RendererIndex);
				MergeProperties(Op, RendererIndex, What);
			}
			else if (Kind == TEXT("add_renderer"))
			{
				FString ClassPath;
				Op->TryGetStringField(TEXT("class"), ClassPath);
				UClass* Class = LoadClass<UNiagaraRendererProperties>(nullptr, *ClassPath);
				if (!Class)
				{
					Problem(What, FString::Printf(TEXT("no renderer class %s"), *ClassPath));
					return;
				}
				FNiagaraExt_RendererRef Added;
				UNiagaraExternalEditUtilities::AddRenderer(FNiagaraExt_StackItemReference(System, Emitter), Class, Added, Ctx());
				if (Check(What))
				{
					MergeProperties(Op, Added.RendererIndex, What);
				}
			}
			else if (Kind == TEXT("remove_renderer"))
			{
				FNiagaraExt_StackItemReference Ref(System, Emitter);
				Ref.RendererIndex = 0;
				Op->TryGetNumberField(TEXT("index"), Ref.RendererIndex);
				UNiagaraExternalEditUtilities::RemoveRenderer(Ref, Ctx());
				Check(What);
			}
			else if (Kind == TEXT("add"))
			{
				UNiagaraScript* Asset = LoadObject<UNiagaraScript>(nullptr, *ModuleName);
				if (!Asset)
				{
					Problem(What, TEXT("no such module script"));
					return;
				}
				FNiagaraExt_ModuleTopology Added;
				UNiagaraExternalEditUtilities::AddModule(ModuleRef(Op, TEXT("after")), Asset, Added, Ctx());
				FString Alias;
				if (Check(What) && Op->TryGetStringField(TEXT("as"), Alias))
				{
					Aliases.Add(Alias, Added.ModuleName);
				}
			}
			else if (Kind == TEXT("add_params"))
			{
				const TArray<TSharedPtr<FJsonValue>>* Params = nullptr;
				if (!Op->TryGetArrayField(TEXT("params"), Params) || Params->Num() == 0)
				{
					Problem(What, TEXT("no params"));
					return;
				}
				TArray<FNiagaraExt_SetParameterEntry> Entries;
				for (const TSharedPtr<FJsonValue>& Param : *Params)
				{
					const FJsonPtr* P = nullptr;
					FString Name, TypeName;
					FNiagaraExt_SetParameterEntry Entry;
					if (!Param->TryGetObject(P) || !(*P)->TryGetStringField(TEXT("name"), Name) || !(*P)->TryGetStringField(TEXT("type"), TypeName) || !TypeByName(TypeName, Entry.Variable.Type))
					{
						Problem(What, TEXT("a param is {name, type, value}"));
						return;
					}
					Entry.Variable.Name = FName(*Name);
					Entries.Add(Entry);
				}
				FNiagaraExt_ModuleTopology Added;
				UNiagaraExternalEditUtilities::AddSetParametersModule(ModuleRef(Op, TEXT("after")), Entries, Added, Ctx());
				if (!Check(What))
				{
					return;
				}
				FString Alias;
				if (Op->TryGetStringField(TEXT("as"), Alias))
				{
					Aliases.Add(Alias, Added.ModuleName);
				}
				for (const TSharedPtr<FJsonValue>& Param : *Params)
				{
					const FJsonPtr& P = Param->AsObject();
					if (P->HasField(TEXT("value")))
					{
						const FString Name = P->GetStringField(TEXT("name"));
						FName InputName(*Name);
						bool bExact = false;
						for (const FNiagaraExt_StackInputTopology& Input : Added.Inputs)
						{
							bExact |= Input.Name == InputName;
						}
						for (int32 InputIndex = 0; !bExact && InputIndex < Added.Inputs.Num(); ++InputIndex)
						{
							const FString Candidate = Added.Inputs[InputIndex].Name.ToString();
							if (Candidate.EndsWith(Name) || Name.EndsWith(Candidate))
							{
								InputName = Added.Inputs[InputIndex].Name;
								break;
							}
						}
						FNiagaraExt_StackItemReference Ref(System, Emitter, FName(*Script), Added.ModuleName);
						Ref.InputNameStack.Add(InputName);
						SetInput(Ref, P->TryGetField(TEXT("value")), What + TEXT(" ") + Name);
					}
				}
			}
			else if (Kind == TEXT("remove"))
			{
				UNiagaraExternalEditUtilities::RemoveModule(ModuleRef(Op), Ctx());
				Check(What);
			}
			else if (Kind == TEXT("enable"))
			{
				bool bEnabled = true;
				Op->TryGetBoolField(TEXT("value"), bEnabled);
				UNiagaraExternalEditUtilities::SetModuleEnabled(ModuleRef(Op), bEnabled, Ctx());
				Check(What);
			}
			else if (Kind == TEXT("set"))
			{
				FNiagaraExt_StackItemReference Ref = ModuleRef(Op);
				FString InputName;
				const TArray<TSharedPtr<FJsonValue>>* InputPath = nullptr;
				if (Op->TryGetStringField(TEXT("input"), InputName))
				{
					Ref.InputNameStack.Add(FName(*InputName));
				}
				else if (Op->TryGetArrayField(TEXT("input"), InputPath))
				{
					for (const TSharedPtr<FJsonValue>& Part : *InputPath)
					{
						Ref.InputNameStack.Add(FName(*Part->AsString()));
						InputName += (InputName.IsEmpty() ? TEXT("") : TEXT(".")) + Part->AsString();
					}
				}
				if (Ref.InputNameStack.Num() == 0)
				{
					Problem(What, TEXT("no input"));
					return;
				}
				SetInput(Ref, Op->TryGetField(TEXT("value")), What + TEXT(" ") + InputName);
			}
			else
			{
				Problem(What, TEXT("unknown op"));
			}
		}
	};

	bool UserVariable(UNiagaraSystem* System, const FJsonPtr& Spec, FNiagaraExternalEditContext& Context)
	{
		FString Name, TypeName;
		FNiagaraExt_UserVariable Variable;
		if (!Spec->TryGetStringField(TEXT("name"), Name) || !Spec->TryGetStringField(TEXT("type"), TypeName) || !TypeByName(TypeName, Variable.Type))
		{
			return false;
		}
		Variable.Name = FName(*Name);
		if (Variable.Type.IsUObject())
		{
			// AddUserVariable leaves objects out.
			FNiagaraVariable Object(Variable.Type, Variable.Name);
			System->Modify();
			System->GetExposedParameters().AddParameter(Object, true, true);
			const bool bAdded = System->GetExposedParameters().IndexOf(Object) != INDEX_NONE;
			UE_CLOG(!bAdded, LogNMNiagara, Warning, TEXT("%s: the object user variable %s was not added"), *System->GetName(), *Name);
			return bAdded;
		}
		FInstancedStruct Value;
		FString Why;
		if (Spec->HasField(TEXT("value")) && Literal(Variable.Type, Spec->TryGetField(TEXT("value")), Value, Why))
		{
			Variable.DefaultValue.InitializeAs(Value.GetScriptStruct(), Value.GetMemory());
		}
		UNiagaraExternalEditUtilities::AddUserVariable(System, Variable, Context);
		return Drain(Context, FString::Printf(TEXT("%s user variable %s"), *System->GetName(), *Name)) == 0;
	}

	bool BuildSystem(const FString& Path, const FJsonPtr& Spec, int32& Problems)
	{
		FString Name;
		if (!Spec->TryGetStringField(TEXT("name"), Name))
		{
			UE_LOG(LogNMNiagara, Error, TEXT("a system without a name"));
			return false;
		}
		const FString Filename = FPackageName::LongPackageNameToFilename(Path / Name, FPackageName::GetAssetPackageExtension());
		if (IFileManager::Get().FileExists(*Filename))
		{
			IFileManager::Get().Delete(*Filename);
		}
		FNiagaraExternalEditContext CreateContext;
		UNiagaraSystem* System = UNiagaraExternalEditUtilities::CreateNiagaraSystem(Name, Path, nullptr, CreateContext);
		if (Drain(CreateContext, FString::Printf(TEXT("create %s"), *Name)) > 0 || !System)
		{
			return false;
		}
		if (System->GetName() != Name)
		{
			UE_LOG(LogNMNiagara, Error, TEXT("%s was created as %s: an asset of that name is still loaded or registered"), *Name, *System->GetName());
			return false;
		}

		TUniquePtr<FNiagaraExternalEditContext> Holder = MakeUnique<FNiagaraExternalEditContext>(System);
		int32 Local = 0;

		const FJsonPtr* SystemJson = nullptr;
		if (Spec->TryGetObjectField(TEXT("system"), SystemJson))
		{
			FNiagaraExt_SystemData Data;
			UNiagaraExternalEditUtilities::GetSystemData(System, Data, *Holder);
			if (const FJsonPtr Object = Parse(Data.PropertyValues))
			{
				Merge(Object, *SystemJson);
				Data.PropertyValues = Write(Object, false);
				UNiagaraExternalEditUtilities::SetSystemData(System, Data, *Holder);
			}
			Local += Drain(*Holder, FString::Printf(TEXT("%s system properties"), *Name));
		}

		const TArray<TSharedPtr<FJsonValue>>* Users = nullptr;
		if (Spec->TryGetArrayField(TEXT("user"), Users))
		{
			for (const TSharedPtr<FJsonValue>& User : *Users)
			{
				const FJsonPtr* Object = nullptr;
				if (!User->TryGetObject(Object) || !UserVariable(System, *Object, *Holder))
				{
					UE_LOG(LogNMNiagara, Warning, TEXT("%s: a user variable was not added"), *Name);
					++Local;
				}
			}
		}

		int32 EmitterCount = 0;
		const TArray<TSharedPtr<FJsonValue>>* Emitters = nullptr;
		if (Spec->TryGetArrayField(TEXT("emitters"), Emitters))
		{
			for (const TSharedPtr<FJsonValue>& EmitterValue : *Emitters)
			{
				const FJsonPtr* EmitterSpec = nullptr;
				FString EmitterName, TemplatePath;
				if (!EmitterValue->TryGetObject(EmitterSpec) || !(*EmitterSpec)->TryGetStringField(TEXT("name"), EmitterName) || !(*EmitterSpec)->TryGetStringField(TEXT("template"), TemplatePath))
				{
					UE_LOG(LogNMNiagara, Warning, TEXT("%s: an emitter is {name, template, ops}"), *Name);
					++Local;
					continue;
				}
				UNiagaraEmitter* Template = LoadObject<UNiagaraEmitter>(nullptr, *TemplatePath);
				if (!Template)
				{
					UE_LOG(LogNMNiagara, Warning, TEXT("%s.%s: no template emitter %s"), *Name, *EmitterName, *TemplatePath);
					++Local;
					continue;
				}
				FNiagaraExt_EmitterTopology Topology;
				UNiagaraExternalEditUtilities::AddEmitter(Template, FName(*EmitterName), Topology, *Holder);
				if (Drain(*Holder, FString::Printf(TEXT("%s add emitter %s"), *Name, *EmitterName)) > 0)
				{
					++Local;
					continue;
				}
				++EmitterCount;
				FEmitterBuilder Builder(System, Topology.EmitterName, Holder, Local);
				const TArray<TSharedPtr<FJsonValue>>* Ops = nullptr;
				if ((*EmitterSpec)->TryGetArrayField(TEXT("ops"), Ops))
				{
					for (int32 Index = 0; Index < Ops->Num(); ++Index)
					{
						const FJsonPtr* Op = nullptr;
						if ((*Ops)[Index]->TryGetObject(Op))
						{
							Builder.Run(*Op, Index);
						}
					}
				}
			}
		}

		System->RequestCompile(false);
		System->WaitForCompilationComplete();

		FNiagaraExt_SystemCompileState State;
		UNiagaraExternalEditUtilities::GetSystemCompileState(System, State, *Holder);
		Drain(*Holder, FString::Printf(TEXT("%s compile state"), *Name));
		for (const FNiagaraExt_ScriptCompileInfo& Script : State.Scripts)
		{
			for (const FNiagaraExt_CompileEvent& Event : Script.CompileEvents)
			{
				if (Event.Severity == ENiagaraExt_CompileEventSeverity::Error || Event.Severity == ENiagaraExt_CompileEventSeverity::Warning)
				{
					UE_LOG(LogNMNiagara, Warning, TEXT("%s compile, %s %s: %s"), *Name, *Script.EmitterName.ToString(), *Script.ScriptName.ToString(), *Event.Message);
					Local += Event.Severity == ENiagaraExt_CompileEventSeverity::Error ? 1 : 0;
				}
			}
		}
		if (State.bHasErrors)
		{
			UE_LOG(LogNMNiagara, Error, TEXT("%s does not compile"), *Name);
			++Local;
		}

		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		const bool bSaved = UPackage::SavePackage(System->GetPackage(), System, *Filename, SaveArgs);
		UE_LOG(LogNMNiagara, Display, TEXT("NMNIAGARA built %s: %d emitter(s), %d problem(s), compile %s, saved %d"), *System->GetPathName(), EmitterCount, Local,
			State.bHasErrors ? TEXT("FAILED") : State.bHasWarnings ? TEXT("with warnings") : TEXT("ok"), bSaved ? 1 : 0);
		Problems += Local;
		return bSaved;
	}
}

UNMNiagaraCommandlet::UNMNiagaraCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UNMNiagaraCommandlet::Main(const FString& Params)
{
	using namespace NMNiagara;

	FString Mode;
	FParse::Value(*Params, TEXT("mode="), Mode);
	FString OutFile = FPaths::ProjectSavedDir() / TEXT("Logs/nm_niagara.txt");
	FParse::Value(*Params, TEXT("out="), OutFile);

	if (Mode == TEXT("dump"))
	{
		FString EmitterPaths;
		FParse::Value(*Params, TEXT("emitter="), EmitterPaths, false);
		TArray<FString> Paths;
		EmitterPaths.ParseIntoArray(Paths, TEXT(","));
		FNiagaraExternalEditContext CreateContext;
		UNiagaraSystem* System = UNiagaraExternalEditUtilities::CreateNiagaraSystem(TEXT("NS_NM_DumpScratch"), TEXT("/Temp/NMNiagara"), nullptr, CreateContext);
		if (Drain(CreateContext, TEXT("create scratch")) > 0 || !System)
		{
			return 1;
		}
		FNiagaraExternalEditContext Context(System);
		FString Out;
		for (int32 Index = 0; Index < Paths.Num(); ++Index)
		{
			UNiagaraEmitter* Template = LoadObject<UNiagaraEmitter>(nullptr, *Paths[Index]);
			if (!Template)
			{
				Out += FString::Printf(TEXT("######## %s: not found\n"), *Paths[Index]);
				continue;
			}
			FNiagaraExt_EmitterTopology Topology;
			UNiagaraExternalEditUtilities::AddEmitter(Template, FName(*FString::Printf(TEXT("Probe%d"), Index)), Topology, Context);
			if (Drain(Context, TEXT("add emitter")) > 0)
			{
				continue;
			}
			Out += FString::Printf(TEXT("######## %s\n"), *Paths[Index]) + Describe(System, Topology.EmitterName, Context);
		}
		FFileHelper::SaveStringToFile(Out, *OutFile);
		UE_LOG(LogNMNiagara, Display, TEXT("NMNIAGARA dumped %d emitter(s) to %s"), Paths.Num(), *OutFile);
		return 0;
	}

	if (Mode == TEXT("module"))
	{
		FString ModulePath;
		FParse::Value(*Params, TEXT("module="), ModulePath, false);
		TArray<FString> Paths;
		ModulePath.ParseIntoArray(Paths, TEXT(","));
		FString Out;
		FNiagaraExternalEditContext Context;
		for (const FString& Path : Paths)
		{
			const UNiagaraScript* Script = LoadObject<UNiagaraScript>(nullptr, *Path);
			if (!Script)
			{
				Out += FString::Printf(TEXT("=== %s: not found ===\n"), *Path);
				continue;
			}
			FNiagaraExt_ModuleSchema Schema;
			UNiagaraExternalEditUtilities::GetModuleSchema(Script, Schema, Context);
			Drain(Context, Path);
			Out += FString::Printf(TEXT("=== %s ===\n"), *Script->GetPathName());
			for (const FNiagaraExt_StackInputSchema& Input : Schema.Inputs)
			{
				Out += FString::Printf(TEXT("  in  %s : %s%s  [%s]\n"), *Input.Name.ToString(), *TypeText(Input.Type), Input.bSupportsExpressions ? TEXT(" (expr)") : TEXT(""), *Input.Category.ToString());
			}
			for (const FNiagaraExt_Variable& Output : Schema.Outputs)
			{
				Out += FString::Printf(TEXT("  out %s : %s\n"), *Output.Name.ToString(), *TypeText(Output.Type));
			}
		}
		FFileHelper::SaveStringToFile(Out, *OutFile);
		UE_LOG(LogNMNiagara, Display, TEXT("NMNIAGARA %d module(s) listed in %s"), Paths.Num(), *OutFile);
		return 0;
	}

	if (Mode == TEXT("inspect"))
	{
		FString SystemPath;
		FParse::Value(*Params, TEXT("system="), SystemPath);
		UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, *SystemPath);
		if (!System)
		{
			UE_LOG(LogNMNiagara, Error, TEXT("no system at '%s'"), *SystemPath);
			return 1;
		}
		FNiagaraExternalEditContext Context(System);
		FNiagaraExt_SystemSummary Summary;
		UNiagaraExternalEditUtilities::GetSystemSummary(System, Summary, Context);
		FString Out = FString::Printf(TEXT("%s\n"), *System->GetPathName());
		for (const FNiagaraExt_UserVariable& Variable : Summary.UserVariables)
		{
			Out += FString::Printf(TEXT("user %s : %s = %s\n"), *Variable.Name.ToString(), *TypeText(Variable.Type), *ValueText(Variable.DefaultValue));
		}
		for (const FNiagaraExt_EmitterSummary& Emitter : Summary.Emitters)
		{
			Out += Describe(System, Emitter.EmitterName, Context);
		}
		FFileHelper::SaveStringToFile(Out, *OutFile);
		UE_LOG(LogNMNiagara, Display, TEXT("NMNIAGARA %s listed in %s"), *SystemPath, *OutFile);
		return 0;
	}

	if (Mode == TEXT("build"))
	{
		FString SpecFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../Assets/ue_data/def_jam_particles.json"));
		FParse::Value(*Params, TEXT("spec="), SpecFile);
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *SpecFile))
		{
			UE_LOG(LogNMNiagara, Error, TEXT("no spec at %s"), *SpecFile);
			return 1;
		}
		const FJsonPtr Spec = Parse(Text);
		FString Path;
		const TArray<TSharedPtr<FJsonValue>>* Systems = nullptr;
		if (!Spec || !Spec->TryGetStringField(TEXT("path"), Path) || !Spec->TryGetArrayField(TEXT("systems"), Systems))
		{
			UE_LOG(LogNMNiagara, Error, TEXT("%s is not a spec: { path, systems }"), *SpecFile);
			return 1;
		}
		FString Only;
		FParse::Value(*Params, TEXT("only="), Only);
		int32 Problems = 0, Built = 0, Failed = 0;
		for (const TSharedPtr<FJsonValue>& SystemValue : *Systems)
		{
			const FJsonPtr* SystemSpec = nullptr;
			if (!SystemValue->TryGetObject(SystemSpec))
			{
				continue;
			}
			if (!Only.IsEmpty() && (*SystemSpec)->GetStringField(TEXT("name")) != Only)
			{
				continue;
			}
			if (BuildSystem(Path, *SystemSpec, Problems))
			{
				++Built;
			}
			else
			{
				++Failed;
			}
		}
		UE_LOG(LogNMNiagara, Display, TEXT("NMNIAGARA %d system(s) built, %d failed, %d problem(s), from %s"), Built, Failed, Problems, *SpecFile);
		return Failed > 0 ? 1 : 0;
	}

	UE_LOG(LogNMNiagara, Error, TEXT("usage: -run=NMNiagara -mode=build|dump|module|inspect (NMNiagaraCommandlet.h)"));
	return 1;
}
