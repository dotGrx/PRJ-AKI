#include "Wrestler/NMAkiBuilder.h"

#include "Wrestler/NMAkiLibrary.h"

namespace
{
	int32 SChar(uint8 V) { return V > 127 ? int32(V) - 256 : int32(V); }
	int32 S4(int32 V)
	{
		V &= 0xF;
		return V > 7 ? V - 16 : V;
	}
	uint16 Word(const TArray<uint8>& D, int32 I) { return uint16((D[2 * I] << 8) | D[2 * I + 1]); }

	const TArray<int32>* ListOf(const FNMAkiTables& T, FName Name)
	{
		const FNMAkiIds* L = T.Lists.Find(Name);
		return L ? &L->Ids : nullptr;
	}
}

TArray<uint8> FNMAkiBuild::ToDescriptor(const FNMAkiTables& T) const
{
	TArray<uint8> D;
	D.SetNumZeroed(0x270);
	auto Put16 = [&D](int32 Off, int32 V)
	{
		D[Off] = uint8((V >> 8) & 0xFF);
		D[Off + 1] = uint8(V & 0xFF);
	};
	for (int32 K = 0; K < NumSlots; ++K)
	{
		Put16(8 * K, Slots[K].Model);
		Put16(8 * K + 2, Slots[K].Image);
		Put16(8 * K + 4, Slots[K].Palette);
		D[8 * K + 6] = Slots[K].ColourA;
		D[8 * K + 7] = Slots[K].ColourB;
	}
	for (const FNMAkiGroupLayout& G : T.Groups)
	{
		if (const TArray<FNMAkiDecalEntry>* E = Groups.Find(G.Group))
		{
			for (int32 I = 0; I < E->Num(); ++I)
			{
				Put16(G.Offset + 4 * I, (*E)[I].Id);
				D[G.Offset + 4 * I + 2] = (*E)[I].ColourA;
				D[G.Offset + 4 * I + 3] = (*E)[I].ColourB;
			}
		}
	}
	Put16(0x24C, FacialHair[0]);
	Put16(0x24E, FacialHair[1]);
	Put16(0x250, FaceDecal[0]);
	Put16(0x252, FaceDecal[1]);
	D[0x254] = Flags;
	D[0x255] = Tone;
	D[0x256] = HairColour;
	D[0x257] = Blit;
	Put16(0x258, Mode3);
	Put16(0x25A, AttachItems[0]);
	Put16(0x25C, AttachItems[1]);
	Put16(0x25E, AttachItems[2]);
	D[0x26C] = FaceDecalY;
	D[0x26D] = MaskY;
	return D;
}

TArray<uint8> FNMAkiNode::Indices() const
{
	TArray<uint8> Out;
	if (!bHasImage)
	{
		return Out;
	}
	Out.SetNumZeroed(W * H);
	if (IsCI4())
	{
		for (int32 I = 0; I < W * H / 2 && 8 + I < Image.Num(); ++I)
		{
			Out[2 * I] = Image[8 + I] >> 4;
			Out[2 * I + 1] = Image[8 + I] & 15;
		}
	}
	else
	{
		FMemory::Memcpy(Out.GetData(), Image.GetData() + 8, FMath::Min(W * H, Image.Num() - 8));
	}
	return Out;
}

FNMAkiBuilder::FNMAkiBuilder(const UNMAkiLibrary& InLibrary)
	: Library(InLibrary), T(InLibrary.Tables)
{
	if (const TArray<uint8>* R = Library.File(T.Colour.RampFile))
	{
		for (int32 I = 0; I + 1 < R->Num(); I += 2)
		{
			Ramp.Add(uint16(((*R)[I] << 8) | (*R)[I + 1]));
		}
	}
}

int32 FNMAkiBuilder::ToneClass(int32 Tone) const
{
	for (const FNMAkiToneClass& C : T.Compose.ToneClasses)
	{
		if (Tone < C.Below)
		{
			return C.Class;
		}
	}
	return 0;
}

