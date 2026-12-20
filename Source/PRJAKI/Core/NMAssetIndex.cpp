#include "Core/NMAssetIndex.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Core/NMPaths.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMAssetIndex, Log, All);

namespace
{
	using NMAssetIndex::EKind;

	struct FKindIndex
	{
		bool bBuilt = false;
		TMap<FName, FSoftObjectPath> Map;
	};
	FKindIndex GIndex[int32(EKind::Num)];

	const TCHAR* KindName(EKind Kind)
	{
		static const TCHAR* const Names[] = { TEXT("clips"), TEXT("menu art"), TEXT("HUD"), TEXT("music"), TEXT("moves"), TEXT("characters"),
			TEXT("entrances") };
		return Names[int32(Kind)];
	}

	void Scan(const FString& Folder, bool bRecursive, TArray<FAssetData>& Out)
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
#if WITH_EDITOR
		if (!FPlatformProperties::RequiresCookedData())
		{
			Registry.ScanPathsSynchronous({ Folder });   // an uncooked boot's scan may be unfinished
		}
#endif
		Registry.GetAssetsByPath(FName(*Folder), Out, bRecursive);
	}

	void Add(EKind Kind, FName Key, const FAssetData& A, TMap<FName, FSoftObjectPath>& Map)
	{
		if (A.IsRedirector())
		{
			return;
		}
		const FSoftObjectPath P = A.GetSoftObjectPath();
		if (const FSoftObjectPath* Old = Map.Find(Key))
		{
			UE_CLOG(*Old != P, LogNMAssetIndex, Error, TEXT("NMASSETS %s: two assets named %s (%s, %s): the first wins"), KindName(Kind),
				*Key.ToString(), *Old->ToString(), *P.ToString());
			return;
		}
		Map.Add(Key, P);
	}

	void AddFolder(EKind Kind, const FString& Folder, bool bRecursive, TMap<FName, FSoftObjectPath>& Map, const TCHAR* NamePrefix = nullptr)
	{
		TArray<FAssetData> Assets;
		Scan(Folder, bRecursive, Assets);
		for (const FAssetData& A : Assets)
		{
			if (!NamePrefix || A.AssetName.ToString().StartsWith(NamePrefix))
			{
				Add(Kind, A.AssetName, A, Map);
			}
		}
	}

	template <class F>
	void ForCharacters(F&& Visit)
	{
		TArray<FAssetData> Assets;
		Scan(NMPaths::Characters, true, Assets);
		const FString Root = FString(NMPaths::Characters) + TEXT("/");
		for (const FAssetData& A : Assets)
		{
			const FString Path = A.PackagePath.ToString();
			if (!Path.StartsWith(Root))
			{
				continue;
			}
			FString Key, Sub;
			const FString Rel = Path.Mid(Root.Len());
			if (!Rel.Split(TEXT("/"), &Key, &Sub))
			{
				Key = Rel;
			}
			Visit(A, Sub);
		}
	}

	void Build(EKind Kind, TMap<FName, FSoftObjectPath>& Map)
	{
		switch (Kind)
		{
		case EKind::Montages:
			for (const TCHAR* Game : NMPaths::Games)
			{
				AddFolder(Kind, FString(Game) + TEXT("/Animation/Montages"), false, Map);
			}
			break;
		case EKind::UI:
			AddFolder(Kind, NMPaths::NoMercyFrontEnd, false, Map);
			AddFolder(Kind, NMPaths::StoryUI, false, Map);
			AddFolder(Kind, NMPaths::VPW2FrontEnd, false, Map);
			AddFolder(Kind, NMPaths::RevengeFrontEnd, false, Map);
			AddFolder(Kind, NMPaths::WM2000FrontEnd, false, Map);
			ForCharacters([&](const FAssetData& A, const FString& Sub) { if (Sub == TEXT("UI")) { Add(Kind, A.AssetName, A, Map); } });
			break;
		case EKind::HUD:
			AddFolder(Kind, NMPaths::NoMercyHUD, false, Map);
			AddFolder(Kind, NMPaths::VPW2HUD, false, Map);
			AddFolder(Kind, NMPaths::RevengeHUD, false, Map);
			AddFolder(Kind, NMPaths::WM2000HUD, false, Map);
			ForCharacters([&](const FAssetData& A, const FString& Sub)
			{
				if (Sub == TEXT("UI") && A.AssetName.ToString().StartsWith(TEXT("name_")))
				{
					Add(Kind, A.AssetName, A, Map);
				}
			});
			break;
		case EKind::Music:
			for (const TCHAR* Game : NMPaths::Games)
			{
				AddFolder(Kind, FString(Game) + TEXT("/Music"), false, Map, TEXT("MUS_"));
			}
			break;
		case EKind::Moves:
			for (const TCHAR* Game : NMPaths::Games)
			{
				AddFolder(Kind, FString(Game) + TEXT("/Moves"), false, Map, TEXT("MD_"));
			}
			break;
		case EKind::Characters:
			ForCharacters([&](const FAssetData& A, const FString& Sub)
			{
				const FString N = A.AssetName.ToString();
				if (Sub.IsEmpty() && (N.StartsWith(TEXT("CH_")) || N.StartsWith(TEXT("MS_"))))
				{
					Add(Kind, A.AssetName, A, Map);
				}
			});
			break;
		case EKind::Entrances:
		{
			for (const TCHAR* Style : NMPaths::EntranceStyles)
			{
				TArray<FAssetData> Assets;
				Scan(NMPaths::EntranceStyleFolder(Style), false, Assets);
				for (const FAssetData& A : Assets)
				{
					Add(Kind, NMAssetIndex::EntranceKey(Style, A.AssetName.ToString()), A, Map);
				}
			}
			ForCharacters([&](const FAssetData& A, const FString& Sub)
			{
				FString Folder, Style;
				if (Sub.Split(TEXT("/"), &Folder, &Style) && Folder == TEXT("Entrances") && !Style.Contains(TEXT("/")))
				{
					Add(Kind, NMAssetIndex::EntranceKey(*Style, A.AssetName.ToString()), A, Map);
				}
			});
			break;
		}
		default:
			break;
		}
		UE_LOG(LogNMAssetIndex, Log, TEXT("NMASSETS %s: %d"), KindName(Kind), Map.Num());
	}

	FKindIndex& Get(EKind Kind)
	{
		FKindIndex& I = GIndex[int32(Kind)];
		if (!I.bBuilt)
		{
			I.bBuilt = true;
			Build(Kind, I.Map);
		}
		return I;
	}
}

FSoftObjectPath NMAssetIndex::Find(EKind Kind, FName Name)
{
	if (Name.IsNone() || Kind >= EKind::Num)
	{
		return FSoftObjectPath();
	}
	const FSoftObjectPath* P = Get(Kind).Map.Find(Name);
	return P ? *P : FSoftObjectPath();
}

const TMap<FName, FSoftObjectPath>& NMAssetIndex::All(EKind Kind)
{
	return Get(Kind).Map;
}

void NMAssetIndex::Reset()
{
	for (FKindIndex& I : GIndex)
	{
		I.bBuilt = false;
		I.Map.Reset();
	}
}
