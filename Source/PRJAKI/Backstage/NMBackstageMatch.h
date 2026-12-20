// The backstage areas in a match: loading them, and the area change. Docs/PRJAKI_Backstage.md

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Core/NMTypes.h"
#include "NMBackstageMatch.generated.h"

class ANMWrestler;
class ANMBackstageArea;
class ANMDoor;
class ANMMatchGameMode;
class ULevelStreamingDynamic;
struct FNMFace;

UCLASS()
class PRJAKI_API UNMBackstageMatch : public UObject
{
	GENERATED_BODY()

public:
	void LoadAreas(ANMMatchGameMode* InGM, int32 MatchArena);
	void Begin(int32 StartVenue, bool bInDoorsClosed);
	bool HasAreas() const { return Areas.Num() > 0; }
	ANMBackstageArea* GetActiveArea() const { return Active; }
	ANMBackstageArea* FindArea(int32 Venue) const;
	bool AreDoorsClosed() const { return bDoorsClosed; }
	NM::FRingFrame ActiveFrame() const;

	/** Mover goes through the door he touched, with Partner or alone; false where the change is refused. */
	bool RequestChange(ANMWrestler* Mover, ANMWrestler* Partner, const FNMFace& Door);
	/** Before the wrestlers: the fades and the rebuild at black. True when the area changed this update. */
	bool PreStep();
	void PostStep();
	bool IsLocked() const;
	float GetFade() const { return float(Fade) / 255.f; }

	/** For scenes: shows and frames this area and hides the others; no bodies are moved. Venue below 10: back to the arena. */
	UFUNCTION(BlueprintCallable, Category = "NM Backstage") void ShowArea(int32 Venue);
	/** The area actor a scene's sequence should frame, or null. */
	UFUNCTION(BlueprintCallable, Category = "NM Backstage") ANMBackstageArea* GetArea(int32 Venue) const { return FindArea(Venue); }

	FString Describe() const;

private:
	void SwitchTo(int32 Venue, bool bAreaChange = false);
	void Rebuild();
	void Arrive(ANMDoor* By, int32 FromVenue);

	UPROPERTY() TObjectPtr<ANMMatchGameMode> GM;
	UPROPERTY() TArray<TObjectPtr<ANMBackstageArea>> Areas;
	UPROPERTY() TArray<TObjectPtr<ULevelStreamingDynamic>> Streams;
	UPROPERTY() TObjectPtr<ANMBackstageArea> Active;
	int32 ArenaVenue = 0;
	bool bDoorsClosed = false;
	bool bRequest = false;
	int32 Requested = -1;
	int32 PrevVenue = -1;
	int32 PairCount = 18;
	int32 Fade = 0;
	bool bFadeIn = false;
	int32 PanelCount = 0;
	/** The order of the arrival: the walker, the man he took, then everybody by distance. */
	TArray<TPair<TWeakObjectPtr<ANMWrestler>, int32>> Order;
	TWeakObjectPtr<ANMWrestler> Walker;
	FVector2D WalkerGround = FVector2D::ZeroVector;
};
