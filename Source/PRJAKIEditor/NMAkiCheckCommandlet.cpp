
#include "NMAkiCheckCommandlet.h"

#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Misc/SecureHash.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Core/NMData.h"
#include "Wrestler/NMAkiBodies.h"
#include "Wrestler/NMAkiBuilder.h"
#include "Wrestler/NMAkiLibrary.h"
#include "Wrestler/NMAkiVpw2Builder.h"
#include "Wrestler/NMAkiRevengeBuilder.h"
#include "Wrestler/NMAkiWm2kBuilder.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMAkiCheck, Log, All);

UNMAkiCheckCommandlet::UNMAkiCheckCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UNMAkiCheckCommandlet::Main(const FString& Params)
{
	const bool bVpw2Lib = FParse::Param(*Params, TEXT("vpw2"));
	const bool bRevengeLib = FParse::Param(*Params, TEXT("revenge"));
	const bool bWm2kLib = FParse::Param(*Params, TEXT("wm2000"));
	FString LibPath = FPackageName::ObjectPathToPackageName(FString(bWm2kLib ? NMPaths::AkiLibraryWM2000 : bRevengeLib ? NMPaths::AkiLibraryRevenge
		: bVpw2Lib ? NMPaths::AkiLibraryVPW2 : NMPaths::AkiLibrary));
	FString CasesPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / (bWm2kLib ? TEXT("../Assets/AKI/WM2000/aki_wm2000_cases.json")
		: bRevengeLib ? TEXT("../Assets/AKI/Revenge/aki_rv_cases.json")
		: bVpw2Lib ? TEXT("../Assets/AKI/VPW2/aki_vpw2_cases.json") : TEXT("../Assets/AKI/NM/aki_nm_cases.json")));
	int32 Assemble = 8;
	FParse::Value(*Params, TEXT("library="), LibPath);
	FParse::Value(*Params, TEXT("cases="), CasesPath);
	FParse::Value(*Params, TEXT("assemble="), Assemble);
	// -tables=<library_ue.json> -files=<files.bin>: a transient library from the exporter's files; nothing is assembled.
	FString TablesJson, FilesBin;
	UNMAkiLibrary* Lib = nullptr;
	if (FParse::Value(*Params, TEXT("tables="), TablesJson) && FParse::Value(*Params, TEXT("files="), FilesBin))
	{
		Lib = NewObject<UNMAkiLibrary>(GetTransientPackage(), TEXT("AKI_Transient"));
		if (!Lib->ImportTables(TablesJson, FilesBin))
		{
			return 1;
		}
		Assemble = 0;
	}
	else
	{
		Lib = LoadObject<UNMAkiLibrary>(nullptr, *LibPath);
	}
	if (!Lib)
	{
		UE_LOG(LogNMAkiCheck, Error, TEXT("NMAKICHECK no library %s (PRJAKI_ONLY=akiparts)"), *LibPath);
		return 1;
	}
	if (Lib->Tables.IsVPW2())
	{
		return CheckVpw2(*Lib, CasesPath, Assemble, Params);
	}
	if (Lib->Tables.IsRevenge())
	{
		return CheckRevenge(*Lib, CasesPath, Assemble, Params);
	}
	if (Lib->Tables.IsWm2k())
	{
		return CheckWm2k(*Lib, CasesPath, Assemble, Params);
	}
	FString Json;
	TArray<TSharedPtr<FJsonValue>> Cases;
	if (!FFileHelper::LoadFileToString(Json, *CasesPath) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Cases))
	{
		UE_LOG(LogNMAkiCheck, Error, TEXT("NMAKICHECK no cases at %s"), *CasesPath);
		return 1;
	}
	FNMAkiBuilder Builder(*Lib);
	int32 DescBad = 0, ImgBad = 0, RawBad = 0, FinalBad = 0, ColBad = 0, BuildBad = 0, Nodes = 0, Texels = 0;
	TArray<FString> First;
	auto Note = [&First](const FString& S)
	{
		if (First.Num() < 12)
		{
			First.Add(S);
		}
	};
	for (const TSharedPtr<FJsonValue>& V : Cases)
	{
		const TSharedPtr<FJsonObject> C = V->AsObject();
		const FString Name = C->GetStringField(TEXT("name"));
		const bool bRing = C->GetBoolField(TEXT("ring"));
		TArray<uint8> Rec, Want;
		Rec.SetNumZeroed(0x3F);
		HexToBytes(C->GetStringField(TEXT("record")), Rec.GetData());
		Want.SetNumZeroed(0x270);
		HexToBytes(C->GetStringField(TEXT("descriptor")), Want.GetData());
		FNMAkiBuild B;
		FString Err;
		if (!Builder.Build(Rec.GetData(), bRing, B, &Err))
		{
			++BuildBad;
			Note(FString::Printf(TEXT("%s: build refused (%s)"), *Name, *Err));
			continue;
		}
		const TArray<uint8> Got = B.ToDescriptor(Lib->Tables);
		if (Got != Want)
		{
			++DescBad;
			int32 At = 0;
			while (At < 0x270 && Got[At] == Want[At])
			{
				++At;
			}
			Note(FString::Printf(TEXT("%s%s: descriptor differs at +0x%X (want %02X, got %02X)"), *Name, bRing ? TEXT(" ring") : TEXT(""), At, Want[At], Got[At]));
			continue;
		}
		TArray<FNMAkiNode> Composed;
		Builder.Compose(B, Composed);
		const TSharedPtr<FJsonObject> WantNodes = C->GetObjectField(TEXT("nodes"));
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : WantNodes->Values)
		{
			const int32 Slot = FCString::Atoi(*P.Key);
			const TSharedPtr<FJsonObject> W = P.Value->AsObject();
			const FNMAkiNode& N = Composed[Slot];
			++Nodes;
			FMD5 Md5;
			Md5.Update(N.Image.GetData(), N.Image.Num());
			uint8 Digest[16];
			Md5.Final(Digest);
			if (BytesToHex(Digest, 16).ToLower() != W->GetStringField(TEXT("img_md5")) || N.W != W->GetIntegerField(TEXT("w")) || N.H != W->GetIntegerField(TEXT("h")))
			{
				++ImgBad;
				Note(FString::Printf(TEXT("%s slot %d: image differs"), *Name, Slot));
			}
			else
			{
				Texels += N.W * N.H;
			}
			TArray<uint8> RawW, FinalW;
			FBase64::Decode(W->GetStringField(TEXT("raw")), RawW);
			FBase64::Decode(W->GetStringField(TEXT("final")), FinalW);
			int32 RawDiff = 0, FinalDiff = 0;
			for (int32 I = 0; I < 256; ++I)
			{
				const uint16 R = uint16((RawW[2 * I] << 8) | RawW[2 * I + 1]);
				const uint16 F = uint16((FinalW[2 * I] << 8) | FinalW[2 * I + 1]);
				RawDiff += (N.bValid[I] ? N.Raw[I] : 0) != R ? 1 : 0;
				FinalDiff += (N.bValid[I] ? N.Pal[I] : 0) != F ? 1 : 0;
			}
			if (RawDiff)
			{
				++RawBad;
				Note(FString::Printf(TEXT("%s slot %d: %d raw palette entries differ"), *Name, Slot, RawDiff));
			}
			if (FinalDiff)
			{
				++FinalBad;
				Note(FString::Printf(TEXT("%s slot %d: %d final palette entries differ"), *Name, Slot, FinalDiff));
			}
			const TSharedPtr<FJsonObject> WR = W->GetObjectField(TEXT("recolour"));
			bool bCol = WR->Values.Num() == N.Recolour.Num();
			for (const TPair<FString, TSharedPtr<FJsonValue>>& RP : WR->Values)
			{
				const TArray<TSharedPtr<FJsonValue>>& AB = RP.Value->AsArray();
				const FIntPoint* Mine = N.Recolour.Find(FCString::Atoi(*RP.Key));
				bCol &= Mine && Mine->X == int32(AB[0]->AsNumber()) && Mine->Y == int32(AB[1]->AsNumber());
			}
			if (!bCol)
			{
				++ColBad;
				Note(FString::Printf(TEXT("%s slot %d: window colours differ"), *Name, Slot));
			}
		}
	}
	UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK %d cases: %d refused, %d descriptors differ; %d part textures (%d texels exact): %d images, %d raw palettes, %d final palettes, %d window colour sets differ"),
		Cases.Num(), BuildBad, DescBad, Nodes, Texels, ImgBad, RawBad, FinalBad, ColBad);
	for (const FString& S : First)
	{
		UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK   %s"), *S);
	}

	int32 BodiesBad = 0;
	UNMAkiBodies* Bodies = UNMAkiBodies::Get();
	for (int32 I = 0; Bodies && I < FMath::Min(Assemble, Cases.Num()); ++I)
	{
		const TSharedPtr<FJsonObject> C = Cases[I]->AsObject();
		TArray<uint8> Rec;
		Rec.SetNumZeroed(0x3F);
		HexToBytes(C->GetStringField(TEXT("record")), Rec.GetData());
		const double T0 = FPlatformTime::Seconds();
		USkeletalMesh* Mesh = Bodies->BodyFromRecord(Lib, Rec, C->GetBoolField(TEXT("ring")));
		const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		if (!Mesh || !Mesh->GetResourceForRendering() || Mesh->GetResourceForRendering()->LODRenderData.Num() == 0)
		{
			++BodiesBad;
			UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK body %s: NOT ASSEMBLED"), *C->GetStringField(TEXT("name")));
			continue;
		}
		const FSkeletalMeshLODRenderData& LOD = Mesh->GetResourceForRendering()->LODRenderData[0];
		int32 Dressed = 0;
		for (const FSkeletalMaterial& M : Mesh->GetMaterials())
		{
			Dressed += M.MaterialInterface && M.MaterialInterface->IsA<UMaterialInstanceDynamic>() ? 1 : 0;
		}
		UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK body %s%s: %d sections (%d dressed), %d verts, %d bones, bounds %s, %.1f ms"),
			*C->GetStringField(TEXT("name")), C->GetBoolField(TEXT("ring")) ? TEXT(" ring") : TEXT(""), LOD.RenderSections.Num(), Dressed,
			LOD.GetNumVertices(), Mesh->GetRefSkeleton().GetNum(), *Mesh->GetBounds().BoxExtent.ToString(), Ms);
	}
	const int32 CompareBad = CompareBodies(Lib, Params);
	// -roster: every roster Type assembled as the boot preload does.
	int32 RosterBad = 0;
	if (FParse::Param(*Params, TEXT("roster")) && Bodies)
	{
		const UNMRosterData* Roster = UNMRosterData::Get();
		int32 Wrestlers = 0, WithLook = 0, Modular = 0, Built = 0;
		const double T0 = FPlatformTime::Seconds();
		for (const TSoftObjectPtr<UNMWrestlerData>& Soft : Roster ? Roster->Wrestlers : TArray<TSoftObjectPtr<UNMWrestlerData>>())
		{
			const UNMWrestlerData* W = Soft.LoadSynchronous();
			if (!W)
			{
				continue;
			}
			++Wrestlers;
			const FNMWrestlerRow& R = W->Attributes;
			for (int32 C = 0; C < R.Costumes.Num(); ++C)
			{
				if (!R.Costumes[C].Appearance.IsSet())
				{
					continue;
				}
				++WithLook;
				Modular += R.IsModular(C) ? 1 : 0;
				for (const bool bRing : {false, true})
				{
					if (Bodies->Body(R.Costumes[C].Appearance, bRing))
					{
						++Built;
					}
					else
					{
						++RosterBad;
						UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK roster %s Type %d%s: NOT ASSEMBLED"), *R.DisplayName, C + 1, bRing ? TEXT(" ring") : TEXT(""));
					}
				}
			}
		}
		UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK roster: %d wrestlers, %d Types with an appearance (%d assembled by default), %d bodies built in %.1f s, %d distinct kept"),
			Wrestlers, WithLook, Modular, Built, FPlatformTime::Seconds() - T0, Bodies->Num());
	}
	const bool bOk = !BuildBad && !DescBad && !ImgBad && !RawBad && !FinalBad && !ColBad && !BodiesBad && !CompareBad && !RosterBad;
	UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK %s"), bOk ? TEXT("OK") : TEXT("DIFFERENCES"));
	return bOk ? 0 : 1;
}

