// Ring and sound feedback driven by the wrestlers' anim events (Docs/NM_MatBounce.md).

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Core/NMTypes.h"
#include "Wrestler/NMAnimNotifies.h"
#include "NMMatchFX.generated.h"

class ANMWrestler;
class ANMRopes;
class USceneComponent;
class USoundBase;
class UAudioComponent;
class UNMEngineConfig;
class UNMCrowd;

UCLASS()
class PRJAKI_API UNMMatchFX : public UObject
{
	GENERATED_BODY()

public:
	void Setup(UWorld* World, const TArray<ANMWrestler*>& Wrestlers, const TArray<TObjectPtr<class ANMRingActor>>& InRings, const UNMEngineConfig* InConfig);
	void Hear(ANMWrestler* W);
	void SetWrestlers(const TArray<ANMWrestler*>& InWrestlers);
	/** Once per 30 Hz game update, after the wrestlers. */
	void Step();
	void UpdatePresentation(float Alpha);

	/** Where: ground position for the distance volume (null = full volume). bNoOverlap: skipped while this sfx still plays. */
	void PlaySfx(int32 SfxId, const FVector2D* Where, bool bNoOverlap = false, const ANMWrestler* Who = nullptr);
	void SetHumanSlot(int32 Slot, bool bHuman);
	void StopRumbleMotors();
	UNMCrowd* GetCrowd() const;
	class UNMCommentary* GetCommentary() const { return Commentary; }
	void OnMatchEvent(const struct FNMMatchEvent& Event);
	void SetCommentaryPaused(bool bPaused);
	void StopCommentary(float Seconds);
	void StepEntranceSound();
	bool IsHumanSlot(int32 Slot) const { return Slot >= 0 && Slot < 2 && bHumanSlot[Slot]; }
	/** bRunning: the recorded run / ropes state (no rope impulse). */
	void ReplayEffect(ANMWrestler* Wrestler, int32 Code, const FVector2D& Pelvis, bool bRunning, bool bAnimSounds);
	void PlayShout(const ANMWrestler* Wrestler, int32 Voice, const FVector2D& Where);

	/** The ring's key lights light only the mat, and can only darken it. */
	void SetupShadows(UWorld* World);
	/** Props named by CameraFadePrefixes or tagged NMCameraFade dither away near the camera. */
	void SetupCameraFade(UWorld* World);
	/** Static mesh name prefixes that dither away near the camera by default. */
	UPROPERTY(EditAnywhere, Category = "NM") TArray<FString> CameraFadePrefixes = { TEXT("Apron"), TEXT("Stage_"), TEXT("Screen_"),
		TEXT("WarTowers_"), TEXT("LightRig_"), TEXT("Stands_"), TEXT("BackStands_"), TEXT("Corner_") };

private:
	UFUNCTION() void OnAnimEvent(ANMWrestler* Wrestler, ENMEvent Event, int32 Value);
	void HandleEffect(ANMWrestler* Wrestler, int32 Code, const FVector2D& Pelvis, bool bRunning, bool bAnimSounds);
	void StartRumble(const ANMWrestler* Wrestler, int32 Code);
	void StepRumble();
	void SetMotor(int32 Port, bool bOn);

	struct FNMRumble
	{
		int32 Count = 0;
		bool bOn = false;
		int32 OnTime = 0;
		int32 OffTime = 0;
		int32 Timer = 0;
		int32 Handle = 0;
	};
	FNMRumble Rumble[2];
	bool bHumanSlot[2] = { true, false };
	int32 HudSpirit[2] = { 0x32, 0x32 };

	UPROPERTY() TArray<TObjectPtr<class ANMRingActor>> Rings;
	UPROPERTY() TArray<TObjectPtr<ANMWrestler>> RingWrestlers;
	UPROPERTY() TObjectPtr<const UNMEngineConfig> Config;
	UPROPERTY() TObjectPtr<UNMCrowd> Crowd;
	UPROPERTY() TObjectPtr<class UNMCommentary> Commentary;
	int32 EventFrame = 0;
	void ObserveMatch();
	struct FNMObserved
	{
		bool bSeen = false, bSpecial = false, bSpecialMove = false, bHold = false, bCounter = false, bInRing = true;
		TWeakObjectPtr<ANMWrestler> Victim;
	};
	TMap<TWeakObjectPtr<ANMWrestler>, FNMObserved> Observed;
	UPROPERTY() TArray<TObjectPtr<class APointLight>> KeyLights;
	/** Off the key lights' channels, with a hidden copy casting its mat shadows. */
	void SetupTNALighting(UWorld* World, class USkeletalMeshComponent* Body);
};
