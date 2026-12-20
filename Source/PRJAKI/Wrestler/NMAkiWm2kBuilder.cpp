#include "Wrestler/NMAkiWm2kBuilder.h"

#include "Wrestler/NMAkiLibrary.h"

namespace
{
	int32 S8(int32 V) { return int32(int8(uint8(V))); }
	int32 S16(int32 V) { return int32(int16(uint16(V))); }
	uint16 Word(const TArray<uint8>& D, int32 I) { return uint16((D[2 * I] << 8) | D[2 * I + 1]); }

	const int32 CostumeToRecord[36] = {0x09, 0x0A, 0x0B, 0x0C, 0x0F, 0x12, 0x15, 0x18, 0x00, 0x01, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x1B, 0x1C,
		0x1D, 0x24, 0x25, 0x27, 0x28, 0x1E, 0x1F, 0x21, 0x22, 0x2A, 0x2B, 0x2D, 0x2E, 0x30, 0x31, 0x32, 0x33, 0x36};
	const int32 PackOrder[38][2] = {{0x00, 3}, {0x01, 3}, {0x02, 1}, {0x03, 7}, {0x04, 5}, {0x05, 5}, {0x06, 6}, {0x07, 5}, {0x08, 5}, {0x1B, 3},
		{0x1C, 5}, {0x1D, 5}, {0x1E, 3}, {0x1F, 5}, {0x21, 3}, {0x22, 5}, {0x24, 5}, {0x25, 0}, {0x27, 3}, {0x28, 5}, {0x2A, 5}, {0x2B, 5},
		{0x2D, 5}, {0x2E, 5}, {0x30, 5}, {0x31, 5}, {0x32, 5}, {0x33, 5}, {0x34, 5}, {0x35, 5}, {0x0A, 3}, {0x0B, 0}, {0x09, 3}, {0x0F, 4},
		{0x0C, 7}, {0x12, 7}, {0x15, 5}, {0x18, 5}};
	constexpr int32 PackedSize = 21;

	struct FBits
	{
		uint8* Buf;
		int32 Cap;
		int32 Bit = 0;
		int32 Byte = 0;
		void Put(uint32 V, int32 N)
		{
			if (N == 0)
			{
				return;
			}
			const int32 T0 = (Bit + N + 7) >> 3;
			if (Cap < Byte + T0)
			{
				return;
			}
			uint32 A = V << Bit;
			for (int32 I = 0; I < T0; ++I)
			{
				Buf[Byte + I] |= uint8(A & 0xFF);
				A >>= 8;
			}
			Byte += (Bit + N) >> 3;
			Bit = (Bit + N) & 7;
		}
		uint32 Get(int32 N)
		{
			if (N == 0)
			{
				return 0;
			}
			const int32 T1 = (Bit + N + 7) >> 3;
			uint32 V = 0;
			for (int32 I = 0; I < T1; ++I)
			{
				V |= uint32(Buf[Byte + I]) << ((I * 8) & 31);
			}
			V = (V >> Bit) & ~(0xFFFFFFFFu << N);
			Byte += (Bit + N) >> 3;
			Bit = (Bit + N) & 7;
			return V;
		}
	};

	const TArray<int32> NoIds;
	const TArray<int32>& Ids(const FNMAkiIdRow& R) { return R.bValid ? R.Ids : NoIds; }
	int32 At(const TArray<int32>& A, int32 I) { return A.IsValidIndex(I) ? A[I] : 0; }
}

