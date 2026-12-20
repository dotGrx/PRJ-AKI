#include "Wrestler/NMAkiRevengeBuilder.h"

#include "Wrestler/NMAkiLibrary.h"

FNMAkiRevengeBuilder::FNMAkiRevengeBuilder(const UNMAkiLibrary& InLibrary)
	: Library(InLibrary), T(InLibrary.Tables), R(InLibrary.Tables.Revenge)
{
	if (const TArray<uint8>* Ramp = Library.File(R.RampFile))
	{
		RampBytes = *Ramp;
	}
}

int32 FNMAkiRevengeBuilder::Mask(int32 K) const
{
	return R.KeyMasks.IsValidIndex(K) ? R.KeyMasks[K] : 0;
}

int32 FNMAkiRevengeBuilder::Shift(int32 K) const
{
	return R.KeyShifts.IsValidIndex(K) ? R.KeyShifts[K] : 0;
}

bool FNMAkiRevengeBuilder::Build(const uint8* Record, int32 Size, FNMAkiRevengeBuild& Out, FString* Error) const
{
	Out = FNMAkiRevengeBuild();
	auto Fail = [&](const FString& Why)
	{
		if (Error)
		{
			*Error = Why;
		}
		return false;
	};
	if (!Record || Size < 6)
	{
		return Fail(TEXT("a record shorter than 6 bytes"));
	}
	const int32 Id = (Record[0] << 8) | Record[1];
	const FNMAkiRevengeWrestler* W = R.Wrestlers.Find(Id);
	if (!W)
	{
		return Fail(FString::Printf(TEXT("Revenge wrestler %d.%d (not in the library)"), Record[0], Record[1]));
	}
	if (!R.BodyTypes.IsValidIndex(W->BodyType) || W->Heads.Num() == 0)
	{
		return Fail(FString::Printf(TEXT("Revenge wrestler %d.%d's body type %d or heads"), Record[0], Record[1], W->BodyType));
	}
	const TArray<FNMAkiRevengeCostume>& Pool = R.BodyTypes[W->BodyType].Costumes;
	const int32 Costume = Record[2] < Pool.Num() ? Record[2] : 0;
	const int32 Head = Record[3] < W->Heads.Num() ? Record[3] : 0;
	if (!Pool.IsValidIndex(Costume) || Pool[Costume].Tones.Num() == 0)
	{
		return Fail(FString::Printf(TEXT("costume %d of body type %d"), Costume, W->BodyType));
	}
	const FNMAkiRevengeHead& H = W->Heads[Head];
	const TArray<FNMAkiRevengeCostumeDef>& Tones = Pool[Costume].Tones;
	const FNMAkiRevengeCostumeDef& Def = Tones.IsValidIndex(H.SkinTone) ? Tones[H.SkinTone] : Tones[0];
	const int32 Header = Tones[0].Header;
	const int32 Set = Header & 0x7F;
	if (!R.ModelSets.IsValidIndex(Set))
	{
		return Fail(FString::Printf(TEXT("model set %d"), Set));
	}
	const TArray<int32>& Models = R.ModelSets[Set].Models;
	Out.Wrestler = Id;
	Out.BodyType = W->BodyType;
	Out.Costume = Costume;
	Out.Head = Head;
	Out.Tone = H.SkinTone;
	Out.Header = Header;
	Out.ColourA = int8(Record[4]);
	Out.ColourB = int8(Record[5]);
	auto Entry = [&](int32 J) { return R.JointEntry.IsValidIndex(J) ? R.JointEntry[J] : -1; };
	for (int32 J = 1; J < 20; ++J)
	{
		FNMAkiRevengeBuild::FJoint& Jt = Out.Joints[J];
		const int32 E = Entry(J);
		if (J == 4)
		{
			Jt.Model = H.NeckModel;
			Jt.Texture = H.NeckTexture;
			Jt.Palette = H.NeckPalette;
			Jt.bRecolour = true;
		}
		else if (J == 5)
		{
			Jt.Model = H.HeadModel;
			Jt.Texture = H.HeadTexture;
			Jt.Palette = H.HeadPalette;
		}
		else if (E >= 0)
		{
			Jt.Model = Models.IsValidIndex(E) ? Models[E] : 0;
			Jt.Texture = Def.Textures.IsValidIndex(E) ? Def.Textures[E] : 0;
			Jt.Palette = Def.Palettes.IsValidIndex(E) ? Def.Palettes[E] : 0;
			Jt.bRecolour = true;
			Jt.bMirror = R.MirrorJoints.Contains(J) && int16(Jt.Texture) < R.MirrorBelow;
		}
	}
	if (H.FaceModel)
	{
		FNMAkiRevengeBuild::FJoint& Face = Out.Joints[20];
		Face.Model = H.FaceModel;
		Face.Texture = H.FaceTexture;
		Face.Palette = H.FacePalette;
	}
	return true;
}

