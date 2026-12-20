// Surface splats: paint stamped into a surface's own texture layer, with no projection and no decal (Docs/PRJAKI_DefJamBlood.md).

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "UObject/ObjectKey.h"
#include "NMSplat.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UStaticMeshComponent;
class UTexture2D;

struct FNMSplatImage
{
	int32 Width = 0;
	int32 Height = 0;
	TArray<FColor> Pixels;

	bool IsValid() const { return Width > 0 && Height > 0 && Pixels.Num() == Width * Height; }
	FLinearColor Sample(float U, float V) const;
	/** Reads the texture's top mip: its source in the editor, its CPU copy in a cooked game (the asset needs Availability = CPU). */
	static bool FromTexture(const UTexture2D* Texture, FNMSplatImage& Out);
};

struct FNMSplatStamp
{
	/** Only texels facing Normal take paint. */
	FVector Location = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
	/** cm */
	float Size = 70.f;
	/** degrees */
	float Rotation = 0.f;
	float Opacity = 1.f;
	const FNMSplatImage* Image = nullptr;
};

UCLASS(Transient)
class PRJAKI_API UNMSplatSurface : public UObject
{
	GENERATED_BODY()

public:
	/** False if the mesh has no CPU-readable LOD 0, no usable UVs, or a UV layout that overlaps itself. */
	bool Build(UStaticMeshComponent* InComponent, float TexelSize, int32 MinResolution, int32 MaxResolution);
	/** One projected tile along the component's local axis Axis (0..5: +X -X +Y -Y +Z -Z). False when no face is in the tile. */
	bool BuildPlanar(UStaticMeshComponent* InComponent, float TexelSize, int32 TileResolution, int32 Axis, FIntPoint Tile);
	bool CouldReadMesh() const { return bReadMesh; }
	int32 ApplyStamp(const FNMSplatStamp& Stamp);
	void Clear();
	void Release();
	void FlushRendering(UMaterialInterface* SkinMaterial, float SkinInflate);

	UStaticMeshComponent* GetComponent() const { return Component.Get(); }
	bool HasPaint() const { return PaintedTexels > 0; }
	int32 GetResolution() const { return Resolution; }
	int32 GetUVChannel() const { return UVChannel; }
	float GetTexelWorldSize() const { return TexelWorldSize; }
	int32 GetPaintedTexels() const { return PaintedTexels; }
	bool NeedsRebuild() const;

private:
	enum ETexelFlags : uint8
	{
		Texel_Surface = 1 << 0,
		Texel_Padding = 1 << 1
	};

	template <typename FunctorType>
	void ForEachTexelInBox(const FBox3f& Box, FunctorType&& Visit) const;
	bool Rasterize(const TArray<FVector3f>& Positions, const TArray<FVector3f>& Normals, const TArray<FVector2f>& UVs, const TArray<uint32>& Indices);
	void Dilate(int32 Iterations);
	void BuildGrid();
	void MarkTexelChanged(int32 Index);
	void CreateRenderResources(UMaterialInterface* SkinMaterial, float SkinInflate);

	TWeakObjectPtr<UStaticMeshComponent> Component;

	/** Surface space: the component's frame with its scale applied (no rotation / translation). */
	TArray<FVector3f> TexelPositions;
	TArray<FVector3f> TexelNormals;
	TArray<uint8> TexelFlags;
	/** Display values, premultiplied: colour x coverage in RGB, coverage in A. */
	TArray<FColor> Paint;

	TMap<FIntVector, TArray<int32>> Grid;
	float CellSize = 32.f;

	bool bReadMesh = false;
	bool bPlanar = false;
	TArray<FVector> SkinVertices;
	TArray<FVector> SkinNormals;
	TArray<FVector2D> SkinUVs;
	TArray<int32> SkinTriangles;

	int32 Resolution = 0;
	int32 UVChannel = 0;
	float TexelWorldSize = 1.f;
	FVector BuiltScale = FVector::OneVector;
	int32 SurfaceTexels = 0;
	int32 PaintedTexels = 0;

	FIntPoint ChangedMin = FIntPoint(MAX_int32);
	FIntPoint ChangedMax = FIntPoint(MIN_int32);

	UPROPERTY() TObjectPtr<UTexture2D> PaintTexture;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SkinMaterialInstance;
	UPROPERTY() TObjectPtr<UMeshComponent> Skin;
};

struct FNMSplatTileKey
{
	TObjectKey<UStaticMeshComponent> Component;
	int32 Axis = 4;
	FIntPoint Tile = FIntPoint::ZeroValue;

	bool operator==(const FNMSplatTileKey& O) const { return Component == O.Component && Axis == O.Axis && Tile == O.Tile; }
	friend uint32 GetTypeHash(const FNMSplatTileKey& K) { return HashCombine(HashCombine(GetTypeHash(K.Component), GetTypeHash(K.Axis)), GetTypeHash(K.Tile)); }
};

UCLASS()
class PRJAKI_API UNMSplatSystem : public UObject
{
	GENERATED_BODY()

public:
	void Setup(UWorld* InWorld);
	void Register(UStaticMeshComponent* Component, bool bBuildNow);
	int32 Stamp(const FNMSplatStamp& Stamp);
	bool FindSurfaceBelow(const FVector& Above, float MaxDrop, FVector& OutLocation, FVector& OutNormal, UStaticMeshComponent** OutComponent = nullptr) const;
	void ClearAll();
	void UpdatePresentation();
	int32 NumPaintedSurfaces() const;

	/** World size of one paint texel, cm. */
	float TexelSize = 0.6f;
	int32 MinResolution = 64;
	int32 MaxResolution = 1024;
	/** Distance the skin is pushed out along the surface normal, cm. */
	float SkinInflate = 0.15f;
	/** Texels along a projected tile's side. */
	int32 TileResolution = 256;

private:
	UNMSplatSurface* GetOrCreateSurface(UStaticMeshComponent* Component);
	int32 StampPlanar(UStaticMeshComponent* Component, const FNMSplatStamp& Stamp);

	UPROPERTY() TObjectPtr<UWorld> World;
	UPROPERTY() TArray<TObjectPtr<UNMSplatSurface>> Surfaces;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Candidates;
	TMap<TObjectKey<UStaticMeshComponent>, UNMSplatSurface*> SurfaceMap;
	TSet<TObjectKey<UStaticMeshComponent>> Unsupported;
	TSet<TObjectKey<UStaticMeshComponent>> Planar;
	TMap<FNMSplatTileKey, UNMSplatSurface*> Tiles;
	UPROPERTY() TObjectPtr<UMaterialInterface> SkinMaterial;
};
