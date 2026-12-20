// A costume's appearance as an AKI game's edit page stores it; the library's RecordFields map each field to its byte in the record.

#pragma once

#include "CoreMinimal.h"
#include "NMAkiAppearance.generated.h"

class UNMAkiLibrary;

/** How a costume's body is made: the whole mesh, or assembled from an AKI part library. */
UENUM(BlueprintType)
enum class ENMBodyBuild : uint8
{
	WholeMesh,
	AkiModular,
};

USTRUCT(BlueprintType)
struct PRJAKI_API FNMAkiAppearance
{
	GENERATED_BODY()

	/** The part library these values index. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") TSoftObjectPtr<UNMAkiLibrary> Library;

	/** Body type and base texture set together. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") int32 BodyBase = 0;
	/** The base palette row (0..7). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") int32 SkinTone = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 Head = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 Face = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 Hair = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 HairColour = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FacialHair = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FaceDecal = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 Mask = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 Hat = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 HatColour = 0;
	/** Ring attire. Colour 0 is the decal's own. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") int32 Trunks = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") int32 TrunksColourA = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") int32 TrunksColourB = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") int32 Upper = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") int32 UpperColourA = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") int32 UpperColourB = 0;
	/** Worn for the entrance only: the ring build drops it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") int32 EntranceItem = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") int32 EntranceItemColourA = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attire") int32 EntranceItemColourB = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 Gloves = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 GlovesColour = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 ElbowL = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 ElbowLColour = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 ElbowR = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 ElbowRColour = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 Wrist = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 WristColour = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 KneeL = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 KneeLColour = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 KneeR = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 KneeRColour = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 Feet = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 FeetColourA = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 FeetColourB = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 Tattoo = 0;
	/** Kept with the record; not part of the body. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Other") int32 Weapon = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Other") int32 Portrait = 0;

	/** VPW2: 1 = he wears a mask. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VPW2 Mask") int32 Masked = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VPW2 Mask") int32 MaskHead = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VPW2 Mask") int32 MaskDesign = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VPW2 Mask") int32 MaskHair = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VPW2 Mask") int32 MaskAccessory1 = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VPW2 Mask") int32 MaskAccessory2 = 0;
	/** The mask's four colours. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VPW2 Mask") int32 MaskColour1 = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VPW2 Mask") int32 MaskColour2 = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VPW2 Mask") int32 MaskColour3 = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VPW2 Mask") int32 MaskColour4 = 0;
	/** VPW2: the front hair. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FrontHair = 0;
	/** VPW2: the face paint. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 Facepaint = 0;
	/** VPW2: a face accessory. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Head") int32 FaceAccessory = 0;
	/** VPW2: the gloves' second colour. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gear") int32 GlovesColourB = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", meta = (ToolTip = "Revenge: the roster group of the wrestler whose body type and heads this costume uses (0 WCW, 1 WCW 2, 2 nWo, 3 Cruisers, 4 the others, 5 the Flock, 6 / 7 the fantasy groups, 8 / 9 managers).")) int32 RevengeGroup = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", meta = (ToolTip = "Revenge: that wrestler's place in his group, from 1.")) int32 RevengeMember = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", meta = (ToolTip = "Revenge: one of the body type's costumes (from 0).")) int32 Costume = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", meta = (ToolTip = "Revenge: the costume's first colour, one of Revenge's 16 (15 keeps the costume's own).")) int32 ColourA = 15;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Revenge", meta = (ToolTip = "Revenge: the costume's second colour, one of Revenge's 16 (15 keeps the costume's own).")) int32 ColourB = 15;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000", meta = (ToolTip = "WM2000: the head shape (0..4); 5..7 make a woman's fixed body, picked by Ring Attire (0..11).")) int32 HeadShape = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000", meta = (ToolTip = "WM2000: the hair (0 none, 1..15).")) int32 Hair1 = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000", meta = (ToolTip = "WM2000: the front hair (0..50), for a hair without its own.")) int32 Hair2 = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000", meta = (ToolTip = "WM2000: the body size (0..7).")) int32 BodySize = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000", meta = (ToolTip = "WM2000: the ring attire (0..86).")) int32 RingAttire = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000") int32 RingAttireColourA = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000") int32 RingAttireColourB = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000", meta = (ToolTip = "WM2000: the upper attire (0..57), only over a ring attire that leaves the chest bare.")) int32 UpperAttire = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000") int32 UpperAttireColourA = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000") int32 UpperAttireColourB = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000", meta = (ToolTip = "WM2000: the boots (0..31).")) int32 Boots = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000") int32 BootsColourA = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000") int32 BootsColourB = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000", meta = (ToolTip = "WM2000: the entrance attire (0..20), worn for the entrance only.")) int32 EntranceAttire = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WM2000", meta = (ToolTip = "WM2000: the entrance weapon (kept with the record; not part of the body).")) int32 EntranceWeapon = 0;

	bool IsSet() const { return !Library.IsNull(); }
	TArray<uint8> ToRecord(const UNMAkiLibrary& Lib) const;
	void FromRecord(const UNMAkiLibrary& Lib, const TArray<uint8>& Record);
};
