#include "Arena/NMProps.h"

#include "Arena/NMFFNYEntity.h"
#include "Backstage/NMBackstage.h"
#include "Wrestler/NMWrestler.h"
#include "FX/NMMatchFX.h"
#include "Arena/NMRopes.h"
#include "Arena/NMRingActor.h"
#include "Arena/NMSurface.h"
#include "Arena/NMArena.h"
#include "Arena/NMCrowd.h"
#include "Audio/NMAudioTablesData.h"
#include "Wrestler/NMAnimNotifies.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Engine/DataTable.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"
#include "Algo/Sort.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Core/NMPaths.h"

ANMProp::ANMProp()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ANMProp::LinkMeshes(const FString& Prefix)
{
	Meshes.Reset();
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		const UStaticMeshComponent* C = It->GetStaticMeshComponent();
		if (C && C->GetStaticMesh() && C->GetStaticMesh()->GetName().StartsWith(Prefix))
		{
			Meshes.Add(*It);
		}
	}
}

void ANMProp::LinkParts(const FString& Prefix)
{
	Parts.Reset();
	TArray<UStaticMeshComponent*> All;
	GetComponents(All);
	All.Sort([](const UStaticMeshComponent& A, const UStaticMeshComponent& B) { return A.GetName() < B.GetName(); });
	for (UStaticMeshComponent* C : All)
	{
		if (C->GetName().StartsWith(Prefix))
		{
			Parts.Add(C);
		}
	}
}

void ANMProp::GatherHullFaces(ENMHullRole HullRole, TArray<FNMFace>& Out, bool bFreeStanding) const
{
	auto Read = [&](const auto* H)
	{
		if (H->Role != HullRole)
		{
			return;
		}
		const FVector Centre = NM::DrawnToGame(H->GetCentreWorld());
		for (const FNMHullFace& HF : H->Faces)
		{
			if (HF.bFreeStandingOnly && !bFreeStanding)
			{
				continue;
			}
			FVector WA, WB;
			H->GetEdgeWorld(HF.Edge, WA, WB);
			FVector2D A(NM::DrawnToGame(WA)), B(NM::DrawnToGame(WB));
			if (HF.bReversed)
			{
				Swap(A, B);
			}
			// the side a body may be on: inside the hull, or away from it
			const FVector2D Mid = (A + B) * 0.5f, In(Centre);
			AddWall(Out, A, B, HF.bNormalInward ? In : Mid + (Mid - In), HF.Id, HF.Flags);
			Out.Last().Word26 = HF.Word26;
		}
	};
	TInlineComponentArray<UNMHullBoxComponent*> Boxes(this);
	Boxes.Sort([](const UNMHullBoxComponent& A, const UNMHullBoxComponent& B) { return A.GetName() < B.GetName(); });
	for (const UNMHullBoxComponent* H : Boxes)
	{
		Read(H);
	}
	TInlineComponentArray<UNMHullConvexComponent*> Prisms(this);
	Prisms.Sort([](const UNMHullConvexComponent& A, const UNMHullConvexComponent& B) { return A.GetName() < B.GetName(); });
	for (const UNMHullConvexComponent* H : Prisms)
	{
		Read(H);
	}
}

void ANMProp::ShowHulls(bool bShow)
{
	static const FColor RoleColor[4] = { FColor(60, 255, 60), FColor(60, 200, 255), FColor(255, 170, 40), FColor(255, 80, 255) };
	TInlineComponentArray<UShapeComponent*> Shapes(this);
	for (UShapeComponent* S : Shapes)
	{
		if (const UNMHullBoxComponent* B = Cast<UNMHullBoxComponent>(S))
		{
			S->ShapeColor = RoleColor[int32(B->Role) & 3];
		}
		S->SetLineThickness(1.5f);
		S->SetHiddenInGame(!bShow);
		S->MarkRenderStateDirty();
	}
}

void ANMProp::SetMeshesHidden(bool bHide)
{
	for (UStaticMeshComponent* C : Parts)
	{
		if (C)
		{
			C->SetHiddenInGame(bHide);
		}
	}
	for (const TWeakObjectPtr<AActor>& M : Meshes)
	{
		if (M.IsValid())
		{
			M->SetActorHiddenInGame(bHide);
		}
	}
}

void ANMProp::AddWall(TArray<FNMFace>& Out, const FVector2D& A, const FVector2D& B, const FVector2D& Allowed, int32 Id, int32 Flags) const
{
	FNMFace F;
	F.A = A;
	F.B = B;
	const FVector2D D = (B - A).GetSafeNormal();
	F.N = FVector2D(-D.Y, D.X);
	if (FVector2D::DotProduct(Allowed - (A + B) * 0.5f, F.N) < 0.f)
	{
		F.N = -F.N;
	}
	// result bits like the ring list
	F.Axis = 0;
	if (FMath::Abs(F.N.X) > 0.05f) { F.Axis |= F.N.X < 0.f ? 0x100 : 0x200; }
	if (FMath::Abs(F.N.Y) > 0.05f) { F.Axis |= F.N.Y < 0.f ? 0x400 : 0x800; }
	F.Id = Id;
	F.Flags = Flags;
	F.Owner = const_cast<ANMProp*>(this);
	Out.Add(F);
}

void ANMStaticProp::GatherFaces(TArray<FNMFace>& Out) const
{
	if (bIntact)
	{
		Out.Append(Faces);
	}
}

void ANMStaticProp::Remove()
{
	bIntact = false;
	SetMeshesHidden(true);
}

void ANMStaticProp::Restore()
{
	bIntact = true;
	SetMeshesHidden(false);
}

void ANMAnnounceTable::Restore()
{
	bIntact = true;
	RestoreIntactLook();
}

void ANMBarricade::Build()
{
	constexpr int32 Wall = 0x1121;
	const FVector2D In(0.f, 0.f), Aisle(0.f, 650.f);
	Faces.Reset();
	for (const float S : { 1.f, -1.f })
	{
		AddWall(Faces, FVector2D(140.f * S, 530.f), FVector2D(455.f * S, 530.f), In, 0x13, Wall);
		AddWall(Faces, FVector2D(455.f * S, 530.f), FVector2D(530.f * S, 455.f), In, 0x14, Wall);
		AddWall(Faces, FVector2D(530.f * S, 455.f), FVector2D(530.f * S, -615.f), In, 0x0E, Wall);
		AddWall(Faces, FVector2D(530.f * S, -615.f), FVector2D(455.f * S, -690.f), In, 0x11, Wall);
		AddWall(Faces, FVector2D(140.f * S, 530.f), FVector2D(140.f * S, 800.f), Aisle, 0x15, Wall);
	}
	// the hard-camera side, straight
	AddWall(Faces, FVector2D(-455.f, -690.f), FVector2D(455.f, -690.f), In, 0x10, Wall);
	AddWall(Faces, FVector2D(-140.f, 800.f), FVector2D(140.f, 800.f), In, 0x0A, NMFace::Backstage);
	PropType = 0;
	SoundRow = 0;
	LinkMeshes(TEXT("Barricade"));
}

void ANMBarricade::GatherFaces(TArray<FNMFace>& Out) const
{
	if (!bIntact)
	{
		return;
	}
	// a table whose back edge lies on the hard-camera wall stands in a notch
	TArray<FVector2D, TInlineAllocator<4>> Cuts;
	for (const TWeakObjectPtr<ANMAnnounceTable>& T : Tables)
	{
		FVector2D A, B;
		const bool bIn = T.IsValid() && T->GetBackEdge(A, B) && FMath::Abs(A.Y + 690.f) < 1.f && FMath::Abs(B.Y + 690.f) < 1.f
			&& FMath::Max(A.X, B.X) <= 455.f && FMath::Min(A.X, B.X) >= -455.f;
		if (T.IsValid())
		{
			T->SetInNotch(bIn);
		}
		if (bIn && T->IsIntact())
		{
			Cuts.Add(FVector2D(FMath::Max(A.X, B.X), FMath::Min(A.X, B.X)));
		}
	}
	Cuts.Sort([](const FVector2D& P, const FVector2D& Q) { return P.X > Q.X; });
	const FVector2D In(0.f, 0.f);
	for (const FNMFace& F : Faces)
	{
		if (F.Id == 0x0A && bAisleDoor)
		{
			continue;
		}
		if (F.Id != 0x10)
		{
			Out.Add(F);
			continue;
		}
		if (Cuts.Num() == 0)
		{
			Out.Add(F);
			continue;
		}
		AddWall(Out, FVector2D(455.f, -690.f), FVector2D(Cuts[0].X, -690.f), In, 0x18, F.Flags);
		for (int32 I = 1; I < Cuts.Num(); ++I)
		{
			AddWall(Out, FVector2D(Cuts[I - 1].Y, -690.f), FVector2D(Cuts[I].X, -690.f), In, 0x10, F.Flags);
		}
		AddWall(Out, FVector2D(Cuts.Last().Y, -690.f), FVector2D(-455.f, -690.f), In, 0x1C, F.Flags);
	}
}

void ANMRingSkirt::Build()
{
	Faces.Reset();
	for (int32 S = 0; S < 4; ++S)
	{
		const FVector2D N = S == 0 ? FVector2D(0.f, 1.f) : S == 1 ? FVector2D(1.f, 0.f) : S == 2 ? FVector2D(0.f, -1.f) : FVector2D(-1.f, 0.f);
		const float Sk = NM::Ring().SkirtPlane, Ro = NM::Ring().RopePlane;
		const FVector2D A(N.Y, -N.X), C = N * Sk, Out = N * 1000.f;
		AddWall(Faces, C - A * Sk, C - A * Ro, Out, 0x1F + S, 0x101);
		AddWall(Faces, C - A * Ro, C + A * Ro, Out, 0x2D + S, 0x1D9);
		AddWall(Faces, C + A * Ro, C + A * Sk, Out, 0x25 + S, 0x101);
	}
	const float W = NM::Ring().FloorPost;
	if (W > 0.f)
	{
		const float Sk = NM::Ring().SkirtPlane;
		constexpr int32 PostWall = 0x101 | NMFace::Post;
		constexpr float R = 30.f, Reach = 0.98f * R;
		const float Root5 = FMath::Sqrt(5.f);
		const float EndOut = W + R - (Reach + 2.f * R) / Root5;
		const float EndAlong = -Reach - (2.f * Reach - R) / Root5;
		const float StartAlong = EndAlong - 2.f * EndOut;
		int32 Id = 0x60;
		for (const FVector2D& Sg : { FVector2D(1.f, 1.f), FVector2D(1.f, -1.f), FVector2D(-1.f, -1.f), FVector2D(-1.f, 1.f) })
		{
			auto V = [&Sg](float X, float Y) { return FVector2D(Sg.X * X, Sg.Y * Y); };
			const FVector2D Outer = V(Sk + W, Sk + W), OnX = V(Sk + W, Sk), OnY = V(Sk, Sk + W);
			AddWall(Faces, OnX, Outer, (OnX + Outer) * 0.5f + V(100.f, 0.f), Id++, PostWall);
			AddWall(Faces, Outer, OnY, (Outer + OnY) * 0.5f + V(0.f, 100.f), Id++, PostWall);
			if (EndOut > 1.f)
			{
				const FVector2D A0 = V(Sk, Sk + StartAlong), A1 = V(Sk + EndOut, Sk + EndAlong), B0 = V(Sk + EndAlong, Sk + EndOut), B1 = V(Sk + StartAlong, Sk);
				AddWall(Faces, A0, A1, (A0 + A1) * 0.5f + V(100.f, -50.f), Id++, PostWall);
				AddWall(Faces, B0, B1, (B0 + B1) * 0.5f + V(-50.f, 100.f), Id++, PostWall);
			}
		}
	}
	SoundRow = 1;
}

void ANMRingSteps::Build(ANMPropManager* InManager, int32 InIndex)
{
	// the walls come from Hull_Body; the crowd flag lets the steps be picked up
	Manager = InManager;
	Index = InIndex;
	PropType = 19;
	SoundRow = 2;
	LinkParts(TEXT("Mesh_"));
	MarkPlaced();
	TArray<FNMFace> F;
	GatherFaces(F);
	UE_LOG(LogTemp, Log, TEXT("NMSTEPS %d: %d faces, %d models, at (%.0f, %.0f) %s"), Index, F.Num(), Parts.Num(), GetActorLocation().X, GetActorLocation().Y,
		IsAgainstRing() ? TEXT("against the ring") : TEXT("free-standing"));
}

bool ANMRingSteps::IsAgainstRing() const
{
	// the footprint's closing edge (no face in NM) lies on the skirt's corner
	TInlineComponentArray<UNMHullConvexComponent*> Prisms(this);
	for (const UNMHullConvexComponent* H : Prisms)
	{
		if (H->Role == ENMHullRole::Walls && H->NumEdges() >= 3)
		{
			FVector A, B;
			H->GetEdgeWorld(H->NumEdges() - 1, A, B);
			auto OnSkirt = [](const FVector& W)
			{
				const FVector G = NM::DrawnToGame(W);
				const float Sk = NM::Ring().SkirtPlane + 1.f;
				return FMath::Abs(G.X) <= Sk && FMath::Abs(G.Y) <= Sk;
			};
			return OnSkirt(A) && OnSkirt(B);
		}
	}
	return false;
}

void ANMRingSteps::GatherFaces(TArray<FNMFace>& Out) const
{
	if (!bIntact)
	{
		return;
	}
	const bool bFree = !IsAgainstRing();
	const int32 First = Out.Num();
	GatherHullFaces(ENMHullRole::Walls, Out, bFree);
	if (bFree)
	{
		for (int32 I = First; I < Out.Num(); ++I)
		{
			Out[I].Flags &= ~NMFace::ClimbUp;
		}
	}
}

void ANMAnnounceTable::Build()
{
	// the geometry and flags are the hull components'
	PropType = 0x40;
	SoundRow = 1;
	LinkParts(TEXT("Mesh_"));
	Pivots.Reset();
	TInlineComponentArray<USceneComponent*> Scene(this);
	Pivots.SetNum(4);
	for (USceneComponent* C : Scene)
	{
		const FString N = C->GetName();
		if (N.StartsWith(TEXT("Pivot_")))
		{
			const int32 K = FCString::Atoi(*N.RightChop(6));
			if (K >= 0 && K < 4)
			{
				Pivots[K] = C;
			}
		}
	}
	RestPose.SetNum(4);
	for (int32 K = 0; K < 4; ++K)
	{
		RestPose[K] = Pivots[K] ? Pivots[K]->GetRelativeTransform() : FTransform::Identity;
	}
	CurPose = PrevPose = RestPose;
	MarkPlaced();
	UE_LOG(LogTemp, Log, TEXT("NMTABLE %s: %d models at (%.0f, %.0f) yaw %.0f"), *GetName(), Parts.Num(), GetActorLocation().X, GetActorLocation().Y, GetActorRotation().Yaw);
}

const UNMHullBoxComponent* ANMAnnounceTable::Hull(ENMHullRole HullRole) const
{
	TInlineComponentArray<UNMHullBoxComponent*> Boxes(this);
	for (const UNMHullBoxComponent* H : Boxes)
	{
		if (H->Role == HullRole)
		{
			return H;
		}
	}
	return nullptr;
}

void ANMAnnounceTable::GatherFaces(TArray<FNMFace>& Out) const
{
	if (bIntact)
	{
		GatherHullFaces(ENMHullRole::Walls, Out, !bInNotch);
	}
}

void ANMAnnounceTable::GatherTopFaces(TArray<FNMFace>& Out) const
{
	// the table-top walls: front and sides allow jump down, running exit and toss-off
	GatherHullFaces(ENMHullRole::TopWalls, Out);
}

bool ANMAnnounceTable::IsOver(const FVector2D& P) const
{
	const UNMHullBoxComponent* H = Hull(ENMHullRole::ObjectTop);
	if (!H)
	{
		return false;
	}
	const FVector2D World = NM::GameToDrawn(P);
	const FVector L = H->GetComponentTransform().InverseTransformPosition(FVector(World, H->GetComponentLocation().Z));
	const FVector X = H->GetUnscaledBoxExtent();
	return FMath::Abs(L.X) <= X.X && FMath::Abs(L.Y) <= X.Y;
}

float ANMAnnounceTable::GetStandHeight() const
{
	float Lo = 0.f, Hi = 100.f;
	GetBodyZ(Lo, Hi);
	return Hi;
}

void ANMAnnounceTable::GetBodyZ(float& OutLo, float& OutHi) const
{
	OutLo = 0.f;
	OutHi = 100.f;
	if (const UNMHullBoxComponent* H = Hull(ENMHullRole::Walls))
	{
		H->GetWorldZ(OutLo, OutHi);
		const FVector Frame = NM::DrawnToGame(H->GetComponentLocation());
		const float Shift = Frame.Z - H->GetComponentLocation().Z;
		OutLo += Shift;
		OutHi += Shift;
	}
}

bool ANMAnnounceTable::GetBackEdge(FVector2D& A, FVector2D& B) const
{
	const UNMHullBoxComponent* H = Hull(ENMHullRole::Walls);
	if (!H)
	{
		return false;
	}
	FVector WA, WB;
	H->GetEdgeWorld(3, WA, WB);
	A = FVector2D(NM::DrawnToGame(WA));
	B = FVector2D(NM::DrawnToGame(WB));
	return true;
}

