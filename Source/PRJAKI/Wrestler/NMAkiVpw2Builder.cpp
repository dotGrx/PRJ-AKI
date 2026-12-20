#include "Wrestler/NMAkiVpw2Builder.h"

#include "Wrestler/NMAkiLibrary.h"

// A statement-for-statement port of the reference vpw2_aki_library.py's build() and Composer.

namespace
{
	int32 S8(int32 V)
	{
		V &= 0xFF;
		return V > 127 ? V - 256 : V;
	}
	int32 S16(int32 V)
	{
		V &= 0xFFFF;
		return V > 0x7FFF ? V - 0x10000 : V;
	}
	int32 Valid(int32 V, int32 N) { return V >= 0 && V < N ? V : 0; }
	uint16 Word(const TArray<uint8>& D, int32 I) { return uint16((D[2 * I] << 8) | D[2 * I + 1]); }
	int32 NumWords(const TArray<uint8>& D) { return D.Num() / 2; }

	const FName NTrunks(TEXT("Trunks")), NUpper(TEXT("Upper")), NEntrance(TEXT("EntranceItem")), NTattoo(TEXT("Tattoo")), NWrist(TEXT("Wrist")),
		NGloves(TEXT("Gloves")), NElbowL(TEXT("ElbowL")), NElbowR(TEXT("ElbowR")), NKneeL(TEXT("KneeL")), NKneeR(TEXT("KneeR")), NFeet(TEXT("Feet")),
		NBase(TEXT("Base")), NAttachments(TEXT("Attachments")), NMaskColour(TEXT("MaskColour")), NHair(TEXT("Hair")), NHairNeck(TEXT("HairNeck")),
		NFrontHair(TEXT("FrontHair")), NFacialHair(TEXT("FacialHair")), NFacepaint(TEXT("Facepaint")), NFaceAccessory(TEXT("FaceAccessory")),
		NAccessoryHead(TEXT("AccessoryHead")), NAccessoryNeck(TEXT("AccessoryNeck")), NRippedMask(TEXT("RippedMask"));
}

TArray<uint8> FNMAkiVpw2Build::ToDescriptor(const FNMAkiTables& T) const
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
	for (const TPair<FName, int32>& F : T.Vpw2.FaceDecalFields)
	{
		const FIntPoint* P = FaceDecals.Find(F.Key);
		Put16(F.Value, P ? P->X : 0);
		Put16(F.Value + 2, P ? P->Y : 0);
	}
	D[0x248] = uint8(Flags >> 24);
	D[0x249] = uint8(Flags >> 16);
	D[0x24A] = uint8(Flags >> 8);
	D[0x24B] = uint8(Flags);
	D[0x24C] = uint8(FacialHairY);
	D[0x24D] = uint8(FacepaintY);
	D[0x24E] = uint8(AccessoryY);
	D[0x24F] = uint8(Tone);
	D[0x250] = uint8(HairColour);
	for (int32 I = 0; I < 4; ++I)
	{
		D[0x251 + I] = uint8(MaskColours[I]);
	}
	for (const FNMAkiVpw2DefaultItem& It : T.Vpw2.DefaultItems)
	{
		const int32* V = DefaultItems.Find(It.Item);
		D[It.Offset] = uint8(V ? *V : 0);
	}
	D[0x25C] = uint8(MaskDesign);
	for (int32 K = 0; K < 3; ++K)
	{
		Put16(0x25E + 2 * K, AttachItems[K]);
		D[0x264 + 2 * K] = uint8(AttachColours[K][0]);
		D[0x265 + 2 * K] = uint8(AttachColours[K][1]);
	}
	Put16(0x26A, AttachFlags);
	return D;
}

FNMAkiVpw2Builder::FNMAkiVpw2Builder(const UNMAkiLibrary& InLibrary)
	: Library(InLibrary), T(InLibrary.Tables), V(InLibrary.Tables.Vpw2)
{
	if (const TArray<uint8>* R = Library.File(T.Colour.RampFile))
	{
		for (int32 I = 0; I + 1 < R->Num(); I += 2)
		{
			Ramp.Add(uint16(((*R)[I] << 8) | (*R)[I + 1]));
		}
	}
}

const TArray<uint8>* FNMAkiVpw2Builder::File(int32 Id, FCtx& C) const
{
	const TArray<uint8>* F = Library.File(Id & 0xFFFF);
	if (!F)
	{
		C.Fail(FString::Printf(TEXT("file %04X (not in the library's files)"), Id & 0xFFFF));
	}
	return F;
}

const TArray<int32>* FNMAkiVpw2Builder::List(FName Name) const
{
	const FNMAkiIds* L = T.Lists.Find(Name);
	return L ? &L->Ids : nullptr;
}

int32 FNMAkiVpw2Builder::Kind(int32 Slot) const
{
	const FNMAkiSlot* S = T.Slots.Find(Slot);
	return S ? S->Kind : 0;
}

void FNMAkiVpw2Builder::Models(FNMAkiVpw2Build& B, const FNMAkiIdRow* Ids, FName ListName) const
{
	// A 0 keeps what the slot had.
	const TArray<int32>* Nodes = List(ListName);
	if (!Ids || !Ids->bValid || !Nodes)
	{
		return;
	}
	for (int32 I = 0; I < FMath::Min(Ids->Ids.Num(), Nodes->Num()); ++I)
	{
		if (Ids->Ids[I] != 0)
		{
			B.Slots[(*Nodes)[I]].Model = Ids->Ids[I];
		}
	}
}

void FNMAkiVpw2Builder::Decals(FNMAkiVpw2Build& B, FName GroupName, const FNMAkiIdRow* Ids, uint8 A, uint8 Bc) const
{
	// A 0 keeps what the entry had (No Mercy's clears it).
	TArray<FNMAkiDecalEntry>* E = B.Groups.Find(GroupName);
	if (!Ids || !Ids->bValid || !E)
	{
		return;
	}
	for (int32 I = 0; I < FMath::Min(Ids->Ids.Num(), E->Num()); ++I)
	{
		if (Ids->Ids[I] != 0)
		{
			(*E)[I] = {Ids->Ids[I], A, Bc};
		}
	}
}

bool FNMAkiVpw2Builder::Attachments(FNMAkiVpw2Build& B, uint8 A, uint8 Bc, int32 BodyType, int32 Set, FCtx& C) const
{
	if (!Set)
	{
		return true;
	}
	const FNMAkiVpw2Extra* Ex = Set > 0 && V.Extras.IsValidIndex(Set) && V.Extras[Set].bValid ? &V.Extras[Set] : nullptr;
	const FNMAkiIdRow* Mdl = Ex && Ex->Models.IsValidIndex(BodyType) && Ex->Models[BodyType].bValid ? &Ex->Models[BodyType] : nullptr;
	if (!Mdl)
	{
		C.Fail(FString::Printf(TEXT("attachment set %d"), Set));
		return false;
	}
	const FNMAkiVpw2ExtraSlots& Es = V.ExtraSlots;
	for (int32 K = 0; K < 3; ++K)
	{
		const int32 Item = Ex->Textures.IsValidIndex(Es.Item[K]) ? Ex->Textures[Es.Item[K]] : 0;
		if (Item == 0)
		{
			continue;
		}
		const int32 Pal = Ex->Textures.IsValidIndex(Es.Palette[K]) ? Ex->Textures[Es.Palette[K]] : 0;
		B.AttachItems[K] = Item;
		B.AttachFlags |= Mdl->At(3) & Es.FlagMasks[K];
		B.AttachColours[K][0] = A;
		B.AttachColours[K][1] = Bc;
		FNMAkiBuild::FSlot& S = B.Slots[FNMAkiVpw2Build::FirstAttachmentSlot + K];
		S.Model = Mdl->At(K);
		S.Image = Pal + 1;
		S.Palette = Pal;
	}
	return true;
}

