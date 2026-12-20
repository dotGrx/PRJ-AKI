#include "Arena/NMRingActor.h"

#include "Arena/NMKeyLight.h"
#include "Arena/NMProps.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMRing, Log, All);

namespace
{
	const float MatAmp[3] = { -2.f, -4.f, -8.f };

	/** The extent a volume stands for (its own scale counted; the actor's is not supported) */
	FVector ExtentOf(const UBoxComponent* B)
	{
		return B->GetUnscaledBoxExtent() * B->GetRelativeScale3D();
	}
}

UStaticMeshComponent* ANMRingActor::MakeMesh(const TCHAR* MeshName)
{
	UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(MeshName);
	C->SetupAttachment(RingRoot);
	if (HasAnyFlags(RF_ClassDefaultObject))
	{
		const FString Path = NMPaths::Object(NMPaths::RingMeshes, MeshName);
		ConstructorHelpers::FObjectFinderOptional<UStaticMesh> M(*Path);
		if (M.Succeeded())
		{
			C->SetStaticMesh(M.Get());
		}
	}
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	return C;
}

UBoxComponent* ANMRingActor::MakeBox(const TCHAR* Name, const FColor& Colour)
{
	UBoxComponent* B = CreateDefaultSubobject<UBoxComponent>(Name);
	B->SetupAttachment(RingRoot);
	B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	B->SetGenerateOverlapEvents(false);
	B->SetHiddenInGame(true);
	B->ShapeColor = Colour;
	B->SetLineThickness(0.6f);
	return B;
}