void ANMAnnounceTable::BuildClimbOverride(const FVector2D& FaceN, TArray<FNMFace>& Out) const
{
	Out.Reset();
	const UNMHullBoxComponent* H = Hull(ENMHullRole::Walls);
	if (!H)
	{
		return;
	}
	const FVector X = H->GetUnscaledBoxExtent();
	const FTransform& T = H->GetComponentTransform();
	auto G = [&T](double LX, double LY) { return FVector2D(NM::DrawnToGame(T.TransformPosition(FVector(LX, LY, 0.f)))); };
	const FVector2D Centre = G(0.f, 0.f);
	const FVector2D AxisY = (G(0.f, 1.f) - Centre).GetSafeNormal();
	const bool bZFace = FMath::Abs(FVector2D::DotProduct(FaceN, AxisY)) > 0.5f;
	// NM's numbers relative to the table's centre
	const double Lo = -1000.f + 610.f, Hi = 1000.f + 610.f;
	for (const float S : { 1.f, -1.f })
	{
		FNMFace F;
		if (bZFace)
		{
			// game x is local -x (the drawn mirror)
			F.A = G(-X.X * S, Lo);
			F.B = G(-X.X * S, Hi);
			const FVector2D Across = (G(-X.X * S + 1.f, Lo) - F.A).GetSafeNormal();
			F.N = FVector2D::DotProduct(Centre - F.A, Across) >= 0.f ? Across : -Across;
		}
		else
		{
			const double Y = S > 0.f ? X.Y : -X.Y;
			F.A = G(1000.f, Y);
			F.B = G(-1000.f, Y);
			F.N = AxisY * (S > 0.f ? -1.f : 1.f);
		}
		F.Axis = FMath::Abs(F.N.X) > FMath::Abs(F.N.Y) ? (F.N.X < 0.f ? 0x100 : 0x200) : (F.N.Y < 0.f ? 0x400 : 0x800);
		F.Id = 0x53 + (bZFace ? 0 : 2) + (S > 0.f ? 0 : 1);
		Out.Add(F);
	}
}

void ANMAnnounceTable::Break()
{
	if (!bIntact)
	{
		return;
	}
	bIntact = false;
	StartBreakAnim(false);
	UE_LOG(LogTemp, Log, TEXT("NMTABLE broken: the collapse starts"));
}

void ANMAnnounceTable::StartBreakAnim(bool bInSlow)
{
	AnimState = 1;
	Count = 0;
	bSlow = bInSlow;
	Sub = 2;
}

void ANMAnnounceTable::RestoreIntactLook()
{
	// func_8001B0B8: every model at rest and shown
	Angle[0] = Angle[1] = Angle[2] = 0.f;
	TopY = 0.f;
	AnimState = 0;
	CurPose = PrevPose = RestPose;
	ApplyPieces(1.f);
	if (bShownHidden)
	{
		SetMeshesHidden(false);
		bShownHidden = false;
	}
}

void ANMAnnounceTable::ShowGone()
{
	AnimState = 3;
	if (!bShownHidden)
	{
		SetMeshesHidden(true);
		bShownHidden = true;
	}
}

void ANMAnnounceTable::ShowReplayLook(bool bIntactLook)
{
	if (bIntactLook)
	{
		RestoreIntactLook();
	}
}

void ANMAnnounceTable::StepAnim()
{
	PrevPose = CurPose;
	bool bHide = false;
	if (AnimState == 1)
	{
		if (Sub == 0)
		{
			++Count;
			if (bSlow)
			{
				Sub = 2;
			}
		}
		else
		{
			--Sub;
		}
		if (Count > 3)
		{
			Angle[0] = float(Count - 3) * 10.f;
			Angle[1] = float(Count - 3) * 10.f;
			Angle[2] = float(3 - int32(Count)) * 10.f;
		}
		if (Count < 7)
		{
			TopY = -15.f * float(Count);
		}
		if (Count == 12)
		{
			AnimState = 2;
			Count = 0;
		}
	}
	else if (AnimState == 2)
	{
		if (Count == 60)
		{
			AnimState = 3;
			bHide = true;
		}
		else
		{
			bHide = Count > 30 && (Count & 1) != 0;
		}
		++Count;
	}
	else if (AnimState == 3)
	{
		bHide = true;
	}
	if (AnimState != 0)
	{
		for (int32 K = 0; K < 4; ++K)
		{
			CurPose[K] = PiecePose(K);
		}
	}
	if (bHide != bShownHidden)
	{
		SetMeshesHidden(bHide);
		bShownHidden = bHide;
	}
}

FTransform ANMAnnounceTable::PiecePose(int32 K) const
{
	// a vertex v moves to (v - rest) R + T
	const float A = K < 3 ? FMath::DegreesToRadians(Angle[K]) : 0.f;
	const float C = FMath::Cos(A), S = FMath::Sin(A);
	auto Map = [&](const FVector& U)
	{
		const FVector L(U.X, U.Z, U.Y);
		FVector R = L;
		if (K == 0 || K == 2)
		{
			R = FVector(L.X * C - L.Y * S, L.X * S + L.Y * C, L.Z);
		}
		else if (K == 1)
		{
			R = FVector(L.X, L.Y * C - L.Z * S, L.Y * S + L.Z * C);
		}
		return FVector(R.X, R.Z, R.Y);
	};
	const FMatrix M(Map(FVector::XAxisVector), Map(FVector::YAxisVector), Map(FVector::ZAxisVector), FVector::ZeroVector);
	FTransform T(M);
	FVector Loc = RestPose[K].GetLocation();
	if (K == 3)
	{
		Loc.Z += TopY;
	}
	T.SetLocation(Loc);
	return T;
}

void ANMAnnounceTable::ApplyPieces(float Alpha)
{
	for (int32 K = 0; K < 4; ++K)
	{
		if (USceneComponent* P = Pivots[K])
		{
			FTransform T;
			T.Blend(PrevPose[K], CurPose[K], Alpha);
			if (!P->GetRelativeTransform().Equals(T, 1.e-3f))
			{
				P->SetRelativeTransform(T);
			}
		}
	}
}

void ANMAnnounceTable::PresentAnim(float Alpha)
{
	if (AnimState != 0 || !PrevPose[0].Equals(CurPose[0], 1.e-3f))
	{
		ApplyPieces(Alpha);
	}
}

FString ANMAnnounceTable::DescribePose() const
{
	// the regression record: the models' world poses
	FString L = FString::Printf(TEXT(" T(%d %d %d"), bIntact ? 1 : 0, int32(AnimState), bShownHidden ? 1 : 0);
	const FTransform Actor = GetActorTransform();
	TArray<FString> Poses;
	for (int32 K = 0; K < 4 && K < Parts.Num(); ++K)
	{
		const FTransform X = Parts[K]->GetRelativeTransform() * CurPose[K] * Actor;
		const FVector P = X.GetLocation();
		const FQuat Q = X.GetRotation();
		Poses.Add(FString::Printf(TEXT(" %.2f,%.2f,%.2f/%.3f,%.3f,%.3f,%.3f"), P.X, P.Y, P.Z, Q.X, Q.Y, Q.Z, Q.W));
	}
	for (const FString& P : Poses)
	{
		L += P;
	}
	return L + TEXT(")");
}

ANMObject::ANMObject()
{
	Model = GetRootComponent();
}

void ANMObject::InitObject(int32 InType, const FNMWeaponRow& InRow)
{
	PropType = InType;
	Row = InRow;
	Hp = Row.Durability;
	bBroken = bLookBroken = bPartsBuilt = false;
	WholeParts.Reset();
	BrokenParts.Reset();
	TArray<UStaticMeshComponent*> Existing;
	GetComponents(Existing);
	if (Existing.Num() == 0)
	{
		TArray<UStaticMesh*> Models;
		for (const TSoftObjectPtr<UStaticMesh>& M : Row.Meshes)
		{
			if (UStaticMesh* Loaded = M.LoadSynchronous())
			{
				Models.Add(Loaded);
			}
		}
		const bool bPlaceholder = Models.Num() == 0;
		if (bPlaceholder)
		{
			Models.Add(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		}
		for (UStaticMesh* Part : Models)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetStaticMesh(Part);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetupAttachment(Model);
			if (bPlaceholder)
			{
				C->SetRelativeScale3D(FVector(0.6f, 0.08f, 0.08f));
			}
			C->RegisterComponent();
			Existing.Add(C);
		}
	}
	for (UStaticMeshComponent* C : Existing)
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(true);
		C->SetLightingChannels(true, true, true);
	}
	// the contact points: Hull_Contact in the actor's frame
	ContactLocal.Reset();
	TInlineComponentArray<UNMHullBoxComponent*> Boxes(this);
	for (const UNMHullBoxComponent* H : Boxes)
	{
		if (H->Role == ENMHullRole::ObjectContact)
		{
			const FTransform ToActor = H->GetRelativeTransform();
			for (const FVector& P : H->ContactPoints)
			{
				ContactLocal.Add(ToActor.TransformPosition(P));
			}
			break;
		}
	}
	if (ContactLocal.Num() == 0)
	{
		for (const FVector& C : Row.ContactRaw)
		{
			ContactLocal.Add(FVector(C.X, C.Z, C.Y));
		}
	}
	Flags = 0x0004;
}

void ANMObject::InitPlaced(const FNMWeaponRow& InRow, ANMPropManager* InManager)
{
	InitObject(PropType, InRow);
	Manager = InManager;
	OwnerWrestler.Reset();
	Pos = PrevPos = NM::DrawnToGame(GetActorLocation());
	ReleasePoint = Pos;
	// the Euler set is the ring's local frame: its yaw comes off
	const FQuat World = NM::Frame().bIdentity ? GetActorQuat() : NM::Frame().Quat().Inverse() * GetActorQuat();
	AnglesFromWorld(World, FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(GetActorRotation().Yaw - NM::Frame().YawDeg)));
	PrevQuat = Orientation();
	Flags = 0x0004;
	Vel = FVector(0.f, 0.f, -5.25f);
	Acc = FVector(0.f, 0.f, -1.75f);
	CacheContacts();
	MarkPlaced();
	UE_LOG(LogTemp, Log, TEXT("NMOBJ placed type %d %s at game (%.1f, %.1f, %.1f)"), PropType, *Row.WeaponName, Pos.X, Pos.Y, Pos.Z);
}

namespace
{
	/** The object's rand() (func_8012DFF4). -NMObjSeed=<n>: its own stream, so object spins replay exactly. */
	int32 ObjRand(int32 Lo, int32 Hi)
	{
		static int32 Seed = -1;
		static const bool bSeeded = FParse::Value(FCommandLine::Get(), TEXT("NMObjSeed="), Seed);
		static FRandomStream Stream(Seed);
		return bSeeded ? Stream.RandRange(Lo, Hi) : FMath::RandRange(Lo, Hi);
	}

	constexpr float Ang12 = 2.f * PI / 4096.f;
	int32 W12(int32 A) { return ((A & 0xFFF) ^ 0x800) - 0x800; }

	/** func_8012E208: turn A toward T by Step (snap within Step) */
	void Turn12(int32& A, int32 T, int32 Step)
	{
		const int32 D = W12(T - A);
		A = FMath::Abs(D) < Step ? W12(T) : W12(A + (D > 0 ? Step : -Step));
	}

	int32 ObjSfx(int32 Type, int32 Col)
	{
		const UNMPropSoundsData* D = UNMPropSoundsData::Get();
		if (!D || !D->Types.IsValidIndex(Type))
		{
			return 0;
		}
		const FNMPropSoundSet& S = D->Types[Type];
		return Col == 0 ? S.SwingHit : Col == 1 ? S.ThrownHit : Col == 2 ? S.Lands : Col == 3 ? S.Kicked : Col == 4 ? S.BodyLandsOnIt : 0;
	}

	/** func_8012F328: H (on the face plane) inside the quad */
	bool InQuad(const FNMObjFace& F, const FVector& H)
	{
		int32 Sign = 0;
		for (int32 i = 0; i < 4; ++i)
		{
			const float C = FVector::DotProduct(FVector::CrossProduct(F.V[(i + 1) % 4] - F.V[i], H - F.V[i]), F.N);
			const int32 S = C > 0.01f ? 1 : C < -0.01f ? -1 : 0;
			if (S != 0)
			{
				if (Sign != 0 && S != Sign)
				{
					return false;
				}
				Sign = S;
			}
		}
		return true;
	}

	/** func_8012F050: the segment P0 -> P1 crosses F from its free side; Push = N |d1| 1.02 */
	bool SegmentFace(const FVector& P0, const FVector& P1, const FNMObjFace& F, FVector& Push)
	{
		const float D1 = FVector::DotProduct(P1 - F.V[0], F.N);
		if (D1 > 0.f)
		{
			return false;
		}
		const float D0 = FVector::DotProduct(P0 - F.V[0], F.N);
		if (D0 < 0.f || FMath::Abs(D1) + D0 <= 0.f)
		{
			return false;
		}
		const FVector H = P0 + (P1 - P0) * (D0 / (FMath::Abs(D1) + D0));
		if (!InQuad(F, H))
		{
			return false;
		}
		Push = F.N * (FMath::Abs(D1) * 1.02f);
		return true;
	}

	FNMObjFace Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Toward, bool bGround)
	{
		FNMObjFace F;
		F.V[0] = A; F.V[1] = B; F.V[2] = C; F.V[3] = D;
		F.N = FVector::CrossProduct(B - A, C - B).GetSafeNormal();
		if (FVector::DotProduct(F.N, Toward) < 0.f)
		{
			F.N = -F.N;
		}
		F.bGround = bGround;
		return F;
	}

	/** A vertical wall from a floor face segment (y Lo..Hi), its normal the face's */
	FNMObjFace Wall(const FNMFace& S, float Lo, float Hi)
	{
		return Quad(FVector(S.A, Lo), FVector(S.B, Lo), FVector(S.B, Hi), FVector(S.A, Hi), FVector(S.N, 0.f), false);
	}
}

void ANMObject::SetRing(ANMRingActor* InRing)
{
	ObjRing = InRing;
}

void ANMObject::InitLadderStanding(const FVector& At)
{
	// func_8014012C row 6: resting, upright and open at once
	Holder.Reset();
	OwnerWrestler.Reset();
	Pos = PrevPos = ReleasePoint = At;
	A50 = -0x400;
	A54 = 0;
	A58 = 0x3F4;
	A5C = 0x400;
	Spin = 0;
	Flags = 0x0004 | FlagUpright | FlagOpen;
	Timer = 10000;
	Vel = FVector(0.f, 0.f, -5.25f);
	Acc = FVector(0.f, 0.f, -1.75f);
	Climber[0] = Climber[1] = -1;
	PrevQuat = Orientation();
	SetHinge(true, 1);
	StepHinge();
	CacheContacts();
	UE_LOG(LogTemp, Log, TEXT("NMLADDER the ladder stands open at game (%.1f, %.1f, %.1f)"), Pos.X, Pos.Y, Pos.Z);
}

void ANMObject::InitResting(const FVector& At, int32 InA50, int32 InA54, int32 InA58, int32 InA5C)
{
	// func_8014012C (a room's weapons)
	Holder.Reset();
	OwnerWrestler.Reset();
	Pos = PrevPos = ReleasePoint = At;
	A50 = InA50;
	A54 = InA54;
	A58 = InA58;
	A5C = InA5C;
	Spin = 0;
	Flags = 0x0004;
	Timer = 10000;
	Vel = FVector(0.f, 0.f, -5.25f);
	Acc = FVector(0.f, 0.f, -1.75f);
	PrevQuat = Orientation();
	CacheContacts();
	MarkPlaced();
}

void ANMObject::InitPrize(const FVector& At, int32 InA50, int32 InA54, int32 InA58)
{
	// func_8014012C row 3: moving with no velocity and no gravity, so it stays where it is
	Holder.Reset();
	OwnerWrestler.Reset();
	Pos = PrevPos = ReleasePoint = At;
	A50 = InA50;
	A54 = InA54;
	A58 = InA58;
	A5C = 0;
	Spin = 0;
	Flags = 0x0028;
	Timer = 10000;
	Vel = Acc = FVector::ZeroVector;
	PrevQuat = Orientation();
	CacheContacts();
	UE_LOG(LogTemp, Log, TEXT("NMLADDER the prize (type %d) hangs at game (%.1f, %.1f, %.1f)"), PropType, Pos.X, Pos.Y, Pos.Z);
}

int32 ANMObject::LadderHeading12() const
{
	return W12(-(A58 + A5C));
}

void ANMObject::ReleaseUpright(ANMWrestler* From)
{
	bStandOnRelease = true;
	Release(2, From);
	bStandOnRelease = false;
}