void FNMAkiBuilder::Models(FNMAkiBuild& B, const TArray<int32>& Ids, FName List) const
{
	const TArray<int32>* Nodes = ListOf(T, List);
	if (!Nodes)
	{
		return;
	}
	for (int32 I = 0; I < FMath::Min(Ids.Num(), Nodes->Num()); ++I)
	{
		if (Ids[I] != 0)
		{
			B.Slots[(*Nodes)[I]].Model = Ids[I];
		}
	}
}

void FNMAkiBuilder::Decals(FNMAkiBuild& B, FName Group, const TArray<int32>& Ids, uint8 A, uint8 Bc) const
{
	TArray<FNMAkiDecalEntry>* E = B.Groups.Find(Group);
	if (!E)
	{
		return;
	}
	for (int32 I = 0; I < FMath::Min(Ids.Num(), E->Num()); ++I)
	{
		if (Ids[I] == 0)
		{
			(*E)[I].Id = 0;
		}
		else
		{
			(*E)[I] = {Ids[I], A, Bc};
		}
	}
}

void FNMAkiBuilder::Attachments(FNMAkiBuild& B, uint8 A, uint8 Bc, int32 BodyType, int32 Set) const
{
	if (!(Set > 0 && Set < 0x48) || !T.AttachSets.IsValidIndex(Set))
	{
		return;
	}
	const FNMAkiAttachSet& S = T.AttachSets[Set];
	const FNMAkiAttachGroup* G = T.AttachGroups.Find(S.Group);
	if (!G)
	{
		return;
	}
	const FNMAkiModelRow* Row = G->ByBodyType.IsValidIndex(BodyType) ? &G->ByBodyType[BodyType] : nullptr;
	for (int32 I = 0; I < FMath::Max(G->Count, 0) && I < G->Items.Num(); ++I)
	{
		const int32 Item = G->Items[I];
		const int32 Slot = S4(Item >> 12);
		if (Slot < 0 || Slot > 2)
		{
			continue;
		}
		B.AttachItems[Slot] = Item;
		if (!(B.Flags & 0x80) || Slot != 0)
		{
			const int32 Img = S.Images.IsValidIndex(I) ? S.Images[I] : 0;
			FNMAkiBuild::FSlot& K = B.Slots[25 + Slot];
			K.Model = (Row && Row->bValid && Row->Models.IsValidIndex(I)) ? Row->Models[I] : 0;
			K.Image = Img + 1;
			K.Palette = Img;
			K.ColourA = A;
			K.ColourB = Bc;
		}
	}
}

bool FNMAkiBuilder::Headpiece(FNMAkiBuild& B, const uint8* Rec, int32 Class, int32 N, FString* Error) const
{
	const FNMAkiHeadpiece* H = T.Headpieces.IsValidIndex(N) ? &T.Headpieces[N] : nullptr;
	if (!H || !H->bValid)
	{
		if (Error)
		{
			*Error = FString::Printf(TEXT("headpiece %d"), N);
		}
		return false;
	}
	const FNMAkiBodyClass& C = T.Classes[Class];
	const int32 HeadRow = C.HeadpieceHeadRow.IsValidIndex(Rec[0x0C]) ? C.HeadpieceHeadRow[Rec[0x0C]] : 0;
	const int32 HairRow = C.HeadpieceHairRow.IsValidIndex(Rec[0x12]) ? C.HeadpieceHairRow[Rec[0x12]] : 0;
	const FNMAkiModelRow* E = H->Models.Find(HeadRow * 256 + HairRow);
	if (!E || E->Models.Num() < 3)
	{
		if (Error)
		{
			*Error = FString::Printf(TEXT("headpiece %d head row %d hair row %d"), N, HeadRow, HairRow);
		}
		return false;
	}
	B.Slots[21].Model = E->Models[0];
	B.Slots[5].Model = E->Models[1];
	B.Slots[20].Model = E->Models[2];
	const bool bHat = (B.Flags & 0x40) != 0;
	if (H->Decals.bValid)
	{
		Decals(B, TEXT("Headpiece"), H->Decals.Decals, bHat ? Rec[0x37] : Rec[0x0A], bHat ? Rec[0x38] : Rec[0x0B]);
	}
	return true;
}

