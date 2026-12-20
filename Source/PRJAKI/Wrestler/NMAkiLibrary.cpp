#include "Wrestler/NMAkiLibrary.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/SkeletalMesh.h"
#include "JsonObjectConverter.h"
#include "Misc/FileHelper.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMAki, Log, All);

int32 UNMAkiLibrary::FillParts(const FString& Folder)
{
	IAssetRegistry& Reg = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Reg.ScanPathsSynchronous({Folder}, true);
	TArray<FAssetData> Found;
	Reg.GetAssetsByPath(FName(*Folder), Found, true);
	TMap<int32, TSoftObjectPtr<USkeletalMesh>> NewParts;
	for (const FAssetData& A : Found)
	{
		if (A.AssetClassPath != USkeletalMesh::StaticClass()->GetClassPathName())
		{
			continue;
		}
		// AKI_<model hex>_s<slot>
		const FString Name = A.AssetName.ToString();
		TArray<FString> Bits;
		Name.ParseIntoArray(Bits, TEXT("_"));
		if (Bits.Num() != 3 || Bits[0] != TEXT("AKI") || !Bits[2].StartsWith(TEXT("s")))
		{
			continue;
		}
		const int32 Model = FParse::HexNumber(*Bits[1]);
		const int32 Slot = FCString::Atoi(*Bits[2].Mid(1));
		NewParts.Add(PartKey(Model, Slot), TSoftObjectPtr<USkeletalMesh>(A.GetSoftObjectPath()));
	}
	Modify();
	Parts = MoveTemp(NewParts);
	UE_LOG(LogNMAki, Log, TEXT("NMAKI %s: %d parts under %s"), *GetName(), Parts.Num(), *Folder);
	return Parts.Num();
}

TArray<USkeletalMesh*> UNMAkiLibrary::AllowCPUAccessOnParts()
{
	TArray<USkeletalMesh*> Changed;
	for (const TPair<int32, TSoftObjectPtr<USkeletalMesh>>& P : Parts)
	{
		USkeletalMesh* M = P.Value.LoadSynchronous();
		FSkeletalMeshLODInfo* Info = M ? M->GetLODInfo(0) : nullptr;
		if (Info && !Info->bAllowCPUAccess)
		{
			M->Modify();
			Info->bAllowCPUAccess = true;
			Changed.Add(M);
		}
	}
	return Changed;
}

bool UNMAkiLibrary::ImportTables(const FString& TablesJsonPath, const FString& FilesBinPath)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *TablesJsonPath))
	{
		UE_LOG(LogNMAki, Error, TEXT("NMAKI no tables at %s"), *TablesJsonPath);
		return false;
	}
	FNMAkiTables NewTables;
	if (!FJsonObjectConverter::JsonObjectStringToUStruct(Json, &NewTables, 0, 0))
	{
		UE_LOG(LogNMAki, Error, TEXT("NMAKI %s doesn't fit FNMAkiTables"), *TablesJsonPath);
		return false;
	}
	TArray<uint8> Bin;
	if (!FFileHelper::LoadFileToArray(Bin, *FilesBinPath) || Bin.Num() < 8 || FMemory::Memcmp(Bin.GetData(), "NMAK", 4) != 0)
	{
		UE_LOG(LogNMAki, Error, TEXT("NMAKI no files at %s"), *FilesBinPath);
		return false;
	}
	TMap<int32, FNMAkiFile> NewFiles;
	const int32 Count = Bin[4] | (Bin[5] << 8) | (Bin[6] << 16) | (Bin[7] << 24);
	int32 O = 8;
	for (int32 I = 0; I < Count; ++I)
	{
		if (O + 6 > Bin.Num())
		{
			UE_LOG(LogNMAki, Error, TEXT("NMAKI %s ends early at file %d of %d"), *FilesBinPath, I, Count);
			return false;
		}
		const int32 Id = Bin[O] | (Bin[O + 1] << 8);
		const int32 Len = Bin[O + 2] | (Bin[O + 3] << 8) | (Bin[O + 4] << 16) | (Bin[O + 5] << 24);
		O += 6;
		if (O + Len > Bin.Num())
		{
			UE_LOG(LogNMAki, Error, TEXT("NMAKI %s: file %04X runs past the end"), *FilesBinPath, Id);
			return false;
		}
		NewFiles.Add(Id).Bytes = TArray<uint8>(Bin.GetData() + O, Len);
		O += Len;
	}
	Modify();
	Tables = MoveTemp(NewTables);
	Files = MoveTemp(NewFiles);
	UE_LOG(LogNMAki, Log, TEXT("NMAKI %s: %d record fields, %d body types, %d trunks, %d upper, %d items, %d headpieces, %d files"),
		*GetName(), Tables.RecordFields.Num(), Tables.BodyTypes.Num(), Tables.Trunks.Num(), Tables.Uppers.Num(), Tables.Items.Num(),
		Tables.Headpieces.Num(), Files.Num());
	return true;
}
