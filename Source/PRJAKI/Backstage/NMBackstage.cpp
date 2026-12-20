// The backstage areas' actors.

#include "Backstage/NMBackstage.h"

#include "Wrestler/NMWrestler.h"
#include "Arena/NMArena.h"
#include "Components/ArrowComponent.h"
#include "Components/BillboardComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMBackstage, Log, All);

namespace
{
	/** func_80010E50: NM's three-angle rotation, in NM drawn space. */
	FQuat NMEulerToUE(float ADeg, float BDeg, float CDeg)
	{
		const float A = FMath::DegreesToRadians(ADeg), B = FMath::DegreesToRadians(BDeg), C = FMath::DegreesToRadians(CDeg);
		const float SA = FMath::Sin(A), CA = FMath::Cos(A), SB = FMath::Sin(B), CB = FMath::Cos(B), SC = FMath::Sin(C), CC = FMath::Cos(C);
		const float M[3][3] = {
			{ CC * CB, SC * CA + CC * SB * SA, SC * SA - CC * SB * CA },
			{ -SC * CB, CC * CA - SC * SB * SA, CC * SA + SC * SB * CA },
			{ SB, -CB * SA, CB * CA } };
		// v' = v M in NM drawn (x, y, z); UE (X, Y, Z) = NM (x, z, y)
		auto Map = [&M](const FVector& U)
		{
			const float X = U.X, Y = U.Z, Z = U.Y;
			const FVector R(X * M[0][0] + Y * M[1][0] + Z * M[2][0], X * M[0][1] + Y * M[1][1] + Z * M[2][1], X * M[0][2] + Y * M[1][2] + Z * M[2][2]);
			return FVector(R.X, R.Z, R.Y);
		};
		return FMatrix(Map(FVector::XAxisVector), Map(FVector::YAxisVector), Map(FVector::ZAxisVector), FVector::ZeroVector).ToQuat();
	}
}

ANMBackstageArea::ANMBackstageArea()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
#if WITH_EDITORONLY_DATA
	Sprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (Sprite)
	{
		Sprite->SetupAttachment(GetRootComponent());
	}
#endif
}

void ANMBackstageArea::BeginPlay()
{
	Super::BeginPlay();
	if (const ULevel* L = GetLevel())
	{
		for (AActor* A : L->Actors)
		{
			if (Cast<ANMProp>(A))
			{
				TInlineComponentArray<UStaticMeshComponent*> Meshes(A);
				for (UStaticMeshComponent* M : Meshes)
				{
					M->SetCastShadow(true);
					M->SetLightingChannels(true, true, true);
				}
			}
		}
	}
	UE_LOG(LogNMBackstage, Log, TEXT("NMAREA %d %s (%s) at (%.0f, %.0f, %.0f) yaw %.0f"), Venue, *AreaName, *GetName(), GetActorLocation().X, GetActorLocation().Y,
		GetActorLocation().Z, GetActorRotation().Yaw);
}

void ANMBackstageArea::StepPanels(int32 Clock)
{
	PanelMats.SetNum(Panels.Num());
	for (int32 I = 0; I < Panels.Num(); ++I)
	{
		const FNMAreaPanel& P = Panels[I];
		if (!P.Screen || P.Frames.Num() == 0 || P.Period <= 0 || Clock % P.Period != 0)
		{
			continue;
		}
		if (!PanelMats[I])
		{
			UStaticMeshComponent* C = P.Screen->FindComponentByClass<UStaticMeshComponent>();
			if (!C || !C->GetMaterial(0))
			{
				continue;
			}
			PanelMats[I] = C->CreateDynamicMaterialInstance(0);
		}
		if (PanelMats[I])
		{
			PanelMats[I]->SetTextureParameterValue(P.TextureParameter, P.Frames[(Clock / P.Period) % P.Frames.Num()]);
		}
	}
}

NM::FRingFrame ANMBackstageArea::GetFrame() const
{
	return NM::FRingFrame::Make(GetActorLocation(), GetActorRotation().Yaw);
}

