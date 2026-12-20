#include "Wrestler/NMAkiBodies.h"

#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "SkeletalMeshMerge.h"
#include "Animation/Skeleton.h"
#include "Wrestler/NMAkiBuilder.h"
#include "Wrestler/NMAkiLibrary.h"
#include "Wrestler/NMAkiVpw2Builder.h"
#include "Wrestler/NMAkiRevengeBuilder.h"
#include "Wrestler/NMAkiWm2kBuilder.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMAkiBody, Log, All);

const FName UNMAkiBodies::IndexTextureParam(TEXT("IndexTexture"));
const FName UNMAkiBodies::PaletteTextureParam(TEXT("PaletteTexture"));
const FName UNMAkiBodies::KeyTextureParam(TEXT("KeyTexture"));
const FName UNMAkiBodies::RampTextureParam(TEXT("RampTexture"));
const FName UNMAkiBodies::TexSizeParam(TEXT("TexSize"));

FName UNMAkiBodies::WindowColourParam(int32 Window, bool bB)
{
	return FName(*FString::Printf(TEXT("Window%dColour%s"), Window, bB ? TEXT("B") : TEXT("A")));
}

namespace
{
	const FName MaskedMode(TEXT("Masked")), UnmaskedMode(TEXT("Unmasked"));

	/** VPW2's bytes mean one or the other. */
	bool FieldApplies(const FNMAkiRecordField& F, bool bMasked)
	{
		return F.Mode.IsNone() || (F.Mode == MaskedMode) == bMasked;
	}
}

TArray<uint8> FNMAkiAppearance::ToRecord(const UNMAkiLibrary& Lib) const
{
	TArray<uint8> Rec;
	Rec.SetNumZeroed(0x3F);
	const bool bMasked = Masked != 0;
	for (const FNMAkiRecordField& F : Lib.Tables.RecordFields)
	{
		const FIntProperty* P = CastField<FIntProperty>(StaticStruct()->FindPropertyByName(F.Name));
		if (P && Rec.IsValidIndex(F.Offset) && FieldApplies(F, bMasked))
		{
			Rec[F.Offset] = uint8(P->GetPropertyValue_InContainer(this) & ((1 << F.Bits) - 1));
		}
	}
	return Rec;
}

void FNMAkiAppearance::FromRecord(const UNMAkiLibrary& Lib, const TArray<uint8>& Rec)
{
	// the Masked byte first: it says which shared field it holds
	bool bMasked = false;
	for (const FNMAkiRecordField& F : Lib.Tables.RecordFields)
	{
		if (F.Name == GET_MEMBER_NAME_CHECKED(FNMAkiAppearance, Masked) && Rec.IsValidIndex(F.Offset))
		{
			bMasked = Rec[F.Offset] != 0;
		}
	}
	for (const FNMAkiRecordField& F : Lib.Tables.RecordFields)
	{
		if (const FIntProperty* P = CastField<FIntProperty>(StaticStruct()->FindPropertyByName(F.Name)))
		{
			P->SetPropertyValue_InContainer(this, Rec.IsValidIndex(F.Offset) && FieldApplies(F, bMasked) ? Rec[F.Offset] : 0);
		}
	}
}

namespace
{
	UTexture2D* MakeTexture(UObject* Outer, int32 W, int32 H, EPixelFormat Format, const TArray<uint8>& Data, bool bSRGB, bool bClamp, const TCHAR* Name)
	{
		UTexture2D* Tex = UTexture2D::CreateTransient(W, H, Format, MakeUniqueObjectName(GetTransientPackage(), UTexture2D::StaticClass(), Name));
		if (!Tex)
		{
			return nullptr;
		}
		Tex->Filter = TF_Nearest;
		Tex->SRGB = bSRGB;
		Tex->AddressX = Tex->AddressY = bClamp ? TA_Clamp : TA_Wrap;
		Tex->NeverStream = true;
		Tex->LODGroup = TEXTUREGROUP_Pixels2D;
		void* Mip = Tex->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Mip, Data.GetData(), Data.Num());
		Tex->GetPlatformData()->Mips[0].BulkData.Unlock();
		Tex->UpdateResource();
		return Tex;
	}

	uint8 C5(uint16 V, int32 Shift) { return uint8(((V >> Shift) & 31) * 255 / 31); }
}

