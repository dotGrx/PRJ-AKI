
#include "Story/NMStoryData.h"

#include "Audio/NMMusic.h"
#include "Story/NMStoryEngine.h"
#include "UObject/UObjectIterator.h"

namespace
{
	FString NameOfRef(const FNMWrestlerRef& R)
	{
		if (!R.IsSet())
		{
			return TEXT("nobody");
		}
		const UNMWrestlerData* D = R.Wrestler.Get();
		const FString Name = D && !D->Attributes.DisplayName.IsEmpty() ? D->Attributes.DisplayName : R.Row();
		return R.Costume > 1 ? FString::Printf(TEXT("%s (%d)"), *Name, R.Costume) : Name;
	}

	template <typename E>
	FString EnumText(E Value)
	{
		return StaticEnum<E>()->GetDisplayNameTextByValue(int64(Value)).ToString();
	}
}

int32 FNMStoryCandidate::Code(const UNMStoryDatabase* Db) const
{
	switch (Who)
	{
	case ENMStoryCastWho::Wrestler: return Wrestler.Packed();
	case ENMStoryCastWho::Participant: return 0x8000 | (int32(Participant) & 7);
	case ENMStoryCastWho::Champion: return 0x8100 | (int32(Champion) & 0xF);
	case ENMStoryCastWho::RandomPool: return 0x8200 | ((Db ? FMath::Max(Db->PoolIndex(Pool), 0) : 0) & 0xF);
	case ENMStoryCastWho::StageResult: return 0x8300 | ((Stage - 1) & 0xF) << 4 | (int32(StagePick) & 7);
	case ENMStoryCastWho::LinkedToSlot: return 0x8400 | ((MatchSlot - 1) & 3);
	default: return 0;
	}
}

FString FNMStoryCandidate::Describe() const
{
	switch (Who)
	{
	case ENMStoryCastWho::Wrestler: return NameOfRef(Wrestler);
	case ENMStoryCastWho::Participant: return EnumText(Participant);
	case ENMStoryCastWho::Champion: return TEXT("Champion: ") + EnumText(Champion);
	case ENMStoryCastWho::RandomPool: return FString::Printf(TEXT("Random from %s"), *Pool.ToString());
	case ENMStoryCastWho::StageResult: return FString::Printf(TEXT("Stage %d's %s"), Stage, *EnumText(StagePick));
	case ENMStoryCastWho::LinkedToSlot: return FString::Printf(TEXT("Partner of slot %d"), MatchSlot);
	default: return FString();
	}
}

FString FNMStoryCastSlot::Describe() const
{
	TArray<FString> Names;
	for (const FNMStoryCandidate& C : Candidates)
	{
		Names.Add(C.Describe());
	}
	FString S = Names.Num() ? FString::Join(Names, TEXT(" / ")) : FString(TEXT("nobody"));
	if (Candidates.Num() == 4 && (Fallback.IsRule() || Fallback.Wrestler.IsSet()))
	{
		S += TEXT(", else ") + Fallback.Describe();
	}
	if (Start == ENMStoryStart::Set)
	{
		S += FString::Printf(TEXT(" [health %d, parts %d]"), Health, BodyParts);
	}
	if (Belt != ENMStoryBelt::None)
	{
		S += FString::Printf(TEXT(" [%s belt]"), *EnumText(Belt));
	}
	return S;
}

void FNMStoryRules::ToRecord(ENMStoryMatchType Type, uint8 Out[12]) const
{
	uint8 List = 0;
	switch (Type)
	{
	case ENMStoryMatchType::Tag: List = 1; break;
	case ENMStoryMatchType::TripleThreat: case ENMStoryMatchType::Handicap: case ENMStoryMatchType::LadderTripleThreat:
	case ENMStoryMatchType::LadderHandicap: case ENMStoryMatchType::RefereeTripleThreat: case ENMStoryMatchType::RefereeHandicap:
	case ENMStoryMatchType::HandicapB: case ENMStoryMatchType::HandicapRunIns: case ENMStoryMatchType::HandicapRunInsB: List = 2; break;
	case ENMStoryMatchType::RoyalRumbleList: case ENMStoryMatchType::RoyalRumbleFour: List = 13; break;
	default: break;
	}
	Out[0] = List;
	Out[1] = uint8(TimeLimit);
	Out[2] = uint8(CountOut);
	Out[3] = bPinfall ? 0 : 1;
	Out[4] = bSubmission ? 0 : 1;
	Out[5] = bTKO ? 0 : 1;
	Out[6] = bRopeBreak ? 0 : 1;
	Out[7] = bDQ ? 0 : 1;
	Out[8] = uint8(Bloodshed);
	Out[9] = bInterference ? 0 : 1;
	Out[10] = uint8(TagHelp);
	Out[11] = bTimeCount ? 0 : 1;
}