int32 UNMAkiCheckCommandlet::CompareBodies(UNMAkiLibrary* Lib, const FString& Params)
{
	// -compare=<mesh path>|<record hex>|<ring 0/1>: an assembled body against a whole one, section by section, as sets of vertices.
	int32 CompareBad = 0;
	UNMAkiBodies* Bodies = UNMAkiBodies::Get();
	FString CompareAll;
	TArray<FString> Items;
	if (FParse::Value(*Params, TEXT("compare="), CompareAll, false))
	{
		CompareAll.ParseIntoArray(Items, TEXT(";"));
	}
	for (const FString& Compare : Items)
	{
		TArray<FString> Bits;
		Compare.ParseIntoArray(Bits, TEXT("|"));
		USkeletalMesh* Whole = Bits.Num() == 3 ? LoadObject<USkeletalMesh>(nullptr, *Bits[0]) : nullptr;
		TArray<uint8> Rec;
		Rec.SetNumZeroed(0x3F);
		if (Bits.Num() == 3)
		{
			HexToBytes(Bits[1], Rec.GetData());
		}
		USkeletalMesh* Built = Whole && Bodies ? Bodies->BodyFromRecord(Lib, Rec, Bits[2] == TEXT("1")) : nullptr;
		if (!Whole || !Built)
		{
			UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK compare: no %s"), Whole ? TEXT("assembled body") : TEXT("whole mesh"));
			++CompareBad;
		}
		else
		{
			auto Sections = [](USkeletalMesh* M)
			{
				TMap<FString, TArray<FString>> Out;
				const FSkeletalMeshLODRenderData& L = M->GetResourceForRendering()->LODRenderData[0];
				const FReferenceSkeleton& Ref = M->GetRefSkeleton();
				for (const FSkelMeshRenderSection& S : L.RenderSections)
				{
					const FString Slot = M->GetMaterials()[S.MaterialIndex].MaterialSlotName.ToString().Left(6);
					TArray<FString>& V = Out.FindOrAdd(Slot);
					for (uint32 I = 0; I < S.NumVertices; ++I)
					{
						const uint32 Vi = S.BaseVertexIndex + I;
						const FVector3f P = L.StaticVertexBuffers.PositionVertexBuffer.VertexPosition(Vi);
						const FVector2f UV = L.StaticVertexBuffers.StaticMeshVertexBuffer.GetVertexUV(Vi, 0);
						int32 Best = 0, BestW = -1;
						for (int32 Inf = 0; Inf < int32(L.SkinWeightVertexBuffer.GetMaxBoneInfluences()); ++Inf)
						{
							const int32 W = L.SkinWeightVertexBuffer.GetBoneWeight(Vi, Inf);
							if (W > BestW)
							{
								BestW = W;
								Best = S.BoneMap[L.SkinWeightVertexBuffer.GetBoneIndex(Vi, Inf)];
							}
						}
						// Rounded, so a float a hair either side of 0 is the same place.
						V.Add(FString::Printf(TEXT("%d %d %d %d %d %s"), FMath::RoundToInt(P.X * 100.f), FMath::RoundToInt(P.Y * 100.f), FMath::RoundToInt(P.Z * 100.f),
							FMath::RoundToInt(UV.X * 10000.f), FMath::RoundToInt(UV.Y * 10000.f), *Ref.GetBoneName(Best).ToString()));
					}
					V.Sort();
				}
				return Out;
			};
			const TMap<FString, TArray<FString>> A = Sections(Whole), B = Sections(Built);
			int32 Same = 0;
			// Compared as sets: the engine's build welds duplicate vertices its own way, so counts may differ with the same vertices.
			for (const TPair<FString, TArray<FString>>& P : A)
			{
				const TArray<FString>* Q = B.Find(P.Key);
				const TSet<FString> SA(P.Value);
				const TSet<FString> SB = Q ? TSet<FString>(*Q) : TSet<FString>();
				const TSet<FString> OnlyA = SA.Difference(SB), OnlyB = SB.Difference(SA);
				if (Q && OnlyA.Num() == 0 && OnlyB.Num() == 0)
				{
					++Same;
					continue;
				}
				++CompareBad;
				UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK compare %s: %s (%d distinct vertices, assembled %d)"), *P.Key,
					Q ? TEXT("DIFFERS") : TEXT("MISSING in the assembled body"), SA.Num(), SB.Num());
				int32 Shown = 0;
				for (const FString& S : OnlyA)
				{
					if (Shown++ < 4)
					{
						UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK     whole only:     %s"), *S);
					}
				}
				Shown = 0;
				for (const FString& S : OnlyB)
				{
					if (Shown++ < 4)
					{
						UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK     assembled only: %s"), *S);
					}
				}
			}
			for (const TPair<FString, TArray<FString>>& P : B)
			{
				if (!A.Contains(P.Key))
				{
					++CompareBad;
					UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK compare %s: only in the assembled body (%d vertices)"), *P.Key, P.Value.Num());
				}
			}
			UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK compare %s: %d of %d sections identical"), *Whole->GetName(), Same, A.Num());
		}
	}
	return CompareBad;
}