namespace
{
	UTexture2D* UnrolledTexture(UObject* Outer, const FNMAkiNode& N, const TArray<uint8>& Texels, const TCHAR* Name, FIntPoint Size = FIntPoint(0, 0))
	{
		const bool bMS = (N.Image[4] & 1) != 0, bMT = (N.Image[5] & 1) != 0;
		const bool bClamp = ((N.Image[4] >> 1 & 1) && !bMS) || ((N.Image[5] >> 1 & 1) && !bMT);
		if (Size.X > 0 && Size.Y > 0)
		{
			// each texel sampled with the image's own wrap, mirror or clamp
			auto Fold = [](int32 V, int32 Len, uint8 Mode)
			{
				if (Mode & 1)
				{
					const int32 M = V % (2 * Len);
					return M < Len ? M : 2 * Len - 1 - M;
				}
				return (Mode & 2) ? FMath::Min(V, Len - 1) : V % Len;
			};
			TArray<uint8> Out;
			Out.SetNumZeroed(Size.X * Size.Y * 4);
			for (int32 Y = 0; Y < Size.Y; ++Y)
			{
				const int32 SY = Fold(Y, N.H, N.Image[5]);
				for (int32 X = 0; X < Size.X; ++X)
				{
					Out[(Y * Size.X + X) * 4 + 2] = Texels[SY * N.W + Fold(X, N.W, N.Image[4])];
					Out[(Y * Size.X + X) * 4 + 3] = 255;
				}
			}
			return MakeTexture(Outer, Size.X, Size.Y, PF_B8G8R8A8, Out, false, false, Name);
		}
		const int32 W2 = N.W * (bMS ? 2 : 1), H2 = N.H * (bMT ? 2 : 1);
		TArray<uint8> Out;
		Out.SetNumZeroed(W2 * H2 * 4);
		for (int32 Y = 0; Y < H2; ++Y)
		{
			const int32 SY = Y < N.H ? Y : 2 * N.H - 1 - Y;
			for (int32 X = 0; X < W2; ++X)
			{
				const int32 SX = X < N.W ? X : 2 * N.W - 1 - X;
				Out[(Y * W2 + X) * 4 + 2] = Texels[SY * N.W + SX];
				Out[(Y * W2 + X) * 4 + 3] = 255;
			}
		}
		return MakeTexture(Outer, W2, H2, PF_B8G8R8A8, Out, false, bClamp, Name);
	}
}

UTexture2D* UNMAkiBodies::IndexTexture(UObject* Outer, const FNMAkiNode& N)
{
	return N.bHasImage ? UnrolledTexture(Outer, N, N.Indices(), TEXT("T_AKI_Index")) : nullptr;
}

UTexture2D* UNMAkiBodies::PaletteTexture(UObject* Outer, const FNMAkiNode& N)
{
	TArray<uint8> Out;
	Out.SetNumZeroed(256 * 4);
	for (int32 I = 0; I < 256; ++I)
	{
		const uint16 V = N.Raw[I];
		Out[4 * I + 0] = C5(V, 1);
		Out[4 * I + 1] = C5(V, 6);
		Out[4 * I + 2] = C5(V, 11);
		Out[4 * I + 3] = (V & 1) ? 255 : 0;
	}
	return MakeTexture(Outer, 256, 1, PF_B8G8R8A8, Out, true, true, TEXT("T_AKI_Palette"));
}

