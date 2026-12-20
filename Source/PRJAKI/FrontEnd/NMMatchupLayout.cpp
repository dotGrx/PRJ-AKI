#include "FrontEnd/NMMatchupLayout.h"

#include "FrontEnd/NMFrontEnd.h"

namespace
{
	FNMMatchupModel Model(float X, float Y, float Z, float Rot, float Scale = 1.f)
	{
		FNMMatchupModel M;
		M.Pos = FVector(X, Y, Z);
		M.Rot = Rot;
		M.Scale = Scale;
		return M;
	}

	FNMMatchupName Name(float X, float Y, bool bRight, float H = 15.f, float MaxW = 150.f)
	{
		FNMMatchupName N;
		N.X = X;
		N.Y = Y;
		N.bRightAlign = bRight;
		N.Height = H;
		N.MaxWidth = MaxW;
		return N;
	}

	/** func_80115E0C's table: {x, y, flags} about (240, 160); 0x10 right-aligned, 0x20 left-aligned. */
	FNMMatchupName NameOf(int32 DX, int32 DY, int32 Flags)
	{
		FNMMatchupName N = Name(240.f + float(DX), 160.f + float(DY), (Flags & 0x10) != 0);
		N.bCentre = (Flags & 0x30) == 0;
		return N;
	}

	const int32 LeftSide[5] = { 0, 1, 4, 6, 8 };
	const int32 RightSide[4] = { 2, 3, 5, 7 };

	void SideOf(int32 I, int32 Count, bool& bLeft, int32& Place, int32& Members)
	{
		bLeft = I == 0 || I == 1 || I == 4 || I == 6 || I == 8;
		Place = 0;
		Members = 0;
		const int32* List = bLeft ? LeftSide : RightSide;
		const int32 Len = bLeft ? 5 : 4;
		for (int32 K = 0; K < Len; ++K)
		{
			if (List[K] < Count)
			{
				if (List[K] == I)
				{
					Place = Members;
				}
				++Members;
			}
		}
	}
}

UNMMatchupLayout::UNMMatchupLayout()
{
}

FNMMatchupModel UNMMatchupLayout::GetModel(int32 I, int32 Count) const
{
	(void)Count;
	return Models.Num() ? Models[FMath::Clamp(I, 0, Models.Num() - 1)] : FNMMatchupModel();
}

FNMMatchupName UNMMatchupLayout::GetName(int32 I, int32 Count) const
{
	(void)Count;
	return Names.Num() ? Names[FMath::Clamp(I, 0, Names.Num() - 1)] : FNMMatchupName();
}

UNMMatchupLayoutSingle::UNMMatchupLayoutSingle()
{
	// D_8014A6E0
	Models = { Model(-50.f, 64.f, -1060.f, 1676.f), Model(50.f, 64.f, -1060.f, 2296.f) };
	Names = { Name(216.f, 195.f, true), Name(264.f, 195.f, false) };
}

UNMMatchupLayoutGuestReferee::UNMMatchupLayoutGuestReferee()
{
	Models = { Model(-50.f, 64.f, -1080.f, 1800.f), Model(50.f, 64.f, -1080.f, 2296.f), Model(0.f, 64.f, -1040.f, 2048.f) };
	Names = { Name(216.f, 205.f, true), Name(264.f, 205.f, false) };
}

UNMMatchupLayoutRoyalRumble::UNMMatchupLayoutRoyalRumble()
{
	Models = { Model(-76.f, 64.f, -1000.f, 1676.f), Model(-40.f, 64.f, -950.f, 1800.f), Model(76.f, 64.f, -1000.f, 2296.f), Model(40.f, 64.f, -950.f, 2296.f) };
	Names = { Name(216.f, 190.f, true), Name(216.f, 205.f, true), Name(264.f, 190.f, false), Name(264.f, 205.f, false) };
}

UNMMatchupLayoutTag::UNMMatchupLayoutTag()
{
	Models = { Model(-76.f, 64.f, -1000.f, 1676.f), Model(-40.f, 64.f, -950.f, 1800.f), Model(76.f, 64.f, -1000.f, 2296.f), Model(40.f, 64.f, -950.f, 2296.f) };
	Names = { Name(216.f, 190.f, true), Name(216.f, 205.f, true), Name(264.f, 190.f, false), Name(264.f, 205.f, false) };
}

UNMMatchupLayoutTripleThreat::UNMMatchupLayoutTripleThreat()
{
	Models = { Model(-50.f, 64.f, -1080.f, 1800.f), Model(0.f, 69.f, -1010.f, 2048.f), Model(50.f, 64.f, -1080.f, 2296.f) };
	Names = { NameOf(-24, 45, 0x11), NameOf(0, 27, 0x01), NameOf(24, 45, 0x21) };
}

UNMMatchupLayoutHandicap::UNMMatchupLayoutHandicap()
{
	Models = { Model(-50.f, 64.f, -1080.f, 1800.f), Model(-18.f, 69.f, -1010.f, 2008.f), Model(50.f, 64.f, -1080.f, 2296.f) };
	Names = { NameOf(-24, 30, 0x11), NameOf(-24, 45, 0x11), NameOf(24, 38, 0x21) };
}

