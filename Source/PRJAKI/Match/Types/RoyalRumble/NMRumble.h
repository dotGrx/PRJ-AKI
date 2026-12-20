// The Royal Rumble's match-wide state; the wrestler states are in NMWrestlerRumble.cpp (Docs/NM_RoyalRumble.md).

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Core/NMGameInstance.h"
#include "Core/NMTypes.h"
#include "NMRumble.generated.h"

class ANMWrestler;
class ANMMatchGameMode;

USTRUCT()
struct FNMRumbleEntrant
{
	GENERATED_BODY()
	UPROPERTY() FString Row;
	UPROPERTY() int32 Costume = 0;
	UPROPERTY() TObjectPtr<ANMWrestler> Actor;
};

UCLASS()
class PRJAKI_API UNMRumble : public UObject
{
	GENERATED_BODY()

public:
	/** InTeamSize: all 0 when it is not a Team Battle. InSlots: 4, or the Ring Capacity (4..9; a Team Battle 4). */
	void Setup(ANMMatchGameMode* InGM, const TArray<FNMRumbleEntrant>& InEntrants, const int32 InTeamSize[4], bool bInTimeCount, bool bInEntrantCamera, float InEntryZ,
		int32 InSlots = 4);
	/** Further slots pair across the ring (4 and 5, 6 and 7); one left without a partner takes slot 0. */
	static int32 StartTarget(int32 Slot, int32 NumSlots);
	int32 GetSlots() const { return Slots; }
	static int32 StartIndex(int32 Slot, const int32 TeamSize[4]);

	int32 GetCount() const { return Entrants.Num(); }
	int32 GetNextIndex() const { return NextIndex; }
	const FNMRumbleEntrant* GetEntrant(int32 Index) const { return Entrants.IsValidIndex(Index) ? &Entrants[Index] : nullptr; }
	int32 Remaining() const;
	bool IsTeamBattle() const { return bTeamBattle; }
	int32 TeamLeft(int32 Slot) const;
	int32 GetSlotIndex(int32 Slot) const { return SlotIndex[SlotOf(Slot)]; }
	int32 GetTeamEnd(int32 Slot) const { return TeamEnd[SlotOf(Slot)]; }
	bool IsTeamLast(int32 Slot) const { return bTeamLast[SlotOf(Slot)]; }

	void PreStep();
	void PostStep();

	void Book(ANMWrestler* Loser);
	bool EndsMatch(int32 Slot) const;
	/** CreditSlot < 0: nobody is credited. */
	void Count(int32 CreditSlot, int32 LoserSlot, int32 Code);
	void NoteOut(int32 Slot);
	void Mark(int32 Slot, bool bCpu);
	const FNMRumbleSlotResult& GetResult(int32 Slot) const { return Result[SlotOf(Slot)]; }
	void WriteResult(int32 Decision, int32 WinnerSlot);

	bool TakeLock(int32 Slot);
	void ReleaseLock(int32 Slot);
	int32 GetLockSlot() const { return LockSlot; }
	void SetFreeze(bool bOn) { bFreeze = bOn; }
	/** Every pad reads zero, pins and holds are let go. Never with the entrant camera off. */
	bool IsFrozen() const { return bFreeze && bEntrantCamera; }
	bool IsTimeCount() const { return bTimeCount; }
	bool HasEntrantCamera() const { return bEntrantCamera; }
	void SetEntrantCamera(bool bOn) { bEntrantCamera = bOn; }
	float GetEntryZ() const { return EntryZ; }

	void SetCameraWord(int32 Word) { CameraWord = Word; }
	int32 GetCameraWord() const { return bEntrantCamera ? CameraWord : 0; }
	void RequestTheme(int32 MusicId) { ThemeRequest = MusicId; }
	int32 GetThemeRequest() const { return ThemeRequest; }

	void ShowCountdown(int32 N);
	void HideCountdown();
	int32 GetCountdown() const { return CountdownN; }           // -1 = never shown
	int32 GetCountdownOffset() const { return CountdownOff; }   // 110 = off screen, 7 = in place
	void CallName(const ANMWrestler* W);
	int32 GetNameOpen() const { return NameOpen; }
	bool IsNameClosing() const { return !bNameCalled && NameOpen > 0; }
	const ANMWrestler* GetNamed() const { return Named; }

	void RequestSwap(int32 Slot) { SwapSlot = Slot; }

private:
	int32 SlotOf(int32 Slot) const { return FMath::Clamp(Slot, 0, NM::MaxBodies - 1); }
	UPROPERTY() TObjectPtr<ANMMatchGameMode> GM;
	UPROPERTY() TArray<FNMRumbleEntrant> Entrants;
	UPROPERTY() FNMRumbleSlotResult Result[NM::MaxBodies];
	int32 Slots = 4;
	int32 NextIndex = 4;
	bool bTeamBattle = false;
	int32 SlotIndex[NM::MaxBodies] = { 0, 1, 2, 3, 4, 5, 6, 7, 8 };
	int32 TeamEnd[NM::MaxBodies] = {};
	bool bTeamLast[NM::MaxBodies] = {};
	int32 LockSlot = -1;
	bool bFreeze = false;
	bool bTimeCount = false;
	bool bEntrantCamera = true;
	float EntryZ = 2450.f;
	int32 CameraWord = 0;
	int32 ThemeRequest = -1;
	int32 CountdownN = -1;
	int32 CountdownOff = 110;
	int32 CountdownStep = -1;
	bool bCountdownOut = false;
	UPROPERTY() TObjectPtr<const ANMWrestler> Named;
	bool bNameCalled = false;
	int32 NameOpen = 0;
	int32 SwapSlot = -1;
};