void ANMObject::KnockLadder(int32 Kind, const FVector2D& Dir)
{
	// func_80141D70
	if (PropType != 25 || !(Flags & FlagUpright))
	{
		return;
	}
	const bool bOccupied = Climber[0] != -1 || Climber[1] != -1;
	int32 Chance = 0;
	switch (Kind)
	{
	case 2: case 3: case 4: case 11: Chance = 1000; break;
	case 6: case 7: Chance = bOccupied ? 250 : 1000; break;
	case 8: case 9: case 10: Chance = bOccupied ? 500 : 1000; break;
	default: break;
	}
	const int32 Res = (Chance > 0 && ObjRand(0, 999) < Chance) ? 2 : (Kind == 0 ? 0 : 1);
	if (Res != 2)
	{
		if (Flags & FlagTopple)
		{
			return;
		}
		Flags |= FlagWobble;
		WobbleCount = Res == 0 ? ObjRand(0, 9) + 9 : ObjRand(0, 19) + 20;
		SavedPos = Pos;
		UE_LOG(LogTemp, Log, TEXT("NMLADDER wobbles (kind %d) for %d"), Kind, WobbleCount);
		return;
	}
	Flags = (Flags & ~FlagWobble) | FlagTopple;
	Vel = Acc = FVector::ZeroVector;
	Rate50 = Rate54 = Acc50 = Acc54 = 0;
	Spin = 0;
	int32 N = ObjRand(0, 14) + 10;
	if (!bOccupied)
	{
		// it slides away at 5..7 an update, with a drag of a fortieth
		const FVector2D Slide = Dir.GetSafeNormal() * float(ObjRand(0, 2) + 5);
		Vel = FVector(Slide.X, Slide.Y, 0.f);
		Acc = FVector(-Slide.X * 0.025f, -Slide.Y * 0.025f, 0.f);
		N *= 2;
	}
	// the heading against the push's direction
	const int32 DirAngle = FMath::RoundToInt(FMath::Atan2(Dir.X, Dir.Y) / Ang12);
	const int32 D = W12(LadderHeading12() - DirAngle);
	if (FMath::Abs(D) < 0x11D || FMath::Abs(D) > 0x6E2)
	{
		Rate54 = FMath::Abs(D) < 0x401 ? N : -N;
	}
	else
	{
		Rate50 = D < 1 ? N : -N;
	}
	Acc50 = Rate50 / 6;
	Acc54 = Rate54 / 6;
	SavedPos = Pos;
	SavedPos.Z = SavedPos.Z >= 153.f ? 90.f : 0.f;
	UE_LOG(LogTemp, Log, TEXT("NMLADDER topples (kind %d, %s): dir (%.2f, %.2f) d 0x%X rate50 %d rate54 %d slide (%.1f, %.1f)"), Kind, bOccupied ? TEXT("occupied") : TEXT("empty"),
		Dir.X, Dir.Y, D & 0xFFF, Rate50, Rate54, Vel.X, Vel.Y);
}

void ANMObject::StepLadder(ANMPropManager* M)
{
	// func_80142190
	if ((Flags & FlagUpright) && !(Flags & FlagTopple))
	{
		if (++Timer == 23)
		{
			const ANMWrestler* Stood = OwnerWrestler.Get();
			if (Stood && Stood->IsStandingLadder())
			{
				SetHinge(true, 4);
				Flags |= FlagOpen;
				UE_LOG(LogTemp, Log, TEXT("NMLADDER opens"));
			}
			else
			{
				const int32 A = LadderHeading12() + (ObjRand(0, 999) < 500 ? 0x800 : 0);
				KnockLadder(2, FVector2D(FMath::Sin(A * Ang12), FMath::Cos(A * Ang12)));
			}
		}
	}
	if (Flags & FlagWobble)
	{
		if (WobbleCount & 4)
		{
			Pos.X = SavedPos.X + float(ObjRand(0, 2)) - 1.25f;
			Pos.Y = SavedPos.Y + float(ObjRand(0, 2)) - 1.25f;
		}
		else
		{
			Pos.X = SavedPos.X;
			Pos.Y = SavedPos.Y;
		}
		if (--WobbleCount < 0)
		{
			Flags &= ~FlagWobble;
		}
	}
	if (Flags & FlagTopple)
	{
		const int32 KeepFlags = Flags;
		const FVector KeepVel = Vel, KeepAcc = Acc;
		Flags = 0x0C08;
		FVector Out;
		Collide(M, Out);
		Flags = KeepFlags;
		Vel = KeepVel;
		Acc = KeepAcc;
		Pos += Out;
		SavedPos += Out;
		Vel += Acc;
		A50 = W12(A50 + Rate50);
		A54 = W12(A54 + Rate54);
		Rate50 += Acc50;
		Rate54 += Acc54;
		if (A50 >= 0)
		{
			A50 = A50 < 0x400 ? 0 : 0x800;
		}
		A54 = FMath::Clamp(A54, -0x400, 0x400);
		// the centre on the object's long axis (actor Y) through the drawn orientation
		Pos = SavedPos + NM::Mirror(Orientation().RotateVector(FVector(0.f, 126.f, 0.f)));
		if (A50 >= 0 || FMath::Abs(A54) >= 0x400)
		{
			// down: the ordinary physics takes over
			Flags = 0x0018;
			ReleasePoint = Pos;
			ReleasePoint.Z += 90.f;
			Vel.Z = -5.25f;
			Acc.Z = -1.75f;
			Timer = 0;
			UE_LOG(LogTemp, Log, TEXT("NMLADDER is down at (%.1f, %.1f, %.1f)"), Pos.X, Pos.Y, Pos.Z);
		}
	}
}

void ANMObject::ShowReplayHinge(bool bOpen)
{
	if (ReplayHingeShown != int32(bOpen))
	{
		ReplayHingeShown = int32(bOpen);
		UE_LOG(LogTemp, Log, TEXT("NMLADDER replay shows the ladder %s"), bOpen ? TEXT("open") : TEXT("closed"));
	}
	const float Live = HingeDeg;
	HingeDeg = bOpen ? 9.5f : 0.f;
	ApplyHinge();
	HingeDeg = Live;
}

FQuat ANMObject::LadderTilt() const
{
	const FQuat Upright = FQuat(FVector::ZAxisVector, -A5C * Ang12) * FQuat(FVector::XAxisVector, 0x400 * Ang12) * FQuat(FVector::YAxisVector, -A58 * Ang12);
	return (Orientation() * Upright.Inverse()).GetNormalized();
}

void ANMObject::SetHinge(bool bOpen, int32 Frames)
{
	// func_80025674
	bHingeClosing = !bOpen;
	HingeFrames = FMath::Max(1, Frames);
}

void ANMObject::StepHinge()
{
	// func_800256D8: per rendered update while active
	if (HingeFrames <= 0)
	{
		return;
	}
	HingeDeg += bHingeClosing ? -HingeDeg / float(HingeFrames) : (9.5f - HingeDeg) / float(HingeFrames);
	--HingeFrames;
	ApplyHinge();
}

void ANMObject::ApplyHinge()
{
	if (!bHingeBuilt)
	{
		bHingeBuilt = true;
		TArray<UStaticMeshComponent*> Models;
		GetComponents(Models);
		for (UStaticMeshComponent* C : Models)
		{
			const FString Name = C->GetStaticMesh() ? C->GetStaticMesh()->GetName() : FString();
			if (!Name.Contains(TEXT("Ladder")))
			{
				continue;
			}
			HingeParts.Add(C);
			HingeRest.Add(C->GetRelativeTransform());
			HingeSide.Add(Name.EndsWith(TEXT("B")) ? -1 : 1);
			{
				const FBoxSphereBounds B = C->GetStaticMesh()->GetBounds();
				const FTransform R = C->GetRelativeTransform();
				UE_LOG(LogTemp, Log, TEXT("NMLADDER hinge part %s side %d mesh min (%.1f, %.1f, %.1f) max (%.1f, %.1f, %.1f) rest loc (%.1f, %.1f, %.1f) rot (%.1f, %.1f, %.1f) scale (%.2f, %.2f, %.2f)"), *Name,
					HingeSide.Last(), B.Origin.X - B.BoxExtent.X, B.Origin.Y - B.BoxExtent.Y, B.Origin.Z - B.BoxExtent.Z, B.Origin.X + B.BoxExtent.X, B.Origin.Y + B.BoxExtent.Y,
					B.Origin.Z + B.BoxExtent.Z, R.GetLocation().X, R.GetLocation().Y, R.GetLocation().Z, R.Rotator().Pitch, R.Rotator().Yaw, R.Rotator().Roll, R.GetScale3D().X,
					R.GetScale3D().Y, R.GetScale3D().Z);
			}
		}
		UE_LOG(LogTemp, Log, TEXT("NMLADDER hinge: %d parts"), HingeParts.Num());
	}
	const FVector Pivot(0.f, 126.f, 0.f);
	for (int32 I = 0; I < HingeParts.Num(); ++I)
	{
		const FQuat Q(FVector::XAxisVector, FMath::DegreesToRadians(-HingeDeg * float(HingeSide[I])));
		const FTransform Turn(Q, Pivot - Q.RotateVector(Pivot));
		HingeParts[I]->SetRelativeTransform(HingeRest[I] * Turn);
	}
}

void ANMObject::Acquire(ANMWrestler* By)
{
	// func_80140694: holder = owner = W, flags 0 while held
	Holder = By;
	if (By && By->GetRing())
	{
		ObjRing = By->GetRing();
	}
	OwnerWrestler = By;
	LastHit.Reset();
	Flags = 0;
	Vel = Acc = FVector::ZeroVector;
	Spin = 0;
}

FQuat ANMObject::Orientation() const
{
	return FQuat(FVector::ZAxisVector, -A5C * Ang12) * FQuat(FVector::XAxisVector, -A50 * Ang12)
		* FQuat(FVector::ZAxisVector, -A54 * Ang12) * FQuat(FVector::YAxisVector, -A58 * Ang12);
}

void ANMObject::CacheContacts()
{
	// func_80025F40 after the logic tick
	Contacts.Reset();
	const FQuat Q = Orientation();
	for (const FVector& C : ContactLocal)
	{
		Contacts.Add(Pos + NM::Mirror(Q.RotateVector(C)));
	}
}

void ANMObject::GetContactWorld(TArray<FVector>& Out) const
{
	Out.Reset();
	if (Holder.IsValid())
	{
		const FTransform X = GetActorTransform();
		for (const FVector& C : ContactLocal)
		{
			Out.Add(NM::DrawnToGame(X.TransformPosition(C)));
		}
		return;
	}
	Out = Contacts;
}

FTransform ANMObject::GripRelative(const USkeletalMeshComponent* M, FName Bone, const FVector& Grip)
{
	return GripRelativeOnMesh(M ? M->GetSkeletalMeshAsset() : nullptr, Bone, Grip);
}

FTransform ANMObject::GripRelativeOnMesh(const USkeletalMesh* Asset, FName Bone, const FVector& Grip)
{
	if (!Asset || !Asset->GetSkeleton())
	{
		return FTransform::Identity;
	}
	// the shared skeleton's reference pose, not this mesh's
	const FReferenceSkeleton& Ref = Asset->GetSkeleton()->GetReferenceSkeleton();
	FTransform RefComp = FTransform::Identity;
	for (int32 B = Ref.FindBoneIndex(Bone); B != INDEX_NONE; B = Ref.GetParentIndex(B))
	{
		RefComp = RefComp * Ref.GetRefBonePose()[B];
	}
	// NM model axes (x, y up, z) -> component axes (x, z, y)
	const FVector GripFromPivot(Grip.X + 24.f, Grip.Z, Grip.Y - 7.f);
	return FTransform(FQuat::Identity, RefComp.GetLocation() + GripFromPivot) * RefComp.Inverse();
}

FTransform ANMObject::HeldRelative(const USkeletalMeshComponent* M, FName Bone) const
{
	if (Row.bBoneGrip)
	{
		return bLookBroken ? Row.HandGripBroken : Row.HandGrip;
	}
	return GripRelative(M, Bone, Row.GripOffset);
}

float ANMObject::DamageScale() const
{
	return Row.Durability > 0 ? Row.DamageFactor * (0.5f + 0.5f * float(FMath::Max(0, Hp)) / float(Row.Durability)) : 1.f;
}

bool ANMObject::PlayRowSound(const TArray<FNMWeaponSound>& Set, const ANMWrestler* W) const
{
	if (Set.Num() == 0)
	{
		return false;
	}
	const FNMWeaponSound& S = Set[FMath::RandRange(0, Set.Num() - 1)];
	if (USoundBase* Sound = S.Sound.LoadSynchronous())
	{
		// the game picks a pitch and cuts the volume by a random share on every play
		const FVector2D Where = W ? W->GetPelvisGround() : FVector2D(GetObjectLocation());
		const float Pitch = FMath::FRandRange(FMath::Min(S.PitchMin, S.PitchMax), FMath::Max(S.PitchMin, S.PitchMax));
		const float Volume = FMath::FRandRange(FMath::Min(S.VolumeMin, S.VolumeMax), FMath::Max(S.VolumeMin, S.VolumeMax));
		UGameplayStatics::PlaySound2D(this, Sound, UNMCrowd::DistanceVolume(GetWorld(), Where) * Volume, Pitch > 0.f ? Pitch : 1.f);
		UE_LOG(LogTemp, Log, TEXT("NMOBJSND type %d %s (pitch %.2f, volume x %.2f)"), PropType, *Sound->GetName(), Pitch, Volume);
	}
	return true;
}

bool ANMObject::Wear(int32 Cost, const ANMWrestler* At)
{
	if (Row.Durability <= 0 || bBroken)
	{
		return false;
	}
	const int32 Before = Hp;
	Hp = FMath::Max(0, Hp - Cost);
	UE_LOG(LogTemp, Log, TEXT("NMWEAPON %s: hit points %d - %d = %d of %d%s"), *Row.WeaponName, Before, Cost, Hp, Row.Durability, Hp <= 0 ? TEXT(": it breaks") : TEXT(""));
	if (Hp > 0)
	{
		return false;
	}
	Break(At);
	return true;
}

void ANMObject::Break(const ANMWrestler* At)
{
	if (bBroken)
	{
		return;
	}
	bBroken = true;
	Hp = 0;
	BrokeAt = GetActorLocation();
	ShowReplayLook(false);
	PlayBreakEffects(At);
	const FVector Where = BrokeAt;
	UE_LOG(LogTemp, Log, TEXT("NMWEAPON %s: broke at (%.0f, %.0f, %.0f): %d broken part(s), %d effect(s)"), *Row.WeaponName, Where.X, Where.Y, Where.Z, BrokenParts.Num(),
		Row.BreakEffects.Num());
}

void ANMObject::ShowReplayLook(bool bIntactLook)
{
	const bool bLook = !bIntactLook;
	if (bLook == bLookBroken)
	{
		return;
	}
	// The model: the parts the object was made with are the whole weapon
	if (bLook && !bPartsBuilt)
	{
		bPartsBuilt = true;
		TArray<UStaticMeshComponent*> Whole;
		GetComponents(Whole);
		for (UStaticMeshComponent* C : Whole)
		{
			WholeParts.Add(C);
		}
		for (const TSoftObjectPtr<UStaticMesh>& M : Row.BrokenMeshes)
		{
			if (UStaticMesh* Part = M.LoadSynchronous())
			{
				UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
				C->SetStaticMesh(Part);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				C->SetupAttachment(Model);
				C->RegisterComponent();
				C->SetLightingChannels(true, true, true);
				BrokenParts.Add(C);
			}
		}
	}
	bLookBroken = bLook;
	if (BrokenParts.Num() > 0)
	{
		for (UStaticMeshComponent* C : WholeParts)
		{
			if (C)
			{
				C->SetVisibility(!bLook);
				C->SetCastShadow(!bLook);
			}
		}
		for (UStaticMeshComponent* C : BrokenParts)
		{
			if (C)
			{
				C->SetVisibility(bLook);
				C->SetCastShadow(bLook);
			}
		}
	}
	// its place in the hand: the whole weapon's pair or the broken one's
	if (Row.bBoneGrip && GetRootComponent()->GetAttachParent())
	{
		SetActorRelativeTransform(bLook ? Row.HandGripBroken : Row.HandGrip);
	}
}

void ANMObject::PlayBreakEffects(const ANMWrestler* At, float TimeScale, bool bSound, int32 AgeUpdates)
{
	// Every effect of the row together, at the weapon's origin, upright
	const FVector Where = bBroken ? BrokeAt : GetActorLocation();
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector Camera = Cam ? Cam->GetCameraLocation() : FVector(0.f, 0.f, 1000000.f);
	for (const TSoftObjectPtr<UNiagaraSystem>& E : Row.BreakEffects)
	{
		UNiagaraSystem* System = E.LoadSynchronous();
		UNiagaraComponent* Fx = System ? UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), System, Where, FRotator(90.f, 0.f, 0.f), FVector::OneVector, true, false,
			ENCPoolMethod::None, true) : nullptr;
		if (Fx)
		{
			Fx->SetVariableVec3(TEXT("CameraPosition"), Camera);
			Fx->SetVariableFloat(TEXT("SizeScale"), 1.f);
			if (TimeScale > 0.f && TimeScale != 1.f)
			{
				Fx->SetCustomTimeDilation(TimeScale);
			}
			Fx->Activate(true);
			if (AgeUpdates > 0)
			{
				Fx->AdvanceSimulation(AgeUpdates, 1.f / NM::FrameRate);
			}
		}
	}
	// the break recording; a weapon with none (metal, glass) breaks with its strike sound
	if (bSound && !PlayRowSound(Row.BreakSounds, At))
	{
		PlayRowSound(Row.StrikeSounds, At);
	}
}

bool ANMObject::LogicBoneWorld(const ANMWrestler* W, int32 Frame, const TCHAR* Bone, FTransform& Out)
{
	const UAnimMontage* Seq = W ? W->CurAnim.Get() : nullptr;
	return Seq && LogicBoneWorldAt(W, float(FMath::Clamp(Frame, 0, W->AnimLengthFrames(Seq) - 1)) / NM::FrameRate, Bone, Out);
}

bool ANMObject::LogicBoneWorldAt(const ANMWrestler* W, float Seconds, const TCHAR* Bone, FTransform& Out)
{
	// the drawn transform (the posed model at the logic base / facing)
	return W && LogicBonePose(W, W->CurAnim.Get(), Seconds, ANMWrestler::DrawnActorTransform(W->Ground, W->BaseZ(), W->Facing), Bone, Out);
}

