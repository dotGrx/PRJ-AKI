#include "Arena/NMDefJamRing.h"

#include "Wrestler/NMWrestler.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMDefJamRing, Log, All);

namespace
{
	// the rope material's fallback
	const TCHAR* DJFolder = NMPaths::FaceClub;
	// Def Jam's ring in its units: mat 10.5, ropes on the +-35 lines, skirt 40.25
	constexpr float DJMat = 10.5f, DJLine = 35.f, DJSkirt = 40.25f, DJFloor = 76.55f;
	constexpr float DJPost = 2.5f;
	constexpr float DJRopeY[3] = { 14.5f, 19.3f, 24.1f };
	// FUN_00131848 mode 2 (a body leaning into a side)
	constexpr float LeanUp[3] = { 0.75f, 0.5f, 0.25f };
	constexpr float LeanBehind = 3.f, LeanFlat = 4.f;
	// mode 6, the slam clips' 3-frame window
	constexpr float ShakeUp[3] = { 0.05f, -0.2f, -0.45f };
	constexpr float ShakeOut = 1.f;
	constexpr int32 ShakeFrames = 3;
	constexpr float SpringRest = 0.01f;
	// NM's drawn share of a limb contact's offset
	constexpr float NmDrawn = 0.733f;

	/** How long NM's impulse type pushes, in updates: the Def Jam pin holds that long */
	int32 NmUpdates(int32 Type)
	{
		switch (Type)
		{
		case 1: case 8: return 6;
		case 4: case 5: return 10;
		case 7: return 7;
		default: return 12;
		}
	}

	/** NM's vertical impulses, bottom .. top, (up, out) cm */
	bool NmTargets(int32 Type, FVector2D Out[3])
	{
		const FVector2D N(0.f, 0.f);
		switch (Type)
		{
		case 1: Out[0] = N; Out[1] = N; Out[2] = FVector2D(-10.f, 0.f); return true;
		case 2: Out[0] = N; Out[1] = FVector2D(-10.f, 0.f); Out[2] = FVector2D(10.f, 0.f); return true;
		case 3: Out[0] = FVector2D(10.f, 0.f); Out[1] = N; Out[2] = N; return true;
		case 4: Out[0] = N; Out[1] = FVector2D(-15.f, 0.f); Out[2] = FVector2D(15.f, 0.f); return true;
		case 5: Out[0] = FVector2D(-15.f, 0.f); Out[1] = FVector2D(15.f, 0.f); Out[2] = N; return true;
		case 8: Out[0] = Out[1] = Out[2] = FVector2D(10.f, 0.f); return true;
		default: return false;
		}
	}

	bool LogRopes()
	{
		static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLogRope"));
		return bLog;
	}
}

