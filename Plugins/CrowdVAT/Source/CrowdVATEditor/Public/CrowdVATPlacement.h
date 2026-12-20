// CrowdVAT editor - placing, grounding and removing crowd members in the editor world. The Crowd Editing Mode's tools call these, and
// so can Python and Blueprints (UCrowdVATEditorLibrary), each call one undoable transaction.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Math/RandomStream.h"
#include "CrowdVATAnimSet.h"
#include "CrowdVATPlacement.generated.h"

class ACrowdVATActor;
class UCrowdVATComponent;
class UCrowdVATCrowdAsset;
class UCrowdVATCrowdSet;
class UCrowdVATEditSettings;
class UWorld;

/** One member as it is drawn: a built crowd (one person of one layer) and its instance index. */
USTRUCT(BlueprintType)
struct CROWDVATEDITOR_API FCrowdVATMemberRef
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Crowd") TObjectPtr<UCrowdVATComponent> Crowd = nullptr;
	UPROPERTY(BlueprintReadOnly, Category = "Crowd") int32 Index = INDEX_NONE;
};

struct CROWDVATEDITOR_API FCrowdVATPlacement
{
	/** Built from a painted layer of its ACrowdVATActor (crowds built from a crowd asset are not edited). */
	static bool IsEditable(const UCrowdVATComponent* Crowd);
	/** Every editable built crowd in the world: one per person per painted layer. */
	static TArray<UCrowdVATComponent*> AllCrowds(UWorld* World);
	/** The crowd actors that hold painted layers (not the ones that only load a crowd asset). A level needs one. */
	static TArray<ACrowdVATActor*> PaintedActors(UWorld* World);
	/** The level's crowd actor (the one with the most members when an older level has several), made if there is none. */
	static ACrowdVATActor* FindOrCreateActor(UWorld* World);
	/** The settings' layer on the level's crowd actor, made with the settings' crowd set and animation if the actor has none of that name. */
	static int32 FindOrCreateLayer(UWorld* World, const UCrowdVATEditSettings* Settings, ACrowdVATActor*& OutActor);

	/** The level's painted layers into the asset, members relative to Origin. Rebuilds the actors that load the asset and shows them
	 *  again. Returns members saved. */
	static int32 SaveToAsset(UWorld* World, UCrowdVATCrowdAsset* Asset, const FTransform& Origin);
	/** The asset's layers into the level's crowd actor as painted layers (at Origin), hiding the actors that load the asset meanwhile. */
	static int32 LoadForEditing(UWorld* World, UCrowdVATCrowdAsset* Asset, const FTransform& Origin, bool bReplace);
	/** Removes the level's painted layers (the crowd actor stays, with its lighting), and shows the actors that load crowd assets again.
	 *  Returns members removed. */
	static int32 ClearEditable(UWorld* World);
	/** A new, empty crowd asset at Folder/BaseName (a unique name). */
	static UCrowdVATCrowdAsset* CreateCrowdAsset(const FString& Folder, const FString& BaseName);
	/** First surface along From -> To (complex collision, visibility channel). Crowds have no collision, so they never block. */
	static bool TraceSurface(UWorld* World, const FVector& From, const FVector& To, FHitResult& OutHit);
	/** Members within Radius of Center on the ground plane (and within max(Radius, 300) of its height). */
	static void GatherInDisc(UWorld* World, const FVector& Center, float Radius, TArray<FCrowdVATMemberRef>& Out);
	static FVector TargetPoint(const UCrowdVATEditSettings* Settings);
	/** The yaw a member faces: toward the target (or any way), plus the jitter. */
	static float MemberYaw(const UCrowdVATEditSettings* Settings, const FVector& At, FRandomStream& Rng);
	/** Every painted member of the level onto one layer of one crowd actor, dealt from CrowdSet; the other painted actors are removed.
	 *  Members keep their place, facing and size. Returns members. */
	static int32 ConvertToSet(UWorld* World, UCrowdVATCrowdSet* CrowdSet, FName LayerName);

