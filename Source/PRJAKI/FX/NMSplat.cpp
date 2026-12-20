#include "FX/NMSplat.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ImageCore.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "ProceduralMeshComponent.h"
#include "StaticMeshResources.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMSplat, Log, All);

namespace
{
	const FName SkinTag(TEXT("NMSplatSkin"));

	FVector3f Perpendicular(const FVector3f& N)
	{
		const FVector3f Ref = FMath::Abs(N.Z) < 0.9f ? FVector3f::UpVector : FVector3f::ForwardVector;
		return FVector3f::CrossProduct(N, Ref).GetSafeNormal();
	}

	FORCEINLINE float Facing(const FVector3f& TexelNormal, const FVector3f& StampNormal)
	{
		return FMath::Clamp(FVector3f::DotProduct(TexelNormal, StampNormal) * 2.5f + 0.25f, 0.f, 1.f);
	}

	FORCEINLINE float Edge(const FVector2f& A, const FVector2f& B, const FVector2f& P)
	{
		return (B.X - A.X) * (P.Y - A.Y) - (B.Y - A.Y) * (P.X - A.X);
	}

	struct FMeshData
	{
		TArray<FVector3f> Positions;
		TArray<FVector3f> Normals;
		TArray<uint32> Indices;
		const FStaticMeshVertexBuffer* VertexBuffer = nullptr;
		FVector3f Scale = FVector3f::OneVector;
	};

	bool ReadMesh(const UStaticMeshComponent* Component, FMeshData& Out)
	{
		const UStaticMesh* Mesh = Component ? Component->GetStaticMesh() : nullptr;
		const FStaticMeshRenderData* RenderData = Mesh ? Mesh->GetRenderData() : nullptr;
		if (!RenderData || RenderData->LODResources.Num() == 0)
		{
			return false;
		}
		const FStaticMeshLODResources& LOD = RenderData->LODResources[0];
		const FPositionVertexBuffer& PositionBuffer = LOD.VertexBuffers.PositionVertexBuffer;
		const FStaticMeshVertexBuffer& VertexBuffer = LOD.VertexBuffers.StaticMeshVertexBuffer;
		const FIndexArrayView IndexView = LOD.IndexBuffer.GetArrayView();

		// Cooked builds only keep CPU vertex data for meshes with bAllowCPUAccess.
		if (PositionBuffer.GetNumVertices() == 0 || !PositionBuffer.GetVertexData() || !VertexBuffer.GetTangentData() || !VertexBuffer.GetTexCoordData() || IndexView.Num() < 3)
		{
			UE_LOG(LogNMSplat, Warning, TEXT("NMSPLAT %s has no CPU mesh data (enable Allow CPU Access on %s): it cannot take paint"), *GetNameSafe(Component), *GetNameSafe(Mesh));
			return false;
		}

		Out.VertexBuffer = &VertexBuffer;
		Out.Scale = FVector3f(Component->GetComponentScale());
		const int32 NumVertices = PositionBuffer.GetNumVertices();
		Out.Positions.SetNumUninitialized(NumVertices);
		Out.Normals.SetNumUninitialized(NumVertices);
		for (int32 Vertex = 0; Vertex < NumVertices; ++Vertex)
		{
			Out.Positions[Vertex] = PositionBuffer.VertexPosition(Vertex) * Out.Scale;
			const FVector4f TangentZ = VertexBuffer.VertexTangentZ(Vertex);
			Out.Normals[Vertex] = (FVector3f(TangentZ) / Out.Scale).GetSafeNormal();
		}
		Out.Indices.SetNumUninitialized(IndexView.Num());
		for (int32 Index = 0; Index < IndexView.Num(); ++Index)
		{
			Out.Indices[Index] = IndexView[Index];
		}
		return true;
	}

	bool CopyImage(FImage& Image, FNMSplatImage& Out)
	{
		if (Image.SizeX <= 0 || Image.SizeY <= 0)
		{
			return false;
		}
		Image.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		const TArrayView64<const FColor> Pixels = const_cast<const FImage&>(Image).AsBGRA8();
		Out.Width = Image.SizeX;
		Out.Height = Image.SizeY;
		Out.Pixels.SetNumUninitialized(Out.Width * Out.Height);
		FMemory::Memcpy(Out.Pixels.GetData(), Pixels.GetData(), size_t(Out.Width) * Out.Height * sizeof(FColor));
		return true;
	}
}

FLinearColor FNMSplatImage::Sample(float U, float V) const
{
	const float X = FMath::Clamp(U * Width - 0.5f, 0.f, float(Width - 1));
	const float Y = FMath::Clamp(V * Height - 0.5f, 0.f, float(Height - 1));
	const int32 X0 = FMath::FloorToInt(X), Y0 = FMath::FloorToInt(Y);
	const int32 X1 = FMath::Min(X0 + 1, Width - 1), Y1 = FMath::Min(Y0 + 1, Height - 1);
	const float FX = X - X0, FY = Y - Y0;
	auto At = [this](int32 PX, int32 PY)
	{
		// premultiplied, so an empty texel's colour doesn't bleed into its neighbours
		const FColor& C = Pixels[PY * Width + PX];
		const float A = C.A / 255.f;
		return FLinearColor(C.R / 255.f * A, C.G / 255.f * A, C.B / 255.f * A, A);
	};
	const FLinearColor P = FMath::Lerp(FMath::Lerp(At(X0, Y0), At(X1, Y0), FX), FMath::Lerp(At(X0, Y1), At(X1, Y1), FX), FY);
	return P.A > 1e-4f ? FLinearColor(P.R / P.A, P.G / P.A, P.B / P.A, P.A) : FLinearColor(0.f, 0.f, 0.f, 0.f);
}

