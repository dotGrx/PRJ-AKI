
#include "Story/NMStoryBlackboard.h"

#include "Core/NMGameInstance.h"
#include "Story/NMStoryEngine.h"

FNMStoryBlackboard::FNMStoryBlackboard()
{
	ResetEntrants();
}

void FNMStoryBlackboard::ResetEntrants()
{
	if (Entrants.Num() != 101)
	{
		Entrants.SetNum(101);
	}
	for (FNMStoryEntrant& E : Entrants)
	{
		E.Id = 0xFFFF;
	}
}

FString FNMStoryBlackboard::CastToText(const FNMStoryCast& C)
{
	if (C.IsEmpty())
	{
		return FString(TEXT("-"));
	}
	return C.Row.IsEmpty() ? FString::Printf(TEXT("#%03X:%d"), C.Id & 0xFFF, C.Costume) : FString::Printf(TEXT("%s:%d"), *C.Row, C.Costume);
}

bool FNMStoryBlackboard::CastFromText(const FString& Text, FNMStoryCast& Out)
{
	FString T = Text.TrimStartAndEnd();
	if (T.IsEmpty() || T == TEXT("-"))
	{
		Out = FNMStoryCast();
		return true;
	}
	FString Who = T, Costume;
	T.Split(TEXT(":"), &Who, &Costume);
	if (Costume.IsEmpty())
	{
		Who = T;
	}
	FNMStoryCast C;
	C.Costume = Costume.IsEmpty() ? 0 : FCString::Atoi(*Costume) & 3;
	if (Who.StartsWith(TEXT("#")))
	{
		C.Id = FParse::HexNumber(*Who.Mid(1)) & 0xFFF;
		C.Row = NMStoryRoster::RowOfId(C.Id);
	}
	else
	{
		C.Row = Who;
		C.Id = NMStoryRoster::IdOfRow(Who);
		if (C.Id == 0)
		{
			return false;
		}
	}
	Out = C;
	return true;
}

namespace
{
	FString BlockText(const FNMBodyCondition& B)
	{
		return FString::Printf(TEXT("%d %d %d %d %d %d %d %d"), B.Bytes[0], B.Bytes[1], B.Bytes[2], B.Bytes[3], B.Bytes[4], B.Bytes[5], B.Bytes[6], B.Bytes[7]);
	}

	bool BlockFrom(const FString& Text, FNMBodyCondition& B)
	{
		TArray<FString> Parts;
		Text.ParseIntoArrayWS(Parts);
		if (Parts.Num() != 8)
		{
			return false;
		}
		for (int32 I = 0; I < 8; ++I)
		{
			B.Bytes[I] = uint8(FCString::Atoi(*Parts[I]));
		}
		return true;
	}

	TArray<int32> Numbers(const FString& Text)
	{
		TArray<FString> Parts;
		Text.ParseIntoArrayWS(Parts);
		TArray<int32> Out;
		for (const FString& P : Parts)
		{
			Out.Add(P.StartsWith(TEXT("0x")) ? int32(FParse::HexNumber(*P.Mid(2))) : FCString::Atoi(*P));
		}
		return Out;
	}

	struct FStoryKeyDef
	{
		const TCHAR* Name;
		ENMStoryKeyType Type;
		bool bSaved;
		const TCHAR* Desc;
		TFunction<FString(const FNMStoryBlackboard&)> Get;
		TFunction<bool(FNMStoryBlackboard&, const FString&)> Set;
	};

	TFunction<FString(const FNMStoryBlackboard&)> IntGet(int32 FNMStoryBlackboard::* M)
	{
		return [M](const FNMStoryBlackboard& B) { return FString::FromInt(B.*M); };
	}
	TFunction<bool(FNMStoryBlackboard&, const FString&)> IntSet(int32 FNMStoryBlackboard::* M)
	{
		return [M](FNMStoryBlackboard& B, const FString& V) { B.*M = V.StartsWith(TEXT("0x")) ? int32(FParse::HexNumber(*V.Mid(2))) : FCString::Atoi(*V); return true; };
	}