void ANMBackstageArea::SetShown(bool bInShown)
{
	bShown = bInShown;
	const ULevel* L = GetLevel();
	if (!L)
	{
		return;
	}
	for (AActor* A : L->Actors)
	{
		if (!A || A->IsA<AInfo>() || A->IsA<AWorldSettings>())
		{
			continue;
		}
		// a door's closed look stays hidden while it is open (ANMDoor::SetClosed shows the right one)
		bool bLook = false;
		for (TActorIterator<ANMDoor> It(GetWorld()); It && !bLook; ++It)
		{
			bLook = It->GetLevel() == L && (It->ClosedLook.Contains(A) || It->OpenLook.Contains(A));
		}
		if (!bLook)
		{
			A->SetActorHiddenInGame(!bShown);
		}
	}
	for (TActorIterator<ANMDoor> It(GetWorld()); It; ++It)
	{
		if (It->GetLevel() == L)
		{
			It->SetClosed(It->IsClosed());
		}
	}
}

void ANMBackstageArea::GatherFloor(TArray<FNMObjFace>& Out) const
{
	const ULevel* L = GetLevel();
	if (!L)
	{
		return;
	}
	TArray<const ANMAreaFloor*> Floors;
	for (const AActor* A : L->Actors)
	{
		if (const ANMAreaFloor* F = Cast<ANMAreaFloor>(A))
		{
			Floors.Add(F);
		}
	}
	Floors.Sort([](const ANMAreaFloor& A, const ANMAreaFloor& B) { return A.GetName() < B.GetName(); });
	for (const ANMAreaFloor* Floor : Floors)
	{
		FVector V[4];
		Floor->GetQuadWorld(V);
		FNMObjFace F;
		for (int32 I = 0; I < 4; ++I)
		{
			F.V[I] = NM::DrawnToGame(V[I]);
		}
		F.N = FVector::UpVector;
		F.bGround = true;
		Out.Add(F);
	}
}

bool ANMBackstageArea::IsOverFloor(const FVector2D& P) const
{
	const ULevel* L = GetLevel();
	if (!L)
	{
		return false;
	}
	const FVector2D World = NM::GameToDrawn(P);
	for (const AActor* A : L->Actors)
	{
		const ANMAreaFloor* Floor = Cast<ANMAreaFloor>(A);
		if (Floor && Floor->ContainsWorld(World))
		{
			return true;
		}
	}
	return false;
}

void ANMAreaFloor::GetQuadWorld(FVector Out[4]) const
{
	if (Corners.Num() == 4)
	{
		for (int32 I = 0; I < 4; ++I)
		{
			Out[I] = GetActorTransform().TransformPosition(Corners[I]);
		}
		return;
	}
	Hull_Floor->GetTopQuadWorld(Out);
}

bool ANMAreaFloor::ContainsWorld(const FVector2D& P) const
{
	// the convex quad (either winding), half a centimetre of slack
	FVector V[4];
	GetQuadWorld(V);
	int32 Sign = 0;
	for (int32 I = 0; I < 4; ++I)
	{
		const FVector2D A(V[I]), B(V[(I + 1) & 3]);
		const FVector2D E = B - A;
		const float Len = FMath::Max(1.e-3f, float(E.Size()));
		const float C = float(FVector2D::CrossProduct(E, P - A)) / Len;
		if (FMath::Abs(C) <= 0.5f)
		{
			continue;
		}
		const int32 S = C > 0.f ? 1 : -1;
		if (Sign != 0 && S != Sign)
		{
			return false;
		}
		Sign = S;
	}
	return true;
}

ANMAreaFloor::ANMAreaFloor()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Hull_Floor = CreateDefaultSubobject<UNMHullBoxComponent>(TEXT("Hull_Floor"));
	Hull_Floor->SetupAttachment(GetRootComponent());
	Hull_Floor->Role = ENMHullRole::ObjectTop;
	Hull_Floor->SetBoxExtent(FVector(100.f, 100.f, 1.f));
	Hull_Floor->SetRelativeLocation(FVector(0.f, 0.f, -1.f));
}

ANMBackstageArea* ANMBackstageArea::AreaOf(const AActor* A)
{
	const ULevel* L = A ? A->GetLevel() : nullptr;
	if (!L)
	{
		return nullptr;
	}
	for (AActor* X : L->Actors)
	{
		if (ANMBackstageArea* Area = Cast<ANMBackstageArea>(X))
		{
			return Area;
		}
	}
	return nullptr;
}

ANMBackstageArea* ANMBackstageArea::Find(const UWorld* World, int32 InVenue)
{
	for (TActorIterator<ANMBackstageArea> It(World); It; ++It)
	{
		if (It->Venue == InVenue)
		{
			return *It;
		}
	}
	return nullptr;
}