bool FNMSplatImage::FromTexture(const UTexture2D* Texture, FNMSplatImage& Out)
{
	Out = FNMSplatImage();
	if (!Texture)
	{
		return false;
	}
#if WITH_EDITOR
	{
		FImage Image;
		if (const_cast<UTexture2D*>(Texture)->Source.IsValid() && const_cast<UTexture2D*>(Texture)->Source.GetMipImage(Image, 0) && CopyImage(Image, Out))
		{
			return true;
		}
	}
#endif
	const FSharedImageConstRef Cpu = Texture->GetCPUCopy();
	if (Cpu.IsValid())
	{
		FImage Image;
		Cpu->CopyTo(Image, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		if (CopyImage(Image, Out))
		{
			return true;
		}
	}
	UE_LOG(LogNMSplat, Warning, TEXT("NMSPLAT %s has no CPU pixels (set the texture's Availability to CPU): it cannot stamp"), *GetNameSafe(Texture));
	return false;
}

bool UNMSplatSurface::Build(UStaticMeshComponent* InComponent, float TexelSize, int32 MinResolution, int32 MaxResolution)
{
	FMeshData Data;
	if (!ReadMesh(InComponent, Data))
	{
		return false;
	}
	bReadMesh = true;
	Component = InComponent;
	UStaticMesh* Mesh = InComponent->GetStaticMesh();
	const FStaticMeshVertexBuffer& VertexBuffer = *Data.VertexBuffer;

	// The lightmap layout is the one UV set made not to overlap; a mesh without one uses UV 0.
	UVChannel = Mesh->GetLightMapCoordinateIndex();
	if (UVChannel < 0 || UVChannel >= int32(VertexBuffer.GetNumTexCoords()) || UVChannel > 3)
	{
		UVChannel = 0;
	}

	BuiltScale = InComponent->GetComponentScale();
	const TArray<FVector3f>& Positions = Data.Positions;
	const TArray<FVector3f>& Normals = Data.Normals;
	const TArray<uint32>& Indices = Data.Indices;
	TArray<FVector2f> UVs;
	UVs.SetNumUninitialized(Positions.Num());
	for (int32 Vertex = 0; Vertex < Positions.Num(); ++Vertex)
	{
		UVs[Vertex] = VertexBuffer.GetVertexUV(Vertex, UVChannel);
	}

	double Area = 0.0;
	double UVArea = 0.0;
	FBox2f UVBounds(ForceInit);
	for (int32 Tri = 0; Tri + 2 < Indices.Num(); Tri += 3)
	{
		const FVector3f& P0 = Positions[Indices[Tri]];
		const FVector3f& P1 = Positions[Indices[Tri + 1]];
		const FVector3f& P2 = Positions[Indices[Tri + 2]];
		Area += 0.5 * FVector3f::CrossProduct(P1 - P0, P2 - P0).Size();

		const FVector2f& T0 = UVs[Indices[Tri]];
		const FVector2f& T1 = UVs[Indices[Tri + 1]];
		const FVector2f& T2 = UVs[Indices[Tri + 2]];
		UVArea += 0.5 * FMath::Abs(FVector2f::CrossProduct(T1 - T0, T2 - T0));
		UVBounds += T0;
		UVBounds += T1;
		UVBounds += T2;
	}
	if (Area <= 1.0 || UVArea <= 1e-6)
	{
		return false;
	}
	// A layout outside the 0..1 square repeats (a tiled texture's UVs): it cannot hold paint.
	if (UVBounds.Min.X < -0.01f || UVBounds.Min.Y < -0.01f || UVBounds.Max.X > 1.01f || UVBounds.Max.Y > 1.01f)
	{
		UE_LOG(LogNMSplat, Log, TEXT("NMSPLAT %s: UV%d of %s leaves the 0..1 square (%.2f..%.2f, %.2f..%.2f): no layout to paint into"),
			*GetNameSafe(InComponent), UVChannel, *GetNameSafe(Mesh), UVBounds.Min.X, UVBounds.Max.X, UVBounds.Min.Y, UVBounds.Max.Y);
		return false;
	}

	const double WantedSide = FMath::Sqrt(Area / UVArea) / FMath::Max(0.1f, TexelSize);
	Resolution = FMath::Clamp(int32(FMath::RoundUpToPowerOfTwo(uint32(FMath::Max(1.0, FMath::CeilToDouble(WantedSide))))), MinResolution, MaxResolution);
	TexelWorldSize = float(FMath::Sqrt(Area / (UVArea * double(Resolution) * Resolution)));

	const int32 NumTexels = Resolution * Resolution;
	TexelPositions.SetNumZeroed(NumTexels);
	TexelNormals.SetNumZeroed(NumTexels);
	TexelFlags.SetNumZeroed(NumTexels);
	Paint.SetNumZeroed(NumTexels);
	SurfaceTexels = 0;
	PaintedTexels = 0;

	if (!Rasterize(Positions, Normals, UVs, Indices))
	{
		Resolution = 0;
		return false;
	}
	Dilate(2);
	BuildGrid();

	UE_LOG(LogNMSplat, Log, TEXT("NMSPLAT %s unwrapped at %dx%d (%.2f cm / texel, UV%d, %d surface texels)"),
		*GetNameSafe(InComponent), Resolution, Resolution, TexelWorldSize, UVChannel, SurfaceTexels);
	return SurfaceTexels > 0;
}

bool UNMSplatSurface::BuildPlanar(UStaticMeshComponent* InComponent, float TexelSize, int32 TileResolution, int32 Axis, FIntPoint Tile)
{
	FMeshData Data;
	if (TileResolution < 8 || TexelSize <= 0.f || !ReadMesh(InComponent, Data))
	{
		return false;
	}
	bReadMesh = true;
	bPlanar = true;
	Component = InComponent;
	UVChannel = 0;
	BuiltScale = InComponent->GetComponentScale();
	Resolution = TileResolution;
	TexelWorldSize = TexelSize;

	const int32 A = FMath::Clamp(Axis / 2, 0, 2);
	const int32 IU = (A + 1) % 3;
	const int32 IV = (A + 2) % 3;
	const float Sign = (Axis & 1) ? -1.f : 1.f;
	const float Side = Resolution * TexelSize;
	const FVector2f Origin(Tile.X * Side, Tile.Y * Side);
	const float Res = float(Resolution);

	const int32 NumTexels = Resolution * Resolution;
	TexelPositions.SetNumZeroed(NumTexels);
	TexelNormals.SetNumZeroed(NumTexels);
	TexelFlags.SetNumZeroed(NumTexels);
	Paint.SetNumZeroed(NumTexels);
	SurfaceTexels = 0;
	PaintedTexels = 0;
	SkinVertices.Reset();
	SkinNormals.Reset();
	SkinUVs.Reset();
	SkinTriangles.Reset();
	TArray<float> Depth;
	Depth.Init(-BIG_NUMBER, NumTexels);

	struct FClipVertex
	{
		FVector3f P;
		FVector3f N;
	};
	TArray<FClipVertex, TInlineAllocator<12>> Poly, Next;
	auto Clip = [&Poly, &Next](int32 Coord, float Limit, float Keep)
	{
		Next.Reset();
		for (int32 Index = 0; Index < Poly.Num(); ++Index)
		{
			const FClipVertex& Cur = Poly[Index];
			const FClipVertex& Nxt = Poly[(Index + 1) % Poly.Num()];
			const float DC = (Cur.P[Coord] - Limit) * Keep;
			const float DN = (Nxt.P[Coord] - Limit) * Keep;
			if (DC >= 0.f)
			{
				Next.Add(Cur);
			}
			if ((DC >= 0.f) != (DN >= 0.f))
			{
				const float T = DC / (DC - DN);
				Next.Add({ FMath::Lerp(Cur.P, Nxt.P, T), FMath::Lerp(Cur.N, Nxt.N, T) });
			}
		}
		Swap(Poly, Next);
	};

	for (int32 Tri = 0; Tri + 2 < Data.Indices.Num(); Tri += 3)
	{
		const uint32 I0 = Data.Indices[Tri];
		const uint32 I1 = Data.Indices[Tri + 1];
		const uint32 I2 = Data.Indices[Tri + 2];
		const FVector3f FaceNormal = (Data.Normals[I0] + Data.Normals[I1] + Data.Normals[I2]).GetSafeNormal();
		if (FaceNormal[A] * Sign < 0.5f)
		{
			continue;
		}
		const FVector3f& P0 = Data.Positions[I0];
		const FVector3f& P1 = Data.Positions[I1];
		const FVector3f& P2 = Data.Positions[I2];
		const FVector2f T0 = (FVector2f(P0[IU], P0[IV]) - Origin) / TexelSize;
		const FVector2f T1 = (FVector2f(P1[IU], P1[IV]) - Origin) / TexelSize;
		const FVector2f T2 = (FVector2f(P2[IU], P2[IV]) - Origin) / TexelSize;
		if (FMath::Max3(T0.X, T1.X, T2.X) < 0.f || FMath::Min3(T0.X, T1.X, T2.X) > Res || FMath::Max3(T0.Y, T1.Y, T2.Y) < 0.f || FMath::Min3(T0.Y, T1.Y, T2.Y) > Res)
		{
			continue;
		}
		const float Area2 = Edge(T0, T1, T2);
		if (FMath::Abs(Area2) < 1e-8f)
		{
			continue;
		}

		const int32 MinX = FMath::Clamp(FMath::FloorToInt(FMath::Min3(T0.X, T1.X, T2.X)), 0, Resolution - 1);
		const int32 MaxX = FMath::Clamp(FMath::CeilToInt(FMath::Max3(T0.X, T1.X, T2.X)), 0, Resolution - 1);
		const int32 MinY = FMath::Clamp(FMath::FloorToInt(FMath::Min3(T0.Y, T1.Y, T2.Y)), 0, Resolution - 1);
		const int32 MaxY = FMath::Clamp(FMath::CeilToInt(FMath::Max3(T0.Y, T1.Y, T2.Y)), 0, Resolution - 1);
		for (int32 Y = MinY; Y <= MaxY; ++Y)
		{
			for (int32 X = MinX; X <= MaxX; ++X)
			{
				const FVector2f Pixel(X + 0.5f, Y + 0.5f);
				const float W0 = Edge(T1, T2, Pixel) / Area2;
				const float W1 = Edge(T2, T0, Pixel) / Area2;
				const float W2 = 1.f - W0 - W1;
				if (W0 < -1e-4f || W1 < -1e-4f || W2 < -1e-4f)
				{
					continue;
				}
				const int32 Index = Y * Resolution + X;
				const FVector3f Position = P0 * W0 + P1 * W1 + P2 * W2;
				const float Height = Position[A] * Sign;
				const bool bTaken = (TexelFlags[Index] & Texel_Surface) != 0;
				if (bTaken && Height <= Depth[Index])
				{
					continue;
				}
				Depth[Index] = Height;
				TexelPositions[Index] = Position;
				TexelNormals[Index] = (Data.Normals[I0] * W0 + Data.Normals[I1] * W1 + Data.Normals[I2] * W2).GetSafeNormal();
				TexelFlags[Index] = Texel_Surface;
				SurfaceTexels += bTaken ? 0 : 1;
			}
		}

		Poly.Reset();
		Poly.Add({ P0, Data.Normals[I0] });
		Poly.Add({ P1, Data.Normals[I1] });
		Poly.Add({ P2, Data.Normals[I2] });
		Clip(IU, Origin.X, 1.f);
		Clip(IU, Origin.X + Side, -1.f);
		Clip(IV, Origin.Y, 1.f);
		Clip(IV, Origin.Y + Side, -1.f);
		if (Poly.Num() >= 3)
		{
			const int32 Base = SkinVertices.Num();
			for (const FClipVertex& V : Poly)
			{
				SkinVertices.Add(FVector(V.P / Data.Scale));
				SkinNormals.Add(FVector((V.N * Data.Scale).GetSafeNormal()));
				SkinUVs.Add(FVector2D((V.P[IU] - Origin.X) / Side, (V.P[IV] - Origin.Y) / Side));
			}
			for (int32 Corner = 1; Corner + 1 < Poly.Num(); ++Corner)
			{
				SkinTriangles.Add(Base);
				SkinTriangles.Add(Base + Corner);
				SkinTriangles.Add(Base + Corner + 1);
			}
		}
	}

	if (SurfaceTexels == 0 || SkinTriangles.Num() == 0)
	{
		Resolution = 0;
		TexelPositions.Empty();
		TexelNormals.Empty();
		TexelFlags.Empty();
		Paint.Empty();
		return false;
	}
	Dilate(2);
	BuildGrid();
	UE_LOG(LogNMSplat, Log, TEXT("NMSPLAT %s tile (%d, %d) along axis %d: %dx%d at %.2f cm / texel, %d surface texels, %d skin triangles"),
		*GetNameSafe(InComponent), Tile.X, Tile.Y, Axis, Resolution, Resolution, TexelWorldSize, SurfaceTexels, SkinTriangles.Num() / 3);
	return true;
}

bool UNMSplatSurface::Rasterize(const TArray<FVector3f>& Positions, const TArray<FVector3f>& Normals, const TArray<FVector2f>& UVs, const TArray<uint32>& Indices)
{
	const float Res = float(Resolution);
	const float OverlapDistance = TexelWorldSize * 3.f;
	int32 Overlapping = 0;

	for (int32 Tri = 0; Tri + 2 < Indices.Num(); Tri += 3)
	{
		const uint32 I0 = Indices[Tri];
		const uint32 I1 = Indices[Tri + 1];
		const uint32 I2 = Indices[Tri + 2];
		const FVector2f T0 = UVs[I0] * Res;
		const FVector2f T1 = UVs[I1] * Res;
		const FVector2f T2 = UVs[I2] * Res;

		const float Area2 = Edge(T0, T1, T2);
		if (FMath::Abs(Area2) < 1e-8f)
		{
			continue;
		}

		const int32 MinX = FMath::Clamp(FMath::FloorToInt(FMath::Min3(T0.X, T1.X, T2.X)), 0, Resolution - 1);
		const int32 MaxX = FMath::Clamp(FMath::CeilToInt(FMath::Max3(T0.X, T1.X, T2.X)), 0, Resolution - 1);
		const int32 MinY = FMath::Clamp(FMath::FloorToInt(FMath::Min3(T0.Y, T1.Y, T2.Y)), 0, Resolution - 1);
		const int32 MaxY = FMath::Clamp(FMath::CeilToInt(FMath::Max3(T0.Y, T1.Y, T2.Y)), 0, Resolution - 1);

		for (int32 Y = MinY; Y <= MaxY; ++Y)
		{
			for (int32 X = MinX; X <= MaxX; ++X)
			{
				const FVector2f Pixel(X + 0.5f, Y + 0.5f);
				const float W0 = Edge(T1, T2, Pixel) / Area2;
				const float W1 = Edge(T2, T0, Pixel) / Area2;
				const float W2 = 1.f - W0 - W1;
				if (W0 < -1e-4f || W1 < -1e-4f || W2 < -1e-4f)
				{
					continue;
				}

				const int32 Index = Y * Resolution + X;
				const FVector3f Position = Positions[I0] * W0 + Positions[I1] * W1 + Positions[I2] * W2;

				if (TexelFlags[Index] & Texel_Surface)
				{
					// Two far-apart triangles share this texel: the layout overlaps (paint would mirror there).
					if (FVector3f::Dist(TexelPositions[Index], Position) > OverlapDistance)
					{
						++Overlapping;
					}
					continue;
				}

				TexelPositions[Index] = Position;
				TexelNormals[Index] = (Normals[I0] * W0 + Normals[I1] * W1 + Normals[I2] * W2).GetSafeNormal();
				TexelFlags[Index] = Texel_Surface;
				++SurfaceTexels;
			}
		}
	}

	if (Overlapping > SurfaceTexels / 50)
	{
		UE_LOG(LogNMSplat, Log, TEXT("NMSPLAT %s: UV%d overlaps itself (%d of %d texels): no layout to paint into"),
			*GetNameSafe(Component.Get()), UVChannel, Overlapping, SurfaceTexels);
		return false;
	}
	return true;
}

void UNMSplatSurface::Dilate(int32 Iterations)
{
	static const FIntPoint Neighbours[] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1} };

	for (int32 Pass = 0; Pass < Iterations; ++Pass)
	{
		const TArray<uint8> Source = TexelFlags;
		for (int32 Y = 0; Y < Resolution; ++Y)
		{
			for (int32 X = 0; X < Resolution; ++X)
			{
				const int32 Index = Y * Resolution + X;
				if (Source[Index] != 0)
				{
					continue;
				}
				for (const FIntPoint& Offset : Neighbours)
				{
					const int32 NX = X + Offset.X;
					const int32 NY = Y + Offset.Y;
					if (NX < 0 || NY < 0 || NX >= Resolution || NY >= Resolution)
					{
						continue;
					}
					const int32 From = NY * Resolution + NX;
					if (Source[From] != 0)
					{
						TexelPositions[Index] = TexelPositions[From];
						TexelNormals[Index] = TexelNormals[From];
						TexelFlags[Index] = Texel_Padding;
						break;
					}
				}
			}
		}
	}
}