UTexture2D* UNMAkiBodies::KeyTexture(UObject* Outer, const FNMAkiNode& N, int32 MaskA, int32 MaskB, int32 ShiftA, int32 ShiftB)
{
	TArray<uint8> Out;
	Out.SetNumZeroed(256 * 4);
	for (int32 I = 0; I < 256; ++I)
	{
		if ((I & 31) >= 16 || !N.bValid[(I + 16) & 0xFF])
		{
			continue;
		}
		const int32 Key = N.Raw[(I + 16) & 0xFF];
		const bool bA = (Key & ~MaskA & 0xFFFF) == 0 && Key > 1;
		const bool bB = (Key & ~MaskB & 0xFFFF) == 0 && Key > 1;
		const int32 EA = 15 - (((MaskA & Key) >> ShiftA) >> 1);
		const int32 EB = 15 - (((MaskB & Key) >> ShiftB) >> 1);
		Out[4 * I + 2] = bA ? 255 : 0;
		Out[4 * I + 1] = uint8(FMath::Clamp(EA, 0, 15) * 17);
		Out[4 * I + 0] = bB ? 255 : 0;
		Out[4 * I + 3] = uint8(FMath::Clamp(EB, 0, 15) * 17);
	}
	return MakeTexture(Outer, 256, 1, PF_B8G8R8A8, Out, false, true, TEXT("T_AKI_Keys"));
}

UNMAkiBodies* UNMAkiBodies::Get()
{
	return GEngine ? GEngine->GetEngineSubsystem<UNMAkiBodies>() : nullptr;
}

void UNMAkiBodies::Flush()
{
	Kept.Reset();
}

USkeletalMesh* UNMAkiBodies::Body(const FNMAkiAppearance& Appearance, bool bRing)
{
	UNMAkiLibrary* Library = Appearance.Library.LoadSynchronous();
	if (!Library)
	{
		return nullptr;
	}
	TArray<uint8> Rec = Appearance.ToRecord(*Library);
	if (bRing)
	{
		// func_800140B4
		for (const FNMAkiRecordField& F : Library->Tables.RecordFields)
		{
			// func_800144C8
			if (F.Name == GET_MEMBER_NAME_CHECKED(FNMAkiAppearance, EntranceItem) || F.Name == GET_MEMBER_NAME_CHECKED(FNMAkiAppearance, EntranceAttire))
			{
				Rec[F.Offset] = 0;
			}
		}
	}
	return BodyFromRecord(Library, Rec, bRing);
}

USkeletalMesh* UNMAkiBodies::BodyFromRecord(UNMAkiLibrary* Library, const TArray<uint8>& Record, bool bRing)
{
	if (!Library || Record.Num() < 0x3F)
	{
		return nullptr;
	}
	const FString Key = FString::Printf(TEXT("%s|%s|%d"), *Library->GetPathName(), *BytesToHex(Record.GetData(), Record.Num()), bRing ? 1 : 0);
	if (TObjectPtr<USkeletalMesh>* Found = Kept.Find(Key))
	{
		return *Found;
	}
	USkeletalMesh* Mesh = Assemble(*Library, Record, bRing, Key);
	if (Mesh)
	{
		Kept.Add(Key, Mesh);
	}
	return Mesh;
}