bool FNMAkiVpw2Builder::Build(const uint8* Record, int32 Size, bool bRing, FNMAkiVpw2Build& B, FString* Error) const
{
	FCtx C;
	B = FNMAkiVpw2Build();
	for (const FNMAkiGroupLayout& G : T.Groups)
	{
		const TArray<int32>* L = List(G.List);
		B.Groups.Add(G.Group).SetNum(L ? L->Num() : 0);
	}
	for (const TPair<FName, int32>& F : V.FaceDecalFields)
	{
		B.FaceDecals.Add(F.Key, FIntPoint(0, 0));
	}
	for (const FNMAkiVpw2DefaultItem& It : V.DefaultItems)
	{
		B.DefaultItems.Add(It.Item, 0);
	}
	TArray<uint8> Rec;
	Rec.SetNumZeroed(FMath::Max(V.RecordSize, 0x3E));
	FMemory::Memcpy(Rec.GetData(), Record, FMath::Min(Size, V.RecordSize));
	if (bRing)
	{
		Rec[0x36] = 0;
	}
	auto R = [&Rec](int32 Off) { return S8(Rec[Off]); };
	const FNMAkiVpw2Rules& Ru = V.Rules;
	auto Fail = [&](const FString& S)
	{
		C.Fail(S);
		if (Error)
		{
			*Error = C.Why;
		}
		return false;
	};
	// References into the maps stay good from here on: every group the build names is already in them.
	for (const FName G : {NTrunks, NUpper, NEntrance, NTattoo, NWrist, NGloves, NElbowL, NElbowR, NKneeL, NKneeR, NFeet})
	{
		if (!B.Groups.Contains(G))
		{
			return Fail(FString::Printf(TEXT("the library has no %s decal group"), *G.ToString()));
		}
	}
	for (const FName F : {NHair, NHairNeck, NFrontHair, NFacialHair, NFacepaint, NFaceAccessory, NAccessoryHead, NAccessoryNeck, NRippedMask})
	{
		if (!B.FaceDecals.Contains(F))
		{
			return Fail(FString::Printf(TEXT("the library has no %s face decal"), *F.ToString()));
		}
	}

	if (R(0x0B) != 0)
	{
		B.Flags |= 1;
	}
	int32 Tone = R(0x01);
	if (!(Tone >= 0 && Tone < V.Count(TEXT("SkinTone"))))
	{
		if (Tone == Ru.BlackSkinValue)
		{
			B.Flags |= 0x800;
		}
		Tone = 0;
	}
	B.Tone = Tone;
	B.HairColour = Valid(R(0x0A), V.Count(TEXT("HairColour")));
	const int32 BT = Valid(R(0x00), V.Count(TEXT("BodyType")));
	const int32 TrunksN = Valid(R(0x03), V.Count(TEXT("Trunks")));
	if (!V.Trunks.IsValidIndex(TrunksN) || !V.BodyTypes.IsValidIndex(BT))
	{
		return Fail(TEXT("the library's tables are empty"));
	}
	const FNMAkiVpw2Garment& Tr = V.Trunks[TrunksN];
	auto Defaults = [&](int32 Off, const TArray<int32>& Dc, FName Item, int32 Value, int32 Flag)
	{
		for (int32 I = 0; I < 2; ++I)
		{
			const int32 D = Dc.IsValidIndex(I) ? Dc[I] : 0;
			if (R(Off + I) == 0)
			{
				Rec[Off + I] = uint8(D);
			}
			if (S8(D))
			{
				B.DefaultItems.FindOrAdd(Item) = Value;
				B.Flags |= Flag;
			}
		}
	};
	Defaults(0x04, Tr.DefaultColours, NTrunks, TrunksN, 0x1000);
	const int32 UpperN = Valid(R(0x06), Tr.bOnePiece ? 1 : V.Count(TEXT("Upper")));
	if (!V.Uppers.IsValidIndex(UpperN))
	{
		return Fail(FString::Printf(TEXT("upper body %d"), UpperN));
	}
	const FNMAkiVpw2Garment& Up = V.Uppers[UpperN];
	Defaults(0x07, Up.DefaultColours, NUpper, UpperN, 0x2000);
	const int32 ItemOptions = Tr.bOnePiece ? 1 : (Rec[0x0B] ? V.Count(TEXT("EntranceItemMasked")) : V.Count(TEXT("EntranceItem")));
	const int32 ItemN = Valid(R(0x36), ItemOptions);
	if (!V.EntranceItems.IsValidIndex(ItemN))
	{
		return Fail(FString::Printf(TEXT("entrance item %d"), ItemN));
	}
	const FNMAkiVpw2Garment& It = V.EntranceItems[ItemN];
	Defaults(0x37, It.DefaultColours, NEntrance, ItemN, 0x4000);
	for (int32 I = 0; I < 2; ++I)
	{
		struct FPadDef { int32 Off; FName Key; const TArray<int32>* Dc; int32 N; int32 Flag; };
		auto DcOf = [&](int32 Off, int32 Which) -> const TArray<int32>*
		{
			const int32 Vv = R(Off);
			if (Which == 0)
			{
				return V.Wrists.IsValidIndex(Vv) ? &V.Wrists[Vv].DefaultColours : nullptr;
			}
			if (Which == 1)
			{
				return V.Knees.IsValidIndex(Vv) ? &V.Knees[Vv].DefaultColours : nullptr;
			}
			return V.Feet.IsValidIndex(Vv) ? &V.Feet[Vv].DefaultColours : nullptr;
		};
		const FPadDef Pads[4] = {{0x2A, NWrist, DcOf(0x2A, 0), 0, 0x8000}, {0x2D, NKneeL, DcOf(0x2D, 1), 0, 0x20000},
			{0x30, NKneeR, DcOf(0x30, 1), 0, 0x40000}, {0x33, NFeet, DcOf(0x33, 2), 0, 0x10000}};
		for (const FPadDef& P : Pads)
		{
			if (!P.Dc)
			{
				return Fail(FString::Printf(TEXT("%s %d default colours"), *P.Key.ToString(), R(P.Off)));
			}
			const int32 D = P.Dc->IsValidIndex(I) ? (*P.Dc)[I] : 0;
			if (R(P.Off + 1 + I) == 0)
			{
				Rec[P.Off + 1 + I] = uint8(D);
			}
			if (S8(D))
			{
				B.Flags |= P.Flag;
				B.DefaultItems.FindOrAdd(P.Key) = Rec[P.Off];
			}
		}
	}
	int32 Facepaint = R(0x18);
	if (!(Facepaint > 0 && Facepaint < V.Count(TEXT("Facepaint"))))
	{
		Facepaint = 0;
	}
	int32 Acc = R(0x1B);
	Acc = Acc > 0 && Acc < V.Count(TEXT("FaceAccessory")) ? Acc + Ru.FaceAccessoryIndexFrom : 0;

	const FNMAkiVpw2BodyType& Btr = V.BodyTypes[BT];
	const TArray<int32>* BaseP = List(NBase);
	if (!BaseP)
	{
		return Fail(TEXT("no Base list"));
	}
	const TArray<int32>& Base = *BaseP;
	Models(B, &Btr.Models, NBase);
	if (Btr.Palettes.bValid)
	{
		for (int32 I = 0; I < FMath::Min(Base.Num(), Btr.Palettes.Ids.Num()); ++I)
		{
			const int32 Pa = Btr.Palettes.Ids[I];
			if (Pa)
			{
				FNMAkiBuild::FSlot& S = B.Slots[Base[I]];
				S.Palette = Pa;
				S.Image = (Pa + 1) & 0xFFFF;
				S.ColourA = Rec[0x01];
				S.ColourB = Rec[0x02];
			}
		}
	}

	if (It.bKeepsTrunksModels)
	{
		Models(B, Tr.ModelsFor(BT), NBase);
		if (!Attachments(B, Rec[0x04], Rec[0x05], BT, Tr.Attachment, C))
		{
			return Fail(C.Why);
		}
	}
	else if (V.Trunks.IsValidIndex(Ru.TrunksModelsFrom))
	{
		Models(B, V.Trunks[Ru.TrunksModelsFrom].ModelsFor(BT), NBase);
	}
	Decals(B, NTrunks, &Tr.Decals, Rec[0x04], Rec[0x05]);
	if (Tr.bSleeves)
	{
		B.Flags |= 0x10;
	}
	TArray<FNMAkiDecalEntry>& GTrunks = B.Groups.FindOrAdd(NTrunks);
	TArray<FNMAkiDecalEntry>& GUpper = B.Groups.FindOrAdd(NUpper);
	TArray<FNMAkiDecalEntry>& GItem = B.Groups.FindOrAdd(NEntrance);
	if (ItemN)
	{
		if (It.bHasModels)
		{
			Models(B, It.ModelsFor(BT), NBase);
		}
		if (It.Decals.bValid)
		{
			Decals(B, NEntrance, &It.Decals, Rec[0x37], Rec[0x38]);
			if (GItem.Num() > 0 && GItem[0].Id && GTrunks.Num() > 0)
			{
				GTrunks[0] = GItem[0];
			}
			if (!Attachments(B, Rec[0x37], Rec[0x38], BT, It.Attachment, C))
			{
				return Fail(C.Why);
			}
		}
		if (It.Facepaint)
		{
			Facepaint = It.Facepaint;
		}
		if (It.bMirrorsLegs)
		{
			B.Flags |= 0x40;
		}
	}
	if (UpperN && !It.bHasModels)
	{
		Models(B, Up.ModelsFor(BT), NBase);
		Decals(B, NUpper, &Up.Decals, Rec[0x07], Rec[0x08]);
		if (!Attachments(B, Rec[0x07], Rec[0x08], BT, Up.Attachment, C))
		{
			return Fail(C.Why);
		}
		if (Up.bSleeves)
		{
			B.Flags |= 0x10;
		}
	}

	bool bWide = false;
	const int32 Ce = Ru.ChestDecalEntry;
	const int32 Chest = (GItem.IsValidIndex(Ce) && GItem[Ce].Id) ? GItem[Ce].Id : (GUpper.IsValidIndex(Ce) && GUpper[Ce].Id) ? GUpper[Ce].Id
		: GTrunks.IsValidIndex(Ce) ? GTrunks[Ce].Id : 0;
	if (Chest && V.WideChestDecals.Contains(Chest))
	{
		if (!Btr.Models.bValid)
		{
			return Fail(FString::Printf(TEXT("body type %d models"), BT));
		}
		if (B.Slots[Base[Ce]].Model == Btr.Models.At(Ce))
		{
			Models(B, &Btr.AltTorsoModels, NBase);
		}
		bWide = true;
	}

	const int32 Gl = R(0x1E);
	if (Gl > 0 && Gl < V.Count(TEXT("Gloves")) && V.Gloves.IsValidIndex(Gl))
	{
		const FNMAkiVpw2Gloves& Row = V.Gloves[Gl];
		Models(B, Row.bHasModels && Row.Models.IsValidIndex(BT) ? &Row.Models[BT] : nullptr, NGloves);
		Decals(B, NGloves, &Row.Decals, Rec[0x1F], Rec[0x20]);
		if (Gl == Ru.GlovesNoHandSwap)
		{
			B.Flags |= 0x400;
		}
	}
	for (const TPair<int32, FName>& E : {TPair<int32, FName>(0x21, NElbowL), TPair<int32, FName>(0x24, NElbowR)})
	{
		const int32 Ev = R(E.Key);
		if (Ev > 0 && Ev < V.Count(TEXT("Elbow")) && V.Elbows.IsValidIndex(Ev))
		{
			Decals(B, E.Value, &V.Elbows[Ev], Rec[E.Key + 1], Rec[E.Key + 2]);
		}
	}
	const int32 Tat = R(0x27);
	if (Tat > 0 && Tat < V.Count(TEXT("Tattoo")) && V.Tattoos.IsValidIndex(Tat) && V.Tattoos[Tat].bValid && V.Tattoos[Tat].Ids.Num() > 0)
	{
		Rec[0x28] = uint8(V.TattooToneRows.IsValidIndex(B.Tone) ? V.TattooToneRows[B.Tone] : 0);
		Decals(B, NTattoo, &V.Tattoos[Tat], Rec[0x28], Rec[0x29]);
		if (bWide)
		{
			TArray<FNMAkiDecalEntry>& GT = B.Groups.FindOrAdd(NTattoo);
			if (GT.IsValidIndex(Ce))
			{
				GT[Ce].Id = V.Tattoos[Tat].At(Base.Num());
			}
		}
		Rec[0x28] = 0;
	}
	const int32 Wr = R(0x2A);
	if (Wr > 0 && Wr < V.Count(TEXT("Wrist")) && V.Wrists.IsValidIndex(Wr))
	{
		Decals(B, NWrist, &V.Wrists[Wr].Decals, Rec[0x2B], Rec[0x2C]);
	}
	for (const TPair<int32, FName>& K : {TPair<int32, FName>(0x2D, NKneeL), TPair<int32, FName>(0x30, NKneeR)})
	{
		const int32 Kv = R(K.Key);
		if (Kv > 0 && Kv < V.Count(TEXT("Knee")) && V.Knees.IsValidIndex(Kv))
		{
			Decals(B, K.Value, &V.Knees[Kv].Decals, Rec[K.Key + 1], Rec[K.Key + 2]);
		}
	}
	const int32 Ft = R(0x33);
	if (Ft >= 0 && Ft < V.Count(TEXT("Feet")) && V.Feet.IsValidIndex(Ft))
	{
		const FNMAkiVpw2Feet& Row = V.Feet[Ft];
		Models(B, &Row.Models, NFeet);
		Decals(B, NFeet, &Row.Decals, Rec[0x34], Rec[0x35]);
		TArray<FNMAkiDecalEntry>& GF = B.Groups.FindOrAdd(NFeet);
		for (const int32 E : Ru.FeetSkinEntries)
		{
			if (GF.IsValidIndex(E) && S16(GF[E].Id) >= Ru.FeetSkinPalettesFrom)
			{
				GF[E].Id = (GF[E].Id + 2 * B.Tone) & 0xFFFF;
			}
		}
		if (Tr.bFeetOverTrunks)
		{
			B.Flags |= 8;
		}
		else
		{
			const FNMAkiIdRow* Tm = Tr.ModelsFor(BT);
			if (!Tm || !Tm->bValid)
			{
				return Fail(FString::Printf(TEXT("trunks %d body type %d models"), TrunksN, BT));
			}
			for (int32 P = 0; P + 1 < Ru.FeetHiddenByTrunks.Num(); P += 2)
			{
				const int32 Mi = Ru.FeetHiddenByTrunks[P], E = Ru.FeetHiddenByTrunks[P + 1];
				if (Tm->At(Mi) && GF.IsValidIndex(E))
				{
					GF[E].Id = 0;
				}
			}
		}
	}

	const int32 Cls = Btr.Class;
	const int32 Hs = R(0x09);
	const int32 HairByte = R(0x0F);
	const bool bHasGroup = HairByte >= 0 && HairByte < V.HairGroups.Num();
	int32 Grp = bHasGroup ? V.HairGroups[HairByte] : -1;
	const FNMAkiIdRow* Tri = nullptr;
	const int32 NGroups = V.Heads.Dims.Num() > 0 ? V.Heads.Dims[0] : 0;
	if (Hs >= 0 && Hs < V.Count(TEXT("Head")) && bHasGroup && Grp < 16)
	{
		if (Grp >= NGroups)
		{
			return Fail(FString::Printf(TEXT("hair group %d"), Grp));
		}
		if (Ru.EntranceItemsHeadGroup0.Contains(ItemN) && Ru.HairGroupsHeadGroup0.Contains(Grp))
		{
			Grp = V.HairGroups[0];
		}
		Tri = V.Heads.Cell({Grp, Cls, Hs});
	}
	else if (Hs >= 0 && Hs < V.Count(TEXT("Head")) && !bHasGroup)
	{
		return Fail(FString::Printf(TEXT("hair %d"), HairByte));
	}
	else
	{
		Tri = V.Heads.Cell({0, Cls, 0});
	}
	if (!Tri || !Tri->bValid)
	{
		return Fail(TEXT("head models"));
	}
	B.Slots[20].Model = Tri->At(2);
	B.Slots[4].Model = Tri->At(1);
	B.Slots[5].Model = Tri->At(0);
	if (B.Flags & 1)
	{
		if (!Mask(B, Rec, Cls, C))
		{
			return Fail(C.Why);
		}
		return true;
	}

	B.Slots[21].Palette = B.Slots[21].Image = 0;
	const int32 Tn = B.Tone;
	if (B.Flags & 0x800)
	{
		B.Slots[20].Palette = B.Slots[4].Palette = B.Slots[5].Palette = Ru.BlackPalette;
	}
	else
	{
		B.Slots[20].Palette = V.FaceSkinPalettes.IsValidIndex(Tn) ? V.FaceSkinPalettes[Tn] : 0;
		B.Slots[4].Palette = V.NeckSkinPalettes.IsValidIndex(Tn) ? V.NeckSkinPalettes[Tn] : 0;
		B.Slots[5].Palette = V.HeadSkinPalettes.IsValidIndex(Tn) ? V.HeadSkinPalettes[Tn] : 0;
	}
	B.Slots[20].Image = Ru.FaceImageBase + (R(0x0C) >= 0 && R(0x0C) < V.Count(TEXT("Face")) ? R(0x0C) : 0);
	B.Slots[4].Image = Ru.NeckImage;
	B.Slots[5].Image = Ru.HeadImage;
	const int32 Hair = R(0x0F);
	TMap<FName, FIntPoint>& FD = B.FaceDecals;
	auto Pal4 = [Tn](const TArray<FNMAkiIdRow>& Rows, int32 Colour) { return Rows.IsValidIndex(Tn) ? Rows[Tn].At(Colour) : 0; };
	if (Hair > 0 && Hair < V.Count(TEXT("Hair")))
	{
		const FNMAkiIdRow& Imgs = V.Hair[Hair].Images;
		FD.FindOrAdd(NHair) = FIntPoint(Imgs.At(0), Pal4(V.HairMainPalettes, B.HairColour));
		FD.FindOrAdd(NHairNeck) = FIntPoint(Imgs.At(1), Pal4(V.HairNeckPalettes, B.HairColour));
		FIntPoint& Front = FD.FindOrAdd(NFrontHair);
		Front.Y = Pal4(V.HairFrontPalettes, B.HairColour);
		const int32 FrontOptions = Imgs.At(2) ? 1 : V.Count(TEXT("FrontHair"));
		if (Imgs.At(2) == 0)
		{
			Front.X = Ru.FrontHairBase;
			if (R(0x12) < FrontOptions)
			{
				Front.X = (Front.X + R(0x12)) & 0xFFFF;
			}
		}
		else if (Imgs.At(2) < 0)
		{
			Front.X = 0;
		}
		else
		{
			Front.X = Imgs.At(2);
		}
		if (Ru.EntranceItemsNoNeckHair.Contains(ItemN))
		{
			FD.FindOrAdd(NHairNeck) = FIntPoint(0, 0);
		}
	}
	FD.FindOrAdd(NFacialHair) = FIntPoint(0, Pal4(V.FacialHairPalettes, B.HairColour));
	const int32 Fh = R(0x15);
	if (Fh > 0 && Fh < V.Count(TEXT("FacialHair")))
	{
		FD.FindOrAdd(NFacialHair).X = Fh + Ru.FacialHairBase;
		if (Rec[0x0C] < Ru.FaceDecalYFaces && Rec[0x15] < Ru.FacialHairYBelow && V.Faces.IsValidIndex(R(0x0C)) && V.FacialHairY.IsValidIndex(R(0x15)))
		{
			B.FacialHairY = V.Faces[R(0x0C)].FacialHairY - V.FacialHairY[R(0x15)];
		}
	}
	struct FFaceDef { int32 Index; FName Key; int32* Y; };
	const FFaceDef Defs[2] = {{Facepaint, NFacepaint, &B.FacepaintY}, {Acc, NFaceAccessory, &B.AccessoryY}};
	for (const FFaceDef& Df : Defs)
	{
		if (Df.Index <= 0)
		{
			continue;
		}
		FD.FindOrAdd(Df.Key).X = (Df.Index + Ru.FaceDecalBase) & 0xFFFF;
		if (!V.FaceDecals.IsValidIndex(Df.Index))
		{
			return Fail(FString::Printf(TEXT("face decal %d"), Df.Index));
		}
		const FNMAkiVpw2FaceDecal& Fdec = V.FaceDecals[Df.Index];
		FIntPoint& AccHead = FD.FindOrAdd(NAccessoryHead);
		FIntPoint& AccNeck = FD.FindOrAdd(NAccessoryNeck);
		if (Fdec.Y < 0 && Hair != Ru.HairNoSides)
		{
			const FNMAkiIdRow* Sides = V.AccessorySides.IsValidIndex(~Fdec.Y) ? &V.AccessorySides[~Fdec.Y] : nullptr;
			if (!Sides)
			{
				return Fail(FString::Printf(TEXT("accessory sides %d"), ~Fdec.Y));
			}
			const bool bOverType = (Fdec.Type & Ru.FaceDecalOverHairType) != 0;
			if (!bOverType && !(Hair >= 0 && Hair < V.Count(TEXT("Hair"))))
			{
				return Fail(FString::Printf(TEXT("hair %d accessory sides"), Hair));
			}
			const bool bTakes = bOverType || (V.Hair.IsValidIndex(Hair) && V.Hair[Hair].bKeepsAccessorySides);
			if (Df.Key == NFacepaint)
			{
				if (bTakes)
				{
					AccHead.X = Sides->At(0);
					AccNeck.X = Sides->At(1);
				}
				else
				{
					AccHead.X = AccNeck.X = 0;
				}
			}
			else if (bTakes)
			{
				if (Sides->At(0))
				{
					AccHead.X = Sides->At(0);
				}
				if (Sides->At(1))
				{
					AccNeck.X = Sides->At(1);
				}
			}
		}
		FD.FindOrAdd(Df.Key).Y = AccHead.Y = AccNeck.Y = Ru.FaceDecalPalette;
		const int32 F = R(0x0C);
		if (F >= 0 && F < Ru.FaceDecalYFaces && Df.Index < Ru.FaceDecalYIndexBelow && Fdec.Y >= 0 && V.Faces.IsValidIndex(F))
		{
			const int32 Fy = (Fdec.Type & Ru.FaceDecalBeardYType) ? V.Faces[F].FacialHairY : V.Faces[F].PaintY;
			*Df.Y = Fy - Fdec.Y;
		}
	}
	for (const FNMAkiVpw2HeadSuit& Hsu : Ru.HeadSuits)
	{
		if (ItemN != Hsu.Item)
		{
			continue;
		}
		const TArray<int32>& Mdl = S8(Cls) == Ru.HeadSuitClass ? Hsu.SuitClassModels : Hsu.OtherModels;
		B.Slots[4].Model = Mdl.IsValidIndex(0) ? Mdl[0] : 0;
		B.Slots[5].Model = Mdl.IsValidIndex(1) ? Mdl[1] : 0;
		B.Slots[4].Image = Hsu.Neck.IsValidIndex(0) ? Hsu.Neck[0] : 0;
		B.Slots[4].Palette = Hsu.Neck.IsValidIndex(1) ? Hsu.Neck[1] : 0;
		B.Slots[5].Image = Hsu.Head.IsValidIndex(0) ? Hsu.Head[0] : 0;
		B.Slots[5].Palette = Hsu.Head.IsValidIndex(1) ? Hsu.Head[1] : 0;
		B.Flags |= Hsu.Flags;
	}
	return true;
}

