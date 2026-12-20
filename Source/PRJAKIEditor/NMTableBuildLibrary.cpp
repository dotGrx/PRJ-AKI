#include "NMTableBuildLibrary.h"

#include "Core/NMTableAsset.h"
#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

FString UNMTableBuildLibrary::FillFromJson(UObject* Asset, const FString& Json)
{
	if (!Asset)
	{
		return TEXT("no asset");
	}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		return FString::Printf(TEXT("%s: the JSON does not parse (%s)"), *Asset->GetName(), *Reader->GetErrorMessage());
	}
	UClass* Class = Asset->GetClass();
	TArray<FString> Problems;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& It : Root->Values)
	{
		if (!It.Key.StartsWith(TEXT("_")) && !FindFProperty<FProperty>(Class, *It.Key))
		{
			Problems.Add(FString::Printf(TEXT("%s has no property %s"), *Class->GetName(), *It.Key));
		}
	}
	// A renamed key must not leave an old value in place.
	for (TFieldIterator<FProperty> P(Class, EFieldIteratorFlags::ExcludeSuper); P; ++P)
	{
		if (P->HasAnyPropertyFlags(CPF_Edit) && !Root->HasField(P->GetName()))
		{
			Problems.Add(FString::Printf(TEXT("the JSON leaves out %s"), *P->GetName()));
		}
	}
	if (Problems.Num() > 0)
	{
		return FString::Printf(TEXT("%s: %s"), *Asset->GetName(), *FString::Join(Problems, TEXT("; ")));
	}
	Asset->Modify();
	FText Fail;
	if (!FJsonObjectConverter::JsonObjectToUStruct(Root.ToSharedRef(), Class, Asset, 0, 0, false, &Fail))
	{
		return FString::Printf(TEXT("%s: %s"), *Asset->GetName(), *Fail.ToString());
	}
	Asset->PostEditChange();
	Asset->MarkPackageDirty();
	UNMTableAsset::Touch();
	return FString::Printf(TEXT("OK %s: %d properties"), *Asset->GetName(), Root->Values.Num());
}
