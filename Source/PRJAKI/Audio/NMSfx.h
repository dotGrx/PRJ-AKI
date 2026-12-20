// One of No Mercy's sound effects as its voice: one stem per (send, root) group of its layers, started together at one pitch.

#pragma once

#include "CoreMinimal.h"

class UAudioComponent;
class USoundBase;

namespace NMSfx
{
	/** Ids from 0xB5 are silent. */
	constexpr int32 NumIds = 0xB5;
	constexpr int32 MaxStems = 4;

	PRJAKI_API int32 NumStems(int32 Sfx);
	PRJAKI_API int32 Priority(int32 Sfx);
	PRJAKI_API int32 Channels(int32 Sfx);
	PRJAKI_API bool RandomPitch(int32 Sfx, int32& Low, int32& High);
	PRJAKI_API int32 StemSend(int32 Sfx, int32 Stem);
	PRJAKI_API bool StemIsRoot(int32 Sfx, int32 Stem);
	PRJAKI_API int32 StemFx(int32 Sfx, int32 Stem, int32 EffectsBase);
	/** The id is rendered (not one of the three that sustain until stopped: 74, 87, 151). */
	PRJAKI_API bool IsRendered(int32 Sfx);
	PRJAKI_API FString StemObjectPath(int32 Sfx, int32 Stem);

	/** Out[0] is the longest stem, so its IsPlaying() is the voice's. */
	PRJAKI_API bool CreateVoice(UObject* WorldContext, int32 Sfx, const TArray<USoundBase*>& Sounds, float Volume, float Pitch, int32 EffectsBase,
		TArray<UAudioComponent*>& Out);

	PRJAKI_API UAudioComponent* Play2D(UObject* WorldContext, int32 Sfx, float Volume = 1.f, int32 EffectsBase = 0);
}