bool FNMAkiVpw2Builder::Mask(FNMAkiVpw2Build& B, const TArray<uint8>& Rec, int32 Cls, FCtx& C) const
{
	const FNMAkiVpw2Rules& Ru = V.Rules;
	auto R = [&Rec](int32 Off) { return S8(Rec[Off]); };
	const int32 Mh = Valid(R(0x09), V.Count(TEXT("MaskHead")));
	const int32 Md = Valid(R(0x0C), V.Count(TEXT("MaskDesign")));
	const int32 MHair = Valid(R(0x0F), V.Count(TEXT("MaskHair")));
	const int32 A1 = Valid(R(0x12), V.Count(TEXT("MaskAccessory1")));
	const int32 A2 = Valid(R(0x15), V.Count(TEXT("MaskAccessory2")));
	const FNMAkiIdRow* Tri = V.MaskModels.Cell({A1, MHair, Cls, Mh});
	const FNMAkiIdRow* Nh = V.MaskHair.IsValidIndex(MHair) ? &V.MaskHair[MHair] : nullptr;
	if (!Tri || !Tri->bValid || !Nh || !Nh->bValid || !V.MaskDesigns.IsValidIndex(Md))
	{
		C.Fail(TEXT("mask models"));
		return false;
	}
	B.Slots[4].Image = Nh->At(1);
	B.Slots[5].Image = Nh->At(2);
	B.Slots[20].Model = Tri->At(0);
	B.Slots[4].Model = Tri->At(1);
	B.Slots[5].Model = Tri->At(2);
	if (A2)
	{
		const FNMAkiIdRow* P = V.MaskAccessories.Cell({Mh, Cls, A2});
		if (!P || !P->bValid)
		{
			C.Fail(FString::Printf(TEXT("mask accessory %d"), A2));
			return false;
		}
		B.Slots[21].Image = P->At(1);
		if (P->At(1))
		{
			B.Slots[21].Palette = Ru.MaskPalette;
			B.Slots[21].Model = P->At(0);
		}
		else
		{
			B.Slots[20].Model = P->At(0);
		}
		if (Ru.MaskAccessory2Flag.Contains(A2))
		{
			B.Flags |= 0x80;
		}
	}
	B.Slots[20].Palette = B.Slots[4].Palette = B.Slots[5].Palette = Ru.MaskPalette;
	const FNMAkiVpw2MaskDesign& Des = V.MaskDesigns[Md];
	B.Slots[20].Image = Des.Images.At(0);
	if (B.Slots[5].Image == 0)
	{
		B.Slots[5].Image = Des.Images.At(2);
		if (Des.Images.At(1))
		{
			B.Slots[4].Image = Des.Images.At(1);
		}
	}
	B.FaceDecals.FindOrAdd(NRippedMask) = FIntPoint(Des.Ripped, Ru.MaskPalette);
	if (!(B.Flags & 0x800))
	{
		B.MaskColours[0] = Rec[0x13];
		B.MaskColours[1] = Rec[0x14];
		B.MaskColours[2] = Rec[0x16];
		B.MaskColours[3] = Rec[0x17];
	}
	for (int32 I = 0; I < 4; ++I)
	{
		if (B.MaskColours[I] >= 0x20)
		{
			B.MaskColours[I] = 0;
		}
		if (B.MaskColours[I] == 0)
		{
			B.MaskColours[I] = Des.DefaultColours.IsValidIndex(I) ? Des.DefaultColours[I] : 0;
		}
	}
	B.MaskDesign = Md;
	if (A1 == Ru.MaskAccessory1Flag)
	{
		B.Flags |= 0x100;
	}
	return true;
}