ANMRingActor::ANMRingActor()
{
	Mat = MakeMesh(TEXT("Mat"));
#define NM_MESH(Arr, I, Prop) Prop = MakeMesh(TEXT(#Prop)); Arr[I] = Prop;
	NM_MESH(ApronMeshes, 0, Apron_Zpos_Xneg) NM_MESH(ApronMeshes, 1, Apron_Zpos_Xpos) NM_MESH(ApronMeshes, 2, Apron_Xpos_Zneg) NM_MESH(ApronMeshes, 3, Apron_Xpos_Zpos)
	NM_MESH(ApronMeshes, 4, Apron_Zneg_Xneg) NM_MESH(ApronMeshes, 5, Apron_Zneg_Xpos) NM_MESH(ApronMeshes, 6, Apron_Xneg_Zneg) NM_MESH(ApronMeshes, 7, Apron_Xneg_Zpos)
	NM_MESH(PostMeshes, 0, Corner_XnegZpos_Post) NM_MESH(TurnbuckleMeshes, 0, Corner_XnegZpos_Turnbuckles) NM_MESH(RopeTieMeshes, 0, Corner_XnegZpos_RopeTies)
	NM_MESH(PostMeshes, 1, Corner_XnegZneg_Post) NM_MESH(TurnbuckleMeshes, 1, Corner_XnegZneg_Turnbuckles) NM_MESH(RopeTieMeshes, 1, Corner_XnegZneg_RopeTies)
	NM_MESH(PostMeshes, 2, Corner_XposZneg_Post) NM_MESH(TurnbuckleMeshes, 2, Corner_XposZneg_Turnbuckles) NM_MESH(RopeTieMeshes, 2, Corner_XposZneg_RopeTies)
	NM_MESH(PostMeshes, 3, Corner_XposZpos_Post) NM_MESH(TurnbuckleMeshes, 3, Corner_XposZpos_Turnbuckles) NM_MESH(RopeTieMeshes, 3, Corner_XposZpos_RopeTies)
	NM_MESH(FloorMeshes, 0, Floor_Mats) NM_MESH(FloorMeshes, 1, Floor_Outer)
	NM_MESH(BarricadeMeshes, 0, Barricade_0) NM_MESH(BarricadeMeshes, 1, Barricade_1) NM_MESH(BarricadeMeshes, 2, Barricade_2) NM_MESH(BarricadeMeshes, 3, Barricade_3) NM_MESH(BarricadeMeshes, 4, Barricade_4)
	NM_MESH(BarricadeMeshes, 5, Barricade_5) NM_MESH(BarricadeMeshes, 6, Barricade_6) NM_MESH(BarricadeMeshes, 7, Barricade_7) NM_MESH(BarricadeMeshes, 8, Barricade_8) NM_MESH(BarricadeMeshes, 9, Barricade_9)
#undef NM_MESH

	const NM::FRingDims D;
	Vol_RingInterior = MakeBox(TEXT("Vol_RingInterior"), FColor::Green);
	Vol_RingInterior->SetBoxExtent(FVector(D.RopePlane, D.RopePlane, (D.RopeBandHigh - D.RopeBandLow) * 0.5f));
	Vol_RingInterior->SetRelativeLocation(FVector(0.f, 0.f, (D.RopeBandHigh + D.RopeBandLow) * 0.5f));
	Vol_RingOuter = MakeBox(TEXT("Vol_RingOuter"), FColor::Yellow);
	Vol_RingOuter->SetBoxExtent(FVector(D.SkirtPlane, D.SkirtPlane, D.MatZ * 0.5f));
	Vol_RingOuter->SetRelativeLocation(FVector(0.f, 0.f, D.MatZ * 0.5f));
#define NM_VOL(Arr, I, Prop, Col) Prop = MakeBox(TEXT(#Prop), Col); Arr[I] = Prop;
	NM_VOL(VolRope, 0, Vol_Rope_Zpos, FColor::Red) NM_VOL(VolRope, 1, Vol_Rope_Xneg, FColor::Red) NM_VOL(VolRope, 2, Vol_Rope_Zneg, FColor::Red) NM_VOL(VolRope, 3, Vol_Rope_Xpos, FColor::Red)
	NM_VOL(VolApron, 0, Vol_Apron_Zpos, FColor::Cyan) NM_VOL(VolApron, 1, Vol_Apron_Xneg, FColor::Cyan) NM_VOL(VolApron, 2, Vol_Apron_Zneg, FColor::Cyan) NM_VOL(VolApron, 3, Vol_Apron_Xpos, FColor::Cyan)
	NM_VOL(VolSlope, 0, Vol_Slope_Zpos, FColor::Orange) NM_VOL(VolSlope, 1, Vol_Slope_Xneg, FColor::Orange) NM_VOL(VolSlope, 2, Vol_Slope_Zneg, FColor::Orange) NM_VOL(VolSlope, 3, Vol_Slope_Xpos, FColor::Orange)
#undef NM_VOL
#define NM_SPH(C, Prop) Prop = CreateDefaultSubobject<USphereComponent>(TEXT(#Prop)); VolTurnbuckle[C] = Prop;
	NM_SPH(0, Vol_Turnbuckle_XnegZpos) NM_SPH(1, Vol_Turnbuckle_XnegZneg) NM_SPH(2, Vol_Turnbuckle_XposZneg) NM_SPH(3, Vol_Turnbuckle_XposZpos)
#undef NM_SPH
	for (USphereComponent* Sp : VolTurnbuckle)
	{
		Sp->SetupAttachment(RingRoot);
		Sp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Sp->SetGenerateOverlapEvents(false);
		Sp->SetHiddenInGame(true);
		Sp->ShapeColor = FColor::Blue;
		Sp->SetSphereRadius(D.CornerStand);
	}
	Vol_Floor = MakeBox(TEXT("Vol_Floor"), FColor::White);
	Vol_Floor->SetBoxExtent(FVector(D.FloorHalfX, (D.FloorMaxZ - D.FloorMinZ) * 0.5f, 100.f));
	Vol_Floor->SetRelativeLocation(FVector(0.f, (D.FloorMaxZ + D.FloorMinZ) * 0.5f, 100.f));
	Vol_Aisle = MakeBox(TEXT("Vol_Aisle"), FColor::Silver);
	Vol_Aisle->SetBoxExtent(FVector(D.AisleHalfX, (D.AisleMaxZ - D.FloorMaxZ) * 0.5f, 100.f));
	Vol_Aisle->SetRelativeLocation(FVector(0.f, (D.AisleMaxZ + D.FloorMaxZ) * 0.5f, 100.f));
	FitVolumes();
}

