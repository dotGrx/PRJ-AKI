
#include "StoryGraph/NMStoryBuildLibrary.h"

#include "Audio/NMMusic.h"
#include "Core/NMAssetIndex.h"
#include "Core/NMData.h"
#include "Core/NMPaths.h"
#include "Dom/JsonObject.h"
#include "EdGraph/EdGraphPin.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "LevelSequence.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Story/NMStoryConditions.h"
#include "Story/NMStoryData.h"
#include "Story/NMStoryEngine.h"
#include "Story/NMStoryScreen.h"
#include "StoryGraph/NMStoryEdGraph.h"
#include "StoryGraph/NMStoryGraphEditor.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMStoryBuild, Log, All);

namespace
{
	const TCHAR* StoryDir = NMPaths::StoryFolder;
	const FString SceneDir = FString(NMPaths::StoryFolder) + TEXT("/Scenes");

	struct FReport
	{
		TArray<FString> Lines;
		int32 Problems = 0;
		void Say(const FString& S) { Lines.Add(S); UE_LOG(LogNMStoryBuild, Display, TEXT("NMSTORYBUILD %s"), *S); }
		void Bad(const FString& S) { ++Problems; Lines.Add(TEXT("PROBLEM ") + S); UE_LOG(LogNMStoryBuild, Warning, TEXT("NMSTORYBUILD PROBLEM %s"), *S); }
		FString Text() const { return (Problems == 0 ? FString(TEXT("OK\n")) : FString::Printf(TEXT("%d PROBLEM(S)\n"), Problems)) + FString::Join(Lines, TEXT("\n")); }
	};

	TSharedPtr<FJsonObject> LoadJson(const FString& Path)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root))
		{
			return nullptr;
		}
		return Root;
	}

	TArray<int32> Bytes(const FString& Hex)
	{
		TArray<FString> Parts;
		Hex.ParseIntoArray(Parts, TEXT(" "));
		TArray<int32> Out;
		for (const FString& P : Parts)
		{
			Out.Add(int32(FParse::HexNumber(*P)));
		}
		return Out;
	}

	int32 U16(const TArray<int32>& B, int32 At) { return B.IsValidIndex(At + 1) ? (B[At] << 8 | B[At + 1]) : 0; }

	TArray<int32> IntArray(const TSharedPtr<FJsonObject>& O, const TCHAR* Field)
	{
		TArray<int32> Out;
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O && O->TryGetArrayField(Field, A))
		{
			for (const TSharedPtr<FJsonValue>& V : *A)
			{
				Out.Add(int32(int64(V->AsNumber())));
			}
		}
		return Out;
	}

	template <typename T>
	T* MakeAsset(const FString& Dir, const FString& Name)
	{
		const FString PackageName = Dir / Name;
		UPackage* Package = CreatePackage(*PackageName);
		Package->FullyLoad();
		T* A = FindObject<T>(Package, *Name);
		if (!A)
		{
			if (UObject* Old = FindObject<UObject>(Package, *Name))
			{
				Old->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			}
			A = NewObject<T>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		}
		return A;
	}

	bool SaveAsset(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		return UPackage::SavePackage(Package, Asset, *File, Args);
	}

	FNMWrestlerRef Ref(int32 Packed, FReport& Rep, const FString& Where)
	{
		const FNMWrestlerRef R = FNMWrestlerRef::FromPacked(Packed & 0x3FFF);
		if ((Packed & 0xFFF) != 0 && R.Packed() != (Packed & 0x3FFF))
		{
			Rep.Bad(FString::Printf(TEXT("%s: no character for NM's wrestler 0x%04X"), *Where, Packed));
		}
		return R;
	}

	FString CleanName(const FString& S)
	{
		FString Out;
		for (const TCHAR C : S)
		{
			if (FChar::IsAlnum(C))
			{
				Out.AppendChar(C);
			}
		}
		return Out;
	}

	/** A cast row as a typed slot, compared with NM's codes and start. */
	FNMStoryCastSlot CastSlotOf(const TArray<int32>& B, int32 GateKind, const TArray<int32>& Gates, const TArray<int32>& Health, const TArray<int32>& Parts,
		const TArray<FName>& PoolNames, const UNMStoryDatabase* Db, FReport& Rep, const FString& Where)
	{
		FNMStoryCastSlot S;
		const int32 C[4] = { U16(B, 0), U16(B, 2), U16(B, 4), U16(B, 6) };
		const int32 Fallback = U16(B, 8), Word = U16(B, 10);
		const auto Candidate = [&](int32 Code, const FString& What)
		{
			FNMStoryCandidate Cand;
			if (Code & 0x8000)
			{
				switch (Code & 0x8F00)
				{
				case 0x8000: Cand.Who = ENMStoryCastWho::Participant; Cand.Participant = ENMStoryParticipant(Code & 7); break;
				case 0x8100: Cand.Who = ENMStoryCastWho::Champion; Cand.Champion = ENMStoryChampion(FMath::Min(Code & 0xF, 7)); break;
				case 0x8200: Cand.Who = ENMStoryCastWho::RandomPool; Cand.Pool = PoolNames.IsValidIndex(Code & 0xF) ? PoolNames[Code & 0xF] : NAME_None; break;
				case 0x8300: Cand.Who = ENMStoryCastWho::StageResult; Cand.Stage = ((Code & 0xF0) >> 4) + 1; Cand.StagePick = ENMStoryStagePick(FMath::Min(Code & 0xF, 7)); break;
				case 0x8400: Cand.Who = ENMStoryCastWho::LinkedToSlot; Cand.MatchSlot = (Code & 3) + 1; break;
				default: Rep.Bad(FString::Printf(TEXT("%s %s: unknown cast code 0x%04X"), *Where, *What, Code)); break;
				}
			}
			else
			{
				Cand.Wrestler = Ref(Code, Rep, Where);
			}
			if ((Cand.Code(Db) & 0xFFFF) != (Code & 0xFFFF))
			{
				Rep.Bad(FString::Printf(TEXT("%s %s: 0x%04X comes back as 0x%04X"), *Where, *What, Code, Cand.Code(Db)));
			}
			return Cand;
		};
		if (C[0] & 0x8000)
		{
			S.Candidates.Add(Candidate(C[0], TEXT("rule")));   // a rule first: only it is read
		}
		else
		{
			int32 N = 4;
			while (N > 0 && C[N - 1] == 0)
			{
				--N;
			}
			for (int32 K = 0; K < N; ++K)
			{
				S.Candidates.Add(Candidate(C[K], FString::Printf(TEXT("candidate %d"), K + 1)));
			}
			S.Fallback = Candidate(Fallback, TEXT("fallback"));
		}
		const int32 Hi = (Word >> 8) & 0xFF, Lo = Word & 0xFF;
		if (Hi != 0)
		{
			S.Start = ENMStoryStart::Set;
			S.Health = Health.IsValidIndex(Hi & 0xF) ? Health[Hi & 0xF] : 0;
			S.BodyParts = Parts.IsValidIndex(Hi >> 4) ? Parts[Hi >> 4] : 0;
		}
		if (GateKind == 2)
		{
			if (Lo > 7)
			{
				Rep.Bad(FString::Printf(TEXT("%s: belt byte %d"), *Where, Lo));
			}
			S.Belt = ENMStoryBelt(FMath::Min(Lo, 7));
		}
		else if (GateKind == 1)
		{
			// func_800EE4FC: 0x10 / 0x11 the arena's own gates
			if (Lo == 0x10)
			{
				S.RunIn.When = ENMStoryRunInWhen::WhileInThisRing;
			}
			else if (Lo == 0x11)
			{
				S.RunIn.When = ENMStoryRunInWhen::WhileOnThisStage;
			}
			else
			{
				const int32 G = Gates.IsValidIndex(Lo) ? Gates[Lo] : 0;
				if (G == 0)
				{
					S.RunIn.When = ENMStoryRunInWhen::AtOnce;
				}
				else if ((G & 0xF00) == 0x100)
				{
					S.RunIn.When = ENMStoryRunInWhen::AfterSeconds;
					S.RunIn.Seconds = G & 0xFF;
				}
				else if ((G & 0xF00) == 0x200 && (G & 0xFF) <= 24)
				{
					S.RunIn.When = ENMStoryRunInWhen::WhileInVenue;
					S.RunIn.Venue = ENMVenue(G & 0xFF);
				}
				else
				{
					Rep.Bad(FString::Printf(TEXT("%s: run-in gate 0x%X (index %d)"), *Where, G, Lo));
				}
			}
		}
		return S;
	}

	FString SceneSummary(const TSharedPtr<FJsonObject>& Scene)
	{
		for (const TSharedPtr<FJsonValue>& V : Scene->GetArrayField(TEXT("commands")))
		{
			const TSharedPtr<FJsonObject> C = V->AsObject();
			FString Text;
			if (C->GetStringField(TEXT("name")) == TEXT("dialog") && C->TryGetStringField(TEXT("text"), Text) && !Text.IsEmpty())
			{
				Text.ReplaceInline(TEXT("\n"), TEXT(" "));
				return Text.Len() > 90 ? Text.Left(87) + TEXT("...") : Text;
			}
		}
		return FString::Printf(TEXT("Scene %d (no dialog)"), int32(Scene->GetNumberField(TEXT("scene"))));
	}

	UNMStoryEdGraphNode* AddNode(UEdGraph* G, UNMStoryNode* Instance, int32 X, int32 Y)
	{
		UNMStoryEdGraphNode* N = NewObject<UNMStoryEdGraphNode>(G, NAME_None, RF_Transactional);
		N->ClassData = FGraphNodeClassData(Instance->GetClass(), FString());
		N->NodeInstance = Instance;
		N->CreateNewGuid();
		N->NodePosX = X;
		N->NodePosY = Y;
		N->AllocateDefaultPins();
		G->AddNode(N, false, false);
		return N;
	}

	void Wire(UNMStoryEdGraphNode* From, UNMStoryEdGraphNode* To)
	{
		if (From && To && From->GetOutputPin() && To->GetInputPin())
		{
			From->GetOutputPin()->MakeLinkTo(To->GetInputPin());
		}
	}
}