void UNMSplatSurface::BuildGrid()
{
	CellSize = FMath::Max(12.f, TexelWorldSize * 6.f);
	Grid.Reset();
	for (int32 Index = 0; Index < TexelFlags.Num(); ++Index)
	{
		if (TexelFlags[Index] != 0)
		{
			const FVector3f& P = TexelPositions[Index];
			Grid.FindOrAdd(FIntVector(FMath::FloorToInt(P.X / CellSize), FMath::FloorToInt(P.Y / CellSize), FMath::FloorToInt(P.Z / CellSize))).Add(Index);
		}
	}
}

bool UNMSplatSurface::NeedsRebuild() const
{
	const UStaticMeshComponent* C = Component.Get();
	return C && !C->GetComponentScale().Equals(BuiltScale, 0.001);
}

template <typename FunctorType>
void UNMSplatSurface::ForEachTexelInBox(const FBox3f& Box, FunctorType&& Visit) const
{
	const FIntVector Min(FMath::FloorToInt(Box.Min.X / CellSize), FMath::FloorToInt(Box.Min.Y / CellSize), FMath::FloorToInt(Box.Min.Z / CellSize));
	const FIntVector Max(FMath::FloorToInt(Box.Max.X / CellSize), FMath::FloorToInt(Box.Max.Y / CellSize), FMath::FloorToInt(Box.Max.Z / CellSize));
	for (int32 Z = Min.Z; Z <= Max.Z; ++Z)
	{
		for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
		{
			for (int32 X = Min.X; X <= Max.X; ++X)
			{
				if (const TArray<int32>* Cell = Grid.Find(FIntVector(X, Y, Z)))
				{
					for (const int32 Index : *Cell)
					{
						Visit(Index);
					}
				}
			}
		}
	}
}

