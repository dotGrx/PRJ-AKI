// The CPU in the backstage areas: the lock-up's way back (WayBackOctant). Docs/NM_Backstage.md
// The backstage deciders are the trees BT_NM_DecideBackstage and BT_NM_DecideRaised.

#include "AI/NMAIBrain.h"

namespace
{
	const uint16 WayPad[8] = { 0x800, 0x900, 0x100, 0x500, 0x400, 0x600, 0x200, 0xA00 };   // D_8014D258
}

FString FNMAIBrain::BackstageLine() const
{
	return FString::Printf(TEXT("bs v%d sl %X ol %X face %X way %d/%d %X n%d"), Match.Venue, Self.Loc, Opp.Loc, Self.LastFaceId, Match.WayBack, LastWayOct,
		LastWayOct >= 0 ? WayPad[LastWayOct & 7] : 0, WayRolls);
}

int32 FNMAIBrain::WayBackOctant()
{
	// func_80101D4C: the way back's D-pad, aimed by the area's door (ANMDoor::CPUWayBack)
	if (Match.WayBack == 2)
	{
		return Oct(Angle(Self.Base, Match.WayPoint));
	}
	if (Match.WayBack == 1)
	{
		const FVector2D H = Match.WayHeading.GetSafeNormal();
		const int32 HA = Angle(FVector2D::ZeroVector, H);
		// the base's offset from the middle line (through the target arrow's base, along the heading)
		const FVector2D Across(H.Y, -H.X);
		const float Off = FVector2D::DotProduct(Self.Base - Match.WayPoint, Across);
		if (FMath::Abs(Off) <= Match.WayHalfWidth)
		{
			return Oct(HA);
		}
		// toward the line: the heading turned an eighth of a turn to the line's side
		const int32 ToLine = Angle(Self.Base, Self.Base - Across * Off);
		return Oct(HA + (Wrap(ToLine - HA) > 0 ? 0x200 : -0x200));
	}
	return Rand1000() % 8;
}