FNMStoryRules FNMStoryRules::FromRecord(const uint8 B[12])
{
	FNMStoryRules R;
	R.TimeLimit = ENMStoryTimeLimit(FMath::Min<int32>(B[1], 5));
	R.CountOut = ENMStoryCountOut(FMath::Min<int32>(B[2], 3));
	R.bPinfall = B[3] == 0;
	R.bSubmission = B[4] == 0;
	R.bTKO = B[5] == 0;
	R.bRopeBreak = B[6] == 0;
	R.bDQ = B[7] == 0;
	R.Bloodshed = ENMStoryBloodshed(FMath::Min<int32>(B[8], 2));
	R.bInterference = B[9] == 0;
	R.TagHelp = ENMStoryTagHelp(FMath::Min<int32>(B[10], 5));
	R.bTimeCount = B[11] == 0;
	return R;
}

FString FNMStoryRules::Describe() const
{
	TArray<FString> P;
	P.Add(EnumText(TimeLimit));
	P.Add(TEXT("count out ") + EnumText(CountOut));
	if (!bPinfall) { P.Add(TEXT("no pinfall")); }
	if (!bSubmission) { P.Add(TEXT("no submission")); }
	if (bTKO) { P.Add(TEXT("TKO")); }
	if (!bRopeBreak) { P.Add(TEXT("no rope break")); }
	if (!bDQ) { P.Add(TEXT("no DQ")); }
	if (Bloodshed != ENMStoryBloodshed::Yes) { P.Add(TEXT("bloodshed ") + EnumText(Bloodshed)); }
	if (bInterference) { P.Add(TEXT("interference")); }
	return FString::Join(P, TEXT(", "));
}

FString FNMStoryMatch::Describe() const
{
	FString S = FString::Printf(TEXT("%s, %s (%s)"), *EnumText(Type), *EnumText(Arena), *EnumText(Venue));
	if (TitleOnTheLine != ENMStoryBelt::None)
	{
		S += FString::Printf(TEXT(", %s title on the line"), *EnumText(TitleOnTheLine));
	}
	return S + TEXT(", CPU ") + EnumText(CpuLevel);
}

UNMStoryGraph* UNMStoryNode::GetGraph() const
{
	return GetTypedOuter<UNMStoryGraph>();
}

FString UNMStoryStartNode::Describe() const
{
	return EnumText(Side);
}

FString UNMStoryChapterNode::Describe() const
{
	return FString::Printf(TEXT("Stage %d: %s"), Stage, *Match.Describe());
}

uint32 UNMStoryCondResult::Word() const
{
	static const uint32 V[5] = { 1, 2, 4, 5, 6 };
	return V[FMath::Clamp(int32(Result), 0, 4)];
}

FString UNMStoryCondResult::Describe() const { return EnumText(Result); }

uint32 UNMStoryCondTime::Word() const { return Time == ENMStoryMatchTime::Under3 ? 0x1000u : 0x2000u; }
FString UNMStoryCondTime::Describe() const { return EnumText(Time); }

uint32 UNMStoryCondPlacing::Word() const { return uint32(int32(Placing) + 1) << 4; }
FString UNMStoryCondPlacing::Describe() const { return EnumText(Placing); }

uint32 UNMStoryCondHits::Word() const
{
	return (Kind == ENMStoryHitsKind::WeaponHits ? 0x400u : 0u) | (Over == ENMStoryHitsOver::Sum ? 0x800u : 0u) | uint32(Count) << 8;
}

FString UNMStoryCondHits::Describe() const
{
	FString S = FString::Printf(TEXT("%s %s: %s"), *EnumText(Kind), *EnumText(Over), *EnumText(Count));
	return Word() == 0 ? S + TEXT(" (never tested)") : S;
}

uint32 UNMStoryCondChoice::Word() const { return uint32(FMath::Clamp(Choice, 1, 4)) << 16; }
FString UNMStoryCondChoice::Describe() const { return FString::Printf(TEXT("The Scene's Choice Was %d"), Choice); }

