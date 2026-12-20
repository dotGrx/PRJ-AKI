// Def Jam: Fight for NY's scenery as placeable props (Docs/PRJAKI_FFNYScenery.md)

#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Arena/NMProps.h"
#include "Arena/NMArena.h"
#include "NMFFNYEntity.generated.h"

class UNiagaraSystem;
class USoundBase;
class UStaticMeshComponent;

/** One part of the prop put in one of its damage stages. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMFFNYPartState
{
	GENERATED_BODY()

	/** The part (the <Part> of its Mesh_<Part>__<State> components). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") FName Part;
	/** The stage to show: base, break1 .. A name the part has no model for hides it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") FName State;
};

/** A particle effect of a use, in the prop's frame. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMFFNYEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") TObjectPtr<UNiagaraSystem> System;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") FVector Location = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") FRotator Rotation = FRotator::ZeroRotator;
	/** The game's emitter in the venue's particle bank. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") FName GameName;
};

/** What one use of a wall does to the prop: the game's env attack, played on the victim's damage frame. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMFFNYStage
{
	GENERATED_BODY()

	/** The game's name for it (17A_7A: Gun Hill Garage, attack 7, first use). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") FName Attack;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") TArray<FNMFFNYPartState> Parts;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") TArray<FNMFFNYEffect> Effects;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") TObjectPtr<USoundBase> Sound;
	/** The game's sound for this use is its "break", not its "hit". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") bool bBreaks = false;
	/** What the game's attack also does that is not played here (a rig animation, a weapon let go ...). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") FString NotPlayed;
};

/** One record of a wall: its moves and its uses. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMFFNYPhase
{
	GENERATED_BODY()

	/** The wall moves a strong grapple draws from here (the attacker's wall move slots). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM", meta = (Bitmask, BitmaskEnum = "/Script/PRJAKI.ENMFFNYWallMove")) int32 WallMoves = 0;
	/** The hotspot attacks a throw from a front hold draws from here (the attacker's hotspot slots). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM", meta = (Bitmask, BitmaskEnum = "/Script/PRJAKI.ENMFFNYHotspotMove")) int32 HotspotMoves = 0;
	/** The game's clips for this record. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") TArray<FName> GameMoves;
	/** One per use, in order. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") TArray<FNMFFNYStage> Stages;
	/** Never spent: after the last stage every use plays it again. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") bool bUnlimited = false;
	/** The game's record number. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") int32 GameRecord = -1;
};

/** An interaction volume of a Fight for NY prop: the wall on its -X face and the room in front of it. */
UCLASS(ClassGroup = "NM", meta = (BlueprintSpawnableComponent))
class PRJAKI_API UNMFFNYHotspotComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UNMFFNYHotspotComponent();

	/** A wrestler stuck on this wall: the wall moves a strong grapple gives, phase by phase. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") TArray<FNMFFNYPhase> Sticky;
	/** The hotspot attacks against this wall, phase by phase. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") TArray<FNMFFNYPhase> Hotspot;
	/** The pair lines up on the middle of the wall, not where he met it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") bool bLineUpOnCentre = false;
	/** A hotspot attack lines up on the middle of the wall. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") bool bLineUpHotspotOnCentre = false;
	/** Where it comes from: the venue's collision material and its flags. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") FString Source;

	void GetWallWorld(FVector& A, FVector& B, FVector& N) const;
	/** The phase a use would play now; null once every phase is spent. */
	const FNMFFNYPhase* CurrentSticky() const;
	int32 StickyMask() const { const FNMFFNYPhase* P = CurrentSticky(); return P ? P->WallMoves : 0; }
	const FNMFFNYPhase* CurrentHotspot() const { return Hotspot.IsValidIndex(HotPhase) ? &Hotspot[HotPhase] : nullptr; }
	int32 HotspotMask() const { const FNMFFNYPhase* P = CurrentHotspot(); return P ? P->HotspotMoves : 0; }

	int32 StickyPhase = 0;
	int32 StickyUse = 0;
	int32 HotPhase = 0;
	int32 HotUse = 0;
};

/** A prop's look in one update of the instant replay. */
USTRUCT()
struct FNMReplayEntity
{
	GENERATED_BODY()

	UPROPERTY() TArray<uint8> States;
	UPROPERTY() int32 Serial = 0;
	UPROPERTY() int32 StageRef = -1;
	UPROPERTY() int32 Age = 0;
};

/** A Fight for NY prop. */
UCLASS(Blueprintable)
class PRJAKI_API ANMFFNYEntity : public ANMStaticProp
{
	GENERATED_BODY()

public:
	/** The match start: every part in its first stage, every wall unused. */
	void Build();
	virtual void GatherFaces(TArray<FNMFace>& Out) const override;
	/** The height range of the body walls (for thrown objects). */
	void GetHullZ(float& OutLo, float& OutHi) const;
	UNMFFNYHotspotComponent* StickyHotspotAt(const FVector2D& P, const FVector2D& FaceN, FNMFace& OutFace, float MaxOut = 0.f) const;
	UNMFFNYHotspotComponent* HotspotWallAlong(const FVector2D& P, const FVector2D& Dir, float Reach, FNMFace& OutFace, float& OutDist) const;
	/** A move's main hit on this wall. */
	void Use(UNMFFNYHotspotComponent* H, bool bHotspot, const ANMWrestler* Victim);
	void UseSticky(UNMFFNYHotspotComponent* H, const ANMWrestler* Victim) { Use(H, false, Victim); }
	/** Each update of the match. */
	void StepEntity() { ++LastUseAge; }
	int32 NumHotspots() const { return Hotspots.Num(); }
	UNMFFNYHotspotComponent* GetHotspot(int32 I) const { return Hotspots.IsValidIndex(I) ? Hotspots[I].Get() : nullptr; }

	void CaptureReplay(FNMReplayEntity& Out) const;
	void ShowReplay(const FNMReplayEntity& In, float TimeScale, bool bSound);
	void ShowReplayStates(const FNMReplayEntity& In);
	void RestoreLive();

	/** The game's object key. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") FString GameKey;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") FString Title;

private:
	struct FPart
	{
		FName Name;
		TArray<FName> States;
		TArray<TWeakObjectPtr<UStaticMeshComponent>> Meshes;
	};
	void SetPartState(const FName& Part, const FName& State);
	void ShowStates(const TArray<uint8>& States);
	void PlayStage(const FNMFFNYStage& S, float TimeScale, bool bSound, int32 AgeUpdates, const ANMWrestler* At);
	const FNMFFNYStage* StageByRef(int32 Ref) const;

	TArray<FPart> PartList;
	TArray<uint8> Live;
	UPROPERTY() TArray<TObjectPtr<UNMFFNYHotspotComponent>> Hotspots;
	int32 UseSerial = 0;
	int32 LastStageRef = -1;
	int32 LastUseAge = 100000;
	int32 ShownSerial = 0;
};