void FNMAkiRevengeBuilder::Mirror(FNMAkiNode& N) const
{
	const bool bCI8 = N.Image[2] == 1;
	const int32 Rb = bCI8 ? N.W : N.W / 2;
	for (int32 Y = 0; Y < N.H; ++Y)
	{
		const int32 From = 8 + Y * Rb;
		const int32 To = FMath::Min(8 + (Y + 1) * Rb, N.Image.Num());
		if (From >= To)
		{
			break;
		}
		TArray<uint8> Row(N.Image.GetData() + From, To - From);
		for (int32 I = 0; I < Row.Num(); ++I)
		{
			const uint8 B = Row[Row.Num() - 1 - I];
			N.Image[From + I] = bCI8 ? B : uint8(((B << 4) & 0xF0) | (B >> 4));
		}
	}
}

bool FNMAkiRevengeBuilder::Compose(const FNMAkiRevengeBuild& B, TArray<FNMAkiNode>& Nodes, FString* Error) const
{
	Nodes.Reset();
	Nodes.SetNum(FNMAkiRevengeBuild::NumSlots);
	const int32 Keep = R.KeepColour;
	for (int32 J = 1; J < FNMAkiRevengeBuild::NumSlots; ++J)
	{
		const FNMAkiRevengeBuild::FJoint& Jt = B.Joints[J];
		if (!Jt.Model || !Jt.Texture)
		{
			continue;
		}
		FNMAkiNode& N = Nodes[J];
		const TArray<uint8>* Img = Library.File(Jt.Texture & 0xFFFF);
		const TArray<uint8>* Pal = Library.File(Jt.Palette & 0xFFFF);
		if (!Img || Img->Num() < 8 || !Pal)
		{
			if (Error)
			{
				*Error = FString::Printf(TEXT("file %04X / %04X (not in the library's files)"), Jt.Texture & 0xFFFF, Jt.Palette & 0xFFFF);
			}
			return false;
		}
		N.Image = *Img;
		N.W = 1 << (*Img)[6];
		N.H = 1 << (*Img)[7];
		N.bHasImage = true;
		N.ImageId = Jt.Texture;
		if (Jt.bMirror)
		{
			Mirror(N);
		}
		const int32 Words = FMath::Min(256, Pal->Num() / 2);
		for (int32 I = 0; I < Words; ++I)
		{
			N.Pal[I] = N.Raw[I] = Word(*Pal, I);
			N.bValid[I] = true;
		}
		N.bHasPalette = true;
		N.PaletteId = Jt.Palette;
		if (!Jt.bRecolour)
		{
			continue;
		}
		const int32 Cols[3] = { B.Tone, B.ColourA, B.ColourB };
		if (Words >= R.RecolourMinEntries)
		{
			N.Recolour.Add(0, FIntPoint(B.ColourA >= 0 && B.ColourA < Keep ? B.ColourA + 1 : 0, B.ColourB >= 0 && B.ColourB < Keep ? B.ColourB + 1 : 0));
		}
		// a short skin file reads on into the ramp, as the game's does; the material never recolours a skin entry
		const int32 SkinFile = R.SkinFiles.IsValidIndex(J) ? R.SkinFiles[J] : 0;
		if (SkinFile)
		{
			const TArray<uint8>* Skin = Library.File(SkinFile);
			if (!Skin)
			{
				if (Error)
				{
					*Error = FString::Printf(TEXT("skin file %04X (not in the library's files)"), SkinFile);
				}
				return false;
			}
			TArray<uint8> Buf = RampBytes;
			if (Buf.Num() < Skin->Num())
			{
				Buf.SetNumZeroed(Skin->Num());
			}
			FMemory::Memcpy(Buf.GetData(), Skin->GetData(), Skin->Num());
			const int32 M = Mask(0), Sh = Shift(0);
			for (int32 I = 0; I < 16 && I < Words; ++I)
			{
				const int32 V = Word(*Pal, I);
				if ((V & ~M & 0xFFFF) || V < 2)
				{
					continue;
				}
				const int32 K = Cols[0] * 16 + (((V & M) >> Sh) >> 1);
				if (2 * K + 1 < Buf.Num())
				{
					N.Raw[I] = uint16((Buf[2 * K] << 8) | Buf[2 * K + 1]);
				}
			}
		}
		FinalPalette(N, N.Pal);
	}
	return true;
}

