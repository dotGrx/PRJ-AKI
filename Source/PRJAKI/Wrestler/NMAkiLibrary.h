// An AKI game's part library. Docs/PRJAKI_ModularCharacters.md

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Wrestler/NMAkiVpw2Tables.h"
#include "Wrestler/NMAkiRevengeTables.h"
#include "Wrestler/NMAkiWm2kTables.h"
#include "Core/NMGames.h"
#include "NMAkiLibrary.generated.h"

class USkeletalMesh;
class USkeleton;
class UPhysicsAsset;
class UMaterialInterface;
class UTexture2D;

/** A list of ids, such as models, decals or node numbers. */
USTRUCT(BlueprintType)
struct FNMAkiIds
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Ids;
};

/** One appearance record field: its name, byte and packed bits; Mode limits it to masked or unmasked wrestlers. */
USTRUCT(BlueprintType)
struct FNMAkiRecordField
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Offset = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Bits = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName Mode;
};

/** A body part slot: Pass0 is set when its own texture loads in the first pass, and Kind 8 means decals are drawn into it. */
USTRUCT(BlueprintType)
struct FNMAkiSlot
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Pass0 = -1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Kind = 0;
};

/** A decal group: the node list its entries go to and its place in No Mercy's appearance record. */
USTRUCT(BlueprintType)
struct FNMAkiGroupLayout
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName Group;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName List;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Offset = 0;
};

USTRUCT(BlueprintType)
struct FNMAkiBodyBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 BodyType = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 TexSet = 0;
};

/** A body type: its 20 base part models, its body class, and its rows in the glove and boot model tables. */
USTRUCT(BlueprintType)
struct FNMAkiBodyType
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Models;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bFemale = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 GloveModelRow = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 FeetModelRow = 0;
	/** The swappable hands' model set. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HandBody = 1;
	/** The champion's belt model this build wears. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 BeltModel = 0;
};

/** A base texture set: the palette ids of the 20 base parts (each image is its palette id plus one). */
USTRUCT(BlueprintType)
struct FNMAkiTexSet
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bValid = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Palettes;
};

USTRUCT(BlueprintType)
struct FNMAkiHeadEntry
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bValid = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HeadModel = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 FaceModel = 0;
};

USTRUCT(BlueprintType)
struct FNMAkiHeadRow
{
	GENERATED_BODY()
	/** Heads by hair style (0 to 31); each body class's entries start at its HairBase. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiHeadEntry> ByHair;
};

USTRUCT(BlueprintType)
struct FNMAkiPartTexture
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Model = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Image = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Palette = 0;
};

/** A body class (0 male, 1 female): its heads by head and hair style, its fixed neck and head textures, and its rows in the headpiece table. */
USTRUCT(BlueprintType)
struct FNMAkiBodyClass
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiHeadRow> Heads;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HairBase = 0;
	/** The head and hair values the edit page offers this class. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> HeadOptions;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> HairOptions;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiPartTexture Neck;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiPartTexture Head;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> HeadpieceHeadRow;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> HeadpieceHairRow;
};

/** A row of decals, one id per node of its group's list (0 for none); Y is the vertical offset some rows use, such as masks. */
USTRUCT(BlueprintType)
struct FNMAkiDecalRow
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bValid = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Decals;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Y = 0;
};

/** A row of part models, one per node of its list (0 keeps the slot's own model). */
USTRUCT(BlueprintType)
struct FNMAkiModelRow
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bValid = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Models;
};

USTRUCT(BlueprintType)
struct FNMAkiModelClass
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiModelRow> ByBodyType;
};

/** Ring attire (trunks) or an upper body garment: its class, which picks its model row, its decals and its attachment set. */
USTRUCT(BlueprintType)
struct FNMAkiGarment
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Class = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiDecalRow Decals;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Attachment = 0;
	/** Trunks only: a female with no upper body keeps it bare. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bBareFemaleOk = false;
};

/** An entrance item such as a jacket, robe or mask; an Extra value above the rules' headpiece threshold makes it a headpiece. */
USTRUCT(BlueprintType)
struct FNMAkiItem
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 ModelGroup = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiDecalRow Decals;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Extra = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Attachment = 0;
	/** The hat field picks a headpiece. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bHeadpieceMode = false;
	/** In a ring build, attachment slot 0 is left off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bRingDropsAttachment0 = false;
	/** The hair is painted after the item. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bHairAfterItem = false;
};

USTRUCT(BlueprintType)
struct FNMAkiHair
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiDecalRow Decals;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bNoFacialHair = false;
};

USTRUCT(BlueprintType)
struct FNMAkiFace
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Palette = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 DecalY = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 MaskY = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bHasY = false;
};

USTRUCT(BlueprintType)
struct FNMAkiFaceDecal
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Image = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Y = 0;
};

/** Gloves: hand models by the body type's glove row and their decals. */
USTRUCT(BlueprintType)
struct FNMAkiGloves
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TMap<int32, FNMAkiModelRow> ModelsByRow;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiDecalRow Decals;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bFlag8 = false;
};

