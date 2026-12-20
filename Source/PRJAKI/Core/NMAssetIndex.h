// Assets found by name across the folders that hold one kind. Docs/PRJAKI_ContentLayout.md
#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

namespace NMAssetIndex
{
	enum class EKind : uint8
	{
		Montages,     // A_<hex> clip montages
		UI,
		HUD,
		Music,
		Moves,
		Characters,
		Entrances,    // "<Style>/<Name>"
		Num
	};

	PRJAKI_API FSoftObjectPath Find(EKind Kind, FName Name);

	template <class T>
	T* Load(EKind Kind, FName Name)
	{
		const FSoftObjectPath P = Find(Kind, Name);
		return P.IsValid() ? Cast<T>(StaticLoadObject(T::StaticClass(), nullptr, *P.ToString(), nullptr, LOAD_NoWarn)) : nullptr;
	}

	template <class T>
	T* Load(EKind Kind, const FString& Name) { return Load<T>(Kind, FName(*Name)); }

	template <class T>
	T* Load(EKind Kind, const TCHAR* Name) { return Load<T>(Kind, FName(Name)); }

	PRJAKI_API const TMap<FName, FSoftObjectPath>& All(EKind Kind);

	inline FName EntranceKey(const TCHAR* Style, const FString& Name) { return FName(*FString::Printf(TEXT("%s/%s"), Style, *Name)); }

	/** Forget everything (after an import). */
	PRJAKI_API void Reset();
}