void FNMAkiVpw2Builder::Load(FNMAkiNode& N, int32 ImageId, int32 PaletteId, FCtx& C) const
{
	// The node's buffers are reused, so a palette of 0x20 bytes or less keeps the entries past it.
	if (ImageId)
	{
		if (const TArray<uint8>* D = File(ImageId, C))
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
		if (const TArray<uint8>* D = File(PaletteId, C))
		{
			const int32 Words = FMath::Min(256, NumWords(*D));
			const bool bKeep = N.bHasPalette && D->Num() <= 0x20;
			for (int32 I = 0; I < 256; ++I)
			{
				if (I < Words)
				{
					N.Pal[I] = N.Raw[I] = Word(*D, I);
					N.bValid[I] = true;
				}
				else if (bKeep)
				{
					N.Raw[I] = N.Pal[I];
				}
				else
				{
					N.Pal[I] = N.Raw[I] = 0;
					N.bValid[I] = false;
				}
			}
			N.bHasPalette = true;
			N.PaletteId = PaletteId;
			N.Recolour.Reset();
			N.RampRows.Reset();
		}
	}
}

void FNMAkiVpw2Builder::MaterialWindow(const FNMAkiNode& N, int32 W, int32 Out[16], bool OutValid[16]) const
{
	for (int32 I = 0; I < 16; ++I)
	{
		Out[I] = N.Raw[(W + I) & 0xFF];
		OutValid[I] = N.bValid[(W + I) & 0xFF];
	}
	if (const int32* Row = N.RampRows.Find(W >> 4))
	{
		for (int32 I = 0; I < 16; ++I)
		{
			const int32 RI = *Row * 16 + I;
			Out[I] = Ramp.IsValidIndex(RI) ? Ramp[RI] : 0;
			OutValid[I] = true;
		}
	}
	const FIntPoint* Cols = N.Recolour.Find(W);
	if (!Cols)
	{
		return;
	}
	const int32 Masks[2] = {T.Colour.MaskA, T.Colour.MaskB};
	const int32 Shifts[2] = {T.Colour.ShiftA, T.Colour.ShiftB};
	for (int32 P = 0; P < 2; ++P)
	{
		const int32 Cc = S8(P == 0 ? Cols->X : Cols->Y);
		if (Cc <= 0)
		{
			continue;
		}
		for (int32 I = 0; I < 16; ++I)
		{
			const int32 KI = (W + I + 16) & 0xFF;
			const int32 Key = N.Raw[KI];
			if (N.bValid[KI] && (Key & ~Masks[P] & 0xFFFF) == 0 && Key > 1)
			{
				const int32 RI = Cc * 16 + 15 - (((Masks[P] & Key) >> Shifts[P]) >> 1);
				Out[I] = Cc < 0x20 ? (Ramp.IsValidIndex(RI) ? Ramp[RI] : 0) : 1;
				OutValid[I] = true;
			}
		}
	}
}