void ANMRingActor::FitVolumes()
{
	const FVector In = ExtentOf(Vol_RingInterior), Out = ExtentOf(Vol_RingOuter);
	const float Plane = float(In.X), Skirt = float(Out.X);
	const float BandMid = float(Vol_RingInterior->GetRelativeLocation().Z), BandHalf = float(In.Z);
	constexpr float RopeThick = 2.f;
	for (int32 S = 0; S < 4; ++S)
	{
		const FVector2D N = ANMRopes::Outward(S);
		const bool bAlongX = FMath::Abs(N.Y) > 0.5f;
		const FVector2D LocalN = NM::Mirror(N);
		VolRope[S]->SetBoxExtent(bAlongX ? FVector(Plane, RopeThick, BandHalf) : FVector(RopeThick, Plane, BandHalf));
		const FVector2D RC = LocalN * (Plane + RopeThick);
		VolRope[S]->SetRelativeLocation(FVector(RC.X, RC.Y, BandMid));
		const float Inner = Plane + 5.f, Outer = Skirt + 15.f, HalfAlong = Plane - 22.f;
		VolApron[S]->SetBoxExtent(bAlongX ? FVector(HalfAlong, (Outer - Inner) * 0.5f, 20.f) : FVector((Outer - Inner) * 0.5f, HalfAlong, 20.f));
		const FVector2D AC = LocalN * ((Inner + Outer) * 0.5f);
		VolApron[S]->SetRelativeLocation(FVector(AC.X, AC.Y, Dims.MatZ + 20.f));
		// the object slope: rope top -> the floor at the skirt
		const float Top = BandMid + BandHalf;
		const float Run = Skirt - Plane;
		const float Len = FMath::Sqrt(Run * Run + Top * Top);
		const FVector2D SC = LocalN * ((Plane + Skirt) * 0.5f);
		VolSlope[S]->SetBoxExtent(FVector(Len * 0.5f, Skirt, 1.f));
		VolSlope[S]->SetRelativeLocation(FVector(SC.X, SC.Y, Top * 0.5f));
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(LocalN.Y, LocalN.X));
		const float Pitch = -FMath::RadiansToDegrees(FMath::Atan2(Top, Run));
		VolSlope[S]->SetRelativeRotation(FRotator(Pitch, Yaw, 0.f));
	}
	static const FVector2D GamePost[4] = { FVector2D(1.f, 1.f), FVector2D(1.f, -1.f), FVector2D(-1.f, -1.f), FVector2D(-1.f, 1.f) };
	for (int32 C = 0; C < 4; ++C)
	{
		const FVector2D P = NM::Mirror(GamePost[C] * Plane);
		VolTurnbuckle[C]->SetRelativeLocation(FVector(P.X, P.Y, Dims.RopeHeights[1]));
	}
}

void ANMRingActor::ReadVolumes()
{
	NM::FRingDims D;
	const FVector In = ExtentOf(Vol_RingInterior), Out = ExtentOf(Vol_RingOuter);
	const FVector InC = Vol_RingInterior->GetRelativeLocation();
	D.RopePlane = float(In.X);
	D.RopeBandLow = float(InC.Z - In.Z);
	D.RopeBandHigh = float(InC.Z + In.Z);
	D.MatZ = D.RopeBandLow;
	// the heights keep this ring's offsets from the mat
	for (int32 I = 0; I < 3; ++I)
	{
		D.RopeHeights[I] = RopeHeightAboveMat[I] + D.MatZ;
	}
	D.SkirtPlane = float(Out.X);
	D.FloorPost = FMath::Max(0.f, FloorPostSize);
	if (!FMath::IsNearlyEqual(In.X, In.Y) || !FMath::IsNearlyEqual(Out.X, Out.Y))
	{
		UE_LOG(LogNMRing, Warning, TEXT("%s: NM's ring is square; the X half size is used (interior %.1f x %.1f, outer %.1f x %.1f)"), *GetName(), In.X, In.Y, Out.X, Out.Y);
	}
	// the apron box of side 0 gives the numbers (the sides are one table rotated)
	{
		const FVector C = VolApron[0]->GetRelativeLocation(), E = ExtentOf(VolApron[0]);
		D.ApronInner = float(C.Y - E.Y);
		D.ApronOuter = float(C.Y + E.Y);
		D.ApronHalfAlong = float(E.X);
		D.ApronLine = (D.ApronInner + D.ApronOuter) * 0.5f;
		D.ApronAlongMax = D.ApronHalfAlong - 30.f;
	}
	for (int32 C = 0; C < 4; ++C)
	{
		D.Posts[C] = NM::Mirror(FVector2D(VolTurnbuckle[C]->GetRelativeLocation()));
	}
	D.CornerStand = float(VolTurnbuckle[0]->GetUnscaledSphereRadius());
	{
		const FVector C = Vol_Floor->GetRelativeLocation(), E = ExtentOf(Vol_Floor);
		D.FloorHalfX = float(E.X);
		D.FloorMinZ = float(C.Y - E.Y);
		D.FloorMaxZ = float(C.Y + E.Y);
		const FVector AC = Vol_Aisle->GetRelativeLocation(), AE = ExtentOf(Vol_Aisle);
		D.AisleHalfX = float(AE.X);
		D.AisleMaxZ = float(AC.Y + AE.Y);
	}
	Dims = D;
}

