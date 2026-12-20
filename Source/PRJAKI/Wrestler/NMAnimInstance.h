// Native animation instance. The fighter logic sets the sequence and time every rendered frame; the proxy samples and crossfades on
// the anim worker thread, so paired moves stay frame-locked.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Wrestler/NMAnimNotifies.h"
#include "NMAnimInstance.generated.h"

class UAnimMontage;
class UAnimSequence;

/** The animation set every wrestler shares: one skeleton, one montage per animation. */
namespace NMMontages
{
	PRJAKI_API UAnimMontage* Load(FName Name);
	PRJAKI_API const UAnimSequence* Source(const UAnimMontage* Montage);
}

struct FNMAnimLayer
{
	TObjectPtr<UAnimMontage> Montage = nullptr;
	float Time = 0.f;
	/** > 0: a loop on its last frame, shown this far toward its frame 0. */
	float WrapAlpha = 0.f;
	/** The loop restarts anchored at the wrap: glide toward frame 0 with the pelvis kept over the last frame's. */
	bool bWrapAnchored = false;
};

struct FNMAnimSnapshot
{
	FNMAnimLayer Current;
	float BlendDuration = 0.f, BlendElapsed = 0.f;
	bool bNMCurve = false, bHeadLook = false, bHasFrom = false;
	float HeadPitch = 0.f, HeadYaw = 0.f;
	FTransform FromCorrection = FTransform::Identity;
	TArray<FTransform> FromPose, LastPose;
};

USTRUCT()
struct FNMAnimInstanceProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FNMAnimInstanceProxy() = default;
	explicit FNMAnimInstanceProxy(UAnimInstance* InInstance) : FAnimInstanceProxy(InInstance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	friend class UNMAnimInstance;
	FNMAnimLayer Current;
	float BlendAlpha = 1.f;
	TArray<FTransform> LastPose;
	TArray<FTransform> FromPose;
	bool bHasFrom = false;
	uint32 BlendSerial = 0;
	bool bHeadLook = false;
	float HeadPitch = 0.f, HeadYaw = 0.f;
	void ApplyHeadLook(FPoseContext& Output) const;
	int32 HandState = 0;
	TObjectPtr<UAnimMontage> HandPoses = nullptr;
	void ApplyHandPose(FPoseContext& Output) const;
	bool bDefJamFace = false;
	TObjectPtr<UAnimMontage> FacePoses = nullptr, LipPoses = nullptr, EyeClip = nullptr;
	TArray<FNMFaceKey> FaceKeys;
	TArray<FQuat> FaceLibrary, LipLibrary;
	uint32 LibraryBones = 0;
	int32 LoggedA = -1, LoggedB = -1;
	const UAnimMontage* LoggedMontage = nullptr;
	void ApplyDefJamFace(FPoseContext& Output);
	TObjectPtr<UAnimMontage> BrowPoses = nullptr, MouthPoses = nullptr, FaceMap = nullptr, FFNYFaceClip = nullptr;
	TArray<FNMFFNYFaceKey> BrowKeys, MouthKeys;
	TArray<FQuat> BrowLibrary, MouthLibrary, MapLibrary;
	TArray<FVector> MouthMoves;
	uint32 FFNYLibraryBones = 0;
	float LoggedJaw = -1.f, LoggedLid = -1.f;
	bool ApplyFFNYFace(FPoseContext& Output);
	/** Turns the collarbones on a No Mercy / VPW2 clip as Def Jam's clips do, keeping the arm where the clip put it. */
	static void ApplyDefJamShoulders(FPoseContext& Pose);
};

UCLASS(Transient, NotBlueprintable)
class PRJAKI_API UNMAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Show this montage from StartTime, crossfading over BlendTime seconds. The 30 Hz logic owns the time. */
	void PlayMontage(UAnimMontage* Montage, float StartTime, float BlendTime, bool bNMCurve = false);
	void SetTime(float Time, float WrapAlpha = 0.f, bool bWrapAnchored = false);
	void TickBlend(float DeltaSeconds);
	/** Carries the last shown pose into the component's new placement, so the crossfade starts where the pose was on screen. */
	void SetBlendFromCorrection(const FTransform& Correction) { FromCorrection = Correction; }
	/** No Mercy's head look: yaw / pitch in degrees relative to the body; neck and chest keep their animation. */
	void SetHeadLook(bool bOn, float PitchDeg, float YawDeg) { bHeadLook = bOn; HeadPitch = PitchDeg; HeadYaw = YawDeg; }
	/** NM's hand state on the finger bones while a No Mercy / VPW2 clip plays; a Def Jam clip keys its own fingers. */
	void SetHandState(int32 State);
	/** Def Jam Vendetta's face: the face bones follow the clip's Def Jam Face and Eyes notifies. */
	void SetDefJamFace(bool bOn);

	void SaveSnapshot(FNMAnimSnapshot& Out);
	void RestoreSnapshot(const FNMAnimSnapshot& In);

	UAnimMontage* GetCurrentMontage() const { return Current.Montage; }
	float GetCurrentTime() const { return Current.Time; }

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	friend struct FNMAnimInstanceProxy;

	FNMAnimLayer Current;
	float BlendDuration = 0.f;
	float BlendElapsed = 0.f;
	bool bNMCurve = false;
	bool bHeadLook = false;
	float HeadPitch = 0.f, HeadYaw = 0.f;
	int32 HandState = 0;
	UPROPERTY(Transient) TObjectPtr<UAnimMontage> HandPoses;
	bool bDefJamFace = false;
	UPROPERTY(Transient) TObjectPtr<UAnimMontage> FacePoses;
	UPROPERTY(Transient) TObjectPtr<UAnimMontage> LipPoses;
	UPROPERTY(Transient) TObjectPtr<UAnimMontage> EyeClip;
	TArray<FNMFaceKey> FaceKeys;
	UPROPERTY(Transient) TObjectPtr<UAnimMontage> BrowPoses;
	UPROPERTY(Transient) TObjectPtr<UAnimMontage> MouthPoses;
	UPROPERTY(Transient) TObjectPtr<UAnimMontage> FaceMap;
	UPROPERTY(Transient) TObjectPtr<UAnimMontage> FFNYFaceClip;
	TArray<FNMFFNYFaceKey> BrowKeys, MouthKeys;
	void RefreshFace();
	uint32 BlendSerial = 0;
	FTransform FromCorrection = FTransform::Identity;
};
