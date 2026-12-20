// VPW2's appearance tables: the part of an AKI library only VPW2's builder reads. Docs/VPW2_Appearance.md

#pragma once

#include "CoreMinimal.h"
#include "NMAkiVpw2Tables.generated.h"

/** A list of ids the game reaches through a pointer; bValid is false where that pointer is empty. */
USTRUCT(BlueprintType)
struct FNMAkiIdRow
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bValid = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Ids;

	int32 At(int32 I) const { return Ids.IsValidIndex(I) ? Ids[I] : 0; }
};

/** A table of several dimensions, flattened. */
USTRUCT(BlueprintType)
struct FNMAkiGrid
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Dims;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiIdRow> Cells;

	const FNMAkiIdRow* Cell(std::initializer_list<int32> At) const
	{
		if (int32(At.size()) != Dims.Num())
		{
			return nullptr;
		}
		int32 Index = 0, D = 0;
		for (const int32 I : At)
		{
			if (I < 0 || I >= Dims[D])
			{
				return nullptr;
			}
			Index = Index * Dims[D] + I;
			++D;
		}
		return Cells.IsValidIndex(Index) ? &Cells[Index] : nullptr;
	}
};

/** A body type: its 17 base models and palettes (each image is its palette plus one), its head class, and the torso models used under a wide chest garment. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2BodyType
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow Models;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow Palettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Class = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow AltTorsoModels;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HandBody = 0;
};

/** Ring attire (trunks), an upper body garment or an entrance item: its models per body type, 17 decals, attachment set, default colours and the rules VPW2 checks on it. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2Garment
{
	GENERATED_BODY()
	/** The model table's address in VPW2 (some rules test it). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FString ModelSet;
	/** Whether it has its own models, one row per body type. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bHasModels = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiIdRow> Models;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow Decals;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Attachment = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> DefaultColours;
	/** Trunks: an abdomen or chest decal (leaves one upper body and one entrance item). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bOnePiece = false;
	/** Trunks: the boots are drawn over them. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bFeetOverTrunks = false;
	/** Its models cover the arms. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bSleeves = false;
	/** Entrance items: the facepaint it puts on (0: the record's). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Facepaint = 0;
	/** Entrance items: the trunks keep their own models (else trunks 0's: a full suit). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bKeepsTrunksModels = true;
	/** Entrance items: the legs' textures are mirrored. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bMirrorsLegs = false;

	const FNMAkiIdRow* ModelsFor(int32 BodyType) const { return bHasModels && Models.IsValidIndex(BodyType) ? &Models[BodyType] : nullptr; }
};

USTRUCT(BlueprintType)
struct FNMAkiVpw2Gloves
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bHasModels = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiIdRow> Models;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow Decals;
};

/** A wristband or knee pad: its decals and default colours. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2Pad
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow Decals;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> DefaultColours;
};

/** Boots: models (the same for every body), decals and default colours. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2Feet
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow Models;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow Decals;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> DefaultColours;
};

/** A hair: its main, neck and front images. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2Hair
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow Images;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bKeepsAccessorySides = false;
};

USTRUCT(BlueprintType)
struct FNMAkiVpw2Face
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 FacialHairY = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 PaintY = 0;
};

/** A facepaint (1 to 31) or face accessory (32 to 62): its vertical offset and type flags; a negative offset picks a row of side textures instead. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2FaceDecal
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Y = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Type = 0;
};

USTRUCT(BlueprintType)
struct FNMAkiVpw2MaskDesign
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiIdRow Images;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Ripped = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> DefaultColours;
};

/** An attachment set (extra models): its item code and palette values, and for each body type three models and a flag mask. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2Extra
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bValid = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Textures;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiIdRow> Models;
};

USTRUCT(BlueprintType)
struct FNMAkiVpw2ExtraSlots
{
	GENERATED_BODY()
	/** For each attachment slot, which of the set's values is its item code and which its palette. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Item;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Palette;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> FlagMasks;
};

/** An item whose default colours the appearance record remembers: where they are kept and the flag that marks it. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2DefaultItem
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName Item;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Offset = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Flag = 0;
};

/** Entrance items 31 and 29: they replace the head and neck. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2HeadSuit
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Item = 0;
	/** The neck and head models for the head-suit class, then for the other classes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> SuitClassModels;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> OtherModels;
	/** The image and palette of the neck, then of the head. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Neck;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Head;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Flags = 0;
};

/** The rule values VPW2's build keeps in its code. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2Rules
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skin") int32 BlackSkinValue = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skin") int32 BlackPalette = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FaceImageBase = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 NeckImage = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 HeadImage = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FrontHairBase = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FacialHairBase = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FaceDecalBase = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FaceDecalPalette = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FaceAccessoryIndexFrom = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FaceDecalYFaces = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FaceDecalYIndexBelow = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FacialHairYBelow = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 HairNoSides = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FaceDecalOverHairType = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FaceDecalBeardYType = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") TArray<int32> SleeveModelIndices;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") int32 EntranceItemsFromTrunks = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") TArray<int32> EntranceItemsMirrorLegs;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") TArray<int32> MirrorNodes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<int32> EntranceItemsHeadGroup0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<int32> HairGroupsHeadGroup0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<int32> EntranceItemsNoNeckHair;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<FNMAkiVpw2HeadSuit> HeadSuits;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 HeadSuitClass = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 GlovesNoHandSwap = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 FeetSkinPalettesFrom = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<int32> FeetSkinEntries;
	/** Pairs of a trunks model and the boots entry it hides. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<int32> FeetHiddenByTrunks;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 FeetOverTrunksRow = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mask") int32 MaskPalette = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mask") int32 MaskHairPalette = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mask") int32 MaskTonePalette = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mask") TArray<int32> MaskAccessory2Flag;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mask") int32 MaskAccessory1Flag = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mask") int32 MaskColourRowsFrom = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") int32 ChestDecalEntry = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") int32 AbdomenDecalEntry = 0;
	/** The skin under a wide chest garment: image and palette for the chest, then the abdomen. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skin") TArray<int32> AltTorsoChest;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skin") TArray<int32> AltTorsoAbdomen;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skin") int32 SkinUnderOffset = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skin") int32 SkinUnderCount = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skin") int32 AltSkinOffset = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skin") int32 AltSkinCount = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 TattooCi4Offset = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 TattooCi4Count = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") TArray<FString> FullSuitModelSets;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") FString FeetOverTrunksModelSet;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") int32 TrunksModelsFrom = 0;
};

/** One blood part: its slot and the mask it uses. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2BloodPart
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Slot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName Mask;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName WideMask;
};

USTRUCT(BlueprintType)
struct FNMAkiVpw2Words
{
	GENERATED_BODY()
	/** 64 mask words (a 0 bit paints). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int64> Words;
};

/** Blood and mist: 1-bit masks painted in one colour. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2Blood
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Colour = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 OptionFlag = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiVpw2BloodPart> Parts;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TMap<FName, FNMAkiVpw2Words> Masks;
	/** The colours of the mist, by the attacker's mist colour. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> MistColours;
};

/** A decal group drawn on a node list at a palette window; Rowstart Flag is the build flag that starts it at the boots' row. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2GroupPass
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName Group;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName List;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Window = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 RowstartFlag = 0;
};

/** A face decal of the first pass: its image and palette, slot, palette window, entry count and vertical offset. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2FacePass
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName Decal;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Slot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Window = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Count = 0;
	/** Which vertical offset it takes: facial hair, facepaint, accessory, or none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName Y;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 YAdd = 0;
	/** Drawn only when the decal's type is under the front hair / over it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bUnderHair = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bOverHair = false;
};

USTRUCT(BlueprintType)
struct FNMAkiVpw2Pass1
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Slot = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bAlways = false;
};

/** The fixed values of VPW2's texture step. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2Compose
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 BlittableKind = 8;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 SkinnedKind = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 AttachmentWindow = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 DecalCount = 32;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Pass0NoToneSlot = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiVpw2Pass1> Pass1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiVpw2GroupPass Tattoo;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiVpw2GroupPass> Accessories;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName AttireList;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 AttireWindow = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 AttireEntranceEntries = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiVpw2GroupPass> Legs;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiVpw2GroupPass Entrance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiVpw2FacePass> Face;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HeadSuitFlag = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName HeadSuitGroup;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HeadSuitEntry = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> HeadSuitSlots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HeadSuitWindow = 0;
};

/** Everything VPW2's builder reads besides the shared tables. */
USTRUCT(BlueprintType)
struct FNMAkiVpw2Tables
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Record") int32 RecordSize = 0x3E;
	/** How many options each field has on the edit screen. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Record") TMap<FName, int32> Counts;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Record") TMap<FName, int32> FaceDecalFields;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Record") TArray<FNMAkiVpw2DefaultItem> DefaultItems;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") TArray<FNMAkiVpw2BodyType> BodyTypes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") TArray<FNMAkiVpw2Garment> Trunks;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") TArray<FNMAkiVpw2Garment> Uppers;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") TArray<FNMAkiVpw2Garment> EntranceItems;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiVpw2Gloves> Gloves;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiIdRow> Elbows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiVpw2Pad> Wrists;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiVpw2Pad> Knees;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiVpw2Feet> Feet;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiIdRow> Tattoos;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<int32> TattooToneRows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<int32> HairGroups;
	/** Head, neck and face models by hair group, class and head. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") FNMAkiGrid Heads;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<FNMAkiVpw2Hair> Hair;
	/** For each skin tone, the hair palette by hair colour. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<FNMAkiIdRow> HairMainPalettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<FNMAkiIdRow> HairNeckPalettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<FNMAkiIdRow> HairFrontPalettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<FNMAkiIdRow> FacialHairPalettes;
	/** The face's skin palette for each skin tone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<int32> FaceSkinPalettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<int32> HeadSkinPalettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<int32> NeckSkinPalettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<FNMAkiVpw2Face> Faces;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<int32> FacialHairY;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<FNMAkiVpw2FaceDecal> FaceDecals;
	/** Side textures for the head and the neck. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<FNMAkiIdRow> AccessorySides;
	/** Face, neck and head models for masks, by accessory, mask hair, class and mask head. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mask") FNMAkiGrid MaskModels;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mask") TArray<FNMAkiIdRow> MaskHair;
	/** Mask accessory model and image, by mask head, class and accessory. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mask") FNMAkiGrid MaskAccessories;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mask") TArray<FNMAkiVpw2MaskDesign> MaskDesigns;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiVpw2Extra> Extras;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") FNMAkiVpw2ExtraSlots ExtraSlots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<int32> AttachmentSpans;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") TArray<int32> WideChestDecals;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hands") TArray<int32> HandTexturePalettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hands") TArray<int32> HandNodes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules") FNMAkiVpw2Rules Rules;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Texture") FNMAkiVpw2Blood Blood;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Texture") FNMAkiVpw2Compose Compose;

	int32 Count(FName Field) const
	{
		const int32* N = Counts.Find(Field);
		return N ? *N : 0;
	}
};
