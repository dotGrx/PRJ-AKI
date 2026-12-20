
#include "NMStoryTestCommandlet.h"

#include "Core/NMData.h"
#include "Core/NMGameInstance.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Match/NMMatchRules.h"
#include "Story/NMStoryEngine.h"
#include "NMStoryRaw.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMStoryTest, Log, All);

UNMStoryTestCommandlet::UNMStoryTestCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

namespace
{
	struct FRig
	{
		FNMStoryBlackboard BB;
		FNMMatchSetup Setup;
		FNMStoryRandom Rand;
		UNMSaveGame* Save = nullptr;
		TMap<int32, int32> Champions;

		FRig()
		{
			Save = NewObject<UNMSaveGame>();
			Save->AddToRoot();
			Save->Normalize();
			BB.Save = Save;
			Rand.Seed(1);
		}
		~FRig()
		{
			Save->RemoveFromRoot();
		}
	};

	TArray<int32> Ints(const TSharedPtr<FJsonObject>& O, const TCHAR* Field)
	{
		TArray<int32> Out;
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O->TryGetArrayField(Field, A))
		{
			for (const TSharedPtr<FJsonValue>& V : *A)
			{
				Out.Add(int32(int64(V->AsNumber())));
			}
		}
		return Out;
	}

	TSharedRef<FJsonValue> Num(int64 V) { return MakeShared<FJsonValueNumber>(double(V)); }
	TSharedRef<FJsonValue> Arr(const TArray<int64>& V)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (int64 X : V)
		{
			A.Add(Num(X));
		}
		return MakeShared<FJsonValueArray>(A);
	}
	TSharedRef<FJsonValue> Block(const FNMBodyCondition& B)
	{
		return Arr({ B.Bytes[0], B.Bytes[1], B.Bytes[2], B.Bytes[3], B.Bytes[4], B.Bytes[5], B.Bytes[6], B.Bytes[7] });
	}
	TSharedRef<FJsonValue> Rec(const FNMStoryStageResult& R)
	{
		return Arr({ R.Word(0), R.Word(1), R.Word(2), R.Word(3), R.MatchType, R.Result });
	}

	void SetSeen(UNMSaveGame* S, const UNMStoryDatabase* Data, int32 Title, const FString& How)
	{
		S->ChaptersSeen.Init(0, UNMSaveGame::NumChaptersSeenBytes);
		const UNMStoryGraph* T = Data->GetTitle(Title);
		if (!T || How == TEXT("none"))
		{
			return;
		}
		const TArray<const UNMStoryChapterNode*> Chapters = T->Chapters();
		for (int32 I = 0; I < Chapters.Num(); I += How == TEXT("all") ? 1 : 2)
		{
			const int32 C = Chapters[I]->Number;
			S->ChaptersSeen[C >> 3] |= uint8(1 << (C & 7));
		}
	}

	void LoadEnd(FRig& R, const UNMStoryDatabase* Data, const TSharedPtr<FJsonObject>& E)
	{
		R.BB.KindWord = int32(E->GetNumberField(TEXT("kind")));
		R.Setup.Decision = int32(int64(E->GetNumberField(TEXT("decision"))));
		R.Setup.WinnerTeam = -1;
		R.Setup.ResultMinutes = int32(E->GetNumberField(TEXT("minutes")));
		R.Setup.Facts.bValid = true;
		R.Setup.Facts.EndVenue = int32(E->GetNumberField(TEXT("venue")));
		const TArray<int32> H = Ints(E, TEXT("hits")), W = Ints(E, TEXT("whits")), El = Ints(E, TEXT("elims")), Sl = Ints(E, TEXT("slots"));
		for (int32 I = 0; I < 16; ++I)
		{
			R.Setup.Facts.Hits[I] = H[I];
			R.Setup.Facts.WeaponHits[I] = W[I];
		}
		R.Setup.Facts.EndBits = int32(E->GetNumberField(TEXT("endbits")));
		R.BB.EntrantCount = int32(E->GetNumberField(TEXT("entrants")));
		for (int32 K = 0; K < 4; ++K)
		{
			R.Setup.Facts.RumbleEliminationsMade[K] = El[K];
			R.BB.Slots[K].Id = Sl[K];
		}
		R.BB.Choice = int32(E->GetNumberField(TEXT("choice")));
		R.BB.Title = int32(E->GetNumberField(TEXT("title")));
		R.BB.Cast(0).Id = int32(E->GetNumberField(TEXT("player")));
		R.BB.Cast(2).Id = int32(E->GetNumberField(TEXT("rival")));
		SetSeen(R.Save, Data, R.BB.Title, E->GetStringField(TEXT("seen")));
	}

	FString Who(const FNMStoryEngine& E, int32 Id, int32 Type)
	{
		if (Id <= 0 || Id == 0xFFF || Id == 0xFFFF)
		{
			return TEXT("-");
		}
		const FString Row = NMStoryRoster::RowOfId(Id);
		return FString::Printf(TEXT("0x%03X%s [%s]"), Id, Type > 0 ? *FString::Printf(TEXT(" (Type %d)"), Type + 1) : TEXT(""), Row.IsEmpty() ? TEXT("no row") : *Row);
	}

	/** A plain story at a chapter: its title started as Select would (The Rock, with Steve Austin as Tag Team partner), then the chapter. */
	void PlainStory(FNMStoryEngine& E, int32 Chapter, const FString& Player, const FString& Rival, int32 Choice)
	{
		const int32 Title = E.Data->TitleOf(Chapter);
		FNMStoryCast P0, P1;
		P0.Row = Player.IsEmpty() ? FString(TEXT("TheRock")) : Player;
		P1.Row = TEXT("SteveAustin");
		E.StartStory(Title, P0, P1);
		if (!Rival.IsEmpty())
		{
			FNMStoryCast R;
			if (FNMStoryBlackboard::CastFromText(Rival, R))
			{
				E.BB.Cast(2) = R;
			}
		}
		E.EnterChapter(Chapter);
		E.BB.Stage = (E.Data->TitleStageOf(Chapter) & 0xF) + 1;
		E.BB.Choice = Choice;
	}

	void PrintSetup(FNMStoryEngine& E, int32 Chapter)
	{
		const UNMStoryChapterNode* Ch = E.Data->FindChapter(Chapter);
		const FNMStoryBlackboard& B = E.BB;
		UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST cast %d \"%s\": type %d kind 0x%X entrants %d, arena %d venue %d (port start venue %d), belt %d, doors %d, rule bits %d, rules %s, cpu %d, entrances %d -> port 0x%X"),
			Chapter, *Ch->Title.ToString(), int32(Ch->Match.Type), B.KindWord, B.EntrantCount, B.Arena, B.Venue, E.Setup.StartVenue, B.BeltOnLine, Ch->Match.bDoorsClosed,
			B.RuleBits, *Ch->Match.Rules.Describe(), int32(Ch->Match.CpuLevel), E.Setup.Entrances, E.Setup.MatchFlags);
		UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST cast %d story: player %s, partner %s, rival %s, rival's partner %s"), Chapter,
			*Who(E, B.Cast(0).Id, B.Cast(0).Costume), *Who(E, B.Cast(1).Id, B.Cast(1).Costume), *Who(E, B.Cast(2).Id, B.Cast(2).Costume),
			*Who(E, B.Cast(3).Id, B.Cast(3).Costume));
		const int32 N = FMath::Min(B.EntrantCount, 4);
		for (int32 K = 0; K < 4; ++K)
		{
			const FNMStoryMatchSlot& S = B.Slots[K];
			if (K >= N && S.Id < 0)
			{
				continue;
			}
			const FNMBodyCondition& C = S.Start;
			UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST cast %d slot %d: %s ctrl %d cpu %d start {%d %d %d %d %d %d} belt %d gate 0x%X (%s)"), Chapter, K,
				*Who(E, S.Id, S.Type), S.Controller, S.CpuLevel, C.Bytes[0], C.Bytes[1], C.Bytes[2], C.Bytes[3], C.Bytes[4], C.Bytes[5], B.BeltCarried[K] - 1,
				B.RunInGate[K], Ch->Match.Cast.IsValidIndex(K) ? *Ch->Match.Cast[K].Describe() : TEXT("(list)"));
		}
		if (B.KindWord & 0x200 && B.EntrantCount > 4)
		{
			TArray<FString> L;
			for (int32 I = 0; I < B.EntrantCount; ++I)
			{
				L.Add(FString::Printf(TEXT("%s/cpu %d"), *Who(E, B.Entrants[I].Id, B.Entrants[I].Type), B.Entrants[I].CpuLevel));
			}
			UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST cast %d entrants: %s"), Chapter, *FString::Join(L, TEXT(", ")));
		}
	}
}