	const TArray<FStoryKeyDef>& Table()
	{
		static TArray<FStoryKeyDef> T;
		if (T.Num())
		{
			return T;
		}
		auto Int = [](const TCHAR* N, int32 FNMStoryBlackboard::* M, const TCHAR* D) { return FStoryKeyDef{ N, ENMStoryKeyType::Int, false, D, IntGet(M), IntSet(M) }; };
		T.Add({ TEXT("Story.Chapter"), ENMStoryKeyType::Int, true, TEXT("D_80097ED4: the chapter, 1..333; 0 = no story (save + 0x6D5C)"),
			[](const FNMStoryBlackboard& B) { return FString::FromInt(B.Record.Chapter); },
			[](FNMStoryBlackboard& B, const FString& V) { B.Record.Chapter = FCString::Atoi(*V); return true; } });
		T.Add(Int(TEXT("Story.Title"), &FNMStoryBlackboard::Title, TEXT("D_80097ED1: the title 0..7 (from the chapter on a load)")));
		T.Add(Int(TEXT("Story.Stage"), &FNMStoryBlackboard::Stage, TEXT("D_80097ED0: the stage, 1..10")));
		T.Add({ TEXT("Story.Earnings"), ENMStoryKeyType::Int, true, TEXT("D_80097ED8: the story's WF$ (save + 0x6D6E); the money panel's value"),
			[](const FNMStoryBlackboard& B) { return FString::FromInt(B.Record.Earnings); },
			[](FNMStoryBlackboard& B, const FString& V) { B.Record.Earnings = FCString::Atoi(*V); return true; } });
		T.Add(Int(TEXT("Story.Choice"), &FNMStoryBlackboard::Choice, TEXT("D_80097ED2: the scene's choice (not saved)")));
		T.Add(Int(TEXT("Story.Retries"), &FNMStoryBlackboard::Retries, TEXT("D_80097ED3: retries of this chapter's match")));
		T.Add(Int(TEXT("Story.ScreenState"), &FNMStoryBlackboard::ScreenState, TEXT("D_80097ED6: the story screen's state (NMStoryState)")));
		T.Add(Int(TEXT("Story.NextChapter"), &FNMStoryBlackboard::NextChapter, TEXT("D_80097EE4: the branch row's next chapter (0xFFFF the title won)")));
		T.Add(Int(TEXT("Story.PendingScene"), &FNMStoryBlackboard::PendingScene, TEXT("D_80097EE8: the scene to play next")));
		T.Add(Int(TEXT("Story.Gain"), &FNMStoryBlackboard::Gain, TEXT("D_80097EDC: the gain being counted")));
		T.Add(Int(TEXT("Story.DisplayStart"), &FNMStoryBlackboard::DisplayStart, TEXT("D_80097EE0: the count's start")));
		T.Add(Int(TEXT("Story.Counted"), &FNMStoryBlackboard::Counted, TEXT("D_80104C20: how much of the gain is counted")));
		T.Add(Int(TEXT("Story.Cursor"), &FNMStoryBlackboard::Cursor, TEXT("D_801066D8: the Yes / No cursor (0 Yes, 1 No)")));
		T.Add(Int(TEXT("Story.MoneyTarget"), &FNMStoryBlackboard::MoneyTarget, TEXT("a scene MONEY op's target (D_801066D8 in seg01)")));
		T.Add({ TEXT("Story.SaveHidden"), ENMStoryKeyType::Bool, false, TEXT("item 10 (Save) hidden on the chapter state"),
			[](const FNMStoryBlackboard& B) { return FString(B.bSaveHidden ? TEXT("1") : TEXT("0")); },
			[](FNMStoryBlackboard& B, const FString& V) { B.bSaveHidden = V.ToBool(); return true; } });
		T.Add(Int(TEXT("Story.Scene"), &FNMStoryBlackboard::Scene, TEXT("the scene row being played")));
		T.Add(Int(TEXT("Story.SceneScript"), &FNMStoryBlackboard::SceneScript, TEXT("D_80097EEA: the scene's script start")));
		static const TCHAR* const CastNames[8] = { TEXT("Cast.Player"), TEXT("Cast.Partner"), TEXT("Cast.Rival"), TEXT("Cast.RivalPartner"),
			TEXT("Cast.PreviousRival"), TEXT("Cast.Extra5"), TEXT("Cast.Extra6"), TEXT("Cast.Extra7") };
		for (int32 N = 0; N < 8; ++N)
		{
			T.Add({ CastNames[N], ENMStoryKeyType::Cast, true, TEXT("D_80097EEC[n] / D_80097EFC[n]: id and Type (save + 0x6D5E)"),
				[N](const FNMStoryBlackboard& B) { return FNMStoryBlackboard::CastToText(B.Record.Cast[N]); },
				[N](FNMStoryBlackboard& B, const FString& V) { return FNMStoryBlackboard::CastFromText(V, B.Record.Cast[N]); } });
		}
		for (int32 K = 0; K < 10; ++K)
		{
			static const TCHAR* const Names[10] = { TEXT("Story.StageResult.0"), TEXT("Story.StageResult.1"), TEXT("Story.StageResult.2"),
				TEXT("Story.StageResult.3"), TEXT("Story.StageResult.4"), TEXT("Story.StageResult.5"), TEXT("Story.StageResult.6"),
				TEXT("Story.StageResult.7"), TEXT("Story.StageResult.8"), TEXT("Story.StageResult.9") };
			T.Add({ Names[K], ENMStoryKeyType::List, true, TEXT("D_80097F18 + 10 k: four id | Type << 12 (hex), the match type, the result code"),
				[K](const FNMStoryBlackboard& B)
				{
					const FNMStoryStageResult& R = B.Record.StageResults[K];
					return FString::Printf(TEXT("0x%04X 0x%04X 0x%04X 0x%04X %d %d"), R.Word(0), R.Word(1), R.Word(2), R.Word(3), R.MatchType, R.Result);
				},
				[K](FNMStoryBlackboard& B, const FString& V)
				{
					const TArray<int32> N = Numbers(V);
					if (N.Num() != 6)
					{
						return false;
					}
					FNMStoryStageResult& R = B.Record.StageResults[K];
					for (int32 I = 0; I < 4; ++I)
					{
						R.Participants[I] = NMStoryRoster::CastOf(N[I]);
					}
					R.MatchType = N[4];
					R.Result = N[5];
					return true;
				} });
		}
		for (int32 K = 0; K < 10; ++K)
		{
			static const TCHAR* const Names[10] = { TEXT("Story.Path.0"), TEXT("Story.Path.1"), TEXT("Story.Path.2"), TEXT("Story.Path.3"),
				TEXT("Story.Path.4"), TEXT("Story.Path.5"), TEXT("Story.Path.6"), TEXT("Story.Path.7"), TEXT("Story.Path.8"), TEXT("Story.Path.9") };
			T.Add({ Names[K], ENMStoryKeyType::Int, true, TEXT("D_80097F7C[k]: index in the stage << 4 | the next one's index; 255 = not played"),
				[K](const FNMStoryBlackboard& B) { return FString::FromInt(B.Record.Path[K]); },
				[K](FNMStoryBlackboard& B, const FString& V) { B.Record.Path[K] = uint8(FCString::Atoi(*V)); return true; } });
		}
		T.Add({ TEXT("Story.Condition.Player"), ENMStoryKeyType::Block, true, TEXT("D_80097F04: the player's condition block (save + 0x6DD4)"),
			[](const FNMStoryBlackboard& B) { return BlockText(B.Record.Condition[0]); },
			[](FNMStoryBlackboard& B, const FString& V) { return BlockFrom(V, B.Record.Condition[0]); } });
		T.Add({ TEXT("Story.Condition.Partner"), ENMStoryKeyType::Block, true, TEXT("D_80097F0C: the partner's condition block"),
			[](const FNMStoryBlackboard& B) { return BlockText(B.Record.Condition[1]); },
			[](FNMStoryBlackboard& B, const FString& V) { return BlockFrom(V, B.Record.Condition[1]); } });
		T.Add(Int(TEXT("Match.Kind"), &FNMStoryBlackboard::KindWord, TEXT("D_800A957C: the story match's kind word")));
		T.Add(Int(TEXT("Match.Entrants"), &FNMStoryBlackboard::EntrantCount, TEXT("D_800457AC: the entrants")));
		T.Add(Int(TEXT("Match.Belt"), &FNMStoryBlackboard::BeltOnLine, TEXT("D_800AA084: the title on the line, -1 none")));
		T.Add(Int(TEXT("Match.Arena"), &FNMStoryBlackboard::Arena, TEXT("D_800BD5A0: the arena")));
		T.Add(Int(TEXT("Match.Venue"), &FNMStoryBlackboard::Venue, TEXT("D_800A10F1: the venue (the arena's ring, 10.. a stage area, 20..24 backstage)")));
		T.Add(Int(TEXT("Match.RuleBits"), &FNMStoryBlackboard::RuleBits, TEXT("D_801064C4: 1 rule 0x200000, 2 interference")));
		for (int32 S = 0; S < 4; ++S)
		{
			static const TCHAR* const Names[4] = { TEXT("Match.Slot.0"), TEXT("Match.Slot.1"), TEXT("Match.Slot.2"), TEXT("Match.Slot.3") };
			T.Add({ Names[S], ENMStoryKeyType::List, false, TEXT("D_800A4038 / D_800A8958 / D_800A6028 / D_8009ED10: id (hex), Type, controller, CPU level"),
				[S](const FNMStoryBlackboard& B)
				{
					const FNMStoryMatchSlot& M = B.Slots[S];
					return FString::Printf(TEXT("0x%X %d %d %d"), M.Id < 0 ? -1 : M.Id, M.Type, M.Controller, M.CpuLevel);
				},
				[S](FNMStoryBlackboard& B, const FString& V)
				{
					const TArray<int32> N = Numbers(V);
					if (N.Num() != 4)
					{
						return false;
					}
					FNMStoryMatchSlot& M = B.Slots[S];
					M.Id = N[0];
					M.Type = N[1];
					M.Controller = N[2];
					M.CpuLevel = N[3];
					return true;
				} });
		}
		for (int32 S = 0; S < 8; ++S)
		{
			static const TCHAR* const Names[8] = { TEXT("Scene.Cast.0"), TEXT("Scene.Cast.1"), TEXT("Scene.Cast.2"), TEXT("Scene.Cast.3"),
				TEXT("Scene.Cast.4"), TEXT("Scene.Cast.5"), TEXT("Scene.Cast.6"), TEXT("Scene.Cast.7") };
			T.Add({ Names[S], ENMStoryKeyType::Cast, false, TEXT("D_800BD900[slot]: the scene's cast slot"),
				[S](const FNMStoryBlackboard& B) { return FNMStoryBlackboard::CastToText(B.SceneCast[S]); },
				[S](FNMStoryBlackboard& B, const FString& V) { return FNMStoryBlackboard::CastFromText(V, B.SceneCast[S]); } });
		}
		T.Add({ TEXT("Global.Money"), ENMStoryKeyType::Int, true, TEXT("D_80090B94: the Smackdown Mall money (save + 0x6B84)"),
			[](const FNMStoryBlackboard& B) { return FString::FromInt(B.Save ? B.Save->Money : 0); },
			[](FNMStoryBlackboard& B, const FString& V) { if (!B.Save) return false; B.Save->Money = FMath::Clamp(FCString::Atoi(*V), 0, UNMSaveGame::MoneyCap); return true; } });
		T.Add({ TEXT("Global.WrestlerUnlocks"), ENMStoryKeyType::Int, true, TEXT("D_800BD910 bits 0..11 (file 0x4A70)"),
			[](const FNMStoryBlackboard& B) { return FString::Printf(TEXT("0x%X"), B.Save ? B.Save->WrestlerUnlocks : 0); },
			[](FNMStoryBlackboard& B, const FString& V) { if (!B.Save) return false; B.Save->WrestlerUnlocks = Numbers(V).Num() ? Numbers(V)[0] : 0; return true; } });
		T.Add({ TEXT("Global.TitlesUnlocked"), ENMStoryKeyType::Int, true, TEXT("D_800BD910 bits 0xA8..0xAE: bit n = title n"),
			[](const FNMStoryBlackboard& B) { return FString::Printf(TEXT("0x%X"), B.Save ? B.Save->TitlesUnlocked : 0); },
			[](FNMStoryBlackboard& B, const FString& V) { if (!B.Save) return false; B.Save->TitlesUnlocked = Numbers(V).Num() ? Numbers(V)[0] : 0; return true; } });
		T.Add({ TEXT("Global.ChaptersSeen"), ENMStoryKeyType::List, true, TEXT("D_80097F86: the chapters ever on a won path (save + 0x6DEE)"),
			[](const FNMStoryBlackboard& B)
			{
				TArray<FString> Out;
				for (int32 C = 1; B.Save && C < UNMSaveGame::NumChaptersSeenBytes * 8; ++C)
				{
					if (B.Save->IsChapterSeen(C))
					{
						Out.Add(FString::FromInt(C));
					}
				}
				return FString::Join(Out, TEXT(" "));
			},
			[](FNMStoryBlackboard& B, const FString& V)
			{
				if (!B.Save)
				{
					return false;
				}
				B.Save->ChaptersSeen.Init(0, UNMSaveGame::NumChaptersSeenBytes);
				for (const int32 C : Numbers(V))
				{
					if (C > 0 && (C >> 3) < UNMSaveGame::NumChaptersSeenBytes)
					{
						B.Save->ChaptersSeen[C >> 3] |= uint8(1 << (C & 7));
					}
				}
				return true;
			} });
		for (int32 Tt = 0; Tt < 7; ++Tt)
		{
			static const TCHAR* const Names[7] = { TEXT("Global.Champion.0"), TEXT("Global.Champion.1"), TEXT("Global.Champion.2"),
				TEXT("Global.Champion.3"), TEXT("Global.Champion.4"), TEXT("Global.Champion.5"), TEXT("Global.Champion.6") };
			T.Add({ Names[Tt], ENMStoryKeyType::Text, true, TEXT("save + 0x7018 + 0x26 t: the title's holder \"Row:Type-1 [/ PartnerRow:Type-1]\""),
				[Tt](const FNMStoryBlackboard& B)
				{
					if (!B.Save || !B.Save->Champions.IsValidIndex(Tt) || B.Save->Champions[Tt].Row.IsEmpty())
					{
						return FString(TEXT("-"));
					}
					const FNMChampion& C = B.Save->Champions[Tt];
					return C.PartnerRow.IsEmpty() ? FString::Printf(TEXT("%s:%d"), *C.Row, C.Costume)
						: FString::Printf(TEXT("%s:%d / %s:%d"), *C.Row, C.Costume, *C.PartnerRow, C.PartnerCostume);
				},
				[Tt](FNMStoryBlackboard& B, const FString& V)
				{
					if (!B.Save || !B.Save->Champions.IsValidIndex(Tt))
					{
						return false;
					}
					FNMChampion C;
					FString A = V.TrimStartAndEnd(), P;
					if (A != TEXT("-") && !A.IsEmpty())
					{
						if (A.Contains(TEXT("/")))
						{
							const FString Whole = A;
							Whole.Split(TEXT("/"), &A, &P);
						}
						FNMStoryCast X, Y;
						if (!FNMStoryBlackboard::CastFromText(A, X))
						{
							return false;
						}
						C.Row = X.Row;
						C.Costume = X.Costume;
						if (!P.TrimStartAndEnd().IsEmpty() && FNMStoryBlackboard::CastFromText(P, Y))
						{
							C.PartnerRow = Y.Row;
							C.PartnerCostume = Y.Costume;
						}
					}
					B.Save->Champions[Tt] = C;
					return true;
				} });
		}
		return T;
	}
}

