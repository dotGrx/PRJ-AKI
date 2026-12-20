// Championship mode's blackboard (Docs/PRJAKI_Championship.md).

#pragma once

#include "CoreMinimal.h"
#include "Story/NMStorySave.h"
#include "NMStoryBlackboard.generated.h"

class UNMSaveGame;

/** One match slot. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryMatchSlot
{
	GENERATED_BODY()

	/** The wrestler id; -1 empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") int32 Id = -1;
	/** The costume Type; -1 empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") int32 Type = -1;
	/** 0 the CPU, n controller n; -1 empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") int32 Controller = -1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") int32 CpuLevel = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") FNMBodyCondition Start;
};

/** An entrant list entry; 0xFFFF unused. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryEntrant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") int32 Id = 0xFFFF;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") int32 Type = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") int32 CpuLevel = 0;
};

UENUM(BlueprintType)
enum class ENMStoryKeyType : uint8
{
	Int,
	Bool,
	/** A wrestler and his costume, written "Row:Costume" (or by his No Mercy id when the roster has no row for him). */
	Cast,
	/** An 8-number condition block, written "a b c d e f g h". */
	Block,
	/** A list of numbers separated by spaces. */
	List,
	Text,
};

/** A key as the viewer lists it. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryKeyInfo
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Story") FName Key;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Story") ENMStoryKeyType Type = ENMStoryKeyType::Int;
	/** Kept in the save. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Story") bool bSaved = false;
	/** What the key is. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Story") FString Description;
};

namespace NMStoryState
{
	constexpr int32 Resume = 0;
	constexpr int32 Overwrite = 1;
	constexpr int32 Chapter = 2;
	constexpr int32 Scene = 3;
	constexpr int32 MatchSetup = 4;
	constexpr int32 Match = 5;
	constexpr int32 Retry = 6;
	constexpr int32 Prize = 7;
	constexpr int32 PrizeDone = 8;
	constexpr int32 Advance = 9;
	constexpr int32 GameOver = 10;
	constexpr int32 TitleWon = 11;
}

USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryBlackboard
{
	GENERATED_BODY()

	/** The story progress kept in the save: chapter, cast, earnings, stage results, conditions and paths taken. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Saved") FNMStorySave Record;

	/** The title, 0..7. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") int32 Title = 0;
	/** The stage, 1..10. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") int32 Stage = 1;
	/** The scene's choice. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") int32 Choice = 0;
	/** Retries of this chapter's match. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") int32 Retries = 0;
	/** The story screen's state (NMStoryState). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") int32 ScreenState = NMStoryState::Chapter;
	/** The branch row's next chapter (0xFFFF: the title won). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") int32 NextChapter = 0;
	/** The scene to play. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") int32 PendingScene = 0;
	/** The gain being counted. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") int32 Gain = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") int32 DisplayStart = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") int32 Counted = 0;
	/** The Yes / No cursor on the screen (0 Yes, 1 No). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") int32 Cursor = 0;
	/** The MONEY op's target. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") int32 MoneyTarget = 0;
	/** Save is hidden on the chapter state. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") bool bSaveHidden = false;
	/** The scene being played (its row). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") int32 Scene = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Story") int32 SceneScript = 0;

	/** The story match's kind word. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Match") int32 KindWord = 0;
	/** The number of entrants. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Match") int32 EntrantCount = 0;
	/** The title on the line, -1 none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Match") int32 BeltOnLine = -1;
	/** The arena. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Match") int32 Arena = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Match") int32 Venue = 0;
	/** 1 doors closed, 2 the run-in kinds' interference. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Match") int32 RuleBits = 0;
	UPROPERTY(EditAnywhere, Category = "Match") FNMStoryMatchSlot Slots[4];
	/** The run-in gates. */
	UPROPERTY(EditAnywhere, Category = "Match") int32 RunInGate[4] = { 0, 0, 0, 0 };
	/** The belt + 1 each slot carries. */
	UPROPERTY(EditAnywhere, Category = "Match") int32 BeltCarried[4] = { 0, 0, 0, 0 };
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Match") TArray<FNMStoryEntrant> Entrants;
	/** The scene's cast slots (id | Type). */
	UPROPERTY(EditAnywhere, Category = "Match") FNMStoryCast SceneCast[8];

	/** The save the globals live in. */
	UPROPERTY(Transient) TObjectPtr<UNMSaveGame> Save;

	FNMStoryBlackboard();

	TArray<FNMStoryKeyInfo> Keys() const;
	bool GetValue(FName Key, FString& Out) const;
	bool SetValue(FName Key, const FString& Value);
	int32 GetInt(FName Key, int32 Default = 0) const;
	bool SetInt(FName Key, int32 Value);
	int32 GetFlag(FName Name) const { const int32* V = Record.Flags.Find(Name); return V ? *V : 0; }
	void SetFlag(FName Name, int32 Value) { Record.Flags.Add(Name, Value); }

	FNMStoryCast& Cast(int32 N) { return Record.Cast[N & 7]; }
	const FNMStoryCast& Cast(int32 N) const { return Record.Cast[N & 7]; }
	int32 Player() const { return Record.Cast[0].Id; }
	int32 Partner() const { return Record.Cast[1].Id; }
	int32 Rival() const { return Record.Cast[2].Id; }
	int32 RivalPartner() const { return Record.Cast[3].Id; }

	void ResetEntrants();

	static FString CastToText(const FNMStoryCast& C);
	static bool CastFromText(const FString& Text, FNMStoryCast& Out);
};