void ANMRingActor::RefreshRing()
{
	const FRotator R = GetActorRotation();
	if (!FMath::IsNearlyZero(R.Pitch, 0.01) || !FMath::IsNearlyZero(R.Roll, 0.01) || !GetActorScale3D().Equals(FVector::OneVector, 1.e-3f))
	{
		UE_LOG(LogNMRing, Warning, TEXT("%s: a ring turns about the vertical only and keeps its size: pitch %.1f, roll %.1f and scale (%.2f, %.2f, %.2f) are ignored by the logic - resize Vol_RingInterior / Vol_RingOuter instead"),
			*GetName(), R.Pitch, R.Roll, GetActorScale3D().X, GetActorScale3D().Y, GetActorScale3D().Z);
	}
	RingFrame = NM::FRingFrame::Make(GetActorLocation(), float(R.Yaw));
	if (bAutoFitVolumes)
	{
		FitVolumes();
	}
	ReadVolumes();
}

void ANMRingActor::OnConstruction(const FTransform& Transform)
{
	RefreshRing();
	for (UStaticMeshComponent* C : FloorMeshes)
	{
		C->SetVisibility(bFloorMeshes);
	}
	for (UStaticMeshComponent* C : BarricadeMeshes)
	{
		C->SetVisibility(bBarricade);
	}
	Super::OnConstruction(Transform);
}

void ANMRingActor::ResizeForProbe(float InteriorHalf, float OuterHalf)
{
	const FVector In = Vol_RingInterior->GetUnscaledBoxExtent(), Out = Vol_RingOuter->GetUnscaledBoxExtent();
	Vol_RingInterior->SetBoxExtent(FVector(InteriorHalf, InteriorHalf, In.Z));
	Vol_RingOuter->SetBoxExtent(FVector(OuterHalf, OuterHalf, Out.Z));
	OnConstruction(GetActorTransform());
}