	/** Paint brush: fills the disc to the settings' density, keeping the minimum spacing. Returns members added. */
	static int32 Paint(UWorld* World, const UCrowdVATEditSettings* Settings, const FVector& Center, FRandomStream& Rng);
	/** One member at a surface point. FacingYaw (degrees, world): the way the member faces instead of the settings' (target or random). */
	static int32 PlaceOne(UWorld* World, const UCrowdVATEditSettings* Settings, const FVector& Location, const FVector& Normal, FRandomStream& Rng,
		TOptional<float> FacingYaw = TOptional<float>());
	/** The grid tool's points between two corners: rows across the direction to the target, front row nearest it. */
	static void GridPoints(const UCrowdVATEditSettings* Settings, const FVector& CornerA, const FVector& CornerB, TArray<FVector>& OutPoints, TArray<int32>& OutRows);
	static int32 PlaceGrid(UWorld* World, const UCrowdVATEditSettings* Settings, const FVector& CornerA, const FVector& CornerB, FRandomStream& Rng);
	/** The line tool's points: members evenly along Start -> End (both ends included, about GridSpacing.X apart), then LineRows - 1 more
	 *  rows behind it, GridSpacing.Y apart. Behind is away from the target with Face Target on, else away from FrontHint. OutBack is the
	 *  unit direction from the line to its rows behind. */
	static void LinePoints(const UCrowdVATEditSettings* Settings, const FVector& Start, const FVector& End, const FVector& FrontHint,
		TArray<FVector>& OutPoints, TArray<int32>& OutRows, FVector& OutBack);
	/** Places the line tool's points. Members face the target, or with Face Target off, the line's front. */
	static int32 PlaceLine(UWorld* World, const UCrowdVATEditSettings* Settings, const FVector& Start, const FVector& End, const FVector& FrontHint, FRandomStream& Rng);
	/** Drops members onto the surface below them (plus ZOffset). Returns members moved. */
	static int32 Ground(UWorld* World, const TArray<FCrowdVATMemberRef>& Members, float ZOffset);
	/** Removes members. Returns members removed. */
	static int32 Remove(const TArray<FCrowdVATMemberRef>& Members);
	static int32 CountMembers(UWorld* World);
};

/** The placement tools for scripts: each call works on the editor world as one undoable step. */
UCLASS()
class CROWDVATEDITOR_API UCrowdVATEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** One paint dab at Center (the brush radius and density are the settings'). Returns members added. */
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static int32 PaintCrowd(UCrowdVATEditSettings* Settings, FVector Center, int32 Seed = 1);
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static int32 PlaceCrowdMember(UCrowdVATEditSettings* Settings, FVector Location, int32 Seed = 1);
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static int32 PlaceCrowdGrid(UCrowdVATEditSettings* Settings, FVector CornerA, FVector CornerB, int32 Seed = 1);
	/** The line tool from Start to End. FrontHint: the side the line faces when Face Target is off (the viewport camera, in the mode). */
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static int32 PlaceCrowdLine(UCrowdVATEditSettings* Settings, FVector Start, FVector End, FVector FrontHint, int32 Seed = 1);
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static int32 EraseCrowd(FVector Center, float Radius);
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static int32 GroundCrowd(FVector Center, float Radius, float ZOffset = 0.f);
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static int32 CountCrowdMembers();
	/** Members within Radius of Center: their locations (world). */
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static TArray<FTransform> CrowdMembersNear(FVector Center, float Radius);
	/** Saves the level's painted crowd into the asset (members relative to the world origin). Returns members saved. */
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static int32 SaveCrowdToAsset(UCrowdVATCrowdAsset* Asset);
	/** Puts the asset's members into the level as a painted crowd to edit. Returns members loaded. */
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static int32 LoadCrowdAssetForEditing(UCrowdVATCrowdAsset* Asset, bool bReplace = true);
	/** Removes the level's painted crowd. Returns members removed. */
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static int32 ClearLevelCrowd();
	/** Creates an empty crowd asset (unique name in Folder). */
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static UCrowdVATCrowdAsset* NewCrowdAsset(FString Folder = TEXT("/Game/Crowds"), FString BaseName = TEXT("Crowd"));
	/** The level's crowd actor (none: null). */
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static ACrowdVATActor* GetLevelCrowdActor();
	/** Every painted member of the level onto one layer of one crowd actor, dealt from the crowd set (members keep their place, facing and
	 *  size; other painted crowd actors are removed). For levels painted before crowd sets. Returns members. */
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static int32 ConvertLevelCrowdToSet(UCrowdVATCrowdSet* CrowdSet, FName LayerName = TEXT("Crowd"));
	/** Deals the level's crowd again, as loading the level does. */
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static void ReshuffleLevelCrowd();
	/** A new crowd set asset (unique name in Folder) of these anim sets, each with its weight (1 where Weights is shorter). */
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static UCrowdVATCrowdSet* NewCrowdSet(FString Folder, FString BaseName,
		const TArray<UCrowdVATAnimSet*>& AnimSets, const TArray<float>& Weights);
	/** Switches the level editor into the Crowd Editing Mode. */
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static bool ActivateCrowdEditingMode();
	UFUNCTION(BlueprintCallable, Category = "Crowd Editing") static bool IsCrowdEditingModeActive();
};
