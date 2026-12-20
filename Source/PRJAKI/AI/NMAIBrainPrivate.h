
#pragma once

#include "CoreMinimal.h"

namespace
{
	/** NM reads these tables raw, so 4 is a level of its own. */
	inline int32 Lvl5(uint8 V) { return FMath::Clamp<int32>(int8(V), 0, 4); }
	inline float Dist2(const FVector2D& A, const FVector2D& B) { return FVector2D::Distance(A, B); }
}
