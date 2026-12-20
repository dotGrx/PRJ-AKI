// CrowdVAT - the crowd of a level: one actor. It holds layers, each a crowd set (the people) and members (the places they stand), painted
// in the Crowd Editing Mode and saved with the level; and it can load a crowd asset (layers saved as data) as well or instead.
//
// A member is only a place. Who stands there is dealt from the layer's crowd set when the crowd is built - a level loading, a game
// starting - and when a member is painted, so a level never has to say who is where. What draws them is built from that deal: one
// instanced crowd (UCrowdVATComponent) per person per layer, transient, nothing of it saved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CrowdVATCrowdAsset.h"
#include "CrowdVATCrowdSet.h"
#include "CrowdVATActor.generated.h"

class UCrowdVATComponent;

UCLASS(ClassGroup = Rendering, hidecategories = (Input, Collision, Replication, HLOD, Physics))
class CROWDVAT_API ACrowdVATActor : public AActor
{
	GENERATED_BODY()

public:
	ACrowdVATActor(const FObjectInitializer& ObjectInitializer);

	/** The actor's root, and the crowd's lighting: its Cast Shadow, Lighting Channels, Shadow Only Channels, Affect Dynamic Indirect
	 *  Lighting, Visible In Ray Tracing and Receives Decals are every built crowd's. It holds no members itself (levels saved before
	 *  crowd sets kept one person's members in it; they become a layer when the level loads). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Crowd") TObjectPtr<UCrowdVATComponent> Crowd;

	/** The painted crowd: layers of members, each dealt from its crowd set. Saved with the level. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TArray<FCrowdVATCrowdLayer> CrowdLayers;

	/** A crowd saved as data to load as well: its layers are built like the painted ones (and are not edited here). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TObjectPtr<UCrowdVATCrowdAsset> CrowdAsset;

	/** Loads another crowd asset (or none) now. */
	UFUNCTION(BlueprintCallable, Category = "Crowd") void LoadCrowdAsset(UCrowdVATCrowdAsset* NewCrowd);
	/** Builds the crowd again from its layers, keeping who stands where. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Crowd") void RebuildCrowd();
	/** Deals every layer's people again (as loading the level does) and builds the crowd. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Crowd") void Reshuffle();
	/** The instanced crowds built from the layers: one per person per layer. */
	UFUNCTION(BlueprintPure, Category = "Crowd") TArray<UCrowdVATComponent*> GetLoadedCrowds() const;
	UFUNCTION(BlueprintPure, Category = "Crowd") bool IsAssetDriven() const { return CrowdAsset != nullptr; }
	/** Members in this actor: painted plus loaded. */
	UFUNCTION(BlueprintPure, Category = "Crowd") int32 NumMembers() const;

	// ---- the painted layers, for the editing tools and for scripts. Transforms are in world space, the member facing its own +X.
	UFUNCTION(BlueprintPure, Category = "Crowd|Layers") int32 NumLayers() const { return CrowdLayers.Num(); }
	/** The layer of this name, or -1. */
	UFUNCTION(BlueprintPure, Category = "Crowd|Layers") int32 FindLayer(FName LayerName) const;
	/** A new, empty layer dealing from CrowdSet (or, with none, of the one person AnimSet). Returns its index. */
	UFUNCTION(BlueprintCallable, Category = "Crowd|Layers") int32 AddLayer(FName LayerName, UCrowdVATCrowdSet* CrowdSet, UCrowdVATAnimSet* AnimSet = nullptr);
	UFUNCTION(BlueprintCallable, Category = "Crowd|Layers") bool RemoveLayer(int32 Layer);
	/** Another crowd set (and / or single person) for the layer: its members are dealt again. */
	UFUNCTION(BlueprintCallable, Category = "Crowd|Layers") void SetLayerPeople(int32 Layer, UCrowdVATCrowdSet* CrowdSet, UCrowdVATAnimSet* AnimSet = nullptr);
	UFUNCTION(BlueprintCallable, Category = "Crowd|Layers") void SetLayerAnimation(int32 Layer, ECrowdVATMode Mode, int32 Mood, int32 SingleClip, FVector2D PlayRate);
	/** Random Each Load on: a new deal whenever the crowd is built. Off: the deal of Seed, every time. */
	UFUNCTION(BlueprintCallable, Category = "Crowd|Layers") void SetLayerDeal(int32 Layer, bool bRandomEachLoad, int32 Seed);
	/** Adds members to a layer, each dealt a person as it lands. Returns how many were added. */
	UFUNCTION(BlueprintCallable, Category = "Crowd|Layers") int32 AddMembers(int32 Layer, const TArray<FTransform>& WorldTransforms, int32 Seed = 0);
	UFUNCTION(BlueprintPure, Category = "Crowd|Layers") int32 NumLayerMembers(int32 Layer) const;
	UFUNCTION(BlueprintPure, Category = "Crowd|Layers") TArray<FTransform> GetLayerMembers(int32 Layer) const;
	/** Who each member of the layer is right now: an index into GetLayerPeople. */
	UFUNCTION(BlueprintPure, Category = "Crowd|Layers") TArray<int32> GetLayerDeal(int32 Layer) const;
	UFUNCTION(BlueprintPure, Category = "Crowd|Layers") TArray<UCrowdVATAnimSet*> GetLayerPeople(int32 Layer) const;

