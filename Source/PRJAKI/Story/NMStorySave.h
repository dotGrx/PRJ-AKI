// Championship mode's saved story record.

#pragma once

#include "CoreMinimal.h"
#include "Match/NMMatchFacts.h"
#include "NMStorySave.generated.h"

/** One of the story's participants: a wrestler and his Type. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryCast
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") FString Row;
	/** The costume number, counted from 0 (the wrestler's Type minus one). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") int32 Costume = 0;
	/** No Mercy's wrestler id; 0 = nobody. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") int32 Id = 0;

	bool IsEmpty() const { return Row.IsEmpty() && Id == 0; }
	int32 Packed() const { return (Id & 0xFFF) | (Costume & 3) << 12; }
	bool operator==(const FNMStoryCast& O) const { return Row == O.Row && Costume == O.Costume && Id == O.Id; }
};

/** One stage's match. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStoryStageResult
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "NM Story") FNMStoryCast Participants[4];
	/** The chapter's match type. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") int32 MatchType = 0;
	/** The result code. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") int32 Result = 0;

	int32 Word(int32 Index) const
	{
		return Index >= 0 && Index < 4 ? Participants[Index].Packed() : Index == 4 ? (MatchType & 0xFF) << 8 | (Result & 0xFF) : 0;
	}
};

/** The story record. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMStorySave
{
	GENERATED_BODY()

	/** The chapter; 0 = no story. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") int32 Chapter = 0;
	/** The story's participants. */
	UPROPERTY(EditAnywhere, Category = "NM Story") FNMStoryCast Cast[8];
	/** The story's WF$, paid out at a title win. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Story") int32 Earnings = 0;
	/** Each stage's match. */
	UPROPERTY(EditAnywhere, Category = "NM Story") FNMStoryStageResult StageResults[10];
	/** The player's and partner's condition. */
	UPROPERTY(EditAnywhere, Category = "NM Story") FNMBodyCondition Condition[2];
	/** Per stage played: index << 4 | next index; 0xFF = not played. */
	UPROPERTY(EditAnywhere, Category = "NM Story") uint8 Path[10] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
	/** An authored story's named flags. */
	UPROPERTY(EditAnywhere, Category = "NM Story") TMap<FName, int32> Flags;

	bool IsActive() const { return Chapter != 0; }
};