uint32 UNMStoryCondFact::Word() const
{
	static const uint32 V[11] = { 0x100000, 0x200000, 0x400000, 0x800000, 0x1000000, 0x2000000, 0x4000000, 0x10000000, 0x20000000, 0x40000000,
		0x80000000u };
	return V[FMath::Clamp(int32(Fact), 0, 10)];
}

FString UNMStoryCondFact::Describe() const { return EnumText(Fact); }

uint32 UNMStoryOutcomeNode::Word() const
{
	uint32 W = 0;
	for (const UNMStoryCondition* C : Conditions)
	{
		W |= C ? C->Word() : 0u;
	}
	return W;
}

int32 UNMStoryOutcomeNode::UnlockBit() const
{
	switch (Unlock)
	{
	case ENMStoryUnlock::Wrestler:
	{
		const UNMWrestlerData* D = UnlockWrestler.LoadSynchronous();
		return D ? D->Attributes.UnlockBit : -1;
	}
	case ENMStoryUnlock::Belt: return 0xA8 + int32(UnlockBelt);
	default: return -1;
	}
}

FString UNMStoryOutcomeNode::Describe() const
{
	TArray<FString> P;
	for (const UNMStoryCondition* C : Conditions)
	{
		if (C)
		{
			P.Add(C->Describe());
		}
	}
	return P.Num() ? FString::Join(P, TEXT(" and ")) : FString(TEXT("Otherwise"));
}

FString UNMStoryEndNode::Describe() const
{
	return EnumText(End);
}

const UNMStoryStartNode* UNMStoryGraph::FindStart(ENMStoryStartSide Side) const
{
	for (const UNMStoryNode* N : Nodes)
	{
		const UNMStoryStartNode* S = Cast<UNMStoryStartNode>(N);
		if (S && S->Side == Side)
		{
			return S;
		}
	}
	return nullptr;
}

TArray<const UNMStoryChapterNode*> UNMStoryGraph::Chapters() const
{
	TArray<const UNMStoryChapterNode*> Out;
	for (const UNMStoryNode* N : Nodes)
	{
		if (const UNMStoryChapterNode* C = Cast<UNMStoryChapterNode>(N))
		{
			Out.Add(C);
		}
	}
	Out.Sort([](const UNMStoryChapterNode& A, const UNMStoryChapterNode& B) { return A.Number < B.Number; });
	return Out;
}

int32 UNMStoryGraph::StageSize(int32 InStage) const
{
	int32 N = 0;
	for (const UNMStoryChapterNode* C : Chapters())
	{
		N += C->Stage - 1 == InStage ? 1 : 0;
	}
	return N;
}

int32 UNMStoryGraph::PathIndex(int32 Chapter) const
{
	int32 Index = 0;
	int32 Stage = -1;
	for (const UNMStoryChapterNode* C : Chapters())
	{
		if (C->Number == Chapter)
		{
			Stage = C->Stage - 1;
			break;
		}
	}
	if (Stage < 0)
	{
		return 0xFF;
	}
	for (const UNMStoryChapterNode* C : Chapters())
	{
		if (C->Number == Chapter)
		{
			return Stage << 4 | Index;
		}
		Index += C->Stage - 1 == Stage ? 1 : 0;
	}
	return 0xFF;
}

int32 UNMStoryGraph::ChapterAt(int32 InStage, int32 Index) const
{
	int32 I = 0;
	for (const UNMStoryChapterNode* C : Chapters())
	{
		if (C->Stage - 1 == InStage)
		{
			if (I == Index)
			{
				return C->Number;
			}
			++I;
		}
	}
	return 0;
}

int32 FNMStoryRumbleEntrant::Word() const
{
	if (Who == ENMStoryRumbleWho::Rival)
	{
		return 0x8002;
	}
	return (Wrestler.Packed() & 0x3FFF) | (int32(CpuLevel) & 3) << 14;
}

int32 FNMWinnerScene::MusicId() const
{
	if (Music.IsNull())
	{
		return 0;
	}
	FString N = Music.GetAssetName();
	N.RemoveFromStart(TEXT("MUS_"));
	return FCString::Atoi(*N);
}

UNMStoryDatabase* UNMStoryDatabase::Get()
{
	static TWeakObjectPtr<UNMStoryDatabase> Cached;
	if (!Cached.IsValid())
	{
		Cached = LoadObject<UNMStoryDatabase>(nullptr, Path);
	}
	return Cached.Get();
}

void UNMStoryDatabase::PostLoad()
{
	Super::PostLoad();
	bIndexed = false;
}