void FNMAkiVpw2Builder::Write(FNMAkiNode& N, int32 At, const TArray<int32>& Words) const
{
	// A window recoloured earlier whose colour model would no longer give the game's palette is baked: its colours become raw.
	for (int32 I = 0; I < Words.Num(); ++I)
	{
		const int32 E = At + I;
		if (E >= 0 && E < 256)
		{
			N.bValid[E] = Words[I] >= 0;
			N.Pal[E] = N.Raw[E] = Words[I] >= 0 ? uint16(Words[I]) : 0;
			N.RampRows.Remove(E >> 4);
		}
	}
	TArray<int32> Windows;
	for (const TPair<int32, FIntPoint>& R : N.Recolour)
	{
		if (At < R.Key + 32 && R.Key < At + Words.Num())
		{
			Windows.Add(R.Key);
		}
	}
	for (const int32 W : Windows)
	{
		int32 Mat[16];
		bool MatValid[16];
		MaterialWindow(N, W, Mat, MatValid);
		bool bSame = true;
		for (int32 I = 0; I < 16 && bSame; ++I)
		{
			const int32 E = (W + I) & 0xFF;
			bSame = MatValid[I] == N.bValid[E] && (!MatValid[I] || Mat[I] == N.Pal[E]);
		}
		if (!bSame)
		{
			for (int32 I = 0; I < 16; ++I)
			{
				N.Raw[(W + I) & 0xFF] = N.Pal[(W + I) & 0xFF];
			}
			N.Recolour.Remove(W);
		}
	}
}

void FNMAkiVpw2Builder::Recolour(FNMAkiNode& N, int32 A, int32 Bc, int32 Window) const
{
	// func_8001BC88
	if (!N.bHasPalette)
	{
		return;
	}
	const int32 Masks[2] = {T.Colour.MaskA, T.Colour.MaskB};
	const int32 Shifts[2] = {T.Colour.ShiftA, T.Colour.ShiftB};
	const int32 Cols[2] = {A & 0xFF, Bc & 0xFF};
	for (int32 P = 0; P < 2; ++P)
	{
		const int32 Cc = S8(Cols[P]);
		if (Cc <= 0)
		{
			continue;
		}
		for (int32 I = Window; I < Window + 16; ++I)
		{
			const int32 KI = (I + 16) & 0xFF;
			if (I > 255 || !N.bValid[KI])
			{
				continue;
			}
			const int32 Key = N.Pal[KI];
			if ((Key & ~Masks[P] & 0xFFFF) == 0 && Key > 1)
			{
				const int32 RI = Cc * 16 + 15 - (((Masks[P] & Key) >> Shifts[P]) >> 1);
				N.Pal[I] = Cc < 0x20 ? (Ramp.IsValidIndex(RI) ? Ramp[RI] : 0) : 1;
				N.bValid[I] = true;
			}
		}
	}
	FIntPoint& Rc = N.Recolour.FindOrAdd(Window);
	if (S8(Cols[0]) > 0)
	{
		Rc.X = Cols[0];
	}
	if (S8(Cols[1]) > 0)
	{
		Rc.Y = Cols[1];
	}
}

bool FNMAkiVpw2Builder::Blit(FNMAkiNode& N, int32 ImageId, int32 PaletteId, int32 Window, int32 Count, int32 YOff, int32 RowStart, FCtx& C) const
{
	// func_8000C96C
	if (!N.bHasImage || N.Image.Num() < 8 || N.Image[2] != 1 || !ImageId || !PaletteId)
	{
		return false;
	}
	if (!N.bHasPalette)
	{
		C.Fail(TEXT("blit into a node with no palette"));
		return false;
	}
	const TArray<uint8>* DI = File(ImageId, C);
	const TArray<uint8>* DP = File(PaletteId, C);
	if (!DI || !DP)
	{
		return false;
	}
	const int32 DW = 1 << (*DI)[6], DH = 1 << (*DI)[7];
	YOff = S8(YOff);
	if (DW != N.W || N.H < YOff)
	{
		return false;
	}
	RowStart = S8(RowStart);
	RowStart = RowStart > 0 ? RowStart : 0;
	int32 Rows;
	if (RowStart)
	{
		Rows = FMath::Max(N.H - RowStart, 0);
	}
	else
	{
		Rows = N.H - FMath::Abs(YOff);
		if (Rows < 0 || DH < Rows)
		{
			Rows = DH;
		}
	}
	const bool bCI8 = (*DI)[2] == 1;
	const int32 RowBytes = bCI8 ? DW : DW / 2;
	int32 Src = 8, Dst = 8;
	if (RowStart)
	{
		Src += RowStart * RowBytes;
		Dst += RowStart * DW;
	}
	else if (YOff >= 0)
	{
		Dst += YOff * DW;
	}
	else
	{
		Src -= YOff * RowBytes;
	}
	const int32 Nn = Count & 0xFF;
	const int32 DPW = NumWords(*DP);
	if (Src + Rows * RowBytes > DI->Num() || Dst + Rows * DW > N.Image.Num())
	{
		C.Fail(FString::Printf(TEXT("blit %04X past an image"), ImageId & 0xFFFF));
		return false;
	}
	for (int32 Y = 0; Y < Rows; ++Y)
	{
		for (int32 X = 0; X < RowBytes; ++X)
		{
			const uint8 Byte = (*DI)[Src];
			const int32 Cs[2] = {bCI8 ? Byte : Byte >> 4, Byte & 15};
			for (int32 Ci = 0; Ci < (bCI8 ? 1 : 2); ++Ci)
			{
				int32 Cv = Cs[Ci];
				if (Cv > Nn - 1)
				{
					Cv = Nn - 1;
				}
				const int32 Ce = Cv & 0xFF;
				if (Ce >= DPW)
				{
					C.Fail(FString::Printf(TEXT("decal %04X colour %d past its palette"), ImageId & 0xFFFF, Ce));
					return false;
				}
				if (Word(*DP, Ce) != 0)
				{
					N.Image[Dst] = uint8((Cv + Window) & 0xFF);
				}
				++Dst;
			}
			++Src;
		}
	}
	int32 NBytes = (2 * Nn) & 0xFF;
	if (DP->Num() < NBytes)
	{
		NBytes = DP->Num();
	}
	NBytes = FMath::Min(NBytes & 0xFF, 0x200 - 2 * Window);
	if (NBytes & 1)
	{
		C.Fail(TEXT("odd palette copy"));
		return false;
	}
	TArray<int32> Words;
	for (int32 I = 0; I < NBytes / 2 && I < DPW; ++I)
	{
		Words.Add(Word(*DP, I));
	}
	Write(N, Window, Words);
	return true;
}