static void DiffNode(const FNMAkiNode& N, const TSharedPtr<FJsonObject>& W, int32& OutImg, int32& OutRaw, int32& OutFinal, int32& OutCol, int32& OutRamp)
{
	FMD5 Md5;
	Md5.Update(N.Image.GetData(), N.Image.Num());
	uint8 Digest[16];
	Md5.Final(Digest);
	OutImg = (BytesToHex(Digest, 16).ToLower() != W->GetStringField(TEXT("img_md5")) || N.W != W->GetIntegerField(TEXT("w")) || N.H != W->GetIntegerField(TEXT("h"))) ? 1 : 0;
	TArray<uint8> RawW, FinalW;
	FBase64::Decode(W->GetStringField(TEXT("raw")), RawW);
	FBase64::Decode(W->GetStringField(TEXT("final")), FinalW);
	OutRaw = OutFinal = 0;
	for (int32 I = 0; I < 256 && 2 * I + 1 < RawW.Num() && 2 * I + 1 < FinalW.Num(); ++I)
	{
		const uint16 R = uint16((RawW[2 * I] << 8) | RawW[2 * I + 1]);
		const uint16 F = uint16((FinalW[2 * I] << 8) | FinalW[2 * I + 1]);
		OutRaw += (N.bValid[I] ? N.Raw[I] : 0) != R ? 1 : 0;
		OutFinal += (N.bValid[I] ? N.Pal[I] : 0) != F ? 1 : 0;
	}
	const TSharedPtr<FJsonObject>* WR = nullptr;
	bool bCol = true;
	if (W->TryGetObjectField(TEXT("recolour"), WR))
	{
		bCol = (*WR)->Values.Num() == N.Recolour.Num();
		for (const TPair<FString, TSharedPtr<FJsonValue>>& RP : (*WR)->Values)
		{
			const TArray<TSharedPtr<FJsonValue>>& AB = RP.Value->AsArray();
			const FIntPoint* Mine = N.Recolour.Find(FCString::Atoi(*RP.Key));
			bCol &= Mine && AB.Num() >= 2 && Mine->X == int32(AB[0]->AsNumber()) && Mine->Y == int32(AB[1]->AsNumber());
		}
	}
	OutCol = bCol ? 0 : 1;
	const TSharedPtr<FJsonObject>* RR = nullptr;
	bool bRamp = true;
	if (W->TryGetObjectField(TEXT("ramp_rows"), RR))
	{
		bRamp = (*RR)->Values.Num() == N.RampRows.Num();
		for (const TPair<FString, TSharedPtr<FJsonValue>>& RP : (*RR)->Values)
		{
			const int32* Mine = N.RampRows.Find(FCString::Atoi(*RP.Key));
			bRamp &= Mine && *Mine == int32(RP.Value->AsNumber());
		}
	}
	else
	{
		bRamp = N.RampRows.Num() == 0;
	}
	OutRamp = bRamp ? 0 : 1;
}