bool FNMAkiBuilder::Build(const uint8* R, bool bRing, FNMAkiBuild& B, FString* Error) const
{
	B = FNMAkiBuild();
	for (const FNMAkiGroupLayout& G : T.Groups)
	{
		const TArray<int32>* L = ListOf(T, G.List);
		B.Groups.Add(G.Group).SetNum(L ? L->Num() : 0);
	}
	if (!T.BodyBases.IsValidIndex(R[0x00]))
	{
		if (Error)
		{
			*Error = FString::Printf(TEXT("body base %d"), R[0x00]);
		}
		return false;
	}
	B.Tone = R[0x01] <= 7 ? R[0x01] : 0;
	B.HairColour = R[0x13] <= 7 ? R[0x13] : 0;
	const int32 Trunks = R[0x03] < 0x80 ? R[0x03] : 0;
	const int32 BodyType = T.BodyBases[R[0x00]].BodyType;
	const FNMAkiBodyType& BT = T.BodyTypes[BodyType];
	const int32 Class = BT.bFemale ? 1 : 0;
	const FNMAkiBodyClass& C = T.Classes[Class];
	int32 Upper = R[0x06] < 0x7D ? R[0x06] : 0;
	if (BT.bFemale && Upper == 0)
	{
		if (Trunks < T.Rules.BareFemaleTrunksFrom || !T.Trunks[Trunks].bBareFemaleOk)
		{
			Upper = T.Rules.FemaleDefaultUpper;
		}
	}
	const int32 Item = R[0x09] < 0x20 ? R[0x09] : 0;
	const FNMAkiItem& It = T.Items[Item];
	if (It.bHeadpieceMode)
	{
		B.Flags |= 0x40;
	}
	if (It.bRingDropsAttachment0 && bRing)
	{
		B.Flags |= 0x80;
	}
	const int32 Hair = R[0x12];
	if (Hair < 0x20 && T.Hair.IsValidIndex(Hair) && T.Hair[Hair].Decals.bValid)
	{
		Decals(B, TEXT("Hair"), T.Hair[Hair].Decals.Decals, R[0x13], R[0x14]);
	}

	Models(B, BT.Models, TEXT("Base"));
	const FNMAkiTexSet& TS = T.TexSets[T.BodyBases[R[0x00]].TexSet];
	if (const TArray<int32>* Base = ListOf(T, TEXT("Base")))
	{
		for (int32 I = 0; I < FMath::Min(Base->Num(), TS.Palettes.Num()); ++I)
		{
			const int32 Pal = TS.Palettes[I];
			if (Pal != 0)
			{
				FNMAkiBuild::FSlot& K = B.Slots[(*Base)[I]];
				K.Palette = Pal;
				K.Image = Pal + 1;
				K.ColourA = R[0x01];
				K.ColourB = R[0x02];
			}
		}
	}
	B.Slots[4].Model = C.Neck.Model;
	B.Slots[4].Image = C.Neck.Image;
	B.Slots[4].Palette = C.Neck.Palette;
	B.Slots[5].Image = C.Head.Image;
	B.Slots[5].Palette = C.Head.Palette;

	const int32 Hat = R[0x36];
	if (Hat >= 1 && Hat <= T.Rules.HatOptions && (B.Flags & 0x40))
	{
		if (!Headpiece(B, R, Class, Hat - 1, Error))
		{
			return false;
		}
	}
	else
	{
		const FNMAkiHeadEntry* E = (C.Heads.IsValidIndex(R[0x0C]) && C.Heads[R[0x0C]].ByHair.IsValidIndex(Hair)) ? &C.Heads[R[0x0C]].ByHair[Hair] : nullptr;
		B.Slots[5].Model = (E && E->bValid) ? E->HeadModel : 0;
		B.Slots[20].Model = (E && E->bValid) ? E->FaceModel : 0;
		B.Slots[21].Model = B.Slots[21].Image = B.Slots[21].Palette = 0;
	}
	const int32 Face = R[0x0F];
	if (Face < 0x7F && T.Faces.IsValidIndex(Face))
	{
		B.Slots[20].Image = T.Faces[Face].Palette + 1;
		B.Slots[20].Palette = T.Faces[Face].Palette;
	}

	const FNMAkiGarment& Tr = T.Trunks[Trunks];
	const int32 TClass = Tr.Class;
	if (T.TrunksClasses.IsValidIndex(TClass) && T.TrunksClasses[TClass].ByBodyType.IsValidIndex(BodyType))
	{
		const FNMAkiModelRow& M = T.TrunksClasses[TClass].ByBodyType[BodyType];
		if (M.bValid)
		{
			Models(B, M.Models, TEXT("TrunksModels"));
		}
	}
	if (Tr.Decals.bValid)
	{
		Decals(B, TEXT("Trunks"), Tr.Decals.Decals, R[0x04], R[0x05]);
	}
	Attachments(B, R[0x04], R[0x05], BodyType, Tr.Attachment);
	if (Item == T.Rules.UpperRemovedByItem)
	{
		Upper = 0;
	}
	const FNMAkiGarment& Up = T.Uppers[Upper];
	const int32 UClass = Up.Class;
	if (Upper)
	{
		if (T.UpperClasses.IsValidIndex(UClass) && T.UpperClasses[UClass].ByBodyType.IsValidIndex(BodyType))
		{
			const FNMAkiModelRow& M = T.UpperClasses[UClass].ByBodyType[BodyType];
			if (M.bValid)
			{
				Models(B, M.Models, TEXT("UpperModels"));
			}
		}
		if (Up.Decals.bValid)
		{
			Decals(B, TEXT("Upper"), Up.Decals.Decals, R[0x07], R[0x08]);
		}
		Attachments(B, R[0x07], R[0x08], BodyType, Up.Attachment);
	}
	const int32 Gl = R[0x1E];
	if (Gl >= 1 && Gl <= 7 && T.Gloves.IsValidIndex(Gl))
	{
		const FNMAkiGloves& G = T.Gloves[Gl];
		if (const FNMAkiModelRow* M = G.ModelsByRow.Find(BT.GloveModelRow))
		{
			if (M->bValid)
			{
				Models(B, M->Models, TEXT("GloveModels"));
			}
		}
		if (G.Decals.bValid)
		{
			Decals(B, TEXT("Gloves"), G.Decals.Decals, R[0x1F], R[0x20]);
		}
		if (G.bFlag8)
		{
			B.Flags |= 0x08;
		}
	}
	if (Item)
	{
		if (const FNMAkiModelClass* G = T.ItemGroups.Find(It.ModelGroup))
		{
			if (G->ByBodyType.IsValidIndex(BodyType) && G->ByBodyType[BodyType].bValid)
			{
				Models(B, G->ByBodyType[BodyType].Models, TEXT("Item"));
			}
		}
		if (It.Decals.bValid)
		{
			Decals(B, TEXT("Item"), It.Decals.Decals, R[0x0A], R[0x0B]);
		}
		Attachments(B, R[0x0A], R[0x0B], BodyType, It.Attachment);
		if (It.Extra >= T.Rules.ItemHeadpieceFrom)
		{
			if (!Headpiece(B, R, Class, It.Extra - T.Rules.ItemHeadpieceBase, Error))
			{
				return false;
			}
		}
		if (T.Rules.ItemsFaceFromHead.Contains(Item))
		{
			const FNMAkiHeadEntry* E = (C.Heads.IsValidIndex(R[0x0C]) && C.Heads[R[0x0C]].ByHair.IsValidIndex(C.HairBase)) ? &C.Heads[R[0x0C]].ByHair[C.HairBase] : nullptr;
			B.Slots[20].Model = (E && E->bValid) ? E->FaceModel : 0;
		}
	}
	const TPair<int32, FName> Elbows[] = {{0x21, TEXT("ElbowL")}, {0x24, TEXT("ElbowR")}};
	for (const TPair<int32, FName>& E : Elbows)
	{
		if (R[E.Key] >= 1 && R[E.Key] <= 7 && T.Elbows.IsValidIndex(R[E.Key]) && T.Elbows[R[E.Key]].bValid)
		{
			Decals(B, E.Value, T.Elbows[R[E.Key]].Decals, R[E.Key + 1], R[E.Key + 2]);
		}
	}
	const int32 Tat = R[0x33];
	if (Tat >= 1 && Tat <= 0x1D && T.Tattoos.IsValidIndex(Tat) && T.Tattoos[Tat].bValid)
	{
		TArray<FNMAkiDecalEntry>& E = B.Groups.FindChecked(TEXT("Tattoo"));
		for (int32 I = 0; I < FMath::Min(E.Num(), T.Tattoos[Tat].Decals.Num()); ++I)
		{
			E[I].Id = T.Tattoos[Tat].Decals[I];
		}
	}
	if (R[0x27] >= 1 && R[0x27] <= 7 && T.Wrists.IsValidIndex(R[0x27]) && T.Wrists[R[0x27]].bValid)
	{
		Decals(B, TEXT("Wrist"), T.Wrists[R[0x27]].Decals, R[0x28], R[0x29]);
	}
	const TPair<int32, FName> Knees[] = {{0x2A, TEXT("KneeL")}, {0x2D, TEXT("KneeR")}};
	for (const TPair<int32, FName>& E : Knees)
	{
		if (R[E.Key] >= 1 && R[E.Key] <= 15 && T.Knees.IsValidIndex(R[E.Key]) && T.Knees[R[E.Key]].bValid)
		{
			Decals(B, E.Value, T.Knees[R[E.Key]].Decals, R[E.Key + 1], R[E.Key + 2]);
		}
	}
	const int32 Ft = R[0x30];
	if (Ft < 0x40 && T.Feet.IsValidIndex(Ft))
	{
		const FNMAkiFeet& F = T.Feet[Ft];
		if (F.Group && T.FeetGroups.IsValidIndex(F.Group))
		{
			if (const FNMAkiModelRow* M = T.FeetGroups[F.Group].ModelsByRow.Find(BT.FeetModelRow))
			{
				if (M->bValid)
				{
					Models(B, M->Models, TEXT("FeetModels"));
				}
			}
		}
		if (F.Decals.bValid)
		{
			Decals(B, TEXT("Feet"), F.Decals.Decals, R[0x31], R[0x32]);
		}
	}
	const int32 Fd = R[0x18];
	if (Fd >= 1 && Fd <= 0x1F && T.FaceDecals.IsValidIndex(Fd))
	{
		B.FaceDecal[0] = T.FaceDecals[Fd].Image;
		B.FaceDecal[1] = T.FaceDecals[Fd].Image + ToneClass(B.Tone);
		if (SChar(R[0x0F]) < T.Rules.FaceDecalYFaces && Fd < 0x20 && T.Faces.IsValidIndex(Face))
		{
			B.FaceDecalY = uint8((T.Faces[Face].DecalY - T.FaceDecals[Fd].Y) & 0xFF);
		}
	}
	const int32 Mk = R[0x1B];
	if (Mk >= 1 && Mk <= 0x1F && T.Masks.IsValidIndex(Mk))
	{
		if (T.Masks[Mk].bValid)
		{
			Decals(B, TEXT("Mask"), T.Masks[Mk].Decals, R[0x1C], R[0x1D]);
		}
		if (SChar(R[0x0F]) < T.Rules.FaceDecalYFaces && T.Masks[Mk].Y >= 0 && T.Faces.IsValidIndex(Face))
		{
			B.MaskY = uint8((T.Faces[Face].MaskY - T.Masks[Mk].Y) & 0xFF);
		}
	}
	const int32 Fh = SChar(R[0x15]);
	if (Fh >= 0 && Hair < 32 && T.Hair.IsValidIndex(Hair) && !T.Hair[Hair].bNoFacialHair && Fh < T.Rules.FacialHairOptions && T.FacialHair.IsValidIndex(Fh))
	{
		B.FacialHair[0] = T.FacialHair[Fh];
		B.FacialHair[1] = T.HairPalettes.IsValidIndex(B.HairColour) ? T.HairPalettes[B.HairColour] : 0;
	}
	if (!BT.bFemale)
	{
		B.Flags |= 0x10;
	}
	const int32 Row = T.Blit.UpperCol[UClass] * 6 + T.Blit.TrunksCol[TClass];
	B.Blit = T.Blit.Table.IsValidIndex(Row) ? uint8(T.Blit.Table[Row]) : 0;
	if (It.bHairAfterItem)
	{
		B.Blit |= 0x80;
	}
	return true;
}

