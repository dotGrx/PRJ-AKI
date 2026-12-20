
#include "NMStoryRaw.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace NMStoryRaw
{
	namespace
	{
		bool bLoaded = false, bOk = false;
		TMap<int32, int32> FirstRow;
		TMap<int32, TArray<uint8>> RowBytes;
		TMap<int32, uint32> Words;

		TArray<uint8> Bytes(const FString& Hex)
		{
			TArray<FString> Parts;
			Hex.ParseIntoArray(Parts, TEXT(" "));
			TArray<uint8> Out;
			for (const FString& P : Parts)
			{
				Out.Add(uint8(FParse::HexNumber(*P)));
			}
			return Out;
		}
	}

	bool Load()
	{
		if (bLoaded)
		{
			return bOk;
		}
		bLoaded = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../Assets/ue_data/nm_championship_raw.json"));
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			return false;
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>>& C : Root->GetObjectField(TEXT("chapters"))->Values)
		{
			const TArray<uint8> B = Bytes(C.Value->AsString());
			if (B.Num() >= 10)
			{
				FirstRow.Add(FCString::Atoi(*C.Key), B[8] << 8 | B[9]);
			}
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>>& R : Root->GetObjectField(TEXT("branch_rows"))->Values)
		{
			RowBytes.Add(FCString::Atoi(*R.Key), Bytes(R.Value->AsString()));
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>>& W : Root->GetObjectField(TEXT("condition_words"))->Values)
		{
			Words.Add(FCString::Atoi(*W.Key), uint32(int64(W.Value->AsNumber())));
		}
		bOk = FirstRow.Num() > 0 && RowBytes.Num() > 0;
		return bOk;
	}

	TArray<int32> RowsOf(int32 Chapter)
	{
		TArray<int32> Out;
		const int32* F = Load() ? FirstRow.Find(Chapter) : nullptr;
		for (int32 R = F ? *F : -1; F && RowBytes.Contains(R); ++R)
		{
			Out.Add(R);
			if (RowBytes[R][0] == 0)
			{
				break;   // Condition index 0: the default row ends the list.
			}
		}
		return Out;
	}

	int32 RowOf(int32 Chapter, int32 OutcomeIndex)
	{
		const TArray<int32> Rows = RowsOf(Chapter);
		return Rows.IsValidIndex(OutcomeIndex) ? Rows[OutcomeIndex] : -1;
	}

	uint32 WordOfRow(int32 Row, bool* bOutDefault)
	{
		const TArray<uint8>* B = Load() ? RowBytes.Find(Row) : nullptr;
		if (bOutDefault)
		{
			*bOutDefault = B && (*B)[0] == 0;
		}
		const uint32* W = B ? Words.Find((*B)[0]) : nullptr;
		return W ? *W : 0;
	}
}
