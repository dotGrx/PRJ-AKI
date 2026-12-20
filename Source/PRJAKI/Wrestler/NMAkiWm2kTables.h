// WrestleMania 2000's appearance tables, read only by its builder.

#pragma once

#include "CoreMinimal.h"
#include "Wrestler/NMAkiVpw2Tables.h"
#include "NMAkiWm2kTables.generated.h"

/** A body size (0..7). */
USTRUCT(BlueprintType)
struct FNMAkiWm2kBodySize
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Models;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> AltModels;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Palettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HeadClass = 0;
};

/** A ring, upper or entrance attire. */
USTRUCT(BlueprintType)
struct FNMAkiWm2kGarment
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bHasModels = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiIdRow> Models;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow Decals;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 ExtraWord = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Extras = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bFlag10 = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bFlag8 = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Headgear = 0;
};

/** An extras set. */
USTRUCT(BlueprintType)
struct FNMAkiWm2kExtras
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bValid = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiIdRow> Models;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Images;
};

USTRUCT(BlueprintType)
struct FNMAkiWm2kGloves
{
	GENERATED_BODY()
	/** By body size, on the Gloves list. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiIdRow> Models;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow Decals;
};

USTRUCT(BlueprintType)
struct FNMAkiWm2kBoots
{
	GENERATED_BODY()
	/** One list for every body size, on the Boots list. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow Models;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow Decals;
};

USTRUCT(BlueprintType)
struct FNMAkiWm2kTattoo
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bValid = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Decals;
	/** The 64-wide chest picture's decal. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Chest64 = 0;
};

/** A woman's fixed body. */
USTRUCT(BlueprintType)
struct FNMAkiWm2kWoman
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Models;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow Decals;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Extras = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Head;
};

/** A decal group on a node list. */
USTRUCT(BlueprintType)
struct FNMAkiWm2kPass
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName Group;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName List;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Window = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Skip = 0;
};

/** Skin painted under a chest decal. */
USTRUCT(BlueprintType)
struct FNMAkiWm2kChestSkin
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Slot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Image = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Palette = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 ImageSlot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 PaletteSlot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Base = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Test = 0;
};

/** One head decal. */
USTRUCT(BlueprintType)
struct FNMAkiWm2kHeadDecal
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName Decal;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Slot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Window = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Count = 0;
};

/** The texture step's fixed values. */
USTRUCT(BlueprintType)
struct FNMAkiWm2kCompose
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 SkinRowBytes = 0x20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Extras;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 TattooWindow = 0x60;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 TattooCi4Base = 0xB;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 TattooCi4Count = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 RingWindow = 0x40;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 EntranceFirst = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 EntranceWindow = 0xE0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiWm2kPass> Pads;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiWm2kPass Boots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiWm2kPass> Knees;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiWm2kChestSkin> ChestSkinWide;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiWm2kChestSkin> ChestSkinNarrow;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 ChestSkinWideCount = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 ChestSkinNarrowCount = 0xA;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> MirrorSlots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiWm2kHeadDecal> Head;
};

/** Blood and mist masks. */
USTRUCT(BlueprintType)
struct FNMAkiWm2kBlood
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int64> FaceMask;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int64> NeckMask;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int64> ChestMask;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int64> ChestMask64;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 BloodColour = 0;
	/** Face state colours: 0..6 mists, 7 blood. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> FaceStateColours;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> MistColours;
};

/** WM2000's tables. */
USTRUCT(BlueprintType)
struct FNMAkiWm2kTables
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiWm2kBodySize> BodySizes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiWm2kGarment> RingAttire;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiWm2kGarment> UpperAttire;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiWm2kGarment> EntranceAttire;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiWm2kExtras> Extras;
	/** Which extras words are codes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> ExtraPickCode;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> ExtraPickPalette;
	/** Picture code nibble -> joint. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> ExtraJoints;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiWm2kGloves> Gloves;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiIdRow> ElbowPads;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiIdRow> Wristbands;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiIdRow> KneePads;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiWm2kBoots> Boots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiWm2kTattoo> Tattoos;
	/** The tattoo's colour by skin tone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> TattooColour;
	/** Head models by hair row, class and shape. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiGrid Heads;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> HairHeadRow;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> ExtraModelOffsets;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> FacePalettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> HeadPalettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> NeckPalettes;
	/** Hair pictures. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> HairTextures;
	/** Hair colours per palette row. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HairColours = 7;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> HairPalettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> NeckHairPalettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> FrontHairPalettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> FacialHairPalettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> FaceFacialHairY;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> FacePaintY;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> FacialHairY;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> PaintY;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> PaintTypes;
	/** Paint type with no paint. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 PaintTypeNone = 0;
	/** Head and neck paint pictures. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> PaintHeadNeck;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> HairKeepsPaintHead;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiWm2kWoman> Women;
	/** Each field's count. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TMap<FName, int32> Limits;
	/** Values the builder keeps. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TMap<FName, int32> Rules;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TMap<int32, int32> PaintNeckImages;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TMap<FName, int32> Hood;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TMap<FName, int32> MaskedHead;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TMap<FName, int32> MaskedHood;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> ExtraModelRange;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TMap<FName, int32> WomanKnee;
	/** Head decal pair offsets. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TMap<FName, int32> HeadDecals;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiWm2kCompose Compose;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiWm2kBlood Blood;

	int32 Limit(const TCHAR* Name, int32 Default = 0) const
	{
		const int32* V = Limits.Find(FName(Name));
		return V ? *V : Default;
	}
	int32 Rule(const TCHAR* Name, int32 Default = 0) const
	{
		const int32* V = Rules.Find(FName(Name));
		return V ? *V : Default;
	}
};
