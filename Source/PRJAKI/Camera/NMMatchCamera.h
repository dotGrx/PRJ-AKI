// Match camera actor: owns the view and the blend between camera types; the rule lives in a FNMCameraType (Docs/PRJAKI_Cameras.md).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/NMTypes.h"
#include "Camera/NMCameraType.h"
#include "Arena/NMAmbientOcclusion.h"
#include "Backstage/NMAreaCamera.h"
#include "Misc/Optional.h"
#include "NMMatchCamera.generated.h"

PRJAKI_API void NMNeutralPostProcess(FPostProcessSettings& PP);

class UCameraComponent;
class ANMWrestler;
class UNMEngineConfig;

UCLASS()
class PRJAKI_API ANMMatchCamera : public AActor
{
	GENERATED_BODY()

public:
	ANMMatchCamera();

	void Setup(const UNMEngineConfig* InConfig, const TArray<ANMWrestler*>& InWrestlers, int32 InitialType = 0);
	void StepCamera(bool bCut = false);
	void UpdateCamera(float Alpha);
	/** No type turns the controls. */
	float GetViewYaw() const { return 90.f; }
	/** Pause menu's CAMERA OFF. */
	void SetWideCamera(bool bOn) { bWideCamera = bOn; }
	/** An area change eases from NM's reset; the first venue cuts. */
	void SetArea(const struct FNMAreaCamera* InArea, int32 InVenue, bool bAreaChange = false);
	void SetWrestlers(const TArray<ANMWrestler*>& InWrestlers);
	void SetRumble(bool bOn) { bRumbleCamera = bOn; }
	void SetForceWide(bool bOn) { bForceWide = bOn; }
	bool bForceWide = false;
	void SetThreeWay(bool bOn, bool bInFrameAll, bool bInCountAll) { bThreeWayCamera = bOn; bRumbleCamera = bRumbleCamera || bOn; bFrameAll = bInFrameAll; bCountAll = bInCountAll; }
	bool bThreeWayCamera = false;
	bool bFrameAll = false;
	bool bCountAll = false;
	const class ANMRingActor* GetCameraRing() const { return CamRing.Get(); }
	void SetFixedView(bool bOn, const FVector& InEye = FVector::ZeroVector, const FVector& InTarget = FVector::ZeroVector)
	{
		bFixed = bOn; FixedEye = InEye; FixedTarget = InTarget;
	}

	int32 GetCameraType() const { return ActiveType; }
	int32 GetCameraTypeCount() const { return Types.Num(); }
	FString GetCameraTypeName(int32 Index) const;
	int32 FindCameraType(const FString& IdOrIndex) const;
	/** BlendUpdates = 0 cuts. */
	void SetCameraType(int32 Index, int32 BlendUpdates = 15);
	bool GetDefJamCuts() const { return bDefJamCuts; }
	void SetDefJamCuts(bool bOn) { bDefJamCuts = bOn; }
	/** No Mercy's replays don't run while the cuts are active. */
	bool AreDefJamCutsActive() const;
	void OnCameraShakeNotify(float Damage);

	// Ambient occlusion: changes apply to this match only.
	bool IsAmbientOcclusionOn() const { return bAOOn; }
	void SetAmbientOcclusionOn(bool bOn);
	bool IsAmbientOcclusionShownAlone() const;
	void SetAmbientOcclusionShownAlone(bool bOn);
	static const TArray<float>& AmbientOcclusionBoosts();
	int32 GetAmbientOcclusionBoost() const { return AOBoost; }
	void SetAmbientOcclusionBoost(int32 Index);
	bool SetAmbientOcclusionValue(const FString& Name, const TArray<FString>& Values);
	void ResetAmbientOcclusion();
	FString DescribeAmbientOcclusion() const;

	virtual void Tick(float DeltaSeconds) override;

protected:
	UPROPERTY(VisibleAnywhere, Category = "NM") TObjectPtr<UCameraComponent> Camera;

private:
	FVector HipPosition(const ANMWrestler* W) const;
	void UpdateCameraRing();
	void ApplyVerticalFov(float Deg);
	void ApplyPose(float Alpha);
	bool BuildContext(FNMCameraContext& C) const;

	UPROPERTY() TObjectPtr<const class ANMRingActor> CamRing;
	UPROPERTY() TObjectPtr<const UNMEngineConfig> Config;
	TArray<TWeakObjectPtr<ANMWrestler>> Wrestlers;

	TArray<TSharedPtr<FNMCameraType>> Types;
	int32 ActiveType = 0;
	float AppliedVFov = -1.f;
	FNMCameraPose BlendFrom;
	int32 BlendTotal = 0;
	int32 BlendStep = 0;
	FNMCameraPose LastShown;

	void ApplyAmbientOcclusion();
	float AmbientOcclusionLookValue(FName Parameter, float Default) const;
	UPROPERTY() TObjectPtr<class UMaterialInterface> AOLook;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> AOMaterial;
	TMap<FName, float> AOChanged;
	TOptional<FLinearColor> AOColour;
	FString AOWhose;
	int32 AOBoost = 1;
	bool bAOOn = true;
	bool bAOAllowed = true;

	bool bFixed = false;
	FVector FixedEye = FVector::ZeroVector, FixedTarget = FVector::ZeroVector;
	bool bMoveCams = true;
	bool bWideCamera = false;
	FNMAreaCamera AreaCam;
	bool bAreaCam = false;
	int32 Venue = 0;
	bool bCutNext = false;
	bool bAreaChangeNext = false;
	bool bRumbleCamera = false;
	bool bDefJamCuts = false;
	bool bFramePending = false;
	float PendingAlpha = 1.f;
	// Def Jam's shake for a type without its own.
	void StepSharedShake(float DeltaSeconds);
	bool bShake = false;
	float ShakeOff = 0.f, ShakeRate = 0.f, ShakeLimit = 0.f;
	float ShakeTime = 0.f, ShakeLift = 0.f, PrevShakeLift = 0.f;
	double LogClock = 0.0;
	int32 LogFrame = 0;
};