void ANMRingActor::LogVolumes() const
{
	const NM::FRingDims N;
	auto Row = [this](const TCHAR* What, float Read, float Nm, const TCHAR* Source)
	{
		UE_LOG(LogNMRing, Log, TEXT("NMRINGVOL %s %s read %.3f NM %.3f diff %.3f (%s)"), *GetName(), What, Read, Nm, Read - Nm, Source);
	};
	UE_LOG(LogNMRing, Log, TEXT("NMRING %s at (%.1f, %.1f, %.1f) yaw %.1f"), *GetName(), RingFrame.Origin.X, RingFrame.Origin.Y, RingFrame.Origin.Z, RingFrame.YawDeg);
	Row(TEXT("rope plane"), Dims.RopePlane, N.RopePlane, TEXT("Vol_RingInterior half size; D_80146BF0"));
	Row(TEXT("rope band low"), Dims.RopeBandLow, N.RopeBandLow, TEXT("Vol_RingInterior bottom; faces y 90"));
	Row(TEXT("rope band high"), Dims.RopeBandHigh, N.RopeBandHigh, TEXT("Vol_RingInterior top; faces y 220"));
	Row(TEXT("mat z"), Dims.MatZ, N.MatZ, TEXT("Vol_RingInterior bottom; func_80130038"));
	Row(TEXT("skirt"), Dims.SkirtPlane, N.SkirtPlane, TEXT("Vol_RingOuter half size; floor list, func_800147DC"));
	Row(TEXT("floor post"), Dims.FloorPost, N.FloorPost, TEXT("FloorPostSize; port: a post standing on the floor outside the skirt's corner"));
	Row(TEXT("apron inner"), Dims.ApronInner, N.ApronInner, TEXT("Vol_Apron; D_8014D390"));
	Row(TEXT("apron outer"), Dims.ApronOuter, N.ApronOuter, TEXT("Vol_Apron; D_8014D390"));
	Row(TEXT("apron along"), Dims.ApronHalfAlong, N.ApronHalfAlong, TEXT("Vol_Apron; D_8014D390"));
	Row(TEXT("apron line"), Dims.ApronLine, N.ApronLine, TEXT("(inner + outer) / 2"));
	Row(TEXT("apron along max"), Dims.ApronAlongMax, N.ApronAlongMax, TEXT("along - r 30"));
	for (int32 C = 0; C < 4; ++C)
	{
		Row(*FString::Printf(TEXT("post %d x"), C), float(Dims.Posts[C].X), float(N.Posts[C].X), TEXT("Vol_Turnbuckle; D_8014D1A8"));
		Row(*FString::Printf(TEXT("post %d z"), C), float(Dims.Posts[C].Y), float(N.Posts[C].Y), TEXT("Vol_Turnbuckle; D_8014D1A8"));
	}
	Row(TEXT("corner stand"), Dims.CornerStand, N.CornerStand, TEXT("Vol_Turnbuckle radius; func_80134420"));
	Row(TEXT("floor half x"), Dims.FloorHalfX, N.FloorHalfX, TEXT("Vol_Floor; D_8014CAE0 region 2"));
	Row(TEXT("floor min z"), Dims.FloorMinZ, N.FloorMinZ, TEXT("Vol_Floor"));
	Row(TEXT("floor max z"), Dims.FloorMaxZ, N.FloorMaxZ, TEXT("Vol_Floor"));
	Row(TEXT("aisle half x"), Dims.AisleHalfX, N.AisleHalfX, TEXT("Vol_Aisle"));
	Row(TEXT("aisle max z"), Dims.AisleMaxZ, N.AisleMaxZ, TEXT("Vol_Aisle"));
	for (int32 S = 0; S < 4; ++S)
	{
		const FVector2D N2 = ANMRopes::Outward(S);
		const FVector2D C = NM::Mirror(FVector2D(VolRope[S]->GetRelativeLocation()));
		const FVector E = ExtentOf(VolRope[S]);
		const float Thick = FMath::Abs(N2.Y) > 0.5f ? float(E.Y) : float(E.X);
		Row(*FString::Printf(TEXT("rope side %d inner face"), S), float(FVector2D::DotProduct(C, N2)) - Thick, N.RopePlane, TEXT("Vol_Rope; D_80146A20.."));
		const FVector2D AC = NM::Mirror(FVector2D(VolApron[S]->GetRelativeLocation()));
		Row(*FString::Printf(TEXT("apron side %d line"), S), float(FVector2D::DotProduct(AC, N2)), N.ApronLine, TEXT("Vol_Apron"));
	}
}

void ANMRingActor::GetRingMeshes(TArray<UStaticMeshComponent*>& Out) const
{
	Out.Add(Mat);
	for (UStaticMeshComponent* C : ApronMeshes) { Out.Add(C); }
	for (UStaticMeshComponent* C : PostMeshes) { Out.Add(C); }
	for (UStaticMeshComponent* C : TurnbuckleMeshes) { Out.Add(C); }
	for (UStaticMeshComponent* C : RopeTieMeshes) { Out.Add(C); }
	for (UStaticMeshComponent* C : FloorMeshes) { Out.Add(C); }
	for (UStaticMeshComponent* C : BarricadeMeshes) { Out.Add(C); }
}