bool ANMObject::LogicBonePose(const ANMWrestler* W, const UAnimMontage* Seq, float Seconds, const FTransform& Actor, const TCHAR* Bone, FTransform& Out)
{
	if (!W || !Seq || !Seq->GetSkeleton() || !W->Mesh)
	{
		return false;
	}
	const FReferenceSkeleton& Ref = Seq->GetSkeleton()->GetReferenceSkeleton();
	int32 B = Ref.FindBoneIndex(FName(Bone));
	if (B == INDEX_NONE)
	{
		B = Ref.FindBoneIndex(FName(*FString(Bone).Replace(TEXT("."), TEXT("_"))));
	}
	if (B == INDEX_NONE)
	{
		return false;
	}
	// component space of the anim at that frame
	const FAnimExtractContext Ctx(double(FMath::Clamp(Seconds, 0.f, float(FMath::Max(0, W->AnimLengthFrames(Seq) - 1)) / NM::FrameRate)));
	FTransform Comp = FTransform::Identity;
	for (int32 I = B; I != INDEX_NONE && Ref.GetParentIndex(I) != INDEX_NONE; I = Ref.GetParentIndex(I))
	{
		FTransform L;
		NMMontages::Source(Seq)->GetBoneTransform(L, FSkeletonPoseBoneIndex(I), Ctx, false);
		Comp = Comp * L;
	}
	Out = Comp * W->Mesh->GetRelativeTransform() * Actor;
	return true;
}

void ANMObject::GetHeldContacts(TArray<FVector>& Out) const
{
	Out.Reset();
	const ANMWrestler* H = Holder.Get();
	const USkeletalMeshComponent* M = H ? H->GetBodyMesh() : nullptr;
	FTransform Hand;
	if (!M || !H->PosedBone(TEXT("hand.R"), Hand))
	{
		GetContactWorld(Out);
		return;
	}
	const FName Bone = M->GetBoneIndex(TEXT("hand.R")) != INDEX_NONE ? FName(TEXT("hand.R")) : FName(TEXT("hand_R"));
	const FTransform X = HeldRelative(M, Bone) * Hand;
	for (const FVector& C : ContactLocal)
	{
		Out.Add(NM::DrawnToGame(X.TransformPosition(C)));
	}
}

bool ANMObject::GetHeldEndsAt(float Seconds, FVector& OutA, FVector& OutB) const
{
	const ANMWrestler* H = Holder.Get();
	const USkeletalMeshComponent* M = H ? H->GetBodyMesh() : nullptr;
	FTransform Hand;
	if (!M || ContactLocal.Num() == 0 || !LogicBoneWorldAt(H, Seconds, TEXT("hand.R"), Hand))
	{
		return false;
	}
	const FName Bone = M->GetBoneIndex(TEXT("hand.R")) != INDEX_NONE ? FName(TEXT("hand.R")) : FName(TEXT("hand_R"));
	const FTransform X = HeldRelative(M, Bone) * Hand;
	int32 A = 0, B = ContactLocal.Num() - 1;
	if (ContactLocal.Num() > 2)
	{
		float Best = -1.f;
		for (int32 I = 0; I < ContactLocal.Num(); ++I)
		{
			for (int32 J = I + 1; J < ContactLocal.Num(); ++J)
			{
				const float D = FVector::DistSquared(ContactLocal[I], ContactLocal[J]);
				if (D > Best) { Best = D; A = I; B = J; }
			}
		}
	}
	OutA = NM::DrawnToGame(X.TransformPosition(ContactLocal[A]));
	OutB = NM::DrawnToGame(X.TransformPosition(ContactLocal[B]));
	return true;
}

bool ANMObject::HitCircle(const FVector2D& From, FVector2D& OutCentre, float& OutRadius, float& OutY) const
{
	TArray<FVector> Pts;
	if (Holder.IsValid())
	{
		GetHeldContacts(Pts);
	}
	else
	{
		GetContactWorld(Pts);
	}
	if (Pts.Num() == 0)
	{
		Pts.Add(GetObjectLocation());
	}
	FVector Near = Pts[0], Far = Pts[0];
	float DNear = TNumericLimits<float>::Max(), DFar = -1.f, YMin = TNumericLimits<float>::Max();
	for (const FVector& P : Pts)
	{
		const float D = FVector2D::Distance(FVector2D(P), From);
		if (D < DNear) { DNear = D; Near = P; }
		if (D > DFar) { DFar = D; Far = P; }
		YMin = FMath::Min(YMin, float(P.Z));
	}
	OutCentre = 0.5f * (FVector2D(Near) + FVector2D(Far));
	OutRadius = 0.5f * FVector2D::Distance(FVector2D(Near), FVector2D(Far));
	OutY = YMin;
	return true;
}

bool ANMObject::CircleHits(const FVector2D& From, const ANMWrestler* V) const
{
	if (!V || !V->GetBodyMesh())
	{
		return false;
	}
	// the points: held = the holder's pose shown after the previous update
	TArray<FVector> Pts;
	if (Holder.IsValid())
	{
		GetHeldContacts(Pts);
	}
	else
	{
		GetContactWorld(Pts);
	}
	if (Pts.Num() == 0)
	{
		Pts.Add(GetObjectLocation());
	}
	FVector Near = Pts[0], Far = Pts[0];
	float DNear = TNumericLimits<float>::Max(), DFar = -1.f, YMin = TNumericLimits<float>::Max();
	for (const FVector& P : Pts)
	{
		const float D = FVector2D::Distance(FVector2D(P), From);
		if (D < DNear) { DNear = D; Near = P; }
		if (D > DFar) { DFar = D; Far = P; }
		YMin = FMath::Min(YMin, float(P.Z));
	}
	const FVector2D Centre = 0.5f * (FVector2D(Near) + FVector2D(Far));
	const float R = 0.5f * FVector2D::Distance(FVector2D(Near), FVector2D(Far));
	// the victim: joints 1..19 of the pose shown after the previous update; the head and the pelvis with their roster radii (-NMOldHitRadii: 13.5 / 26)
	float MinY = TNumericLimits<float>::Max();
	FVector2D Head(V->PelvisWorld()), Pelvis(V->PelvisWorld());
	for (int32 K = 1; K <= 19; ++K)
	{
		FVector G;
		if (V->PosedJoint(K, G))
		{
			MinY = FMath::Min(MinY, float(G.Z));
			if (K == 1) Pelvis = FVector2D(G);
			if (K == 5) Head = FVector2D(G);
		}
	}
	if (MinY == TNumericLimits<float>::Max() || YMin < MinY || YMin > MinY + 180.f)
	{
		return false;
	}
	static const bool bOldR = FParse::Param(FCommandLine::Get(), TEXT("NMOldHitRadii"));
	const float RHead = (bOldR || !V->Row.JointRadii.IsValidIndex(5)) ? 13.5f : V->Row.JointRadii[5];
	const float RPelvis = (bOldR || !V->Row.JointRadii.IsValidIndex(1)) ? 26.f : V->Row.JointRadii[1];
	const float DH = FVector2D::Distance(Centre, Head), DP = FVector2D::Distance(Centre, Pelvis);
	const bool bHit = DH <= R + RHead || DP <= R + RPelvis;
	UE_LOG(LogTemp, Log, TEXT("NMHITW circle r %.1f: head %.1f <= %.1f, pelvis %.1f <= %.1f -> %d, f%d"), R, DH, R + RHead, DP, R + RPelvis, bHit ? 1 : 0, Holder.IsValid() ? Holder->AnimFrame : -1);
	return bHit;
}

bool ANMObject::TopCrossedBy(const FVector& P, float Up, float Down) const
{
	const int32 N = Contacts.Num();
	if (N != 2 && N != 4 && N != 8)
	{
		return false;
	}
	FVector Q[4];
	int32 Count = 4;
	if (N == 2)
	{
		Count = 2;
		Q[0] = Contacts[0];
		Q[1] = Contacts[1];
	}
	else
	{
		Q[0] = Contacts[0];
		Q[1] = Contacts[1];
		Q[2] = N == 4 ? Contacts[3] : Contacts[2];
		Q[3] = N == 4 ? Contacts[2] : Contacts[3];
	}
	float Top = 0.f;
	for (int32 i = 0; i < Count; ++i)
	{
		Top += Q[i].Z / float(Count);
	}
	if (Top > P.Z + Up || Top < P.Z - Down)
	{
		return false;
	}
	const FVector2D At(P);
	if (Count == 2)
	{
		const FVector2D A(Q[0]), B(Q[1]);
		const FVector2D AB = B - A;
		const float T = FVector2D::DotProduct(At - A, AB) / FMath::Max(1.f, AB.SizeSquared());
		return T >= 0.f && T <= 1.f && FVector2D::Distance(At, A + AB * T) <= 15.f;
	}
	int32 Sign = 0;
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector2D A(Q[i]), B(Q[(i + 1) % 4]);
		const float C = (B.X - A.X) * (At.Y - A.Y) - (B.Y - A.Y) * (At.X - A.X);
		const int32 S = C > 0.f ? 1 : -1;
		if (Sign != 0 && S != Sign)
		{
			return false;
		}
		Sign = S;
	}
	return true;
}

void ANMObject::PlaySound(const ANMWrestler* W, int32 Col) const
{
	// func_801445F8: a direct sfx id, the volume by the camera distance to that wrestler
	const ANMPropManager* M = Manager.Get();
	if (!M || !M->GetFx() || Col < 0 || Col > 4)
	{
		return;
	}
	const FVector2D Where = W ? W->GetPelvisGround() : FVector2D(GetObjectLocation());
	// a weapon with its own recordings
	if (PlayRowSound(Col <= 1 ? Row.StrikeSounds : Row.DropSounds, W))
	{
		return;
	}
	const int32 SoundType = Row.SoundType >= 0 ? Row.SoundType : PropType;
	if (SoundType < 0 || SoundType >= 26)
	{
		return;
	}
	UE_LOG(LogTemp, Log, TEXT("NMOBJSND type %d col %d sfx %d"), PropType, Col, ObjSfx(SoundType, Col));
	M->GetFx()->PlaySfx(ObjSfx(SoundType, Col), &Where, false, W);
}

void ANMObject::AnglesFromWorld(const FQuat& World, const FQuat& Root)
{
	A5C = W12(FMath::RoundToInt(-Root.GetTwistAngle(FVector::ZAxisVector) / Ang12));
	const FQuat Inner = FQuat(FVector::ZAxisVector, A5C * Ang12) * World;
	const FVector C0 = Inner.RotateVector(FVector::XAxisVector), C1 = Inner.RotateVector(FVector::YAxisVector);
	const FVector C2 = Inner.RotateVector(FVector::ZAxisVector);
	const float Beta = FMath::Asin(FMath::Clamp(-C1.X, -1.f, 1.f));
	const float Alpha = FMath::Atan2(C1.Z, C1.Y);
	const float Gamma = FMath::Atan2(C2.X, C0.X);
	A50 = W12(FMath::RoundToInt(-Alpha / Ang12));
	A54 = W12(FMath::RoundToInt(-Beta / Ang12));
	A58 = W12(FMath::RoundToInt(-Gamma / Ang12));
}

void ANMObject::Release(int32 Mode, ANMWrestler* From)
{
	// func_80141880
	if (Mode == 4)
	{
		Holder.Reset();
		Destroy();
		return;
	}
	if (From && From->GetRing())
	{
		ObjRing = From->GetRing();
	}
	NM::FRingScope RingScope(ObjRing.Get());
	FTransform Held = GetActorTransform();
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Holder.Reset();
	LastHit.Reset();
	ReleasePoint = NM::DrawnToGame(From && From->GetBodyMesh() ? FVector(From->GetBodyMesh()->GetBoneLocation(TEXT("pelvis"))) : Held.GetLocation());
	if (From && From->GetLocationArea() == ENMLocation::Ring)
	{
		const float Edge = NM::Ring().RopePlane - 5.f, In = NM::Ring().RopePlane - 30.f;
		ReleasePoint.X = FMath::Abs(ReleasePoint.X) >= Edge ? FMath::Sign(ReleasePoint.X) * In : ReleasePoint.X;
		ReleasePoint.Y = FMath::Abs(ReleasePoint.Y) >= Edge ? FMath::Sign(ReleasePoint.Y) * In : ReleasePoint.Y;
	}
	// func_80140000: the position and the four angles from the hand
	Pos = PrevPos = NM::DrawnToGame(Held.GetLocation());
	const USkeletalMeshComponent* Body = From ? From->GetBodyMesh() : nullptr;
	// the Euler set is the ring's local frame: the ring's yaw comes off
	const FQuat Root = Body ? FQuat(FVector::ZAxisVector, (Body->GetComponentRotation().Yaw - NM::Frame().YawDeg) * PI / 180.f) : FQuat::Identity;
	if (!NM::Frame().bIdentity)
	{
		Held.SetRotation(NM::Frame().Quat().Inverse() * Held.GetRotation());
	}
	AnglesFromWorld(Held.GetRotation(), Root);
	PrevQuat = Orientation();
	Timer = 0;
	Flags = 0x0008;
	Vel = Acc = FVector::ZeroVector;
	Spin = 0;
	const float FacingYaw = From ? From->GetFacing() : 0.f;
	auto Dir = [](float Deg, float S) { return FVector(S * FMath::Cos(FMath::DegreesToRadians(Deg)), S * FMath::Sin(FMath::DegreesToRadians(Deg)), 0.f); };
	switch (Mode)
	{
	case 0:
		Flags |= 0x0010;
		Vel.Z = float(ObjRand(0, 6) + 16);
		Acc.Z = -1.75f;
		Spin = FMath::TruncToInt(float(ObjRand(0, 9) - 5) * 11.3778f);
		break;
	case 1:
		Flags |= 0x0020;
		Vel = Dir(FacingYaw + 80.f, 3.f);
		Vel.Z = -5.25f;
		Acc.Z = -1.75f;
		break;
	case 2:
		Flags |= 0x0440;
		Vel.Z = -10.f;
		if (bStandOnRelease)
		{
			Flags |= FlagUpright;
			A50 = -0x400;
			A54 = 0;
			break;
		}
		Turn12(A50, FMath::Abs(A50) >= 0x400 ? 0x800 : 0, 0x400);
		Turn12(A58, FMath::Abs(A58) >= 0x400 ? 0x800 : 0, 0x400);
		break;
	default:
	{
		Flags |= 0x0080;
		const bool bLob = From && From->GetLocationArea() == ENMLocation::Floor && From->GetOpponentArea() == ENMLocation::Ring;
		Vel = Dir(FacingYaw, bLob ? 30.f * 0.65f : 30.f);
		Vel.Z = bLob ? float(ObjRand(0, 4) + 17) : 5.f;
		Acc = FVector(-Vel.X / 75.f, -Vel.Y / 75.f, -1.75f);
		Spin = FMath::TruncToInt(float(ObjRand(0, 19) - 10) * 11.3778f);
		break;
	}
	}
	CacheContacts();
}

void ANMObject::Collide(ANMPropManager* M, FVector& Out)
{
	// func_80140FD4: every contact point and the centre moved by the velocity
	TArray<FVector, TInlineAllocator<9>> Q;
	for (const FVector& C : Contacts)
	{
		Q.Add(C + Vel);
	}
	Q.Add(Pos + Vel);
	const int32 N = Q.Num() - 1;
	const FVector B = (Flags & 0x30) ? ReleasePoint : Pos;
	const TArray<FNMObjFace>& L = M->ObjectFaces(B);
	int32 Ground = 0;
	for (int32 i = 0; i <= N; ++i)
	{
		FVector Cur = Q[i];
		bool bAny = false;
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			const FNMObjFace* Hit = nullptr;
			FVector Push;
			for (const FNMObjFace& F : L)
			{
				if (SegmentFace(B, Cur, F, Push))
				{
					Hit = &F;
					break;
				}
			}
			if (!Hit)
			{
				break;
			}
			Cur += Push;
			bAny = true;
			Ground += Hit->bGround ? 1 : 0;
			static const bool bLogObj = FParse::Param(FCommandLine::Get(), TEXT("NMLogObj"));
			if (bLogObj)
			{
				UE_LOG(LogTemp, Log, TEXT("NMOBJHIT type %d point %d/%d B (%.0f,%.0f,%.0f) face %d n (%.2f,%.2f,%.2f) ground %d push (%.1f,%.1f,%.1f)"),
					PropType, i, N, B.X, B.Y, B.Z, int32(Hit - L.GetData()), Hit->N.X, Hit->N.Y, Hit->N.Z, Hit->bGround ? 1 : 0, Push.X, Push.Y, Push.Z);
			}
		}
		if (bAny)
		{
			const FVector D = Cur - Q[i];
			for (int32 j = i; j <= N; ++j)
			{
				Q[j] += D;
			}
		}
	}
	Out = Q[N] - Pos;
	if (Flags & 0x0004)
	{
		if (!Ground)
		{
			Flags = 0x0008;
		}
		return;
	}
	if (!Ground)
	{
		return;
	}
	if (Flags & 0x0400)
	{
		if (!(Flags & 0x0800) && !(PropType == 25 && (Flags & FlagUpright)))
		{
			PlaySound(OwnerWrestler.Get(), 2);
		}
		Flags |= 0x0800;
		Vel.Z = -10.f;
	}
	else
	{
		// the first contact: xz / 3, a hop of |vy| / 5, the landing sound
		Vel.X /= 3.f;
		Vel.Y /= 3.f;
		Flags |= 0x0400;
		Vel.Z = FMath::Abs(Vel.Z / (PropType == 25 ? 10.f : 5.f));
		Acc.Z = -1.75f;
		PlaySound(OwnerWrestler.Get(), 2);
	}
}