ANMDefJamRing::ANMDefJamRing()
{
	// Def Jam's ring: no NM barricade or floor pieces
	bBarricade = false;
	bFloorMeshes = false;
	const float U = UnitCm;
	FloorPostSize = DJPost * U;
	for (int32 I = 0; I < 3; ++I)
	{
		RopeHeightAboveMat[I] = (DJRopeY[I] - DJMat) * U;
	}
	const float Plane = DJLine * U, MatTop = DJMat * U, Band = DJRopeY[2] * U + 10.f;
	Vol_RingInterior->SetBoxExtent(FVector(Plane, Plane, (Band - MatTop) * 0.5f));
	Vol_RingInterior->SetRelativeLocation(FVector(0.f, 0.f, (Band + MatTop) * 0.5f));
	Vol_RingOuter->SetBoxExtent(FVector(DJSkirt * U, DJSkirt * U, MatTop * 0.5f));
	Vol_RingOuter->SetRelativeLocation(FVector(0.f, 0.f, MatTop * 0.5f));
	const float Floor = DJFloor * U;
	Vol_Floor->SetBoxExtent(FVector(Floor, Floor, 100.f));
	Vol_Floor->SetRelativeLocation(FVector(0.f, 0.f, 100.f));
	Vol_Aisle->SetBoxExtent(FVector(0.f, 0.f, 100.f));
	Vol_Aisle->SetRelativeLocation(FVector(0.f, Floor, 100.f));
	FitVolumes();

#define DJ_ROPE(Side, R, Prop) Prop = CreateDefaultSubobject<UStaticMeshComponent>(TEXT(#Prop)); DJRopes[Side * 3 + R] = Prop;
	DJ_ROPE(0, 0, DJRope_Zpos_1) DJ_ROPE(0, 1, DJRope_Zpos_2) DJ_ROPE(0, 2, DJRope_Zpos_3)
	DJ_ROPE(1, 0, DJRope_Xneg_1) DJ_ROPE(1, 1, DJRope_Xneg_2) DJ_ROPE(1, 2, DJRope_Xneg_3)
	DJ_ROPE(2, 0, DJRope_Zneg_1) DJ_ROPE(2, 1, DJRope_Zneg_2) DJ_ROPE(2, 2, DJRope_Zneg_3)
	DJ_ROPE(3, 0, DJRope_Xpos_1) DJ_ROPE(3, 1, DJRope_Xpos_2) DJ_ROPE(3, 2, DJRope_Xpos_3)
#undef DJ_ROPE
	for (int32 K = 0; K < 12; ++K)
	{
		UStaticMeshComponent* C = DJRopes[K];
		C->SetupAttachment(RingRoot);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetBoundsScale(3.f);
		C->SetCastShadow(false);
		C->LightingChannels.bChannel0 = false;
		if ((K / 3) % 2 == 0)
		{
			C->LightingChannels.bChannel1 = true;
		}
		else
		{
			C->LightingChannels.bChannel2 = true;
		}
	}
	for (UProceduralMeshComponent* R : RopeMeshes)
	{
		R->SetVisibility(false);
	}

	// The meshes and the rope material are the Blueprint's, not this class's
	for (UStaticMeshComponent* C : FloorMeshes)
	{
		C->SetStaticMesh(nullptr);
	}
	for (UStaticMeshComponent* C : BarricadeMeshes)
	{
		C->SetStaticMesh(nullptr);
	}
}

void ANMDefJamRing::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
}

void ANMDefJamRing::PlaceRopes()
{
	const float Stretch = Dims.RopePlane / (DJLine * UnitCm);
	for (int32 S = 0; S < 4; ++S)
	{
		const FVector2D C = NM::Mirror(Outward(S) * Dims.RopePlane);
		const FVector2D D = NM::Mirror(AlongAxis(S));
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(float(D.Y), float(D.X)));
		for (int32 I = 0; I < 3; ++I)
		{
			UStaticMeshComponent* R = DJRopes[S * 3 + I];
			R->SetRelativeLocationAndRotation(FVector(C.X, C.Y, Dims.RopeHeights[I]), FRotator(0.f, Yaw, 0.f));
			R->SetRelativeScale3D(FVector(Stretch, 1.f, 1.f));
		}
	}
}

void ANMDefJamRing::BuildMesh(bool bCreate, float Alpha)
{
	if (!bCreate)
	{
		return;
	}
	for (UProceduralMeshComponent* R : RopeMeshes)
	{
		R->ClearAllMeshSections();
		R->SetVisibility(false);
	}
	PlaceRopes();
	// the default can come through empty, so the asset is loaded by its path when it does
	UMaterialInterface* RopeMat = DefJamRopeMaterial ? DefJamRopeMaterial.Get()
		: LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/MI_DJ_Rope.MI_DJ_Rope"), DJFolder), nullptr, LOAD_NoWarn);
	for (int32 K = 0; K < 12; ++K)
	{
		DJRopeMaterials[K] = RopeMat ? UMaterialInstanceDynamic::Create(RopeMat, this) : nullptr;
		if (DJRopeMaterials[K])
		{
			DJRopes[K]->SetMaterial(0, DJRopeMaterials[K]);
		}
	}
	UE_CLOG(!RopeMat, LogNMDefJamRing, Warning, TEXT("%s: no DefJamRopeMaterial (MI_DJ_Rope): the ropes stay straight"), *GetName());
	bBuilt = true;
	UpdatePresentation(Alpha);
}

