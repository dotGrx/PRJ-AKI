// A single's second and run-ins (Docs/PRJAKI_RunIns.md).

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "NMRunIns.generated.h"

class ANMMatchGameMode;
class ANMReferee;
class ANMWrestler;
class UNMRosterData;

UCLASS()
class PRJAKI_API UNMRunIns : public UObject
{
	GENERATED_BODY()

public:
	struct FPick
	{
		FString Row;
		int32 Costume = 0;
		uint8 Role = 0;
	};

	/** The seconds, then run-ins from the other man's rivals. */
	static void Choose(const UNMRosterData* Roster, const FString Rows[2], bool bInterference, FPick Out[2]);

	void Setup(ANMMatchGameMode* InGM, ANMReferee* InRef, ANMWrestler* const InMen[2], ANMWrestler* const InBodies[2]);
	void SetHandicapSide(ANMWrestler* InMan, ANMWrestler* InBody);
	/** The gates: 0x100 | s from s seconds, 0x200 | v in venue v. */
	void SetGates(int32 InGate2, int32 InGate3);

	void PreStep();

	/** One entry at a time. */
	bool TakeLock(int32 Slot);
	void ReleaseLock(int32 Slot);
	bool IsEntering() const { return LockSlot >= 0; }

	ANMWrestler* GetBody(int32 Side) const { return Side >= 0 && Side < 3 ? Bodies[Side].Get() : nullptr; }
	static int32 SideBit(int32 Side) { return 0x10 << FMath::Clamp(Side, 0, 2); }
	int32 GetGate(int32 Side) const;

private:
	bool TryStart(int32 Side);
	bool GateOpen(int32 Gate) const;

	UPROPERTY() TObjectPtr<ANMMatchGameMode> GM;
	UPROPERTY() TObjectPtr<ANMReferee> Ref;
	UPROPERTY() TObjectPtr<ANMWrestler> Men[3];
	UPROPERTY() TObjectPtr<ANMWrestler> Bodies[3];
	int32 Gate[2] = { 0, 0 };
	bool bHandicapSide = false;
	int32 LockSlot = -1;
};