void UNMSplatSurface::MarkTexelChanged(int32 Index)
{
	const int32 X = Index % Resolution;
	const int32 Y = Index / Resolution;
	ChangedMin.X = FMath::Min(ChangedMin.X, X);
	ChangedMin.Y = FMath::Min(ChangedMin.Y, Y);
	ChangedMax.X = FMath::Max(ChangedMax.X, X);
	ChangedMax.Y = FMath::Max(ChangedMax.Y, Y);
}

int32 UNMSplatSurface::ApplyStamp(const FNMSplatStamp& Stamp)
{
	const UStaticMeshComponent* C = Component.Get();
	if (!C || Resolution == 0 || !Stamp.Image || !Stamp.Image->IsValid() || Stamp.Size <= 0.f)
	{
		return 0;
	}

	const FTransform& Transform = C->GetComponentTransform();
	const FVector3f Center(Transform.InverseTransformPositionNoScale(Stamp.Location));
	FVector3f Normal = FVector3f(Transform.InverseTransformVectorNoScale(Stamp.Normal)).GetSafeNormal();
	if (Normal.IsNearlyZero())
	{
		Normal = FVector3f::UpVector;
	}

	// World-anchored tangent frame, so the same stamp lands the same way on every surface it touches.
	const FVector3f WorldNormal = FVector3f(Stamp.Normal).GetSafeNormal();
	const FVector3f WorldTangent = Perpendicular(WorldNormal.IsNearlyZero() ? FVector3f::UpVector : WorldNormal);
	const FVector3f Tangent0 = FVector3f(Transform.InverseTransformVectorNoScale(FVector(WorldTangent))).GetSafeNormal();
	const FVector3f Bitangent0 = FVector3f::CrossProduct(Normal, Tangent0);
	float Sin, Cos;
	FMath::SinCos(&Sin, &Cos, FMath::DegreesToRadians(Stamp.Rotation));
	const FVector3f AxisU = Tangent0 * Cos + Bitangent0 * Sin;
	const FVector3f AxisV = Bitangent0 * Cos - Tangent0 * Sin;

	const float Half = Stamp.Size * 0.5f;
	const float Reach = Half * 1.4143f;
	const float MaxHeight = FMath::Max(Half * 0.5f, TexelWorldSize * 2.f);
	const float Opacity = FMath::Clamp(Stamp.Opacity, 0.f, 1.f);
	int32 Changed = 0;

	ForEachTexelInBox(FBox3f(Center - FVector3f(Reach), Center + FVector3f(Reach)), [&](int32 Index)
	{
		const FVector3f V = TexelPositions[Index] - Center;
		const float Height = FVector3f::DotProduct(V, Normal);
		if (FMath::Abs(Height) > MaxHeight)
		{
			return;
		}
		const float U = FVector3f::DotProduct(V, AxisU) / Stamp.Size + 0.5f;
		const float W = FVector3f::DotProduct(V, AxisV) / Stamp.Size + 0.5f;
		if (U < 0.f || U > 1.f || W < 0.f || W > 1.f)
		{
			return;
		}
		const FLinearColor Src = Stamp.Image->Sample(U, W);
		const float A = Src.A * Opacity * Facing(TexelNormals[Index], Normal);
		if (A <= 1.f / 512.f)
		{
			return;
		}

		// Blended in display space, as the PS2 blends its framebuffer bytes. Premultiplied, so filtering doesn't darken toward empty texels.
		FColor& Dst = Paint[Index];
		const float Keep = 1.f - A;
		const FColor New(
			uint8(FMath::Clamp(FMath::RoundToInt(Dst.R * Keep + Src.R * A * 255.f), 0, 255)),
			uint8(FMath::Clamp(FMath::RoundToInt(Dst.G * Keep + Src.G * A * 255.f), 0, 255)),
			uint8(FMath::Clamp(FMath::RoundToInt(Dst.B * Keep + Src.B * A * 255.f), 0, 255)),
			uint8(FMath::Clamp(FMath::RoundToInt(Dst.A * Keep + A * 255.f), 0, 255)));
		if (New != Dst)
		{
			if (Dst.A == 0 && New.A != 0)
			{
				++PaintedTexels;
			}
			Dst = New;
			MarkTexelChanged(Index);
			++Changed;
		}
	});
	return Changed;
}