void FNMAkiBuilder::Load(FNMAkiNode& N, int32 ImageId, int32 PaletteId) const
{
	if (ImageId)
	{
		if (const TArray<uint8>* D = Library.File(ImageId))
		{
			N.Image = *D;
			N.W = 1 << (*D)[6];
			N.H = 1 << (*D)[7];
			N.bHasImage = true;
			N.ImageId = ImageId;
		}
	}
	if (PaletteId)
	{
		if (const TArray<uint8>* D = Library.File(PaletteId))
		{
			const int32 Words = FMath::Min(256, D->Num() / 2);
			for (int32 I = 0; I < 256; ++I)
			{
				N.bValid[I] = I < Words;
				N.Pal[I] = N.Raw[I] = I < Words ? Word(*D, I) : 0;
			}
			N.bHasPalette = true;
			N.PaletteId = PaletteId;
			N.Recolour.Reset();
		}
	}
}

bool FNMAkiBuilder::BlitDecal(FNMAkiNode& N, int32 ImageId, int32 PaletteId, int32 Window, int32 YOff) const
{
	const TArray<uint8>* DI = ImageId ? Library.File(ImageId) : nullptr;
	const TArray<uint8>* DP = PaletteId ? Library.File(PaletteId) : nullptr;
	if (!DI || !DP || !N.bHasImage || !N.bHasPalette)
	{
		return false;
	}
	const int32 DW = 1 << (*DI)[6];
	const int32 DH = 1 << (*DI)[7];
	if (DW != N.W || YOff > N.H)
	{
		return false;
	}
	int32 Rows = FMath::Min(N.H - FMath::Abs(YOff), DH);
	const int32 Half = DW / 2;
	int32 Src = 8 + (YOff < 0 ? -YOff * Half : 0);
	int32 Dst = 8 + (YOff > 0 ? YOff * DW : 0);
	bool NonZero[16];
	for (int32 C = 0; C < 16; ++C)
	{
		NonZero[C] = 2 * C + 1 < DP->Num() && Word(*DP, C) != 0;
	}
	for (int32 Y = 0; Y < Rows; ++Y)
	{
		for (int32 X = 0; X < Half; ++X)
		{
			if (Src >= DI->Num())
			{
				break;
			}
			const uint8 Byte = (*DI)[Src++];
			const uint8 Cs[2] = {uint8(Byte >> 4), uint8(Byte & 15)};
			for (uint8 Cv : Cs)
			{
				if (NonZero[Cv] && Dst < N.Image.Num())
				{
					N.Image[Dst] = uint8(Cv + Window);
				}
				++Dst;
			}
		}
	}
	const int32 Bytes = FMath::Min3(2 * T.Compose.DecalCount, DP->Num(), 0x200 - Window * 2);
	for (int32 I = 0; I < Bytes / 2; ++I)
	{
		const int32 E = Window + I;
		if (E < 256)
		{
			N.Pal[E] = N.Raw[E] = Word(*DP, I);
			N.bValid[E] = true;
		}
	}
	return true;
}