int32 UNMAkiCheckCommandlet::CheckVpw2(UNMAkiLibrary& Lib, const FString& CasesPath, int32 Assemble, const FString& Params)
{
	FString Json;
	TArray<TSharedPtr<FJsonValue>> Cases;
	if (!FFileHelper::LoadFileToString(Json, *CasesPath) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Cases))
	{
		UE_LOG(LogNMAkiCheck, Error, TEXT("NMAKICHECK no cases at %s"), *CasesPath);
		return 1;
	}
	FNMAkiVpw2Builder Builder(Lib);
	int32 DescBad = 0, ImgBad = 0, RawBad = 0, FinalBad = 0, ColBad = 0, RampBad = 0, BuildBad = 0, BloodBad = 0, Nodes = 0, BloodNodes = 0;
	int64 Texels = 0;
	TArray<FString> First;
	auto Note = [&First](const FString& S)
	{
		if (First.Num() < 16)
		{
			First.Add(S);
		}
	};
	for (const TSharedPtr<FJsonValue>& Val : Cases)
	{
		const TSharedPtr<FJsonObject> C = Val->AsObject();
		const FString Name = C->GetStringField(TEXT("name"));
		const bool bRing = C->GetBoolField(TEXT("ring"));
		const FString Hex = C->GetStringField(TEXT("record"));
		TArray<uint8> Rec, Want;
		Rec.SetNumZeroed(FMath::Max(Hex.Len() / 2, 0x3F));
		HexToBytes(Hex, Rec.GetData());
		Want.SetNumZeroed(0x270);
		HexToBytes(C->GetStringField(TEXT("descriptor")), Want.GetData());
		FNMAkiVpw2Build B;
		FString Err;
		if (!Builder.Build(Rec.GetData(), Hex.Len() / 2, bRing, B, &Err))
		{
			++BuildBad;
			Note(FString::Printf(TEXT("%s: build refused (%s)"), *Name, *Err));
			continue;
		}
		const TArray<uint8> Got = B.ToDescriptor(Lib.Tables);
		if (Got != Want)
		{
			++DescBad;
			int32 At = 0;
			while (At < 0x270 && Got[At] == Want[At])
			{
				++At;
			}
			Note(FString::Printf(TEXT("%s%s: descriptor differs at +0x%X (want %02X, got %02X)"), *Name, bRing ? TEXT(" ring") : TEXT(""), At, Want[At], Got[At]));
			continue;
		}
		TArray<FNMAkiNode> Composed;
		if (!Builder.Compose(B, Composed, &Err))
		{
			++BuildBad;
			Note(FString::Printf(TEXT("%s%s: compose refused (%s)"), *Name, bRing ? TEXT(" ring") : TEXT(""), *Err));
			continue;
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : C->GetObjectField(TEXT("nodes"))->Values)
		{
			const int32 Slot = FCString::Atoi(*P.Key);
			if (!Composed.IsValidIndex(Slot))
			{
				++ImgBad;
				continue;
			}
			const FNMAkiNode& N = Composed[Slot];
			++Nodes;
			int32 I, R, F, Co, Ra;
			DiffNode(N, P.Value->AsObject(), I, R, F, Co, Ra);
			ImgBad += I;
			RawBad += R ? 1 : 0;
			FinalBad += F ? 1 : 0;
			ColBad += Co;
			RampBad += Ra;
			Texels += I ? 0 : N.W * N.H;
			if (I || R || F || Co || Ra)
			{
				Note(FString::Printf(TEXT("%s%s slot %d:%s%s%s%s%s"), *Name, bRing ? TEXT(" ring") : TEXT(""), Slot, I ? TEXT(" image") : TEXT(""),
					R ? *FString::Printf(TEXT(" %d raw"), R) : TEXT(""), F ? *FString::Printf(TEXT(" %d final"), F) : TEXT(""), Co ? TEXT(" window colours") : TEXT(""),
					Ra ? TEXT(" ramp rows") : TEXT("")));
			}
		}
		const TSharedPtr<FJsonObject>* BloodW = nullptr;
		if (C->TryGetObjectField(TEXT("blood"), BloodW))
		{
			TArray<FNMAkiNode> Bled = Composed;
			Builder.Bleed(Bled);
			for (const TPair<FString, TSharedPtr<FJsonValue>>& P : (*BloodW)->Values)
			{
				const int32 Slot = FCString::Atoi(*P.Key);
				if (!Bled.IsValidIndex(Slot))
				{
					++BloodBad;
					continue;
				}
				++BloodNodes;
				int32 I, R, F, Co, Ra;
				DiffNode(Bled[Slot], P.Value->AsObject(), I, R, F, Co, Ra);
				if (I || R || F || Co)
				{
					++BloodBad;
					Note(FString::Printf(TEXT("%s%s blood slot %d:%s%s%s"), *Name, bRing ? TEXT(" ring") : TEXT(""), Slot, I ? TEXT(" image") : TEXT(""),
						R ? TEXT(" raw") : TEXT(""), F ? TEXT(" final") : TEXT("")));
				}
			}
		}
	}
	UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK VPW2 %d cases: %d refused, %d descriptors differ; %d part textures (%lld texels exact): %d images, %d raw palettes, %d final palettes, %d window colour sets, %d ramp row sets differ; blood on %d nodes, %d differ"),
		Cases.Num(), BuildBad, DescBad, Nodes, Texels, ImgBad, RawBad, FinalBad, ColBad, RampBad, BloodNodes, BloodBad);
	for (const FString& S : First)
	{
		UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK   %s"), *S);
	}

	int32 BodiesBad = 0;
	UNMAkiBodies* Bodies = UNMAkiBodies::Get();
	for (int32 I = 0; Bodies && I < FMath::Min(Assemble, Cases.Num()); ++I)
	{
		const TSharedPtr<FJsonObject> C = Cases[I]->AsObject();
		TArray<uint8> Rec;
		Rec.SetNumZeroed(0x3F);
		HexToBytes(C->GetStringField(TEXT("record")), Rec.GetData());
		const double T0 = FPlatformTime::Seconds();
		USkeletalMesh* Mesh = Bodies->BodyFromRecord(&Lib, Rec, C->GetBoolField(TEXT("ring")));
		const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		if (!Mesh || !Mesh->GetResourceForRendering() || Mesh->GetResourceForRendering()->LODRenderData.Num() == 0)
		{
			++BodiesBad;
			UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK body %s: NOT ASSEMBLED"), *C->GetStringField(TEXT("name")));
			continue;
		}
		const FSkeletalMeshLODRenderData& LOD = Mesh->GetResourceForRendering()->LODRenderData[0];
		int32 Dressed = 0, Bloody = 0;
		for (const FSkeletalMaterial& M : Mesh->GetMaterials())
		{
			const UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(M.MaterialInterface);
			Dressed += MID ? 1 : 0;
			float HasBlood = 0.f;
			Bloody += MID && MID->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("HasBlood")), HasBlood) && HasBlood > 0.f ? 1 : 0;
		}
		UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK body %s%s: %d sections (%d dressed, %d with blood), %d verts, %d bones, bounds %s, %.1f ms"),
			*C->GetStringField(TEXT("name")), C->GetBoolField(TEXT("ring")) ? TEXT(" ring") : TEXT(""), LOD.RenderSections.Num(), Dressed, Bloody,
			LOD.GetNumVertices(), Mesh->GetRefSkeleton().GetNum(), *Mesh->GetBounds().BoxExtent.ToString(), Ms);
	}
	const int32 CompareBad = CompareBodies(&Lib, Params);
	const bool bOk = !BuildBad && !DescBad && !ImgBad && !RawBad && !FinalBad && !ColBad && !RampBad && !BloodBad && !BodiesBad && !CompareBad;
	UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK VPW2 %s"), bOk ? TEXT("OK") : TEXT("DIFFERENCES"));
	return bOk ? 0 : 1;
}

