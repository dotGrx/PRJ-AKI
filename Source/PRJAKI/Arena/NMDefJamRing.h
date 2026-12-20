// PRJ AKI - a ring whose ropes move as Def Jam Vendetta's do (Docs/PRJAKI_DefJamArena.md)

#pragma once

#include "CoreMinimal.h"
#include "Arena/NMRingActor.h"
#include "NMDefJamRing.generated.h"

class UAnimMontage;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

UCLASS(Blueprintable, BlueprintType)
class PRJAKI_API ANMDefJamRing : public ANMRingActor
{
	GENERATED_BODY()

public:
	ANMDefJamRing();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Impulse(int32 Type, int32 Side, float Along, const ANMWrestler* By = nullptr) override;
	virtual bool BodyPin(int32 Type, int32 Side, const ANMWrestler* By, const UAnimMontage* Clip) override;
	virtual void StepRopes() override;
	virtual void ResetSide(int32 Side) override;
	virtual void UpdatePresentation(float Alpha) override;
	virtual void SetShadowCaster() override;

	/** Cm per Def Jam unit. 90 / 10.5 puts its mat on NM's 90. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes") float UnitCm = 90.f / 10.5f;
	/** The rope spring's damping: lower settles faster. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes", meta = (ClampMin = "0", ClampMax = "1")) float RopeSpring = 0.75f;
	/** The rope material: M_DJ_Rope's parameters (the bend on the GPU), with the rope's texture. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes") TObjectPtr<UMaterialInterface> DefJamRopeMaterial;

	// Def Jam's rope model, straight along its +X, placed once per side x rope (1 bottom .. 3 top).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes") TObjectPtr<UStaticMeshComponent> DJRope_Zpos_1;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes") TObjectPtr<UStaticMeshComponent> DJRope_Zpos_2;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes") TObjectPtr<UStaticMeshComponent> DJRope_Zpos_3;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes") TObjectPtr<UStaticMeshComponent> DJRope_Xneg_1;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes") TObjectPtr<UStaticMeshComponent> DJRope_Xneg_2;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes") TObjectPtr<UStaticMeshComponent> DJRope_Xneg_3;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes") TObjectPtr<UStaticMeshComponent> DJRope_Zneg_1;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes") TObjectPtr<UStaticMeshComponent> DJRope_Zneg_2;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes") TObjectPtr<UStaticMeshComponent> DJRope_Zneg_3;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes") TObjectPtr<UStaticMeshComponent> DJRope_Xpos_1;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes") TObjectPtr<UStaticMeshComponent> DJRope_Xpos_2;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Def Jam Ropes") TObjectPtr<UStaticMeshComponent> DJRope_Xpos_3;

protected:
	virtual void BuildMesh(bool bCreate, float Alpha) override;

private:
	/** One rope's state in cm: centre along the side, flat half width, up, out, and the speeds. */
	struct FRopeState { float C = 0.f, W = 0.f, Y = 0.f, Z = 0.f, VY = 0.f, VZ = 0.f; };
	struct FHold
	{
		int32 Kind = 0;
		TWeakObjectPtr<const UAnimMontage> Clip;
		int32 Side = 0;
		int32 Frames = 0;
		float Along = 0.f;
		float Sign = 1.f;
		bool bRope[3] = { false, false, false };
		FVector2D Offset[3];
		TWeakObjectPtr<const ANMWrestler> By;
	};

	void Pin(int32 Side, int32 Rope, float C, float W, float Y, float Z);
	/** One Def Jam frame: the holds and the limbs pin, then the spring. */
	void DefJamFrame();
	void PlaceRopes();

	FRopeState RopeState[4][3];
	/** What is drawn: per rope (C, W, Y, Z) after this update's last pins, and the update before. */
	float Shown[4][3][4] = {};
	float ShownPrev[4][3][4] = {};
	float LastParams[4][3][4] = {};
	TArray<FHold> Holds;
	TObjectPtr<UStaticMeshComponent> DJRopes[12];
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DJRopeMaterials[12];
};
