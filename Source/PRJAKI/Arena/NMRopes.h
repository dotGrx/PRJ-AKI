// PRJ AKI - the ring ropes as No Mercy draws and moves them (Docs/NM_RunRopes.md)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/NMTypes.h"
#include "NMRopes.generated.h"

class UProceduralMeshComponent;
class UMaterialInterface;

UCLASS()
class PRJAKI_API ANMRopes : public AActor
{
	GENERATED_BODY()

public:
	ANMRopes();

	static FVector2D Outward(int32 Side);
	/** Axis along a side's ropes. */
	static FVector2D AlongAxis(int32 Side);
	/** Side whose outward normal is closest to a ground direction. */
	static int32 SideFacing(const FVector2D& Dir);

	virtual void Impulse(int32 Type, int32 Side, float Along, const class ANMWrestler* By = nullptr);
	/** A rope hold's window on a side. */
	virtual bool BodyPin(int32 Type, int32 Side, const class ANMWrestler* By, const class UAnimMontage* Clip);
	/** Def Jam's unit in cm (90 cm = 10.5 units): the pin's offsets are in it. */
	static constexpr float PinUnitCm = 90.f / 10.5f;
	virtual void SetShadowCaster();
	/** Anim event 0xDC..0xF3: register / release a limb on a rope. */
	void LimbEvent(class ANMWrestler* Wrestler, int32 Code);
	void ReleaseWrestler(const class ANMWrestler* Wrestler);
	/** One 30 Hz game update of every rope (after the wrestlers). */
	virtual void StepRopes();
	/** Type 11 (the replay's pass start): the three ropes of a side back to rest. */
	virtual void ResetSide(int32 Side);
	/** Every rendered frame: Alpha = progress into the next game update. */
	virtual void UpdatePresentation(float Alpha);

	virtual void OnConstruction(const FTransform& Transform) override;

	/** The material the rope ribbons instance per side (needs M_NM_Rope's parameters: the GPU rope tent). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") TObjectPtr<UMaterialInterface> RopeMaterial;
	/** The ribbons' vertex colours: top / bottom edge and the sides. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") FColor RopeColourTop = FColor(160, 32, 32);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") FColor RopeColourBottom = FColor(16, 0, 0);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") FColor RopeColourSides = FColor(48, 8, 8);

	/** The sizes this ring's volumes give (the ropes actor alone: NM's). */
	const NM::FRingDims& GetDims() const { return Dims; }
	/** This ring's world frame (cached from the actor's location + yaw). */
	const NM::FRingFrame& GetRingFrame() const { return RingFrame; }

	// The ribbons, one component per rope in the actor's local frame.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") TObjectPtr<UProceduralMeshComponent> Rope_Zpos_1;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") TObjectPtr<UProceduralMeshComponent> Rope_Zpos_2;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") TObjectPtr<UProceduralMeshComponent> Rope_Zpos_3;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") TObjectPtr<UProceduralMeshComponent> Rope_Xneg_1;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") TObjectPtr<UProceduralMeshComponent> Rope_Xneg_2;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") TObjectPtr<UProceduralMeshComponent> Rope_Xneg_3;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") TObjectPtr<UProceduralMeshComponent> Rope_Zneg_1;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") TObjectPtr<UProceduralMeshComponent> Rope_Zneg_2;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") TObjectPtr<UProceduralMeshComponent> Rope_Zneg_3;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") TObjectPtr<UProceduralMeshComponent> Rope_Xpos_1;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") TObjectPtr<UProceduralMeshComponent> Rope_Xpos_2;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring|Ropes") TObjectPtr<UProceduralMeshComponent> Rope_Xpos_3;

protected:
	NM::FRingDims Dims;
	NM::FRingFrame RingFrame;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Ring") TObjectPtr<USceneComponent> RingRoot;

	/** Builds the 12 ribbons and the shadow tubes (bCreate) or moves the tubes. */
	virtual void BuildMesh(bool bCreate, float Alpha);

	/** A limb resting on a rope (LimbEvent), until its release code or the wrestler's next anim. */
	struct FContact { TWeakObjectPtr<class ANMWrestler> Wrestler; int32 Limb = 0; int32 Side = 0; int32 Rope = 0; bool bDefJamClip = false; };
	TArray<FContact> Contacts;
	static bool LimbPoint(const class ANMWrestler* W, int32 Limb, FVector& Out);

	/** The 12 ribbons ([side * 3 + rope], the properties above). */
	TObjectPtr<UProceduralMeshComponent> RopeMeshes[12];
	bool bBuilt = false;

private:
	struct FRope
	{
		int32 Mode = 0;
		int32 Frames = 0;
		float Along = 0.f;
		float Y = 0.f, Z = 0.f;
		float TY = 0.f, TZ = 0.f;
		float VY = 0.f, VZ = 0.f;
	};

	void UpdateRopeParams(float Alpha);
	float PointAt(int32 P) const;
	float AlongScale() const;

	float LastParams[4][9] = {};
	/** Per side: the rope tent parameters live on a dynamic instance of M_NM_Rope (material uniform buffer). */
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> SideMaterials[4];
	/** Shadow-only tubes: the +-y sides' ropes on lighting channel 1, the +-x sides' on channel 2, so each rope throws one line on the mat. */
	UPROPERTY(VisibleAnywhere, Category = "NM Ring|Ropes") TObjectPtr<UProceduralMeshComponent> ShadowTubes;
	UPROPERTY(VisibleAnywhere, Category = "NM Ring|Ropes") TObjectPtr<UProceduralMeshComponent> ShadowTubesX;
	/** NM: every update a contact's rope is set to its limb's offset and stepped once (0.733 x). */
	void ApplyContacts();
	struct FBodyPin { TWeakObjectPtr<const class ANMWrestler> By; TWeakObjectPtr<const class UAnimMontage> Clip; int32 Side = 0; };
	TArray<FBodyPin> BodyPins;
	void ApplyBodyPins();

	FRope Ropes[4][3];
	FRope Prev[4][3];
};