void ANMObject::LieFlat()
{
	// lie flat one axis per update, the one nearer flat first; both within 11 -> settle
	const int32 E50 = FMath::Abs(W12(-A50)), E58 = FMath::Abs(W12(-A58));
	auto T = [](int32 E) { return E < 0x400 ? 0 : 0x800; };
	if (E58 >= E50)
	{
		if (E50 != 0 && E50 != 0x800) Turn12(A50, T(E50), 0x71); else Turn12(A58, T(E58), 0x71);
	}
	else
	{
		if (E58 != 0 && E58 != 0x800) Turn12(A58, T(E58), 0x71); else Turn12(A50, T(E50), 0x71);
	}
	auto Near = [](int32 A) { return FMath::Abs(W12(A)) < 11 || FMath::Abs(W12(A - 0x800)) < 11; };
	if (Near(A50) && Near(A58))
	{
		Flags |= 0x0200;
	}
}

void ANMObject::StepObject(ANMPropManager* M)
{
	// func_80140A84
	Manager = M;
	PrevPos = Pos;
	PrevQuat = Orientation();
	if (PropType == 25)
	{
		StepHinge();
	}
	if (Holder.IsValid())
	{
		return;
	}
	if (Flags & 0x0004)
	{
		Vel.X = Vel.Y = Acc.X = Acc.Y = 0.f;
		if (PropType != 25)
		{
			FVector Tmp;
			Collide(M, Tmp);
		}
		else
		{
			StepLadder(M);
		}
		CacheContacts();
		return;
	}
	if (!(Flags & 0x0008))
	{
		return;
	}
	if (PropType == 25 && !(Flags & FlagUpright) && ((Flags & FlagOpen) || HingeDeg > 0.f))
	{
		// any moving update with the upright flag clear: closed at once
		SetHinge(false, 1);
		Flags &= ~FlagOpen;
	}
	FVector Out;
	Collide(M, Out);
	if (PropType == 25 && (Flags & FlagUpright) && (Flags & 0x0400) && (Flags & 0x0800))
	{
		// the ladder being stood up lands and stands on the mat, the table top or the floor
		Pos += Out;
		Pos.Z = Pos.Z >= 153.f ? 216.f : 126.f;
		Flags = 0x0004 | FlagUpright | FlagWobble;
		Timer = 0;
		Vel = FVector(0.f, 0.f, -5.25f);
		Acc = FVector(0.f, 0.f, -1.75f);
		SavedPos = Pos;
		StepLadder(M);
		CacheContacts();
		UE_LOG(LogTemp, Log, TEXT("NMLADDER stands at (%.1f, %.1f, %.1f), a58 0x%X a5C 0x%X"), Pos.X, Pos.Y, Pos.Z, A58 & 0xFFF, A5C & 0xFFF);
		return;
	}
	static const bool bLogObj = FParse::Param(FCommandLine::Get(), TEXT("NMLogObj"));
	if (bLogObj)
	{
		UE_LOG(LogTemp, Log, TEXT("NMOBJ type %d pos (%.1f,%.1f,%.1f) -> (%.1f,%.1f,%.1f) vel (%.1f,%.1f,%.1f) flags 0x%X points %d"), PropType,
			Pos.X, Pos.Y, Pos.Z, Pos.X + Out.X, Pos.Y + Out.Y, Pos.Z + Out.Z, Vel.X, Vel.Y, Vel.Z, Flags, Contacts.Num());
	}
	Pos += Out;
	Vel += Acc;
	A5C = W12(A5C + Spin);
	const float Sv = FVector2D(Vel.X, Vel.Y).Size(), Sa = FVector2D(Acc.X, Acc.Y).Size();
	if (Sv <= Sa || Sv < 1.5f)
	{
		Vel.X = Vel.Y = Acc.X = Acc.Y = 0.f;
	}
	if ((Flags & 0x0400) && (Flags & 0x0800))
	{
		if (Flags & 0x0200)
		{
			// settling: 5 updates of velocity / spin decay, then rest
			if (Timer < 5)
			{
				const float K = float(5 - Timer);
				Vel.X -= Vel.X / K;
				Vel.Y -= Vel.Y / K;
				Spin = FMath::TruncToInt(float(Spin) - float(Spin) / K);
			}
			else
			{
				Flags = 0x0004;
				Vel = FVector(0.f, 0.f, -5.25f);
				Acc = FVector(0.f, 0.f, -1.75f);
			}
			++Timer;
		}
		else
		{
			LieFlat();
		}
	}
	if (Pos.Z < -20.f)
	{
		Destroy();
		return;
	}
	CacheContacts();
}

void ANMObject::UpdatePresentation(float Alpha)
{
	if (ANMWrestler* H = Holder.Get())
	{
		USkeletalMeshComponent* M = H->GetBodyMesh();
		if (M && GetRootComponent()->GetAttachParent() != M)
		{
			const FName Bone = M->GetBoneIndex(TEXT("hand.R")) != INDEX_NONE ? FName(TEXT("hand.R")) : FName(TEXT("hand_R"));
			const FTransform Rel = HeldRelative(M, Bone);
			AttachToComponent(M, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Bone);
			SetActorRelativeTransform(Rel);
		}
		return;
	}
	// func_80025F40: drawn with the drawn-space Euler set
	NM::FRingScope RingScope(ObjRing.Get());
	const FQuat Shown = FQuat::Slerp(PrevQuat, Orientation(), Alpha);
	SetActorLocationAndRotation(NM::GameToDrawn(FMath::Lerp(PrevPos, Pos, Alpha)), NM::Frame().bIdentity ? Shown : NM::Frame().Quat() * Shown);
	// NM's contact tables rest some objects up to ~16 cm into the floor
	if (Flags & 0x0404)
	{
		const FVector P = NM::DrawnToGame(GetActorLocation());
		const ANMPropManager* M = Manager.Get();
		const float Surface = NM::Frame().Origin.Z + (M ? M->SurfaceUnder(FVector2D(P)) : 0.f);
		float Bottom = TNumericLimits<float>::Max();
		TArray<UStaticMeshComponent*> Models;
		GetComponents(Models);
		for (const UStaticMeshComponent* C : Models)
		{
			Bottom = FMath::Min(Bottom, float(C->Bounds.Origin.Z - C->Bounds.BoxExtent.Z));
		}
		if (Bottom < Surface && Surface - Bottom < 40.f)
		{
			AddActorWorldOffset(FVector(0.f, 0.f, Surface - Bottom));
		}
		else if (Bottom > Surface && Bottom - Surface < 25.f)
		{
			AddActorWorldOffset(FVector(0.f, 0.f, Surface - Bottom));
		}
	}
}

ANMPropManager::ANMPropManager()
{
	PrimaryActorTick.bCanEverTick = false;
}

void ANMPropManager::Setup(const TArray<ANMWrestler*>& InWrestlers, const TArray<TObjectPtr<ANMRingActor>>& InRings)
{
	Wrestlers.Reset();
	for (ANMWrestler* W : InWrestlers)
	{
		Wrestlers.Add(W);
	}
	Rings = InRings;
	// the main lists live in the frame of the match's first ring
	NM::FRingScope FirstRing(Rings.Num() > 0 ? Rings[0].Get() : nullptr);
	UWorld* World = GetWorld();
	Barricade = World->SpawnActor<ANMBarricade>();
	Barricade->Build();
	if (Rings.Num() > 0)
	{
		Barricade->Surface = Rings[0]->BarricadeSurface.LoadSynchronous();
		Rings[0]->ApplyBarricadeSurface(Barricade->Surface);
	}
	if (Rings.Num() > 0 && !Rings[0]->HasBarricadeNow(Rings.Num()))
	{
		Barricade->Remove();
	}
	Skirt = World->SpawnActor<ANMRingSkirt>();
	Skirt->Build();
	ExtraSkirts.Reset();
	for (int32 R = 1; R < Rings.Num(); ++R)
	{
		NM::FRingScope ItsRing(Rings[R]);
		ANMRingSkirt* Extra = World->SpawnActor<ANMRingSkirt>();
		Extra->Build();
		ExtraSkirts.Add(Extra);
	}
	// the placed props, in name order, the steps by NM's slot
	for (TActorIterator<ANMRingSteps> It(World); It; ++It)
	{
		if (!ANMBackstageArea::AreaOf(*It))
		{
			Steps.Add(*It);
		}
	}
	for (TActorIterator<ANMDoor> It(World); It; ++It)
	{
		if (!ANMBackstageArea::AreaOf(*It))
		{
			It->Build();
			RingDoors.Add(*It);
			TArray<FNMFace> DoorFaces;
			It->GatherFaces(DoorFaces);
			Barricade->bAisleDoor |= DoorFaces.ContainsByPredicate([](const FNMFace& F) { return F.Id == 0x0A; });
		}
	}
	Doors = RingDoors;
	Algo::Sort(Steps, [](const TObjectPtr<ANMRingSteps>& A, const TObjectPtr<ANMRingSteps>& B) { return A->StepsOrder != B->StepsOrder ? A->StepsOrder < B->StepsOrder : A->GetName() < B->GetName(); });
	for (int32 I = 0; I < Steps.Num(); ++I)
	{
		Steps[I]->Build(this, I);
	}
	for (TActorIterator<ANMAnnounceTable> It(World); It; ++It)
	{
		if (!ANMBackstageArea::AreaOf(*It))
		{
			Tables.Add(*It);
		}
	}
	Algo::Sort(Tables, [](const TObjectPtr<ANMAnnounceTable>& A, const TObjectPtr<ANMAnnounceTable>& B) { return A->GetName() < B->GetName(); });
	ApplyDevPlacement();
	for (ANMAnnounceTable* T : Tables)
	{
		T->Build();
		Barricade->Tables.Add(T);
	}
	// the placed Fight for NY props, in name order
	Entities.Reset();
	for (TActorIterator<ANMFFNYEntity> It(World); It; ++It)
	{
		if (!ANMBackstageArea::AreaOf(*It))
		{
			Entities.Add(*It);
		}
	}
	Algo::Sort(Entities, [](const TObjectPtr<ANMFFNYEntity>& A, const TObjectPtr<ANMFFNYEntity>& B) { return A->GetName() < B->GetName(); });
	for (ANMFFNYEntity* E : Entities)
	{
		E->Build();
	}
	WeaponTable = LoadObject<UDataTable>(nullptr, NMPaths::WeaponsTable);
	GenericTable = LoadObject<UDataTable>(nullptr, NMPaths::GenericTable);
	PreloadedObjectClasses.Reset();
	PreloadedObjectMeshes.Reset();
	if (WeaponTable && WeaponTable->GetRowStruct() == FNMWeaponRow::StaticStruct())
	{
		WeaponTable->ForeachRow<FNMWeaponRow>(TEXT("NMPropPreload"), [this](const FName&, const FNMWeaponRow& R)
		{
			if (UClass* Loaded = R.ActorClass.LoadSynchronous())
			{
				PreloadedObjectClasses.AddUnique(Loaded);
			}
			for (const TSoftObjectPtr<UStaticMesh>& M : R.Meshes)
			{
				if (UStaticMesh* Loaded = M.LoadSynchronous())
				{
					PreloadedObjectMeshes.AddUnique(Loaded);
				}
			}
		});
	}
	// the weapons placed in the level, each in the ring whose floor it is over
	for (TActorIterator<ANMObject> It(World); It; ++It)
	{
		ANMObject* O = *It;
		if (ANMBackstageArea::AreaOf(O))
		{
			continue;
		}
		const FNMWeaponRow* R = WeaponTable ? WeaponTable->FindRow<FNMWeaponRow>(FName(*FString::Printf(TEXT("W_%02d"), O->PropType)), TEXT("NMProps")) : nullptr;
		if (!R)
		{
			UE_LOG(LogTemp, Warning, TEXT("NMOBJ %s: no row W_%02d, left out of the match"), *O->GetName(), O->PropType);
			continue;
		}
		ANMRingActor* Home = Rings.Num() > 0 ? Rings[0].Get() : nullptr;
		for (ANMRingActor* Ring : Rings)
		{
			NM::FRingScope ItsRing(Ring);
			const NM::FRingDims& D = NM::Ring();
			const FVector P = NM::DrawnToGame(O->GetActorLocation());
			if (FMath::Abs(P.X) <= D.FloorHalfX && P.Y >= D.FloorMinZ && P.Y <= D.FloorMaxZ)
			{
				Home = Ring;
				break;
			}
		}
		NM::FRingScope ItsRing(Home);
		O->SetRing(Home);
		O->InitPlaced(*R, this);
		Objects.Add(O);
	}
	RingTables = Tables;
	RingSteps = Steps;
	RingEntities = Entities;
	RebuildFaces();
}

void ANMPropManager::GatherAreaProps(ANMBackstageArea* Area)
{
	// the area's own props, from its map
	AreaWalls.Reset();
	Doors.Reset();
	Tables.Reset();
	Steps.Reset();
	Entities.Reset();
	const ULevel* L = Area ? Area->GetLevel() : nullptr;
	if (!L)
	{
		return;
	}
	const bool bFirst = !BuiltAreas.Contains(Area);
	for (AActor* A : L->Actors)
	{
		if (ANMWall* W = Cast<ANMWall>(A))
		{
			AreaWalls.Add(W);
			if (ANMDoor* D = Cast<ANMDoor>(W))
			{
				Doors.Add(D);
			}
		}
		else if (ANMRaisedArea* R = Cast<ANMRaisedArea>(A))
		{
			Tables.Add(R);
		}
		else if (ANMLockerChair* C = Cast<ANMLockerChair>(A))
		{
			Steps.Add(C);
		}
	}
	AreaWalls.Sort([](const ANMWall& A, const ANMWall& B) { return A.GetName() < B.GetName(); });
	Tables.Sort([](const ANMAnnounceTable& A, const ANMAnnounceTable& B) { return A.GetName() < B.GetName(); });
	Steps.Sort([](const ANMRingSteps& A, const ANMRingSteps& B)
	{
		const ANMLockerChair* CA = Cast<ANMLockerChair>(&A);
		const ANMLockerChair* CB = Cast<ANMLockerChair>(&B);
		return (CA ? CA->ChairIndex : 0) != (CB ? CB->ChairIndex : 0) ? (CA ? CA->ChairIndex : 0) < (CB ? CB->ChairIndex : 0) : A.GetName() < B.GetName();
	});
	if (bFirst)
	{
		BuiltAreas.Add(Area);
		for (ANMWall* W : AreaWalls)
		{
			W->Build();
		}
		for (ANMAnnounceTable* T : Tables)
		{
			T->Build();
		}
	}
	for (int32 I = 0; I < Steps.Num(); ++I)
	{
		Steps[I]->Build(this, I);
	}
	for (ANMDoor* D : Doors)
	{
		D->SetClosed(bDoorsClosed);
	}
}

void ANMPropManager::SetActiveArea(ANMBackstageArea* Area)
{
	if (Area)
	{
		GatherAreaProps(Area);
	}
	else
	{
		AreaWalls.Reset();
		Tables = RingTables;
		Steps = RingSteps;
		Entities = RingEntities;
		Doors = RingDoors;
	}
	ActiveArea = Area;
	UE_LOG(LogTemp, Log, TEXT("NMAREAPROPS %s: %d walls, %d doors, %d raised areas, %d chairs"), Area ? *Area->GetName() : TEXT("the ring"), AreaWalls.Num(), Doors.Num(),
		Tables.Num(), Steps.Num());
	RebuildFaces();
}

void ANMPropManager::ClearObjects()
{
	// every object is freed wherever it is, a wrestler's hand included
	for (ANMWrestler* W : Wrestlers)
	{
		if (W)
		{
			W->ReleaseHeld(4);
		}
	}
	for (ANMObject* O : Objects)
	{
		if (IsValid(O) && O != Ladder && O != Prize)
		{
			O->Destroy();
		}
	}
	Objects.RemoveAll([](const TObjectPtr<ANMObject>& O) { return !IsValid(O); });
}

void ANMPropManager::RestoreAreaProps()
{
	for (ANMAnnounceTable* T : Tables)
	{
		if (!T->IsIntact())
		{
			UE_LOG(LogTemp, Log, TEXT("NMAREAPROPS %s whole again"), *T->GetName());
		}
		T->Restore();
	}
	for (ANMRingSteps* S : Steps)
	{
		if (!S->IsIntact())
		{
			UE_LOG(LogTemp, Log, TEXT("NMAREAPROPS %s whole again"), *S->GetName());
		}
		S->Restore();
	}
	RebuildFaces();
}

void ANMPropManager::SpawnAreaWeapons()
{
	const ULevel* L = ActiveArea ? ActiveArea->GetLevel() : nullptr;
	if (!L)
	{
		return;
	}
	for (AActor* A : L->Actors)
	{
		if (const ANMRoomWeapons* R = Cast<ANMRoomWeapons>(A))
		{
			R->Spawn(this);
		}
	}
}

ANMDoor* ANMPropManager::FindDoorTo(int32 Venue, int32 MatchArena) const
{
	const int32 Here = NM::Venue();
	for (ANMDoor* D : Doors)
	{
		if (D && D->LeadsTo(Here, MatchArena) == Venue)
		{
			return D;
		}
	}
	return nullptr;
}

ANMDoor* ANMPropManager::DoorOf(const FNMFace& F) const
{
	return Cast<ANMDoor>(F.Owner);
}