int32 UNMStoryTestCommandlet::Main(const FString& Params)
{
	const UNMStoryDatabase* Data = UNMStoryDatabase::Get();
	if (!Data || Data->Titles.Num() != 8 || Data->Scenes.Num() == 0)
	{
		UE_LOG(LogNMStoryTest, Error, TEXT("NMSTORYTEST no story data (run the import: PRJAKI_ONLY=story)"));
		return 1;
	}
	FString In, Out, CastList;
	FParse::Value(*Params, TEXT("scenarios="), In);
	FParse::Value(*Params, TEXT("out="), Out);
	FParse::Value(*Params, TEXT("cast="), CastList, false);

	if (FParse::Param(*Params, TEXT("feed")))
	{
		FRig R;
		FNMStoryEngine E(Data, R.BB, R.Setup, R.Rand);
		int32 Chapter = 1, Choice = 0, Minutes = 0, Venue = -1;
		FString Player, Rival, Dec, Bits, Hits;
		FParse::Value(*Params, TEXT("chapter="), Chapter);
		FParse::Value(*Params, TEXT("choice="), Choice);
		FParse::Value(*Params, TEXT("player="), Player);
		FParse::Value(*Params, TEXT("rival="), Rival);
		FParse::Value(*Params, TEXT("decision="), Dec);
		FParse::Value(*Params, TEXT("minutes="), Minutes);
		FParse::Value(*Params, TEXT("venue="), Venue);
		FParse::Value(*Params, TEXT("bits="), Bits);
		FParse::Value(*Params, TEXT("hits="), Hits, false);
		PlainStory(E, Chapter, Player, Rival, Choice);
		const bool bPlayed = E.MatchPlayed();
		if (bPlayed)
		{
			E.SetUpMatch();
			PrintSetup(E, Chapter);
		}
		R.Setup.Decision = bPlayed ? int32(FParse::HexNumber(*Dec.Replace(TEXT("0x"), TEXT("")))) : 0;
		R.Setup.ResultMinutes = Minutes;
		R.Setup.Facts.bValid = true;
		R.Setup.Facts.EndVenue = Venue;
		R.Setup.Facts.EndBits = int32(FParse::HexNumber(*Bits.Replace(TEXT("0x"), TEXT(""))));
		TArray<FString> HitParts;
		Hits.ParseIntoArray(HitParts, TEXT(","));
		for (int32 I = 0; I < HitParts.Num() && I < 16; ++I)
		{
			R.Setup.Facts.WeaponHits[I] = FCString::Atoi(*HitParts[I]);
		}
		const int32 State = E.AfterMatch();
		for (const FNMStoryEventInfo& I : E.Events)
		{
			if (I.Event == ENMStoryEvent::BranchTaken || I.Event == ENMStoryEvent::TitleChanged || I.Event == ENMStoryEvent::Unlocked)
			{
				const int32 V = I.Event == ENMStoryEvent::BranchTaken ? NMStoryRaw::RowOf(Chapter, I.Value - 1) : I.Value;
				UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST feed %d: %s %d (0x%X) %s"), Chapter, *StaticEnum<ENMStoryEvent>()->GetNameStringByValue(int64(I.Event)), V, V, *I.Text);
			}
		}
		UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST feed %d: %s, decision 0x%X, choice %d -> state %d, next chapter %d, post scene %d, gain %d, rival %s"), Chapter,
			bPlayed ? TEXT("played") : TEXT("skipped for the choice"), R.Setup.Decision, Choice, State, R.BB.NextChapter, R.BB.PendingScene, R.BB.Gain,
			*Who(E, R.BB.Rival(), R.BB.Cast(2).Costume));
		return 0;
	}

	if (!In.IsEmpty())
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *In) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			UE_LOG(LogNMStoryTest, Error, TEXT("NMSTORYTEST could not read %s"), *In);
			return 1;
		}
		TSharedRef<FJsonObject> Res = MakeShared<FJsonObject>();
		{
			TArray<TSharedPtr<FJsonValue>> A;
			for (const TSharedPtr<FJsonValue>& V : Root->GetArrayField(TEXT("words")))
			{
				const TSharedPtr<FJsonObject> S = V->AsObject();
				FRig R;
				FNMStoryEngine E(Data, R.BB, R.Setup, R.Rand);
				LoadEnd(R, Data, S->GetObjectField(TEXT("end")));
				const uint32 Word = uint32(int64(S->GetNumberField(TEXT("word"))));
				const FNMStoryMatchView View = E.View();
				TArray<TObjectPtr<UNMStoryCondition>> Conds;
				NMStoryConditions::ConditionsOf(Word, GetTransientPackage(), Conds);
				uint32 Typed = 0;
				for (const UNMStoryCondition* C : Conds)
				{
					Typed |= C->Word();
				}
				const bool bHolds = NMStoryConditions::WordHolds(Typed, NMStoryConditions::ResultCode(View), View);
				A.Add(MakeShared<FJsonValueBoolean>(bHolds));
			}
			Res->SetArrayField(TEXT("words"), A);
		}
		{
			TArray<TSharedPtr<FJsonValue>> A;
			for (const TSharedPtr<FJsonValue>& V : Root->GetArrayField(TEXT("chapters")))
			{
				const TSharedPtr<FJsonObject> S = V->AsObject();
				const TSharedPtr<FJsonObject> En = S->GetObjectField(TEXT("end"));
				FRig R;
				FNMStoryEngine E(Data, R.BB, R.Setup, R.Rand);
				E.bResolveRows = false;
				LoadEnd(R, Data, En);
				R.BB.Record.Chapter = int32(S->GetNumberField(TEXT("chapter")));
				R.BB.Stage = int32(En->GetNumberField(TEXT("stage")));
				R.BB.Retries = int32(En->GetNumberField(TEXT("retries")));
				const TArray<int32> Part = Ints(En, TEXT("part")), PType = Ints(En, TEXT("ptype")), Sl = Ints(En, TEXT("slots"));
				for (int32 K = 0; K < 8; ++K)
				{
					R.BB.Cast(K).Id = Part[K];
					R.BB.Cast(K).Costume = PType[K];
				}
				const TArray<TSharedPtr<FJsonValue>>& Recs = En->GetArrayField(TEXT("stage_rec"));
				for (int32 K = 0; K < 10; ++K)
				{
					const TArray<TSharedPtr<FJsonValue>>& X = Recs[K]->AsArray();
					FNMStoryStageResult& SR = R.BB.Record.StageResults[K];
					for (int32 P = 0; P < 4; ++P)
					{
						const int32 W = int32(X[P]->AsNumber());
						SR.Participants[P].Id = W & 0xFFF;
						SR.Participants[P].Costume = (W >> 12) & 3;
					}
					SR.MatchType = int32(X[4]->AsNumber());
					SR.Result = int32(X[5]->AsNumber());
				}
				const TArray<int32> Last = Ints(En, TEXT("lastout")), EI = Ints(En, TEXT("ent_index"));
				for (int32 K = 0; K < 4; ++K)
				{
					R.BB.Slots[K].Id = Sl[K] >= 0 ? Sl[K] & 0xFFF : -1;
					R.BB.Slots[K].Type = Sl[K] >= 0 ? (Sl[K] >> 12) & 3 : -1;
					R.Setup.RumbleResult[K].LastOutSeconds = Last[K];
					R.Setup.RumbleResult[K].EntrantIndex = EI[K];
				}
				for (int32 I = 0; I < 101; ++I)
				{
					R.BB.Entrants[I].Id = I < 4 && Sl[I] >= 0 ? Sl[I] & 0xFFF : 0x100 + I;
					R.BB.Entrants[I].Type = I & 3;
				}
				const TArray<TSharedPtr<FJsonValue>>& Blocks = En->GetArrayField(TEXT("blocks_end"));
				for (int32 K = 0; K < 4; ++K)
				{
					const TArray<TSharedPtr<FJsonValue>>& X = Blocks[K]->AsArray();
					for (int32 I = 0; I < 8; ++I)
					{
						R.Setup.Facts.EndCondition[K].Bytes[I] = uint8(X[I]->AsNumber());
					}
				}
				const int32 State = E.AfterMatch();
				int32 Row = -1, Unlock = -1;
				for (const FNMStoryEventInfo& I : E.Events)
				{
					Row = I.Event == ENMStoryEvent::BranchTaken ? NMStoryRaw::RowOf(R.BB.Record.Chapter, I.Value - 1) : Row;
					Unlock = I.Event == ENMStoryEvent::Unlocked ? I.Value : Unlock;
				}
				TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
				O->SetNumberField(TEXT("row"), Row);
				O->SetNumberField(TEXT("state"), State);
				O->SetNumberField(TEXT("unlock"), Unlock);
				O->SetNumberField(TEXT("gain"), State == NMStoryState::Prize ? R.BB.Gain : 0);
				O->SetField(TEXT("rec"), Rec(R.BB.Record.StageResults[FMath::Clamp(R.BB.Stage - 1, 0, 9)]));
				O->SetField(TEXT("rival"), Arr({ R.BB.Cast(2).Id, R.BB.Cast(2).Costume }));
				O->SetField(TEXT("rivalp"), Arr({ R.BB.Cast(3).Id, R.BB.Cast(3).Costume }));
				O->SetField(TEXT("prev"), Arr({ R.BB.Cast(4).Id, R.BB.Cast(4).Costume }));
				O->SetArrayField(TEXT("blocks"), { Block(R.BB.Record.Condition[0]), Block(R.BB.Record.Condition[1]) });
				A.Add(MakeShared<FJsonValueObject>(O));
			}
			Res->SetArrayField(TEXT("chapters"), A);
		}
		{
			TArray<TSharedPtr<FJsonValue>> A;
			for (const TSharedPtr<FJsonValue>& V : Root->GetArrayField(TEXT("setups")))
			{
				const TSharedPtr<FJsonObject> S = V->AsObject();
				FRig R;
				FNMStoryEngine E(Data, R.BB, R.Setup, R.Rand);
				E.bResolveRows = false;
				R.BB.Record.Chapter = int32(S->GetNumberField(TEXT("chapter")));
				R.BB.Title = int32(S->GetNumberField(TEXT("title")));
				R.BB.Stage = int32(S->GetNumberField(TEXT("stage")));
				R.Rand.State = uint32(int64(S->GetNumberField(TEXT("seed"))));
				R.BB.KindWord = int32(S->GetNumberField(TEXT("kind_before")));
				const TArray<int32> Part = Ints(S, TEXT("part")), PType = Ints(S, TEXT("ptype"));
				for (int32 K = 0; K < 8; ++K)
				{
					R.BB.Cast(K).Id = Part[K];
					R.BB.Cast(K).Costume = PType[K];
				}
				const TArray<TSharedPtr<FJsonValue>>& Recs = S->GetArrayField(TEXT("stage_rec"));
				for (int32 K = 0; K < 10; ++K)
				{
					const TArray<TSharedPtr<FJsonValue>>& X = Recs[K]->AsArray();
					FNMStoryStageResult& SR = R.BB.Record.StageResults[K];
					for (int32 P = 0; P < 4; ++P)
					{
						const int32 W = int32(X[P]->AsNumber());
						SR.Participants[P].Id = W & 0xFFF;
						SR.Participants[P].Costume = (W >> 12) & 3;
					}
					SR.MatchType = int32(X[4]->AsNumber());
					SR.Result = int32(X[5]->AsNumber());
				}
				const TArray<TSharedPtr<FJsonValue>>& Bl = S->GetArrayField(TEXT("blocks"));
				for (int32 K = 0; K < 2; ++K)
				{
					const TArray<TSharedPtr<FJsonValue>>& X = Bl[K]->AsArray();
					for (int32 I = 0; I < 8; ++I)
					{
						R.BB.Record.Condition[K].Bytes[I] = uint8(X[I]->AsNumber());
					}
				}
				E.SetUpMatch();
				const FNMStoryBlackboard& B = R.BB;
				TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
				O->SetNumberField(TEXT("kind"), B.KindWord);
				O->SetNumberField(TEXT("entrants"), B.EntrantCount);
				O->SetNumberField(TEXT("belt"), B.BeltOnLine);
				O->SetNumberField(TEXT("arena"), B.Arena);
				O->SetNumberField(TEXT("venue"), B.Venue);
				O->SetNumberField(TEXT("rulebits"), B.RuleBits);
				TArray<TSharedPtr<FJsonValue>> Slots, Starts, List;
				for (int32 K = 0; K < 4; ++K)
				{
					Slots.Add(Arr({ B.Slots[K].Id, B.Slots[K].Type, B.Slots[K].Controller, B.Slots[K].CpuLevel }));
					Starts.Add(Block(B.Slots[K].Start));
				}
				for (int32 I = 0; I < B.EntrantCount && I < 101; ++I)
				{
					List.Add(Arr({ B.Entrants[I].Id, B.Entrants[I].Type, B.Entrants[I].CpuLevel }));
				}
				O->SetArrayField(TEXT("slots"), Slots);
				O->SetArrayField(TEXT("blocks"), Starts);
				O->SetField(TEXT("belt_carried"), Arr({ B.BeltCarried[0], B.BeltCarried[1], B.BeltCarried[2], B.BeltCarried[3] }));
				O->SetField(TEXT("gates"), Arr({ B.RunInGate[0], B.RunInGate[1], B.RunInGate[2], B.RunInGate[3] }));
				O->SetArrayField(TEXT("entrant_list"), List);
				O->SetField(TEXT("rec"), Rec(B.Record.StageResults[FMath::Clamp(B.Stage - 1, 0, 9)]));
				O->SetNumberField(TEXT("rng"), double(R.Rand.State));
				A.Add(MakeShared<FJsonValueObject>(O));
			}
			Res->SetArrayField(TEXT("setups"), A);
		}
		{
			TArray<TSharedPtr<FJsonValue>> A;
			for (const TSharedPtr<FJsonValue>& V : Root->GetArrayField(TEXT("starts")))
			{
				const TSharedPtr<FJsonObject> S = V->AsObject();
				FRig R;
				FNMStoryEngine E(Data, R.BB, R.Setup, R.Rand);
				E.bResolveRows = false;
				for (const TPair<FString, TSharedPtr<FJsonValue>>& C : S->GetObjectField(TEXT("champions"))->Values)
				{
					R.Champions.Add(FCString::Atoi(*C.Key), int32(C.Value->AsNumber()));
				}
				E.TestChampions = &R.Champions;
				FNMStoryCast P0, P1;
				const int32 A0 = int32(S->GetNumberField(TEXT("pick0"))), A1 = int32(S->GetNumberField(TEXT("pick1")));
				P0.Id = A0 & 0xFFF;
				P0.Costume = (A0 >> 12) & 3;
				P1.Id = A1 & 0xFFF;
				P1.Costume = (A1 >> 12) & 3;
				E.StartStory(int32(S->GetNumberField(TEXT("title"))), P0, P1);
				TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
				O->SetNumberField(TEXT("chapter"), R.BB.Record.Chapter);
				O->SetField(TEXT("part"), Arr({ R.BB.Cast(0).Id, R.BB.Cast(1).Id, R.BB.Cast(2).Id, R.BB.Cast(3).Id }));
				O->SetField(TEXT("ptype"), Arr({ R.BB.Cast(0).Costume, R.BB.Cast(1).Costume, R.BB.Cast(2).Costume, R.BB.Cast(3).Costume }));
				A.Add(MakeShared<FJsonValueObject>(O));
			}
			Res->SetArrayField(TEXT("starts"), A);
		}
		FString OutText;
		FJsonSerializer::Serialize(Res, TJsonWriterFactory<>::Create(&OutText));
		const bool bOk = FFileHelper::SaveStringToFile(OutText, *Out);
		UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST scenarios: %d words, %d chapters, %d set-ups, %d starts -> %s%s"), Root->GetArrayField(TEXT("words")).Num(),
			Root->GetArrayField(TEXT("chapters")).Num(), Root->GetArrayField(TEXT("setups")).Num(), Root->GetArrayField(TEXT("starts")).Num(), *Out,
			bOk ? TEXT("") : TEXT(" (not written)"));
		return bOk ? 0 : 1;
	}

	if (!CastList.IsEmpty())
	{
		TArray<FString> Parts;
		CastList.ParseIntoArray(Parts, TEXT(","));
		FString Player, Rival;
		FParse::Value(*Params, TEXT("player="), Player);
		FParse::Value(*Params, TEXT("rival="), Rival);
		for (const FString& P : Parts)
		{
			FRig R;
			R.Rand.Seed(7);
			FNMStoryEngine E(Data, R.BB, R.Setup, R.Rand);
			const int32 Chapter = FCString::Atoi(*P);
			if (!Data->FindChapter(Chapter))
			{
				continue;
			}
			PlainStory(E, Chapter, Player, Rival, 0);
			E.SetUpMatch();
			PrintSetup(E, Chapter);
		}
		return 0;
	}

	int32 Uncarried = 0, Chapters = 0, Rows = 0, WordMismatch = 0, NoDefault = 0, SetupsOk = 0, Slots = 0, SlotsWithRow = 0, Problems = 0, Entrants = 0, EntrantsWithRow = 0;
	TMap<int32, int32> Missing, NoBody;
	TMap<int32, int32> RowsTaken;
	int32 SlotsWithBody = 0;
	TArray<int32> Playable;   // Chapters whose every slot has a body and a moveset.
	const UNMRosterData* Roster = UNMRosterData::Get();
	auto HasBody = [Roster](int32 Id)
	{
		const FString Row = NMStoryRoster::RowOfId(Id);
		const UNMWrestlerData* W = Roster && !Row.IsEmpty() ? Roster->FindWrestler(Row) : nullptr;
		return W && W->Moveset && W->Attributes.HasBody();
	};
	TMap<FString, int32> Kinds;
	const bool bRaw = NMStoryRaw::Load();
	for (const UNMStoryGraph* T : Data->Titles)
	{
		for (const UNMStoryChapterNode* ChNode : T->Chapters())
		{
			const UNMStoryChapterNode& Ch = *ChNode;
			++Chapters;
			const TArray<int32> NMRows = bRaw ? NMStoryRaw::RowsOf(Ch.Number) : TArray<int32>();
			if (bRaw && NMRows.Num() != Ch.Outcomes.Num())
			{
				++WordMismatch;
				UE_LOG(LogNMStoryTest, Warning, TEXT("NMSTORYTEST chapter %d: %d outcomes, NM has %d rows"), Ch.Number, Ch.Outcomes.Num(), NMRows.Num());
			}
			for (int32 K = 0; K < Ch.Outcomes.Num(); ++K)
			{
				++Rows;
				const UNMStoryOutcomeNode* O = Ch.Outcomes[K];
				const uint32 Tested = 0x73F77u | 0xFFF00000u;
				bool bNMDefault = false;
				const uint32 NMWord = NMRows.IsValidIndex(K) ? NMStoryRaw::WordOfRow(NMRows[K], &bNMDefault) : 0;
				if (bRaw && O && (O->IsOtherwise() != bNMDefault || (!bNMDefault && O->Word() != (NMWord & Tested))))
				{
					++WordMismatch;
					UE_LOG(LogNMStoryTest, Warning, TEXT("NMSTORYTEST chapter %d outcome %d: conditions 0x%X != NM row %d's word 0x%X"), Ch.Number, K + 1,
						O->Word(), NMRows.IsValidIndex(K) ? NMRows[K] : -1, NMWord);
				}
			}
			const int32 Otherwise = Ch.Outcomes.IndexOfByPredicate([](const UNMStoryOutcomeNode* O) { return O && O->IsOtherwise(); });
			if (Otherwise != Ch.Outcomes.Num() - 1)
			{
				++NoDefault;
				UE_LOG(LogNMStoryTest, Warning, TEXT("NMSTORYTEST chapter %d: no Otherwise outcome at the end"), Ch.Number);
			}
			FRig R;
			R.Rand.Seed(7);
			FNMStoryEngine E(Data, R.BB, R.Setup, R.Rand);
			PlainStory(E, Ch.Number, FString(), FString(), 0);
			E.SetUpMatch();
			const FNMMatchSetup& S = R.Setup;
			const int32 Want = Data->EntrantsOf(Ch.Match.Type);
			TArray<FString> Bad;
			if (!S.bActive || S.StoryChapter != Ch.Number || (uint32(S.MatchFlags) & NMMatchType::Championship) == 0)
			{
				Bad.Add(TEXT("not a story set-up"));
			}
			if (R.BB.KindWord == 0)
			{
				Bad.Add(TEXT("no kind"));
			}
			if (Want < 5 ? R.BB.EntrantCount != Want : R.BB.EntrantCount < 5)
			{
				Bad.Add(FString::Printf(TEXT("entrants %d (want %d)"), R.BB.EntrantCount, Want));
			}
			const int32 V = R.BB.Venue;
			const int32 Arena = int32(Ch.Match.Arena), Belt = int32(Ch.Match.TitleOnTheLine) - 1;
			if (!(V == Arena || (V >= 20 && V <= 24) || V == Arena + 10))
			{
				Bad.Add(FString::Printf(TEXT("venue %d"), V));
			}
			if (S.Belt != Belt)
			{
				Bad.Add(FString::Printf(TEXT("belt %d (want %d)"), S.Belt, Belt));
			}
			bool bCarried = Belt < 0;
			for (int32 K = 0; K < 4; ++K)
			{
				bCarried |= S.BeltCarried[K] == Belt;
			}
			if (!bCarried)
			{
				++Uncarried;   // NM's rule: only the rival's slots carry the rival.
			}
			const bool bRumbleList = (R.BB.KindWord & 0x200) && R.BB.EntrantCount > 4;
			const int32 N = bRumbleList ? 4 : R.BB.EntrantCount;
			bool bAllBodies = !bRumbleList;
			for (int32 K = 0; K < N; ++K)
			{
				const FNMStoryMatchSlot& M = R.BB.Slots[K];
				if (M.Id <= 0)
				{
					// An empty slot: a cast row's 0, or a participant the plain story has not set.
					bAllBodies &= Ch.Match.Cast.IsValidIndex(K) && Ch.Match.Cast[K].Code(0, Data) == 0;
					continue;
				}
				++Slots;
				if (!NMStoryRoster::RowOfId(M.Id).IsEmpty())
				{
					++SlotsWithRow;
				}
				else
				{
					Missing.FindOrAdd(M.Id)++;
				}
				if (HasBody(M.Id))
				{
					++SlotsWithBody;
				}
				else
				{
					NoBody.FindOrAdd(M.Id)++;
					bAllBodies = false;
				}
			}
			if (bAllBodies)
			{
				Playable.Add(Ch.Number);
			}
			for (int32 I = 0; bRumbleList && I < R.BB.EntrantCount; ++I)
			{
				++Entrants;
				EntrantsWithRow += NMStoryRoster::RowOfId(R.BB.Entrants[I].Id).IsEmpty() ? 0 : 1;
			}
			Kinds.FindOrAdd(FString::Printf(TEXT("0x%X"), R.BB.KindWord))++;
			if (Bad.Num())
			{
				++Problems;
				UE_LOG(LogNMStoryTest, Warning, TEXT("NMSTORYTEST chapter %d set-up: %s"), Ch.Number, *FString::Join(Bad, TEXT("; ")));
			}
			else
			{
				++SetupsOk;
			}
			static const int32 Decisions[] = { 0, 0x4011, 0x4012, 0x2011, 0x2012, 0x20012, 0x80021, 0x10012, 0x4211, 0x4122, 0x4041, 0x4024, 0x4014, 0x2210, 0x1000011 };
			for (const int32 D : Decisions)
			{
				for (int32 Minutes = 1; Minutes <= 6; Minutes += 2)
				{
					for (int32 Choice = 0; Choice < 3; ++Choice)
					{
						for (int32 Extra = 0; Extra < 3; ++Extra)
						{
							FNMStoryBlackboard B2 = R.BB;
							FNMMatchSetup S2 = R.Setup;
							FNMStoryRandom R2 = R.Rand;
							FNMStoryEngine E2(Data, B2, S2, R2);
							E2.bResolveRows = false;
							B2.Choice = Choice;
							S2.Decision = D;
							S2.ResultMinutes = Minutes;
							S2.Facts.bValid = true;
							S2.Facts.EndVenue = Extra == 1 ? 0x17 : Arena;
							S2.Facts.EndBits = Extra == 2 ? 0x7C : 0;
							for (int32 I = 0; I < 16; ++I)
							{
								S2.Facts.WeaponHits[I] = Extra * 6;
								S2.Facts.Hits[I] = Extra;
								S2.Facts.RumbleEliminationsMade[I & 3] = Extra * 4;
							}
							SetSeen(R.Save, Data, B2.Title, Extra == 2 ? TEXT("all") : TEXT("none"));
							const int32 I = E2.SelectBranch();
							if (Ch.Outcomes.IsValidIndex(I))
							{
								RowsTaken.FindOrAdd(Ch.Number * 64 + I)++;
							}
						}
					}
				}
			}
		}
	}
	UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST data: %d chapters, %d outcomes, %d differing from NM's rows (raw tables %s), %d chapters without an Otherwise last"),
		Chapters, Rows, WordMismatch, bRaw ? TEXT("read") : TEXT("NOT read"), NoDefault);
	UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST set-ups: %d of %d valid (kind, entrants, venue, belt), %d with a problem; %d with a title on the line that no slot carries (the rival not in the match)"),
		SetupsOk, Chapters, Problems, Uncarried);
	TArray<FString> KindText;
	for (const TPair<FString, int32>& K : Kinds)
	{
		KindText.Add(FString::Printf(TEXT("%s x%d"), *K.Key, K.Value));
	}
	UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST kinds: %s"), *FString::Join(KindText, TEXT(", ")));
	UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST rows: %d of %d match slots have a roster row in the port; Royal Rumble list entrants %d of %d"), SlotsWithRow, Slots,
		EntrantsWithRow, Entrants);
	Missing.ValueSort([](int32 A, int32 B) { return A > B; });
	TArray<FString> MissingText;
	for (const TPair<int32, int32>& M : Missing)
	{
		MissingText.Add(FString::Printf(TEXT("0x%03X x%d"), M.Key, M.Value));
	}
	UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST no roster row (%d wrestlers): %s"), Missing.Num(), *FString::Join(MissingText, TEXT(", ")));
	NoBody.ValueSort([](int32 A, int32 B) { return A > B; });
	TArray<FString> NoBodyText, PlayableText;
	for (const TPair<int32, int32>& M : NoBody)
	{
		NoBodyText.Add(FString::Printf(TEXT("%s x%d"), *NMStoryRoster::RowOfId(M.Key), M.Value));
	}
	for (const int32 C : Playable)
	{
		PlayableText.Add(FString::FromInt(C));
	}
	UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST bodies: %d of %d match slots cast a wrestler with a body and a moveset now; %d wrestlers have stats only: %s"),
		SlotsWithBody, Slots, NoBody.Num(), *FString::Join(NoBodyText, TEXT(", ")));
	UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST chapters playable now from a plain story (every cast slot filled with a body and a moveset, The Rock the player): %d: %s"), Playable.Num(),
		*FString::Join(PlayableText, TEXT(" ")));
	UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST evaluator grid: %d of %d outcomes taken at least once"), RowsTaken.Num(), Rows);
	TArray<int32> RosterIds = NMStoryRoster::RosterIds();
	TArray<FString> RosterText;
	for (const int32 Id : RosterIds)
	{
		RosterText.Add(FString::Printf(TEXT("0x%X=%s"), Id, *NMStoryRoster::RowOfId(Id)));
	}
	UE_LOG(LogNMStoryTest, Display, TEXT("NMSTORYTEST the port's roster ids: %s"), *FString::Join(RosterText, TEXT(" ")));
	return WordMismatch == 0 && NoDefault == 0 && Problems == 0 ? 0 : 1;
}
