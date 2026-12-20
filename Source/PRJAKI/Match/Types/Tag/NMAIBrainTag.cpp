// The CPU in a tag team match: the tests the BT_NM_Tag* decision trees read (Docs/PRJAKI_AITrees.md).

#include "AI/NMAIBrain.h"
#include "AI/NMAIBrainPrivate.h"

bool FNMAIBrain::TagCornerWalk() const
{
	if (Self.bMayComeIn) { return false; }
	const int32 Sd = Self.ApronSide;
	if (Sd < 2) { return (Self.Pidx & 2) != 0 && Q40 != 0; }
	return !(Self.Pidx & 2) && Q40 != 2;
}

bool FNMAIBrain::PartnerCovering() const
{
	const FNMAIW& Pt = Partner();
	if (!(Pt.Loc & 1)) { return false; }
	switch (Pt.State)
	{
	case 0x42: return true;
	case 0x46: return Pt.Step == 5 && (Pt.MoveRec20 & 0x600) != 0;
	case 0x55: case 0x5D: case 0x5F: return (Pt.MoveRec20 & 0x600) != 0;
	default: return false;
	}
}

bool FNMAIBrain::TagCornerDrag() const
{
	if (!(Match.Kind & 0x2000) || (Match.Rules & 0x40)) { return false; }
	if (Q52 != ((Opp.Pidx & 2) ? 0 : 2)) { return false; }
	return (Partner().Loc & PartnerOfOpp().Loc & 2) != 0;
}

bool FNMAIBrain::TagCatch() const
{
	const FNMAIW& Pt = Partner();
	return (Match.Kind & 0x2000) && (Pt.Loc & 1) && Dist2(Self.Pelvis, Pt.Pelvis) < 100.f;
}