TArray<uint8> FNMAkiBuilder::DecalMask(const FNMAkiNode& N, int32 ImageId, int32 PaletteId, int32 YOff) const
{
	TArray<uint8> Out;
	const TArray<uint8>* DI = ImageId ? Library.File(ImageId) : nullptr;
	const TArray<uint8>* DP = PaletteId ? Library.File(PaletteId) : nullptr;
	if (!DI || !DP || !N.bHasImage)
	{
		return Out;
	}
	const int32 DW = 1 << (*DI)[6];
	const int32 DH = 1 << (*DI)[7];
	if (DW != N.W || YOff > N.H)
	{
		return Out;
	}
	Out.Init(255, N.W * N.H);
	const int32 Rows = FMath::Min(N.H - FMath::Abs(YOff), DH);
	const int32 Half = DW / 2;
	int32 Src = 8 + (YOff < 0 ? -YOff * Half : 0);
	int32 Dst = YOff > 0 ? YOff * DW : 0;
	for (int32 Y = 0; Y < Rows; ++Y)
	{
		for (int32 X = 0; X < Half && Src < DI->Num(); ++X)
		{
			const uint8 Byte = (*DI)[Src++];
			const uint8 Cs[2] = {uint8(Byte >> 4), uint8(Byte & 15)};
			for (uint8 Cv : Cs)
			{
				if (2 * Cv + 1 < DP->Num() && Word(*DP, Cv) != 0 && Dst < Out.Num())
				{
					Out[Dst] = Cv;
				}
				++Dst;
			}
		}
	}
	return Out;
}