UNMMatchupLayoutRefereeTriple::UNMMatchupLayoutRefereeTriple()
{
	Models = { Model(-76.f, 64.f, -1000.f, 1676.f), Model(-15.f, 64.f, -950.f, 2296.f), Model(81.f, 64.f, -1000.f, 2296.f), Model(40.f, 64.f, -950.f, 2296.f) };
	Names = { NameOf(-24, 55, 0x11), NameOf(0, 40, 0x01), NameOf(24, 55, 0x21) };
}

UNMMatchupLayoutRefereeHandicap::UNMMatchupLayoutRefereeHandicap()
{
	Models = { Model(-76.f, 64.f, -1000.f, 1800.f), Model(-40.f, 64.f, -950.f, 1800.f), Model(76.f, 64.f, -1000.f, 2296.f), Model(30.f, 64.f, -910.f, 2048.f) };
	Names = { NameOf(-24, 40, 0x11), NameOf(-24, 55, 0x11), NameOf(24, 48, 0x21) };
}

FNMMatchupModel UNMMatchupLayoutRoyalRumble::GetModel(int32 I, int32 Count) const
{
	if (Count <= 4)
	{
		return Super::GetModel(I, Count);
	}
	bool bLeft = true;
	int32 Place = 0, Members = 1;
	SideOf(I, Count, bLeft, Place, Members);
	const float Step = Members > 1 ? (SpanOuter - SpanInner) / float(Members - 1) : 0.f;
	const float Off = SpanOuter - Step * float(Place);
	const float Z = Depth + ((Place & 1) ? DepthStagger : 0.f);
	const float Scale = FMath::Min(1.f, ScaleK / (float(Members) + ScaleBias));
	return Model(bLeft ? -Off : Off, 64.f + (1.f - Scale) * HeadHeight, Z, bLeft ? ((Place & 1) ? 1800.f : 1676.f) : 2296.f, Scale);
}

FNMMatchupName UNMMatchupLayoutRoyalRumble::GetName(int32 I, int32 Count) const
{
	if (Count <= 4)
	{
		return Super::GetName(I, Count);
	}
	bool bLeft = true;
	int32 Place = 0, Members = 1;
	SideOf(I, Count, bLeft, Place, Members);
	const int32 Rows = (Count + 1) / 2;
	const float H = FMath::Min(15.f, NamesRoom / float(Rows));
	return Name(bLeft ? 216.f : 264.f, NamesTop + H * (float(Place) + 0.5f), bLeft, H, NamesMaxWidth);
}

const UNMMatchupLayout* UNMMatchupLayout::ForMenu(const ANMFrontEndGameMode* GM)
{
	const int32 Mode = GM ? GM->KindMode() : 0;
	FName Type = TEXT("Single");
	TSubclassOf<UNMMatchupLayout> Own = UNMMatchupLayoutSingle::StaticClass();
	if (Mode == 1)
	{
		const bool bTeams = GM->IsTeamBattle();
		Type = bTeams ? TEXT("TeamBattle") : TEXT("RoyalRumble");
		Own = bTeams ? UNMMatchupLayoutTeamBattle::StaticClass() : UNMMatchupLayoutRoyalRumble::StaticClass();
	}
	else if (GM && GM->IsTagKind())
	{
		Type = TEXT("Tag");
		Own = UNMMatchupLayoutTag::StaticClass();
	}
	else if (GM && GM->IsThreeWayKind())
	{
		// func_800E9D48
		const bool bTriple = GM->IsTripleKind();
		if (Mode == 4)
		{
			Type = bTriple ? TEXT("RefereeTripleThreat") : TEXT("RefereeHandicap");
			Own = bTriple ? UNMMatchupLayoutRefereeTriple::StaticClass() : UNMMatchupLayoutRefereeHandicap::StaticClass();
		}
		else
		{
			Type = bTriple ? TEXT("TripleThreat") : TEXT("Handicap");
			Own = bTriple ? UNMMatchupLayoutTripleThreat::StaticClass() : UNMMatchupLayoutHandicap::StaticClass();
		}
	}
	else if (GM && GM->IsCageKind())
	{
		Type = TEXT("Cage");
		Own = UNMMatchupLayoutCage::StaticClass();
	}
	else if (Mode == 4)
	{
		Type = TEXT("GuestReferee");
		Own = UNMMatchupLayoutGuestReferee::StaticClass();
	}
	else if (Mode == 5)
	{
		Type = TEXT("Ladder");
		Own = UNMMatchupLayoutLadder::StaticClass();
	}
	if (GM)
	{
		if (const TSubclassOf<UNMMatchupLayout>* Chosen = GM->MatchupLayouts.Find(Type); Chosen && *Chosen)
		{
			Own = *Chosen;
		}
	}
	return Own->GetDefaultObject<UNMMatchupLayout>();
}