void ANMDefJamRing::Pin(int32 Side, int32 Rope, float C, float W, float Y, float Z)
{
	// FUN_001a2bc8: the rope's speeds are left as they are
	FRopeState& R = RopeState[Side & 3][Rope];
	const float Reach = FMath::Max(0.f, Dims.RopePlane - W - 10.f);
	R.C = FMath::Clamp(C, -Reach, Reach);
	R.W = W;
	R.Y = Y;
	R.Z = Z;
}

void ANMDefJamRing::Impulse(int32 Type, int32 Side, float Along, const ANMWrestler* By)
{
	const float U = UnitCm;
	if (Type == 10)
	{
		// a slam's ring shake is Def Jam's mode 6
		FHold H;
		H.Side = -1;
		H.Frames = ShakeFrames;
		for (int32 I = 0; I < 3; ++I)
		{
			H.bRope[I] = true;
			H.Offset[I] = FVector2D(ShakeUp[I] * U, ShakeOut * U);
		}
		Holds.Add(H);
		UE_CLOG(LogRopes(), LogNMDefJamRing, Log, TEXT("NMDJROPE shake"));
		return;
	}
	if (Side < 0)
	{
		Side = -1 - Side;
	}
	Side &= 3;
	if (Type == 11)
	{
		ResetSide(Side);
		return;
	}
	FHold H;
	H.Side = Side;
	H.Along = Along;
	H.Frames = 2 * NmUpdates(Type);
	H.By = By;
	if (Type == 6 || Type == 7 || Type == 12)
	{
		// the body into or pulled in from the ropes is Def Jam's mode 2
		H.Kind = 1;
		H.Sign = Type == 12 ? -1.f : 1.f;
		Holds.RemoveAll([&](const FHold& O) { return O.Kind == 1 && O.Side == Side && O.By == H.By; });
	}
	else if (!NmTargets(Type, H.Offset))
	{
		return;
	}
	else
	{
		for (int32 I = 0; I < 3; ++I)
		{
			H.bRope[I] = !H.Offset[I].IsZero();
		}
	}
	Holds.Add(H);
	UE_CLOG(LogRopes(), LogNMDefJamRing, Log, TEXT("NMDJROPE impulse %d side %d along %.1f by %s"), Type, Side, Along, By ? *By->GetDisplayName() : TEXT("-"));
}

bool ANMDefJamRing::BodyPin(int32 Type, int32 Side, const ANMWrestler* By, const UAnimMontage* Clip)
{
	if (Type != 3 || !By || !Clip)
	{
		return false;
	}
	Side = (Side < 0 ? -1 - Side : Side) & 3;
	// the clip's window replaces this body's push on the side
	Holds.RemoveAll([&](const FHold& O) { return O.Kind != 0 && O.Side == Side && O.By == By; });
	FHold H;
	H.Kind = 2;
	H.Side = Side;
	H.By = By;
	H.Clip = Clip;
	H.Frames = 1;
	Holds.Add(H);
	UE_CLOG(LogRopes(), LogNMDefJamRing, Log, TEXT("NMDJROPE hold (type 3) side %d by %s, clip %s"), Side, *By->GetDisplayName(), *Clip->GetName());
	return true;
}