void FNMAkiBuilder::RecolourWindow(FNMAkiNode& N, uint8 A, uint8 Bc, int32 Window) const
{
	if (!N.bHasPalette)
	{
		return;
	}
	const int32 Masks[2] = {T.Colour.MaskA, T.Colour.MaskB};
	const int32 Shifts[2] = {T.Colour.ShiftA, T.Colour.ShiftB};
	const uint8 Cols[2] = {A, Bc};
	for (int32 P = 0; P < 2; ++P)
	{
		const int32 C = SChar(Cols[P]);
		if (C <= 0)
		{
			continue;
		}
		for (int32 I = Window; I < Window + 16; ++I)
		{
			const int32 KI = (I + 16) & 0xFF;
			if (!N.bValid[KI] || I > 255)
			{
				continue;
			}
			const int32 Key = N.Pal[KI];
			if ((Key & ~Masks[P] & 0xFFFF) == 0 && Key > 1)
			{
				const int32 RI = C * 16 + 15 - (((Masks[P] & Key) >> Shifts[P]) >> 1);
				N.Pal[I] = C < 0x20 ? (Ramp.IsValidIndex(RI) ? Ramp[RI] : 0) : 1;
				N.bValid[I] = true;
			}
		}
	}
	FIntPoint& R = N.Recolour.FindOrAdd(Window);
	if (SChar(A) > 0)
	{
		R.X = A;
	}
	if (SChar(Bc) > 0)
	{
		R.Y = Bc;
	}
}