FString UNMStoryBuildLibrary::BuildStory(const FString& ChampionshipJson, const FString& RawJson)
{
	FReport Rep;
	const TSharedPtr<FJsonObject> Js = LoadJson(ChampionshipJson);
	const TSharedPtr<FJsonObject> Raw = LoadJson(RawJson);
	if (!Js || !Raw)
	{
		return TEXT("FAILED: the json files could not be read");
	}

	{
		TArray<FString> Old;
		const FString Folder = FPackageName::LongPackageNameToFilename(StoryDir, TEXT(""));
		IFileManager::Get().FindFiles(Old, *(Folder / TEXT("DA_Story_*.uasset")), true, false);
		for (const FString& F : Old)
		{
			if (F != TEXT("DA_Story_Screen.uasset"))
			{
				IFileManager::Get().Delete(*(Folder / F), false, true);
				Rep.Say(FString::Printf(TEXT("removed the old table asset %s"), *F));
			}
		}
	}

	const TArray<int32> Health = IntArray(Raw, TEXT("start_health")), Parts = IntArray(Raw, TEXT("start_parts")), Gates = IntArray(Raw, TEXT("runin_gates"));
	const TArray<int32> Entrants = IntArray(Raw, TEXT("entrant_counts")), UnlockIndex = IntArray(Raw, TEXT("unlock_index"));
	const TSharedPtr<FJsonObject> CastRows = Raw->GetObjectField(TEXT("cast_rows"));
	const TSharedPtr<FJsonObject> BranchRows = Raw->GetObjectField(TEXT("branch_rows"));
	const TSharedPtr<FJsonObject> Words = Raw->GetObjectField(TEXT("condition_words"));
	const TSharedPtr<FJsonObject> RulesRows = Raw->GetObjectField(TEXT("rules_rows"));
	const TSharedPtr<FJsonObject> ChapterBytes = Raw->GetObjectField(TEXT("chapters"));
	const auto Row = [](const TSharedPtr<FJsonObject>& Table, int32 Index) { FString S; return Table->TryGetStringField(FString::FromInt(Index), S) ? Bytes(S) : TArray<int32>(); };

	UNMStoryDatabase* Db = MakeAsset<UNMStoryDatabase>(StoryDir, TEXT("DA_Story"));
	Db->Titles.Reset();
	Db->Pools.Reset();
	Db->RumbleLists.Reset();
	Db->MatchTypes.Reset();
	Db->Scenes.Reset();
	Db->WinnerScenes.Reset();
	TArray<FName> PoolNames;
	{
		const TArray<TSharedPtr<FJsonValue>>& Pools = Raw->GetArrayField(TEXT("random_pools"));
		for (int32 P = 0; P < Pools.Num(); ++P)
		{
			FNMStoryPool& Pool = Db->Pools.AddDefaulted_GetRef();
			Pool.Name = FName(*FString::Printf(TEXT("Pool %d"), P + 1));
			PoolNames.Add(Pool.Name);
			for (const TSharedPtr<FJsonValue>& V : Pools[P]->AsArray())
			{
				const int32 Id = int32(V->AsNumber());
				if (Id == 0)
				{
					break;   // the pool ends at its first 0
				}
				Pool.Wrestlers.Add(Ref(Id, Rep, FString::Printf(TEXT("pool %d"), P + 1)));
			}
		}
		const TArray<TSharedPtr<FJsonValue>>& Lists = Raw->GetArrayField(TEXT("rumble_lists"));
		for (int32 L = 0; L < Lists.Num(); ++L)
		{
			FNMStoryRumbleList& List = Db->RumbleLists.AddDefaulted_GetRef();
			List.Name = FName(*FString::Printf(TEXT("Royal Rumble %d"), L + 1));
			const TArray<TSharedPtr<FJsonValue>>& E = Lists[L]->AsArray();
			for (int32 K = 1; K < E.Num(); ++K)   // entry 0 is the player
			{
				const int32 W = int32(E[K]->AsNumber());
				FNMStoryRumbleEntrant& En = List.Entrants.AddDefaulted_GetRef();
				if (W == 0x8002)
				{
					En.Who = ENMStoryRumbleWho::Rival;
				}
				else
				{
					En.Wrestler = Ref(W & 0x3FFF, Rep, FString::Printf(TEXT("Royal Rumble list %d entry %d"), L + 1, K));
					En.CpuLevel = ENMStoryCpuLevel((W >> 14) & 3);
				}
				if (En.Word() != W)
				{
					Rep.Bad(FString::Printf(TEXT("Royal Rumble list %d entry %d: 0x%04X comes back as 0x%04X"), L + 1, K, W, En.Word()));
				}
			}
		}
		const TSharedPtr<FJsonObject> Valets = Raw->GetObjectField(TEXT("valets"));
		Db->UnlinkedPartner = Ref(int32(Valets->GetNumberField(TEXT("fallback"))), Rep, TEXT("unlinked partner"));
		Db->UnlinkedPartnerInUse = Ref(int32(Valets->GetNumberField(TEXT("fallback_in_use"))), Rep, TEXT("unlinked partner in use"));
		for (int32 T = 0; T < Entrants.Num() && T < 20; ++T)
		{
			FNMStoryMatchTypeInfo& I = Db->MatchTypes.AddDefaulted_GetRef();
			I.Type = ENMStoryMatchType(T);
			I.Entrants = Entrants[T];
		}
	}

	TMap<int32, UNMStoryScene*> Scenes;
	{
		const TArray<TSharedPtr<FJsonValue>>& RawScenes = Raw->GetArrayField(TEXT("scene_rows"));
		TMap<int32, TSharedPtr<FJsonObject>> RawByNumber;
		for (const TSharedPtr<FJsonValue>& V : RawScenes)
		{
			RawByNumber.Add(int32(V->AsObject()->GetNumberField(TEXT("scene"))), V->AsObject());
		}
		for (const TSharedPtr<FJsonValue>& V : Js->GetArrayField(TEXT("scenes")))
		{
			const TSharedPtr<FJsonObject> J = V->AsObject();
			const int32 Number = int32(J->GetNumberField(TEXT("scene")));
			UNMStoryScene* S = MakeAsset<UNMStoryScene>(SceneDir, FString::Printf(TEXT("SC_%03d"), Number));
			S->Number = Number;
			S->Summary = SceneSummary(J);
			S->Cast.Reset();
			const FString Seq = FString::Printf(TEXT("%s/LS_Story_%03d"), NMPaths::StoryScenes, Number);
			S->Sequence = FPackageName::DoesPackageExist(Seq) ? TSoftObjectPtr<ULevelSequence>(FSoftObjectPath(Seq + TEXT(".LS_Story_") + FString::Printf(TEXT("%03d"), Number)))
				: TSoftObjectPtr<ULevelSequence>();
			if (S->Sequence.IsNull())
			{
				Rep.Bad(FString::Printf(TEXT("scene %d: no Level Sequence %s"), Number, *Seq));
			}
			if (const TSharedPtr<FJsonObject>* R = RawByNumber.Find(Number))
			{
				const int32 First = int32((*R)->GetNumberField(TEXT("cast_start"))), Count = int32((*R)->GetNumberField(TEXT("cast_count")));
				for (int32 K = 0; K < Count; ++K)
				{
					S->Cast.Add(CastSlotOf(Row(CastRows, First + K), 2, Gates, Health, Parts, PoolNames, Db, Rep, FString::Printf(TEXT("scene %d slot %d"), Number, K + 1)));
				}
			}
			Scenes.Add(Number, S);
			Db->Scenes.Add(S);
		}
		Rep.Say(FString::Printf(TEXT("scenes: %d Story Scenes"), Scenes.Num()));
	}

	{
		const TArray<TSharedPtr<FJsonValue>>& Rows = Js->GetObjectField(TEXT("scene_tables"))->GetArrayField(TEXT("special_scripts"));
		TMap<int32, int32> ByScript;
		for (const TSharedPtr<FJsonValue>& V : Rows)
		{
			const TSharedPtr<FJsonObject> W = V->AsObject();
			const int32 Script = int32(W->GetNumberField(TEXT("script")));
			int32* Have = ByScript.Find(Script);
			FNMWinnerScene& Ws = Have ? Db->WinnerScenes[*Have] : Db->WinnerScenes.AddDefaulted_GetRef();
			if (!Have)
			{
				ByScript.Add(Script, Db->WinnerScenes.Num() - 1);
				int32 SceneNumber = 0;
				for (const TSharedPtr<FJsonValue>& S : Js->GetArrayField(TEXT("scenes")))
				{
					if (int32(S->AsObject()->GetNumberField(TEXT("script"))) == Script)
					{
						SceneNumber = int32(S->AsObject()->GetNumberField(TEXT("scene")));
						break;
					}
				}
				Ws.Scene = Scenes.FindRef(SceneNumber);
				const int32 Music = int32(W->GetNumberField(TEXT("music")));
				const FString MusicPath = FString::Printf(TEXT("MUS_%03d"), Music);
				Ws.Music = Music > 0 ? TSoftObjectPtr<UNMMusicTrack>(NMAssetIndex::Find(NMAssetIndex::EKind::Music, FName(*MusicPath))) : TSoftObjectPtr<UNMMusicTrack>();
				if (Music > 0 && Ws.Music.IsNull())
				{
					Rep.Bad(FString::Printf(TEXT("winner scene %d: no music asset %s"), SceneNumber, *MusicPath));
				}
				Ws.bCutsTheme = W->HasField(TEXT("cuts_theme")) && W->GetBoolField(TEXT("cuts_theme"));
				const int32 Costume = W->HasField(TEXT("cast_costume")) ? int32(W->GetNumberField(TEXT("cast_costume"))) : 0;
				for (const int32 Id : IntArray(W, TEXT("cast_ids")))
				{
					Ws.Cast.Add(Ref(Id | (Costume & 3) << 12, Rep, TEXT("winner scene cast")));
				}
			}
			const FNMWrestlerRef Who = Ref(int32(W->GetNumberField(TEXT("wrestler_id"))), Rep, TEXT("winner scene"));
			Ws.Winners.Add(Who.Wrestler);
		}
		Rep.Say(FString::Printf(TEXT("winner scenes: %d"), Db->WinnerScenes.Num()));
	}

	TMap<int32, TSharedPtr<FJsonObject>> ChapterText;
	for (const TSharedPtr<FJsonValue>& V : Js->GetArrayField(TEXT("chapters")))
	{
		ChapterText.Add(int32(V->AsObject()->GetNumberField(TEXT("chapter"))), V->AsObject());
	}
	const TArray<TSharedPtr<FJsonValue>>& RawTitles = Raw->GetArrayField(TEXT("titles"));
	const TArray<TSharedPtr<FJsonValue>>& TitleText = Js->GetArrayField(TEXT("titles"));
	const TArray<TSharedPtr<FJsonValue>>& Champs = Raw->GetArrayField(TEXT("default_champions"));
	int32 NumChapters = 0, NumOutcomes = 0;
	for (int32 T = 0; T < RawTitles.Num() && T < 8; ++T)
	{
		const TArray<int32> H = Bytes(RawTitles[T]->AsObject()->GetStringField(TEXT("raw")));
		const FString Name = TitleText[T]->AsObject()->GetStringField(TEXT("name"));
		UNMStoryGraph* G = MakeAsset<UNMStoryGraph>(StoryDir, FString::Printf(TEXT("Story_%d_%s"), T, *CleanName(Name)));
		G->Title = ENMStoryTitle(T);
		G->Name = FText::FromString(Name);
		G->Nodes.Reset();
		G->DefaultChampions.Reset();
		G->DefaultSecondChampions.Reset();
		for (const TSharedPtr<FJsonValue>& V : Champs[T]->AsArray())
		{
			G->DefaultChampions.Add(Ref(int32(V->AsNumber()), Rep, FString::Printf(TEXT("title %d's default champions"), T)));
		}
		if (T == 1 && Champs.IsValidIndex(7))
		{
			for (const TSharedPtr<FJsonValue>& V : Champs[7]->AsArray())
			{
				G->DefaultSecondChampions.Add(Ref(int32(V->AsNumber()), Rep, TEXT("the Tag Team title's second default champions")));
			}
		}
		if (G->EdGraph)
		{
			G->EdGraph->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			G->EdGraph = nullptr;
		}
		UNMStoryEdGraph* Ed = CastChecked<UNMStoryEdGraph>(FBlueprintEditorUtils::CreateNewGraph(G, TEXT("StoryGraph"), UNMStoryEdGraph::StaticClass(), UNMStoryEdGraphSchema::StaticClass()));
		G->EdGraph = Ed;
		Ed->LockUpdates();

		// the bounds: stage k = chapters [b_k, b_k+1)
		int32 Bounds[11];
		for (int32 K = 0; K < 11; ++K)
		{
			Bounds[K] = U16(H, 4 + 2 * K);
		}
		const int32 StartC = U16(H, 0), StartD = U16(H, 2);
		constexpr int32 OutcomeW = 270, ChapterGap = 60, RowH = 760, OutcomeDY = 360;
		TMap<int32, UNMStoryEdGraphNode*> ChapterNodes;
		TArray<TPair<UNMStoryEdGraphNode*, int32>> OutcomeNext;   // outcome node -> NM's next (0 failed, 0xFFFF won, else the chapter)
		int32 MaxRight = 0;
		for (int32 K = 0; K < 10; ++K)
		{
			int32 X = 0;
			for (int32 Ch = Bounds[K]; Ch < Bounds[K + 1]; ++Ch)
			{
				const TArray<int32> B = Row(ChapterBytes, Ch);
				if (B.Num() < 18)
				{
					Rep.Bad(FString::Printf(TEXT("chapter %d: no bytes"), Ch));
					continue;
				}
				const FString Where = FString::Printf(TEXT("chapter %d"), Ch);
				UNMStoryChapterNode* C = NewObject<UNMStoryChapterNode>(G, NAME_None, RF_Transactional);
				C->Number = Ch;
				C->Stage = K + 1;
				if (const TSharedPtr<FJsonObject>* J = ChapterText.Find(Ch))
				{
					C->Title = FText::FromString((*J)->GetStringField(TEXT("title_text")));
					C->Description = FText::FromString((*J)->GetStringField(TEXT("description")));
				}
				const FString Card = FString::Printf(TEXT("%s/UI/txt_sscard_%d"), NMPaths::StoryScenes, Ch);
				C->Card = FPackageName::DoesPackageExist(Card) ? TSoftObjectPtr<UTexture2D>(FSoftObjectPath(Card + FString::Printf(TEXT(".txt_sscard_%d"), Ch))) : TSoftObjectPtr<UTexture2D>();
				const int32 Pre = U16(B, 2);
				C->PreScene = Pre ? Scenes.FindRef(Pre) : nullptr;
				if (Pre && !C->PreScene)
				{
					Rep.Bad(Where + FString::Printf(TEXT(": no scene %d"), Pre));
				}
				FNMStoryMatch& M = C->Match;
				const int32 A = B[10], Cpu = B[11], ByteC = B[12], Type = B[13], RulesRow = B[14], Cont = B[15], Flags = U16(B, 16);
				M.Type = ENMStoryMatchType(FMath::Min(Type, 19));
				M.Arena = ENMStoryArena(FMath::Min(A & 0xF, 9));
				M.Venue = ENMStoryVenue(FMath::Min((A >> 4) & 7, 6));
				M.bDoorsClosed = (A & 0x80) != 0;
				if (M.ByteA() != A)
				{
					Rep.Bad(Where + FString::Printf(TEXT(": +0xA 0x%02X comes back as 0x%02X"), A, M.ByteA()));
				}
				M.CpuLevel = ENMStoryCpuLevel(Cpu);
				if (Cpu != 15 && Cpu > 4)
				{
					Rep.Bad(Where + FString::Printf(TEXT(": CPU level %d"), Cpu));
				}
				M.TitleOnTheLine = ENMStoryBelt(FMath::Min(ByteC & 0xF, 7));
				M.bTitleChangesHands = (ByteC & 0x10) == 0;
				if ((ByteC & ~0x1F) != 0 || (ByteC & 0xF) > 7)
				{
					Rep.Bad(Where + FString::Printf(TEXT(": +0xC 0x%02X has bits the data does not keep"), ByteC));
				}
				const TArray<int32> R = IntArray(RulesRows, *FString::FromInt(RulesRow));
				uint8 Rec[12] = {};
				for (int32 I = 0; I < 12 && I < R.Num(); ++I)
				{
					Rec[I] = uint8(R[I]);
				}
				M.Rules = FNMStoryRules::FromRecord(Rec);
				uint8 Back[12];
				M.Rules.ToRecord(M.Type, Back);
				if (FMemory::Memcmp(Rec, Back, 12) != 0)
				{
					Rep.Bad(Where + FString::Printf(TEXT(": rules row %d does not come back as NM's record"), RulesRow));
				}
				M.Continues = Cont & 0xF;
				M.PrizeCutPercent = (Cont >> 4) * 10;
				M.bDamageCarriesOver = (Flags & 1) != 0;
				M.bEntrances = (Flags & 8) != 0;
				const int32 Skip = Flags & 0xF0;
				M.SkipWhenChoice = Skip == 0x10 ? 1 : Skip == 0x20 ? 2 : Skip == 0x30 ? 3 : Skip == 0x40 ? 4 : 0;
				if ((Flags & ~0x7F & 0xFFFF) != 0 || (Skip > 0x40))
				{
					Rep.Bad(Where + FString::Printf(TEXT(": flags 0x%X have bits the data does not keep"), Flags));
				}
				if (Flags & 4)
				{
					Rep.Say(Where + TEXT(": flag 4 (scene actors' alternative build) set; nothing reads it"));
				}
				const int32 CastFirst = U16(B, 6);
				const int32 N = Entrants.IsValidIndex(Type) ? Entrants[Type] : 0;
				const bool bRunIns = Type == 14 || Type == 15 || Type == 18 || Type == 19;
				if (N < 5)
				{
					for (int32 S = 0; S < N; ++S)
					{
						M.Cast.Add(CastSlotOf(Row(CastRows, CastFirst + S), bRunIns && S > 1 ? 1 : 0, Gates, Health, Parts, PoolNames, Db, Rep,
							FString::Printf(TEXT("%s slot %d"), *Where, S + 1)));
					}
				}
				else
				{
					M.RumbleList = Db->RumbleLists.IsValidIndex(CastFirst) ? Db->RumbleLists[CastFirst].Name : NAME_None;
					if (M.RumbleList.IsNone())
					{
						Rep.Bad(Where + FString::Printf(TEXT(": Royal Rumble list %d"), CastFirst));
					}
				}
				TArray<int32> Rows;
				for (int32 RowIndex = U16(B, 8); ; ++RowIndex)
				{
					const TArray<int32> Br = Row(BranchRows, RowIndex);
					if (Br.Num() < 8)
					{
						Rep.Bad(Where + FString::Printf(TEXT(": branch row %d missing"), RowIndex));
						break;
					}
					Rows.Add(RowIndex);
					if (Br[0] == 0)
					{
						break;
					}
				}
				const int32 Width = FMath::Max(1, Rows.Num()) * OutcomeW;
				UNMStoryEdGraphNode* ChNode = AddNode(Ed, C, X + (Width - 280) / 2, K * RowH);
				ChapterNodes.Add(Ch, ChNode);
				G->Nodes.Add(C);
				++NumChapters;
				for (int32 I = 0; I < Rows.Num(); ++I)
				{
					const TArray<int32> Br = Row(BranchRows, Rows[I]);
					UNMStoryOutcomeNode* O = NewObject<UNMStoryOutcomeNode>(G, NAME_None, RF_Transactional);
					const uint32 Word = uint32(int64(Words->GetNumberField(FString::FromInt(Br[0]))));
					UNMStoryEdGraphNode* ONode = AddNode(Ed, O, X + I * OutcomeW, K * RowH + OutcomeDY);
					if (Br[0] != 0)
					{
						TArray<TObjectPtr<UNMStoryCondition>> Conds;
						if (!NMStoryConditions::ConditionsOf(Word, G, Conds))
						{
							Rep.Bad(Where + FString::Printf(TEXT(" row %d: condition word 0x%X has a part no condition keeps"), Rows[I], Word));
						}
						if (Conds.Num() == 0)
						{
							Rep.Bad(Where + FString::Printf(TEXT(" row %d: condition word 0x%X tests nothing (it would read as Otherwise)"), Rows[I], Word));
						}
						for (UNMStoryCondition* Cond : Conds)
						{
							Cond->SetFlags(RF_Transactional);
							UNMStoryEdGraphNode_Condition* Sub = NewObject<UNMStoryEdGraphNode_Condition>(Ed, NAME_None, RF_Transactional);
							Sub->ClassData = FGraphNodeClassData(Cond->GetClass(), FString());
							Sub->NodeInstance = Cond;
							Sub->ParentNode = ONode;
							Sub->CreateNewGuid();
							ONode->SubNodes.Add(Sub);
						}
						O->Conditions = Conds;
					}
					O->Prize = U16(Br, 2);
					const int32 Unlock = Br[1];
					if (Unlock != 0)
					{
						const int32 Bit = UnlockIndex.IsValidIndex(Unlock) ? UnlockIndex[Unlock] : -1;
						if (Bit >= 0xA8 && Bit < 0xA8 + 8)
						{
							O->Unlock = ENMStoryUnlock::Belt;
							O->UnlockBelt = ENMStoryTitle(Bit - 0xA8);
						}
						else
						{
							O->Unlock = ENMStoryUnlock::Wrestler;
							if (const UNMRosterData* Roster = UNMRosterData::Get())
							{
								for (const TSoftObjectPtr<UNMWrestlerData>& W : Roster->Wrestlers)
								{
									const UNMWrestlerData* D = W.LoadSynchronous();
									if (D && D->Attributes.UnlockBit == Bit)
									{
										O->UnlockWrestler = W;
										break;
									}
								}
							}
						}
						if (O->UnlockBit() != Bit)
						{
							Rep.Bad(Where + FString::Printf(TEXT(" row %d: unlock bit %d comes back as %d"), Rows[I], Bit, O->UnlockBit()));
						}
					}
					const int32 Post = U16(Br, 6);
					O->PostScene = Post ? Scenes.FindRef(Post) : nullptr;
					if (Post && !O->PostScene)
					{
						Rep.Bad(Where + FString::Printf(TEXT(" row %d: no scene %d"), Rows[I], Post));
					}
					if (O->Word() != (Word & (0x73F77u | 0xFFF00000u)) && Br[0] != 0)
					{
						Rep.Bad(Where + FString::Printf(TEXT(" row %d: conditions 0x%X != NM's word 0x%X"), Rows[I], O->Word(), Word));
					}
					G->Nodes.Add(O);
					Wire(ChNode, ONode);
					OutcomeNext.Add({ ONode, U16(Br, 4) });
					++NumOutcomes;
				}
				X += Width + ChapterGap;
			}
			MaxRight = FMath::Max(MaxRight, X);
		}
		UNMStoryEndNode* Won = NewObject<UNMStoryEndNode>(G, NAME_None, RF_Transactional);
		Won->End = ENMStoryEnd::TitleWon;
		UNMStoryEndNode* Failed = NewObject<UNMStoryEndNode>(G, NAME_None, RF_Transactional);
		Failed->End = ENMStoryEnd::MissionFailed;
		UNMStoryEdGraphNode* WonNode = AddNode(Ed, Won, MaxRight / 2 - 300, 10 * RowH + 200);
		UNMStoryEdGraphNode* FailedNode = AddNode(Ed, Failed, MaxRight / 2 + 300, 10 * RowH + 200);
		G->Nodes.Add(Won);
		G->Nodes.Add(Failed);
		for (const TPair<UNMStoryEdGraphNode*, int32>& P : OutcomeNext)
		{
			UNMStoryEdGraphNode* To = P.Value == 0 ? FailedNode : P.Value == 0xFFFF ? WonNode : ChapterNodes.FindRef(P.Value);
			if (!To)
			{
				Rep.Bad(FString::Printf(TEXT("title %d: an outcome leads to chapter %d, which is not this title's"), T, P.Value));
			}
			Wire(P.Key, To);
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			UNMStoryStartNode* S = NewObject<UNMStoryStartNode>(G, NAME_None, RF_Transactional);
			S->Side = Side == 0 ? ENMStoryStartSide::Challenger : ENMStoryStartSide::DefendingChampion;
			const int32 At = Side == 0 ? StartC : StartD;
			UNMStoryEdGraphNode* SNode = AddNode(Ed, S, Side == 0 ? -500 : -500, Side == 0 ? -420 : -220);
			Wire(SNode, ChapterNodes.FindRef(At));
			G->Nodes.Add(S);
		}
		Ed->UnlockUpdates();
		Ed->UpdateAsset();
		// the compiled outcomes in NM's order: the layout's left-to-right is the rows' order
		for (const UNMStoryChapterNode* C : G->Chapters())
		{
			if (C->Outcomes.Num() == 0 || !C->Outcomes.Last() || !C->Outcomes.Last()->IsOtherwise())
			{
				Rep.Bad(FString::Printf(TEXT("chapter %d: the compiled outcomes don't end with Otherwise"), C->Number));
			}
		}
		for (const FString& P : Ed->Validate())
		{
			if (!P.Contains(TEXT("no card art")))
			{
				Rep.Say(FString::Printf(TEXT("title %d validate: %s"), T, *P));
			}
		}
		Db->Titles.Add(G);
		Rep.Say(FString::Printf(TEXT("title %d %s: %d chapters"), T, *Name, G->Chapters().Num()));
	}
	Rep.Say(FString::Printf(TEXT("graphs: %d chapters, %d outcomes"), NumChapters, NumOutcomes));
	Db->RebuildIndex();

	UNMStoryScreenData* Screen = MakeAsset<UNMStoryScreenData>(StoryDir, TEXT("DA_Story_Screen"));
	{
		Screen->Layouts.Reset();
		Screen->States.Reset();
		const TSharedPtr<FJsonObject> Ui = Js->GetObjectField(TEXT("ui"));
		static const TCHAR* const LayoutNames[12] = { TEXT("None"), TEXT("Resume"), TEXT("Overwrite"), TEXT("Chapter"), TEXT("Chapter Card"), TEXT("Description"),
			TEXT("Prize"), TEXT("Layout 7"), TEXT("Retry"), TEXT("Mission Failed"), TEXT("Game Over"), TEXT("Title Won") };
		const TSharedPtr<FJsonObject> Layouts = Ui->GetObjectField(TEXT("story_screen_layouts_D_80102BDC"));
		for (int32 L = 0; L < 12; ++L)
		{
			FNMStoryScreenLayout& Lay = Screen->Layouts.AddDefaulted_GetRef();
			Lay.Name = LayoutNames[L];
			const TArray<TSharedPtr<FJsonValue>>* Els = nullptr;
			if (Layouts->TryGetArrayField(FString::FromInt(L), Els))
			{
				for (const TSharedPtr<FJsonValue>& V : *Els)
				{
					const TSharedPtr<FJsonObject> E = V->AsObject();
					FNMStoryScreenPlacement& El = Lay.Elements.AddDefaulted_GetRef();
					El.Element = ENMStoryScreenElement(FMath::Clamp(int32(E->GetNumberField(TEXT("element"))), 0, 12));
					El.Position = FIntPoint(int32(E->GetNumberField(TEXT("x"))), int32(E->GetNumberField(TEXT("y"))));
					FString F;
					const int32 Flags = E->TryGetStringField(TEXT("flags"), F) ? int32(FParse::HexNumber(*F.Replace(TEXT("0x"), TEXT("")))) : int32(E->GetNumberField(TEXT("flags")));
					El.bCentred = (Flags & 0x200) != 0;
					El.bTextFlag = (Flags & 0x400) != 0;
					El.bWide = (Flags & 0x8000) != 0;
					El.bFlag2000 = (Flags & 0x2000) != 0;
					if (El.Flags() != Flags)
					{
						Rep.Bad(FString::Printf(TEXT("screen layout %d: flags 0x%X come back as 0x%X"), L, Flags, El.Flags()));
					}
				}
			}
		}
		static const int32 StateLayout[13] = { 1, 2, 3, 3, 5, 5, 8, 6, 6, 6, 9, 0xB, 3 };
		const auto Button = [](int32 Id) { return Id == 0xFFFF ? ENMStoryButton::Invisible : Id == 0x61A ? ENMStoryButton::Continue : Id == 0x619 ? ENMStoryButton::NewGame
			: Id == 0x629 ? ENMStoryButton::Save : ENMStoryButton::Hidden; };
		for (int32 State = 0; State < 13; ++State)
		{
			FNMStoryScreenStateInfo& St = Screen->States.AddDefaulted_GetRef();
			St.State = ENMStoryScreenState(State);
			St.Layout = LayoutNames[StateLayout[State]];
			for (const TSharedPtr<FJsonValue>& V : Ui->GetArrayField(TEXT("story_screen_buttons_D_800F8F70")))
			{
				const TSharedPtr<FJsonObject> Bt = V->AsObject();
				if (int32(Bt->GetNumberField(TEXT("state"))) == State)
				{
					const int32 I9 = int32(FParse::HexNumber(*Bt->GetStringField(TEXT("item_9")).Replace(TEXT("0x"), TEXT(""))));
					const int32 I10 = int32(FParse::HexNumber(*Bt->GetStringField(TEXT("item_10")).Replace(TEXT("0x"), TEXT(""))));
					St.Button1 = Button(I9);
					St.Button2 = Button(I10);
					if (UNMStoryScreenData::ButtonId(St.Button1) != I9 || UNMStoryScreenData::ButtonId(St.Button2) != I10)
					{
						Rep.Bad(FString::Printf(TEXT("screen state %d: buttons 0x%X / 0x%X"), State, I9, I10));
					}
					break;
				}
			}
		}
	}

	TArray<UObject*> ToSave;
	ToSave.Add(Db);
	ToSave.Add(Screen);
	for (UNMStoryGraph* G : Db->Titles)
	{
		ToSave.Add(G);
	}
	for (UNMStoryScene* S : Db->Scenes)
	{
		ToSave.Add(S);
	}
	int32 Saved = 0;
	for (UObject* O : ToSave)
	{
		Saved += SaveAsset(O) ? 1 : 0;
	}
	Rep.Say(FString::Printf(TEXT("saved %d of %d assets"), Saved, ToSave.Num()));
	if (Saved != ToSave.Num())
	{
		Rep.Bad(TEXT("not every asset saved"));
	}
	return Rep.Text();
}

