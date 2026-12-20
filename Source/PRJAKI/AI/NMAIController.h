// The CPU opponent: an AIController around FNMAIBrain, outputting one FNMPadFrame per 30 Hz update, the same input a human produces.
// -NMAITrace: the NMAI log line ends with the path the trees took.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Core/NMTypes.h"
#include "AI/NMAIBrain.h"
#include "NMAIController.generated.h"

class ANMWrestler;

struct FNMAISense
{
	static FNMAIW Read(const ANMWrestler* W, const ANMWrestler* Viewer, bool bFull = true);
	static int32 ReadAll(const ANMWrestler* Self, const ANMWrestler* Opp, FNMAIW Out[NM::MaxBodies], const ANMWrestler* OutBodies[NM::MaxBodies]);
	static ANMWrestler* BodyInSlot(ANMWrestler* Self, int32 InSlot);
	static uint32 P38(const ANMWrestler* W);
	static int32 UpdateOf(const ANMWrestler* W);
	static FNMAIProfile Profile(const ANMWrestler* W);
	/** -NMNoRevengeCPU puts everyone on No Mercy's CPU. */
	static bool UsesRevengeCpu(const ANMWrestler* W);
	static int32 SlotOf(const ANMWrestler* W);
	static bool Ray(const ANMWrestler* W, const FVector2D& V, float& OutDist, int32& OutFace);
	static float CameraMoveDamage(const ANMWrestler* W);
	static bool NearObject(const ANMWrestler* W);
	static int32 CageTouch(const ANMWrestler* W);
	/** Dev start (-NMOut1=floor|apron): put a freshly spawned wrestler on the floor or the apron. */
	static void DevPlace(ANMWrestler* W, const FString& Where);
};

UCLASS()
class PRJAKI_API ANMAIController : public AAIController
{
	GENERATED_BODY()

public:
	ANMAIController();

	/** Level = NM CPU difficulty 0..4 (skill 100 / 300 / 500 / 750 / 1000 per mille, +-20). */
	void SetupCpu(ANMWrestler* InSelf, ANMWrestler* InOpp, int32 Level, uint32 Seed);
	FNMPadFrame StepCpu(float CameraYawDeg);
	/** No plan survives the time the AI was off. */
	void ResumeCpu();

	const FNMAIBrain& GetBrain() const { return Brain; }
	FString DebugLine() const;
	const TArray<FString>& GetLastPath() const { return LastPath; }
	void SetPathWanted(bool b) { bTraceWanted = b; }

private:
	bool PrepareInputs(FNMAIW All[NM::MaxBodies], int32& Me);
	static bool bTraceLogLine();
	FNMPadFrame MakePad(float CameraYawDeg);
	/** VPW2's mount has no NM AI, so this is our own play over the brain's pad. */
	void MountPad(FNMPadFrame& F, float CameraYawDeg);
	int32 MountWait = 0;
	int32 MountGuardDir = 0;

	FNMAIBrain Brain;
	UPROPERTY() TObjectPtr<ANMWrestler> SelfW;
	UPROPERTY() TObjectPtr<ANMWrestler> OppW;
	/** The partner's body flags the AI saw one update ago. */
	uint16 SelfW96 = 0, SelfF80Seen = 0;
	int32 SelfF80Update = -1;
	/** The lost man was already seen leaving the ring (NM's state 0x96): the update he is found lost he is still in state 1. */
	bool bLostWalkSeen = false;
	/** On a cage wall: the last climb-box face touched, kept until another is touched, as NM's pointer is. */
	uint8 CageFace = 0;
	TMap<TWeakObjectPtr<const ANMWrestler>, uint32> P38Cache;
	int32 PrevHeld = 0;
	bool bPrevTaunt = false;
	TArray<FString> LastPath;
	bool bTraceWanted = false;
};
