// VPW2's appearance record -> the parts and textures of a body, on a VPW2 part library. Docs/VPW2_Appearance.md

#pragma once

#include "CoreMinimal.h"
#include "Wrestler/NMAkiBuilder.h"

class UNMAkiLibrary;
struct FNMAkiTables;
struct FNMAkiVpw2Tables;
struct FNMAkiVpw2GroupPass;
struct FNMAkiIdRow;

/** VPW2's descriptor as named data. */
struct PRJAKI_API FNMAkiVpw2Build
{
	static constexpr int32 NumSlots = 25;
	static constexpr int32 FirstAttachmentSlot = 22;
	static constexpr int32 PortAttachmentSlot = 25;

	FNMAkiBuild::FSlot Slots[NumSlots];
	TMap<FName, TArray<FNMAkiDecalEntry>> Groups;
	/** Name -> (image, palette). */
	TMap<FName, FIntPoint> FaceDecals;
	uint32 Flags = 0;
	int32 FacialHairY = 0;
	int32 FacepaintY = 0;
	int32 AccessoryY = 0;
	int32 Tone = 0;
	int32 HairColour = 0;
	int32 MaskColours[4] = {0, 0, 0, 0};
	TMap<FName, int32> DefaultItems;
	int32 MaskDesign = 0;
	int32 AttachItems[3] = {0, 0, 0};
	int32 AttachColours[3][2] = {{0, 0}, {0, 0}, {0, 0}};
	int32 AttachFlags = 0;

	TArray<uint8> ToDescriptor(const FNMAkiTables& T) const;
	static int32 PortSlot(int32 K) { return K >= FirstAttachmentSlot ? K - FirstAttachmentSlot + PortAttachmentSlot : K; }
};

class PRJAKI_API FNMAkiVpw2Builder
{
public:
	explicit FNMAkiVpw2Builder(const UNMAkiLibrary& InLibrary);

	/** The appearance record -> the build; false where it reaches data VPW2 doesn't have. */
	bool Build(const uint8* Record, int32 Size, bool bRing, FNMAkiVpw2Build& Out, FString* Error = nullptr) const;
	/** The build -> each slot's texture. */
	bool Compose(const FNMAkiVpw2Build& B, TArray<FNMAkiNode>& Nodes, FString* Error = nullptr) const;
	/** Paints blood (Colour below 0) or a mist's colour on the face, neck and chest. */
	void Bleed(TArray<FNMAkiNode>& Nodes, int32 Colour = -1) const;
	/** Per texel: 0 where the blood colour shows, 255 elsewhere; empty for a slot that takes no blood. */
	TArray<uint8> BloodMask(const FNMAkiNode& Node, int32 Slot) const;
	TArray<uint16> FaceStateColours() const;

private:
	struct FCtx
	{
		FString Why;
		bool bBad = false;
		void Fail(const FString& S)
		{
			if (!bBad)
			{
				Why = S;
			}
			bBad = true;
		}
	};

	const UNMAkiLibrary& Library;
	const FNMAkiTables& T;
	const FNMAkiVpw2Tables& V;
	TArray<uint16> Ramp;

	const TArray<uint8>* File(int32 Id, FCtx& C) const;
	const TArray<int32>* List(FName Name) const;
	int32 Kind(int32 Slot) const;

	void Models(FNMAkiVpw2Build& B, const FNMAkiIdRow* Ids, FName ListName) const;
	void Decals(FNMAkiVpw2Build& B, FName Group, const FNMAkiIdRow* Ids, uint8 A, uint8 Bc) const;
	bool Attachments(FNMAkiVpw2Build& B, uint8 A, uint8 Bc, int32 BodyType, int32 Set, FCtx& C) const;
	bool Mask(FNMAkiVpw2Build& B, const TArray<uint8>& Rec, int32 Class, FCtx& C) const;

	void Load(FNMAkiNode& N, int32 ImageId, int32 PaletteId, FCtx& C) const;
	void Write(FNMAkiNode& N, int32 At, const TArray<int32>& Words) const;
	void MaterialWindow(const FNMAkiNode& N, int32 Window, int32 Out[16], bool OutValid[16]) const;
	void Recolour(FNMAkiNode& N, int32 A, int32 Bc, int32 Window) const;
	bool Blit(FNMAkiNode& N, int32 ImageId, int32 PaletteId, int32 Window, int32 Count, int32 YOff, int32 RowStart, FCtx& C) const;
	bool Blend(FNMAkiNode& N, int32 ImageId, int32 PaletteId, int32 Offset, int32 Count, int32 Src, bool bOver, FCtx& C) const;
	void Mirror(FNMAkiNode& N, FCtx& C) const;
	void Paint(FNMAkiNode& N, const TArray<int64>& MaskWords, int32 Colour, FCtx& C) const;
	void RampRow(FNMAkiNode& N, int32 Colour, int32 Row, FCtx& C) const;
	int32 Entry(const FNMAkiNode& N, int32 I, FCtx& C) const;
	void Group(TArray<FNMAkiNode>& Nodes, const TArray<FNMAkiDecalEntry>& Entries, const TArray<int32>& NodeList, int32 Window, int32 RowStart, FCtx& C) const;
	void Tattoo(FNMAkiVpw2Build& D, TArray<FNMAkiNode>& Nodes, int32 TheKind, FCtx& C) const;
	void Accessories(FNMAkiVpw2Build& D, TArray<FNMAkiNode>& Nodes, FCtx& C) const;
	void Attire(FNMAkiVpw2Build& D, TArray<FNMAkiNode>& Nodes, FCtx& C) const;
	void Face(FNMAkiVpw2Build& D, TArray<FNMAkiNode>& Nodes, FCtx& C) const;
	void MaskColours(FNMAkiVpw2Build& D, TArray<FNMAkiNode>& Nodes, FCtx& C) const;
};