int32 UNMAkiCheckCommandlet::CheckRevenge(UNMAkiLibrary& Lib, const FString& CasesPath, int32 Assemble, const FString& Params)
{
	FString Json;
	TArray<TSharedPtr<FJsonValue>> Cases;
	if (!FFileHelper::LoadFileToString(Json, *CasesPath) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Cases))
	{
		UE_LOG(LogNMAkiCheck, Error, TEXT("NMAKICHECK no cases at %s"), *CasesPath);
		return 1;
	}
	FNMAkiRevengeBuilder Builder(Lib);
	int32 ImgBad = 0, RawBad = 0, FinalBad = 0, ColBad = 0, BuildBad = 0, BloodBad = 0, Nodes = 0, BloodNodes = 0, Missing = 0;
	int64 Texels = 0;
	TArray<FString> First;
	auto Note = [&First](const FString& S)
	{
		if (First.Num() < 16)
		{
			First.Add(S);
		}
	};
	for (const TSharedPtr<FJsonValue>& Val : Cases)
	{
		const TSharedPtr<FJsonObject> C = Val->AsObject();
		const FString Name = C->GetStringField(TEXT("name"));
		const FString Hex = C->GetStringField(TEXT("record"));
		TArray<uint8> Rec;
		Rec.SetNumZeroed(FMath::Max(Hex.Len() / 2, 0x3F));
		HexToBytes(Hex, Rec.GetData());
		FNMAkiRevengeBuild B;
		TArray<FNMAkiNode> Composed;
		FString Err;
		if (!Builder.Build(Rec.GetData(), Rec.Num(), B, &Err) || !Builder.Compose(B, Composed, &Err))
		{
			++BuildBad;
			Note(FString::Printf(TEXT("%s: refused (%s)"), *Name, *Err));
			continue;
		}
		const TSharedPtr<FJsonObject> Want = C->GetObjectField(TEXT("nodes"));
		for (int32 Slot = 1; Slot < FNMAkiRevengeBuild::NumSlots; ++Slot)
		{
			const bool bMine = Composed[Slot].bHasImage;
			const bool bTheirs = Want->HasField(FString::FromInt(Slot));
			if (bMine != bTheirs)
			{
				++Missing;
				Note(FString::Printf(TEXT("%s slot %d: %s"), *Name, Slot, bMine ? TEXT("composed here, not in the reference") : TEXT("in the reference, not composed here")));
			}
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : Want->Values)
		{
			const int32 Slot = FCString::Atoi(*P.Key);
			if (!Composed.IsValidIndex(Slot))
			{
				++ImgBad;
				continue;
			}
			const FNMAkiNode& N = Composed[Slot];
			++Nodes;
			int32 I, R, F, Co, Ra;
			DiffNode(N, P.Value->AsObject(), I, R, F, Co, Ra);
			ImgBad += I;
			RawBad += R ? 1 : 0;
			FinalBad += F ? 1 : 0;
			ColBad += Co;
			Texels += I ? 0 : N.W * N.H;
			if (I || R || F || Co)
			{
				Note(FString::Printf(TEXT("%s slot %d:%s%s%s%s"), *Name, Slot, I ? TEXT(" image") : TEXT(""), R ? *FString::Printf(TEXT(" %d raw"), R) : TEXT(""),
					F ? *FString::Printf(TEXT(" %d final"), F) : TEXT(""), Co ? TEXT(" colours") : TEXT("")));
			}
		}
		const TSharedPtr<FJsonObject>* BloodW = nullptr;
		if (C->TryGetObjectField(TEXT("blood"), BloodW))
		{
			TArray<FNMAkiNode> Bled = Composed;
			Builder.Bleed(Bled, -1, (B.Header & 0x80) != 0);
			for (const TPair<FString, TSharedPtr<FJsonValue>>& P : (*BloodW)->Values)
			{
				const int32 Slot = FCString::Atoi(*P.Key);
				if (!Bled.IsValidIndex(Slot))
				{
					++BloodBad;
					continue;
				}
				++BloodNodes;
				int32 I, R, F, Co, Ra;
				DiffNode(Bled[Slot], P.Value->AsObject(), I, R, F, Co, Ra);
				if (I || R || F)
				{
					++BloodBad;
					Note(FString::Printf(TEXT("%s blood slot %d:%s%s%s"), *Name, Slot, I ? TEXT(" image") : TEXT(""), R ? TEXT(" raw") : TEXT(""), F ? TEXT(" final") : TEXT("")));
				}
			}
		}
	}
	UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK Revenge %d cases: %d refused, %d slot sets differ; %d part textures (%lld texels exact): %d images, %d raw palettes, %d final palettes, %d colour sets differ; blood on %d nodes, %d differ"),
		Cases.Num(), BuildBad, Missing, Nodes, Texels, ImgBad, RawBad, FinalBad, ColBad, BloodNodes, BloodBad);
	for (const FString& S : First)
	{
		UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK   %s"), *S);
	}
	int32 BodiesBad = 0;
	UNMAkiBodies* Bodies = UNMAkiBodies::Get();
	for (int32 I = 0; Bodies && I < FMath::Min(Assemble, Cases.Num()); ++I)
	{
		const TSharedPtr<FJsonObject> C = Cases[I]->AsObject();
		TArray<uint8> Rec;
		Rec.SetNumZeroed(0x3F);
		HexToBytes(C->GetStringField(TEXT("record")), Rec.GetData());
		const double T0 = FPlatformTime::Seconds();
		USkeletalMesh* Mesh = Bodies->BodyFromRecord(&Lib, Rec, true);
		const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		if (!Mesh || !Mesh->GetResourceForRendering() || Mesh->GetResourceForRendering()->LODRenderData.Num() == 0)
		{
			++BodiesBad;
			UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK body %s: NOT ASSEMBLED"), *C->GetStringField(TEXT("name")));
			continue;
		}
		const FSkeletalMeshLODRenderData& LOD = Mesh->GetResourceForRendering()->LODRenderData[0];
		int32 Dressed = 0, Bloody = 0;
		for (const FSkeletalMaterial& M : Mesh->GetMaterials())
		{
			const UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(M.MaterialInterface);
			Dressed += MID ? 1 : 0;
			float HasBlood = 0.f;
			Bloody += MID && MID->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("HasBlood")), HasBlood) && HasBlood > 0.f ? 1 : 0;
		}
		UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK body %s: %d sections (%d dressed, %d with blood), %d verts, %d bones, bounds %s, %.1f ms"),
			*C->GetStringField(TEXT("name")), LOD.RenderSections.Num(), Dressed, Bloody, LOD.GetNumVertices(), Mesh->GetRefSkeleton().GetNum(),
			*Mesh->GetBounds().BoxExtent.ToString(), Ms);
	}
	const int32 CompareBad = CompareBodies(&Lib, Params);
	const bool bOk = !BuildBad && !Missing && !ImgBad && !RawBad && !FinalBad && !ColBad && !BloodBad && !BodiesBad && !CompareBad;
	UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK Revenge %s"), bOk ? TEXT("OK") : TEXT("DIFFERENCES"));
	return bOk ? 0 : 1;
}

