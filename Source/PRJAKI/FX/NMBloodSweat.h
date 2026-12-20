// Def Jam: Fight for NY's blood and sweat sprays and the stains they leave (Docs/PRJAKI_DefJamBlood.md).

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Wrestler/NMAnimNotifies.h"
#include "FX/NMSplat.h"
#include "NMBloodSweat.generated.h"

class ANMWrestler;
class ANMRingActor;
class UNiagaraComponent;
class UNiagaraSystem;
class UTexture2D;

struct FNMSprayMade
{
	int32 Who = -1;
	ENMSprayDirection Direction = ENMSprayDirection::Forward;
	int32 Amount = 0;
};

UCLASS()
class PRJAKI_API UNMBloodSweat : public UObject
{
	GENERATED_BODY()

public:
	void Setup(UWorld* InWorld, const TArray<ANMWrestler*>& InWrestlers, const TArray<TObjectPtr<ANMRingActor>>& Rings);
	void SetWrestlers(const TArray<ANMWrestler*>& InWrestlers) { Wrestlers.Reset(); for (ANMWrestler* W : InWrestlers) { Wrestlers.Add(W); } }
	void OnNotify(ANMWrestler* Source, const FNMSprayNote& Note);
	/**
	 * An anim with no spray notify of its own gets its spray from the blow, made at the end of the update.
	 * bFromHit: the hit's own moment, which sprays twice.
	 */
	void OnBlow(ANMWrestler* Victim, const ANMWrestler* Attacker, float RecordDamage, bool bFromHit);
	/** From the victim's head height (cm) and travel in his own frame (X ahead, Y right, Z up). Never returns Up. */
	static ENMSprayDirection DirectionFor(float HeadHeight, const FVector& Long, const FVector& Short);
	/** Damage < 0 uses the attacker's current move. False: nothing sprayed. */
	bool Spray(ANMWrestler* Victim, const ANMWrestler* Attacker, ENMSprayDirection Direction, int32 Damage);
	/** 1..3 sweat, 4..6 blood, 7..9 both. bReplay: remaking a recorded spray, with no stain and not recorded again. */
	bool SprayAmount(ANMWrestler* Victim, ENMSprayDirection Direction, int32 Amount, float TimeScale = 1.f, bool bReplay = false);
	void TakeMade(TArray<FNMSprayMade>& Out);
	void ReplaySpray(const FNMSprayMade& Made, float TimeScale);
	void Step();
	void UpdatePresentation();
	void Reset();

	/** Health and Tank are fractions of full health. */
	static int32 AmountFor(float Health, float Tank, int32 Damage, int32 BloodType);
	static int32 TierFor(float Health, float Tank);
	static int32 AmountForTier(int32 Tier, int32 Damage, int32 BloodType);
	static int32 SweatOnly(int32 Amount);
	bool TakesPart(const ANMWrestler* W) const;

	/** 0 = his own health picks the tier; 1 fresh, 2 hurt, 3 worn. */
	void SetDebugState(int32 Slot, int32 State);
	int32 GetDebugState(int32 Slot) const { return Slot >= 0 && Slot < 2 ? DebugState[Slot] : 0; }
	void SetSweatSize(float Scale) { SweatSize = FMath::Clamp(Scale, 0.25f, 8.f); }
	float GetSweatSize() const { return SweatSize; }

	UNMSplatSystem* GetSplats() const { return Splats; }

	/** Def Jam units to cm. */
	UPROPERTY(EditAnywhere, Category = "Def Jam") float UnitCm = 8.25f;
	/** No Mercy damage to Fight for NY damage, for the amount table. */
	UPROPERTY(EditAnywhere, Category = "Def Jam") float DamageScale = 2.f;
	/** Every landed blow sprays where the anim has no spray notify of its own. */
	UPROPERTY(EditAnywhere, Category = "Def Jam") bool bSprayOnBlows = true;

private:
	struct FSlot
	{
		TWeakObjectPtr<ANMWrestler> Who;
		ENMSprayDirection Direction = ENMSprayDirection::Forward;
		int32 Sweat = 0;
		int32 Blood = 0;
		TWeakObjectPtr<UNiagaraComponent> SweatFx;
		TWeakObjectPtr<UNiagaraComponent> BloodFx;
		float StainTimer = -1.f;
		int32 Age = 0;
		int32 HeldFor = 0;
		bool bUsed = false;
	};

	struct FAnchor
	{
		FVector SweatLocal = FVector::ZeroVector;
		FVector BloodLocal = FVector::ZeroVector;
		FName HeadBone = NAME_None;
		bool bValid = false;
	};

	const FAnchor& AnchorOf(const ANMWrestler* W);
	int32 SlotOf(const ANMWrestler* W) const;
	bool HeadTransform(const ANMWrestler* W, FTransform& Out) const;
	FRotator SprayRotation(const ANMWrestler* W, ENMSprayDirection Direction) const;
	void PlaceSlot(FSlot& Slot);
	FVector CameraPosition() const;
	void DropStain(const FSlot& Slot);

	struct FBlow
	{
		TWeakObjectPtr<ANMWrestler> Victim;
		TWeakObjectPtr<const ANMWrestler> Attacker;
		int32 Damage = 0;
		int32 Wait = 0;
		int32 More = 0;
		ENMSprayDirection Direction = ENMSprayDirection::Forward;
		bool bAimed = false;
		bool bFromHit = false;
	};
	void StepBlows();

	TArray<FBlow> Blows;
	TArray<FNMSprayMade> Made;
	bool bFrameLogged[2] = { false, false };
	FSlot Slots[8];
	TMap<TWeakObjectPtr<const ANMWrestler>, FAnchor> Anchors;

	UPROPERTY() TObjectPtr<UWorld> World;
	UPROPERTY() TArray<TObjectPtr<ANMWrestler>> Wrestlers;
	UPROPERTY() TObjectPtr<UNMSplatSystem> Splats;
	UPROPERTY() TObjectPtr<UNiagaraSystem> SweatSystems[3];
	UPROPERTY() TObjectPtr<UNiagaraSystem> BloodSystems[3];
	UPROPERTY() TObjectPtr<UTexture2D> StainTextures[3];
	FNMSplatImage StainImages[3];
	bool bEveryone = false;
	bool bStainAlways = false;
	bool bWarnedNoFx = false;
	int32 DebugState[2] = { 0, 0 };
	float SweatSize = 1.f;
};