ANMWall::ANMWall()
{
	Hull_Body = CreateDefaultSubobject<UNMHullBoxComponent>(TEXT("Hull_Body"));
	Hull_Body->SetupAttachment(GetRootComponent());
	Hull_Body->Role = ENMHullRole::Walls;
	Hull_Body->SetBoxExtent(FVector(100.f, 10.f, 500.f));
	Hull_Body->SetRelativeLocation(FVector(0.f, 0.f, 500.f));
	FNMHullFace Face;
	Face.Edge = 3;
	Face.Flags = 0x0102;
	Hull_Body->Faces.Add(Face);
}

void ANMWall::Build()
{
	PropType = 0;
	SoundRow = 0;
	LinkParts(TEXT("Mesh_"));
	MarkPlaced();
}

void ANMWall::GatherFaces(TArray<FNMFace>& Out) const
{
	if (bIntact)
	{
		GatherHullFaces(ENMHullRole::Walls, Out);
	}
}

void ANMWall::GetHullZ(float& OutLo, float& OutHi) const
{
	OutLo = 0.f;
	OutHi = 1000.f;
	if (Hull_Body)
	{
		Hull_Body->GetWorldZ(OutLo, OutHi);
		const float Shift = NM::DrawnToGame(Hull_Body->GetComponentLocation()).Z - Hull_Body->GetComponentLocation().Z;
		OutLo += Shift;
		OutHi += Shift;
	}
}

ANMWeaponWall::ANMWeaponWall()
{
	if (Hull_Body && Hull_Body->Faces.Num() > 0)
	{
		Hull_Body->Faces[0].Flags = NMFace::Crowd;
	}
}

ANMDoor::ANMDoor()
{
	if (Hull_Body && Hull_Body->Faces.Num() > 0)
	{
		Hull_Body->Faces[0].Flags = 0x0302;
	}
	Arrival = CreateDefaultSubobject<UArrowComponent>(TEXT("Arrival"));
	Arrival->SetupAttachment(GetRootComponent());
	Arrival->ArrowColor = FColor(60, 120, 255);
	Arrival->SetRelativeLocation(FVector(0.f, 30.f, 0.f));
	Arrival->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
	Arrival->SetHiddenInGame(true);
	CPUTarget = CreateDefaultSubobject<UArrowComponent>(TEXT("CPUTarget"));
	CPUTarget->SetupAttachment(GetRootComponent());
	CPUTarget->ArrowColor = FColor(255, 160, 40);
	CPUTarget->SetHiddenInGame(true);
}

void ANMDoor::BeginPlay()
{
	Super::BeginPlay();
	SetClosed(bClosed);
}

void ANMDoor::GatherFaces(TArray<FNMFace>& Out) const
{
	if (!bIntact)
	{
		return;
	}
	const int32 First = Out.Num();
	GatherHullFaces(ENMHullRole::Walls, Out);
	for (int32 I = First; I < Out.Num(); ++I)
	{
		if (bLadderClosed)
		{
			Out[I].Flags = 0x1121;
		}
		else if (bClosed)
		{
			Out[I].Flags &= ~NMFace::Backstage;
		}
	}
}

int32 ANMDoor::LeadsTo(int32 FromVenue, int32 MatchArena) const
{
	switch (Destination)
	{
	case ENMDoorTo::ArenaStageArea: return FromVenue + 10;
	case ENMDoorTo::Ring: return FromVenue - 10;
	case ENMDoorTo::MatchStageArea: return MatchArena + 10;
	default: return DestinationVenue;
	}
}

void ANMDoor::GetArrival(FVector2D& OutPos, float& OutFacingDeg, float Back) const
{
	OutPos = FVector2D(NM::DrawnToGame(Arrival->GetComponentLocation()));
	OutFacingDeg = NM::DrawnToGameYaw(Arrival->GetComponentRotation().Yaw);
	if (Back != 0.f)
	{
		const float R = FMath::DegreesToRadians(OutFacingDeg);
		OutPos -= FVector2D(FMath::Cos(R), FMath::Sin(R)) * Back;
	}
}

void ANMDoor::GetCPUTarget(FVector2D& OutPoint, FVector2D& OutHeading) const
{
	OutPoint = FVector2D(NM::DrawnToGame(CPUTarget->GetComponentLocation()));
	const float R = FMath::DegreesToRadians(NM::DrawnToGameYaw(CPUTarget->GetComponentRotation().Yaw));
	OutHeading = FVector2D(FMath::Cos(R), FMath::Sin(R));
}