bool ANMRingActor::IsShadowReceiver(const UStaticMeshComponent* C) const
{
	if (C == Mat)
	{
		return true;
	}
	for (const UStaticMeshComponent* A : ApronMeshes)
	{
		if (C == A) { return true; }
	}
	for (const UStaticMeshComponent* F : FloorMeshes)
	{
		if (C == F) { return true; }
	}
	return false;
}

TArray<ANMKeyLight*> ANMRingActor::GetKeyLights() const
{
	TArray<ANMKeyLight*> Out;
	if (const UWorld* World = GetWorld())
	{
		for (TActorIterator<ANMKeyLight> It(World); It; ++It)
		{
			if (It->Ring == this)
			{
				Out.Add(*It);
			}
		}
	}
	Out.Sort([](const ANMKeyLight& A, const ANMKeyLight& B) { return A.Corner < B.Corner; });
	return Out;
}

int32 ANMRingActor::PlaceKeyLights()
{
	int32 Placed = 0;
#if WITH_EDITOR
	UWorld* World = GetWorld();
	if (!World || World->IsGameWorld())
	{
		return 0;
	}
	for (ANMKeyLight* Old : GetKeyLights())
	{
		World->EditorDestroyActor(Old, true);
	}
	int32 NumRings = 0;
	for (TActorIterator<ANMRingActor> It(World); It; ++It)
	{
		++NumRings;
	}
	const float Atten = NumRings > 1 ? NMKey::MultiRingAttenuation : NMKey::Attenuation;
	const NM::FRingFrame Frame = NM::FRingFrame::Make(GetActorLocation(), float(GetActorRotation().Yaw));
	FActorSpawnParameters Params;
	Params.OverrideLevel = GetLevel();
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transactional;
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		// over a corner, not a side, so posts' and turnbuckles' shadows stay on the mat
		const FVector2D Out = (ANMRopes::Outward(Corner) + ANMRopes::Outward(Corner + 1)) * NMKey::Out;
		const FVector Pos = Frame.LocalToWorld(FVector(Out.X, Out.Y, NMKey::Up));
		const FVector Aim = Frame.LocalToWorld(FVector(0.f, 0.f, 90.f)) - Pos;
		ANMKeyLight* Light = World->SpawnActor<ANMKeyLight>(Pos, Aim.Rotation(), Params);
		if (!Light)
		{
			continue;
		}
		Light->Ring = this;
		Light->Corner = Corner;
		UPointLightComponent* L = Light->PointLightComponent;
		L->SetAttenuationRadius(Atten);
		// corners 0 and 2 on channel 1, corners 1 and 3 on channel 2
		L->SetLightingChannels(false, (Corner & 1) == 0, (Corner & 1) == 1);
		Light->SetActorLabel(FString::Printf(TEXT("%s_KeyLight_%d"), *GetActorLabel(), Corner));
		Light->SetFolderPath(GetFolderPath());
		Light->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
		++Placed;
	}
	MarkPackageDirty();
	UE_LOG(LogNMRing, Log, TEXT("NMKEYLIGHT %s: %d key lights placed (attenuation radius %.0f, %d ring(s) in the level) - save the map"), *GetName(), Placed, Atten, NumRings);
#endif
	return Placed;
}

void ANMRingActor::SetBarricadeHidden(bool bHide)
{
	for (UStaticMeshComponent* C : BarricadeMeshes)
	{
		C->SetHiddenInGame(bHide);
		C->SetCastShadow(C->CastShadow && !bHide);
	}
}

void ANMRingActor::ApplyBarricade(int32 NumRings)
{
	SetBarricadeHidden(!HasBarricadeNow(NumRings));
}

void ANMRingActor::ApplyBarricadeSurface(UPhysicalMaterial* Surface)
{
	if (!Surface)
	{
		return;
	}
	for (UStaticMeshComponent* C : BarricadeMeshes)
	{
		if (C)
		{
			C->SetPhysMaterialOverride(Surface);
		}
	}
}

void ANMRingActor::BounceMat(int32 Strength)
{
	MatT = MatAmp[FMath::Clamp(Strength, 0, 2)];
	MatY = MatT * 0.5f;
	MatV = (MatT - MatY) * (1.f / 3.f);
}