USTRUCT(BlueprintType)
struct FNMAkiFeet
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Group = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiDecalRow Decals;
};

USTRUCT(BlueprintType)
struct FNMAkiFeetGroup
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TMap<int32, FNMAkiModelRow> ModelsByRow;
};

/** A headpiece (hat): its models for the head slots, picked by the body class's head and hair rows, and its decals. */
USTRUCT(BlueprintType)
struct FNMAkiHeadpiece
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bValid = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Group = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TMap<int32, FNMAkiModelRow> Models;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiDecalRow Decals;
};

USTRUCT(BlueprintType)
struct FNMAkiAttachSet
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Group = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bValid = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Images;
};

/** An attachment group: its items (the top four bits pick the attachment slot) and their models for each body type. */
USTRUCT(BlueprintType)
struct FNMAkiAttachGroup
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Count = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Items;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiModelRow> ByBodyType;
};

/** The order decals are drawn in, picked by the upper body's and trunks' classes, eight steps per row. */
USTRUCT(BlueprintType)
struct FNMAkiBlit
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> UpperCol;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> TrunksCol;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Table;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiIds> Orders;
};

/** How garments are recoloured: a colour key belongs to the mask it fits in, and its shade picks the entry in the colour ramp. */
USTRUCT(BlueprintType)
struct FNMAkiColour
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 MaskA = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 MaskB = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 ShiftA = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 ShiftB = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 RampFile = 0;
};

/** Fixed rule values No Mercy's appearance builder uses. */
USTRUCT(BlueprintType)
struct FNMAkiRules
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 FemaleDefaultUpper = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 BareFemaleTrunksFrom = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 UpperRemovedByItem = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> ItemsFaceFromHead;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HatOptions = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 ItemHeadpieceFrom = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 ItemHeadpieceBase = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 FacialHairOptions = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 FaceDecalYFaces = 0;
};

/** How a decal pass finds its texture files from an entry's id. */
UENUM(BlueprintType)
enum class ENMAkiFileRule : uint8
{
	Id,
	IdPlus1,
	/** The id plus the skin tone's class. */
	ToneClass,
	/** The hair colour's palette. */
	HairPalette,
};

UENUM(BlueprintType)
enum class ENMAkiYSource : uint8
{
	None,
	/** The wrestler's mask offset, on the face slot. */
	Mask,
};

/** One texture pass: a decal group's entries drawn on its node list at a palette window. */
USTRUCT(BlueprintType)
struct FNMAkiDecalPass
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName Group;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FName List;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Window = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") ENMAkiFileRule Image = ENMAkiFileRule::IdPlus1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") ENMAkiFileRule Palette = ENMAkiFileRule::Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") ENMAkiYSource Y = ENMAkiYSource::None;
};

USTRUCT(BlueprintType)
struct FNMAkiDecalStep
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiDecalPass> Passes;
};

USTRUCT(BlueprintType)
struct FNMAkiToneClass
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Below = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Class = 0;
};

/** The fixed values of the texture step: palette windows, slots, the passes and their order. */
USTRUCT(BlueprintType)
struct FNMAkiCompose
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 DecalCount = 32;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 BlittableKind = 8;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 AttachmentWindow = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiToneClass> ToneClasses;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 FaceDecalSlot = 20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 FaceDecalWindow = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 FacialHairSlot = 20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 FacialHairWindow = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiDecalPass Tattoo;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiDecalPass Hair;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiDecalPass Item;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") FNMAkiDecalPass Headpiece;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HatSlot = 21;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HatItemEntry = 16;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HatHeadpieceEntry = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 HatWindow = 0;
	/** Decal draw steps, by the step code the draw order uses. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiDecalStep> Steps;
};

/** A part slot's texture layout; its parts' UVs are scaled to it, with a mirrored axis counted twice. */
USTRUCT(BlueprintType)
struct FNMAkiSlotLayout
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 W = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 H = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bMirrorS = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bMirrorT = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bClampS = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") bool bClampT = false;
};

