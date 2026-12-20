#include "Arena/NMPropHull.h"

#include "PhysicsEngine/BodySetup.h"
#include "PrimitiveSceneProxy.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "Engine/CollisionProfile.h"

UNMHullBoxComponent::UNMHullBoxComponent()
{
	SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SetGenerateOverlapEvents(false);
	ShapeColor = FColor(80, 255, 80);
	SetLineThickness(1.f);
}

void UNMHullBoxComponent::GetEdgeWorld(int32 E, FVector& A, FVector& B) const
{
	const FVector X = GetUnscaledBoxExtent();
	const FVector2D C[4] = { FVector2D(X.X, -X.Y), FVector2D(X.X, X.Y), FVector2D(-X.X, X.Y), FVector2D(-X.X, -X.Y) };
	const FTransform& T = GetComponentTransform();
	A = T.TransformPosition(FVector(C[E & 3], 0.f));
	B = T.TransformPosition(FVector(C[(E + 1) & 3], 0.f));
}

void UNMHullBoxComponent::GetTopQuadWorld(FVector Out[4]) const
{
	const FVector X = GetUnscaledBoxExtent();
	const FTransform& T = GetComponentTransform();
	Out[0] = T.TransformPosition(FVector(X.X, -X.Y, X.Z));
	Out[1] = T.TransformPosition(FVector(-X.X, -X.Y, X.Z));
	Out[2] = T.TransformPosition(FVector(-X.X, X.Y, X.Z));
	Out[3] = T.TransformPosition(FVector(X.X, X.Y, X.Z));
}

void UNMHullBoxComponent::GetWorldZ(float& OutLo, float& OutHi) const
{
	const FVector X = GetScaledBoxExtent();
	const FVector C = GetComponentLocation();
	OutLo = C.Z - X.Z;
	OutHi = C.Z + X.Z;
}

UNMHullConvexComponent::UNMHullConvexComponent()
{
	SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SetGenerateOverlapEvents(false);
	ShapeColor = FColor(80, 255, 80);
	bHiddenInGame = true;
	bCastDynamicShadow = false;
}

void UNMHullConvexComponent::GetEdgeWorld(int32 E, FVector& A, FVector& B) const
{
	const FTransform& T = GetComponentTransform();
	A = T.TransformPosition(FVector(Footprint[E], 0.f));
	B = T.TransformPosition(FVector(Footprint[(E + 1) % Footprint.Num()], 0.f));
}

void UNMHullConvexComponent::GetWorldZ(float& OutLo, float& OutHi) const
{
	const FTransform& T = GetComponentTransform();
	OutLo = T.TransformPosition(FVector(0.f, 0.f, ZLo)).Z;
	OutHi = T.TransformPosition(FVector(0.f, 0.f, ZHi)).Z;
}

FVector UNMHullConvexComponent::GetCentreWorld() const
{
	FVector2D C = FVector2D::ZeroVector;
	for (const FVector2D& P : Footprint)
	{
		C += P;
	}
	return GetComponentTransform().TransformPosition(FVector(Footprint.Num() ? C / double(Footprint.Num()) : C, 0.f));
}

FBoxSphereBounds UNMHullConvexComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	FBox Box(ForceInit);
	for (const FVector2D& P : Footprint)
	{
		Box += FVector(P, ZLo);
		Box += FVector(P, ZHi);
	}
	if (!Box.IsValid)
	{
		Box = FBox(FVector(-1.f), FVector(1.f));
	}
	return FBoxSphereBounds(Box).TransformBy(LocalToWorld);
}

void UNMHullConvexComponent::UpdateBodySetup()
{
	// the same prism for editor traces and the collision view
#if WITH_EDITOR
	if (Footprint.Num() < 3)
	{
		return;
	}
	if (!IsValid(ShapeBodySetup))
	{
		ShapeBodySetup = NewObject<UBodySetup>(this, NAME_None, RF_Transient);
		ShapeBodySetup->CollisionTraceFlag = CTF_UseSimpleAsComplex;
	}
	ShapeBodySetup->InvalidatePhysicsData();
	ShapeBodySetup->AggGeom.ConvexElems.Reset();
	FKConvexElem Elem;
	for (const FVector2D& P : Footprint)
	{
		Elem.VertexData.Add(FVector(P, ZLo));
		Elem.VertexData.Add(FVector(P, ZHi));
	}
	Elem.UpdateElemBox();
	ShapeBodySetup->AggGeom.ConvexElems.Add(Elem);
	ShapeBodySetup->CreatePhysicsMeshes();
#endif
}

namespace
{
	/** The prism's wireframe (a UBoxComponent draws its own) */
	class FNMHullConvexProxy final : public FPrimitiveSceneProxy
	{
	public:
		explicit FNMHullConvexProxy(const UNMHullConvexComponent* C)
			: FPrimitiveSceneProxy(C), Footprint(C->Footprint), ZLo(C->ZLo), ZHi(C->ZHi), Color(C->ShapeColor), Thickness(C->GetHullLineThickness())
		{
			bWillEverBeLit = false;
		}

		virtual SIZE_T GetTypeHash() const override
		{
			static size_t UniquePointer;
			return reinterpret_cast<size_t>(&UniquePointer);
		}

		virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& ViewFamily, uint32 VisibilityMap, FMeshElementCollector& Collector) const override
		{
			const FMatrix& L2W = GetLocalToWorld();
			for (int32 V = 0; V < Views.Num(); ++V)
			{
				if (!(VisibilityMap & (1 << V)))
				{
					continue;
				}
				FPrimitiveDrawInterface* PDI = Collector.GetPDI(V);
				for (int32 I = 0; I < Footprint.Num(); ++I)
				{
					const FVector2D& A = Footprint[I];
					const FVector2D& B = Footprint[(I + 1) % Footprint.Num()];
					const FVector A0 = L2W.TransformPosition(FVector(A, ZLo)), A1 = L2W.TransformPosition(FVector(A, ZHi));
					const FVector B0 = L2W.TransformPosition(FVector(B, ZLo)), B1 = L2W.TransformPosition(FVector(B, ZHi));
					PDI->DrawLine(A0, B0, Color, SDPG_World, Thickness);
					PDI->DrawLine(A1, B1, Color, SDPG_World, Thickness);
					PDI->DrawLine(A0, A1, Color, SDPG_World, Thickness);
				}
			}
		}

		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance R;
			R.bDrawRelevance = IsShown(View);
			R.bDynamicRelevance = true;
			R.bShadowRelevance = false;
			R.bEditorPrimitiveRelevance = UseEditorCompositing(View);
			return R;
		}

		virtual uint32 GetMemoryFootprint() const override { return sizeof(*this) + Footprint.GetAllocatedSize(); }

	private:
		TArray<FVector2D> Footprint;
		float ZLo, ZHi;
		FColor Color;
		float Thickness;
	};
}

FPrimitiveSceneProxy* UNMHullConvexComponent::CreateSceneProxy()
{
	return Footprint.Num() >= 3 ? new FNMHullConvexProxy(this) : nullptr;
}
