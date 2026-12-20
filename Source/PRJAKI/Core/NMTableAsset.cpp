#include "Core/NMTableAsset.h"

#include "UObject/GCObject.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMTables, Log, All);

uint32 UNMTableAsset::GenerationCount = 0;

namespace
{
	struct FNMResidentTables : public FGCObject
	{
		TMap<FString, TObjectPtr<UObject>> Loaded;
		TSet<FString> Missing;

		virtual void AddReferencedObjects(FReferenceCollector& Collector) override
		{
			for (TPair<FString, TObjectPtr<UObject>>& It : Loaded)
			{
				Collector.AddReferencedObject(It.Value);
			}
		}
		virtual FString GetReferencerName() const override { return TEXT("NMResidentTables"); }
	};

	FNMResidentTables& Resident()
	{
		static FNMResidentTables R;
		return R;
	}
}

void UNMTableAsset::PostLoad()
{
	Super::PostLoad();
	++GenerationCount;
}

#if WITH_EDITOR
void UNMTableAsset::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	++GenerationCount;
}
#endif

UObject* UNMTableAsset::LoadResident(const TCHAR* ObjectPath, UClass* Class)
{
	FNMResidentTables& R = Resident();
	const FString Key(ObjectPath);
	if (TObjectPtr<UObject>* Found = R.Loaded.Find(Key))
	{
		if (*Found && IsValid(*Found))
		{
			return *Found;
		}
		R.Loaded.Remove(Key);
	}
	// a missing one is looked for in memory, not on disk every update
	UObject* O = R.Missing.Contains(Key) ? StaticFindObject(Class, nullptr, ObjectPath) : StaticLoadObject(Class, nullptr, ObjectPath, nullptr, LOAD_NoWarn);
	if (!O)
	{
		if (!R.Missing.Contains(Key))
		{
			R.Missing.Add(Key);
			UE_LOG(LogNMTables, Error, TEXT("NMTABLES no %s (%s): run its import step (Docs/PRJAKI_ContentLayout.md \"Game data assets\")"), ObjectPath, *Class->GetName());
		}
		return nullptr;
	}
	R.Missing.Remove(Key);
	R.Loaded.Add(Key, O);
	return O;
}
