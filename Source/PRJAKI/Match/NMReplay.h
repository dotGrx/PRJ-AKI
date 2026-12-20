// The instant replay (Docs/NM_PostMatch.md): every update recorded in a ring buffer and played back through the presentation path
// while the wrestlers' logic is frozen.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Arena/NMProps.h"
#include "Core/NMTypes.h"
#include "Arena/NMFFNYEntity.h"
#include "NMReplay.generated.h"

class ANMWrestler;
class ANMObject;
class ANMMistFX;
class ANMPropManager;
class UNMMatchFX;
class UAnimMontage;

/** One wrestler slot of a record. */
USTRUCT()
struct FNMReplayPose
{
	GENERATED_BODY()

	UPROPERTY() bool bValid = false;
	UPROPERTY() TObjectPtr<UAnimMontage> Anim = nullptr;
	UPROPERTY() int32 Frame = 0;
	UPROPERTY() int32 BlendClass = 0;
	UPROPERTY() FVector2D Ground = FVector2D::ZeroVector;
	UPROPERTY() float Z = 0.f;
	UPROPERTY() float Facing = 0.f;
	UPROPERTY() float LookPitch = 0.f;
	UPROPERTY() float LookYaw = 0.f;
	UPROPERTY() bool bLook = false;
	UPROPERTY() bool bRunning = false;
	UPROPERTY() int32 KeyBits = 0;
	UPROPERTY() FQuat Lean = FQuat::Identity;
	UPROPERTY() bool bHidden = false;
	const class ANMRingActor* Ring = nullptr;
};

/** One object row of a record. */
USTRUCT()
struct FNMReplayObject
{
	GENERATED_BODY()

	UPROPERTY() TWeakObjectPtr<ANMObject> Object;
	UPROPERTY() int32 Holder = -1;
	UPROPERTY() FVector Pos = FVector::ZeroVector;
	UPROPERTY() FQuat Rot = FQuat::Identity;
	UPROPERTY() bool bShown = true;
	UPROPERTY() bool bOpen = false;
	UPROPERTY() int32 BrokenFor = -1;
};

/** A move FX row of a record. */
USTRUCT()
struct FNMReplayMist
{
	GENERATED_BODY()
	UPROPERTY() int32 Serial = 0;
	UPROPERTY() int32 State = 0;
	UPROPERTY() FVector Pos = FVector::ZeroVector;
};

/** One update of the ring buffer. */
USTRUCT()
struct FNMReplayRecord
{
	GENERATED_BODY()

	UPROPERTY() FNMReplayPose Pose[NM::MaxBodies];
	UPROPERTY() TArray<FNMReplayObject> Objects;
	UPROPERTY() TArray<FNMReplayMist> Mists;
	/** The venue props' bits: 0x2000 table intact, 0x1000 / 0x800 steps 1 / 2 in place. */
	UPROPERTY() int32 PropBits = 0;
	/** Bit i: table i / steps i intact. */
	UPROPERTY() int32 TableBits = 0;
	UPROPERTY() int32 StepsBits = 0;
	/** Each placed Fight for NY prop's look. */
	UPROPERTY() TArray<FNMReplayEntity> Entities;
	/** Def Jam's sprays made this update, packed who | direction << 8 | amount << 16. */
	UPROPERTY() TArray<int32> Sprays;
	/** The steel cage's near wall alpha and shake, for replays the port still plays in a cage (the highlight reel). */
	UPROPERTY() uint8 CageNearAlpha = 0;
	UPROPERTY() int8 CageShake = 0;
	UPROPERTY() bool bCage = false;
};

namespace NMReplayFlag
{
	constexpr uint32 Start = 0x1;
	constexpr uint32 Playing = 0x2;
	constexpr uint32 StopRecord = 0x4;
	constexpr uint32 FirstUpdate = 0x8;
	constexpr uint32 NewAnimAll = 0xF0;
	constexpr uint32 Armed = 0x100;
	constexpr uint32 KindTKO = 0x200, KindSub = 0x400, KindPin = 0x800, KindDQ = 0x1000, KindBlood = 0x2000;
	constexpr uint32 Eligible0 = 0x4000;
	constexpr uint32 NewRecord = 0x40000;
	constexpr uint32 Wrapped = 0x80000;
	constexpr uint32 TableShown = 0x100000;
}

