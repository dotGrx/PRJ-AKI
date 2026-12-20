// The highlight reel (Docs/PRJAKI_HighlightReel.md). The match stays frozen while it is open.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UObject/Object.h"
#include "NMHighlightReel.generated.h"

class ACameraActor;
class ANMMatchGameMode;
class ANMWrestler;
class UCanvasPanel;
class UImage;
class UNMInstantReplay;
class UTextBlock;

UCLASS()
class PRJAKI_API UNMHighlightWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;
	void Show(bool bVisible, float Progress, const FString& Status, const FString& Hints);

private:
	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TObjectPtr<UImage> BarBack;
	UPROPERTY() TObjectPtr<UImage> BarFill;
	UPROPERTY() TObjectPtr<UTextBlock> StatusText;
	UPROPERTY() TObjectPtr<UTextBlock> HintText;
};

UCLASS()
class PRJAKI_API UNMHighlightReel : public UObject
{
	GENERATED_BODY()

public:
	void Setup(ANMMatchGameMode* InGM, UNMInstantReplay* InReplay, const TArray<ANMWrestler*>& InWrestlers);
	void SetWrestlers(const TArray<ANMWrestler*>& InWrestlers) { Wrestlers.Reset(); for (ANMWrestler* W : InWrestlers) { Wrestlers.Add(W); } }
	bool CanOpen() const;
	void Open();
	void Tick(float DeltaSeconds);
	bool IsOpen() const { return bOpen; }
	bool WantsClose() const { return bCloseRequested; }
	void Close();

	/** Dev: drive the reel's pad; a negative lx releases it. */
	void SetProbe(float LX, float LY, float RX, float RY, float LT, float RT, int32 Buttons);

private:
	struct FPad
	{
		float LX = 0.f, LY = 0.f, RX = 0.f, RY = 0.f, LT = 0.f, RT = 0.f;
		int32 Held = 0, Pressed = 0;
	};
	FPad ReadPad();
	void StepPlayback(const FPad& P, float Frames);
	void StepAutoCamera(float Frames);
	void StepManualCamera(const FPad& P, float Frames);
	void EnterManual();
	void ResetManual();
	void ApplyView();
	void UpdateHud();
	FVector TargetPoint() const;
	FVector LockPoint() const;
	float CameraSpeed() const;
	void HideBodiesNearCamera();

	UPROPERTY() TObjectPtr<ANMMatchGameMode> GM;
	UPROPERTY() TObjectPtr<UNMInstantReplay> Replay;
	UPROPERTY() TArray<TObjectPtr<ANMWrestler>> Wrestlers;
	UPROPERTY() TObjectPtr<ACameraActor> Camera;
	UPROPERTY() TObjectPtr<UNMHighlightWidget> Widget;

	bool bOpen = false;
	bool bCloseRequested = false;
	bool bHudOn = true;
	int32 PrevHeld = 0;

	float Pos = 0.f;
	bool bPlaying = false;
	bool bReverse = false;
	bool bSlow = false;
	float ScrubAcc = 0.f;
	int32 ScrubTicks = 0;
	float ScrubVel = 0.f;
	bool bLastCut = true;

	bool bManual = false;
	int32 AutoMode = 0;         // 0 the opening view, 1..4 ringside presets
	int32 AutoTarget = 0;
	FVector Eye = FVector::ZeroVector;
	FVector EntryEye = FVector::ZeroVector;
	float Yaw = 0.f, Pitch = 0.f, Roll = 0.f;
	float Fov = 33.f, EntryFov = 33.f;
	float FovRate = 0.01f;
	float ManualHint = 0.f;
	float RiseVel = 0.f;
	int32 PrevTrigger = 0;

	int32 Lock = -1;
	float LockBlend = 1.f;
	FVector LockFrom = FVector::ZeroVector;
	FVector AimOffset = FVector::ZeroVector;
	float OrbitDist = 300.f;

	bool bProbe = false;
	FPad ProbePad;
	// -NMReelCmds="frame:console command;...": frames since the reel opened
	TArray<TPair<int32, FString>> ProbeCmds;
	int32 ReelFrame = 0;
	bool bLogFrames = false;
};