void ANMDoor::SetClosed(bool bInClosed)
{
	bClosed = bInClosed;
	const ANMBackstageArea* Area = GetArea();
	const bool bAreaShown = !Area || Area->IsShown();
	for (AActor* A : OpenLook)
	{
		if (A)
		{
			A->SetActorHiddenInGame(!bAreaShown || bClosed);
		}
	}
	for (AActor* A : ClosedLook)
	{
		if (A)
		{
			A->SetActorHiddenInGame(!bAreaShown || !bClosed);
		}
	}
}

ANMRaisedArea::ANMRaisedArea()
{
}

void ANMRaisedArea::Build()
{
	PropType = LocationBit;
	SoundRow = 1;
	LinkParts(TEXT("Mesh_"));
	Pieces.Reset();
	for (UStaticMeshComponent* C : Parts)
	{
		Pieces.Add(C);
	}
	PieceRest.Reset();
	for (UStaticMeshComponent* C : Pieces)
	{
		PieceRest.Add(C->GetRelativeTransform());
	}
	PiecePrev = PieceCur = PieceRest;
	PieceHidden.Init(false, Pieces.Num());
	BreakState = BreakCount = BreakDelay = 0;
	MarkPlaced();
	UE_LOG(LogNMBackstage, Log, TEXT("NMRAISED %s: location 0x%X, %d pieces, break %d, at (%.0f, %.0f) yaw %.0f"), *GetName(), LocationBit, Pieces.Num(), int32(BreakStyle),
		GetActorLocation().X, GetActorLocation().Y, GetActorRotation().Yaw);
}

void ANMRaisedArea::BuildClimbOverride(const FVector2D& FaceN, TArray<FNMFace>& Out) const
{
	// while climbing on or off: the planes along the climb
	Out.Reset();
	const FTransform& T = GetActorTransform();
	FVector2D Centre(NM::DrawnToGame(T.GetLocation()));
	TArray<FNMObjFace> Top;
	GatherObjectTop(Top);
	if (Top.Num() > 0)
	{
		Centre = FVector2D((Top[0].V[0] + Top[0].V[2]) * 0.5f);
	}
	for (int32 I = 0; I < ClimbPlaneA.Num() && I < ClimbPlaneB.Num(); ++I)
	{
		FNMFace F;
		F.A = FVector2D(NM::DrawnToGame(T.TransformPosition(ClimbPlaneA[I])));
		F.B = FVector2D(NM::DrawnToGame(T.TransformPosition(ClimbPlaneB[I])));
		const FVector2D D = (F.B - F.A).GetSafeNormal();
		if (FMath::Abs(FVector2D::DotProduct(D, FaceN)) < 0.7f)
		{
			continue;
		}
		F.N = FVector2D(-D.Y, D.X);
		if (FVector2D::DotProduct(Centre - F.A, F.N) < 0.f)
		{
			F.N = -F.N;
		}
		F.Axis = FMath::Abs(F.N.X) > FMath::Abs(F.N.Y) ? (F.N.X < 0.f ? 0x100 : 0x200) : (F.N.Y < 0.f ? 0x400 : 0x800);
		F.Id = ClimbPlaneIds.IsValidIndex(I) ? ClimbPlaneIds[I] : 0;
		F.Owner = const_cast<ANMRaisedArea*>(this);
		Out.Add(F);
	}
}

void ANMRaisedArea::StartBreakAnim(bool bInSlow)
{
	if (BreakStyle == ENMRaisedBreak::None)
	{
		return;
	}
	BreakState = 1;
	BreakCount = 0;
	bBreakSlow = bInSlow;
	BreakDelay = 2;
	UE_LOG(LogNMBackstage, Log, TEXT("NMRAISED %s: the break starts%s"), *GetName(), bInSlow ? TEXT(" (slow, the replay)") : TEXT(""));
}

void ANMRaisedArea::RestoreIntactLook()
{
	BreakState = BreakCount = BreakDelay = 0;
	PieceCur = PiecePrev = PieceRest;
	PieceHidden.Init(false, Pieces.Num());
	bAllHidden = false;
	ApplyRaised(1.f);
}

void ANMRaisedArea::ShowGone()
{
	BreakState = 0;
	PieceHidden.Init(true, Pieces.Num());
	bAllHidden = true;
	ApplyRaised(1.f);
}

void ANMRaisedArea::ShowReplayLook(bool bIntactLook)
{
	if (bIntactLook)
	{
		RestoreIntactLook();
	}
}