/** Blood and mist: an image drawn on each slot with the face state's palette, which picks the colours while covering the same area. */
USTRUCT(BlueprintType)
struct FNMAkiBlood
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") int32 Window = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Slots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<int32> Images;
	/** One palette per slot, by face state (0..5 the mists, 6 grey, 7 blood). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AKI") TArray<FNMAkiIds> States;
};

/** Every table of the appearance system, as read from the game, with No Mercy's ids kept as indices and keys. */
USTRUCT(BlueprintType)
struct FNMAkiTables
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Record") FName Game;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Record") TArray<FNMAkiRecordField> RecordFields;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slots") TMap<FName, FNMAkiIds> Lists;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slots") TMap<int32, FNMAkiSlot> Slots;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slots") TArray<FNMAkiGroupLayout> Groups;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slots") TMap<int32, FNMAkiSlotLayout> SlotLayouts;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") TArray<FNMAkiBodyBase> BodyBases;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") TArray<FNMAkiBodyType> BodyTypes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") TArray<FNMAkiTexSet> TexSets;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") TArray<FNMAkiBodyClass> Classes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") TArray<FNMAkiGarment> Trunks;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") TArray<FNMAkiModelClass> TrunksClasses;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") TArray<FNMAkiGarment> Uppers;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") TArray<FNMAkiModelClass> UpperClasses;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") TArray<FNMAkiItem> Items;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") TMap<int32, FNMAkiModelClass> ItemGroups;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<FNMAkiHair> Hair;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<FNMAkiFace> Faces;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<FNMAkiFaceDecal> FaceDecals;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<FNMAkiDecalRow> Masks;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<int32> FacialHair;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<int32> HairPalettes;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") TArray<FNMAkiHeadpiece> Headpieces;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiGloves> Gloves;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiDecalRow> Elbows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiDecalRow> Wrists;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiDecalRow> Knees;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiFeet> Feet;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiFeetGroup> FeetGroups;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiDecalRow> Tattoos;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TArray<FNMAkiAttachSet> AttachSets;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") TMap<int32, FNMAkiAttachGroup> AttachGroups;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Texture") FNMAkiBlit Blit;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Texture") FNMAkiColour Colour;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Texture") FNMAkiCompose Compose;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules") FNMAkiRules Rules;
	/** The texture files for blood and mist. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Texture") TArray<int32> BloodFiles;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Texture") FNMAkiBlood Blood;
	/** VPW2's own appearance tables, used together with the shared lists, slots, groups and colours. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VPW2") FNMAkiVpw2Tables Vpw2;
	/** WCW/nWo Revenge's own appearance tables, used together with the shared record fields and colours. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge") FNMAkiRevengeTables Revenge;
	/** WWF WrestleMania 2000's own appearance tables, used together with the shared record fields, lists, slots, groups and colours. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000") FNMAkiWm2kTables Wm2k;

	bool IsVPW2() const { return Game == FName(TEXT("VPW2")); }
	bool IsRevenge() const { return Game == FName(TEXT("Revenge")); }
	bool IsWm2k() const { return Game == FName(TEXT("WM2000")); }
	ENMGame GameOf() const
	{
		return IsVPW2() ? ENMGame::VPW2 : IsRevenge() ? ENMGame::Revenge : IsWm2k() ? ENMGame::WM2000 : ENMGame::NoMercy;
	}
};

USTRUCT()
struct FNMAkiFile
{
	GENERATED_BODY()
	UPROPERTY() TArray<uint8> Bytes;
};

/** An AKI game's part library: tables, part meshes, files and look. */
UCLASS(BlueprintType)
class PRJAKI_API UNMAkiLibrary : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tables") FNMAkiTables Tables;
	/** Every part model on every slot it can take, by Model * 256 + Slot. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") TMap<int32, TSoftObjectPtr<USkeletalMesh>> Parts;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") TSoftObjectPtr<USkeleton> Skeleton;
	/** The physics asset an assembled body collides and ragdolls with. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") TSoftObjectPtr<UPhysicsAsset> PhysicsAsset;
	/** A body whose sockets (for the championship belt and items) every assembled body gets. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Parts") TSoftObjectPtr<USkeletalMesh> SocketTemplate;
	/** The parts' material; each section gets a dynamic instance with its composed textures. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look") TSoftObjectPtr<UMaterialInterface> Material;
	/** The garment colour ramps: 16 shades across, one colour per row. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look") TSoftObjectPtr<UTexture2D> Ramps;
	UPROPERTY() TMap<int32, FNMAkiFile> Files;

	const TArray<uint8>* File(int32 Id) const
	{
		const FNMAkiFile* F = Files.Find(Id);
		return F ? &F->Bytes : nullptr;
	}

	static int32 PartKey(int32 Model, int32 Slot) { return Model * 256 + Slot; }

	/** Fills Tables and Files from the exporter's output (PRJAKI_ONLY=akiparts). */
	UFUNCTION(BlueprintCallable, Category = "AKI") bool ImportTables(const FString& TablesJsonPath, const FString& FilesBinPath);
	/** Fills Parts from the meshes under Folder named AKI_<model hex>_s<slot>. Returns how many. */
	UFUNCTION(BlueprintCallable, Category = "AKI") int32 FillParts(const FString& Folder);
	/** Keeps a CPU copy of every part's vertices for the merge in a cooked game. Returns the parts changed. */
	UFUNCTION(BlueprintCallable, Category = "AKI") TArray<USkeletalMesh*> AllowCPUAccessOnParts();
};
