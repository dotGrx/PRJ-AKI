
#pragma once

#include "CoreMinimal.h"
#include "NMAkiRevengeTables.generated.h"

/** One of a wrestler's heads; a mask is another head. */
USTRUCT(BlueprintType)
struct FNMAkiRevengeHead
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 NeckModel = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HeadModel = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 FaceModel = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 NeckPalette = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 NeckTexture = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HeadPalette = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HeadTexture = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 FacePalette = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 FaceTexture = 0;
	/** An extra face picture. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 ExtraPalette = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 ExtraTexture = 0;
	/** The skin tone, 0..2. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 SkinTone = 0;
};

/** A roster wrestler. */
USTRUCT(BlueprintType)
struct FNMAkiRevengeWrestler
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 BodyWord = 0;
	/** 0..4 (4: the managers' body). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 BodyType = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiRevengeHead> Heads;
	/** The four default costumes, 4 bytes each. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Defaults;
};

/** A costume def. */
USTRUCT(BlueprintType)
struct FNMAkiRevengeCostumeDef
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Header = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Textures;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Palettes;
};

/** A costume, per skin tone. */
USTRUCT(BlueprintType)
struct FNMAkiRevengeCostume
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiRevengeCostumeDef> Tones;
};

/** A model set: 18 model ids by body entry. */
USTRUCT(BlueprintType)
struct FNMAkiRevengeModelSet
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Models;
};

/** A body type's costume pool. */
USTRUCT(BlueprintType)
struct FNMAkiRevengeBodyType
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiRevengeCostume> Costumes;
};

/** Blood and mist masks. */
USTRUCT(BlueprintType)
struct FNMAkiRevengeBlood
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int64> FaceMask;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int64> NeckMask;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int64> ChestMask;
	/** The 64x64 chest's mask. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int64> ChestMaskSquare;
	/** Blood's colour word. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 BloodColour = 0;
	/** Face state colours: 0..6 mists, 7 blood. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> FaceStateColours;
};

/** A part built at a bigger index texture than its art. */
USTRUCT(BlueprintType)
struct FNMAkiRevengeLayoutRemap
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Model = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Slot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 W = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 H = 0;
};

/** Revenge's tables. */
USTRUCT(BlueprintType)
struct FNMAkiRevengeTables
{
	GENERATED_BODY()
	/** By body type 0..4. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiRevengeBodyType> BodyTypes;
	/** Model sets. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiRevengeModelSet> ModelSets;
	/** Joint -> body entry (-1: the head's). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> JointEntry;
	/** Joint -> skin file (0 none). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> SkinFiles;
	/** Key word masks and shifts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> KeyMasks;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> KeyShifts;
	/** The colour ramp file; colour 15 keeps the costume's own. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 RampFile = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 KeepColour = 15;
	/** Shorter palettes are never recoloured. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 RecolourMinEntries = 17;
	/** Right-side joints with mirrored art. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> MirrorJoints;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 MirrorBelow = 0;
	/** By wrestler id (group << 8 | member). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TMap<int32, FNMAkiRevengeWrestler> Wrestlers;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiRevengeBlood Blood;
	/** Body scale by height bits. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<float> HeightScales;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiRevengeLayoutRemap> LayoutRemaps;

	FIntPoint LayoutOf(int32 Model, int32 Slot) const
	{
		for (const FNMAkiRevengeLayoutRemap& L : LayoutRemaps)
		{
			if (L.Model == Model && L.Slot == Slot)
			{
				return FIntPoint(L.W, L.H);
			}
		}
		return FIntPoint(0, 0);
	}
};