void UNMSplatSurface::Release()
{
	if (Skin)
	{
		Skin->DestroyComponent();
		Skin = nullptr;
	}
	PaintTexture = nullptr;
	SkinMaterialInstance = nullptr;
}

void UNMSplatSurface::Clear()
{
	if (PaintedTexels == 0)
	{
		return;
	}
	for (FColor& P : Paint)
	{
		P = FColor(0, 0, 0, 0);
	}
	PaintedTexels = 0;
	ChangedMin = FIntPoint(0, 0);
	ChangedMax = FIntPoint(Resolution - 1, Resolution - 1);
}

void UNMSplatSurface::CreateRenderResources(UMaterialInterface* SkinMaterial, float SkinInflate)
{
	UStaticMeshComponent* C = Component.Get();
	AActor* Owner = C ? C->GetOwner() : nullptr;
	if (!Owner || !SkinMaterial)
	{
		return;
	}

	PaintTexture = UTexture2D::CreateTransient(Resolution, Resolution, PF_B8G8R8A8, NAME_None);
	PaintTexture->SRGB = false;
	PaintTexture->Filter = TF_Bilinear;
	PaintTexture->AddressX = TA_Clamp;
	PaintTexture->AddressY = TA_Clamp;
	PaintTexture->NeverStream = true;
	{
		FTexture2DMipMap& Mip = PaintTexture->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memzero(Data, size_t(Resolution) * Resolution * sizeof(FColor));
		Mip.BulkData.Unlock();
	}
	PaintTexture->UpdateResource();

	SkinMaterialInstance = UMaterialInstanceDynamic::Create(SkinMaterial, this);
	SkinMaterialInstance->SetTextureParameterValue(TEXT("Paint"), PaintTexture);
	SkinMaterialInstance->SetScalarParameterValue(TEXT("UVChannel"), float(UVChannel));
	SkinMaterialInstance->SetScalarParameterValue(TEXT("Inflate"), SkinInflate);

	auto Prepare = [C](UMeshComponent* Mesh)
	{
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCastShadow(false);
		Mesh->bReceivesDecals = false;
		Mesh->bUseAsOccluder = false;
		Mesh->SetCanEverAffectNavigation(false);
		// under every other translucent thing: the paint lies on the surface, and sprays and shadows pass in front of it
		Mesh->TranslucencySortPriority = -1;
		Mesh->ComponentTags.Add(SkinTag);
		Mesh->SetupAttachment(C);
		Mesh->RegisterComponent();
		Mesh->SetRelativeTransform(FTransform::Identity);
	};
	if (bPlanar)
	{
		UProceduralMeshComponent* Faces = NewObject<UProceduralMeshComponent>(Owner, MakeUniqueObjectName(Owner, UProceduralMeshComponent::StaticClass(), TEXT("SplatSkin")), RF_Transient);
		Faces->bUseAsyncCooking = false;
		Prepare(Faces);
		Faces->CreateMeshSection(0, SkinVertices, SkinTriangles, SkinNormals, SkinUVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		Faces->SetMaterial(0, SkinMaterialInstance);
		Skin = Faces;
		SkinVertices.Empty();
		SkinNormals.Empty();
		SkinUVs.Empty();
		SkinTriangles.Empty();
	}
	else
	{
		UStaticMeshComponent* Copy = NewObject<UStaticMeshComponent>(Owner, MakeUniqueObjectName(Owner, UStaticMeshComponent::StaticClass(), TEXT("SplatSkin")), RF_Transient);
		Copy->SetStaticMesh(C->GetStaticMesh());
		Copy->SetForceDisableNanite(true);
		Prepare(Copy);
		for (int32 Slot = 0; Slot < C->GetNumMaterials(); ++Slot)
		{
			Copy->SetMaterial(Slot, SkinMaterialInstance);
		}
		Skin = Copy;
	}

	ChangedMin = FIntPoint(0, 0);
	ChangedMax = FIntPoint(Resolution - 1, Resolution - 1);
}

void UNMSplatSurface::FlushRendering(UMaterialInterface* SkinMaterial, float SkinInflate)
{
	if (!FApp::CanEverRender())
	{
		ChangedMin = FIntPoint(MAX_int32);
		ChangedMax = FIntPoint(MIN_int32);
		return;
	}

	if (!PaintTexture)
	{
		if (!HasPaint())
		{
			return;
		}
		CreateRenderResources(SkinMaterial, SkinInflate);
		if (!PaintTexture)
		{
			return;
		}
	}

	if (ChangedMin.X <= ChangedMax.X && ChangedMin.Y <= ChangedMax.Y)
	{
		const int32 Width = ChangedMax.X - ChangedMin.X + 1;
		const int32 Height = ChangedMax.Y - ChangedMin.Y + 1;
		FColor* Pixels = new FColor[size_t(Width) * Height];
		for (int32 Y = 0; Y < Height; ++Y)
		{
			FMemory::Memcpy(Pixels + size_t(Y) * Width, &Paint[(ChangedMin.Y + Y) * Resolution + ChangedMin.X], size_t(Width) * sizeof(FColor));
		}

		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(ChangedMin.X, ChangedMin.Y, 0, 0, Width, Height);
		PaintTexture->UpdateTextureRegions(0, 1, Region, Width * sizeof(FColor), sizeof(FColor), reinterpret_cast<uint8*>(Pixels),
			[](uint8* Data, const FUpdateTextureRegion2D* Regions)
			{
				delete[] reinterpret_cast<FColor*>(Data);
				delete Regions;
			});

		ChangedMin = FIntPoint(MAX_int32);
		ChangedMax = FIntPoint(MIN_int32);
	}

	if (Skin)
	{
		Skin->SetVisibility(HasPaint());
	}
}

void UNMSplatSystem::Setup(UWorld* InWorld)
{
	World = InWorld;
	SkinMaterial = LoadObject<UMaterialInterface>(nullptr, NMPaths::SurfaceSplatMaterial, nullptr, LOAD_NoWarn);
	if (!SkinMaterial)
	{
		UE_LOG(LogNMSplat, Warning, TEXT("NMSPLAT M_NM_SurfaceSplat not built (Scripts/prjaki_def_jam_blood.py): stamps are kept but not drawn"));
	}
}

void UNMSplatSystem::Register(UStaticMeshComponent* Component, bool bBuildNow)
{
	if (!Component || Component->ComponentHasTag(SkinTag) || Candidates.Contains(Component))
	{
		return;
	}
	Candidates.Add(Component);
	if (bBuildNow)
	{
		GetOrCreateSurface(Component);
	}
}

UNMSplatSurface* UNMSplatSystem::GetOrCreateSurface(UStaticMeshComponent* Component)
{
	if (!Component)
	{
		return nullptr;
	}
	const TObjectKey<UStaticMeshComponent> Key(Component);
	if (UNMSplatSurface** Found = SurfaceMap.Find(Key))
	{
		if (!(*Found)->NeedsRebuild())
		{
			return *Found;
		}
		(*Found)->Release();
		Surfaces.Remove(*Found);
		SurfaceMap.Remove(Key);
	}
	if (Unsupported.Contains(Key) || Planar.Contains(Key))
	{
		return nullptr;
	}
	UNMSplatSurface* Surface = NewObject<UNMSplatSurface>(this);
	if (!Surface->Build(Component, TexelSize, MinResolution, MaxResolution))
	{
		if (Surface->CouldReadMesh())
		{
			Planar.Add(Key);
			UE_LOG(LogNMSplat, Log, TEXT("NMSPLAT %s takes paint by projection, in tiles of %.0f cm"), *GetNameSafe(Component), TileResolution * TexelSize);
		}
		else
		{
			Unsupported.Add(Key);
		}
		return nullptr;
	}
	Surfaces.Add(Surface);
	SurfaceMap.Add(Key, Surface);
	return Surface;
}

int32 UNMSplatSystem::Stamp(const FNMSplatStamp& InStamp)
{
	int32 Changed = 0;
	const float Reach = InStamp.Size * 0.7072f + 4.f;
	const FBoxSphereBounds StampBounds(FSphere(InStamp.Location, Reach));
	for (UStaticMeshComponent* Component : Candidates)
	{
		if (!Component || !Component->IsRegistered() || !Component->IsVisible())
		{
			continue;
		}
		if (!FBoxSphereBounds::SpheresIntersect(Component->Bounds, StampBounds) || !Component->Bounds.GetBox().Intersect(StampBounds.GetBox()))
		{
			continue;
		}
		const TObjectKey<UStaticMeshComponent> Key(Component);
		if (!Planar.Contains(Key))
		{
			if (UNMSplatSurface* Surface = GetOrCreateSurface(Component))
			{
				Changed += Surface->ApplyStamp(InStamp);
				continue;
			}
		}
		if (Planar.Contains(Key))
		{
			Changed += StampPlanar(Component, InStamp);
		}
	}
	return Changed;
}

int32 UNMSplatSystem::StampPlanar(UStaticMeshComponent* Component, const FNMSplatStamp& InStamp)
{
	const FTransform& Transform = Component->GetComponentTransform();
	const FVector3f Center(Transform.InverseTransformPositionNoScale(InStamp.Location));
	const FVector3f Normal = FVector3f(Transform.InverseTransformVectorNoScale(InStamp.Normal)).GetSafeNormal();
	int32 A = 0;
	if (FMath::Abs(Normal.Y) > FMath::Abs(Normal[A]))
	{
		A = 1;
	}
	if (FMath::Abs(Normal.Z) > FMath::Abs(Normal[A]))
	{
		A = 2;
	}
	const int32 Axis = A * 2 + (Normal[A] < 0.f ? 1 : 0);
	const int32 IU = (A + 1) % 3;
	const int32 IV = (A + 2) % 3;
	const float Side = TileResolution * TexelSize;
	const float Reach = InStamp.Size * 0.7072f + TexelSize * 2.f;
	const FIntPoint Min(FMath::FloorToInt((Center[IU] - Reach) / Side), FMath::FloorToInt((Center[IV] - Reach) / Side));
	const FIntPoint Max(FMath::FloorToInt((Center[IU] + Reach) / Side), FMath::FloorToInt((Center[IV] + Reach) / Side));

	int32 Changed = 0;
	for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
	{
		for (int32 X = Min.X; X <= Max.X; ++X)
		{
			FNMSplatTileKey Key;
			Key.Component = TObjectKey<UStaticMeshComponent>(Component);
			Key.Axis = Axis;
			Key.Tile = FIntPoint(X, Y);
			UNMSplatSurface** Found = Tiles.Find(Key);
			UNMSplatSurface* Tile = Found ? *Found : nullptr;
			if (Tile && Tile->NeedsRebuild())
			{
				Tile->Release();
				Surfaces.Remove(Tile);
				Tile = nullptr;
				Found = nullptr;
			}
			if (!Found)
			{
				Tile = NewObject<UNMSplatSurface>(this);
				if (Tile->BuildPlanar(Component, TexelSize, TileResolution, Axis, FIntPoint(X, Y)))
				{
					Surfaces.Add(Tile);
				}
				else
				{
					Tile = nullptr;
				}
				Tiles.Add(Key, Tile);
			}
			if (Tile)
			{
				Changed += Tile->ApplyStamp(InStamp);
			}
		}
	}
	return Changed;
}

bool UNMSplatSystem::FindSurfaceBelow(const FVector& Above, float MaxDrop, FVector& OutLocation, FVector& OutNormal, UStaticMeshComponent** OutComponent) const
{
	// The candidates' own triangles, not the physics scene: the ring's meshes carry no collision.
	bool bFound = false;
	float Best = MaxDrop;
	for (UStaticMeshComponent* Component : Candidates)
	{
		if (!Component || !Component->IsRegistered() || !Component->IsVisible())
		{
			continue;
		}
		const FBox Box = Component->Bounds.GetBox();
		if (Above.X < Box.Min.X || Above.X > Box.Max.X || Above.Y < Box.Min.Y || Above.Y > Box.Max.Y || Box.Max.Z < Above.Z - MaxDrop || Box.Min.Z > Above.Z)
		{
			continue;
		}
		const UStaticMesh* Mesh = Component->GetStaticMesh();
		const FStaticMeshRenderData* RenderData = Mesh ? Mesh->GetRenderData() : nullptr;
		if (!RenderData || RenderData->LODResources.Num() == 0)
		{
			continue;
		}
		const FStaticMeshLODResources& LOD = RenderData->LODResources[0];
		const FPositionVertexBuffer& Positions = LOD.VertexBuffers.PositionVertexBuffer;
		const FIndexArrayView Indices = LOD.IndexBuffer.GetArrayView();
		if (Positions.GetNumVertices() == 0 || !Positions.GetVertexData())
		{
			continue;
		}
		const FTransform& T = Component->GetComponentTransform();
		const FVector LocalStart = T.InverseTransformPosition(Above);
		const FVector LocalDir = T.InverseTransformVector(FVector(0.0, 0.0, -1.0));   // not normalised: t stays in world cm
		for (int32 Tri = 0; Tri + 2 < Indices.Num(); Tri += 3)
		{
			const FVector P0(Positions.VertexPosition(Indices[Tri]));
			const FVector P1(Positions.VertexPosition(Indices[Tri + 1]));
			const FVector P2(Positions.VertexPosition(Indices[Tri + 2]));
			const FVector E1 = P1 - P0, E2 = P2 - P0;
			const FVector H = FVector::CrossProduct(LocalDir, E2);
			const double Det = FVector::DotProduct(E1, H);
			if (FMath::Abs(Det) < 1e-12)
			{
				continue;
			}
			const double Inv = 1.0 / Det;
			const FVector S = LocalStart - P0;
			const double U = FVector::DotProduct(S, H) * Inv;
			if (U < 0.0 || U > 1.0)
			{
				continue;
			}
			const FVector Q = FVector::CrossProduct(S, E1);
			const double V = FVector::DotProduct(LocalDir, Q) * Inv;
			if (V < 0.0 || U + V > 1.0)
			{
				continue;
			}
			const double Dist = FVector::DotProduct(E2, Q) * Inv;
			if (Dist < 0.0 || Dist >= Best)
			{
				continue;
			}
			FVector N = T.TransformVectorNoScale(FVector::CrossProduct(E1, E2) / T.GetScale3D()).GetSafeNormal();
			if (N.Z < 0.0)
			{
				N = -N;
			}
			if (N.Z < 0.5)
			{
				continue;
			}
			Best = float(Dist);
			OutLocation = Above - FVector(0.0, 0.0, Dist);
			OutNormal = N;
			if (OutComponent)
			{
				*OutComponent = Component;
			}
			bFound = true;
		}
	}
	return bFound;
}

void UNMSplatSystem::ClearAll()
{
	for (UNMSplatSurface* Surface : Surfaces)
	{
		if (Surface)
		{
			Surface->Clear();
		}
	}
}

void UNMSplatSystem::UpdatePresentation()
{
	for (UNMSplatSurface* Surface : Surfaces)
	{
		if (Surface)
		{
			Surface->FlushRendering(SkinMaterial, SkinInflate);
		}
	}
}

int32 UNMSplatSystem::NumPaintedSurfaces() const
{
	int32 N = 0;
	for (const UNMSplatSurface* Surface : Surfaces)
	{
		N += Surface && Surface->HasPaint() ? 1 : 0;
	}
	return N;
}