void UNMStoryDatabase::RebuildIndex() const
{
	ChapterIndex.Reset();
	ChapterTitle.Reset();
	SceneIndex.Reset();
	for (int32 T = 0; T < Titles.Num(); ++T)
	{
		if (const UNMStoryGraph* G = Titles[T])
		{
			for (const UNMStoryChapterNode* C : G->Chapters())
			{
				ChapterIndex.Add(C->Number, C);
				ChapterTitle.Add(C->Number, T);
			}
		}
	}
	for (const UNMStoryScene* S : Scenes)
	{
		if (S)
		{
			SceneIndex.Add(S->Number, S);
		}
	}
	bIndexed = true;
}

const UNMStoryChapterNode* UNMStoryDatabase::FindChapter(int32 Chapter) const
{
	if (!bIndexed)
	{
		RebuildIndex();
	}
	const UNMStoryChapterNode* const* C = ChapterIndex.Find(Chapter);
	return C ? *C : nullptr;
}

int32 UNMStoryDatabase::TitleOf(int32 Chapter) const
{
	if (!bIndexed)
	{
		RebuildIndex();
	}
	const int32* T = ChapterTitle.Find(Chapter);
	return T ? *T : -1;
}

int32 UNMStoryDatabase::TitleStageOf(int32 Chapter) const
{
	const UNMStoryChapterNode* C = FindChapter(Chapter);
	return C ? TitleOf(Chapter) * 0x10 + (C->Stage - 1) : 0;
}

int32 UNMStoryDatabase::NumChapters() const
{
	if (!bIndexed)
	{
		RebuildIndex();
	}
	return ChapterIndex.Num();
}

const UNMStoryScene* UNMStoryDatabase::FindScene(int32 Number) const
{
	if (!bIndexed)
	{
		RebuildIndex();
	}
	const UNMStoryScene* const* S = SceneIndex.Find(Number);
	return S ? *S : nullptr;
}

int32 UNMStoryDatabase::EntrantsOf(ENMStoryMatchType Type) const
{
	for (const FNMStoryMatchTypeInfo& I : MatchTypes)
	{
		if (I.Type == Type)
		{
			return I.Entrants;
		}
	}
	return 0;
}

int32 UNMStoryDatabase::PoolIndex(FName Name) const
{
	return Pools.IndexOfByPredicate([Name](const FNMStoryPool& P) { return P.Name == Name; });
}

int32 UNMStoryDatabase::RumbleListIndex(FName Name) const
{
	return RumbleLists.IndexOfByPredicate([Name](const FNMStoryRumbleList& L) { return L.Name == Name; });
}

const FNMWinnerScene* UNMStoryDatabase::FindWinnerScene(int32 WrestlerId) const
{
	for (const FNMWinnerScene& W : WinnerScenes)
	{
		for (const TSoftObjectPtr<UNMWrestlerData>& Who : W.Winners)
		{
			FNMWrestlerRef R;
			R.Wrestler = Who;
			if (R.IsSet() && R.NMId() == (WrestlerId & 0xFFF))
			{
				return &W;
			}
		}
	}
	return nullptr;
}

int32 UNMStoryDatabase::StoryPartnerOf(int32 Packed)
{
	const FString Row = NMStoryRoster::RowOfId(Packed & 0xFFF);
	const UNMRosterData* Roster = Row.IsEmpty() ? nullptr : UNMRosterData::Get();
	const UNMWrestlerData* D = Roster ? Roster->FindWrestler(Row) : nullptr;
	if (!D)
	{
		return 0;
	}
	const int32 Type = (Packed >> 12) & 3;
	if (D->Attributes.Costumes.IsValidIndex(Type) && D->Attributes.Costumes[Type].StoryPartner.IsSet())
	{
		return D->Attributes.Costumes[Type].StoryPartner.Packed();
	}
	return D->Attributes.StoryPartner.Packed();
}

TArray<FString> UNMStoryDatabase::GetPoolNames()
{
	TArray<FString> Out;
	if (const UNMStoryDatabase* Db = Get())
	{
		for (const FNMStoryPool& P : Db->Pools)
		{
			Out.Add(P.Name.ToString());
		}
	}
	return Out;
}

TArray<FString> UNMStoryDatabase::GetRumbleListNames()
{
	TArray<FString> Out;
	if (const UNMStoryDatabase* Db = Get())
	{
		for (const FNMStoryRumbleList& L : Db->RumbleLists)
		{
			Out.Add(L.Name.ToString());
		}
	}
	return Out;
}