void FNMAkiBuilder::Pass(const FNMAkiBuild& B, TArray<FNMAkiNode>& Nodes, const FNMAkiDecalPass& P) const
{
	const TArray<FNMAkiDecalEntry>* E = B.Groups.Find(P.Group);
	const TArray<int32>* L = ListOf(T, P.List);
	if (!E || !L)
	{
		return;
	}
	const int32 Tc = ToneClass(B.Tone);
	const int32 Hair = T.HairPalettes.IsValidIndex(B.HairColour) ? T.HairPalettes[B.HairColour] : 0;
	auto File = [Tc, Hair](ENMAkiFileRule Rule, int32 V)
	{
		switch (Rule)
		{
		case ENMAkiFileRule::Id: return V;
		case ENMAkiFileRule::IdPlus1: return V + 1;
		case ENMAkiFileRule::ToneClass: return V + Tc;
		case ENMAkiFileRule::HairPalette: return Hair;
		}
		return V;
	};
	const int32 YOff = P.Y == ENMAkiYSource::Mask ? SChar(B.MaskY) : 0;
	for (int32 I = 0; I < FMath::Min(E->Num(), L->Num()); ++I)
	{
		const int32 V = (*E)[I].Id;
		const int32 Node = (*L)[I];
		const FNMAkiSlot* S = T.Slots.Find(Node);
		if (V && S && S->Kind == T.Compose.BlittableKind && Nodes.IsValidIndex(Node))
		{
			BlitDecal(Nodes[Node], File(P.Image, V), File(P.Palette, V), P.Window, Node == T.Compose.FaceDecalSlot ? YOff : 0);
			RecolourWindow(Nodes[Node], (*E)[I].ColourA, (*E)[I].ColourB, P.Window);
		}
	}
}