FString UNMStoryBuildLibrary::LinkCharacters(const FString& RawJson, const FString& RosterJson)
{
	FReport Rep;
	const TSharedPtr<FJsonObject> Raw = LoadJson(RawJson);
	FString RosterText;
	TArray<TSharedPtr<FJsonValue>> RosterRows;
	if (!Raw || !FFileHelper::LoadFileToString(RosterText, *RosterJson) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(RosterText), RosterRows))
	{
		return TEXT("FAILED: the json files could not be read");
	}
	const UNMRosterData* Roster = UNMRosterData::Get();
	if (!Roster)
	{
		return TEXT("FAILED: no roster");
	}
	TMap<int32, TSharedPtr<FJsonObject>> RowById;
	for (const TSharedPtr<FJsonValue>& V : RosterRows)
	{
		RowById.Add(int32(V->AsObject()->GetNumberField(TEXT("WrestlerId"))), V->AsObject());
	}
	TMap<int32, int32> Partner, PartnerOdd;
	for (const TSharedPtr<FJsonValue>& V : Raw->GetObjectField(TEXT("valets"))->GetArrayField(TEXT("pairs")))
	{
		const TArray<TSharedPtr<FJsonValue>>& P = V->AsArray();
		const int32 Key = int32(P[0]->AsNumber()), Linked = int32(P[1]->AsNumber());
		if ((Key & 0xFFF) == 0x704 && (Key & 0x1000))
		{
			PartnerOdd.Add(0x704, Linked);
		}
		else
		{
			Partner.Add(Key & 0xFFF, Linked);
		}
	}
	int32 Changed = 0, Plates = 0, Links = 0;
	for (const TSoftObjectPtr<UNMWrestlerData>& Soft : Roster->Wrestlers)
	{
		UNMWrestlerData* D = Soft.LoadSynchronous();
		if (!D)
		{
			continue;
		}
		FString Row = Soft.GetAssetName();
		Row.RemoveFromStart(TEXT("CH_"));
		const int32 Id = NMStoryRoster::IdOfRow(Row);
		FNMWrestlerRow& A = D->Attributes;
		if (const TSharedPtr<FJsonObject>* J = RowById.Find(A.WrestlerId))
		{
			A.Rivals.Reset();
			for (const TSharedPtr<FJsonValue>& V : (*J)->GetArrayField(TEXT("Rivals")))
			{
				const TSharedPtr<FJsonObject> L = V->AsObject();
				FNMWrestlerLink Link;
				static_cast<FNMWrestlerRef&>(Link) = FNMWrestlerRef::FromPacked(int32(L->GetNumberField(TEXT("WrestlerId"))) | (int32(L->GetNumberField(TEXT("Costume"))) & 3) << 12);
				Link.ChancePercent = int32(L->GetNumberField(TEXT("ChancePercent")));
				if (!Link.IsSet())
				{
					Rep.Say(FString::Printf(TEXT("%s: rival 0x%X has no character (left empty, as no body could run in)"), *Row, int32(L->GetNumberField(TEXT("WrestlerId")))));
				}
				A.Rivals.Add(Link);
				++Links;
			}
			const TSharedPtr<FJsonObject>* With = nullptr;
			A.AccompaniedBy = FNMWrestlerLink();
			if ((*J)->TryGetObjectField(TEXT("AccompaniedBy"), With) && (*With)->HasField(TEXT("WrestlerId")))
			{
				static_cast<FNMWrestlerRef&>(A.AccompaniedBy) = FNMWrestlerRef::FromPacked(int32((*With)->GetNumberField(TEXT("WrestlerId"))) | (int32((*With)->GetNumberField(TEXT("Costume"))) & 3) << 12);
				++Links;
			}
		}
		A.StoryPartner = Partner.Contains(Id) ? FNMWrestlerRef::FromPacked(Partner[Id]) : FNMWrestlerRef();
		for (int32 C = 0; C < A.Costumes.Num(); ++C)
		{
			FNMCostumeStats& Co = A.Costumes[C];
			Co.StoryPartner = (C & 1) && PartnerOdd.Contains(Id) ? FNMWrestlerRef::FromPacked(PartnerOdd[Id]) : FNMWrestlerRef();
			const FString Name = FString::Printf(TEXT("%s/UI/txt_stname_%d_%d"), *NMPaths::Character(Row), Id, C);
			const FString Short = FString::Printf(TEXT("%s/UI/txt_stshort_%d_%d"), *NMPaths::Character(Row), Id, C);
			Co.StoryNamePlate = FPackageName::DoesPackageExist(Name) ? TSoftObjectPtr<UTexture2D>(FSoftObjectPath(Name + FString::Printf(TEXT(".txt_stname_%d_%d"), Id, C))) : TSoftObjectPtr<UTexture2D>();
			Co.StoryShortNamePlate = FPackageName::DoesPackageExist(Short) ? TSoftObjectPtr<UTexture2D>(FSoftObjectPath(Short + FString::Printf(TEXT(".txt_stshort_%d_%d"), Id, C))) : TSoftObjectPtr<UTexture2D>();
			// No Mercy's fonts can't spell a VPW2 wrestler's Japanese short name
			const auto Plate = [&](const TCHAR* Kind)
			{
				const FString Asset = FString::Printf(TEXT("txt_%s_%d_%d"), Kind, Id, C);
				const FString Pkg = FString::Printf(TEXT("%s/UI/%s"), *NMPaths::Character(Row), *Asset);
				return FPackageName::DoesPackageExist(Pkg) ? TSoftObjectPtr<UTexture2D>(FSoftObjectPath(Pkg + TEXT(".") + Asset)) : TSoftObjectPtr<UTexture2D>();
			};
			Co.StoryBubbleNamePlate = Plate(TEXT("stbubble"));
			Co.StoryBigNamePlate = Plate(TEXT("stbig"));
			Plates += Co.StoryNamePlate.IsNull() ? 0 : 1;
		}
		for (int32 C = A.Costumes.Num(); C < 4; ++C)
		{
			if (FPackageName::DoesPackageExist(FString::Printf(TEXT("%s/UI/txt_stname_%d_%d"), *NMPaths::Character(Row), Id, C)))
			{
				Rep.Bad(FString::Printf(TEXT("%s: a name plate for costume %d, which the character has not got"), *Row, C + 1));
			}
		}
		Changed += SaveAsset(D) ? 1 : 0;
	}
	int32 Checked = 0;
	for (const TSoftObjectPtr<UNMWrestlerData>& Soft : Roster->Wrestlers)
	{
		FString Row = Soft.GetAssetName();
		Row.RemoveFromStart(TEXT("CH_"));
		const int32 Id = NMStoryRoster::IdOfRow(Row);
		for (int32 Type = 0; Type < 4; ++Type)
		{
			const int32 Want = (Id == 0x704 && (Type & 1) && PartnerOdd.Contains(Id)) ? PartnerOdd[Id] : Partner.Contains(Id) ? Partner[Id] : 0;
			const int32 Got = UNMStoryDatabase::StoryPartnerOf(Id | Type << 12);
			const UNMWrestlerData* D = Soft.LoadSynchronous();
			if (D && Type < D->Attributes.Costumes.Num() && (Got & 0x3FFF) != (Want & 0x3FFF))
			{
				Rep.Bad(FString::Printf(TEXT("%s Type %d: story partner 0x%X, NM's table says 0x%X"), *Row, Type, Got, Want));
			}
			++Checked;
		}
	}
	Rep.Say(FString::Printf(TEXT("characters: %d saved, %d rival / second links, %d name plates, %d partner lookups checked"), Changed, Links, Plates, Checked));
	return Rep.Text();
}
