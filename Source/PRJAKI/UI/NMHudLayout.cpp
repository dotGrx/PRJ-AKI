#include "UI/NMHudLayout.h"

#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchRules.h"

FNMHudBox FNMHudBox::Make(float X, float Y, bool bTop, bool bInRight, float InAnchor)
{
	FNMHudBox B;
	B.Frame = FVector2D(X, Y);
	B.Name = FVector2D(X - 3.f, bTop ? Y + 15.f : Y - 9.f);
	B.Text = FVector2D(X + (bInRight ? 38.f : 58.f), Y + 8.f);
	B.Bar = FVector2D(X + (bInRight ? 64.f : 29.f), Y + 8.f);
	B.Anchor = InAnchor;
	B.bRight = bInRight;
	return B;
}

UNMHudLayout::UNMHudLayout()
{
	Boxes = { FNMHudBox::Make(48.f, 203.f, false, false, 0.f), FNMHudBox::Make(335.f, 203.f, false, true, 1.f) };
	ClockX = { 204.f, 219.f, 232.f, 245.f, 260.f };
}

FNMHudBox UNMHudLayout::GetBox(int32 Slot, int32 NumSlots, float Width) const
{
	(void)NumSlots;
	(void)Width;
	return Boxes.Num() ? Boxes[FMath::Clamp(Slot, 0, Boxes.Num() - 1)] : FNMHudBox();
}

UNMHudLayoutSingle::UNMHudLayoutSingle()
{
}

UNMHudLayoutGuestReferee::UNMHudLayoutGuestReferee()
{
	Boxes.Add(FNMHudBox::Make(335.f, 20.f, true, true, 1.f));
}

UNMHudLayoutRoyalRumble::UNMHudLayoutRoyalRumble()
{
	// the places on a 16:9 screen with the four corners alone; GetBox spreads the rows over the screen
	Boxes = {
		FNMHudBox::Make(48.f, 20.f, true, false, 0.f),
		FNMHudBox::Make(48.f, 203.f, false, false, 0.f),
		FNMHudBox::Make(335.f, 20.f, true, true, 1.f),
		FNMHudBox::Make(335.f, 203.f, false, true, 1.f),
		FNMHudBox::Make(86.f, 203.f, false, false, 0.5f),
		FNMHudBox::Make(297.f, 203.f, false, true, 0.5f),
		FNMHudBox::Make(86.f, 20.f, true, false, 0.5f),
		FNMHudBox::Make(297.f, 20.f, true, true, 0.5f),
		FNMHudBox::Make(192.f, 20.f, true, false, 0.5f) };
	ClockY = BottomY;
	Counter.Y = TopY;
}

namespace
{
	const int32 TopLeft[2] = { 0, 6 }, TopRight[2] = { 2, 7 }, BottomLeft[2] = { 1, 4 }, BottomRight[2] = { 3, 5 };
}

FNMHudBox UNMHudLayoutRoyalRumble::GetBox(int32 Slot, int32 NumSlots, float Width) const
{
	const bool bTop = Slot == 0 || Slot == 2 || Slot == 6 || Slot == 7 || Slot == 8;
	const float Y = bTop ? TopY : BottomY;
	const float Centre = Width * 0.5f;
	if (Slot == 8)
	{
		return FNMHudBox::Make(Centre - BoxWidth * 0.5f, Y, true, false, 0.f);
	}
	const int32* Half = Slot == 0 || Slot == 6 ? TopLeft : Slot == 2 || Slot == 7 ? TopRight : Slot == 1 || Slot == 4 ? BottomLeft : BottomRight;
	const bool bRightHalf = Half == TopRight || Half == BottomRight;
	const int32 Index = Half[0] == Slot ? 0 : 1;
	const int32 Count = Half[1] < NumSlots ? 2 : 1;
	const float Mid = (bTop ? (NumSlots >= 9 ? BoxWidth : CounterWidth) : ClockWidth) * 0.5f;
	const float Room = Centre - Mid - EdgeMargin;
	const float Gap = FMath::Max(0.f, (Room - Count * BoxWidth) / Count);
	const float FromEdge = EdgeMargin + Index * (BoxWidth + Gap);
	const float X = bRightHalf ? Width - FromEdge - BoxWidth : FromEdge;
	return FNMHudBox::Make(X, Y, bTop, bRightHalf, 0.f);
}

FNMHudBox UNMHudLayoutTripleThreat::GetBox(int32 Slot, int32 NumSlots, float Width) const
{
	static const int32 Corner[4] = { 0, 1, 3, 2 };
	(void)NumSlots;
	return UNMHudLayoutRoyalRumble::GetBox(Corner[FMath::Clamp(Slot, 0, 3)], 4, Width);
}

FVector2D UNMHudLayoutRoyalRumble::GetCounter(int32 NumSlots, float Width) const
{
	return FVector2D(Width * 0.5f - 25.f, NumSlots >= 9 ? CounterUnderMiddleY : Counter.Y);
}

const UNMHudLayout* UNMHudLayout::ForMatch(const ANMMatchGameMode* GM)
{
	const uint32 Flags = GM ? uint32(GM->MatchRules.MatchFlags) : NMMatchType::Single;
	FName Type = TEXT("Single");
	TSubclassOf<UNMHudLayout> Own = UNMHudLayoutSingle::StaticClass();
	if (Flags & NMMatchType::TeamBattle)
	{
		Type = TEXT("TeamBattle");
		Own = UNMHudLayoutTeamBattle::StaticClass();
	}
	else if (Flags & NMMatchType::RoyalRumble)
	{
		Type = TEXT("RoyalRumble");
		Own = UNMHudLayoutRoyalRumble::StaticClass();
	}
	else if (Flags & NMMatchType::Tag)
	{
		Type = TEXT("Tag");
		Own = UNMHudLayoutTag::StaticClass();
	}
	else if (Flags & NMMatchType::TripleThreat)
	{
		Type = TEXT("TripleThreat");
		Own = UNMHudLayoutTripleThreat::StaticClass();
	}
	else if (Flags & NMMatchType::Handicap)
	{
		Type = TEXT("Handicap");
		Own = UNMHudLayoutHandicap::StaticClass();
	}
	else if (Flags & NMMatchType::GuestReferee)
	{
		Type = TEXT("GuestReferee");
		Own = UNMHudLayoutGuestReferee::StaticClass();
	}
	else if (Flags & NMMatchType::Ladder)
	{
		Type = TEXT("Ladder");
		Own = UNMHudLayoutLadder::StaticClass();
	}
	if (GM)
	{
		if (const TSubclassOf<UNMHudLayout>* Chosen = GM->HudLayouts.Find(Type); Chosen && *Chosen)
		{
			Own = *Chosen;
		}
	}
	return Own->GetDefaultObject<UNMHudLayout>();
}