void ANMRingActor::StepMat()
{
	PrevMatY = MatY;
	if (FMath::Abs(MatT - MatY) > 0.1f)
	{
		MatY += MatV;
	}
	else
	{
		MatT = -(MatT * 0.3f);
		if (FMath::Abs(MatT) < 0.1f)
		{
			MatT = MatY = MatV = 0.f;
		}
		else
		{
			MatV = (MatT - MatY) * (1.f / 6.f);
		}
	}
}

float ANMRingActor::PresentMat(float Alpha)
{
	if (!bRestSaved)
	{
		bRestSaved = true;
		MatRest = Mat->GetRelativeLocation();
		SkirtRest.Reset();
		for (const UStaticMeshComponent* A : ApronMeshes)
		{
			SkirtRest.Add(A->GetRelativeLocation());
		}
	}
	const float Offset = FMath::Lerp(PrevMatY, MatY, Alpha);
	Mat->SetRelativeLocation(MatRest + FVector(0.f, 0.f, Offset));
	for (int32 I = 0; I < UE_ARRAY_COUNT(ApronMeshes); ++I)
	{
		ApronMeshes[I]->SetRelativeLocation(SkirtRest[I] + FVector(0.f, 0.f, Offset));
	}
	return Offset;
}

float ANMRingActor::DistanceTo(const FVector2D& World) const
{
	const FVector2D L = RingFrame.WorldToLocal(World);
	return float(FMath::Max(FMath::Abs(L.X), FMath::Abs(L.Y)));
}

void ANMRingActor::SetDebugView(bool bOn)
{
	bDebugView = bOn;
	TArray<UShapeComponent*> Shapes;
	GetComponents(Shapes);
	for (UShapeComponent* S : Shapes)
	{
		S->SetHiddenInGame(!bOn);
	}
}

void ANMRingActor::DrawDebugView() const
{
	if (!bDebugView || !GetWorld())
	{
		return;
	}
	// NM's own numbers, 1 cm above the volumes
	const NM::FRingDims N;
	auto L = [this](const FVector2D& Game, float Z) { return RingFrame.LocalToWorld(NM::Mirror(FVector(Game.X, Game.Y, Z + 1.f))); };
	auto Quad = [this, &L](const FVector2D& A, const FVector2D& B, float Z, const FColor& Col)
	{
		DrawDebugLine(GetWorld(), L(A, Z), L(B, Z), Col, false, 0.05f, 1, 1.5f);
	};
	auto Square = [&Quad](float H, float Z, const FColor& Col)
	{
		Quad(FVector2D(-H, -H), FVector2D(H, -H), Z, Col);
		Quad(FVector2D(H, -H), FVector2D(H, H), Z, Col);
		Quad(FVector2D(H, H), FVector2D(-H, H), Z, Col);
		Quad(FVector2D(-H, H), FVector2D(-H, -H), Z, Col);
	};
	const FColor Nm = FColor::Magenta;
	Square(N.RopePlane, N.RopeBandLow, Nm);
	Square(N.RopePlane, N.RopeBandHigh, Nm);
	Square(N.SkirtPlane, 0.f, Nm);
	for (int32 S = 0; S < 4; ++S)
	{
		const FVector2D O = ANMRopes::Outward(S), A = ANMRopes::AlongAxis(S);
		Quad(O * N.ApronLine - A * N.ApronAlongMax, O * N.ApronLine + A * N.ApronAlongMax, N.MatZ, FColor(255, 128, 255));
		Quad(O * N.ApronInner - A * N.ApronHalfAlong, O * N.ApronInner + A * N.ApronHalfAlong, N.MatZ, Nm);
		Quad(O * N.ApronOuter - A * N.ApronHalfAlong, O * N.ApronOuter + A * N.ApronHalfAlong, N.MatZ, Nm);
		DrawDebugLine(GetWorld(), L(O * N.RopePlane - A * N.RopePlane, N.RopeBandHigh), L(O * N.SkirtPlane - A * N.SkirtPlane, 0.f), Nm, false, 0.05f, 1, 1.5f);
	}
	for (int32 C = 0; C < 4; ++C)
	{
		const FVector2D In = N.Posts[C] * (1.f - N.CornerStand / (N.RopePlane * FMath::Sqrt(2.f)));
		Quad(N.Posts[C], In, N.MatZ, Nm);
	}
	Quad(FVector2D(-N.FloorHalfX, N.FloorMinZ), FVector2D(N.FloorHalfX, N.FloorMinZ), 0.f, Nm);
	Quad(FVector2D(N.FloorHalfX, N.FloorMinZ), FVector2D(N.FloorHalfX, N.FloorMaxZ), 0.f, Nm);
	Quad(FVector2D(-N.FloorHalfX, N.FloorMaxZ), FVector2D(-N.FloorHalfX, N.FloorMinZ), 0.f, Nm);
	Quad(FVector2D(-N.AisleHalfX, N.AisleMaxZ), FVector2D(N.AisleHalfX, N.AisleMaxZ), 0.f, Nm);
}