bool ANMPropManager::IsThrowBlockedByChair(const FNMFace& F) const
{
	for (const ANMRingSteps* S : Steps)
	{
		const ANMLockerChair* C = Cast<ANMLockerChair>(S);
		if (C && C->IsIntact() && C->FreesTableFace == F.Id && Cast<ANMRaisedArea>(F.Owner))
		{
			return true;
		}
	}
	return false;
}

void ANMPropManager::SetDoorsClosed(bool bClosed)
{
	bDoorsClosed = bClosed;
	for (TActorIterator<ANMDoor> It(GetWorld()); It; ++It)
	{
		if (ANMBackstageArea::AreaOf(*It))
		{
			It->SetClosed(bClosed);
		}
	}
	RebuildFaces();
}

void ANMPropManager::ApplyDevPlacement()
{
	// dev switches: -NMTableAt=x,y[,yaw] moves the first table, -NMTable2At=x,y[,yaw] adds a copy, -NMPlaceObj=type,x,y,z[,yaw] drops a weapon, -NMStepsAt=x,y[,yaw] moves the first steps (world / drawn coordinates)
	auto Parse = [](const TCHAR* Key, TArray<double>& Out)
	{
		FString S;
		if (!FParse::Value(FCommandLine::Get(), Key, S, false))
		{
			return false;
		}
		TArray<FString> P;
		S.ParseIntoArray(P, TEXT(","));
		Out.Reset();
		for (const FString& X : P)
		{
			Out.Add(FCString::Atod(*X));
		}
		return Out.Num() >= 2;
	};
	UWorld* World = GetWorld();
	TArray<double> V;
	if (Tables.Num() && Parse(TEXT("NMTable2At="), V))
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Tables.Add(World->SpawnActor<ANMAnnounceTable>(Tables[0]->GetClass(), FVector(V[0], V[1], 0.f), FRotator(0.f, V.Num() > 2 ? V[2] : 0.f, 0.f), SP));
	}
	if (Tables.Num() && Parse(TEXT("NMTableAt="), V))
	{
		Tables[0]->SetActorLocationAndRotation(FVector(V[0], V[1], 0.f), FRotator(0.f, V.Num() > 2 ? V[2] : 0.f, 0.f));
	}
	if (Steps.Num() && Parse(TEXT("NMStepsAt="), V))
	{
		Steps[0]->SetActorLocationAndRotation(FVector(V[0], V[1], 0.f), FRotator(0.f, V.Num() > 2 ? V[2] : 0.f, 0.f));
		Steps[0]->Build(this, 0);
	}
	// -NMPlaceObj2= .. -NMPlaceObj16= place more of them
	for (int32 K = 1; K <= 16; ++K)
	{
		if (!Parse(K == 1 ? TEXT("NMPlaceObj=") : *FString::Printf(TEXT("NMPlaceObj%d="), K), V) || V.Num() < 4)
		{
			continue;
		}
		const UDataTable* T = LoadObject<UDataTable>(nullptr, NMPaths::WeaponsTable);
		const FNMWeaponRow* R = T ? T->FindRow<FNMWeaponRow>(FName(*FString::Printf(TEXT("W_%02d"), int32(V[0]))), TEXT("NMProps")) : nullptr;
		if (R && R->ActorClass.LoadSynchronous())
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			World->SpawnActor<ANMObject>(R->ActorClass.Get(), FVector(V[1], V[2], V[3]), FRotator(0.f, V.Num() > 4 ? V[4] : 0.f, 0.f), SP);
		}
	}
}

const TArray<FNMFace>& ANMPropManager::GetFloorFaces() const
{
	if (ActiveArea)
	{
		return FloorFaces;
	}
	const ANMRingActor* R = NM::ActiveRing();
	return (R && Rings.Num() > 0 && R != Rings[0]) ? R->ExtraFloorFaces : FloorFaces;
}

void ANMPropManager::RebuildFaces()
{
	for (ANMAnnounceTable* T : Tables)
	{
		T->MarkPlaced();
	}
	for (ANMRingSteps* S : Steps)
	{
		S->MarkPlaced();
	}
	for (ANMFFNYEntity* E : Entities)
	{
		E->MarkPlaced();
	}
	NM::FRingScope FirstRing(Rings.Num() > 0 ? Rings[0].Get() : nullptr);
	FloorFaces.Reset();
	if (ActiveArea)
	{
		// a backstage area: its walls, doors, chairs and raised areas' bodies for the bodies
		for (const ANMWall* W : AreaWalls)
		{
			if (W->bForBodies)
			{
				W->GatherFaces(FloorFaces);
			}
		}
		for (const ANMRingSteps* S : Steps)
		{
			S->GatherFaces(FloorFaces);
		}
		for (const ANMAnnounceTable* T : Tables)
		{
			T->GatherFaces(FloorFaces);
		}
		ObjRing.Reset();
		ObjFloor.Reset();
		ActiveArea->GatherFloor(ObjFloor);
		const int32 NumFloor = ObjFloor.Num();
		for (const ANMWall* W : AreaWalls)
		{
			if (!W->bForObjects)
			{
				continue;
			}
			TArray<FNMFace> Ws;
			W->GatherFaces(Ws);
			float Lo = 0.f, Hi = 1000.f;
			W->GetHullZ(Lo, Hi);
			for (const FNMFace& F : Ws)
			{
				ObjFloor.Add(Wall(F, Lo, Hi));
			}
		}
		for (const ANMRingSteps* S : Steps)
		{
			TArray<FNMFace> Ws;
			S->GatherFaces(Ws);
			for (const FNMFace& F : Ws)
			{
				ObjFloor.Add(Wall(F, 0.f, 90.f));
			}
		}
		for (const ANMAnnounceTable* T : Tables)
		{
			TArray<FNMFace> Ws;
			T->GatherFaces(Ws);
			float Lo, Hi;
			T->GetBodyZ(Lo, Hi);
			for (const FNMFace& F : Ws)
			{
				ObjFloor.Add(Wall(F, Lo, Hi));
			}
		}
		ObjTables.Reset();
		ObjTables.SetNum(Tables.Num());
		for (int32 I = 0; I < Tables.Num(); ++I)
		{
			if (!Tables[I]->IsIntact())
			{
				continue;
			}
			TArray<FNMObjFace>& L = ObjTables[I];
			Tables[I]->GatherObjectTop(L);
			if (L.Num() == 0)
			{
				continue;
			}
			for (int32 F = 0; F < NumFloor; ++F)
			{
				L.Add(ObjFloor[F]);
			}
			const float Top = L[0].V[0].Z;
			TArray<FNMFace> TopWalls;
			Tables[I]->GatherTopFaces(TopWalls);
			for (const FNMFace& W : TopWalls)
			{
				L.Add(Wall(W, Top - 1000.f, Top));
			}
		}
		OuterFloor = FBox2D(ForceInit);
		ExtraObjTables.Reset();
		LogFaces(TEXT("rebuild (area)"));
		return;
	}
	Barricade->GatherFaces(FloorFaces);
	for (const ANMDoor* D : RingDoors)
	{
		D->GatherFaces(FloorFaces);
	}
	Skirt->GatherFaces(FloorFaces);
	for (const ANMRingSteps* S : Steps)
	{
		S->GatherFaces(FloorFaces);
	}
	for (const ANMAnnounceTable* T : Tables)
	{
		T->GatherFaces(FloorFaces);
	}
	for (const ANMFFNYEntity* E : Entities)
	{
		E->GatherFaces(FloorFaces);
	}

	// the object lists: the ring part from the ring's volumes
	BuildRingObjectFaces(ObjRing, ObjFloor);
	TArray<FNMFace> Walls;
	Barricade->GatherFaces(Walls);
	for (const ANMDoor* D : RingDoors)
	{
		D->GatherFaces(Walls);
	}
	for (const FNMFace& W : Walls)
	{
		ObjFloor.Add(Wall(W, 0.f, 100.f));
	}
	BuildTableLists(ObjTables, ObjFloor);
	// a Fight for NY prop's body walls stop a thrown object over their height
	for (const ANMFFNYEntity* E : Entities)
	{
		TArray<FNMFace> Hull;
		E->GatherFaces(Hull);
		float Lo = 0.f, Hi = 100.f;
		E->GetHullZ(Lo, Hi);
		for (const FNMFace& W : Hull)
		{
			ObjFloor.Add(Wall(W, Lo, Hi));
		}
	}
	OuterFloor = FBox2D(ForceInit);
	if (!Barricade->IsIntact())
	{
		for (ANMRingActor* Ring : Rings)
		{
			NM::FRingScope ItsRing(Ring);
			const NM::FRingDims& D = NM::Ring();
			for (const FVector2D& C : { FVector2D(-D.FloorHalfX, D.FloorMinZ), FVector2D(D.FloorHalfX, D.FloorMinZ), FVector2D(D.FloorHalfX, D.AisleMaxZ), FVector2D(-D.FloorHalfX, D.AisleMaxZ) })
			{
				OuterFloor += NM::GameToDrawn(C);
			}
		}
		BuildOuterFloor(FloorFaces, ObjFloor);
	}
	// the other rings: their skirt; the mat, ropes, slopes and floor of their volumes
	ExtraObjTables.Reset();
	for (int32 R = 1; R < Rings.Num(); ++R)
	{
		NM::FRingScope ItsRing(Rings[R]);
		ANMRingActor* Ring = Rings[R];
		Ring->ExtraFloorFaces.Reset();
		if (ExtraSkirts.IsValidIndex(R - 1))
		{
			ExtraSkirts[R - 1]->GatherFaces(Ring->ExtraFloorFaces);
		}
		for (const ANMRingSteps* S : Steps)
		{
			S->GatherFaces(Ring->ExtraFloorFaces);
		}
		for (const ANMAnnounceTable* T : Tables)
		{
			T->SetInNotch(false);
			T->GatherFaces(Ring->ExtraFloorFaces);
		}
		for (const ANMFFNYEntity* E : Entities)
		{
			E->GatherFaces(Ring->ExtraFloorFaces);
		}
		BuildRingObjectFaces(Ring->ExtraObjRing, Ring->ExtraObjFloor);
		if (OuterFloor.bIsValid)
		{
			BuildOuterFloor(Ring->ExtraFloorFaces, Ring->ExtraObjFloor);
		}
		BuildTableLists(ExtraObjTables.FindOrAdd(Ring), Ring->ExtraObjFloor);
	}
	LogFaces(TEXT("rebuild"));
}

void ANMPropManager::BuildTableLists(TArray<TArray<FNMObjFace>>& OutTables, TArray<FNMObjFace>& InOutFloor) const
{
	for (const ANMAnnounceTable* T : Tables)
	{
		TArray<FNMFace> Walls;
		T->GatherFaces(Walls);
		float Lo, Hi;
		T->GetBodyZ(Lo, Hi);
		for (const FNMFace& W : Walls)
		{
			InOutFloor.Add(Wall(W, Lo, Hi));
		}
	}
	OutTables.Reset();
	OutTables.SetNum(Tables.Num());
	for (int32 I = 0; I < Tables.Num(); ++I)
	{
		if (!Tables[I]->IsIntact())
		{
			continue;
		}
		TArray<FNMObjFace>& L = OutTables[I];
		Tables[I]->GatherObjectTop(L);
		if (L.Num() == 0)
		{
			continue;
		}
		L.Add(InOutFloor[1]);
		L.Add(InOutFloor[0]);
		const float Top = L[0].V[0].Z;
		TArray<FNMFace> TopWalls;
		Tables[I]->GatherTopFaces(TopWalls);
		for (const FNMFace& W : TopWalls)
		{
			L.Add(Wall(W, Top - 1000.f, Top));
		}
	}
}

void ANMAnnounceTable::GatherObjectTop(TArray<FNMObjFace>& Out) const
{
	const UNMHullBoxComponent* H = Hull(ENMHullRole::ObjectTop);
	if (!H)
	{
		return;
	}
	FVector V[4];
	H->GetTopQuadWorld(V);
	Out.Add(Quad(NM::DrawnToGame(V[0]), NM::DrawnToGame(V[1]), NM::DrawnToGame(V[2]), NM::DrawnToGame(V[3]), FVector::UpVector, true));
}

float ANMPropManager::SurfaceUnder(const FVector2D& P) const
{
	if (ActiveArea)
	{
		// func_8011E128: 0 everywhere backstage; on an intact raised area its top
		if (const ANMAnnounceTable* T = FindTableOver(P))
		{
			TArray<FNMObjFace> Top;
			T->GatherObjectTop(Top);
			return Top.Num() ? float(Top[0].V[0].Z) : 0.f;
		}
		return 0.f;
	}
	const NM::FRingDims& D = NM::Ring();
	if (FMath::Abs(P.X) <= D.RopePlane && FMath::Abs(P.Y) <= D.RopePlane)
	{
		return D.MatZ;
	}
	if (const ANMAnnounceTable* T = FindTableOver(P))
	{
		TArray<FNMObjFace> Top;
		T->GatherObjectTop(Top);
		return Top.Num() ? float(Top[0].V[0].Z) : D.MatZ;
	}
	return 0.f;
}

ANMAnnounceTable* ANMPropManager::FindTableOver(const FVector2D& P) const
{
	for (ANMAnnounceTable* T : Tables)
	{
		if (T->IsIntact() && T->IsOver(P))
		{
			return T;
		}
	}
	return nullptr;
}

ANMAnnounceTable* ANMPropManager::FindAnyTableOver(const FVector2D& P) const
{
	for (ANMAnnounceTable* T : Tables)
	{
		if (T->IsOver(P))
		{
			return T;
		}
	}
	return nullptr;
}

void ANMBarricade::AddOuterWalls(TArray<FNMFace>& Out, const FBox2D& World) const
{
	const FVector2D Inside = NM::DrawnToGame(World.GetCenter());
	const FVector2D C[4] = { NM::DrawnToGame(World.Min), NM::DrawnToGame(FVector2D(World.Max.X, World.Min.Y)), NM::DrawnToGame(World.Max), NM::DrawnToGame(FVector2D(World.Min.X, World.Max.Y)) };
	for (int32 I = 0; I < 4; ++I)
	{
		AddWall(Out, C[I], C[(I + 1) & 3], Inside, 0x0E, 0x1121);
	}
}

void ANMPropManager::BuildOuterFloor(TArray<FNMFace>& InOutFloorFaces, TArray<FNMObjFace>& InOutObjFloor) const
{
	TArray<FNMFace> Outer;
	Barricade->AddOuterWalls(Outer, OuterFloor);
	InOutFloorFaces.Append(Outer);
	for (const FNMFace& W : Outer)
	{
		InOutObjFloor.Add(Wall(W, 0.f, 100.f));
	}
	// the floor quad and the aisle of this ring give way to the one big floor
	const FVector A = NM::DrawnToGame(FVector(OuterFloor.Min.X, OuterFloor.Min.Y, NM::Frame().Origin.Z));
	const FVector B = NM::DrawnToGame(FVector(OuterFloor.Max.X, OuterFloor.Min.Y, NM::Frame().Origin.Z));
	const FVector C = NM::DrawnToGame(FVector(OuterFloor.Max.X, OuterFloor.Max.Y, NM::Frame().Origin.Z));
	const FVector D = NM::DrawnToGame(FVector(OuterFloor.Min.X, OuterFloor.Max.Y, NM::Frame().Origin.Z));
	InOutObjFloor[0] = Quad(A, B, C, D, FVector::UpVector, true);
}

void ANMPropManager::BuildRingObjectFaces(TArray<FNMObjFace>& OutRing, TArray<FNMObjFace>& OutFloor)
{
	// the object lists: ring = the mat and the 4 rope planes facing in
	const NM::FRingDims& D = NM::Ring();
	const float P = D.RopePlane, Lo = D.RopeBandLow, Hi = D.RopeBandHigh, Sk = D.SkirtPlane, Mz = D.MatZ;
	const FVector Up = FVector::UpVector;
	OutRing.Reset();
	OutRing.Add(Quad(FVector(-P, -P, Mz), FVector(P, -P, Mz), FVector(P, P, Mz), FVector(-P, P, Mz), Up, true));
	OutFloor.Reset();
	OutFloor.Add(Quad(FVector(-D.FloorHalfX, D.FloorMinZ, 0.f), FVector(D.FloorHalfX, D.FloorMinZ, 0.f), FVector(D.FloorHalfX, D.FloorMaxZ, 0.f), FVector(-D.FloorHalfX, D.FloorMaxZ, 0.f), Up, true));
	OutFloor.Add(Quad(FVector(-D.AisleHalfX, D.FloorMaxZ, 0.f), FVector(D.AisleHalfX, D.FloorMaxZ, 0.f), FVector(D.AisleHalfX, D.AisleMaxZ, 0.f), FVector(-D.AisleHalfX, D.AisleMaxZ, 0.f), Up, true));
	for (int32 S = 0; S < 4; ++S)
	{
		const FVector2D N = ANMRopes::Outward(S), A = ANMRopes::AlongAxis(S);
		const FVector2D C = N * P;
		OutRing.Add(Quad(FVector(C - A * P, Lo), FVector(C + A * P, Lo), FVector(C + A * P, Hi), FVector(C - A * P, Hi), FVector(-N, 0.f), false));
		const FVector2D O = N * Sk;
		// trapezoids: adjacent slopes meet on the corner diagonal
		OutFloor.Add(Quad(FVector(C - A * P, Hi), FVector(C + A * P, Hi), FVector(O + A * Sk, 0.f), FVector(O - A * Sk, 0.f),
			FVector(N * 0.975f, 0.222f), false));
	}
}

