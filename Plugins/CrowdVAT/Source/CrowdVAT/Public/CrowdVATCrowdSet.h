// CrowdVAT - a crowd set: the people a crowd layer is made of. A layer of a crowd (ACrowdVATActor, UCrowdVATCrowdAsset) names one set, and
// its members only say where they stand: who each of them is gets dealt from the set when the level loads and when a member is painted.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Math/RandomStream.h"
#include "CrowdVATCrowdSet.generated.h"

class UCrowdVATAnimSet;

/** One person of a crowd set. */
USTRUCT(BlueprintType)
struct CROWDVAT_API FCrowdVATVariant
{
	GENERATED_BODY()

	/** The person: mesh, material (skin), clips and behaviour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant") TObjectPtr<UCrowdVATAnimSet> AnimSet;
	/** How many of this person next to the others (a share, not a count). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant", meta = (ClampMin = "0")) float Weight = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Variant") bool bEnabled = true;
};

UCLASS(BlueprintType)
class CROWDVAT_API UCrowdVATCrowdSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** The people. At most 255 are used. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd Set") TArray<FCrowdVATVariant> Variants;
	/** Members closer together than this (cm) are given different people, as far as the set allows. 0: no such rule. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd Set", meta = (ClampMin = "0")) float NeighbourDistance = 130.f;

	/** The variants a crowd can use (enabled, with an anim set and a weight), in order, and their weights. */
	void GetUsable(TArray<UCrowdVATAnimSet*>& OutSets, TArray<float>& OutWeights) const;
	UFUNCTION(BlueprintPure, Category = "Crowd Set") int32 NumUsable() const;
};

/** Dealing a set's people to a layer's members. */
struct CROWDVAT_API FCrowdVATDeal
{
	/** Members by where they stand, to find a member's neighbours. */
	struct CROWDVAT_API FGrid
	{
		double Cell = 100.0;
		TMap<FIntPoint, TArray<int32>> Cells;

		void Reset(double InCell);
		void Add(int32 Index, const FVector& Location);
		FIntPoint Key(const FVector& Location) const;
	};

	/** A variant for every member. Each variant gets its share of the members by weight; members are taken in a random order, each
	 *  getting a variant that none of its neighbours within NeighbourDistance has, where one is left. */
	static void DealAll(const TArray<FTransform>& Members, const TArray<float>& Weights, float NeighbourDistance, FRandomStream& Rng, TArray<uint8>& OutWho);
	/** A variant for one more member at Location, by weight, unlike its neighbours where it can be. Grid holds the members dealt so far. */
	static uint8 DealOne(const TArray<FTransform>& Members, const TArray<uint8>& Who, const FGrid& Grid, const FVector& Location,
		const TArray<float>& Weights, float NeighbourDistance, FRandomStream& Rng);
};