void FNMAkiRevengeBuilder::FinalPalette(const FNMAkiNode& N, uint16 Out[256]) const
{
	uint16 P[256];
	FMemory::Memcpy(P, N.Raw, sizeof(P));
	if (const FIntPoint* C = N.Recolour.Find(0))
	{
		const int32 Rows[2] = { C->X, C->Y };
		for (int32 Ab = 0; Ab < 2; ++Ab)
		{
			const int32 M = Mask(Ab + 1), Sh = Shift(Ab + 1), Row = Rows[Ab];
			if (Row <= 0)
			{
				continue;
			}
			for (int32 I = 0; I < 16; ++I)
			{
				if (!N.bValid[16 + I])
				{
					continue;
				}
				const int32 Key = N.Raw[16 + I];
				if ((Key & ~M & 0xFFFF) || Key < 2)
				{
					continue;
				}
				const int32 K = (Row - 1) * 16 + 15 - (((Key & M) >> Sh) >> 1);
				if (2 * K + 1 < RampBytes.Num())
				{
					P[I] = uint16((RampBytes[2 * K] << 8) | RampBytes[2 * K + 1]);
				}
			}
		}
	}
	FMemory::Memcpy(Out, P, sizeof(P));
}

void FNMAkiRevengeBuilder::Paint(FNMAkiNode& N, const TArray<int64>& MaskWords, int32 Colour) const
{
	if (!N.bHasImage || N.Image.Num() < 8)
	{
		return;
	}
	TArray<uint8>& Img = N.Image;
	auto Orn = [&](int32 At, bool bHigh)
	{
		if (8 + At < Img.Num())
		{
			Img[8 + At] |= bHigh ? 0xF0 : 0x0F;
		}
	};
	auto Bit = [&](int32 Rw, int32 X) { return MaskWords.IsValidIndex(Rw) && !(uint32(MaskWords[Rw]) & (0x80000000u >> X)); };
	if (Img[2] == 1 && Img[3] == 0)
	{
		N.Raw[0xFF] = N.Pal[0xFF] = uint16(Colour);
		N.bValid[0xFF] = true;
		for (int32 Rw = 0; Rw < 64; ++Rw)
		{
			for (int32 X = 0; X < 32; ++X)
			{
				if (Bit(Rw, X) && 8 + Rw * 32 + X < Img.Num())
				{
					Img[8 + Rw * 32 + X] = 0xFF;
				}
			}
		}
		return;
	}
	N.Raw[15] = N.Pal[15] = uint16(Colour);
	N.bValid[15] = true;
	if (Img[0] * Img[1] <= 0x800)
	{
		for (int32 Rw = 0; Rw < 64; ++Rw)
		{
			for (int32 X = 0; X < 32; ++X)
			{
				if (Bit(Rw, X))
				{
					Orn(Rw * 16 + X / 2, !(X & 1));
				}
			}
		}
	}
	else if (Img[0] < 0x41)
	{
		for (int32 Rw = 0; Rw < 64; ++Rw)
		{
			const int32 A = ((Rw ^ 1) << 4) + 15, Bb = ((127 - Rw) << 4) + 15;
			for (int32 X = 0; X < 32; ++X)
			{
				if (Bit(Rw, X))
				{
					Orn(A - X / 2, !(X & 1));
					Orn(Bb - X / 2, !(X & 1));
				}
			}
		}
	}
	else
	{
		for (int32 Rw = 0; Rw < 32; ++Rw)
		{
			for (int32 Hh = 0; Hh < 2; ++Hh)
			{
				const int32 A = (Rw * 4 + Hh) << 4, Bb = ((3 + 4 * Rw - Hh) << 4) + 15;
				for (int32 X = 0; X < 32; ++X)
				{
					if (Bit(2 * Rw + Hh, X))
					{
						Orn(A + X / 2, !(X & 1));
						Orn(Bb - X / 2, (X & 1) != 0);
					}
				}
			}
		}
	}
}