	// ---- editing by what is on screen: a built crowd and one of its instances
	/** Built from a painted layer of this actor (not from the crowd asset), so the tools may edit its members. */
	bool IsPainted(const UCrowdVATComponent* Built) const;
	bool ResolveInstance(const UCrowdVATComponent* Built, int32 Instance, int32& OutLayer, int32& OutMember) const;
	/** One member more on a layer, dealt a person unlike its neighbours where the set allows. */
	bool AddMember(int32 Layer, const FTransform& WorldTransform, FRandomStream& Rng);
	/** Moves a member: the instance to NewInstanceTransform (world), and the layer's record with it. */
	bool MoveInstance(UCrowdVATComponent* Built, int32 Instance, const FTransform& NewInstanceTransform);
	/** Removes members by built crowd and instance. Everyone left keeps who they are. Returns members removed. */
	int32 RemoveInstances(const TMap<UCrowdVATComponent*, TArray<int32>>& Instances);

	virtual void PostRegisterAllComponents() override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }
#if WITH_EDITOR
	virtual void PostEditChangeChainProperty(FPropertyChangedChainEvent& PropertyChangedEvent) override;
	virtual void PostEditUndo() override;
#endif

private:
	/** What was built for one person of one layer: the instanced crowd, and which member of the layer each of its instances is. */
	struct FBuilt
	{
		TWeakObjectPtr<UCrowdVATComponent> Crowd;
		int32 Layer = INDEX_NONE;
		int32 Variant = INDEX_NONE;
		bool bPainted = false;
		TArray<int32> Members;
	};

	UPROPERTY(Transient) TArray<TObjectPtr<UCrowdVATComponent>> LoadedCrowds;
	TArray<FBuilt> Built;
	/** Per painted layer, its members by place, for dealing a painted member unlike its neighbours (made when first needed). */
	TMap<int32, FCrowdVATDeal::FGrid> PaintGrids;
	/** The asset the loaded crowds were built from (rebuild when it differs). */
	TWeakObjectPtr<UCrowdVATCrowdAsset> BuiltFrom;
	bool bBuilt = false;

	void BuildIfNeeded();
	void ClearLoaded();
	/** Members a level saved in the Crowd component itself (before crowd sets) become a layer of that one person. */
	void AdoptLegacyMembers();
	void BuildLayer(FCrowdVATCrowdLayer& Layer, int32 LayerIndex, bool bPainted);
	/** A new instanced crowd for one person of a layer, lit like the Crowd component. Not registered yet. */
	UCrowdVATComponent* MakeCrowd(const FCrowdVATCrowdLayer& Layer, UCrowdVATAnimSet* AnimSet, int32 Variant);
	FBuilt* FindBuilt(const UCrowdVATComponent* Crowd);
	const FBuilt* FindBuilt(const UCrowdVATComponent* Crowd) const;
	/** The Crowd component's lighting settings onto the built crowds. */
	void ApplyLightingToLoaded();
};