void ANMRingActor::ShowCageVariant(bool bOn)
{
	// func_8001B548
	if (bOn == bCageShown)
	{
		return;
	}
	if (!bOn)
	{
		for (const FCageSaved& S : CageSaved)
		{
			if (UStaticMeshComponent* C = S.C.Get())
			{
				C->SetStaticMesh(S.Mesh);
				for (int32 I = 0; I < S.Materials.Num(); ++I)
				{
					C->SetMaterial(I, S.Materials[I]);
				}
				C->SetHiddenInGame(S.bHidden);
			}
		}
		CageSaved.Reset();
		bCageShown = false;
		UE_LOG(LogNMRing, Log, TEXT("NMRING %s: the ring's own pieces back (cage down)"), *GetName());
		return;
	}
	CageSaved.Reset();
	int32 Swapped = 0;
	// only No Mercy's own ring pieces have a cage variant
	auto Swap = [this, &Swapped](UStaticMeshComponent* C, UStaticMesh* To)
	{
		if (!C || !To || !C->GetStaticMesh() || !C->GetStaticMesh()->GetPathName().Contains(TEXT("/NoMercy/Ring/nm_ring/")))
		{
			return;
		}
		FCageSaved& S = CageSaved.AddDefaulted_GetRef();
		S.C = C;
		S.Mesh = C->GetStaticMesh();
		S.bHidden = C->bHiddenInGame;
		for (int32 I = 0; I < C->GetNumMaterials(); ++I)
		{
			S.Materials.Add(C->GetMaterial(I));
		}
		C->SetStaticMesh(To);
		for (int32 I = 0; I < S.Materials.Num() && I < C->GetNumMaterials(); ++I)
		{
			C->SetMaterial(I, S.Materials[I]);
		}
		++Swapped;
	};
	Swap(Mat, CageMat);
	for (int32 I = 0; I < 8; ++I)
	{
		Swap(ApronMeshes[I], CageApron[I]);
	}
	const int32 BeforePosts = Swapped;
	for (int32 I = 0; I < 4; ++I)
	{
		Swap(PostMeshes[I], CagePost[I]);
	}
	// the ties go with No Mercy's own posts only
	const int32 PostsSwapped = Swapped - BeforePosts;
	Swap(FloorMeshes[0], CageFloorMats);
	Swap(FloorMeshes[1], CageFloorOuter);
	if (bCageHidesRopeTies && PostsSwapped > 0)
	{
		for (UStaticMeshComponent* C : RopeTieMeshes)
		{
			if (C)
			{
				FCageSaved& S = CageSaved.AddDefaulted_GetRef();
				S.C = C;
				S.Mesh = C->GetStaticMesh();
				S.bHidden = C->bHiddenInGame;
				for (int32 I = 0; I < C->GetNumMaterials(); ++I)
				{
					S.Materials.Add(C->GetMaterial(I));
				}
				C->SetHiddenInGame(true);
			}
		}
	}
	bCageShown = true;
	UE_LOG(LogNMRing, Log, TEXT("NMRING %s: cage variant shown (%d pieces swapped, %d posts%s)"), *GetName(), Swapped, PostsSwapped, bCageHidesRopeTies && PostsSwapped > 0 ? TEXT(", rope ties hidden") : TEXT(""));
}
