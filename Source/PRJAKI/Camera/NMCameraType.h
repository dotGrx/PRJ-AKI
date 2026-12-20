// Camera types: the rule behind a match camera (Docs/PRJAKI_Cameras.md). A new type is one .cpp plus one line in NMCreateCameraTypes.

#pragma once

#include "CoreMinimal.h"
#include "Core/NMTypes.h"

DECLARE_LOG_CATEGORY_EXTERN(LogNMCamera, Log, All);

class ANMWrestler;
class UNMEngineConfig;

/** Ring-local. */
struct FNMCameraPose
{
	FVector Eye = FVector::ZeroVector;
	FVector Target = FVector::ZeroVector;
	float Roll = 0.f;
	float VerticalFov = 33.f;
};

struct FNMCameraContext
{
	const UNMEngineConfig* Config = nullptr;
	TArray<ANMWrestler*> Wrestlers;
	TArray<FVector> Hips;
	int32 CameraWord = 0;
	bool bHudLocked = false;
	bool bReplay = false;
	bool bMoveCams = true;
	bool bCage = false;
	bool bWideCamera = false;
	bool bForceWide = false;
	bool bRumble = false;
	bool bThreeWay = false;
	bool bFrameAll = false;
	bool bCountAll = false;
	TArray<int32> Slots;
	TArray<bool> Lost;
	bool bDefJamCuts = false;
	/** 0..9 a ring, 10..24 a backstage area. */
	int32 Venue = 0;
	const struct FNMAreaCamera* AreaCam = nullptr;
};

class FNMCameraType
{
public:
	virtual ~FNMCameraType() {}
	virtual const TCHAR* GetName() const = 0;
	virtual const TCHAR* GetId() const = 0;
	virtual void Reset() = 0;
	/** Returns true when the type eases from NM's own reset instead of cutting. */
	virtual bool ResetForAreaChange() { Reset(); return false; }
	/** bCut = no easing. */
	virtual void Step(const FNMCameraContext& C, bool bCut) = 0;
	/** Alpha = progress into the next update. */
	virtual FNMCameraPose GetPose(float Alpha) const = 0;
	virtual void ExpressInFrame(const NM::FRingFrame& From, const NM::FRingFrame& To) = 0;
	/** True: the rule runs on rendered frames (OnRenderedFrame), not in Step. */
	virtual bool RunsOnRenderedFrames() const { return false; }
	/** C.Hips is what this frame shows. */
	virtual void OnRenderedFrame(const FNMCameraContext& C, float DeltaSeconds) {}
	/** True if the type shakes itself; false lets the match camera run Def Jam's shake. */
	virtual bool OnCameraShakeNotify(float Damage) { return false; }
};

TArray<TSharedPtr<FNMCameraType>> NMCreateCameraTypes();

TSharedPtr<FNMCameraType> NMMakeCameraNoMercy();
TSharedPtr<FNMCameraType> NMMakeCameraDefJam();
TSharedPtr<FNMCameraType> NMMakeCameraWrestleKingdom();
