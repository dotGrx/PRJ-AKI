// WrestleMania 2000's appearance -> the parts and textures of a body (Docs/PRJAKI_ModularCharacters.md).

#pragma once

#include "CoreMinimal.h"
#include "Wrestler/NMAkiBuilder.h"

class UNMAkiLibrary;
struct FNMAkiTables;
struct FNMAkiWm2kTables;

struct PRJAKI_API FNMAkiWm2kBuild
{
	static constexpr int32 NumSlots = 25;
	struct FSlot
	{
		int32 Model = 0;
		int32 Image = 0;
		int32 Palette = 0;
		uint8 ColourA = 0;
		uint8 ColourB = 0;
	};
	FSlot Slots[NumSlots];
	TMap<FName, TArray<FNMAkiDecalEntry>> Groups;
	TMap<FName, FIntPoint> Head;
	/** 1 masked head, 2 head built, 4 a woman, 8 boots over the legs, 0x10 pads first, 0x20 hood, 0x40 mirrored arms. */
	uint32 Flags = 0;
	uint8 ExtraColours[2] = {0, 0};
	int32 ExtraCodes[3] = {0, 0, 0};
	int32 ExtraCentre = 0;
	uint8 FacialHairY = 0;
	uint8 PaintY = 0;
	uint8 HeadgearY = 0;
	uint8 Tone = 0;
	uint8 HairColour = 0;
	bool bChest64 = false;

	TArray<uint8> ToDescriptor(const FNMAkiTables& T) const;
	/** 0: the game never loads it. */
	int32 ExtraParent(const FNMAkiWm2kTables& W, int32 K) const;
};

class PRJAKI_API FNMAkiWm2kBuilder
{
public:
	explicit FNMAkiWm2kBuilder(const UNMAkiLibrary& InLibrary);

	/** bRing clears the entrance attire, as the match loaders do. */
	TArray<uint8> BuilderRecord(const uint8* Costume, int32 Size, bool bRing) const;
	bool Build(const uint8* Costume, int32 Size, bool bRing, FNMAkiWm2kBuild& Out, FString* Error = nullptr) const;
	bool Compose(const FNMAkiWm2kBuild& B, TArray<FNMAkiNode>& Nodes, FString* Error = nullptr) const;
	/** Colour below 0: blood. */
	void Bleed(TArray<FNMAkiNode>& Nodes, int32 Colour = -1) const;
	/** 0 where painting leaves the paint entry, 255 elsewhere. */
	TArray<uint8> BloodMask(const FNMAkiNode& Node, int32 Slot) const;
	/** 0..6 the mists, 7 blood. */
	TArray<uint16> FaceStateColours() const;

private:
	const UNMAkiLibrary& Library;
	const FNMAkiTables& T;
	const FNMAkiWm2kTables& W;
	TArray<uint16> Ramp;

	struct FNodeState
	{
		int32 Cap = 0;
		int32 Len = 0;
	};
	struct FCompose;

	bool BuildMain(FNMAkiWm2kBuild& B, uint8* R, FString& Err) const;
	bool BuildWoman(FNMAkiWm2kBuild& B, uint8* R, FString& Err) const;
	bool Extras(FNMAkiWm2kBuild& B, int32 X, int32 BodyRow, FString& Err) const;
	const TArray<int32>& List(const TCHAR* Name) const;
	int32 Kind(int32 Node) const;

	bool Load(FCompose& C, int32 K, int32 ImageId, int32 PaletteId) const;
	bool Blit(FCompose& C, int32 K, int32 ImageId, int32 PaletteId, int32 Window, int32 Count, int32 YOff, int32 Skip) const;
	bool Blit4(FCompose& C, int32 K, int32 ImageId, int32 PaletteId, int32 Base, int32 Count, int32 PalFrom, int32 Mode) const;
	bool PalBytes(FCompose& C, int32 K, int32 At, const uint8* Data, int32 N) const;
	bool Recolour(FCompose& C, int32 K, uint8 A, uint8 Bc, int32 Window) const;
	void Mirror(FNMAkiNode& N) const;
	bool Group(FCompose& C, const TArray<FNMAkiDecalEntry>& Entries, const TArray<int32>& Lst, int32 Window, int32 Skip) const;
	bool Tattoo(FCompose& C, const TArray<FNMAkiDecalEntry>& Entries, const TArray<int32>& Lst, int32 Want) const;
	bool Decals(FCompose& C, const FNMAkiWm2kBuild& B) const;
	bool HeadDecals(FCompose& C, const FNMAkiWm2kBuild& B) const;
	void Paint(FNMAkiNode& N, const TArray<int64>& MaskWords, int32 Colour) const;
	const TArray<int64>* MaskOf(const FNMAkiNode& N, int32 Slot) const;
};