FTransform ANMRaisedArea::PieceAt(int32 K) const
{
	const FTransform& Rest = PieceRest[K];
	const FVector R = Rest.GetLocation();
	const int32 T = BreakCount;
	FTransform Out = Rest;
	if (BreakStyle == ENMRaisedBreak::PoolTable)
	{
		if (BreakState == 1 && K >= 4)
		{
			Out.SetLocation(FVector(R.X, R.Y, FMath::Max(0.f, float(R.Z) - 15.f * T)));
		}
		else if (BreakState == 2)
		{
			Out = PieceCur[K];
			if (K == 4)
			{
				Out.SetLocation(FVector(R.X, R.Y, float(R.Z) - 15.f * T));
			}
		}
		else if (BreakState == 3)
		{
			Out.SetLocation(FVector(R.X, R.Y, 0.f));
			// the rails tip out, 10 degrees an update
			const float D = 10.f * T;
			if (K == 5) { Out.SetRotation(NMEulerToUE(0.f, PiecesYawNM, 360.f - D)); }
			else if (K == 6) { Out.SetRotation(NMEulerToUE(360.f - D, PiecesYawNM, 0.f)); }
			else if (K == 7) { Out.SetRotation(NMEulerToUE(0.f, PiecesYawNM, D)); }
			else if (K == 8) { Out.SetRotation(NMEulerToUE(D, PiecesYawNM, 0.f)); }
		}
		else if (BreakState == 4)
		{
			Out = PieceCur[K];
		}
	}
	else if (BreakStyle == ENMRaisedBreak::LockerTable)
	{
		// set 14: the table splits in two
		if (BreakState == 1)
		{
			const float S = K < 3 ? 1.f : -1.f;
			Out.SetLocation(R + FVector(4.f * S * T, 4.f * S * T, -15.f * T));
			Out.SetRotation(NMEulerToUE(0.f, PiecesYawNM, -8.f * S * T));
		}
		else if (BreakState == 2)
		{
			Out = PieceCur[K];
		}
	}
	return Out;
}

void ANMRaisedArea::StepAnim()
{
	// once an update, replays included; every third update in slow motion
	PiecePrev = PieceCur;
	if (BreakState == 0)
	{
		return;
	}
	if (BreakDelay == 0)
	{
		++BreakCount;
		if (bBreakSlow)
		{
			BreakDelay = 2;
		}
	}
	else
	{
		--BreakDelay;
		return;
	}
	const int32 N = Pieces.Num();
	auto Blink = [&](int32 Pieces9)
	{
		if (BreakCount > 30 && (BreakCount & 1) == 0)
		{
			for (int32 K = 0; K < Pieces9 && K < N; ++K)
			{
				PieceHidden[K] = !PieceHidden[K];
			}
		}
		if (BreakCount == 60)
		{
			BreakState = 0;
			PieceHidden.Init(true, N);
			bAllHidden = true;
		}
	};
	if (BreakStyle == ENMRaisedBreak::PoolTable)
	{
		switch (BreakState)
		{
		case 1:
			for (int32 K = 0; K < N; ++K)
			{
				if (K < 4)
				{
					PieceHidden[K] = true;
				}
				else
				{
					PieceCur[K] = PieceAt(K);
				}
			}
			if (BreakCount == 3)
			{
				BreakState = 2;
			}
			break;
		case 2:
			if (N > 4)
			{
				PieceCur[4] = PieceAt(4);
			}
			if (BreakCount == 6)
			{
				BreakCount = 0;
				BreakState = 3;
			}
			break;
		case 3:
			for (int32 K = 0; K < N; ++K)
			{
				PieceCur[K] = PieceAt(K);
			}
			if (BreakCount == 8)
			{
				BreakCount = 0;
				BreakState = 4;
			}
			break;
		case 4:
			Blink(9);
			break;
		default:
			break;
		}
	}
	else if (BreakStyle == ENMRaisedBreak::LockerTable)
	{
		if (BreakState == 1)
		{
			for (int32 K = 0; K < N && K < 6; ++K)
			{
				PieceCur[K] = PieceAt(K);
			}
			if (BreakCount == 6)
			{
				BreakCount = 0;
				BreakState = 2;
			}
		}
		else if (BreakState == 2)
		{
			Blink(6);
		}
	}
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
	UE_CLOG(bLog, LogNMBackstage, Log, TEXT("NMRAISEDANIM %s state %d count %d hidden %d"), *GetName(), BreakState, BreakCount, PieceHidden.Num() > 0 && PieceHidden[0] ? 1 : 0);
}