TArray<FNMStoryKeyInfo> FNMStoryBlackboard::Keys() const
{
	TArray<FNMStoryKeyInfo> Out;
	for (const FStoryKeyDef& K : Table())
	{
		FNMStoryKeyInfo I;
		I.Key = FName(K.Name);
		I.Type = K.Type;
		I.bSaved = K.bSaved;
		I.Description = K.Desc;
		Out.Add(I);
	}
	TArray<FName> FlagNames;
	Record.Flags.GetKeys(FlagNames);
	FlagNames.Sort(FNameLexicalLess());
	for (const FName& F : FlagNames)
	{
		FNMStoryKeyInfo I;
		I.Key = FName(*(TEXT("Flag.") + F.ToString()));
		I.Type = ENMStoryKeyType::Int;
		I.bSaved = true;
		I.Description = TEXT("an authored story's flag (saved with the record)");
		Out.Add(I);
	}
	return Out;
}

bool FNMStoryBlackboard::GetValue(FName Key, FString& Out) const
{
	const FString K = Key.ToString();
	if (K.StartsWith(TEXT("Flag.")))
	{
		Out = FString::FromInt(GetFlag(FName(*K.Mid(5))));
		return true;
	}
	for (const FStoryKeyDef& D : Table())
	{
		if (K == D.Name)
		{
			Out = D.Get(*this);
			return true;
		}
	}
	return false;
}

bool FNMStoryBlackboard::SetValue(FName Key, const FString& Value)
{
	const FString K = Key.ToString();
	if (K.StartsWith(TEXT("Flag.")) && K.Len() > 5)
	{
		SetFlag(FName(*K.Mid(5)), FCString::Atoi(*Value));
		return true;
	}
	for (const FStoryKeyDef& D : Table())
	{
		if (K == D.Name)
		{
			return D.Set(*this, Value);
		}
	}
	return false;
}

int32 FNMStoryBlackboard::GetInt(FName Key, int32 Default) const
{
	FString V;
	if (!GetValue(Key, V))
	{
		return Default;
	}
	return V.StartsWith(TEXT("0x")) ? int32(FParse::HexNumber(*V.Mid(2))) : FCString::Atoi(*V);
}

bool FNMStoryBlackboard::SetInt(FName Key, int32 Value)
{
	return SetValue(Key, FString::FromInt(Value));
}