USkeletalMesh* UNMAkiBodies::Assemble(UNMAkiLibrary& Library, const TArray<uint8>& Record, bool bRing, const FString& Key)
{
	const double T0 = FPlatformTime::Seconds();
	const ENMGame Game = Library.Tables.GameOf();
	const bool bVpw2 = Game == ENMGame::VPW2;
	const bool bRevenge = Game == ENMGame::Revenge;
	const bool bWm2k = Game == ENMGame::WM2000;
	FNMAkiBuilder Builder(Library);
	FNMAkiVpw2Builder VBuilder(Library);
	FNMAkiRevengeBuilder RBuilder(Library);
	FNMAkiWm2kBuilder WBuilder(Library);
	bool bRevengeSquareChest = false;
	TArray<FNMAkiNode> Nodes;
	TArray<int32> SlotModel;
	SlotModel.SetNumZeroed(FNMAkiBuild::NumSlots);
	FString Error;
	if (bVpw2)
	{
		FNMAkiVpw2Build VB;
		TArray<FNMAkiNode> VN;
		if (!VBuilder.Build(Record.GetData(), Record.Num(), bRing, VB, &Error) || !VBuilder.Compose(VB, VN, &Error))
		{
			UE_LOG(LogNMAkiBody, Error, TEXT("NMAKI body %s: the record reaches %s, which %s doesn't have"), *Key, *Error, *Library.GetName());
			return nullptr;
		}
		Nodes.SetNum(FNMAkiBuild::NumSlots);
		for (int32 K = 1; K < FNMAkiVpw2Build::NumSlots; ++K)
		{
			const int32 Port = FNMAkiVpw2Build::PortSlot(K);
			SlotModel[Port] = VB.Slots[K].Model;
			Nodes[Port] = MoveTemp(VN[K]);
		}
	}
	else if (bWm2k)
	{
		FNMAkiWm2kBuild WB;
		TArray<FNMAkiNode> WN;
		if (!WBuilder.Build(Record.GetData(), Record.Num(), bRing, WB, &Error) || !WBuilder.Compose(WB, WN, &Error))
		{
			UE_LOG(LogNMAkiBody, Error, TEXT("NMAKI body %s: the record reaches %s, which %s doesn't have"), *Key, *Error, *Library.GetName());
			return nullptr;
		}
		Nodes.SetNum(FNMAkiBuild::NumSlots);
		for (int32 K = 1; K < FNMAkiWm2kBuild::NumSlots; ++K)
		{
			// func_800166B4
			SlotModel[K] = K >= 22 && !WB.ExtraParent(Library.Tables.Wm2k, K) ? 0 : K == 21 ? 0 : WB.Slots[K].Model;
			Nodes[K] = MoveTemp(WN[K]);
		}
	}
	else if (bRevenge)
	{
		FNMAkiRevengeBuild RB;
		TArray<FNMAkiNode> RN;
		if (!RBuilder.Build(Record.GetData(), Record.Num(), RB, &Error) || !RBuilder.Compose(RB, RN, &Error))
		{
			UE_LOG(LogNMAkiBody, Error, TEXT("NMAKI body %s: the record reaches %s, which %s doesn't have"), *Key, *Error, *Library.GetName());
			return nullptr;
		}
		Nodes.SetNum(FNMAkiBuild::NumSlots);
		bRevengeSquareChest = (RB.Header & 0x80) != 0;
		for (int32 J = 1; J < FNMAkiRevengeBuild::NumSlots; ++J)
		{
			SlotModel[J] = RB.Joints[J].Model;
			Nodes[J] = MoveTemp(RN[J]);
		}
	}
	else
	{
		FNMAkiBuild B;
		if (!Builder.Build(Record.GetData(), bRing, B, &Error))
		{
			UE_LOG(LogNMAkiBody, Error, TEXT("NMAKI body %s: the record reaches %s, which %s doesn't have"), *Key, *Error, *Library.GetName());
			return nullptr;
		}
		Builder.Compose(B, Nodes);
		for (int32 Slot = 1; Slot < FNMAkiBuild::NumSlots; ++Slot)
		{
			SlotModel[Slot] = B.Slots[Slot].Model;
		}
	}

	USkeleton* Skeleton = Library.Skeleton.LoadSynchronous();
	TArray<USkeletalMesh*> Sources;
	TArray<int32> SourceSlot;
	for (int32 Slot = 1; Slot < FNMAkiBuild::NumSlots; ++Slot)
	{
		const int32 Model = SlotModel[Slot];
		if (Model <= 0)
		{
			continue;
		}
		const TSoftObjectPtr<USkeletalMesh>* Part = Library.Parts.Find(UNMAkiLibrary::PartKey(Model, Slot));
		USkeletalMesh* PartMesh = Part ? Part->LoadSynchronous() : nullptr;
		if (!PartMesh)
		{
			UE_LOG(LogNMAkiBody, Error, TEXT("NMAKI body %s: no part AKI_%04X_s%02d in %s (run PRJAKI_ONLY=akiparts)"), *Key, Model, Slot, *Library.GetName());
			continue;
		}
		Sources.Add(PartMesh);
		SourceSlot.Add(Slot);
	}
	if (Sources.Num() == 0)
	{
		return nullptr;
	}
	USkeletalMesh* Mesh = NewObject<USkeletalMesh>(this, MakeUniqueObjectName(this, USkeletalMesh::StaticClass(), TEXT("SK_AKI_Body")), RF_Transient);
	Mesh->SetSkeleton(Skeleton ? Skeleton : Sources[0]->GetSkeleton());
	TArray<FSkelMeshMergeSectionMapping> Mapping;
	Mapping.SetNum(Sources.Num());
	for (int32 I = 0; I < Sources.Num(); ++I)
	{
		Mapping[I].SectionIDs = {I};
	}
	FSkeletalMeshMerge Merger(Mesh, Sources, Mapping, 0);
	if (!Merger.DoMerge())
	{
		UE_LOG(LogNMAkiBody, Error, TEXT("NMAKI body %s: the merge of %d parts failed"), *Key, Sources.Num());
		return nullptr;
	}
	if (UPhysicsAsset* Phys = Library.PhysicsAsset.LoadSynchronous())
	{
		Mesh->SetPhysicsAsset(Phys);
	}
	if (USkeletalMesh* Template = Library.SocketTemplate.LoadSynchronous())
	{
		for (USkeletalMeshSocket* S : Template->GetMeshOnlySocketList())
		{
			if (S && !Mesh->FindSocket(S->SocketName))
			{
				Mesh->GetMeshOnlySocketList().Add(DuplicateObject<USkeletalMeshSocket>(S, Mesh));
			}
		}
		Mesh->RebuildSocketMap();
	}

	UMaterialInterface* Parent = Library.Material.LoadSynchronous();
	UTexture2D* Ramps = Library.Ramps.LoadSynchronous();
	const FNMAkiColour& Col = Library.Tables.Colour;
	TArray<FSkeletalMaterial>& Mats = Mesh->GetMaterials();
	int32 Dressed = 0;
	for (int32 I = 0; I < Mats.Num() && I < SourceSlot.Num(); ++I)
	{
		const int32 Slot = SourceSlot[I];
		const FNMAkiNode& N = Nodes[Slot];
		if (!Parent || !N.bHasImage || !N.bHasPalette)
		{
			continue;
		}
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Parent, Mesh);
		const FIntPoint Layout = bRevenge ? Library.Tables.Revenge.LayoutOf(SlotModel[Slot], Slot) : FIntPoint(0, 0);
		UTexture2D* Idx = N.bHasImage ? UnrolledTexture(Mesh, N, N.Indices(), TEXT("T_AKI_Index"), Layout) : nullptr;
		MID->SetTextureParameterValue(IndexTextureParam, Idx);
		MID->SetTextureParameterValue(PaletteTextureParam, PaletteTexture(Mesh, N));
		MID->SetTextureParameterValue(KeyTextureParam, KeyTexture(Mesh, N, Col.MaskA, Col.MaskB, Col.ShiftA, Col.ShiftB));
		if (Ramps)
		{
			MID->SetTextureParameterValue(RampTextureParam, Ramps);
		}
		MID->SetVectorParameterValue(TexSizeParam, FLinearColor(Idx ? Idx->GetSizeX() : N.W, Idx ? Idx->GetSizeY() : N.H, 0.f, 0.f));
		for (int32 W = 0; W < 8; ++W)
		{
			const FIntPoint* C = N.Recolour.Find(W * 32);
			MID->SetScalarParameterValue(WindowColourParam(W, false), C ? C->X : 0.f);
			MID->SetScalarParameterValue(WindowColourParam(W, true), C ? C->Y : 0.f);
		}
		// per component, so two bodies of one costume keep their own
		const FNMAkiBlood& Blood = Library.Tables.Blood;
		const int32 BloodPos = Blood.Slots.IndexOfByKey(Slot);
		if (bVpw2 || bRevenge || bWm2k)
		{
			const TArray<uint8> Mask = bWm2k ? WBuilder.BloodMask(N, Slot) : bRevenge ? RBuilder.BloodMask(N, Slot, bRevengeSquareChest) : VBuilder.BloodMask(N, Slot);
			if (Mask.Num() == N.W * N.H)
			{
				const TArray<uint16> Cols = bWm2k ? WBuilder.FaceStateColours() : bRevenge ? RBuilder.FaceStateColours() : VBuilder.FaceStateColours();
				TArray<uint8> Pal;
				Pal.SetNumZeroed(16 * Cols.Num() * 4);
				for (int32 S = 0; S < Cols.Num(); ++S)
				{
					uint8* Px = &Pal[(S * 16) * 4];
					Px[0] = C5(Cols[S], 1);
					Px[1] = C5(Cols[S], 6);
					Px[2] = C5(Cols[S], 11);
					Px[3] = (Cols[S] & 1) ? 255 : 0;
				}
				MID->SetTextureParameterValue(TEXT("BloodIndex"), UnrolledTexture(Mesh, N, Mask, TEXT("T_AKI_BloodIndex"), Layout));
				MID->SetTextureParameterValue(TEXT("BloodPalette"), MakeTexture(Mesh, 16, Cols.Num(), PF_B8G8R8A8, Pal, true, true, TEXT("T_AKI_BloodPalette")));
				MID->SetScalarParameterValue(TEXT("HasBlood"), 1.f);
			}
		}
		else if (BloodPos != INDEX_NONE && Blood.Images.IsValidIndex(BloodPos) && Blood.States.Num() > 0)
		{
			const TArray<uint8> Mask = Builder.DecalMask(N, Blood.Images[BloodPos], Blood.States.Last().Ids.IsValidIndex(BloodPos) ? Blood.States.Last().Ids[BloodPos] : 0, 0);
			if (Mask.Num() == N.W * N.H)
			{
				TArray<uint8> Pal;
				Pal.SetNumZeroed(16 * Blood.States.Num() * 4);
				for (int32 S = 0; S < Blood.States.Num(); ++S)
				{
					const TArray<uint8>* P = Blood.States[S].Ids.IsValidIndex(BloodPos) ? Library.File(Blood.States[S].Ids[BloodPos]) : nullptr;
					for (int32 E = 0; P && E < 16 && 2 * E + 1 < P->Num(); ++E)
					{
						const uint16 V = uint16(((*P)[2 * E] << 8) | (*P)[2 * E + 1]);
						uint8* Px = &Pal[(S * 16 + E) * 4];
						Px[0] = C5(V, 1);
						Px[1] = C5(V, 6);
						Px[2] = C5(V, 11);
						Px[3] = (V & 1) ? 255 : 0;
					}
				}
				MID->SetTextureParameterValue(TEXT("BloodIndex"), UnrolledTexture(Mesh, N, Mask, TEXT("T_AKI_BloodIndex")));
				MID->SetTextureParameterValue(TEXT("BloodPalette"), MakeTexture(Mesh, 16, Blood.States.Num(), PF_B8G8R8A8, Pal, true, true, TEXT("T_AKI_BloodPalette")));
				MID->SetScalarParameterValue(TEXT("HasBlood"), 1.f);
			}
		}
		Mats[I].MaterialInterface = MID;
		++Dressed;
	}
	UE_LOG(LogNMAkiBody, Log, TEXT("NMAKI body %s: %d parts, %d sections dressed, %.1f ms"), *Key.Right(12), Sources.Num(), Dressed,
		(FPlatformTime::Seconds() - T0) * 1000.0);
	return Mesh;
}
