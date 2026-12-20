// The character light (Docs/PRJAKI_CharacterLight.md).

#pragma once

#include "CoreMinimal.h"

namespace NMCharacterLight
{
	inline const FVector MatchPosition(0.f, 0.f, 400.f);
	constexpr float MatchAmbient = 108.f / 255.f;

	PRJAKI_API void Set(const UObject* WorldContext, const FVector& Position, float Ambient);
	PRJAKI_API void Reset(const UObject* WorldContext);
}
