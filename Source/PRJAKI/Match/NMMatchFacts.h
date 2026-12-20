// What a match leaves for a mode that judges it (Championship), and the condition a slot starts it in.

#pragma once

#include "CoreMinimal.h"
#include "Core/NMTypes.h"
#include "NMMatchFacts.generated.h"

/** A wrestler's condition block as No Mercy keeps it: health, five body parts, bleeding, the hurt part. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMBodyCondition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "NM") uint8 Bytes[8] = { 0xFF, 50, 50, 50, 50, 50, 0, 0 };

	bool IsDefault() const
	{
		return Bytes[0] == 0xFF && Bytes[1] == 50 && Bytes[2] == 50 && Bytes[3] == 50 && Bytes[4] == 50 && Bytes[5] == 50 && Bytes[6] == 0 && Bytes[7] == 0;
	}
};

/** The match's end as Championship's conditions read it. bValid false: the match wrote none. */
USTRUCT()
struct PRJAKI_API FNMMatchFacts
{
	GENERATED_BODY()

	UPROPERTY() bool bValid = false;
	/** Where the match ended: the ring, 10..19 a stage area, 20..24 a backstage room. */
	UPROPERTY() int32 EndVenue = -1;
	/** Hits, [attacker x 4 + victim]. */
	UPROPERTY() int32 Hits[16] = {};
	/** Weapon hits, [attacker x 4 + victim]. */
	UPROPERTY() int32 WeaponHits[16] = {};
	/** 4 << slot bleeding; 0x40 the announce table broke; 1 / 2 a single's run-in sides. */
	UPROPERTY() int32 EndBits = 0;
	/** A Royal Rumble's entrants. */
	UPROPERTY() int32 RumbleEntrants = 0;
	/** Eliminations each slot made. */
	UPROPERTY() int32 RumbleEliminationsMade[4] = {};
	/** Each slot's condition at the end. */
	UPROPERTY() FNMBodyCondition EndCondition[4];

	int32 HitsBy(int32 Attacker, int32 Victim, bool bWeapons) const
	{
		return Attacker >= 0 && Attacker < 4 && Victim >= 0 && Victim < 4 ? (bWeapons ? WeaponHits : Hits)[Attacker * 4 + Victim] : 0;
	}
	bool WasBleeding(int32 Slot) const { return Slot >= 0 && Slot < 4 && (EndBits & (4 << Slot)) != 0; }
	bool TableBroken() const { return (EndBits & 0x40) != 0; }
};
