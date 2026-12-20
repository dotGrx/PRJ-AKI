// PRJ AKI - the ring as a placeable actor (Docs/NM_RingActor.md)

#pragma once

#include "CoreMinimal.h"
#include "Arena/NMRopes.h"
#include "Arena/NMProps.h"
#include "Core/NMPaths.h"
#include "NMRingActor.generated.h"

class UBoxComponent;
class USphereComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class ANMWrestler;

UCLASS(Blueprintable, BlueprintType)
class PRJAKI_API ANMRingActor : public ANMRopes
{
	GENERATED_BODY()

public:
	ANMRingActor();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** The match starts at this ring. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring") bool bPrimaryRing = false;
	/** The barricade around this ring: its meshes and walls. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring") bool bBarricade = true;
	/** Keep the barricade when the level has several rings (it closes the floor: nobody can walk to the other ring). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring") bool bBarricadeWithSeveralRings = false;
	/** The barricade's surface (its impact sounds by the arena's style). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring|Surfaces")
	TSoftObjectPtr<class UNMPhysicalMaterial> BarricadeSurface = TSoftObjectPtr<UNMPhysicalMaterial>(FSoftObjectPath(NMPaths::BarricadeSurface));
	/** Floor_Mats + Floor_Outer: the arena floor pieces around this ring. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring") bool bFloorMeshes = true;
	/** Swap the mat / apron / floor materials for shadow receivers lit by this ring's four key lights (the NM Key Light actors saved in the map). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring") bool bKeyLights = true;
	/** Puts this ring's four key lights in the level over its corners, replacing the ones it has, attached to the ring. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "NM Ring") int32 PlaceKeyLights();
	/** This ring's key lights in the level (NM Key Light actors whose Ring is this one), in corner order. */
	UFUNCTION(BlueprintCallable, Category = "NM Ring") TArray<class ANMKeyLight*> GetKeyLights() const;
	/** The volumes that follow Vol_RingInterior / Vol_RingOuter with NM's offsets (rope contact, turnbuckles, apron, slopes). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring") bool bAutoFitVolumes = true;
	/** A ring whose corner posts stand on the floor outside the skirt's corners (Def Jam's ring). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring", meta = (ClampMin = "0")) float FloorPostSize = 0.f;

	/** The ring's cage variant: what this ring shows while a steel cage stands on it (No Mercy's smaller ring, the rope ties hidden). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring|Cage") TObjectPtr<UStaticMesh> CageMat;
	/** In the order of the Apron_* components. */
	UPROPERTY(EditAnywhere, Category = "NM Ring|Cage") TObjectPtr<UStaticMesh> CageApron[8];
	/** Corners XnegZpos, XnegZneg, XposZneg, XposZpos. */
	UPROPERTY(EditAnywhere, Category = "NM Ring|Cage") TObjectPtr<UStaticMesh> CagePost[4];
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring|Cage") TObjectPtr<UStaticMesh> CageFloorMats;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring|Cage") TObjectPtr<UStaticMesh> CageFloorOuter;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring|Cage") bool bCageHidesRopeTies = true;
	/** The cage stands on this ring (ANMCageActor::SetStanding) or comes down. */
	UFUNCTION(BlueprintCallable, Category = "NM Ring|Cage") void ShowCageVariant(bool bOn);
	bool IsCageVariantShown() const { return bCageShown; }

	/** The mat (canvas + apron top): rides the mat spring. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Mat;
	/** One of the eight apron skirt pieces; they move with the mat's spring. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Apron_Zpos_Xneg;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Apron_Zpos_Xpos;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Apron_Xpos_Zneg;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Apron_Xpos_Zpos;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Apron_Zneg_Xneg;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Apron_Zneg_Xpos;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Apron_Xneg_Zneg;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Apron_Xneg_Zpos;
	// Corner c: NM's corner 0 game (+,+) = local XnegZpos, 1 XnegZneg, 2 XposZneg, 3 XposZpos.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Corner_XnegZpos_Post;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Corner_XnegZpos_Turnbuckles;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Corner_XnegZpos_RopeTies;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Corner_XnegZneg_Post;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Corner_XnegZneg_Turnbuckles;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Corner_XnegZneg_RopeTies;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Corner_XposZneg_Post;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Corner_XposZneg_Turnbuckles;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Corner_XposZneg_RopeTies;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Corner_XposZpos_Post;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Corner_XposZpos_Turnbuckles;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Corner_XposZpos_RopeTies;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Floor_Mats;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Floor_Outer;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Barricade_0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Barricade_1;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Barricade_2;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Barricade_3;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Barricade_4;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Barricade_5;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Barricade_6;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Barricade_7;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Barricade_8;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Mesh") TObjectPtr<UStaticMeshComponent> Barricade_9;
	TObjectPtr<UStaticMeshComponent> ApronMeshes[8], PostMeshes[4], TurnbuckleMeshes[4], RopeTieMeshes[4], FloorMeshes[2], BarricadeMeshes[10];

	/** Inside the ropes: half size = the rope planes, the bottom = the mat. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_RingInterior;
	/** The whole ring: half size = the skirt planes. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_RingOuter;
	// Rope contact, side S: the inner face is the side's collision face.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_Rope_Zpos;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_Rope_Xneg;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_Rope_Zneg;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_Rope_Xpos;
	// The apron box of side S.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_Apron_Zpos;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_Apron_Xneg;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_Apron_Zneg;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_Apron_Xpos;
	// Corner c: centre = the post, radius = the stand distance.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<USphereComponent> Vol_Turnbuckle_XnegZpos;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<USphereComponent> Vol_Turnbuckle_XnegZneg;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<USphereComponent> Vol_Turnbuckle_XposZneg;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<USphereComponent> Vol_Turnbuckle_XposZpos;
	// The object slope of side S: rope top to the floor at the skirt (follows interior + outer).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_Slope_Zpos;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_Slope_Xneg;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_Slope_Zneg;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_Slope_Xpos;
	/** The floor region. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_Floor;
	/** The aisle. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Volumes") TObjectPtr<UBoxComponent> Vol_Aisle;
	TObjectPtr<UBoxComponent> VolRope[4], VolApron[4], VolSlope[4];
	TObjectPtr<USphereComponent> VolTurnbuckle[4];

	void RefreshRing();
	/** Dev switch -NMRingSize=interior,outer. */
	void ResizeForProbe(float InteriorHalf, float OuterHalf);
	/** "NMRINGVOL ..." per number: read from the volume, NM's value, the difference. */
	void LogVolumes() const;

	/** All the ring's static meshes. */
	void GetRingMeshes(TArray<UStaticMeshComponent*>& Out) const;
	/** The mat, the skirts, the floor pieces: they receive the key lights' shadows and cast none. */
	bool IsShadowReceiver(const UStaticMeshComponent* C) const;
	/** The barricade meshes follow bBarricade. */
	bool HasBarricadeNow(int32 NumRings) const { return bBarricade && (NumRings < 2 || bBarricadeWithSeveralRings); }
	void ApplyBarricade(int32 NumRings);
	void ApplyBarricadeSurface(class UPhysicalMaterial* Surface);
	void SetBarricadeHidden(bool bHide);

	void BounceMat(int32 Strength);
	void StepMat();
	/** Moves the mat and skirts; returns the offset the wrestlers in the ring ride. */
	float PresentMat(float Alpha);

	/** Debug view (-NMRingDebug, or the console's NMRingDebug 0/1). */
	void SetDebugView(bool bOn);
	void DrawDebugView() const;

	TArray<FNMFace> ExtraFloorFaces;
	TArray<FNMObjFace> ExtraObjRing, ExtraObjFloor;

	/** Distance (Chebyshev, ring-local) from the ring's centre to a world point. */
	float DistanceTo(const FVector2D& World) const;

protected:
	/** The ropes' heights above the mat. */
	float RopeHeightAboveMat[3] = { 50.f, 85.f, 120.f };
	void FitVolumes();

private:
	void ReadVolumes();
	UStaticMeshComponent* MakeMesh(const TCHAR* MeshName);
	UBoxComponent* MakeBox(const TCHAR* Name, const FColor& Colour);

	struct FCageSaved { TWeakObjectPtr<UStaticMeshComponent> C; TObjectPtr<UStaticMesh> Mesh; TArray<TObjectPtr<UMaterialInterface>> Materials; bool bHidden = false; };
	TArray<FCageSaved> CageSaved;
	bool bCageShown = false;
	FVector MatRest = FVector::ZeroVector;
	TArray<FVector> SkirtRest;
	bool bRestSaved = false;
	float MatT = 0.f, MatY = 0.f, MatV = 0.f, PrevMatY = 0.f;
	bool bDebugView = false;
};