const TArray<FNMObjFace>& ANMPropManager::ObjectFaces(const FVector& B) const
{
	// func_8012DDD8: the region whose polygon a vertical ray at B meets first
	if (ActiveArea)
	{
		// a raised area's top (its own region), else the floor, else nothing (outside the room)
		for (int32 I = 0; I < ObjTables.Num() && I < Tables.Num(); ++I)
		{
			if (ObjTables[I].Num() && Tables[I]->IsOver(FVector2D(B)))
			{
				return ObjTables[I];
			}
		}
		return ActiveArea->IsOverFloor(FVector2D(B)) ? ObjFloor : ObjNone;
	}
	const ANMRingActor* R = NM::ActiveRing();
	const bool bExtra = R && Rings.Num() > 0 && R != Rings[0];
	const NM::FRingDims& D = NM::Ring();
	if (FMath::Abs(B.X) <= D.RopePlane && FMath::Abs(B.Y) <= D.RopePlane)
	{
		return bExtra ? R->ExtraObjRing : ObjRing;
	}
	const TArray<TArray<FNMObjFace>>* TableLists = bExtra ? ExtraObjTables.Find(R) : &ObjTables;
	for (int32 I = 0; TableLists && I < TableLists->Num() && I < Tables.Num(); ++I)
	{
		if ((*TableLists)[I].Num() && Tables[I]->IsOver(FVector2D(B)))
		{
			return (*TableLists)[I];
		}
	}
	// the floor and the aisle; nothing else exists
	const bool bFloor = FMath::Abs(B.X) <= D.FloorHalfX && B.Y >= D.FloorMinZ && B.Y <= D.FloorMaxZ;
	const bool bAisle = FMath::Abs(B.X) <= D.AisleHalfX && B.Y >= D.FloorMaxZ && B.Y <= D.AisleMaxZ;
	const bool bOuter = OuterFloor.bIsValid && OuterFloor.IsInside(NM::GameToDrawn(FVector2D(B)));
	return bFloor || bAisle || bOuter ? (bExtra ? R->ExtraObjFloor : ObjFloor) : ObjNone;
}

void ANMPropManager::StepProps()
{
	// a table / the steps moved by a Blueprint or the level: the lists follow it
	bool bMoved = false;
	for (const ANMAnnounceTable* T : Tables)
	{
		bMoved |= T->HasMoved();
	}
	for (const ANMRingSteps* St : Steps)
	{
		bMoved |= St->HasMoved();
	}
	for (const ANMFFNYEntity* E : Entities)
	{
		bMoved |= E->HasMoved();
	}
	if (bMoved)
	{
		RebuildFaces();
	}
	Objects.RemoveAll([](const TObjectPtr<ANMObject>& O) { return !IsValid(O); });
	for (ANMObject* O : Objects)
	{
		NM::FRingScope ObjectScope(O->GetRing());
		if (O->IsLive() && !O->GetHolder())
		{
			ANMWrestler* Thrower = O->GetOwnerWrestler();
			const FVector2D From = Thrower ? Thrower->PelvisWorld() : FVector2D(O->GetObjectLocation());
			bool bHitBody = false;
			TArray<ANMWrestler*, TInlineAllocator<8>> Order;
			if (Thrower && Thrower->GetOpponent() && Wrestlers.Contains(Thrower->GetOpponent()))
			{
				Order.Add(Thrower->GetOpponent());
			}
			for (ANMWrestler* W : Wrestlers)
			{
				Order.AddUnique(W);
			}
			for (ANMWrestler* W : Order)
			{
				if (!W || W == Thrower || O->LastHit.Get() == W || W->GetRing() != O->GetRing() || !W->IsThrownTarget() || !O->CircleHits(From, W))
				{
					continue;
				}
				bHitBody = true;
				O->LastHit = W;
				W->ReceiveThrownObject(O, O->GetObjectLocation().Z - W->BaseZ());
				if (!IsValid(O) || O->GetHolder())
				{
					break;
				}
				if (O->IsLive())
				{
					O->PlaySound(W, 1);
				}
				break;
			}
			if (!IsValid(O) || O->GetHolder())
			{
				continue;
			}
			FVector2D Centre;
			float Radius = 0.f, Low = 0.f;
			if (!bHitBody && O->IsLive() && Ladder && O != Ladder && !Ladder->GetHolder() && (Ladder->GetFlags() & (0x0104 | ANMObject::FlagTopple)) == 0x0104
				&& O->HitCircle(From, Centre, Radius, Low))
			{
				// the wrestlers first, then the upright ladder: the sound with no wrestler
				const FVector LP = Ladder->GetObjectLocation();
				if (FVector2D::Distance(Centre, FVector2D(LP)) <= Radius + 60.f && FMath::Abs(Low - LP.Z) <= 126.f)
				{
					Ladder->KnockLadder(9, FVector2D(O->Vel).GetSafeNormal());
					O->PlaySound(nullptr, 1);
					O->Vel.X *= 0.1f;
					O->Vel.Y *= 0.1f;
					O->Vel.Z = float(FMath::RandRange(0, 6) + 10);
					O->Deflect();
				}
			}
		}
		O->StepObject(this);
	}
	Objects.RemoveAll([](const TObjectPtr<ANMObject>& O) { return !IsValid(O); });
	for (ANMWrestler* W : Wrestlers)
	{
		const USkeletalMeshComponent* M = W ? W->GetBodyMesh() : nullptr;
		if (!M)
		{
			continue;
		}
		NM::FRingScope WrestlerScope(W->GetRing());
		if ((W->State == ENMState::Walk || (W->State == ENMState::Run && W->RunStep == 2)) && (W->StateFrame == 0 || W->AnimFrame == 1))
		{
			for (const TCHAR* Foot : { TEXT("foot.L"), TEXT("foot.R") })
			{
				const FVector P = NM::BoneGame(M, Foot);
				ANMObject* Kicked = nullptr;
				for (ANMObject* O : Objects)
				{
					if (O->IsResting() && O->GetRing() == W->GetRing() && O->TopCrossedBy(P, 90.f, 10.f))
					{
						Kicked = O;
						break;
					}
				}
				if (Kicked)
				{
					Kicked->PlaySound(W, 3);
					break;
				}
			}
		}
		// func_801442F8: at the anim's body-land frame, nine body joints over a resting object
		int32 LandFrame = 0;
		if (W->CurAnim && NMNotifies::FindEvent(W->CurAnim, ENMEvent::BodyLand, LandFrame) && W->AnimFrame == LandFrame)
		{
			auto Priority = [](int32 T) { return T == 25 ? 4 : T == 19 ? 3 : (T == 11 || T == 12 || (T >= 14 && T <= 18) || T == 20 || T == 21 || T == 24) ? 2 : 1; };
			static const bool bLogLand = FParse::Param(FCommandLine::Get(), TEXT("NMLogObj"));
			if (bLogLand)
			{
				const FVector Pv = NM::BoneGame(M, TEXT("pelvis"));
				UE_LOG(LogTemp, Log, TEXT("NMBODYLAND %s %s f%d pelvis (%.0f,%.0f,%.0f)"), *W->GetName(), *W->CurAnim->GetName(), LandFrame, Pv.X, Pv.Y, Pv.Z);
				for (ANMObject* O : Objects)
				{
					const FVector C0 = O->Contacts.Num() ? O->Contacts[0] : FVector::ZeroVector;
					UE_LOG(LogTemp, Log, TEXT("NMBODYLAND   object type %d resting %d flags 0x%X points %d first (%.0f,%.0f,%.0f) pos (%.0f,%.0f,%.0f)"), O->PropType, O->IsResting() ? 1 : 0, O->Flags, O->Contacts.Num(), C0.X, C0.Y, C0.Z, O->Pos.X, O->Pos.Y, O->Pos.Z);
				}
			}
			ANMObject* Best = nullptr;
			for (const TCHAR* J : { TEXT("pelvis"), TEXT("abdomen"), TEXT("chest"), TEXT("neck"), TEXT("head"), TEXT("thigh.L"),
				TEXT("upper_arm.L"), TEXT("thigh.R"), TEXT("upper_arm.R") })
			{
				const FVector P = NM::BoneGame(M, J);
				for (ANMObject* O : Objects)
				{
					if (O->IsResting() && O->GetRing() == W->GetRing() && O->TopCrossedBy(P, 90.f, 45.f) && (!Best || Priority(O->PropType) > Priority(Best->PropType)))
					{
						Best = O;
					}
				}
			}
			if (Best)
			{
				Best->PlaySound(W, 4);
				// the sound also goes into the replay's record
				const int32 Land = Best->PropType >= 0 && Best->PropType < 26 ? ObjSfx(Best->PropType, 4) : 54;
				W->ObjLandBits |= Land == 0x2F ? 4 : Land == 0 ? 0x10 : Land == 0x28 ? 8 : Land == 0x37 ? 0x20 : 2;
			}
		}
	}
}

UNMFFNYHotspotComponent* ANMPropManager::NearestEntityHotspot(const FVector2D& P, float MaxOut, FNMFace& OutFace, ANMFFNYEntity*& OutEntity) const
{
	UNMFFNYHotspotComponent* Best = nullptr;
	float BestOut = TNumericLimits<float>::Max();
	OutEntity = nullptr;
	for (ANMFFNYEntity* E : Entities)
	{
		FNMFace F;
		if (UNMFFNYHotspotComponent* H = E->StickyHotspotAt(P, FVector2D::ZeroVector, F, MaxOut))
		{
			const float Out = FMath::Abs(float(FVector2D::DotProduct(P - F.A, F.N)));
			if (Out < BestOut)
			{
				BestOut = Out;
				Best = H;
				OutFace = F;
				OutEntity = E;
			}
		}
	}
	return Best;
}

UNMFFNYHotspotComponent* ANMPropManager::HotspotAlong(const FVector2D& P, const FVector2D& Dir, float Reach, FNMFace& OutFace, ANMFFNYEntity*& OutEntity) const
{
	UNMFFNYHotspotComponent* Best = nullptr;
	float BestDist = TNumericLimits<float>::Max();
	OutEntity = nullptr;
	for (ANMFFNYEntity* E : Entities)
	{
		FNMFace F;
		float Dist = 0.f;
		UNMFFNYHotspotComponent* H = E->HotspotWallAlong(P, Dir, Reach, F, Dist);
		if (H && Dist < BestDist)
		{
			BestDist = Dist;
			Best = H;
			OutFace = F;
			OutEntity = E;
		}
	}
	return Best;
}

void ANMPropManager::StepVenue()
{
	for (ANMAnnounceTable* T : Tables)
	{
		T->StepAnim();
	}
	for (ANMFFNYEntity* E : Entities)
	{
		E->StepEntity();
	}
	LogProps();
	DrawHullDebug();
}

void ANMPropManager::LogProps() const
{
	// -NMLogProps: the regression record, one line per update
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLogProps"));
	if (!bLog)
	{
		return;
	}
	FString L;
	for (const ANMWrestler* W : Wrestlers)
	{
		if (W)
		{
			L += FString::Printf(TEXT(" W(%.3f,%.3f,%.3f y%.3f %s:%d L%d)"), W->Ground.X, W->Ground.Y, W->BaseZ(), W->Facing, *W->GetAnimName().ToString(), W->AnimFrame, int32(W->Location));
		}
	}
	for (const ANMObject* O : Objects)
	{
		if (IsValid(O))
		{
			L += FString::Printf(TEXT(" O%d(%.3f,%.3f,%.3f f%X a%d,%d,%d,%d)"), O->PropType, O->Pos.X, O->Pos.Y, O->Pos.Z, O->Flags, O->A50, O->A54, O->A58, O->A5C);
		}
	}
	for (const ANMAnnounceTable* T : Tables)
	{
		L += T->DescribePose();
	}
	UE_LOG(LogTemp, Log, TEXT("NMPROPS%s"), *L);
}

void ANMPropManager::LogFaces(const TCHAR* Why) const
{
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLogProps"));
	if (!bLog)
	{
		return;
	}
	int32 NumTable = 0;
	for (const TArray<FNMObjFace>& L : ObjTables)
	{
		NumTable += L.Num();
	}
	UE_LOG(LogTemp, Log, TEXT("NMFACES %s floor %d ring %d table %d objfloor %d"), Why, FloorFaces.Num(), ObjRing.Num(), NumTable, ObjFloor.Num());
	for (const FNMFace& F : FloorFaces)
	{
		UE_LOG(LogTemp, Log, TEXT("NMFACE %x (%.3f,%.3f)-(%.3f,%.3f) n(%.4f,%.4f) fl%x ax%x"), F.Id, F.A.X, F.A.Y, F.B.X, F.B.Y, F.N.X, F.N.Y, F.Flags, F.Axis);
	}
	auto Dump = [](const TCHAR* Name, const TArray<FNMObjFace>& L)
	{
		for (const FNMObjFace& F : L)
		{
			UE_LOG(LogTemp, Log, TEXT("NMOFACE %s (%.3f,%.3f,%.3f)(%.3f,%.3f,%.3f)(%.3f,%.3f,%.3f)(%.3f,%.3f,%.3f) n(%.4f,%.4f,%.4f) g%d"), Name,
				F.V[0].X, F.V[0].Y, F.V[0].Z, F.V[1].X, F.V[1].Y, F.V[1].Z, F.V[2].X, F.V[2].Y, F.V[2].Z, F.V[3].X, F.V[3].Y, F.V[3].Z, F.N.X, F.N.Y, F.N.Z, F.bGround ? 1 : 0);
		}
	};
	Dump(TEXT("ring"), ObjRing);
	for (const TArray<FNMObjFace>& L : ObjTables)
	{
		Dump(TEXT("table"), L);
	}
	Dump(TEXT("floor"), ObjFloor);
}

namespace
{
	TAutoConsoleVariable<int32> CVarPropDebug(TEXT("nm.PropDebug"), 0,
		TEXT("1: show the prop hull components, the live faces (magenta = walls, cyan = object quads) and NM's ROM hull (yellow)."));
}

void ANMPropManager::DrawHullDebug() const
{
#if ENABLE_DRAW_DEBUG
	static const bool bCmd = FParse::Param(FCommandLine::Get(), TEXT("NMPropDebug"));
	const bool bOn = bCmd || CVarPropDebug.GetValueOnGameThread() != 0;
	static bool bWasOn = false;
	UWorld* World = GetWorld();
	if (bOn != bWasOn)
	{
		bWasOn = bOn;
		for (TActorIterator<ANMProp> It(World); It; ++It)
		{
			It->ShowHulls(bOn);
		}
	}
	if (!bOn)
	{
		return;
	}
	const float Life = 0.1f;
	auto Line = [&](const FVector& A, const FVector& B, const FColor& C, float T)
	{
		DrawDebugLine(World, NM::GameToDrawn(A), NM::GameToDrawn(B), C, false, Life, SDPG_Foreground, T);
	};
	for (const FNMFace& F : GetFloorFaces())
	{
		const FVector A(F.A, 0.f), B(F.B, 0.f);
		Line(A + FVector(0.f, 0.f, 6.f), B + FVector(0.f, 0.f, 6.f), FColor::Magenta, 2.f);
		const FVector M = (A + B) * 0.5f;
		Line(M + FVector(0.f, 0.f, 6.f), M + FVector(F.N * 25.f, 6.f), FColor::Magenta, 1.f);
	}
	for (const TArray<FNMObjFace>& L : ObjTables)
	{
		if (L.Num())
		{
			for (int32 I = 0; I < 4; ++I)
			{
				Line(L[0].V[I], L[0].V[(I + 1) % 4], FColor::Cyan, 2.f);
			}
		}
	}
	// NM's own hull at its own place: reference only, no logic reads this
	static const FVector2D RomTable[4] = { FVector2D(113, -690), FVector2D(113, -530), FVector2D(-113, -530), FVector2D(-113, -690) };
	static const FVector2D RomSteps[4] = { FVector2D(219, 280), FVector2D(315, 378), FVector2D(378, 315), FVector2D(280, 219) };
	for (int32 I = 0; I < 3; ++I)
	{
		Line(FVector(RomTable[I], 100.f), FVector(RomTable[I + 1], 100.f), FColor::Yellow, 1.5f);
		Line(FVector(RomSteps[I], 90.f), FVector(RomSteps[I + 1], 90.f), FColor::Yellow, 1.5f);
		Line(FVector(-RomSteps[I], 90.f), FVector(-RomSteps[I + 1], 90.f), FColor::Yellow, 1.5f);
	}
#endif
}

void ANMPropManager::PresentVenue(float Alpha)
{
	for (ANMAnnounceTable* T : Tables)
	{
		T->PresentAnim(Alpha);
	}
}

void ANMPropManager::UpdatePresentation(float Alpha)
{
	// -NMLogPose: the ladder and the prize as drawn, every frame
	static const bool bLogPose = FParse::Param(FCommandLine::Get(), TEXT("NMLogPose"));
	for (ANMObject* O : Objects)
	{
		if (IsValid(O))
		{
			O->UpdatePresentation(Alpha);
			if (bLogPose && (O == Ladder || O == Prize))
			{
				NM::FRingScope RingScope(Rings.Num() > 0 ? Rings[0].Get() : nullptr);
				const FVector P = NM::DrawnToGame(O->GetActorLocation());
				const FRotator R = O->GetActorRotation();
				UE_LOG(LogTemp, Log, TEXT("NMOBJPOSE %s pos %.1f %.1f %.1f rot %.1f %.1f %.1f held %d"), O == Ladder ? TEXT("ladder") : TEXT("prize"), P.X, P.Y, P.Z,
					R.Pitch, R.Yaw, R.Roll, O->GetHolder() ? 1 : 0);
			}
		}
	}
}

