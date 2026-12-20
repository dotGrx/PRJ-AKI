// The wrestlers' hand shapes: animation events set a hand state, and each hand and finger node then shows the wrestler's own
// part or a shared model. VPW2 and WrestleMania 2000 wrestlers use VPW2's two-texture models. Docs/NM_HandParts.md

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "NMHandParts.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;

UCLASS()
class PRJAKI_API UNMHandParts : public UActorComponent
{
	GENERATED_BODY()

public:
	UNMHandParts();

	/** Finds the part sections and joints for the body's mesh; state 0. */
	void Setup(USkeletalMeshComponent* InBody, int32 InHandBody, const class UNMHandSet* InSet, bool bInDefJamStyle = false);

	void SetState(int32 InState);

	void HandleEvent(int32 EventCode);

	/** Call once per NM frame before that frame's events: No Mercy swaps after drawing, so a new state shows a frame later. */
	void Commit();

	/** The models follow the body's visibility (SetVisibility on the body doesn't reach them). */
	void SyncVisibility();

	int32 GetState() const { return State; }

private:
	void ApplyNode(int32 Node, int32 Variant);
	int32 ModelFile(int32 Node, int32 Variant) const;
	int32 VariantOf(int32 Node) const;

	struct FNode
	{
		int32 Slot = INDEX_NONE;
		int32 Section = INDEX_NONE;
		int32 Shown = 0;              // the variant shown now (-1: none yet)
		bool bModel = false;
		UStaticMeshComponent* Model = nullptr;
	};

	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Body;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Models;
	UPROPERTY() TArray<TObjectPtr<class UStaticMesh>> Loaded;
	FNode Nodes[4];
	int32 HandBody = 1;
	int32 State = 0;
	UPROPERTY() TObjectPtr<const class UNMHandSet> Set;
	bool bSharedAtRest = false;
};