int32 UNMAkiCheckCommandlet::CheckWm2k(UNMAkiLibrary& Lib, const FString& CasesPath, int32 Assemble, const FString& Params)
{
	FString Json;
	TArray<TSharedPtr<FJsonValue>> Cases;
	if (!FFileHelper::LoadFileToString(Json, *CasesPath) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Cases))
	{
		UE_LOG(LogNMAkiCheck, Error, TEXT("NMAKICHECK no cases at %s"), *CasesPath);
		return 1;
	}
	FNMAkiWm2kBuilder Builder(Lib);
	int32 ImgBad = 0, RawBad = 0, FinalBad = 0, ColBad = 0, BuildBad = 0, DescBad = 0, BloodBad = 0, Nodes = 0, BloodNodes = 0, Missing = 0;
	int64 Texels = 0;
	TArray<FString> First;
	auto Note = [&First](const FString& S)
	{
		if (First.Num() < 16)
		{
			First.Add(S);
		}
	};
	auto RecordOf = [](const TSharedPtr<FJsonObject>& C)
	{
		const FString Hex = C->GetStringField(TEXT("record"));
		TArray<uint8> Rec;
		Rec.SetNumZeroed(FMath::Max(Hex.Len() / 2, 0x3F));
		HexToBytes(Hex, Rec.GetData());
		return Rec;
	};
	for (const TSharedPtr<FJsonValue>& Val : Cases)
	{
		const TSharedPtr<FJsonObject> C = Val->AsObject();
		const FString Name = C->GetStringField(TEXT("name"));
		const bool bRing = C->GetBoolField(TEXT("ring"));
		const TArray<uint8> Rec = RecordOf(C);
		FNMAkiWm2kBuild B;
		TArray<FNMAkiNode> Composed;
		FString Err;
		if (!Builder.Build(Rec.GetData(), Rec.Num(), bRing, B, &Err) || !Builder.Compose(B, Composed, &Err))
		{
			++BuildBad;
			Note(FString::Printf(TEXT("%s: refused (%s)"), *Name, *Err));
			continue;
		}
		const FString WantDesc = C->GetStringField(TEXT("descriptor"));
		const TArray<uint8> Desc = B.ToDescriptor(Lib.Tables);
		if (BytesToHex(Desc.GetData(), Desc.Num()).ToLower() != WantDesc.ToLower())
		{
			++DescBad;
			TArray<uint8> Wd;
			Wd.SetNumZeroed(WantDesc.Len() / 2);
			HexToBytes(WantDesc, Wd.GetData());
			int32 At = 0;
			while (At < Desc.Num() && At < Wd.Num() && Desc[At] == Wd[At])
			{
				++At;
			}
			Note(FString::Printf(TEXT("%s: descriptor differs from byte 0x%X"), *Name, At));
		}
		const TSharedPtr<FJsonObject> Want = C->GetObjectField(TEXT("nodes"));
		for (int32 Slot = 1; Slot < FNMAkiWm2kBuild::NumSlots; ++Slot)
		{
			const bool bMine = Composed[Slot].bHasImage && Composed[Slot].bHasPalette;
			const bool bTheirs = Want->HasField(FString::FromInt(Slot));
			if (bMine != bTheirs)
			{
				++Missing;
				Note(FString::Printf(TEXT("%s slot %d: %s"), *Name, Slot, bMine ? TEXT("composed here, not in the reference") : TEXT("in the reference, not composed here")));
			}
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>>& P : Want->Values)
		{
			const int32 Slot = FCString::Atoi(*P.Key);
			if (!Composed.IsValidIndex(Slot))
			{
				++ImgBad;
				continue;
			}
			const FNMAkiNode& N = Composed[Slot];
			++Nodes;
			int32 I, R, F, Co, Ra;
			DiffNode(N, P.Value->AsObject(), I, R, F, Co, Ra);
			ImgBad += I;
			RawBad += R ? 1 : 0;
			FinalBad += F ? 1 : 0;
			ColBad += Co;
			Texels += I ? 0 : N.W * N.H;
			if (I || R || F || Co)
			{
				Note(FString::Printf(TEXT("%s slot %d:%s%s%s%s"), *Name, Slot, I ? TEXT(" image") : TEXT(""), R ? *FString::Printf(TEXT(" %d raw"), R) : TEXT(""),
					F ? *FString::Printf(TEXT(" %d final"), F) : TEXT(""), Co ? TEXT(" colours") : TEXT("")));
			}
		}
		const TSharedPtr<FJsonObject>* BloodW = nullptr;
		if (C->TryGetObjectField(TEXT("blood"), BloodW))
		{
			TArray<FNMAkiNode> Bled = Composed;
			Builder.Bleed(Bled, -1);
			for (const TPair<FString, TSharedPtr<FJsonValue>>& P : (*BloodW)->Values)
			{
				const int32 Slot = FCString::Atoi(*P.Key);
				if (!Bled.IsValidIndex(Slot))
				{
					++BloodBad;
					continue;
				}
				++BloodNodes;
				int32 I, R, F, Co, Ra;
				DiffNode(Bled[Slot], P.Value->AsObject(), I, R, F, Co, Ra);
				if (I || R || F)
				{
					++BloodBad;
					Note(FString::Printf(TEXT("%s blood slot %d:%s%s%s"), *Name, Slot, I ? TEXT(" image") : TEXT(""), R ? TEXT(" raw") : TEXT(""), F ? TEXT(" final") : TEXT("")));
				}
			}
		}
	}
	UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK WM2000 %d cases: %d refused, %d descriptors differ, %d slot sets differ; %d part textures (%lld texels exact): %d images, %d raw palettes, %d final palettes, %d colour sets differ; blood on %d nodes, %d differ"),
		Cases.Num(), BuildBad, DescBad, Missing, Nodes, Texels, ImgBad, RawBad, FinalBad, ColBad, BloodNodes, BloodBad);
	for (const FString& S : First)
	{
		UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK   %s"), *S);
	}
	int32 BodiesBad = 0;
	UNMAkiBodies* Bodies = UNMAkiBodies::Get();
	for (int32 I = 0; Bodies && I < FMath::Min(Assemble, Cases.Num()); ++I)
	{
		const TSharedPtr<FJsonObject> C = Cases[I]->AsObject();
		const TArray<uint8> Rec = RecordOf(C);
		const double T0 = FPlatformTime::Seconds();
		USkeletalMesh* Mesh = Bodies->BodyFromRecord(&Lib, Rec, C->GetBoolField(TEXT("ring")));
		const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		if (!Mesh || !Mesh->GetResourceForRendering() || Mesh->GetResourceForRendering()->LODRenderData.Num() == 0)
		{
			++BodiesBad;
			UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK body %s: NOT ASSEMBLED"), *C->GetStringField(TEXT("name")));
			continue;
		}
		const FSkeletalMeshLODRenderData& LOD = Mesh->GetResourceForRendering()->LODRenderData[0];
		int32 Dressed = 0, Bloody = 0;
		for (const FSkeletalMaterial& M : Mesh->GetMaterials())
		{
			const UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(M.MaterialInterface);
			Dressed += MID ? 1 : 0;
			float HasBlood = 0.f;
			Bloody += MID && MID->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("HasBlood")), HasBlood) && HasBlood > 0.f ? 1 : 0;
		}
		UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK body %s: %d sections (%d dressed, %d with blood), %d verts, %d bones, bounds %s, %.1f ms"),
			*C->GetStringField(TEXT("name")), LOD.RenderSections.Num(), Dressed, Bloody, LOD.GetNumVertices(), Mesh->GetRefSkeleton().GetNum(),
			*Mesh->GetBounds().BoxExtent.ToString(), Ms);
	}
	int32 RosterBad = 0;
	if (FParse::Param(*Params, TEXT("roster")) && Bodies)
	{
		const UNMRosterData* Roster = UNMRosterData::Get();
		int32 Wrestlers = 0, WithLook = 0, Modular = 0, Built = 0;
		const double T0 = FPlatformTime::Seconds();
		for (const TSoftObjectPtr<UNMWrestlerData>& Soft : Roster ? Roster->Wrestlers : TArray<TSoftObjectPtr<UNMWrestlerData>>())
		{
			const UNMWrestlerData* Wd = Soft.LoadSynchronous();
			if (!Wd)
			{
				continue;
			}
			const FNMWrestlerRow& R = Wd->Attributes;
			bool bAny = false;
			for (int32 C = 0; C < R.Costumes.Num(); ++C)
			{
				const FNMAkiAppearance& Ap = R.Costumes[C].Appearance;
				if (!Ap.IsSet() || Ap.Library.LoadSynchronous() != &Lib)
				{
					continue;
				}
				bAny = true;
				++WithLook;
				Modular += R.IsModular(C) ? 1 : 0;
				for (const bool bRing : {false, true})
				{
					if (Bodies->Body(Ap, bRing))
					{
						++Built;
					}
					else
					{
						++RosterBad;
						UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK roster %s Type %d%s: NOT ASSEMBLED"), *R.DisplayName, C + 1, bRing ? TEXT(" ring") : TEXT(""));
					}
				}
			}
			Wrestlers += bAny ? 1 : 0;
		}
		UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK WM2000 roster: %d wrestlers, %d Types on %s (%d assembled by default), %d bodies built in %.1f s"),
			Wrestlers, WithLook, *Lib.GetName(), Modular, Built, FPlatformTime::Seconds() - T0);
	}
	const int32 CompareBad = CompareBodies(&Lib, Params);
	const bool bOk = !BuildBad && !DescBad && !Missing && !ImgBad && !RawBad && !FinalBad && !ColBad && !BloodBad && !BodiesBad && !CompareBad && !RosterBad;
	UE_LOG(LogNMAkiCheck, Display, TEXT("NMAKICHECK WM2000 %s"), bOk ? TEXT("OK") : TEXT("DIFFERENCES"));
	return bOk ? 0 : 1;
}