void FNMAkiBuilder::Compose(const FNMAkiBuild& B, TArray<FNMAkiNode>& Nodes) const
{
	const FNMAkiCompose& K = T.Compose;
	Nodes.Reset();
	Nodes.SetNum(FNMAkiBuild::NumSlots);
	// pass 0: the part slots' own textures, then the skin tone
	for (int32 Slot = 1; Slot <= 24; ++Slot)
	{
		const FNMAkiSlot* S = T.Slots.Find(Slot);
		if (!S || S->Pass0 < 0)
		{
			continue;
		}
		FNMAkiNode& N = Nodes[Slot];
		Load(N, B.Slots[Slot].Image, B.Slots[Slot].Palette);
		if (B.Tone > 0 && (Slot != K.FaceDecalSlot || !(B.Flags & 2)) && N.bHasPalette)
		{
			for (int32 I = 0; I < 16; ++I)
			{
				N.Pal[I] = N.Raw[I] = N.Pal[B.Tone * 16 + I];
				N.bValid[I] = N.bValid[B.Tone * 16 + I];
			}
		}
	}
	// pass 1: the attachments, the head extra, then the decals
	for (int32 I = 0; I < 3; ++I)
	{
		const FNMAkiBuild::FSlot& S = B.Slots[25 + I];
		if (S.Image)
		{
			Load(Nodes[25 + I], S.Image, S.Palette);
			RecolourWindow(Nodes[25 + I], S.ColourA, S.ColourB, K.AttachmentWindow);
		}
	}
	{
		const TArray<FNMAkiDecalEntry>* ItemG = B.Groups.Find(TEXT("Item"));
		const TArray<FNMAkiDecalEntry>* HeadG = B.Groups.Find(TEXT("Headpiece"));
		FNMAkiDecalEntry Hat;
		if (ItemG && ItemG->IsValidIndex(K.HatItemEntry))
		{
			Hat = (*ItemG)[K.HatItemEntry];
		}
		if (Hat.Id == 0 && HeadG && HeadG->IsValidIndex(K.HatHeadpieceEntry))
		{
			Hat = (*HeadG)[K.HatHeadpieceEntry];
		}
		if (Hat.Id && Nodes.IsValidIndex(K.HatSlot))
		{
			Load(Nodes[K.HatSlot], Hat.Id + 1, Hat.Id);
			RecolourWindow(Nodes[K.HatSlot], Hat.ColourA, Hat.ColourB, K.HatWindow);
		}
	}
	if (B.FaceDecal[0] > 0)
	{
		BlitDecal(Nodes[K.FaceDecalSlot], B.FaceDecal[0], B.FaceDecal[1], K.FaceDecalWindow, SChar(B.FaceDecalY));
	}
	Pass(B, Nodes, K.Tattoo);
	const int32 OrderRow = B.Blit & 0x7F;
	if (T.Blit.Orders.IsValidIndex(OrderRow))
	{
		for (int32 Step : T.Blit.Orders[OrderRow].Ids)
		{
			if (K.Steps.IsValidIndex(Step))
			{
				for (const FNMAkiDecalPass& P : K.Steps[Step].Passes)
				{
					Pass(B, Nodes, P);
				}
			}
		}
	}
	auto HairAndFace = [&]()
	{
		if (B.FacialHair[0] > 0)
		{
			BlitDecal(Nodes[K.FacialHairSlot], B.FacialHair[0], B.FacialHair[1], K.FacialHairWindow, 0);
		}
		Pass(B, Nodes, K.Hair);
	};
	if (!(B.Blit & 0x80))
	{
		HairAndFace();
		Pass(B, Nodes, K.Item);
	}
	else
	{
		Pass(B, Nodes, K.Item);
		HairAndFace();
	}
	if (B.Flags & 0x40)
	{
		Pass(B, Nodes, K.Headpiece);
	}
}
