// An appearance record -> the parts and textures of a body, from an AKI part library (Docs/PRJAKI_ModularCharacters.md).

#pragma once

#include "CoreMinimal.h"

class UNMAkiLibrary;
struct FNMAkiTables;
struct FNMAkiDecalPass;

struct FNMAkiDecalEntry
{
	int32 Id = 0;
	uint8 ColourA = 0;
	uint8 ColourB = 0;
};

struct PRJAKI_API FNMAkiBuild
{
	struct FSlot
	{
		int32 Model = 0;
		int32 Image = 0;
		int32 Palette = 0;
		uint8 ColourA = 0;
		uint8 ColourB = 0;
	};
	static constexpr int32 NumSlots = 28;
	FSlot Slots[NumSlots];
	TMap<FName, TArray<FNMAkiDecalEntry>> Groups;
	int32 FacialHair[2] = {0, 0};
	int32 FaceDecal[2] = {0, 0};
	uint8 Flags = 0;
	uint8 Tone = 0;
	uint8 HairColour = 0;
	uint8 Blit = 0;
	int32 Mode3 = 0;
	int32 AttachItems[3] = {0, 0, 0};
	uint8 FaceDecalY = 0;
	uint8 MaskY = 0;

	TArray<uint8> ToDescriptor(const FNMAkiTables& T) const;
};

/** Index image (8-byte header, then one index per texel) and palettes. */
struct PRJAKI_API FNMAkiNode
{
	int32 W = 0;
	int32 H = 0;
	TArray<uint8> Image;
	uint16 Pal[256];
	uint16 Raw[256];
	bool bValid[256];
	bool bHasImage = false;
	bool bHasPalette = false;
	int32 ImageId = 0;
	int32 PaletteId = 0;
	/** Window -> colours of its last recolour. */
	TMap<int32, FIntPoint> Recolour;
	/** Palette row -> ramp row copied over it. */
	TMap<int32, int32> RampRows;

	FNMAkiNode()
	{
		FMemory::Memzero(Pal);
		FMemory::Memzero(Raw);
		FMemory::Memzero(bValid);
	}
	bool IsCI4() const { return bHasImage && Image.Num() - 8 < W * H; }
	/** CI4: nibbles, high first. */
	TArray<uint8> Indices() const;
};

class PRJAKI_API FNMAkiBuilder
{
public:
	explicit FNMAkiBuilder(const UNMAkiLibrary& InLibrary);

	bool Build(const uint8* Record, bool bRing, FNMAkiBuild& Out, FString* Error = nullptr) const;
	/** Slot 0 unused. */
	void Compose(const FNMAkiBuild& B, TArray<FNMAkiNode>& Nodes) const;
	int32 ToneClass(int32 Tone) const;
	/** Per texel the decal colour 0..15, or 255; empty when it wouldn't fit. */
	TArray<uint8> DecalMask(const FNMAkiNode& N, int32 ImageId, int32 PaletteId, int32 YOff) const;

private:
	const UNMAkiLibrary& Library;
	const FNMAkiTables& T;
	TArray<uint16> Ramp;

	void Models(FNMAkiBuild& B, const TArray<int32>& Ids, FName List) const;
	void Decals(FNMAkiBuild& B, FName Group, const TArray<int32>& Ids, uint8 A, uint8 Bc) const;
	void Attachments(FNMAkiBuild& B, uint8 A, uint8 Bc, int32 BodyType, int32 Set) const;
	bool Headpiece(FNMAkiBuild& B, const uint8* Rec, int32 Class, int32 N, FString* Error) const;

	void Load(FNMAkiNode& N, int32 ImageId, int32 PaletteId) const;
	bool BlitDecal(FNMAkiNode& N, int32 ImageId, int32 PaletteId, int32 Window, int32 YOff) const;
	void RecolourWindow(FNMAkiNode& N, uint8 A, uint8 Bc, int32 Window) const;
	void Pass(const FNMAkiBuild& B, TArray<FNMAkiNode>& Nodes, const FNMAkiDecalPass& P) const;
};
