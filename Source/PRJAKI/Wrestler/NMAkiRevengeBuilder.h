// WCW/nWo Revenge's appearance -> the parts and textures of a body. Skin entries and colour-keyed entries never share a palette
// entry, so Raw + the material's recolour is the game's palette.

#pragma once

#include "CoreMinimal.h"
#include "Wrestler/NMAkiBuilder.h"

class UNMAkiLibrary;
struct FNMAkiTables;
struct FNMAkiRevengeTables;

struct PRJAKI_API FNMAkiRevengeBuild
{
	static constexpr int32 NumSlots = 21;

	struct FJoint
	{
		int32 Model = 0;
		int32 Texture = 0;
		int32 Palette = 0;
		/** The palette step runs on it (the body's and neck's palettes only). */
		bool bRecolour = false;
		/** A right-side joint wearing the left's art mirrored. */
		bool bMirror = false;
	};

	FJoint Joints[NumSlots];
	int32 Wrestler = 0;
	int32 BodyType = 0;
	int32 Costume = 0;
	int32 Head = 0;
	int32 Tone = 0;
	/** bits 0..6 the model set, bit 7 a 64x64 chest */
	int32 Header = 0;
	int32 ColourA = 15;
	int32 ColourB = 15;
};

class PRJAKI_API FNMAkiRevengeBuilder
{
public:
	explicit FNMAkiRevengeBuilder(const UNMAkiLibrary& InLibrary);

	/** Record bytes 0..5: group, member, costume, head, colour A, colour B. */
	bool Build(const uint8* Record, int32 Size, FNMAkiRevengeBuild& Out, FString* Error = nullptr) const;
	bool Compose(const FNMAkiRevengeBuild& B, TArray<FNMAkiNode>& Nodes, FString* Error = nullptr) const;
	void Bleed(TArray<FNMAkiNode>& Nodes, int32 Colour = -1, bool bSquareChest = false) const;
	/** Per texel 0 where painting leaves it on the paint entry, 255 elsewhere; empty for a joint that takes no blood. */
	TArray<uint8> BloodMask(const FNMAkiNode& Node, int32 Slot, bool bSquareChest) const;
	TArray<uint16> FaceStateColours() const;
	void FinalPalette(const FNMAkiNode& N, uint16 Out[256]) const;

private:
	const UNMAkiLibrary& Library;
	const FNMAkiTables& T;
	const FNMAkiRevengeTables& R;
	TArray<uint8> RampBytes;

	static uint16 Word(const TArray<uint8>& D, int32 I) { return uint16((D[2 * I] << 8) | D[2 * I + 1]); }
	int32 Mask(int32 K) const;
	int32 Shift(int32 K) const;
	void Mirror(FNMAkiNode& N) const;
	void Paint(FNMAkiNode& N, const TArray<int64>& MaskWords, int32 Colour) const;
};