bool FNMAkiVpw2Builder::Blend(FNMAkiNode& N, int32 ImageId, int32 PaletteId, int32 Offset, int32 Count, int32 SrcEntry, bool bOver, FCtx& C) const
{
	// func_8000CE14
	if (!N.bHasImage || N.Image.Num() < 8 || N.Image[2] == 1 || !ImageId || !PaletteId)
	{
		return false;
	}
	if (!N.bHasPalette)
	{
		C.Fail(TEXT("blend into a node with no palette"));
		return false;
	}
	const TArray<uint8>* DI = File(ImageId, C);
	const TArray<uint8>* DP = File(PaletteId, C);
	if (!DI || !DP)
	{
		return false;
	}
	const int32 DW = 1 << (*DI)[6], DH = 1 << (*DI)[7];
	if (DW != N.W || (*DI)[2] == 1)
	{
		return false;
	}
	const int32 DPW = NumWords(*DP);
	const int32 Texels = N.Image.Num();
	if (8 + DH * DW / 2 > FMath::Max(Texels, 0x808))
	{
		C.Fail(FString::Printf(TEXT("blend %04X past the node's buffer"), ImageId & 0xFFFF));
		return false;
	}
	auto Col = [Offset](int32 Cv)
	{
		const int32 Vv = Cv + Offset;
		return (Vv & 0xFF) >= 16 ? 15 : Vv;
	};
	auto DWord = [&](int32 I) { return I < DPW ? int32(Word(*DP, I)) : 0; };
	auto NPal = [&](int32 Cv)
	{
		if (!N.bValid[Cv])
		{
			C.Fail(TEXT("blend reads an unknown palette entry"));
			return 1;
		}
		return int32(N.Pal[Cv]);
	};
	int32 S = 8, Tt = 8;
	for (int32 Y = 0; Y < DH; ++Y)
	{
		for (int32 X = 0; X < DW / 2; ++X)
		{
			if (Tt >= Texels)
			{
				break;   // Rows past the image land in the buffer's slack and are not drawn.
			}
			const uint8 Byte = (*DI)[S];
			uint8& Dst = N.Image[Tt];
			if (bOver)
			{
				if (DWord(Byte >> 4))
				{
					Dst = uint8((Dst & 0x0F) | (Col(Byte >> 4) << 4));
				}
				if (DWord(Byte & 15))
				{
					Dst = uint8((Dst & 0xF0) | Col(Byte & 15));
				}
			}
			else
			{
				if (NPal(Dst >> 4) == 0)
				{
					Dst = uint8((Dst & 0x0F) | (Col(Byte >> 4) << 4));
				}
				if (NPal(Dst & 15) == 0)
				{
					Dst = uint8((Dst & 0xF0) | Col(Byte & 15));
				}
			}
			++S;
			++Tt;
		}
	}
	int32 Nn = Count & 0xFF;
	if (DP->Num() < Nn)
	{
		Nn = DP->Num() / 2;
	}
	const int32 NBytes = FMath::Min((2 * Nn) & 0xFF, 32 - 2 * Offset);
	if (NBytes & 1)
	{
		C.Fail(TEXT("odd palette copy"));
		return false;
	}
	TArray<int32> Words;
	for (int32 I = 0; I < NBytes / 2; ++I)
	{
		Words.Add(SrcEntry + I < DPW ? int32(Word(*DP, SrcEntry + I)) : -1);
	}
	Write(N, Offset, Words);
	return true;
}