const FNMFace* ANMPropManager::FindPushedFace(const FVector2D& Pelvis, const FVector2D& Stick, int32 FaceFlags) const
{
	// the last touched face with the D-pad pushing into it
	if (Stick.Size() < 0.1f)
	{
		return nullptr;
	}
	const FNMFace* Best = nullptr;
	float BestD = 30.f + 14.f;
	for (const FNMFace& F : GetFloorFaces())
	{
		if ((F.Flags & FaceFlags) != FaceFlags)
		{
			continue;
		}
		const FVector2D AB = F.B - F.A;
		const float T = FVector2D::DotProduct(Pelvis - F.A, AB) / FMath::Max(1.f, AB.SizeSquared());
		if (T < 0.f || T > 1.f)
		{
			continue;
		}
		const float D = FVector2D::DotProduct(Pelvis - (F.A + AB * T), F.N);
		// the D-pad held into it: an 8-way direction within 67.5 deg of straight into it
		if (D >= -5.f && D < BestD && FVector2D::DotProduct(Stick.GetSafeNormal(), -F.N) > 0.3827f)
		{
			BestD = D;
			Best = &F;
		}
	}
	return Best;
}

int32 ANMPropManager::PickCrowdType() const
{
	int32 Forced = -1;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMWeapon="), Forced) && Forced >= 0)
	{
		return Forced;
	}
	// a uniform pick from the crowd weapons of the games the arena ticks
	const int32 Mask = CrowdPoolMask();
	TArray<int32> Crowd;
	if (WeaponTable)
	{
		for (const TPair<FName, uint8*>& It : WeaponTable->GetRowMap())
		{
			const FNMWeaponRow* R = reinterpret_cast<const FNMWeaponRow*>(It.Value);
			if (R->bCrowd && (Mask & (1 << int32(R->Pool))))
			{
				Crowd.Add(R->Type);
			}
		}
	}
	else if (Mask & 1)
	{
		Crowd.Add(11);
	}
	if (bLadderMatch)
	{
		// func_80140694: in a ladder match the prize's two types are left out of the crowd's list
		Crowd.Remove(14);
		Crowd.Remove(22);
	}
	Crowd.Sort();
	return Crowd.Num() ? Crowd[FMath::RandRange(0, Crowd.Num() - 1)] : -1;
}

int32 ANMPropManager::CrowdPoolMask() const
{
	static int32 Forced = -2;
	if (Forced == -2 && !FParse::Value(FCommandLine::Get(), TEXT("NMWeaponPools="), Forced))
	{
		Forced = -1;
	}
	if (Forced >= 0)
	{
		return Forced;
	}
	const UNMArenaData* Arena = ANMWorldSettings::ArenaOf(this);
	return Arena ? Arena->WeaponPools : 1;
}

bool ANMPropManager::InCrowdPool(int32 Type) const
{
	const FNMWeaponRow* R = WeaponTable ? WeaponTable->FindRow<FNMWeaponRow>(FName(*FString::Printf(TEXT("W_%02d"), Type)), TEXT("NMProps"), false) : nullptr;
	return R ? (CrowdPoolMask() & (1 << int32(R->Pool))) != 0 : (CrowdPoolMask() & 1) != 0;
}

bool ANMPropManager::HasFreeObjectRow() const
{
	// func_801409B8
	int32 Rows = 4, Used = 0;
	for (int32 I = 0; I < 2; ++I)
	{
		const ANMRingSteps* S = GetSteps(I);
		Rows += S && S->IsIntact() ? 0 : 1;
	}
	for (const ANMObject* O : Objects)
	{
		Used += IsValid(O) && O != Ladder ? 1 : 0;
	}
	return Used < Rows;
}

bool ANMPropManager::StepsInUse(int32 Index) const
{
	// func_800EDC84
	for (const ANMWrestler* W : Wrestlers)
	{
		if (W && W->IsOnSteps(Index))
		{
			return true;
		}
	}
	return false;
}

ANMObject* ANMPropManager::SpawnObject(int32 Type, ANMWrestler* W)
{
	const FNMWeaponRow* R = WeaponTable ? WeaponTable->FindRow<FNMWeaponRow>(FName(*FString::Printf(TEXT("W_%02d"), Type)), TEXT("NMProps")) : nullptr;
	FNMWeaponRow Fallback;
	Fallback.Type = Type;
	UClass* Class = R ? R->ActorClass.LoadSynchronous() : nullptr;
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ANMObject* O = GetWorld()->SpawnActor<ANMObject>(Class && Class->IsChildOf(ANMObject::StaticClass()) ? Class : ANMObject::StaticClass(),
		W ? W->GetActorLocation() : FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	O->InitObject(Type, R ? *R : Fallback);
	O->Manager = this;
	O->SetRing(W ? W->GetRing() : NM::ActiveRing());
	if (W)
	{
		O->Acquire(W);
	}
	Objects.Add(O);
	return O;
}

bool ANMBarricade::CloseAisleEnd()
{
	bool bAny = false;
	for (FNMFace& F : Faces)
	{
		if (F.Id == 0x0A)
		{
			F.Flags = 0x1121;
			bAny = true;
		}
	}
	// the aisle end's door entity: a barricade face for the ladder match
	for (TActorIterator<ANMDoor> It(GetWorld()); It; ++It)
	{
		if (!ANMBackstageArea::AreaOf(*It))
		{
			It->SetLadderClosed(true);
			bAny = true;
		}
	}
	return bAny;
}

ANMAisleGate::ANMAisleGate()
{
	PrimaryActorTick.bCanEverTick = false;
	GateRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(GateRoot);
	Gate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Gate"));
	Gate->SetupAttachment(GateRoot);
	Gate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Gate->SetCastShadow(true);
	if (HasAnyFlags(RF_ClassDefaultObject))
	{
		ConstructorHelpers::FObjectFinderOptional<UStaticMesh> M(NMPaths::AisleGateMesh);
		if (M.Succeeded())
		{
			Gate->SetStaticMesh(M.Get());
		}
	}
}

void ANMAisleGate::BeginPlay()
{
	Super::BeginPlay();
	SetActorHiddenInGame(true);
}

void ANMAisleGate::ShowForMatch(bool bLadder)
{
	SetActorHiddenInGame(!bLadder);
}

void ANMPropManager::SetupLadderMatch(bool bBelt)
{
	if (Barricade)
	{
		const bool bAisle = Barricade->CloseAisleEnd();
		RebuildFaces();
		int32 Gates = 0;
		for (TActorIterator<ANMAisleGate> It(GetWorld()); It; ++It)
		{
			It->ShowForMatch(true);
			++Gates;
		}
		if (Gates == 0 && bAisle)
		{
			NM::FRingScope GateRing(Rings.Num() > 0 ? Rings[0].Get() : nullptr);
			UClass* GateClass = StaticLoadClass(ANMAisleGate::StaticClass(), nullptr, NMPaths::AisleGateBlueprint, nullptr, LOAD_NoWarn | LOAD_Quiet);
			const FTransform At(FRotator(0.f, NM::Frame().YawDeg, 0.f), NM::Frame().Origin);
			if (ANMAisleGate* G = GetWorld()->SpawnActor<ANMAisleGate>(GateClass ? GateClass : ANMAisleGate::StaticClass(), At))
			{
				G->ShowForMatch(true);
				++Gates;
				UE_LOG(LogTemp, Log, TEXT("NMLADDER aisle gate: spawned %s (%s), mesh %s"), *G->GetName(), GateClass ? TEXT("the Blueprint") : TEXT("the C++ class"),
					*GetNameSafe(G->Gate->GetStaticMesh()));
			}
		}
		UE_LOG(LogTemp, Log, TEXT("NMLADDER aisle end closed: %d, gates shown: %d"), int32(bAisle), Gates);
	}
	// func_8014012C with the ladder flag
	NM::FRingScope FirstRing(Rings.Num() > 0 ? Rings[0].Get() : nullptr);
	bLadderMatch = true;
	Ladder = SpawnObject(25, nullptr);
	if (Ladder)
	{
		// dev switch -NMLadderAt=x,z: the ladder starts standing there instead
		FVector At(0.f, 450.f, 126.f);
		FString Spec;
		TArray<FString> XZ;
		if (FParse::Value(FCommandLine::Get(), TEXT("NMLadderAt="), Spec, false) && Spec.ParseIntoArray(XZ, TEXT(",")) == 2)
		{
			At.X = FCString::Atof(*XZ[0]);
			At.Y = FCString::Atof(*XZ[1]);
			const float Rope = NM::Ring().RopePlane;
			At.Z = FMath::Abs(At.X) < Rope && FMath::Abs(At.Y) < Rope ? 216.f : 126.f;
		}
		Ladder->InitLadderStanding(At);
		const FVector N = ANMWrestler::LadderSideNormal(Ladder, 0);
		UE_LOG(LogTemp, Log, TEXT("NMLADDER side 0's normal (%.2f, %.2f, %.2f), heading 0x%X"), N.X, N.Y, N.Z, Ladder->LadderHeading12() & 0xFFF);
	}
	Prize = SpawnObject(bBelt ? 22 : 14, nullptr);
	if (Prize)
	{
		if (bBelt)
		{
			Prize->InitPrize(FVector(0.f, 0.f, 500.f), 0, 0x800, 0x400);
		}
		else
		{
			Prize->InitPrize(FVector(0.f, 0.f, 520.f), -0x400, 0, 0);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("NMLADDER match set up: ladder %s, prize %s (%s)"), *GetNameSafe(Ladder), *GetNameSafe(Prize), bBelt ? TEXT("the belt") : TEXT("the briefcase"));
}

ANMObject* ANMPropManager::FindRestingObject(const FVector& P, float BaseZ) const
{
	ANMObject* Best = nullptr;
	float BestD = 100.f;
	for (ANMObject* O : Objects)
	{
		if (!IsValid(O) || !O->IsPickable() || O->GetRing() != NM::ActiveRing())
		{
			continue;
		}
		FVector Q = O->GetObjectLocation();
		if (O->IsLadder())
		{
			// func_80142B28: never a ladder that is falling or has a climber
			if (!O->IsLadderFree())
			{
				continue;
			}
			if (O->IsUpright())
			{
				Q.Z -= 124.f;
			}
		}
		const float D = FVector2D::Distance(FVector2D(P), FVector2D(Q));
		if (D < BestD && Q.Z - BaseZ > -15.f && Q.Z - BaseZ < 80.f)
		{
			BestD = D;
			Best = O;
		}
	}
	return Best;
}

ANMObject* ANMPropManager::FindObjectNearJoint(const FVector& P, float R) const
{
	for (ANMObject* O : Objects)
	{
		if (!IsValid(O) || !O->IsPickable() || O->GetRing() != NM::ActiveRing())
		{
			continue;
		}
		const FVector Q = O->GetObjectLocation();
		if (O->TopCrossedBy(P, 90.f, 10.f)
			|| (FVector2D::Distance(FVector2D(P), FVector2D(Q)) < R && Q.Z > P.Z - 10.f && Q.Z < P.Z + 90.f))
		{
			return O;
		}
	}
	return nullptr;
}

const FNMMoveRow* ANMPropManager::GenericRecord(int32 Index) const
{
	return GenericTable ? GenericTable->FindRow<FNMMoveRow>(FName(*FString::Printf(TEXT("G_%02X"), Index)), TEXT("NMProps")) : nullptr;
}

const FNMMoveRow* ANMPropManager::WeaponRecord(const FNMWeaponRow& Weapon, int32 K) const
{
	if (Weapon.Records.IsValidIndex(K) && !Weapon.Records[K].IsNone())
	{
		return NamedRecord(*Weapon.Records[K].ToString());
	}
	if (Weapon.Records.Num() > 0 && Weapon.FirstRecord <= 0)
	{
		return K > 0 ? WeaponRecord(Weapon, 0) : nullptr;
	}
	return GenericRecord(Weapon.FirstRecord + K);
}

const FNMMoveRow* ANMPropManager::NamedRecord(const TCHAR* Name) const
{
	return GenericTable ? GenericTable->FindRow<FNMMoveRow>(FName(Name), TEXT("NMProps")) : nullptr;
}

namespace
{
	/** WCW/nWo Revenge names wrestlers by id (Ken Dake's mallet, a run-in's bat or chair) */
	int32 RowNamingWrestler(const UDataTable* Table, int32 Mask, const ANMWrestler* W, TArray<TSoftObjectPtr<UNMWrestlerData>> FNMWeaponRow::* List)
	{
		const UNMWrestlerData* Data = W ? W->GetWrestlerData() : nullptr;
		if (!Table || !Data)
		{
			return -1;
		}
		const FSoftObjectPath Mine(Data);
		int32 Best = -1;
		for (const TPair<FName, uint8*>& It : Table->GetRowMap())
		{
			const FNMWeaponRow* R = reinterpret_cast<const FNMWeaponRow*>(It.Value);
			if (!(Mask & (1 << int32(R->Pool))))
			{
				continue;
			}
			for (const TSoftObjectPtr<UNMWrestlerData>& Who : R->*List)
			{
				if (Who.ToSoftObjectPath() == Mine && (Best < 0 || R->Type < Best))
				{
					Best = R->Type;
				}
			}
		}
		return Best;
	}
}

int32 ANMPropManager::OwnObjectFor(const ANMWrestler* W) const
{
	return RowNamingWrestler(WeaponTable, CrowdPoolMask(), W, &FNMWeaponRow::AlwaysGivenTo);
}

int32 ANMPropManager::RunInObjectFor(const ANMWrestler* W) const
{
	return RowNamingWrestler(WeaponTable, CrowdPoolMask(), W, &FNMWeaponRow::RunsInWith);
}

ANMAisleWeaponDraw* ANMPropManager::FindAisleDraw(const FVector2D& P) const
{
	if (ActiveArea)
	{
		return nullptr;
	}
	for (TActorIterator<ANMAisleWeaponDraw> It(GetWorld()); It; ++It)
	{
		if (!ANMBackstageArea::AreaOf(*It) && It->Area && It->Holds(P))
		{
			return *It;
		}
	}
	return nullptr;
}

ANMAisleWeaponDraw::ANMAisleWeaponDraw()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Area = CreateDefaultSubobject<UBoxComponent>(TEXT("Area"));
	Area->SetupAttachment(Root);
	// Nitro's aisle by default
	Area->SetBoxExtent(FVector(361.f, 44.f, 100.f));
	Area->SetRelativeLocation(FVector(0.f, 0.f, 100.f));
	Area->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Area->SetCanEverAffectNavigation(false);
	Area->SetHiddenInGame(true);
	Area->ShapeColor = FColor(255, 160, 0);
	// Revenge's chance table by spirit; the Blueprint gets the exporter's copy
	auto Add = [this](int32 SpiritAtLeast, int32 Chance)
	{
		FNMSpiritChance E;
		E.SpiritAtLeast = SpiritAtLeast;
		E.ChanceInThousand = Chance;
		ChanceBySpirit.Add(E);
	};
	Add(100, 1000);
	Add(81, 500);
	Add(61, 333);
	Add(31, 250);
	Add(11, 200);
	Add(0, 125);
#if WITH_EDITORONLY_DATA
	Arrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	if (Arrow)
	{
		Arrow->SetupAttachment(Area);
		Arrow->ArrowSize = 3.f;
		Arrow->ArrowColor = FColor(255, 160, 0);
	}
#endif
}

FVector2D ANMAisleWeaponDraw::AisleDirection() const
{
	const FVector C = Area->GetComponentLocation();
	const FVector F = Area->GetForwardVector();
	return (NM::DrawnToGame(FVector2D(C.X + F.X * 100.f, C.Y + F.Y * 100.f)) - NM::DrawnToGame(FVector2D(C.X, C.Y))).GetSafeNormal();
}

bool ANMAisleWeaponDraw::Holds(const FVector2D& P) const
{
	const FVector2D W = NM::GameToDrawn(P);
	const FVector L = Area->GetComponentTransform().InverseTransformPosition(FVector(W.X, W.Y, Area->GetComponentLocation().Z));
	const FVector E = Area->GetUnscaledBoxExtent();
	return FMath::Abs(L.X) <= E.X && FMath::Abs(L.Y) <= E.Y;
}

float ANMAisleWeaponDraw::InsideStageEnd(const FVector2D& P) const
{
	const FVector2D W = NM::GameToDrawn(P);
	const FVector End = Area->GetComponentTransform().TransformPosition(FVector(Area->GetUnscaledBoxExtent().X, 0.f, 0.f));
	const FVector F = Area->GetForwardVector();
	return FVector2D::DotProduct(FVector2D(End.X, End.Y) - W, FVector2D(F.X, F.Y).GetSafeNormal());
}

FVector2D ANMAisleWeaponDraw::OntoMiddleLine(const FVector2D& P) const
{
	const FVector2D W = NM::GameToDrawn(P);
	const FVector C = Area->GetComponentLocation();
	const FVector R = Area->GetRightVector();
	const FVector2D Across = FVector2D(R.X, R.Y).GetSafeNormal();
	return NM::DrawnToGame(W - Across * FVector2D::DotProduct(W - FVector2D(C.X, C.Y), Across));
}

int32 ANMAisleWeaponDraw::ChanceFor(float Spirit) const
{
	// the first pair whose spirit he has (the table runs down from 100)
	for (const FNMSpiritChance& E : ChanceBySpirit)
	{
		if (Spirit >= float(E.SpiritAtLeast))
		{
			return E.ChanceInThousand;
		}
	}
	return 0;
}