void ANMRaisedArea::ApplyRaised(float Alpha)
{
	for (int32 K = 0; K < Pieces.Num(); ++K)
	{
		if (UStaticMeshComponent* C = Pieces[K])
		{
			FTransform T;
			T.Blend(PiecePrev.IsValidIndex(K) ? PiecePrev[K] : PieceRest[K], PieceCur.IsValidIndex(K) ? PieceCur[K] : PieceRest[K], Alpha);
			if (!C->GetRelativeTransform().Equals(T, 1.e-3f))
			{
				C->SetRelativeTransform(T);
			}
			const bool bHide = PieceHidden.IsValidIndex(K) && PieceHidden[K];
			if (C->bHiddenInGame != bHide)
			{
				C->SetHiddenInGame(bHide);
			}
		}
	}
}

void ANMRaisedArea::PresentAnim(float Alpha)
{
	ApplyRaised(Alpha);
}

FString ANMRaisedArea::DescribePose() const
{
	FString L = FString::Printf(TEXT(" R(%d %d %d"), bIntact ? 1 : 0, BreakState, BreakCount);
	const FTransform Actor = GetActorTransform();
	for (int32 K = 0; K < Pieces.Num(); ++K)
	{
		const FVector P = (PieceCur[K] * Actor).GetLocation();
		L += FString::Printf(TEXT(" %.1f,%.1f,%.1f%s"), P.X, P.Y, P.Z, PieceHidden.IsValidIndex(K) && PieceHidden[K] ? TEXT("h") : TEXT(""));
	}
	return L + TEXT(")");
}

ANMLockerChair::ANMLockerChair()
{
}

void ANMLockerChair::GatherFaces(TArray<FNMFace>& Out) const
{
	if (bIntact)
	{
		GatherHullFaces(ENMHullRole::Walls, Out, true);
	}
}


ANMRoomWeapons::ANMRoomWeapons()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
#if WITH_EDITORONLY_DATA
	Sprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (Sprite)
	{
		Sprite->SetupAttachment(GetRootComponent());
	}
#endif
}

void ANMRoomWeapons::Spawn(ANMPropManager* Props) const
{
	if (!Props || Weapons.Num() == 0 || Spots.Num() == 0 || Count <= 0)
	{
		return;
	}
	// func_8014012C
	auto Rand1000 = []() { return FMath::RandRange(0, 999); };
	const int32 N = FMath::Min3(Count, Weapons.Num(), Spots.Num());
	TArray<int32> Types, SpotIdx;
	int32 Guard = 0;
	while (Types.Num() < N && ++Guard < 10000)
	{
		const int32 Roll = Rand1000();
		int32 Sum = 0;
		for (const FNMRoomWeapon& W : Weapons)
		{
			Sum += W.Weight;
			if (Roll < Sum)
			{
				if (!Types.Contains(W.Type))
				{
					Types.Add(W.Type);
				}
				break;
			}
		}
	}
	Guard = 0;
	while (SpotIdx.Num() < Types.Num() && ++Guard < 10000)
	{
		const int32 S = Spots.Num() == Count ? SpotIdx.Num() : Rand1000() % Spots.Num();
		if (!SpotIdx.Contains(S))
		{
			SpotIdx.Add(S);
		}
	}
	FString Line;
	for (int32 I = 0; I < Types.Num() && I < SpotIdx.Num(); ++I)
	{
		ANMObject* O = Props->SpawnObject(Types[I], nullptr);
		if (!O)
		{
			continue;
		}
		const FVector W = GetActorTransform().TransformPosition(Spots[SpotIdx[I]]);
		FVector At = NM::DrawnToGame(W);
		int32 A50 = 0, A58 = 0;
		if (Types[I] == 24)
		{
			A58 = 0x400;     // the fire extinguisher lies on its side, 20 up
			At.Z += 20.f;
		}
		if (Types[I] == 18)
		{
			A50 = -0x400;    // the trash can on its side, 50 up
			At.Z += 50.f;
		}
		O->InitResting(At, A50, 0, A58, Rand1000() - 0x800);
		Line += FString::Printf(TEXT(" type %d at (%.0f, %.0f, %.0f)"), Types[I], At.X, At.Y, At.Z);
	}
	UE_LOG(LogNMBackstage, Log, TEXT("NMROOMWEAPONS %s:%s"), *GetName(), *Line);
}