TArray<uint8> FNMAkiWm2kBuild::ToDescriptor(const FNMAkiTables& T) const
{
	TArray<uint8> D;
	D.SetNumZeroed(0x258);
	auto Put16 = [&D](int32 O, int32 V)
	{
		D[O] = uint8((V >> 8) & 0xFF);
		D[O + 1] = uint8(V & 0xFF);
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
	for (const TPair<FName, int32>& H : T.Wm2k.HeadDecals)
	{
		const FIntPoint* P = Head.Find(H.Key);
		Put16(H.Value, P ? P->X : 0);
		Put16(H.Value + 2, P ? P->Y : 0);
	}
	D[0x244] = uint8(Flags >> 24);
	D[0x245] = uint8(Flags >> 16);
	D[0x246] = uint8(Flags >> 8);
	D[0x247] = uint8(Flags);
	D[0x248] = ExtraColours[0];
	D[0x249] = ExtraColours[1];
	for (int32 I = 0; I < 3; ++I)
	{
		Put16(0x24A + 2 * I, ExtraCodes[I]);
	}
	Put16(0x250, ExtraCentre);
	D[0x252] = FacialHairY;
	D[0x253] = PaintY;
	D[0x254] = HeadgearY;
	D[0x255] = Tone;
	D[0x256] = HairColour;
	return D;
}

int32 FNMAkiWm2kBuild::ExtraParent(const FNMAkiWm2kTables& W, int32 K) const
{
	if (K < 22 || K > 24)
	{
		return 0;
	}
	const int32 V = At(W.ExtraJoints, (ExtraCodes[K - 22] & 0xFFFF) & 0xF);
	return V == 2 ? 1 : V;
}

FNMAkiWm2kBuilder::FNMAkiWm2kBuilder(const UNMAkiLibrary& InLibrary)
	: Library(InLibrary), T(InLibrary.Tables), W(InLibrary.Tables.Wm2k)
{
	if (const TArray<uint8>* R = Library.File(T.Colour.RampFile))
	{
		for (int32 I = 0; 2 * I + 1 < R->Num(); ++I)
		{
			Ramp.Add(Word(*R, I));
		}
	}
}

const TArray<int32>& FNMAkiWm2kBuilder::List(const TCHAR* Name) const
{
	const FNMAkiIds* L = T.Lists.Find(FName(Name));
	return L ? L->Ids : NoIds;
}

int32 FNMAkiWm2kBuilder::Kind(int32 Node) const
{
	const FNMAkiSlot* S = T.Slots.Find(Node);
	return S ? S->Kind : 0;
}

TArray<uint8> FNMAkiWm2kBuilder::BuilderRecord(const uint8* Costume, int32 Size, bool bRing) const
{
	uint8 Laid[0x40] = {};
	for (int32 I = 0; I < 36; ++I)
	{
		Laid[CostumeToRecord[I]] = I < Size ? Costume[I] : 0;
	}
	uint8 Packed[PackedSize + 4] = {};
	FBits P{Packed, PackedSize};
	for (const auto& F : PackOrder)
	{
		P.Put(uint32(S8(Laid[F[0]])), F[1]);
	}
	TArray<uint8> Rec;
	Rec.SetNumZeroed(0x40);
	FBits U{Packed, PackedSize};
	for (const auto& F : PackOrder)
	{
		Rec[F[0]] = uint8(U.Get(F[1]) & 0xFF);
	}
	if (bRing)
	{
		Rec[0x33] = 0;
	}
	return Rec;
}

bool FNMAkiWm2kBuilder::Build(const uint8* Costume, int32 Size, bool bRing, FNMAkiWm2kBuild& Out, FString* Error) const
{
	Out = FNMAkiWm2kBuild();
	FString Err;
	if (!Costume || Size < 36)
	{
		Err = TEXT("a record shorter than 36 bytes");
	}
	else
	{
		for (const FNMAkiGroupLayout& G : T.Groups)
		{
			Out.Groups.Add(G.Group).SetNum(List(*G.List.ToString()).Num());
		}
		for (const TPair<FName, int32>& H : W.HeadDecals)
		{
			Out.Head.Add(H.Key, FIntPoint(0, 0));
		}
		TArray<uint8> R = BuilderRecord(Costume, Size, bRing);
		const bool bOk = S8(R[0x09]) < W.Rule(TEXT("WomenHeadShape"), 5) ? BuildMain(Out, R.GetData(), Err) : BuildWoman(Out, R.GetData(), Err);
		if (bOk)
		{
			return true;
		}
	}
	if (Error)
	{
		*Error = Err;
	}
	return false;
}

static void SetModels(FNMAkiWm2kBuild& B, const TArray<int32>& Ids, const TArray<int32>& Nodes)
{
	for (int32 I = 0; I < Ids.Num() && I < Nodes.Num(); ++I)
	{
		if (Ids[I] && Nodes[I] >= 0 && Nodes[I] < FNMAkiWm2kBuild::NumSlots)
		{
			B.Slots[Nodes[I]].Model = Ids[I];
		}
	}
}

static void SetDecals(FNMAkiWm2kBuild& B, FName Group, const TArray<int32>& Ids, uint8 A, uint8 Bc)
{
	TArray<FNMAkiDecalEntry>* E = B.Groups.Find(Group);
	if (!E)
	{
		return;
	}
	for (int32 I = 0; I < Ids.Num() && I < E->Num(); ++I)
	{
		if (Ids[I])
		{
			(*E)[I].Id = Ids[I];
			(*E)[I].ColourA = A;
			(*E)[I].ColourB = Bc;
		}
	}
}

bool FNMAkiWm2kBuilder::Extras(FNMAkiWm2kBuild& B, int32 X, int32 BodyRow, FString& Err) const
{
	const FNMAkiWm2kExtras* Ex = X > 0 && W.Extras.IsValidIndex(X) && W.Extras[X].bValid ? &W.Extras[X] : nullptr;
	if (!Ex || !Ex->Models.IsValidIndex(BodyRow) || !Ex->Models[BodyRow].bValid)
	{
		Err = FString::Printf(TEXT("extras set %d body %d"), X, BodyRow);
		return false;
	}
	const TArray<int32>& Mp = Ex->Models[BodyRow].Ids;
	B.ExtraCentre = At(Mp, 3) & 0xFFFF;
	for (int32 I = 0; I < 3; ++I)
	{
		const int32 V = At(Ex->Images, At(W.ExtraPickCode, I));
		if (V)
		{
			B.ExtraCodes[I] = V;
			const int32 Pal = At(Ex->Images, At(W.ExtraPickPalette, I)) & 0xFFFF;
			B.Slots[22 + I].Model = At(Mp, I) & 0xFFFF;
			B.Slots[22 + I].Image = (Pal + 1) & 0xFFFF;
			B.Slots[22 + I].Palette = Pal;
		}
	}
	return true;
}

bool FNMAkiWm2kBuilder::BuildMain(FNMAkiWm2kBuild& B, uint8* R, FString& Err) const
{
	const TArray<int32>& Base = List(TEXT("Base"));
	static const FName NRing(TEXT("RingAttire")), NUpper(TEXT("UpperAttire")), NEnt(TEXT("EntranceAttire")), NTattoo(TEXT("Tattoo")),
		NGloves(TEXT("Gloves")), NWrist(TEXT("Wristband")), NBoots(TEXT("Boots"));
	if (S8(R[0x0B]))
	{
		B.Flags |= 1;
	}
	B.Tone = R[0x01];
	if (!(S8(B.Tone) < W.Limit(TEXT("SkinTone"), 5)))
	{
		B.Tone = 0;
	}
	B.HairColour = R[0x0A];
	if (!(S8(B.HairColour) < W.Limit(TEXT("HairColour"), 7)))
	{
		B.HairColour = 0;
	}
	int32 Bs = S8(R[0x00]);
	Bs = Bs < W.Limit(TEXT("BodySize"), 8) ? Bs : 0;
	int32 Ring = S8(R[0x03]);
	Ring = Ring < W.Limit(TEXT("RingAttire")) ? Ring : 0;
	if (Bs < 0 || Ring < 0 || !W.BodySizes.IsValidIndex(Bs) || !W.RingAttire.IsValidIndex(Ring))
	{
		Err = FString::Printf(TEXT("body size %d ring attire %d"), Bs, Ring);
		return false;
	}
	const FNMAkiWm2kGarment& Rg = W.RingAttire[Ring];
	const TArray<int32>& Rd = Ids(Rg.Decals);
	const bool bShirtless = !(At(Rd, 1) || At(Rd, 2));
	int32 Upper = S8(R[0x06]);
	Upper = Upper < (bShirtless ? (Rg.ExtraWord == 0 ? W.Limit(TEXT("UpperAttire")) : 0) : 0) ? Upper : 0;
	int32 Ent = S8(R[0x33]);
	const int32 EntLimit = bShirtless ? (Rg.ExtraWord == 0 ? W.Limit(TEXT("EntranceAttire")) : W.Limit(TEXT("EntranceAttireShort")))
		: W.Limit(TEXT("EntranceAttireShort"));
	Ent = Ent < EntLimit ? Ent : 0;
	int32 Paint = S8(R[0x18]);
	Paint = Paint < W.Limit(TEXT("FacePaint")) ? Paint : 0;
	if (Upper < 0 || Ent < 0 || Paint < 0 || !W.UpperAttire.IsValidIndex(Upper) || !W.EntranceAttire.IsValidIndex(Ent))
	{
		Err = FString::Printf(TEXT("upper %d entrance %d paint %d"), Upper, Ent, Paint);
		return false;
	}
	const FNMAkiWm2kBodySize& Body = W.BodySizes[Bs];
	SetModels(B, Body.Models, Base);
	for (int32 I = 0; I < Base.Num() && I < Body.Palettes.Num(); ++I)
	{
		const int32 P = Body.Palettes[I];
		if (P)
		{
			FNMAkiWm2kBuild::FSlot& S = B.Slots[Base[I]];
			S.Palette = P & 0xFFFF;
			S.Image = (P + 1) & 0xFFFF;
			S.ColourA = R[0x01];
			S.ColourB = R[0x02];
		}
	}
	if (Rg.Models.IsValidIndex(Bs))
	{
		SetModels(B, Ids(Rg.Models[Bs]), Base);
	}
	SetDecals(B, NRing, Rd, R[0x04], R[0x05]);
	if (Rg.Extras && !Extras(B, Rg.Extras, Bs & 0xFF, Err))
	{
		return false;
	}
	B.ExtraColours[0] = R[0x04];
	B.ExtraColours[1] = R[0x05];
	if (Rg.bFlag10)
	{
		B.Flags |= 0x10;
	}
	if (Ent)
	{
		const FNMAkiWm2kGarment& E = W.EntranceAttire[Ent];
		if (E.bHasModels && E.Models.IsValidIndex(Bs))
		{
			SetModels(B, Ids(E.Models[Bs]), Base);
		}
		if (E.Decals.bValid)
		{
			SetDecals(B, NEnt, E.Decals.Ids, R[0x34], R[0x35]);
			TArray<FNMAkiDecalEntry>& EG = B.Groups.FindChecked(NEnt);
			if (EG.Num() && EG[0].Id)
			{
				B.Groups.FindChecked(NRing)[0] = EG[0];
			}
			if (Rg.ExtraWord == 0)
			{
				if (E.Extras && !Extras(B, E.Extras, Bs & 0xFF, Err))
				{
					return false;
				}
				B.ExtraColours[0] = R[0x34];
				B.ExtraColours[1] = R[0x35];
				const int32 Lo = At(W.ExtraModelRange, 0), Span = At(W.ExtraModelRange, 1);
				const int32 Hair = S8(R[0x0F]);
				const int32 HRow = Hair >= 0 && Hair < W.Limit(TEXT("Hair")) ? At(W.HairHeadRow, Hair) : -1;
				for (int32 K = 22; K < 25; ++K)
				{
					const int32 M = B.Slots[K].Model & 0xFFFF;
					if (M - Lo >= 0 && M - Lo < Span)
					{
						if (HRow < 0 || !W.ExtraModelOffsets.IsValidIndex(S8(HRow)))
						{
							Err = FString::Printf(TEXT("hair %d"), R[0x0F]);
							return false;
						}
						B.Slots[K].Model = (M + W.ExtraModelOffsets[S8(HRow)]) & 0xFFFF;
					}
				}
			}
		}
		const int32 Hg = E.Headgear;
		if (Hg)
		{
			if (At(W.PaintTypes, Paint) == 0 && Ent == W.Rule(TEXT("HeadgearPaintWhenNoPaint"), 2))
			{
				Paint = Hg;
			}
			else
			{
				B.Head.FindOrAdd(TEXT("Headgear")) = FIntPoint(Hg + W.Rule(TEXT("PaintImage")), W.Rule(TEXT("PaintPalette")));
				const int32 Face = R[0x0C];
				if ((Paint & 0xFFFF) < W.Limit(TEXT("FacePaint")) && Face < W.Limit(TEXT("Faces")))
				{
					if (!W.PaintY.IsValidIndex(Hg))
					{
						Err = FString::Printf(TEXT("headgear %d"), Hg);
						return false;
					}
					const int32 Y = W.PaintY[Hg];
					if (Y >= 0)
					{
						B.HeadgearY = uint8((At(W.FacePaintY, Face) - Y) & 0xFF);
					}
				}
			}
		}
		if (Ent == W.Rule(TEXT("MirrorArmsEntrance"), 0x12))
		{
			B.Flags |= 0x40;
		}
	}
	const bool bEntModels = Ent && W.EntranceAttire[Ent].bHasModels;
	if (Upper && !bEntModels)
	{
		const FNMAkiWm2kGarment& U = W.UpperAttire[Upper];
		if (U.Models.IsValidIndex(Bs))
		{
			SetModels(B, Ids(U.Models[Bs]), Base);
		}
		SetDecals(B, NUpper, Ids(U.Decals), R[0x07], R[0x08]);
		if (Rg.ExtraWord == 0)
		{
			if (U.Extras && !Extras(B, U.Extras, Bs & 0xFF, Err))
			{
				return false;
			}
			B.ExtraColours[0] = R[0x07];
			B.ExtraColours[1] = R[0x08];
		}
		if (U.bFlag10)
		{
			B.Flags |= 0x10;
		}
	}
	auto Id2 = [&B](FName G) { const TArray<FNMAkiDecalEntry>& E = B.Groups.FindChecked(G); return E.IsValidIndex(2) ? E[2].Id : 0; };
	const int32 Chest = Id2(NEnt) ? Id2(NEnt) : Id2(NUpper) ? Id2(NUpper) : Id2(NRing);
	if (Chest)
	{
		const TArray<uint8>* Img = Library.File((Chest + 1) & 0xFFFF);
		if (!Img || Img->Num() < 1)
		{
			Err = FString::Printf(TEXT("file %04X (the chest rule reads its header)"), (Chest + 1) & 0xFFFF);
			return false;
		}
		if ((*Img)[0] == W.Rule(TEXT("Chest64Byte"), 0x3F))
		{
			if ((At(Body.Models, 2) & 0xFFFF) == (B.Slots[At(Base, 2)].Model & 0xFFFF))
			{
				SetModels(B, Body.AltModels, Base);
			}
			B.bChest64 = true;
		}
	}
	const int32 G = S8(R[0x1B]);
	if (G < W.Limit(TEXT("Gloves")))
	{
		if (!W.Gloves.IsValidIndex(G))
		{
			Err = FString::Printf(TEXT("gloves %d"), G);
			return false;
		}
		if (W.Gloves[G].Models.IsValidIndex(Bs))
		{
			SetModels(B, Ids(W.Gloves[G].Models[Bs]), List(TEXT("Gloves")));
		}
		SetDecals(B, NGloves, Ids(W.Gloves[G].Decals), R[0x1C], R[0x1D]);
	}
	const struct { int32 Off; const TCHAR* Group; } Elbows[2] = {{0x1E, TEXT("ElbowPadL")}, {0x21, TEXT("ElbowPadR")}};
	for (const auto& El : Elbows)
	{
		const int32 E = S8(R[El.Off]);
		if (E < W.Limit(TEXT("ElbowPads")) && W.ElbowPads.IsValidIndex(E))
		{
			SetDecals(B, FName(El.Group), Ids(W.ElbowPads[E]), R[El.Off + 1], R[El.Off + 2]);
		}
	}
	const int32 Tat = S8(R[0x24]);
	if (Tat < W.Limit(TEXT("Tattoos")) && W.Tattoos.IsValidIndex(Tat) && W.Tattoos[Tat].bValid)
	{
		R[0x25] = uint8(At(W.TattooColour, S8(B.Tone)) & 0xFF);
		SetDecals(B, NTattoo, W.Tattoos[Tat].Decals, R[0x25], R[0x26]);
		if (B.bChest64)
		{
			B.Groups.FindChecked(NTattoo)[2].Id = W.Tattoos[Tat].Chest64;
		}
		R[0x25] = 0;
	}
	const int32 Wr = S8(R[0x27]);
	if (Wr < W.Limit(TEXT("Wristbands")) && W.Wristbands.IsValidIndex(Wr))
	{
		SetDecals(B, NWrist, Ids(W.Wristbands[Wr]), R[0x28], R[0x29]);
	}
	const struct { int32 Off; const TCHAR* Group; } Knees[2] = {{0x2A, TEXT("KneePadL")}, {0x2D, TEXT("KneePadR")}};
	for (const auto& Kn : Knees)
	{
		const int32 K = S8(R[Kn.Off]);
		if (K < W.Limit(TEXT("KneePads")) && W.KneePads.IsValidIndex(K))
		{
			SetDecals(B, FName(Kn.Group), Ids(W.KneePads[K]), R[Kn.Off + 1], R[Kn.Off + 2]);
		}
	}
	const int32 Bo = S8(R[0x30]);
	if (Bo < W.Limit(TEXT("Boots")))
	{
		if (!W.Boots.IsValidIndex(Bo))
		{
			Err = FString::Printf(TEXT("boots %d"), Bo);
			return false;
		}
		SetModels(B, Ids(W.Boots[Bo].Models), List(TEXT("Boots")));
		SetDecals(B, NBoots, Ids(W.Boots[Bo].Decals), R[0x31], R[0x32]);
		if (Rg.bFlag8)
		{
			B.Flags |= 8;
		}
		else
		{
			if (!Rg.Models.IsValidIndex(Bs) || !Rg.Models[Bs].bValid)
			{
				Err = FString::Printf(TEXT("ring attire %d body %d has no models"), Ring, Bs);
				return false;
			}
			const TArray<int32>& Lst = Rg.Models[Bs].Ids;
			TArray<FNMAkiDecalEntry>& BG = B.Groups.FindChecked(NBoots);
			if (At(Lst, 3) && BG.IsValidIndex(0))
			{
				BG[0].Id = 0;
			}
			if (At(Lst, 10) && BG.IsValidIndex(2))
			{
				BG[2].Id = 0;
			}
		}
	}
	const int32 Hc = Body.HeadClass;
	const int32 Shape = S8(R[0x09]);
	const int32 HairN = W.Limit(TEXT("Hair"), 16);
	auto HeadOf = [this, Hc](int32 Row, int32 Sh) -> const FNMAkiIdRow*
	{
		const TArray<int32>& D = W.Heads.Dims;
		if (D.Num() != 3 || Row < 0 || Row >= D[0] || Hc < 0 || Hc >= D[1] || Sh < 0 || Sh >= D[2])
		{
			return nullptr;
		}
		const int32 I = (Row * D[1] + Hc) * D[2] + Sh;
		return W.Heads.Cells.IsValidIndex(I) && W.Heads.Cells[I].bValid ? &W.Heads.Cells[I] : nullptr;
	};
	const FNMAkiIdRow* Hd = nullptr;
	int32 Hair = S8(R[0x0F]);
	if (Shape < W.Limit(TEXT("HeadShapes"), 5))
	{
		if (Hair < 0 || Hair >= HairN)
		{
			Err = FString::Printf(TEXT("hair %d"), Hair);
			return false;
		}
		const int32 Row = At(W.HairHeadRow, Hair);
		Hd = Row < 0x10 ? HeadOf(Row, Shape) : HeadOf(0, 0);
	}
	else
	{
		Hd = HeadOf(0, 0);
	}
	if (!Hd || Hd->Ids.Num() < 3)
	{
		Err = FString::Printf(TEXT("head shape %d"), Shape);
		return false;
	}
	B.Slots[20].Model = Hd->Ids[2] & 0xFFFF;
	B.Slots[4].Model = Hd->Ids[1] & 0xFFFF;
	B.Slots[5].Model = Hd->Ids[0] & 0xFFFF;
	auto Hood = [this, &B]()
	{
		auto H = [this](const TCHAR* N) { const int32* V = W.Hood.Find(FName(N)); return V ? *V : 0; };
		B.Slots[4].Palette = H(TEXT("NeckPalette"));
		B.Slots[4].Image = H(TEXT("NeckImage"));
		B.Slots[5].Palette = H(TEXT("HeadPalette"));
		B.Slots[5].Image = H(TEXT("HeadImage"));
		B.Flags |= 0x20;
	};
	auto Map = [](const TMap<FName, int32>& M, const TCHAR* N) { const int32* V = M.Find(FName(N)); return V ? *V : 0; };
	const int32 HoodEnt = W.Rule(TEXT("HoodEntrance"), 0xC);
	if (B.Flags & 1)
	{
		B.Flags |= 2;
		if (Ent == HoodEnt)
		{
			B.Slots[20].Model = Map(W.MaskedHood, TEXT("FaceModel"));
			B.Slots[20].Palette = Map(W.MaskedHood, TEXT("FacePalette"));
			B.Slots[20].Image = Map(W.MaskedHood, TEXT("FaceImage"));
			B.Slots[4].Model = Map(W.Hood, TEXT("NeckModel"));
			B.Slots[5].Model = Map(W.Hood, TEXT("HeadModel"));
			Hood();
		}
		else
		{
			const TMap<FName, int32>& M = W.MaskedHead;
			B.Slots[20].Model = Map(M, TEXT("FaceModel"));
			B.Slots[4].Model = Map(M, TEXT("NeckModel"));
			B.Slots[5].Model = Map(M, TEXT("HeadModel"));
			B.Slots[20].Palette = Map(M, TEXT("FacePalette"));
			B.Slots[20].Image = Map(M, TEXT("FaceImage"));
			B.Slots[4].Palette = Map(M, TEXT("NeckPalette"));
			B.Slots[4].Image = Map(M, TEXT("NeckImage"));
			B.Slots[5].Palette = Map(M, TEXT("HeadPalette"));
			B.Slots[5].Image = Map(M, TEXT("HeadImage"));
		}
		return true;
	}
	const int32 Tone = S8(B.Tone);
	const int32 HCol = S8(B.HairColour);
	const int32 HC = FMath::Max(W.HairColours, 1);
	B.Slots[21].Palette = B.Slots[21].Image = 0;
	B.Slots[20].Palette = At(W.FacePalettes, Tone);
	B.Slots[4].Palette = At(W.NeckPalettes, Tone);
	B.Slots[5].Palette = At(W.HeadPalettes, Tone);
	B.Slots[20].Image = W.Rule(TEXT("FaceImage"));
	const int32 Face = S8(R[0x0C]);
	if (Face < W.Limit(TEXT("Faces")))
	{
		B.Slots[20].Image = (W.Rule(TEXT("FaceImage")) + Face) & 0xFFFF;
	}
	B.Slots[4].Image = W.Rule(TEXT("NeckImage"));
	B.Slots[5].Image = W.Rule(TEXT("HeadImage"));
	FIntPoint& HHair = B.Head.FindOrAdd(TEXT("Hair"));
	FIntPoint& HNeck = B.Head.FindOrAdd(TEXT("NeckHair"));
	FIntPoint& HFront = B.Head.FindOrAdd(TEXT("FrontHair"));
	if (Hair == 0 || !(Hair < HairN))
	{
		HHair = HNeck = HFront = FIntPoint(0, 0);
	}
	else
	{
		HHair = FIntPoint(At(W.HairTextures, Hair * 3), At(W.HairPalettes, Tone * HC + HCol));
		HNeck = FIntPoint(At(W.HairTextures, Hair * 3 + 1), At(W.NeckHairPalettes, Tone * HC + HCol));
		HFront.Y = At(W.FrontHairPalettes, Tone * HC + HCol);
		const int32 V = S16(At(W.HairTextures, Hair * 3 + 2));
		if (V == 0)
		{
			HFront.X = W.Rule(TEXT("FrontHairImage"));
			const int32 Fr = S8(R[0x12]);
			if (Fr < W.Limit(TEXT("FrontHair")))
			{
				HFront.X = (W.Rule(TEXT("FrontHairImage")) + Fr) & 0xFFFF;
			}
		}
		else
		{
			HFront.X = V < 0 ? 0 : V;
		}
	}
	FIntPoint& HFacial = B.Head.FindOrAdd(TEXT("FacialHair"));
	HFacial = FIntPoint(0, At(W.FacialHairPalettes, Tone * HC + HCol));
	const int32 Fh = S8(R[0x15]);
	if (Fh > 0 && Fh < W.Limit(TEXT("FacialHair")))
	{
		HFacial.X = (Fh + W.Rule(TEXT("FacialHairImage"))) & 0xFFFF;
		if (R[0x0C] < W.Limit(TEXT("Faces")) && R[0x15] < W.Limit(TEXT("FacialHair")))
		{
			B.FacialHairY = uint8((At(W.FaceFacialHairY, S8(R[0x0C])) - At(W.FacialHairY, S8(R[0x15]))) & 0xFF);
		}
	}
	const int32 M = S16(Paint);
	if (M > 0)
	{
		FIntPoint& HPaint = B.Head.FindOrAdd(TEXT("FacePaint"));
		FIntPoint& HPHead = B.Head.FindOrAdd(TEXT("FacePaintHead"));
		FIntPoint& HPNeck = B.Head.FindOrAdd(TEXT("FacePaintNeck"));
		HPaint.X = (Paint + W.Rule(TEXT("PaintImage"))) & 0xFFFF;
		const int32 Y = At(W.PaintY, M);
		if (Y >= 0)
		{
			const int32* N = W.PaintNeckImages.Find(M);
			HPNeck.X = N ? *N : 0;
			HPHead.X = 0;
		}
		else
		{
			HPHead.X = At(W.PaintHeadNeck, (-1 - Y) * 2);
			HPNeck.X = At(W.PaintHeadNeck, (-1 - Y) * 2 + 1);
		}
		if (At(W.PaintY, M) != -1 && At(W.HairKeepsPaintHead, Hair) == 0)
		{
			HPHead.X = 0;
		}
		if (At(W.PaintTypes, M) == 1)
		{
			B.Head.FindOrAdd(TEXT("Headgear")).X = 0;
		}
		const int32 Pp = W.Rule(TEXT("PaintPalette"));
		HPaint.Y = HPHead.Y = HPNeck.Y = Pp;
		if ((Paint & 0xFFFF) < W.Limit(TEXT("FacePaint")) && R[0x0C] < W.Limit(TEXT("Faces")))
		{
			const int32 Y2 = At(W.PaintY, M);
			if (Y2 >= 0)
			{
				B.PaintY = uint8((At(W.FacePaintY, S8(R[0x0C])) - Y2) & 0xFF);
			}
		}
	}
	if (Ent == HoodEnt)
	{
		B.Slots[4].Model = Map(W.Hood, TEXT("NeckModel"));
		B.Slots[5].Model = Map(W.Hood, TEXT("HeadModel"));
		Hood();
	}
	return true;
}

bool FNMAkiWm2kBuilder::BuildWoman(FNMAkiWm2kBuild& B, uint8* R, FString& Err) const
{
	const TArray<int32>& Base = List(TEXT("Base"));
	int32 Wn = S8(R[0x03]);
	Wn = Wn >= 0 && Wn < W.Limit(TEXT("Women"), 12) ? Wn : 0;
	if (!W.Women.IsValidIndex(Wn))
	{
		Err = FString::Printf(TEXT("woman %d"), Wn);
		return false;
	}
	B.Flags |= 4;
	const FNMAkiWm2kWoman& Wm = W.Women[Wn];
	SetModels(B, Wm.Models, Base);
	const int32 Pals = W.Rule(TEXT("WomenBodyPalettes"), 2);
	if (W.BodySizes.IsValidIndex(Pals))
	{
		const TArray<int32>& P = W.BodySizes[Pals].Palettes;
		for (int32 I = 0; I < Base.Num() && I < P.Num(); ++I)
		{
			if (P[I])
			{
				FNMAkiWm2kBuild::FSlot& S = B.Slots[Base[I]];
				S.Palette = P[I] & 0xFFFF;
				S.Image = (P[I] + 1) & 0xFFFF;
				S.ColourA = R[0x01];
				S.ColourB = R[0x02];
			}
		}
	}
	SetDecals(B, TEXT("RingAttire"), Ids(Wm.Decals), R[0x04], R[0x05]);
	if (Wm.Extras && !Extras(B, Wm.Extras, Pals, Err))
	{
		return false;
	}
	B.ExtraColours[0] = R[0x04];
	B.ExtraColours[1] = R[0x05];
	const TArray<int32>& H = Wm.Head;
	B.Slots[20].Model = At(H, 2);
	B.Slots[4].Model = At(H, 1);
	B.Slots[5].Model = At(H, 0);
	B.Slots[20].Palette = At(H, 5);
	B.Slots[4].Palette = At(H, 4);
	B.Slots[5].Palette = At(H, 3);
	B.Slots[20].Image = (At(H, 5) + 1) & 0xFFFF;
	B.Slots[4].Image = (At(H, 4) + 1) & 0xFFFF;
	B.Slots[5].Image = (At(H, 3) + 1) & 0xFFFF;
	const int32* KW = W.WomanKnee.Find(TEXT("Woman"));
	const int32* KI = W.WomanKnee.Find(TEXT("Image"));
	if (KW && KI && Wn == *KW)
	{
		for (const TCHAR* G : {TEXT("KneePadL"), TEXT("KneePadR")})
		{
			TArray<FNMAkiDecalEntry>& E = B.Groups.FindChecked(G);
			if (E.Num())
			{
				E[0].Id = *KI;
				E[0].ColourA = R[0x04];
				E[0].ColourB = R[0x05];
			}
		}
	}
	return true;
}

struct FNMAkiWm2kBuilder::FCompose
{
	TArray<FNMAkiNode>& Nodes;
	TArray<FNodeState> State;
	FString Err;
	explicit FCompose(TArray<FNMAkiNode>& InNodes) : Nodes(InNodes)
	{
		State.SetNum(Nodes.Num());
	}
	bool Fail(const FString& Why)
	{
		if (Err.IsEmpty())
		{
			Err = Why;
		}
		return false;
	}
};

bool FNMAkiWm2kBuilder::Load(FCompose& C, int32 K, int32 ImageId, int32 PaletteId) const
{
	FNMAkiNode& N = C.Nodes[K];
	FNodeState& S = C.State[K];
	ImageId &= 0xFFFF;
	PaletteId &= 0xFFFF;
	if (ImageId)
	{
		const TArray<uint8>* D = Library.File(ImageId);
		if (!D || D->Num() < 8)
		{
			return C.Fail(FString::Printf(TEXT("file %04X (not in the library's files)"), ImageId));
		}
		if (!N.bHasImage || N.Image.Num() < D->Num())
		{
			N.Image.Init(0, FMath::Max(D->Num(), 0x808));
		}
		FMemory::Memcpy(N.Image.GetData(), D->GetData(), D->Num());
		N.W = 1 << (*D)[6];
		N.H = 1 << (*D)[7];
		S.Len = 8 + ((*D)[2] == 1 ? N.W * N.H : N.W * N.H / 2);
		N.ImageId = ImageId;
		N.bHasImage = true;
	}
	if (PaletteId)
	{
		const TArray<uint8>* P = Library.File(PaletteId);
		if (!P)
		{
			return C.Fail(FString::Printf(TEXT("file %04X (not in the library's files)"), PaletteId));
		}
		if (!N.bHasPalette || P->Num() > 0x20)
		{
			S.Cap = FMath::Max(P->Num(), 0x20) / 2;
			FMemory::Memzero(N.Pal);
			FMemory::Memzero(N.Raw);
			FMemory::Memzero(N.bValid);
		}
		for (int32 I = 0; I < 256 && 2 * I + 1 < P->Num(); ++I)
		{
			N.Pal[I] = N.Raw[I] = Word(*P, I);
			N.bValid[I] = true;
		}
		N.PaletteId = PaletteId;
		N.bHasPalette = true;
		N.Recolour.Reset();
	}
	return true;
}

bool FNMAkiWm2kBuilder::PalBytes(FCompose& C, int32 K, int32 AtByte, const uint8* Data, int32 Num) const
{
	FNMAkiNode& N = C.Nodes[K];
	for (int32 I = 0; I < Num; ++I)
	{
		const int32 O = AtByte + I;
		const int32 E = O >> 1;
		if (E >= C.State[K].Cap || E >= 256)
		{
			return C.Fail(FString::Printf(TEXT("slot %d: a palette write past the buffer (entry %d of %d)"), K, E, C.State[K].Cap));
		}
		const int32 Cur = N.bValid[E] ? N.Pal[E] : 0;
		const int32 V = !(O & 1) ? ((Data[I] << 8) | (Cur & 0xFF)) : ((Cur & 0xFF00) | Data[I]);
		N.Pal[E] = N.Raw[E] = uint16(V);
		N.bValid[E] = true;
	}
	return true;
}

bool FNMAkiWm2kBuilder::Blit(FCompose& C, int32 K, int32 ImageId, int32 PaletteId, int32 Window, int32 Count, int32 YOff, int32 Skip) const
{
	FNMAkiNode& N = C.Nodes[K];
	ImageId &= 0xFFFF;
	PaletteId &= 0xFFFF;
	const int32 Sk = S8(Skip) >= 0 ? Skip : 0;
	if (!ImageId || !N.bHasImage || N.Image[2] != 1 || !PaletteId)
	{
		return true;
	}
	const TArray<uint8>* DP = Library.File(ImageId);
	const TArray<uint8>* PP = Library.File(PaletteId);
	if (!DP || DP->Num() < 8 || !PP)
	{
		return C.Fail(FString::Printf(TEXT("file %04X / %04X (not in the library's files)"), ImageId, PaletteId));
	}
	const TArray<uint8>& D = *DP;
	const TArray<uint8>& P = *PP;
	const int32 PWords = P.Num() / 2;
	const int32 Dw = 1 << D[6], Dh = 1 << D[7];
	if (Dw != N.W)
	{
		return true;
	}
	const int32 Nh = N.H;
	const int32 Y = S8(YOff);
	if (Nh < Y)
	{
		return true;
	}
	const int32 Sr = S8(Sk);
	int32 Rows;
	if (Sr)
	{
		Rows = S16(Nh - Sr);
		Rows = Rows >= 0 ? Rows : 0;
	}
	else
	{
		Rows = S16(Nh - FMath::Abs(Y));
		if (uint32(Dh) < uint32(Rows))
		{
			Rows = Dh;
		}
	}
	const bool bCI4 = D[2] != 1;
	const int32 Rb = bCI4 ? Dw / 2 : Dw;
	int32 Src = 8, Dst = 8;
	if (Sr)
	{
		Src += Sr * Rb;
		Dst += Sr * Dw;
	}
	else if (Y >= 0)
	{
		Dst += Y * Dw;
	}
	else
	{
		Src -= Y * Rb;
	}
	const int32 Top = (Count & 0xFF) - 1;
	auto Put = [&](int32 V, int32 AtI) -> bool
	{
		if (V > Top)
		{
			V = Top & 0xFF;
		}
		if (V >= PWords)
		{
			return C.Fail(FString::Printf(TEXT("decal %04X colour %d past its palette %04X"), ImageId, V, PaletteId));
		}
		if (Word(P, V))
		{
			if (AtI >= N.Image.Num())
			{
				return C.Fail(TEXT("a blit past the node's buffer"));
			}
			N.Image[AtI] = uint8((V + Window) & 0xFF);
		}
		return true;
	};
	for (int32 Row = 0; Row < Rows; ++Row)
	{
		for (int32 X = 0; X < Rb; ++X)
		{
			if (!D.IsValidIndex(Src))
			{
				return C.Fail(FString::Printf(TEXT("decal %04X read past its picture"), ImageId));
			}
			const uint8 Bt = D[Src];
			if (bCI4)
			{
				if (!Put(Bt >> 4, Dst) || !Put(Bt & 15, Dst + 1))
				{
					return false;
				}
				Dst += 2;
			}
			else
			{
				if (!Put(Bt, Dst))
				{
					return false;
				}
				Dst += 1;
			}
			Src += 1;
		}
	}
	int32 NBytes = ((Count & 0xFF) << 1) & 0xFF;
	if (P.Num() < NBytes)
	{
		NBytes = P.Num() & 0xFF;
	}
	const int32 W2 = (Window & 0xFF) * 2;
	NBytes = FMath::Min(NBytes, 0x200 - W2);
	if (NBytes > 0 && !PalBytes(C, K, W2, P.GetData(), NBytes))
	{
		return false;
	}
	N.Recolour.Remove(Window & 0xFF);
	return true;
}

bool FNMAkiWm2kBuilder::Blit4(FCompose& C, int32 K, int32 ImageId, int32 PaletteId, int32 Base, int32 Count, int32 PalFrom, int32 Mode) const
{
	FNMAkiNode& N = C.Nodes[K];
	ImageId &= 0xFFFF;
	PaletteId &= 0xFFFF;
	if (!ImageId || !N.bHasImage || N.Image[2] == 1 || !PaletteId)
	{
		return true;
	}
	const TArray<uint8>* DP = Library.File(ImageId);
	const TArray<uint8>* PP = Library.File(PaletteId);
	if (!DP || DP->Num() < 8 || !PP)
	{
		return C.Fail(FString::Printf(TEXT("file %04X / %04X (not in the library's files)"), ImageId, PaletteId));
	}
	const TArray<uint8>& D = *DP;
	const TArray<uint8>& P = *PP;
	const int32 Dw = 1 << D[6], Dh = 1 << D[7];
	if (Dw != N.W || D[2] == 1)
	{
		return true;
	}
	const int32 Cap = C.State[K].Cap;
	int32 Src = 8, Dst = 8;
	bool bBad = false;
	auto NPal = [&](int32 I) -> int32
	{
		if (!N.bHasPalette || I >= Cap || !N.bValid[I])
		{
			bBad = true;
			return 0;
		}
		return N.Pal[I];
	};
	auto PWord = [&](int32 I) -> int32
	{
		if (2 * I + 1 >= P.Num())
		{
			bBad = true;
			return 0;
		}
		return Word(P, I);
	};
	auto Clamp = [](int32 V) { return (V & 0xFF) >= 16 ? 15 : V; };
	for (int32 Row = 0; Row < Dh; ++Row)
	{
		for (int32 X = 0; X < Dw / 2; ++X)
		{
			if (Dst >= N.Image.Num() || !D.IsValidIndex(Src))
			{
				return C.Fail(TEXT("a CI4 blit past the node's buffer"));
			}
			const int32 Sv = D[Src];
			if (Mode == 0)
			{
				int32 A0 = N.Image[Dst];
				if (NPal(A0 >> 4) == 0)
				{
					N.Image[Dst] = uint8((A0 & 0xF) | ((Clamp(Base + (Sv >> 4)) << 4) & 0xFF));
				}
				A0 = N.Image[Dst];
				if (NPal(A0 & 0xF) == 0)
				{
					N.Image[Dst] = uint8((A0 & 0xF0) | Clamp(Base + (Sv & 0xF)));
				}
			}
			else
			{
				if (PWord(Sv >> 4))
				{
					N.Image[Dst] = uint8((N.Image[Dst] & 0xF) | ((Clamp(Base + (Sv >> 4)) << 4) & 0xFF));
				}
				if (PWord(Sv & 0xF))
				{
					N.Image[Dst] = uint8((N.Image[Dst] & 0xF0) | Clamp(Base + (Sv & 0xF)));
				}
			}
			if (bBad)
			{
				return C.Fail(FString::Printf(TEXT("slot %d: a CI4 blit reads past a palette"), K));
			}
			++Src;
			++Dst;
		}
	}
	int32 Nn = Count & 0xFF;
	if (P.Num() < Nn)
	{
		Nn = P.Num() >> 1;
	}
	int32 NBytes = (Nn << 1) & 0xFF;
	const int32 Lim = 0x20 - (Base & 0xFF) * 2;
	NBytes = NBytes < Lim ? NBytes : Lim;
	const int32 Off = (PalFrom & 0xFF) * 2;
	if (Off + NBytes > P.Num())
	{
		return C.Fail(FString::Printf(TEXT("CI4 blit palette %04X read past the file"), PaletteId));
	}
	return NBytes <= 0 || PalBytes(C, K, (Base & 0xFF) * 2, P.GetData() + Off, NBytes);
}

bool FNMAkiWm2kBuilder::Recolour(FCompose& C, int32 K, uint8 A, uint8 Bc, int32 Window) const
{
	FNMAkiNode& N = C.Nodes[K];
	if (!N.bHasPalette)
	{
		return true;
	}
	const int32 Masks[2] = {T.Colour.MaskA, T.Colour.MaskB};
	const int32 Shifts[2] = {T.Colour.ShiftA, T.Colour.ShiftB};
	const uint8 Cols[2] = {A, Bc};
	Window &= 0xFF;
	for (int32 P = 0; P < 2; ++P)
	{
		const int32 Cv = S8(Cols[P]);
		if (Cv <= 0)
		{
			continue;
		}
		for (int32 I = Window; I < Window + 16; ++I)
		{
			const int32 KI = I + 16;
			if (KI >= 256 || !N.bValid[KI])
			{
				if (KI >= C.State[K].Cap)
				{
					return C.Fail(FString::Printf(TEXT("slot %d: the colour step reads past the palette"), K));
				}
				continue;
			}
			const int32 Key = N.Pal[KI];
			if ((Key & ~Masks[P] & 0xFFFF) || Key < 2)
			{
				continue;
			}
			if (Cv < 0x20)
			{
				const int32 RI = Cv * 16 + 15 - (((Masks[P] & Key) >> Shifts[P]) >> 1);
				if (!Ramp.IsValidIndex(RI))
				{
					return C.Fail(TEXT("the ramp file is short"));
				}
				N.Pal[I] = Ramp[RI];
				N.bValid[I] = true;
			}
		}
	}
	const FIntPoint* PrevP = N.Recolour.Find(Window);
	const FIntPoint Prev = PrevP ? *PrevP : FIntPoint(0, 0);
	N.Recolour.Add(Window, FIntPoint(S8(A) > 0 && S8(A) < 0x20 ? A : Prev.X, S8(Bc) > 0 && S8(Bc) < 0x20 ? Bc : Prev.Y));
	return true;
}

void FNMAkiWm2kBuilder::Mirror(FNMAkiNode& N) const
{
	const int32 Wd = 1 << N.Image[6], Ht = 1 << N.Image[7];
	const bool bCI8 = N.Image[2] == 1;
	const int32 Rb = bCI8 ? Wd : Wd / 2;
	for (int32 Y = 0; Y < Ht; ++Y)
	{
		const int32 From = 8 + Y * Rb;
		if (From + Rb > N.Image.Num())
		{
			break;
		}
		TArray<uint8> Row(N.Image.GetData() + From, Rb);
		for (int32 I = 0; I < Rb; ++I)
		{
			const uint8 Bt = Row[Rb - 1 - I];
			N.Image[From + I] = bCI8 ? Bt : uint8(((Bt << 4) & 0xF0) | (Bt >> 4));
		}
	}
}

bool FNMAkiWm2kBuilder::Group(FCompose& C, const TArray<FNMAkiDecalEntry>& Entries, const TArray<int32>& Lst, int32 Window, int32 Skip) const
{
	for (int32 I = 0; I < Entries.Num() && I < Lst.Num(); ++I)
	{
		const FNMAkiDecalEntry& E = Entries[I];
		const int32 V = S16(E.Id);
		const int32 Node = Lst[I];
		if (!V || !C.Nodes.IsValidIndex(Node))
		{
			continue;
		}
		const int32 Kd = Kind(Node);
		if (Kd == 0)
		{
			continue;
		}
		if (Kd == 8)
		{
			if (!Blit(C, Node, V + 1, V, Window, 0x20, 0, Skip) || !Recolour(C, Node, E.ColourA, E.ColourB, Window))
			{
				return false;
			}
		}
		else if (!Load(C, Node, V + 1, V) || !Recolour(C, Node, E.ColourA, E.ColourB, 0))
		{
			return false;
		}
	}
	return true;
}

bool FNMAkiWm2kBuilder::Tattoo(FCompose& C, const TArray<FNMAkiDecalEntry>& Entries, const TArray<int32>& Lst, int32 Want) const
{
	const FNMAkiWm2kCompose& K = W.Compose;
	for (int32 I = 0; I < Entries.Num() && I < Lst.Num(); ++I)
	{
		const FNMAkiDecalEntry& E = Entries[I];
		const int32 V = S16(E.Id);
		const int32 Node = Lst[I];
		if (!V || Kind(Node) != Want)
		{
			continue;
		}
		FNMAkiNode& N = C.Nodes[Node];
		if (Want == 8)
		{
			const int32 Win = K.TattooWindow;
			if (!Blit(C, Node, V + 1, V, Win, 0x20, 0, 0))
			{
				return false;
			}
			const int32 From = Win + 16 * S8(E.ColourA);
			if (N.bHasPalette)
			{
				uint16 Vals[16];
				for (int32 J = 0; J < 16; ++J)
				{
					if (From + J < 0 || From + J >= C.State[Node].Cap || From + J >= 256 || !N.bValid[From + J])
					{
						return C.Fail(TEXT("the tattoo's colour row past the palette"));
					}
					Vals[J] = N.Pal[From + J];
				}
				for (int32 J = 0; J < 16; ++J)
				{
					N.Pal[Win + J] = N.Raw[Win + J] = Vals[J];
					N.bValid[Win + J] = true;
				}
			}
		}
		else
		{
			if (N.bHasPalette && !N.bValid[7])
			{
				return C.Fail(TEXT("a tattoo on a node without palette entry 7"));
			}
			const int32 Mode = N.bHasPalette && N.Pal[7] ? 1 : 0;
			if (!Blit4(C, Node, V + 1, V, K.TattooCi4Base, K.TattooCi4Count, (S8(E.ColourA) << 4) & 0xFF, Mode))
			{
				return false;
			}
		}
	}
	return true;
}

bool FNMAkiWm2kBuilder::Decals(FCompose& C, const FNMAkiWm2kBuild& B) const
{
	const FNMAkiWm2kCompose& K = W.Compose;
	const TArray<int32>& Base = List(TEXT("Base"));
	auto G = [&B](const TCHAR* Name) -> const TArray<FNMAkiDecalEntry>& { return B.Groups.FindChecked(FName(Name)); };
	TArray<FNMAkiDecalEntry> Tat = G(TEXT("Tattoo"));
	if (!Tattoo(C, Tat, Base, 8))
	{
		return false;
	}
	auto Pads = [&]() -> bool
	{
		for (const FNMAkiWm2kPass& P : K.Pads)
		{
			if (!Group(C, B.Groups.FindChecked(P.Group), List(*P.List.ToString()), P.Window, 0))
			{
				return false;
			}
		}
		return true;
	};
	if ((B.Flags & 0x10) && !Pads())
	{
		return false;
	}
	const TArray<FNMAkiDecalEntry>& Ring = G(TEXT("RingAttire"));
	const TArray<FNMAkiDecalEntry>& Up = G(TEXT("UpperAttire"));
	const TArray<FNMAkiDecalEntry>& Ent = G(TEXT("EntranceAttire"));
	TArray<FNMAkiDecalEntry> Temp;
	for (int32 I = 0; I < Ring.Num() && I < Up.Num(); ++I)
	{
		Temp.Add(Ring[I].Id ? Ring[I] : Up[I]);
	}
	for (int32 I = 0; I < K.EntranceFirst && I < Temp.Num() && I < Ent.Num(); ++I)
	{
		if (Ent[I].Id)
		{
			Temp[I] = Ent[I];
		}
	}
	if (!Group(C, Temp, Base, K.RingWindow, 0))
	{
		return false;
	}
	const FNMAkiNode& N3 = C.Nodes[3];
	const FNMAkiNode& N2 = C.Nodes[2];
	if (Temp.IsValidIndex(2) && Temp[2].Id && N3.bHasPalette && N3.bValid[11] && N3.Pal[11] != 0 && 11 < C.State[3].Cap && Tat.IsValidIndex(2))
	{
		Tat[2].Id = 0;
	}
	if (Temp.IsValidIndex(1) && Temp[1].Id && N2.bHasPalette && N2.bValid[11] && N2.Pal[11] != 0 && 11 < C.State[2].Cap && Tat.IsValidIndex(1))
	{
		Tat[1].Id = 0;
	}
	if (!Tattoo(C, Tat, Base, 4))
	{
		return false;
	}
	if (Temp.IsValidIndex(2) && Temp[2].Id)
	{
		const int32 Tone16 = (S8(B.Tone) << 4) & 0xFF;
		auto PalAt = [&C](int32 Slot, int32 I, int32& Out) -> bool
		{
			const FNMAkiNode& N = C.Nodes[Slot];
			if (!N.bHasPalette || I >= C.State[Slot].Cap || !N.bValid[I])
			{
				return C.Fail(FString::Printf(TEXT("slot %d palette entry %d read past the palette"), Slot, I));
			}
			Out = N.Pal[I];
			return true;
		};
		if (C.Nodes[3].bHasImage && C.Nodes[3].Image[0] == W.Rule(TEXT("Chest64Byte"), 0x3F))
		{
			for (const FNMAkiWm2kChestSkin& Cs : K.ChestSkinWide)
			{
				int32 V = 0;
				if (!PalAt(Cs.Slot, Cs.Test, V))
				{
					return false;
				}
				if (V == 0 && !Blit4(C, Cs.Slot, Cs.Image, Cs.Palette, Cs.Base, K.ChestSkinWideCount, Tone16, 0))
				{
					return false;
				}
			}
		}
		else
		{
			for (const FNMAkiWm2kChestSkin& Cs : K.ChestSkinNarrow)
			{
				int32 V = 0;
				if (!PalAt(Cs.Slot, Cs.Test, V))
				{
					return false;
				}
				if (V == 0 && !Blit4(C, Cs.Slot, B.Slots[Cs.ImageSlot].Image, B.Slots[Cs.PaletteSlot].Palette, Cs.Base, K.ChestSkinNarrowCount, Tone16, 0))
				{
					return false;
				}
			}
		}
	}
	for (const int32 Ks : K.Extras)
	{
		if (Ks >= 0 && Ks < FNMAkiWm2kBuild::NumSlots && B.Slots[Ks].Image && !Recolour(C, Ks, B.ExtraColours[0], B.ExtraColours[1], 0))
		{
			return false;
		}
	}
	if (!(B.Flags & 0x10) && !Pads())
	{
		return false;
	}
	if (!Group(C, B.Groups.FindChecked(K.Boots.Group), List(*K.Boots.List.ToString()), K.Boots.Window, (B.Flags & 8) ? K.Boots.Skip : 0))
	{
		return false;
	}
	for (const FNMAkiWm2kPass& P : K.Knees)
	{
		if (!Group(C, B.Groups.FindChecked(P.Group), List(*P.List.ToString()), P.Window, 0))
		{
			return false;
		}
	}
	if (B.Flags & 0x40)
	{
		for (const int32 Ks : K.MirrorSlots)
		{
			if (C.Nodes.IsValidIndex(Ks) && C.Nodes[Ks].bHasImage)
			{
				Mirror(C.Nodes[Ks]);
			}
		}
	}
	TArray<FNMAkiDecalEntry> EntCI8;
	for (int32 I = 0; I < Ent.Num() && I < Base.Num(); ++I)
	{
		EntCI8.Add(Kind(Base[I]) == 8 ? Ent[I] : FNMAkiDecalEntry());
	}
	return Group(C, EntCI8, Base, K.EntranceWindow, 0);
}

bool FNMAkiWm2kBuilder::HeadDecals(FCompose& C, const FNMAkiWm2kBuild& B) const
{
	if (B.Flags & 1)
	{
		return true;
	}
	if (B.Flags & 0x20)
	{
		const TArray<FNMAkiDecalEntry>& E = B.Groups.FindChecked(TEXT("EntranceAttire"));
		const FNMAkiDecalEntry Ent2 = E.IsValidIndex(2) ? E[2] : FNMAkiDecalEntry();
		if (!Recolour(C, 5, Ent2.ColourA, Ent2.ColourB, 0) || !Recolour(C, 4, Ent2.ColourA, Ent2.ColourB, 0))
		{
			return false;
		}
	}
	const FIntPoint* PaintP = B.Head.Find(TEXT("FacePaint"));
	const FIntPoint Paint = PaintP ? *PaintP : FIntPoint(0, 0);
	const int32 PaintImage = W.Rule(TEXT("PaintImage"));
	const int32 Idx = S16(Paint.X - PaintImage);
	int32 Type;
	if (Idx >= 0 && Idx < W.PaintTypes.Num())
	{
		Type = W.PaintTypes[Idx];
	}
	else if (Idx == -PaintImage)
	{
		Type = W.PaintTypeNone;
	}
	else
	{
		return C.Fail(FString::Printf(TEXT("face paint picture %04X"), Paint.X));
	}
	const bool bLate = (Type & 2) != 0;
	static const FName NFacial(TEXT("FacialHair")), NPaint(TEXT("FacePaint")), NHeadgear(TEXT("Headgear"));
	auto YOf = [&B](FName D) { return D == NFacial ? S8(B.FacialHairY + 0x20) : D == NPaint ? S8(B.PaintY) : D == NHeadgear ? S8(B.HeadgearY) : 0; };
	const FNMAkiWm2kHeadDecal* PaintPass = nullptr;
	for (const FNMAkiWm2kHeadDecal& H : W.Compose.Head)
	{
		if (H.Decal == NPaint)
		{
			PaintPass = &H;
			if (bLate)
			{
				continue;
			}
		}
		const FIntPoint* PP = B.Head.Find(H.Decal);
		const FIntPoint P = PP ? *PP : FIntPoint(0, 0);
		if (C.Nodes.IsValidIndex(H.Slot) && !Blit(C, H.Slot, P.X, P.Y, H.Window, H.Count, YOf(H.Decal), 0))
		{
			return false;
		}
	}
	if (bLate && PaintPass)
	{
		return Blit(C, PaintPass->Slot, Paint.X, Paint.Y, PaintPass->Window, PaintPass->Count, YOf(NPaint), 0);
	}
	return true;
}

bool FNMAkiWm2kBuilder::Compose(const FNMAkiWm2kBuild& B, TArray<FNMAkiNode>& Nodes, FString* Error) const
{
	Nodes.Reset();
	Nodes.SetNum(FNMAkiWm2kBuild::NumSlots);
	FCompose C(Nodes);
	auto Done = [&](bool bOk)
	{
		if (!bOk && Error)
		{
			*Error = C.Err;
		}
		return bOk;
	};
	for (int32 K = 1; K < 20; ++K)
	{
		const FNMAkiSlot* S = T.Slots.Find(K);
		if (!S || S->Pass0 < 0)
		{
			continue;
		}
		if (!Load(C, K, B.Slots[K].Image, B.Slots[K].Palette))
		{
			return Done(false);
		}
		FNMAkiNode& N = Nodes[K];
		const int32 Tone = S8(B.Tone);
		if (Tone > 0 && N.bHasPalette)
		{
			// a palette shorter than the tone's row would read past its buffer; never drawn
			uint16 Row[16];
			bool bRow[16];
			for (int32 I = 0; I < 16; ++I)
			{
				const int32 Src = Tone * 16 + I;
				bRow[I] = Src < C.State[K].Cap && Src < 256 && N.bValid[Src];
				Row[I] = bRow[I] ? N.Pal[Src] : 0;
			}
			for (int32 I = 0; I < 16; ++I)
			{
				N.Pal[I] = N.Raw[I] = Row[I];
				N.bValid[I] = bRow[I];
			}
		}
	}
	for (const int32 K : W.Compose.Extras)
	{
		if (K >= 0 && K < FNMAkiWm2kBuild::NumSlots && B.Slots[K].Image && !Load(C, K, B.Slots[K].Image, B.Slots[K].Palette))
		{
			return Done(false);
		}
	}
	if (!Decals(C, B))
	{
		return Done(false);
	}
	if (!Load(C, 4, B.Slots[4].Image, B.Slots[4].Palette) || !Load(C, 5, B.Slots[5].Image, B.Slots[5].Palette))
	{
		return Done(false);
	}
	if (B.Slots[20].Palette && !Load(C, 20, B.Slots[20].Image, B.Slots[20].Palette))
	{
		return Done(false);
	}
	if (!HeadDecals(C, B))
	{
		return Done(false);
	}
	for (int32 K = 0; K < Nodes.Num(); ++K)
	{
		FNMAkiNode& N = Nodes[K];
		if (N.bHasImage && C.State[K].Len > 0 && C.State[K].Len < N.Image.Num())
		{
			N.Image.SetNum(C.State[K].Len);
		}
		for (auto It = N.Recolour.CreateIterator(); It; ++It)
		{
			if (It->Value.X == 0 && It->Value.Y == 0)
			{
				It.RemoveCurrent();
			}
		}
	}
	return Done(true);
}

void FNMAkiWm2kBuilder::Paint(FNMAkiNode& N, const TArray<int64>& MaskWords, int32 Colour) const
{
	if (!N.bHasImage || N.Image.Num() < 8)
	{
		return;
	}
	TArray<uint8>& Img = N.Image;
	auto Orn = [&](int32 AtI, bool bHigh)
	{
		if (8 + AtI < Img.Num())
		{
			Img[8 + AtI] |= bHigh ? 0xF0 : 0x0F;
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

const TArray<int64>* FNMAkiWm2kBuilder::MaskOf(const FNMAkiNode& N, int32 Slot) const
{
	const FNMAkiWm2kBlood& Bl = W.Blood;
	if (Slot == 20)
	{
		return &Bl.FaceMask;
	}
	if (Slot == 4)
	{
		return &Bl.NeckMask;
	}
	if (Slot == 3)
	{
		const bool bWide = N.bHasImage && N.Image.Num() > 0 && N.Image[0] == W.Rule(TEXT("Chest64Byte"), 0x3F);
		return bWide && Bl.ChestMask64.Num() ? &Bl.ChestMask64 : &Bl.ChestMask;
	}
	return nullptr;
}

void FNMAkiWm2kBuilder::Bleed(TArray<FNMAkiNode>& Nodes, int32 Colour) const
{
	const int32 Cv = Colour < 0 ? W.Blood.BloodColour : Colour;
	for (const int32 Slot : {20, 4, 3})
	{
		if (!Nodes.IsValidIndex(Slot))
		{
			continue;
		}
		const TArray<int64>* M = MaskOf(Nodes[Slot], Slot);
		if (M && M->Num() && Nodes[Slot].bHasImage && Nodes[Slot].bHasPalette)
		{
			Paint(Nodes[Slot], *M, Cv);
		}
	}
}

TArray<uint8> FNMAkiWm2kBuilder::BloodMask(const FNMAkiNode& Node, int32 Slot) const
{
	TArray<uint8> Out;
	const TArray<int64>* M = MaskOf(Node, Slot);
	if (!M || M->Num() == 0 || !Node.bHasImage || !Node.bHasPalette || Node.Image.Num() < 8)
	{
		return Out;
	}
	FNMAkiNode P = Node;
	Paint(P, *M, W.Blood.BloodColour);
	const bool bCI8 = P.Image[2] == 1 && P.Image[3] == 0;
	const uint8 AtE = bCI8 ? 0xFF : 15;
	const TArray<uint8> Idx = P.Indices();
	Out.Init(255, Idx.Num());
	for (int32 I = 0; I < Idx.Num(); ++I)
	{
		if (Idx[I] == AtE)
		{
			Out[I] = 0;
		}
	}
	return Out;
}

TArray<uint16> FNMAkiWm2kBuilder::FaceStateColours() const
{
	TArray<uint16> Out;
	for (int32 S = 0; S < 8; ++S)
	{
		Out.Add(uint16(W.Blood.FaceStateColours.IsValidIndex(S) ? W.Blood.FaceStateColours[S] : W.Blood.BloodColour));
	}
	return Out;
}