void ANMDefJamRing::DefJamFrame()
{
	const float U = UnitCm;
	for (int32 I = Holds.Num() - 1; I >= 0; --I)
	{
		FHold& H = Holds[I];
		if (H.Kind == 2)
		{
			const ANMWrestler* W = H.By.Get();
			FVector Pelvis, Neck;
			if (!W || W->GetCurAnim().Get() != H.Clip.Get() || !NM::BoneGame(W->GetBodyMesh(), TEXT("pelvis"), Pelvis)
				|| !NM::BoneGame(W->GetBodyMesh(), TEXT("neck"), Neck))
			{
				UE_CLOG(LogRopes(), LogNMDefJamRing, Log, TEXT("NMDJROPE hold (type 3) side %d ends"), H.Side);
				Holds.RemoveAt(I);
				continue;
			}
			static constexpr float HoldOut[3] = { 0.f, 1.5f, 1.5f }, HoldUp[3] = { 0.75f, 0.5f, 0.25f };
			for (int32 R = 0; R < 3; ++R)
			{
				const FVector2D G(R == 2 ? Neck : Pelvis);
				Pin(H.Side, R, float(FVector2D::DotProduct(G, AlongAxis(H.Side))), 0.f, HoldUp[R] * U,
					float(FVector2D::DotProduct(G, Outward(H.Side))) - Dims.RopePlane + HoldOut[R] * U);
			}
			continue;
		}
		if (H.Kind == 0)
		{
			for (int32 S = 0; S < 4; ++S)
			{
				if (H.Side >= 0 && S != H.Side)
				{
					continue;
				}
				for (int32 R = 0; R < 3; ++R)
				{
					if (H.bRope[R])
					{
						Pin(S, R, H.Along, 0.f, H.Offset[R].X, H.Offset[R].Y);
					}
				}
			}
		}
		else
		{
			float Along = H.Along, Out = LeanBehind * U;
			FVector P;
			if (const ANMWrestler* W = H.By.Get(); W && NM::BoneGame(W->GetBodyMesh(), TEXT("pelvis"), P))
			{
				const FVector2D G(P);
				Along = float(FVector2D::DotProduct(G, AlongAxis(H.Side)));
				Out = float(FVector2D::DotProduct(G, Outward(H.Side))) - Dims.RopePlane + LeanBehind * U;
			}
			Out = H.Sign > 0.f ? FMath::Max(Out, 0.f) : FMath::Min(Out, 0.f);
			for (int32 R = 0; R < 3; ++R)
			{
				Pin(H.Side, R, Along, LeanFlat * U, LeanUp[R] * U, Out);
			}
		}
		if (--H.Frames <= 0)
		{
			Holds.RemoveAt(I);
		}
	}
	// a hand or foot on a rope (Def Jam's modes 7..24): the rope is where the limb is
	for (int32 I = Contacts.Num() - 1; I >= 0; --I)
	{
		const FContact& C = Contacts[I];
		FVector P;
		if (!C.Wrestler.IsValid() || !LimbPoint(C.Wrestler.Get(), C.Limb, P))
		{
			Contacts.RemoveAt(I);
			continue;
		}
		const FVector2D G(P);
		const float Up = float(P.Z) - Dims.RopeHeights[C.Rope], Out = float(FVector2D::DotProduct(G, Outward(C.Side))) - Dims.RopePlane;
		if (C.bDefJamClip)
		{
			Pin(C.Side, C.Rope, float(FVector2D::DotProduct(G, AlongAxis(C.Side))), 0.f, Up, Out);
		}
		else
		{
			// an NM anim's contact keeps NM's rule
			Pin(C.Side, C.Rope, float(FVector2D::DotProduct(G, AlongAxis(C.Side))), 0.f, NmDrawn * (Up - 2.f), NmDrawn * Out);
		}
	}
	// -NMRopeTest=<cm>: holds side 0's top rope up by that much at its middle
	static float TestLift = 0.f;
	static const bool bTest = FParse::Value(FCommandLine::Get(), TEXT("NMRopeTest="), TestLift);
	if (bTest)
	{
		Pin(0, 2, 0.f, 0.f, TestLift, 0.f);
	}
}

