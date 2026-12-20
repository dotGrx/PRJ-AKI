// The base of the game-data assets, built by import steps and read by the game.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "NMTableAsset.generated.h"

UCLASS(Abstract)
class PRJAKI_API UNMTableAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Moves on whenever one of these assets changes: older copies are out of date. */
	static uint32 Generation() { return GenerationCount; }
	static void Touch() { ++GenerationCount; }

	virtual void PostLoad() override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

protected:
	/** Loaded once and kept resident; null, with one logged error, when missing. */
	static UObject* LoadResident(const TCHAR* ObjectPath, UClass* Class);

private:
	static uint32 GenerationCount;
};

/** A reader's copy, rebuilt when the generation moves on. */
template <class TTables>
struct TNMTableCache
{
	TTables Tables;
	uint32 Made = MAX_uint32;

	template <class TBuild>
	const TTables& Get(TBuild&& Build)
	{
		if (Made != UNMTableAsset::Generation())
		{
			Tables = TTables();
			Build(Tables);
			Made = UNMTableAsset::Generation();
		}
		return Tables;
	}
};