void FNMAkiVpw2Builder::Mirror(FNMAkiNode& N, FCtx& C) const
{
	// func_8000FFEC
	if (!N.bHasImage)
	{
		C.Fail(TEXT("mirror with no image"));
		return;
	}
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

void FNMAkiVpw2Builder::Paint(FNMAkiNode& N, const TArray<int64>& Mask, int32 Colour, FCtx& C) const
{
	// func_80014284
	if (!N.bHasImage || !N.bHasPalette || N.Image.Num() < 8)
	{
		C.Fail(TEXT("paint with no texture"));
		return;
	}
	TArray<uint8>& Img = N.Image;
	const int32 Tt = 8;
	const int32 Buffer = FMath::Max(Img.Num(), 0x808);
	auto AtOk = [&](int32 At)
	{
		if (Tt + At >= Buffer)
		{
			C.Fail(TEXT("paint past the part's buffer"));
			return false;
		}
		return Tt + At < Img.Num();
	};
	auto Orn = [&](int32 At, bool bHigh)
	{
		if (AtOk(At))
		{
			Img[Tt + At] |= bHigh ? 0xF0 : 0x0F;
		}
	};
	auto Bit = [&](int32 R, int32 X) { return Mask.IsValidIndex(R) && !(uint32(Mask[R]) & (0x80000000u >> X)); };
	if (Img[2] == 1 && Img[3] == 0)
	{
		Write(N, 0xFF, {Colour & 0xFFFF});
		for (int32 R = 0; R < 64; ++R)
		{
			for (int32 X = 0; X < 32; ++X)
			{
				if (Bit(R, X) && AtOk(R * 32 + X))
				{
					Img[Tt + R * 32 + X] = 0xFF;
				}
			}
		}
		return;
	}
	Write(N, 15, {Colour & 0xFFFF});
	if (Img[0] * Img[1] <= 0x800)
	{
		for (int32 R = 0; R < 64; ++R)
		{
			for (int32 X = 0; X < 32; ++X)
			{
				if (Bit(R, X))
				{
					Orn(R * 16 + X / 2, !(X & 1));
				}
			}
		}
	}
	else if (Img[0] < 0x41)
	{
		for (int32 R = 0; R < 64; ++R)
		{
			const int32 A = ((R ^ 1) << 4) + 15, Bb = ((127 - R) << 4) + 15;
			for (int32 X = 0; X < 32; ++X)
			{
				if (Bit(R, X))
				{
					Orn(A - X / 2, !(X & 1));
					Orn(Bb - X / 2, !(X & 1));
				}
			}
		}
	}
	else
	{
		for (int32 R = 0; R < 32; ++R)
		{
			for (int32 H = 0; H < 2; ++H)
			{
				const int32 A = (R * 4 + H) << 4, Bb = ((3 + 4 * R - H) << 4) + 15;
				for (int32 X = 0; X < 32; ++X)
				{
					if (Bit(2 * R + H, X))
					{
						Orn(A + X / 2, !(X & 1));
						Orn(Bb - X / 2, (X & 1) != 0);
					}
				}
			}
		}
	}
}

void FNMAkiVpw2Builder::RampRow(FNMAkiNode& N, int32 Colour, int32 Row, FCtx& C) const
{
	// func_8001B93C
	const int32 Cc = S8(Colour);
	if (!(Cc >= 0 && Cc < Ramp.Num() / 16))
	{
		C.Fail(FString::Printf(TEXT("ramp row %d"), Cc));
		return;
	}
	TArray<int32> Words;
	for (int32 I = 0; I < 16; ++I)
	{
		Words.Add(Ramp[Cc * 16 + I]);
	}
	Write(N, Row * 16, Words);
	N.RampRows.Add(Row, Cc);
}

int32 FNMAkiVpw2Builder::Entry(const FNMAkiNode& N, int32 I, FCtx& C) const
{
	if (!N.bHasPalette)
	{
		return 0;   // The game reads low memory through a null pointer here.
	}
	if (!N.bValid[I])
	{
		C.Fail(FString::Printf(TEXT("reads an unknown palette entry %d"), I));
		return 0;
	}
	return N.Pal[I];
}

void FNMAkiVpw2Builder::Group(TArray<FNMAkiNode>& Nodes, const TArray<FNMAkiDecalEntry>& Entries, const TArray<int32>& NodeList, int32 Window, int32 RowStart, FCtx& C) const
{
	// func_8001A8A4
	const FNMAkiVpw2Compose& K = V.Compose;
	for (int32 I = 0; I < FMath::Min(Entries.Num(), NodeList.Num()); ++I)
	{
		const FNMAkiDecalEntry& E = Entries[I];
		const int32 Node = NodeList[I];
		if (!E.Id || !Nodes.IsValidIndex(Node))
		{
			continue;
		}
		const int32 Kd = Kind(Node);
		if (Kd == 0)
		{
			continue;
		}
		FNMAkiNode& N = Nodes[Node];
		if (Kd == K.BlittableKind)
		{
			Blit(N, (E.Id + 1) & 0xFFFF, E.Id, Window, K.DecalCount, 0, RowStart, C);
			Recolour(N, E.ColourA, E.ColourB, Window);
		}
		else
		{
			Load(N, (E.Id + 1) & 0xFFFF, E.Id, C);
			Recolour(N, E.ColourA, E.ColourB, 0);
		}
	}
}

void FNMAkiVpw2Builder::Tattoo(FNMAkiVpw2Build& D, TArray<FNMAkiNode>& Nodes, int32 TheKind, FCtx& C) const
{
	// func_8001AA0C
	const FNMAkiVpw2Compose& K = V.Compose;
	const FNMAkiVpw2Rules& Ru = V.Rules;
	const int32 W = K.Tattoo.Window;
	const TArray<FNMAkiDecalEntry>* G = D.Groups.Find(NTattoo);
	const TArray<int32>* Base = List(NBase);
	if (!G || !Base)
	{
		return;
	}
	for (int32 I = 0; I < FMath::Min(G->Num(), Base->Num()); ++I)
	{
		const FNMAkiDecalEntry E = (*G)[I];
		const int32 Node = (*Base)[I];
		if (!E.Id || Kind(Node) != TheKind || !Nodes.IsValidIndex(Node))
		{
			continue;
		}
		FNMAkiNode& N = Nodes[Node];
		const int32 Row = S8(E.ColourA);
		if (TheKind == K.BlittableKind)
		{
			Blit(N, (E.Id + 1) & 0xFFFF, E.Id, W, K.DecalCount, 0, 0, C);
			if (!N.bHasPalette)
			{
				C.Fail(TEXT("tattoo row copy with no palette"));
				continue;
			}
			const int32 At = W + 16 * Row;
			TArray<int32> Words;
			for (int32 J = 0; J < 16; ++J)
			{
				const int32 Src = At + J;
				Words.Add(Src >= 0 && Src < 256 && N.bValid[Src] ? int32(N.Pal[Src]) : -1);
			}
			Write(N, W, Words);
		}
		else
		{
			if (!N.bHasPalette)
			{
				C.Fail(TEXT("tattoo with no palette"));
				continue;
			}
			if (!N.bValid[7])
			{
				C.Fail(TEXT("tattoo reads an unknown palette entry"));
				continue;
			}
			Blend(N, (E.Id + 1) & 0xFFFF, E.Id, Ru.TattooCi4Offset, Ru.TattooCi4Count, (Row << 4) & 0xFF, N.Pal[7] != 0, C);
		}
	}
}

void FNMAkiVpw2Builder::Accessories(FNMAkiVpw2Build& D, TArray<FNMAkiNode>& Nodes, FCtx& C) const
{
	for (const FNMAkiVpw2GroupPass& P : V.Compose.Accessories)
	{
		const TArray<FNMAkiDecalEntry>* G = D.Groups.Find(P.Group);
		const TArray<int32>* L = List(P.List);
		if (G && L)
		{
			Group(Nodes, *G, *L, P.Window, 0, C);
		}
	}
}

void FNMAkiVpw2Builder::Attire(FNMAkiVpw2Build& D, TArray<FNMAkiNode>& Nodes, FCtx& C) const
{
	// func_8001AB84
	const FNMAkiVpw2Compose& K = V.Compose;
	const FNMAkiVpw2Rules& Ru = V.Rules;
	const TArray<int32>* BaseP = List(NBase);
	if (!BaseP)
	{
		return;
	}
	const TArray<int32>& Base = *BaseP;
	const bool bBlack = (D.Flags & 0x800) != 0;
	Tattoo(D, Nodes, K.BlittableKind, C);
	if (D.Flags & 0x10)
	{
		Accessories(D, Nodes, C);
	}
	const TArray<FNMAkiDecalEntry>& GT = D.Groups.FindOrAdd(NTrunks);
	const TArray<FNMAkiDecalEntry>& GU = D.Groups.FindOrAdd(NUpper);
	const TArray<FNMAkiDecalEntry>& GI = D.Groups.FindOrAdd(NEntrance);
	TArray<FNMAkiDecalEntry> Merged;
	for (int32 I = 0; I < FMath::Min(GT.Num(), GU.Num()); ++I)
	{
		Merged.Add(GT[I].Id ? GT[I] : GU[I]);
	}
	for (int32 I = 0; I < K.AttireEntranceEntries && I < Merged.Num() && I < GI.Num(); ++I)
	{
		if (GI[I].Id)
		{
			Merged[I] = GI[I];
		}
	}
	if (const TArray<int32>* AL = List(K.AttireList))
	{
		Group(Nodes, Merged, *AL, K.AttireWindow, 0, C);
	}
	const int32 Ce = Ru.ChestDecalEntry, Ae = Ru.AbdomenDecalEntry;
	if (!Merged.IsValidIndex(Ce) || !Merged.IsValidIndex(Ae) || !Base.IsValidIndex(Ce) || !Base.IsValidIndex(Ae))
	{
		return;
	}
	FNMAkiNode& NChest = Nodes[Base[Ce]];
	FNMAkiNode& NAbd = Nodes[Base[Ae]];
	TArray<FNMAkiDecalEntry>& GTat = D.Groups.FindOrAdd(NTattoo);
	if (Merged[Ce].Id && Entry(NChest, 11, C) && GTat.IsValidIndex(Ce))
	{
		GTat[Ce].Id = 0;
	}
	if (Merged[Ae].Id && Entry(NAbd, 11, C) && GTat.IsValidIndex(Ae))
	{
		GTat[Ae].Id = 0;
	}
	Tattoo(D, Nodes, K.SkinnedKind, C);
	if (Merged[Ce].Id)
	{
		const int32 ToneSrc = bBlack ? 0 : (D.Tone << 4) & 0xFF;
		if (NChest.bHasImage && NChest.Image[0] == 0x3F)
		{
			if (Entry(NChest, 7, C) == 0 && Ru.AltTorsoChest.Num() >= 2)
			{
				Blend(NChest, Ru.AltTorsoChest[0], bBlack ? Ru.BlackPalette : Ru.AltTorsoChest[1], Ru.AltSkinOffset, Ru.AltSkinCount, ToneSrc, false, C);
			}
			if (Entry(NAbd, 7, C) == 0 && Ru.AltTorsoAbdomen.Num() >= 2)
			{
				Blend(NAbd, Ru.AltTorsoAbdomen[0], bBlack ? Ru.BlackPalette : Ru.AltTorsoAbdomen[1], Ru.AltSkinOffset, Ru.AltSkinCount, ToneSrc, false, C);
			}
		}
		else
		{
			if (Entry(NChest, 5, C) == 0)
			{
				const FNMAkiBuild::FSlot& S = D.Slots[Base[Ce]];
				Blend(NChest, S.Image, bBlack ? Ru.BlackPalette : S.Palette, Ru.SkinUnderOffset, Ru.SkinUnderCount, ToneSrc, false, C);
			}
			if (Entry(NAbd, 4, C) == 0)
			{
				const FNMAkiBuild::FSlot& S = D.Slots[Base[Ae]];
				Blend(NAbd, S.Image, bBlack ? Ru.BlackPalette : S.Palette, Ru.SkinUnderOffset, Ru.SkinUnderCount, ToneSrc, false, C);
			}
		}
	}
	if (const TArray<int32>* AttL = List(NAttachments))
	{
		for (int32 Kk = 0; Kk < AttL->Num() && Kk < 3; ++Kk)
		{
			const int32 Node = (*AttL)[Kk];
			if (Node >= 0 && Node < FNMAkiVpw2Build::NumSlots && D.Slots[Node].Image && Nodes.IsValidIndex(Node))
			{
				Recolour(Nodes[Node], D.AttachColours[Kk][0], D.AttachColours[Kk][1], K.AttachmentWindow);
			}
		}
	}
	if (!(D.Flags & 0x10))
	{
		Accessories(D, Nodes, C);
	}
	for (const FNMAkiVpw2GroupPass& P : K.Legs)
	{
		const int32 Rs = (P.RowstartFlag && (D.Flags & P.RowstartFlag)) ? Ru.FeetOverTrunksRow : 0;
		const TArray<FNMAkiDecalEntry>* G = D.Groups.Find(P.Group);
		const TArray<int32>* L = List(P.List);
		if (G && L)
		{
			Group(Nodes, *G, *L, P.Window, Rs, C);
		}
	}
	if (D.Flags & 0x40)
	{
		for (const int32 Node : Ru.MirrorNodes)
		{
			if (Nodes.IsValidIndex(Node))
			{
				Mirror(Nodes[Node], C);
			}
		}
	}
	TArray<FNMAkiDecalEntry> Ent;
	for (int32 I = 0; I < FMath::Min(GI.Num(), Base.Num()); ++I)
	{
		FNMAkiDecalEntry E = GI[I];
		if (Kind(Base[I]) != K.BlittableKind)
		{
			E.Id = 0;
		}
		Ent.Add(E);
	}
	if (const TArray<int32>* EL = List(K.Entrance.List))
	{
		Group(Nodes, Ent, *EL, K.Entrance.Window, 0, C);
	}
}

void FNMAkiVpw2Builder::Face(FNMAkiVpw2Build& D, TArray<FNMAkiNode>& Nodes, FCtx& C) const
{
	// func_8001B5B4
	const FNMAkiVpw2Compose& K = V.Compose;
	const FNMAkiVpw2Rules& Ru = V.Rules;
	if (D.Flags & 1)
	{
		MaskColours(D, Nodes, C);
		return;
	}
	if (D.Flags & K.HeadSuitFlag)
	{
		const TArray<FNMAkiDecalEntry>* G = D.Groups.Find(K.HeadSuitGroup);
		if (G && G->IsValidIndex(K.HeadSuitEntry))
		{
			for (const int32 S : K.HeadSuitSlots)
			{
				if (Nodes.IsValidIndex(S))
				{
					Recolour(Nodes[S], (*G)[K.HeadSuitEntry].ColourA, (*G)[K.HeadSuitEntry].ColourB, K.HeadSuitWindow);
				}
			}
		}
	}
	TMap<FName, int32> Types;
	for (const FName Key : {NFacepaint, NFaceAccessory})
	{
		const FIntPoint* P = D.FaceDecals.Find(Key);
		const int32 Idx = S16((P ? P->X : 0) - Ru.FaceDecalBase);
		Types.Add(Key, Idx >= 0 && Idx < V.FaceDecals.Num() ? V.FaceDecals[Idx].Type : -1);
	}
	for (const FNMAkiVpw2FacePass& Sp : K.Face)
	{
		const FIntPoint* P = D.FaceDecals.Find(Sp.Decal);
		const int32 Img = P ? P->X : 0, Pal = P ? P->Y : 0;
		if (Sp.bUnderHair || Sp.bOverHair)
		{
			const int32* Ty = Types.Find(Sp.Decal);
			if (!Ty || *Ty < 0)
			{
				if (Img && Pal)
				{
					C.Fail(FString::Printf(TEXT("face decal %04X"), Img & 0xFFFF));
				}
				continue;
			}
			const bool bOver = (*Ty & Ru.FaceDecalOverHairType) != 0;
			if (bOver != Sp.bOverHair)
			{
				continue;
			}
		}
		int32 Y = 0;
		if (Sp.Y == TEXT("FacialHairY"))
		{
			Y = D.FacialHairY + Sp.YAdd;
		}
		else if (Sp.Y == TEXT("FacepaintY"))
		{
			Y = D.FacepaintY + Sp.YAdd;
		}
		else if (Sp.Y == TEXT("AccessoryY"))
		{
			Y = D.AccessoryY + Sp.YAdd;
		}
		if (Nodes.IsValidIndex(Sp.Slot))
		{
			Blit(Nodes[Sp.Slot], Img, Pal, Sp.Window, Sp.Count, Y & 0xFF, 0, C);
		}
	}
}

void FNMAkiVpw2Builder::MaskColours(FNMAkiVpw2Build& D, TArray<FNMAkiNode>& Nodes, FCtx& C) const
{
	// func_8001BA40 and func_8001B93C
	const FNMAkiVpw2Rules& Ru = V.Rules;
	const TArray<int32>* ML = List(NMaskColour);
	if (!ML)
	{
		return;
	}
	TArray<FNMAkiNode*> Targets;
	for (const int32 Node : *ML)
	{
		if (Nodes.IsValidIndex(Node) && Nodes[Node].bHasPalette)
		{
			Targets.Add(&Nodes[Node]);
		}
	}
	const bool bBlack = (D.Flags & 0x800) != 0;
	const int32 Rows[2][3] = {{Ru.MaskHairPalette, 1, D.HairColour}, {Ru.MaskTonePalette, 0, D.Tone}};
	for (const auto& Rw : Rows)
	{
		const TArray<uint8>* F = File(Rw[0], C);
		if (!F)
		{
			continue;
		}
		for (FNMAkiNode* N : Targets)
		{
			if (bBlack)
			{
				TArray<int32> Ones;
				Ones.Init(1, 16);
				Write(*N, 0, Ones);
			}
			else
			{
				const int32 At = S8(Rw[2]) * 16;
				TArray<int32> Words;
				for (int32 I = 0; I < 16; ++I)
				{
					Words.Add(At + I >= 0 && At + I < NumWords(*F) ? int32(Word(*F, At + I)) : -1);
				}
				Write(*N, Rw[1] * 16, Words);
			}
		}
	}
	for (int32 I = 0; I < 4; ++I)
	{
		for (FNMAkiNode* N : Targets)
		{
			RampRow(*N, D.MaskColours[I], Ru.MaskColourRowsFrom + I, C);
		}
	}
}

bool FNMAkiVpw2Builder::Compose(const FNMAkiVpw2Build& B, TArray<FNMAkiNode>& Nodes, FString* Error) const
{
	// B is not changed: the texture step clears two tattoo entries in its own copy.
	FCtx C;
	const FNMAkiVpw2Compose& K = V.Compose;
	FNMAkiVpw2Build D = B;
	Nodes.Reset();
	Nodes.SetNum(FNMAkiVpw2Build::NumSlots);
	const bool bBlack = (D.Flags & 0x800) != 0;
	for (int32 Kk = 1; Kk < 20; ++Kk)
	{
		const FNMAkiSlot* S = T.Slots.Find(Kk);
		if (!S || S->Pass0 < 0)
		{
			continue;
		}
		FNMAkiNode& N = Nodes[Kk];
		Load(N, D.Slots[Kk].Image, D.Slots[Kk].Palette, C);
		if (!N.bHasPalette)
		{
			continue;
		}
		if (bBlack)
		{
			TArray<int32> Ones;
			Ones.Init(1, 16);
			Write(N, 0, Ones);
		}
		else if (D.Tone > 0 && Kk != K.Pass0NoToneSlot)
		{
			TArray<int32> Words;
			for (int32 I = 0; I < 16; ++I)
			{
				const int32 Src = D.Tone * 16 + I;
				Words.Add(N.bValid[Src] ? int32(N.Pal[Src]) : -1);
			}
			Write(N, 0, Words);
		}
	}
	for (int32 Kk = 0; Kk < 3; ++Kk)
	{
		const FNMAkiBuild::FSlot& S = D.Slots[FNMAkiVpw2Build::FirstAttachmentSlot + Kk];
		if (S.Image)
		{
			Load(Nodes[FNMAkiVpw2Build::FirstAttachmentSlot + Kk], S.Image, S.Palette, C);
		}
	}
	Attire(D, Nodes, C);
	for (const FNMAkiVpw2Pass1& P : K.Pass1)
	{
		if (P.Slot < 0 || P.Slot >= FNMAkiVpw2Build::NumSlots)
		{
			continue;
		}
		const FNMAkiBuild::FSlot& S = D.Slots[P.Slot];
		if (P.bAlways || S.Palette)
		{
			Load(Nodes[P.Slot], S.Image, S.Palette, C);
		}
	}
	Face(D, Nodes, C);
	if (C.bBad && Error)
	{
		*Error = C.Why;
	}
	return !C.bBad;
}

void FNMAkiVpw2Builder::Bleed(TArray<FNMAkiNode>& Nodes, int32 Colour) const
{
	// func_80014594 (blood) or func_80014658 (mist)
	FCtx C;
	const FNMAkiVpw2Blood& Bl = V.Blood;
	const int32 Cc = Colour < 0 ? Bl.Colour : Colour;
	for (const FNMAkiVpw2BloodPart& P : Bl.Parts)
	{
		if (!Nodes.IsValidIndex(P.Slot))
		{
			continue;
		}
		FNMAkiNode& N = Nodes[P.Slot];
		FName Key = P.Mask;
		if (!P.WideMask.IsNone() && N.bHasImage && N.Image[0] == 0x3F)
		{
			Key = P.WideMask;
		}
		if (const FNMAkiVpw2Words* M = Bl.Masks.Find(Key))
		{
			Paint(N, M->Words, Cc, C);
		}
	}
}

TArray<uint8> FNMAkiVpw2Builder::BloodMask(const FNMAkiNode& Node, int32 Slot) const
{
	TArray<uint8> Out;
	const FNMAkiVpw2BloodPart* Part = V.Blood.Parts.FindByPredicate([Slot](const FNMAkiVpw2BloodPart& P) { return P.Slot == Slot; });
	if (!Part || !Node.bHasImage || !Node.bHasPalette || Node.Image.Num() < 8)
	{
		return Out;
	}
	FNMAkiNode N = Node;
	TArray<FNMAkiNode> One;
	One.SetNum(FMath::Max(Slot + 1, FNMAkiVpw2Build::NumSlots));
	One[Slot] = MoveTemp(N);
	Bleed(One, V.Blood.Colour);
	const FNMAkiNode& P = One[Slot];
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

TArray<uint16> FNMAkiVpw2Builder::FaceStateColours() const
{
	TArray<uint16> Out;
	for (int32 S = 0; S < 8; ++S)
	{
		Out.Add(uint16(S < 7 ? (V.Blood.MistColours.IsValidIndex(S) ? V.Blood.MistColours[S] : V.Blood.Colour) : V.Blood.Colour));
	}
	return Out;
}