void ANMDefJamRing::StepRopes()
{
	FMemory::Memcpy(ShownPrev, Shown, sizeof(Shown));
	const float K1 = RopeSpring - 1.f, Rest = SpringRest * UnitCm;
	// Def Jam pins and springs its ropes every 60 Hz frame, two frames per NM update
	for (int32 F = 0; F < 2; ++F)
	{
		DefJamFrame();
		if (F == 1)
		{
			for (int32 S = 0; S < 4; ++S)
			{
				for (int32 R = 0; R < 3; ++R)
				{
					const FRopeState& St = RopeState[S][R];
					Shown[S][R][0] = St.C;
					Shown[S][R][1] = St.W;
					Shown[S][R][2] = St.Y;
					Shown[S][R][3] = St.Z;
				}
			}
		}
		for (int32 S = 0; S < 4; ++S)
		{
			for (int32 R = 0; R < 3; ++R)
			{
				FRopeState& St = RopeState[S][R];
				auto Axis = [K1, Rest](float& X, float& V)
				{
					X += V;
					V += K1 * (V + X);
					if (FMath::Abs(V) < Rest && FMath::Abs(X) < Rest)
					{
						X = V = 0.f;
					}
				};
				Axis(St.Y, St.VY);
				Axis(St.Z, St.VZ);
			}
		}
	}
	if (LogRopes())
	{
		for (int32 S = 0; S < 4; ++S)
		{
			for (int32 R = 0; R < 3; ++R)
			{
				const float* V = Shown[S][R];
				if (V[2] != 0.f || V[3] != 0.f)
				{
					UE_LOG(LogNMDefJamRing, Log, TEXT("NMDJROPE side %d rope %d centre %.1f flat %.1f up %.2f out %.2f"), S, R, V[0], V[1], V[2], V[3]);
				}
			}
		}
	}
}

void ANMDefJamRing::ResetSide(int32 Side)
{
	if (Side < 0 || Side > 3)
	{
		return;
	}
	for (int32 R = 0; R < 3; ++R)
	{
		RopeState[Side][R] = FRopeState();
		FMemory::Memzero(Shown[Side][R], sizeof(Shown[Side][R]));
		FMemory::Memzero(ShownPrev[Side][R], sizeof(ShownPrev[Side][R]));
	}
	Holds.RemoveAll([Side](const FHold& H) { return H.Side == Side; });
}

void ANMDefJamRing::UpdatePresentation(float Alpha)
{
	if (!bBuilt)
	{
		BuildMesh(true, Alpha);
		return;
	}
	static const FName NowNames[4] = { "RopeNowC", "RopeNowW", "RopeNowY", "RopeNowZ" };
	static const FName LastNames[4] = { "RopeLastC", "RopeLastW", "RopeLastY", "RopeLastZ" };
	for (int32 S = 0; S < 4; ++S)
	{
		const FVector2D N = RingFrame.RotateDir(NM::Mirror(Outward(S)));
		for (int32 R = 0; R < 3; ++R)
		{
			UMaterialInstanceDynamic* M = DJRopeMaterials[S * 3 + R];
			if (!M)
			{
				continue;
			}
			const float* A = ShownPrev[S][R];
			const float* B = Shown[S][R];
			const float Now[4] = { B[0], B[1], FMath::Lerp(A[2], B[2], Alpha), FMath::Lerp(A[3], B[3], Alpha) };
			for (int32 K = 0; K < 4; ++K)
			{
				M->SetScalarParameterValue(NowNames[K], Now[K]);
				M->SetScalarParameterValue(LastNames[K], LastParams[S][R][K]);
			}
			M->SetScalarParameterValue(TEXT("RopeL"), Dims.RopePlane);
			M->SetScalarParameterValue(TEXT("RopeStretch"), Dims.RopePlane / (DJLine * UnitCm));
			M->SetScalarParameterValue(TEXT("RopeNx"), float(N.X));
			M->SetScalarParameterValue(TEXT("RopeNy"), float(N.Y));
			FMemory::Memcpy(LastParams[S][R], Now, sizeof(Now));
		}
	}
}

void ANMDefJamRing::SetShadowCaster()
{
	// the rope itself casts (a round tube, not NM's crossed ribbons)
	for (UStaticMeshComponent* C : DJRopes)
	{
		C->SetCastShadow(true);
		C->bCastDynamicShadow = true;
	}
}
