// The match rules (Docs/NM_MatchRules.md): No Mercy's 12-byte rule record per match type, kept as data, and the rule word derived from it.

#pragma once

#include "CoreMinimal.h"
#include "NMMatchRules.generated.h"

namespace NMRule
{
	constexpr uint32 TKO = 0x1;
	constexpr uint32 RopeBreak = 0x2;
	constexpr uint32 Submission = 0x10;
	constexpr uint32 Pinfall = 0x20;
	constexpr uint32 NoTag = 0x40;
	constexpr uint32 Interference = 0x200;
	constexpr uint32 InstantRingOut = 0x400;
	constexpr uint32 Blood = 0x800;
	constexpr uint32 FirstBlood = 0x1000;
	constexpr uint32 DQ = 0x2000;
	constexpr uint32 FallsAnywhere = 0x4000;
	constexpr uint32 TimeCount = 0x40000;
	constexpr uint32 IronMan = 0x80000;
}

namespace NMMatchType
{
	constexpr uint32 Single = 0x1000;
	constexpr uint32 Tag = 0x2000;
	constexpr uint32 TripleThreat = 0x8000;
	constexpr uint32 Handicap = 0x20000;
	constexpr uint32 RoyalRumble = 0x4000;
	constexpr uint32 TeamBattle = 0x4000000;
	constexpr uint32 Cage = 0x10000;
	constexpr uint32 GuestReferee = 0x80000;
	constexpr uint32 Ladder = 0x100000;
	constexpr uint32 Belt = 0x1000000;
	constexpr uint32 Story = 0x400000;
	constexpr uint32 IronMan = 0x8000000;
	constexpr uint32 KingOfTheRing = 0x10000000;
	constexpr uint32 PayPerView = 0x20000000;
	constexpr uint32 Championship = 0x40000000;
}

/** Ring Out option, in option value order. */
UENUM(BlueprintType)
enum class ENMRingOut : uint8
{
	Count10,
	Count20,
	FallsCountAnywhere,
	Off,
};

/** Bloodshed option. */
UENUM(BlueprintType)
enum class ENMBloodRule : uint8
{
	On,
	FirstBlood,
	Off,
};

/** One match type's rule record (switches true = option 0). */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMMatchRules
{
	GENERATED_BODY()

	/** Time Limit: 0..5 = 5 / 10 / 15 / 30 / 60 minutes / none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") int32 TimeLimitOption = 5;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") ENMRingOut RingOut = ENMRingOut::Off;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") bool bPinfall = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") bool bSubmission = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") bool bTKO = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") bool bRopeBreak = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") bool bDQ = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") ENMBloodRule Blood = ENMBloodRule::On;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") bool bInterference = true;
	/** The game option "Replay": the in-match instant replay of the big moves. -NMReplay=0/1. The post-match replay does not depend on it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") bool bReplay = true;
	/** The match kind (NMMatchType). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") int32 MatchFlags = 0x1000;
	/** The Royal Rumble's Count Out option: 0 Lose (the floor eliminates), 1 Hardcore, 2 No. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") int32 RumbleCountOut = 2;
	/** The Royal Rumble's Time Count option. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") bool bTimeCount = false;
	/** The Royal Rumble's Ring Capacity (0..5 = 4..9 slots): how many men in the ring at once. NM's Rumble is 4; a Team Battle stays 4. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") int32 RingCapacity = 4;
	/** A tag kind's Tag Help Time: 0..4 = 5 / 10 / 20 / 30 / 60 sec., 5 = No Tag. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") int32 TagHelpTime = 0;
	/** Rule bits a Championship chapter forces whatever the kind's record says (Interference, the doors closed). 0 for every other mode. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") int32 ForcedRuleBits = 0;
	bool IsStory() const { return (uint32(MatchFlags) & NMMatchType::Story) != 0; }
	bool IsRoyalRumble() const { return (uint32(MatchFlags) & NMMatchType::RoyalRumble) != 0; }
	bool IsTag() const { return (uint32(MatchFlags) & NMMatchType::Tag) != 0; }
	bool IsNoTag() const { return IsTag() && (TagHelpTime >= 5 || IsLadder()); }
	int32 TagHelpUpdates() const;
	/** NM's twelve bytes plus the port's byte 12 (Ring Capacity). */
	static constexpr int32 RecordBytes = 13;

	bool IsTripleThreat() const { return (uint32(MatchFlags) & NMMatchType::TripleThreat) != 0; }
	bool IsHandicap() const { return (uint32(MatchFlags) & NMMatchType::Handicap) != 0; }
	bool IsThreeWay() const { return (uint32(MatchFlags) & (NMMatchType::TripleThreat | NMMatchType::Handicap)) != 0; }
	static int32 RuleSetSlotOf(int32 InMatchFlags);
	bool IsLadder() const { return (uint32(MatchFlags) & NMMatchType::Ladder) != 0; }
	bool IsCage() const { return (uint32(MatchFlags) & NMMatchType::Cage) != 0; }
	bool IsGuestReferee() const { return (uint32(MatchFlags) & NMMatchType::GuestReferee) != 0; }
	bool HasBelt() const { return (uint32(MatchFlags) & NMMatchType::Belt) != 0; }
	bool IsIronMan() const { return (uint32(MatchFlags) & NMMatchType::IronMan) != 0; }
	static FNMMatchRules Ladder(bool bBelt);

	static FNMMatchRules FromPreset(int32 Index);
	static FNMMatchRules FromOptionBytes(const uint8 Bytes[12]);
	static FNMMatchRules FromRecord(const uint8* Bytes, int32 InMatchFlags, int32 NumBytes = 12);
	static const uint8* BuiltInRow(int32 Row);
	static bool IsDrawRecord(const uint8 Bytes[12], int32 InMatchFlags);
	static FNMMatchRules FromCommandLine();

	uint32 RuleWord() const;
	int32 RingOutCount() const;
	int32 TimeLimitMinutes() const;
	FString Describe() const;

private:
	static FNMMatchRules FromRecordLadder(const uint8* Bytes, int32 InMatchFlags);
	static FNMMatchRules FromRecordCage(const uint8* Bytes, int32 InMatchFlags);
	static void ReadRecordTag(FNMMatchRules& R, const uint8* Bytes);
	static void ReadRecordIronMan(FNMMatchRules& R, const uint8* Bytes);
	static void ReadRecordRumble(FNMMatchRules& R, const uint8* Bytes, int32 InMatchFlags, int32 NumBytes);
	static void ReadRecordGuestReferee(FNMMatchRules& R);
	static void ReadRecordThreeWay(FNMMatchRules& R);
	static void SwitchesLadder(FNMMatchRules& R, const TCHAR* Cmd);
	static void SwitchesCage(FNMMatchRules& R, const TCHAR* Cmd);
	static void SwitchesGuestReferee(FNMMatchRules& R);
	static void SwitchesRumble(FNMMatchRules& R, const TCHAR* Cmd);
	static void SwitchesIronMan(FNMMatchRules& R);
	static void SwitchesTag(FNMMatchRules& R, const TCHAR* Cmd);
	static void SwitchesThreeWay(FNMMatchRules& R, const TCHAR* Cmd, const FString& RefRow);
	uint32 RuleWordLadderOrCage() const;
	uint32 RuleWordRumble() const;
};