static const TArray<int64>* RevengeBloodMaskOf(const FNMAkiRevengeBlood& Bl, bool bSquareChest, int32 Slot)
{
	return Slot == 5 ? &Bl.FaceMask : Slot == 4 ? &Bl.NeckMask
		: Slot == 3 ? (bSquareChest && Bl.ChestMaskSquare.Num() ? &Bl.ChestMaskSquare : &Bl.ChestMask) : nullptr;
}

void FNMAkiRevengeBuilder::Bleed(TArray<FNMAkiNode>& Nodes, int32 Colour, bool bSquareChest) const
{
	const int32 C = Colour < 0 ? R.Blood.BloodColour : Colour;
	for (const int32 Slot : { 5, 4, 3 })
	{
		if (!Nodes.IsValidIndex(Slot))
		{
			continue;
		}
		const TArray<int64>* M = RevengeBloodMaskOf(R.Blood, bSquareChest, Slot);
		if (M && M->Num() && Nodes[Slot].bHasImage && Nodes[Slot].bHasPalette)
		{
			Paint(Nodes[Slot], *M, C);
		}
	}
}

TArray<uint8> FNMAkiRevengeBuilder::BloodMask(const FNMAkiNode& Node, int32 Slot, bool bSquareChest) const
{
	TArray<uint8> Out;
	const FNMAkiRevengeBlood& Bl = R.Blood;
	const TArray<int64>* M = RevengeBloodMaskOf(Bl, bSquareChest, Slot);
	if (!M || M->Num() == 0 || !Node.bHasImage || !Node.bHasPalette || Node.Image.Num() < 8)
	{
		return Out;
	}
	FNMAkiNode P = Node;
	Paint(P, *M, Bl.BloodColour);
	const bool bCI8 = P.Image[2] == 1 && P.Image[3] == 0;
	const uint8 At = bCI8 ? 0xFF : 15;
	const TArray<uint8> Idx = P.Indices();
	Out.Init(255, Idx.Num());
	for (int32 I = 0; I < Idx.Num(); ++I)
	{
		if (Idx[I] == At)
		{
			Out[I] = 0;
		}
	}
	return Out;
}

TArray<uint16> FNMAkiRevengeBuilder::FaceStateColours() const
{
	TArray<uint16> Out;
	for (int32 S = 0; S < 8; ++S)
	{
		Out.Add(uint16(R.Blood.FaceStateColours.IsValidIndex(S) ? R.Blood.FaceStateColours[S] : R.Blood.BloodColour));
	}
	return Out;
}
