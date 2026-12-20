// CrowdVAT - a crowd as data: layers of members and the people each layer is made of. The same layers are what an ACrowdVATActor holds
// when its crowd is painted into a level; as an asset, an arena loads it (ACrowdVATActor's Crowd Asset, or UCrowdVATLibrary::SpawnCrowd
// at runtime) instead of carrying painted members in its level. The Crowd Editing Mode saves a level's layers into one and loads one back
// for editing.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "CrowdVATAnimSet.h"
#include "CrowdVATCrowdAsset.generated.h"

class UCrowdVATCrowdSet;

/** A layer of a crowd: where its members stand, the crowd set they are dealt from and how they animate. A member is only a place; who
 *  stands there is dealt from the set when the crowd is built (a level loading, a game starting) and when the member is painted. */
USTRUCT(BlueprintType)
struct CROWDVAT_API FCrowdVATCrowdLayer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Layer") FName Name = TEXT("Crowd");
	/** The people of this layer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Layer") TObjectPtr<UCrowdVATCrowdSet> CrowdSet;
	/** One person for the whole layer, when it has no crowd set. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Layer") TObjectPtr<UCrowdVATAnimSet> AnimSet;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Layer") ECrowdVATMode Mode = ECrowdVATMode::StateMachine;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Layer", meta = (ClampMin = "0")) int32 Mood = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Layer", meta = (ClampMin = "0")) int32 SingleClip = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Layer") FVector2D PlayRate = FVector2D(0.95, 1.05);
	/** On: who stands where is dealt afresh every time the crowd is built, so no two loads of the level look the same. Off: always the
	 *  deal of Seed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Layer") bool bRandomEachLoad = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Layer", meta = (EditCondition = "!bRandomEachLoad")) int32 Seed = 1;
	/** Each member, relative to the crowd's origin (the actor), facing its own +X. Not shown in the details panel: a row per member made
	 *  the editor crawl. Members are edited in the Crowd Editing Mode. */
	UPROPERTY(BlueprintReadWrite, Category = "Layer") TArray<FTransform> Members;
	/** Off in layers saved before crowd sets: their members are turned for their anim set's mesh (its Forward Yaw taken off), and are
	 *  turned back to face +X the first time the layer is built. */
	UPROPERTY() bool bMembersFaceForward = false;

	/** The deal: which of the layer's people each member is (an index into the crowd set's usable variants). Not saved. */
	UPROPERTY(Transient) TArray<uint8> Who;
	/** How many people the deal was made between, and its seed. */
	UPROPERTY(Transient) int32 DealtBetween = 0;
	UPROPERTY(Transient) int32 DealtSeed = 0;

	/** The people this layer deals from, their weights and how far apart two of the same must stand. */
	void GetPeople(TArray<UCrowdVATAnimSet*>& OutSets, TArray<float>& OutWeights, float& OutNeighbourDistance) const;
	bool IsDealt(int32 NumPeople) const { return Who.Num() == Members.Num() && DealtBetween == NumPeople; }
	/** Turns members saved for one mesh to face +X (bMembersFaceForward). */
	void FaceForward();
};

UCLASS(BlueprintType)
class CROWDVAT_API UCrowdVATCrowdAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd") TArray<FCrowdVATCrowdLayer> Layers;

	UFUNCTION(BlueprintPure, Category = "Crowd") int32 NumMembers() const;
};
