// The CPU of a single's second and run-ins.

#include "AI/NMAIBrain.h"
#include "AI/NMAIBrainPrivate.h"

bool FNMAIBrain::RunInActive(bool bOthersOnly) const
{
	// func_800F0EF0
	for (int32 i = 0; i < NM::MaxBodies; ++i)
	{
		const FNMAIW& B = W[i];
		if ((!bOthersOnly || B.Pidx != Self.Pidx) && B.bPresent && (B.E9 & 2) && (B.F1 & 2)) { return true; }
	}
	return false;
}
