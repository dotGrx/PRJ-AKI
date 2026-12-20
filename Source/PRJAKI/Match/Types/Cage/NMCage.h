// The steel cage (Docs/PRJAKI_CageMatch.md).

#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Arena/NMProps.h"
#include "NMCage.generated.h"

class ANMRingActor;
class ANMWrestler;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

/** What a cage volume is for. */
UENUM(BlueprintType)
enum class ENMCageVolumeRole : uint8
{
	Climb,
	ClimbOn,
	Shake,
	ClimbDown,
	EscapeOutside,
};

/** An interaction area of the cage: a box at its world transform. */
UCLASS(ClassGroup = NM, meta = (BlueprintSpawnableComponent), HideCategories = (Physics, Collision, Lighting, Navigation, HLOD, Rendering))
class PRJAKI_API UNMCageVolumeComponent : public UBoxComponent
{
	GENERATED_BODY()
public:
	UNMCageVolumeComponent();
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") ENMCageVolumeRole Role = ENMCageVolumeRole::Climb;
	/** Which wall this is: 0 = +z, 1 = +x, 2 = -z (the near wall, the default camera's), 3 = -x. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage", meta = (ClampMin = "0", ClampMax = "3")) int32 Side = 0;
	/** Climb: the radius of the probe sphere round the pelvis. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") float ProbeRadius = 30.f;
	/** Climb: the top and bottom faces' flags. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") int32 TopFlags = 8;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") int32 BottomFlags = 4;
	/** ClimbOn: how far along the wall a climber may start. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") float ClampHalf = 225.f;
	/** ClimbOn / Shake: how far inside the rope face the wrestler is slid. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") float AlignInside = 60.f;
	/** ClimbOn / Shake: how far ahead of a runner the probe looks. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") float RunProbe = 50.f;
	/** EscapeOutside: the height where the climb down the outside gives way to the drop. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") float DropHeight = 218.f;
	/** EscapeOutside: the outside climb's speed down. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") float DescentSpeed = 2.61f;
	/** Where the numbers come from. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") FString Source;
};

struct FNMCageWall
{
	int32 Side = 0;
	FVector2D Out = FVector2D(0.f, 1.f);
	FVector2D Along = FVector2D(1.f, 0.f);
	float Plane = 250.f;
};

struct FNMCageClimbBox
{
	FNMCageWall Wall;
	FVector2D Centre = FVector2D::ZeroVector;
	float LatHalf = 225.f;
	float YLo = 270.f, YHi = 465.f;
	float Radius = 30.f;
	int32 TopFlags = 8, BottomFlags = 4;
};

UCLASS(Blueprintable)
class PRJAKI_API ANMCageActor : public ANMStaticProp
{
	GENERATED_BODY()
public:
	ANMCageActor();
	virtual void BeginPlay() override;
	virtual void OnConstruction(const FTransform& Transform) override;

	/** The ring it stands on (none: the nearest). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") TObjectPtr<ANMRingActor> Ring;
	/** Fit the walls to the ring's rope plane. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") bool bFitToRing = true;
	/** How far outside the ring's rope plane the walls stand. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") float WallOutsideRopes = 20.f;
	/** The half width of the cage the model and the volumes are built at. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") float ModelHalf = 250.f;
	/** Shown in the editor; a match decides for itself. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") bool bStanding = true;
	/** The near wall's look: translucent, its alpha set at run time. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") TObjectPtr<UMaterialInterface> NearWallMaterial;
	/** The near wall shows from a climber's hip this high, fully at the high value. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") float NearWallHipLow = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") float NearWallHipRange = 300.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") float NearWallRisePerUpdate = 8.f;
	/** Outside the match: the near wall hides while the eye is this close to the ring's centre. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") float NearWallEyeRadius = 600.f;
	/** The shake's height (it flips every 2 updates, for 20 updates). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") float ShakeAmplitude = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Cage") int32 ShakeUpdates = 20;

	/** Stands the cage up (the walls and the ring's cage variant). */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "NM Cage") void StandCage() { SetStanding(true); }
	UFUNCTION(BlueprintCallable, Category = "NM Cage") void SetStanding(bool bStand);
	UFUNCTION(BlueprintCallable, Category = "NM Cage") bool IsStanding() const { return bStandingNow; }

	void SetupForMatch(ANMRingActor* InRing);
	ANMRingActor* GetRing() const { return Ring; }

	static int32 SideOf(const FVector2D& P);
	FNMCageWall Wall(int32 Side) const;
	bool ClimbBox(int32 Side, FNMCageClimbBox& Out) const;
	bool RopeBand(ENMCageVolumeRole InRole, int32 Side, float& OutPlane, float& OutDepth, float& OutLatHalf, float& OutClamp, float& OutAlign, float& OutRunProbe) const;
	float ClimbDownHalf(int32 Side) const;
	bool Escape(int32 Side, float& OutDropHeight, float& OutSpeed, float& OutFloorY) const;
	const UNMCageVolumeComponent* FindVolume(ENMCageVolumeRole InRole, int32 Side) const;

	void StartShake();
	float ShakeOffset() const { return ShakeLeft > 0 ? ((ShakeLeft / 2) % 2 == 0 ? ShakeAmplitude : -ShakeAmplitude) : 0.f; }
	void StepMatch(const TArray<TObjectPtr<ANMWrestler>>& Wrestlers);
	void StepScene(const FVector& EyeWorld);
	void UpdatePresentation(float Alpha);
	void ShowReplayCageLook(float NearAlpha, float Shake);
	void ShowLiveLook();
	float GetNearAlpha() const { return NearAlpha; }
	void DrawDebug() const;
	void LogVolumes() const;

protected:
	void GatherParts();
	void ApplyLook(float NearA, float Shake);
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> WallMeshes;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> NearWallOuter;
	UPROPERTY() TArray<TObjectPtr<UNMCageVolumeComponent>> Volumes;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> NearWallMID;
	TArray<FVector> WallRest;
	bool bStandingNow = false;
	bool bPartsGathered = false;
	int32 ShakeLeft = 0;
	float NearAlpha = 0.f;
	float PrevNearAlpha = 0.f;
	bool bEscapeLatch = false;
	bool bReplayLook = false;
};

namespace NMCage
{
	PRJAKI_API ANMCageActor* Get();
	PRJAKI_API void Set(ANMCageActor* Cage);
	PRJAKI_API ANMCageActor* SetupMatch(UWorld* World, ANMRingActor* FirstRing, bool bCage);
}