UCLASS()
class PRJAKI_API UNMInstantReplay : public UObject
{
	GENERATED_BODY()

public:
	/** 5 minutes at 30 Hz: the highlight reel plays the whole buffer. */
	static constexpr int32 Size = 9000;

	void Reset(ANMWrestler* W0, ANMWrestler* W1, ANMPropManager* InProps, UNMMatchFX* InFX);
	void AddBody(ANMWrestler* W2);
	void ClearRecords();
	void ReplaceBody(int32 Slot, ANMWrestler* In);
	void Record(bool bReplayOption, bool bRunIn);
	void Arm(int32 Winner, int32 Loser, int32 Code, int32 WinnerA2, bool bLoserFirstBlood);
	void SetVPW2Windows(bool bOn) { bVPW2Windows = bOn; }
	void SetRevengeWindows(bool bOn, bool bTeams) { bRevengeWindows = bOn; bRevengeTeams = bTeams; }
	void SetWM2000Windows(bool bOn, bool bTeams) { bWM2000Windows = bOn; bWM2000Teams = bTeams; }
	int32 Play(bool bMatchOver, bool bAnimSounds);
	void Present(float Alpha, float DeltaSeconds);

	int32 ReelCount() const { return (Flags & NMReplayFlag::Wrapped) ? Size : Head; }
	void BeginReel();
	void EndReel();
	void PresentReel(float Position, float DeltaSeconds, bool bCut);

	bool IsPlaying() const { return (Flags & NMReplayFlag::Playing) != 0; }
	bool IsArmed() const { return (Flags & NMReplayFlag::Armed) != 0; }
	void RequestStart() { Flags |= NMReplayFlag::Start; }
	void StopRecording() { Flags |= NMReplayFlag::StopRecord; }
	uint32 GetFlags() const { return Flags; }
	int32 GetFocus() const { return Focus; }
	int32 GetCursor() const { return Cursor; }
	int32 GetHead() const { return Head; }
	int32 GetPassesLeft() const { return Passes; }
	int32 GetSpeed() const { return Speed; }

private:
	void CaptureObjects(FNMReplayRecord& R) const;
	void ApplyProps(const FNMReplayRecord& R, bool bMatchOver);
	void ApplyObjects(const FNMReplayRecord& R, bool bMatchOver);
	void ApplyMists(const FNMReplayRecord& R);
	void RestoreLive();
	void PresentRecord(int32 I, int32 NextI, float T, float Rate, bool bCut, float DeltaSeconds);
	int32 ReelShown = -1;
	int32 Wrap(int32 I) const { return I >= Size ? I - Size : I; }

	UPROPERTY() TObjectPtr<ANMWrestler> Wrestlers[NM::MaxBodies];
	int32 NumBodies = 2;
	UPROPERTY() TObjectPtr<ANMPropManager> Props;
	UPROPERTY() TObjectPtr<UNMMatchFX> FX;
	UPROPERTY() TArray<FNMReplayRecord> Ring;
	UPROPERTY() TMap<int32, TObjectPtr<ANMMistFX>> ReplayMists;
	uint32 Flags = 0;
	int32 TableShownBits = 0;
	TSet<TWeakObjectPtr<ANMObject>> BreakShown;
	mutable TMap<TWeakObjectPtr<ANMObject>, int32> BrokenSince;
	int32 Head = 0;
	int32 Start = 0;
	int32 End = 0;
	int32 Offset = 0;
	bool bVPW2Windows = false;
	bool bRevengeWindows = false, bRevengeTeams = false;
	bool bWM2000Windows = false, bWM2000Teams = false;
	bool bHidTouched[NM::MaxBodies] = {};
	int32 Cursor = 0;
	int32 Sub = 0;
	int32 Speed = 1;
	int32 Passes = 0;
	int32 Focus = 0;
	int32 Other = 1;
	int32 CameraWord = 0;
	bool bPassStart = false;
	int32 ShownCursor = 0;
	int32 ShownSubIndex = 0;
	bool bCutShown = false;

	double ProfLastPlay = 0.0;
	double ProfMaxGap = 0.0, ProfMaxPlay = 0.0, ProfMaxPresent = 0.0;
	int32 ProfUpdates = 0, ProfMaxGapAt = -1, ProfPass = 0;
	void LogPassTiming();
};
