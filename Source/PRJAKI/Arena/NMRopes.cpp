#include "Arena/NMRopes.h"

#include "ProceduralMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Wrestler/NMWrestler.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Core/NMPaths.h"

namespace
{
	// No Mercy's 7 rope points sampled 5x finer
	constexpr int32 NumPoints = 31;
	constexpr float LimbRadius = 7.f;
	constexpr int32 TubeSides = 6;
	constexpr float TubeRadius = 2.f;
	// cross section (y, z) offsets of the two crossed ribbons
	const FVector2D Cross[4] = { FVector2D(0.f, 2.f), FVector2D(0.f, -2.f), FVector2D(2.f, 0.f), FVector2D(-2.f, 0.f) };

	/** Impulse targets per type: {bottom, middle, top} x (y, z), and frames */
	struct FImpulse { FVector2D Rope[3]; int32 Frames; };
	bool ImpulseFor(int32 Type, FImpulse& Out)
	{
		const FVector2D N(0.f, 0.f);
		switch (Type)
		{
		case 1:  Out = { { N, N, FVector2D(-10.f, 0.f) }, 6 }; return true;
		case 2:  Out = { { N, FVector2D(-10.f, 0.f), FVector2D(10.f, 0.f) }, 12 }; return true;
		case 3:  Out = { { FVector2D(10.f, 0.f), N, N }, 12 }; return true;
		case 4:  Out = { { N, FVector2D(-15.f, 0.f), FVector2D(15.f, 0.f) }, 10 }; return true;
		case 5:  Out = { { FVector2D(-15.f, 0.f), FVector2D(15.f, 0.f), N }, 10 }; return true;
		case 6:  Out = { { FVector2D(0.f, 20.f), FVector2D(0.f, 40.f), FVector2D(0.f, 60.f) }, 12 }; return true;
		case 7:  Out = { { FVector2D(0.f, 20.f), FVector2D(-3.f, 40.f), FVector2D(-3.f, 65.f) }, 7 }; return true;
		case 8:  Out = { { FVector2D(10.f, 0.f), FVector2D(10.f, 0.f), FVector2D(10.f, 0.f) }, 6 }; return true;
		case 10: Out = { { FVector2D(6.f, 0.f), FVector2D(6.f, 0.f), FVector2D(6.f, 0.f) }, 4 }; return true;
		case 12: Out = { { FVector2D(0.f, -20.f), FVector2D(0.f, -40.f), FVector2D(0.f, -60.f) }, 12 }; return true;
		default: return false;
		}
	}

	float TentWeight(float X, float Along)
	{
		return X < Along ? (X + 224.f) / (Along + 224.f) : (224.f - X) / (224.f - Along);
	}
}

float ANMRopes::PointAt(int32 P) const
{
	// NM's points stop 6 short of the post line; the same on a resized ring
	const float End = Dims.RopePlane - 6.f;
	return -End + (2.f * End - 4.f) * float(P) / float(NumPoints - 1);
}

float ANMRopes::AlongScale() const
{
	return 224.f / FMath::Max(1.f, Dims.RopePlane - 6.f);
}

ANMRopes::ANMRopes()
{
	PrimaryActorTick.bCanEverTick = false;
	RingRoot = CreateDefaultSubobject<USceneComponent>(TEXT("RingRoot"));
	SetRootComponent(RingRoot);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(NMPaths::RopeMaterial);
	if (Mat.Succeeded())
	{
		RopeMaterial = Mat.Object;
	}
#define NM_ROPE(Side, R, Prop) Prop = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT(#Prop)); RopeMeshes[Side * 3 + R] = Prop;
	NM_ROPE(0, 0, Rope_Zpos_1) NM_ROPE(0, 1, Rope_Zpos_2) NM_ROPE(0, 2, Rope_Zpos_3)
	NM_ROPE(1, 0, Rope_Xneg_1) NM_ROPE(1, 1, Rope_Xneg_2) NM_ROPE(1, 2, Rope_Xneg_3)
	NM_ROPE(2, 0, Rope_Zneg_1) NM_ROPE(2, 1, Rope_Zneg_2) NM_ROPE(2, 2, Rope_Zneg_3)
	NM_ROPE(3, 0, Rope_Xpos_1) NM_ROPE(3, 1, Rope_Xpos_2) NM_ROPE(3, 2, Rope_Xpos_3)
#undef NM_ROPE
	for (UProceduralMeshComponent* C : RopeMeshes)
	{
		C->SetupAttachment(RingRoot);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetBoundsScale(2.f);
		C->SetMaterial(0, RopeMaterial);
	}
	// round tubes along the rope lines that only cast shadows
	ShadowTubes = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("RopeShadowTubes"));
	ShadowTubesX = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("RopeShadowTubesX"));
	for (UProceduralMeshComponent* T : { ShadowTubes.Get(), ShadowTubesX.Get() })
	{
		T->SetupAttachment(RingRoot);
		T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		T->SetHiddenInGame(true);
		T->bCastHiddenShadow = true;
		T->SetCastShadow(false);
		T->bAffectDynamicIndirectLighting = false;
		T->bAffectDistanceFieldLighting = false;
		T->bVisibleInRayTracing = false;
	}
	ShadowTubes->LightingChannels.bChannel0 = false;
	ShadowTubes->LightingChannels.bChannel1 = true;
	ShadowTubesX->LightingChannels.bChannel0 = false;
	ShadowTubesX->LightingChannels.bChannel2 = true;
}

namespace
{
	const TCHAR* LimbBones[8][2] = { {}, { TEXT("fingers.R"), nullptr }, { TEXT("fingers.L"), nullptr }, { TEXT("fingers.R"), TEXT("fingers.L") }, {},
		{ TEXT("foot.R"), nullptr }, { TEXT("foot.L"), nullptr }, { TEXT("foot.R"), TEXT("foot.L") } };

	bool LimbPosition(const ANMWrestler* W, int32 Limb, FVector& Out)
	{
		const USkeletalMeshComponent* M = W ? W->GetBodyMesh() : nullptr;
		if (!M || Limb < 1 || Limb > 7 || !LimbBones[Limb][0])
		{
			return false;
		}
		auto Bone = [M](const TCHAR* N)
		{
			return NM::BoneGame(M, N);
		};
		Out = LimbBones[Limb][1] ? (Bone(LimbBones[Limb][0]) + Bone(LimbBones[Limb][1])) * 0.5f : Bone(LimbBones[Limb][0]);
		return true;
	}
}

bool ANMRopes::LimbPoint(const ANMWrestler* W, int32 Limb, FVector& Out)
{
	return LimbPosition(W, Limb, Out);
}

void ANMRopes::LimbEvent(ANMWrestler* Wrestler, int32 Code)
{
	// releases: 0xDC hands, 0xE6 feet, 0xF0..0xF3 limb 1 / 2 / 5 / 6
	auto Release = [this, Wrestler](TFunctionRef<bool(int32)> Match)
	{
		Contacts.RemoveAll([&](const FContact& C) { return C.Wrestler.Get() == Wrestler && Match(C.Limb); });
	};
	if (Code == 0xDC) { Release([](int32 L) { return L >= 1 && L <= 3; }); return; }
	if (Code == 0xE6) { Release([](int32 L) { return L >= 5 && L <= 7; }); return; }
	if (Code >= 0xF0 && Code <= 0xF3)
	{
		static const int32 Limb[4] = { 1, 2, 5, 6 };
		const int32 L0 = Limb[Code - 0xF0];
		Release([L0](int32 L) { return L == L0; });
		return;
	}
	// hands 0xDD..0xE5, feet 0xE7..0xEF
	const bool bHands = Code >= 0xDD && Code <= 0xE5;
	if (!bHands && !(Code >= 0xE7 && Code <= 0xEF))
	{
		return;
	}
	const int32 Rel = Code - (bHands ? 0xDD : 0xE7);
	FContact C;
	C.Wrestler = Wrestler;
	C.Limb = Rel / 3 + (bHands ? 1 : 5);
	C.Rope = 2 - Rel % 3;
	FVector P;
	if (!LimbPosition(Wrestler, C.Limb, P))
	{
		return;
	}
	C.Side = SideFacing(FVector2D(P));
	C.bDefJamClip = Wrestler->PlayingDefJamClip();
	Contacts.RemoveAll([&](const FContact& O) { return O.Wrestler == C.Wrestler && O.Limb == C.Limb; });
	Contacts.Add(C);
	UE_LOG(LogTemp, Log, TEXT("NMROPE limb %d on side %d rope %d (code 0x%X, height %.1f, out %.1f) by %s"), C.Limb, C.Side, C.Rope,
		Code, float(P.Z) - 2.f - Dims.RopeHeights[C.Rope], float(FVector2D::DotProduct(FVector2D(P), Outward(C.Side))) - Dims.RopePlane,
		*Wrestler->GetDisplayName());
}

void ANMRopes::ResetSide(int32 Side)
{
	// func_800220D0 for the side's three ropes: everything back to 0
	if (Side < 0 || Side > 3)
	{
		return;
	}
	for (int32 R = 0; R < 3; ++R)
	{
		Ropes[Side][R] = FRope();
		Prev[Side][R] = FRope();
	}
}

void ANMRopes::ReleaseWrestler(const ANMWrestler* Wrestler)
{
	Contacts.RemoveAll([Wrestler](const FContact& C) { return C.Wrestler.Get() == Wrestler; });
}

void ANMRopes::ApplyContacts()
{
	// func_8002240C: every update before the spring step
	for (int32 I = Contacts.Num() - 1; I >= 0; --I)
	{
		const FContact& C = Contacts[I];
		FVector P;
		if (!C.Wrestler.IsValid() || !LimbPosition(C.Wrestler.Get(), C.Limb, P))
		{
			Contacts.RemoveAt(I);
			continue;
		}
		FRope& R = Ropes[C.Side][C.Rope];
		const float CurY = float(P.Z) - 2.f - Dims.RopeHeights[C.Rope];
		static const bool bLogContacts = FParse::Param(FCommandLine::Get(), TEXT("NMLogRope"));
		if (bLogContacts)
		{
			FVector L, Rt;
			LimbPosition(C.Wrestler.Get(), 2, L);
			LimbPosition(C.Wrestler.Get(), 1, Rt);
			UE_LOG(LogTemp, Log, TEXT("NMROPEC limb %d side %d rope %d y %.1f z %.1f | hand.L %.1f %.1f %.1f hand.R %.1f %.1f %.1f anim %s"),
				C.Limb, C.Side, C.Rope, CurY, float(FVector2D::DotProduct(FVector2D(P), Outward(C.Side))) - Dims.RopePlane, L.X, L.Y, L.Z, Rt.X, Rt.Y, Rt.Z,
				C.Wrestler->GetAnimName().ToString().Len() ? *C.Wrestler->GetAnimName().ToString() : TEXT("-"));
		}
		const float CurZ = float(FVector2D::DotProduct(FVector2D(P), Outward(C.Side))) - Dims.RopePlane;
		R.Mode = 0;
		R.Frames = 6;
		R.Along = FMath::Clamp(float(FVector2D::DotProduct(FVector2D(P), AlongAxis(C.Side))), -(Dims.RopePlane - 50.f), Dims.RopePlane - 50.f);
		R.Y = CurY;
		R.TY = -0.6f * CurY;
		R.VY = (R.TY - R.Y) / 6.f;
		R.Z = CurZ;
		R.TZ = -0.6f * CurZ;
		R.VZ = (R.TZ - R.Z) / 6.f;
	}
}

bool ANMRopes::BodyPin(int32 Type, int32 Side, const ANMWrestler* By, const UAnimMontage* Clip)
{
	if (Type != 3 || !By || !Clip)
	{
		return false;
	}
	Side = (Side < 0 ? -1 - Side : Side) & 3;
	BodyPins.RemoveAll([&](const FBodyPin& P) { return P.By.Get() == By && P.Side == Side; });
	FBodyPin P;
	P.By = By;
	P.Clip = Clip;
	P.Side = Side;
	BodyPins.Add(P);
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLogRope"));
	UE_CLOG(bLog, LogTemp, Log, TEXT("NMROPE pin (type 3) side %d by %s, clip %s"), Side, *By->GetDisplayName(), *Clip->GetName());
	return true;
}

void ANMRopes::ApplyBodyPins()
{
	// Def Jam's rope hold on No Mercy's tents
	static constexpr float HoldOut[3] = { 0.f, 1.5f, 1.5f }, HoldUp[3] = { 0.75f, 0.5f, 0.25f };
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLogRope"));
	for (int32 I = BodyPins.Num() - 1; I >= 0; --I)
	{
		const FBodyPin& P = BodyPins[I];
		const ANMWrestler* W = P.By.Get();
		FVector Pelvis, Neck;
		const bool bHeld = W && P.Clip.IsValid() && W->GetCurAnim().Get() == P.Clip.Get() && NM::BoneGame(W->GetBodyMesh(), TEXT("pelvis"), Pelvis)
			&& NM::BoneGame(W->GetBodyMesh(), TEXT("neck"), Neck);
		for (int32 Rp = 0; Rp < 3; ++Rp)
		{
			FRope& R = Ropes[P.Side][Rp];
			if (!bHeld)
			{
				// released: the spring from here, as a limb leaving the rope
				R.Mode = 0;
				R.Frames = 6;
				R.TY = -0.6f * R.Y;
				R.VY = (R.TY - R.Y) / 6.f;
				R.TZ = -0.6f * R.Z;
				R.VZ = (R.TZ - R.Z) / 6.f;
				continue;
			}
			const FVector2D G(Rp == 2 ? Neck : Pelvis);
			R.Mode = 0;
			R.Frames = 0;
			R.Along = FMath::Clamp(float(FVector2D::DotProduct(G, AlongAxis(P.Side))), -(Dims.RopePlane - 50.f), Dims.RopePlane - 50.f);
			R.Y = HoldUp[Rp] * PinUnitCm;
			R.Z = float(FVector2D::DotProduct(G, Outward(P.Side))) - Dims.RopePlane + HoldOut[Rp] * PinUnitCm;
			R.TY = R.TZ = R.VY = R.VZ = 0.f;
		}
		UE_CLOG(bLog, LogTemp, Log, TEXT("NMROPE pin side %d %s: bottom %.1f middle %.1f top %.1f out"), P.Side, bHeld ? TEXT("held") : TEXT("ends"),
			Ropes[P.Side][0].Z, Ropes[P.Side][1].Z, Ropes[P.Side][2].Z);
		if (!bHeld)
		{
			BodyPins.RemoveAt(I);
		}
	}
}

FVector2D ANMRopes::Outward(int32 Side)
{
	static const FVector2D N[4] = { FVector2D(0.f, 1.f), FVector2D(1.f, 0.f), FVector2D(0.f, -1.f), FVector2D(-1.f, 0.f) };
	return N[Side & 3];
}

FVector2D ANMRopes::AlongAxis(int32 Side)
{
	const FVector2D N = Outward(Side);
	return FVector2D(N.Y, -N.X);
}

int32 ANMRopes::SideFacing(const FVector2D& Dir)
{
	int32 Best = 0;
	float BestDot = -2.f;
	for (int32 S = 0; S < 4; ++S)
	{
		const float D = FVector2D::DotProduct(Dir.GetSafeNormal(), Outward(S));
		if (D > BestDot)
		{
			BestDot = D;
			Best = S;
		}
	}
	return Best;
}

void ANMRopes::SetShadowCaster()
{
	for (UProceduralMeshComponent* C : RopeMeshes)
	{
		C->SetCastShadow(false);
	}
	for (UProceduralMeshComponent* T : { ShadowTubes.Get(), ShadowTubesX.Get() })
	{
		T->SetCastShadow(true);
		T->bCastDynamicShadow = true;
	}
}

void ANMRopes::Impulse(int32 Type, int32 Side, float Along, const ANMWrestler* By)
{
	if (Type == 10 && Side >= 0)
	{
		// ring shake: every rope of all 4 sides, apex mid-side
		for (int32 S = 0; S < 4; ++S)
		{
			ANMRopes::Impulse(10, -1 - S, 0.f, By);
		}
		return;
	}
	if (Side < 0)
	{
		Side = -1 - Side;
	}
	Side &= 3;
	if (Type == 11)
	{
		for (FRope& R : Ropes[Side]) { R = FRope(); }
		return;
	}
	FImpulse Imp;
	if (!ImpulseFor(Type, Imp))
	{
		return;
	}
	for (int32 i = 0; i < 3; ++i)
	{
		if (Imp.Rope[i].IsZero())
		{
			continue;
		}
		FRope& R = Ropes[Side][i];
		R.Mode = Type;
		R.Frames = Imp.Frames;
		R.Along = FMath::Clamp(Along, -(Dims.RopePlane - 50.f), Dims.RopePlane - 50.f);
		R.TY = Imp.Rope[i].X;
		R.TZ = Imp.Rope[i].Y;
		R.Y = 0.5f * R.TY;
		R.Z = 0.5f * R.TZ;
		R.VY = (R.TY - R.Y) / float(Imp.Frames);
		R.VZ = (R.TZ - R.Z) / float(Imp.Frames);
		Prev[Side][i].Along = R.Along;
	}
}

void ANMRopes::StepRopes()
{
	for (int32 S = 0; S < 4; ++S)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			Prev[S][i] = Ropes[S][i];
		}
	}
	ApplyContacts();
	ApplyBodyPins();
	for (int32 S = 0; S < 4; ++S)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			FRope& R = Ropes[S][i];
			if (R.Mode == 0 && R.VY == 0.f && R.VZ == 0.f)
			{
				continue;
			}
			// func_80022CEC
			R.Frames -= 1;
			if (R.VY != 0.f)
			{
				R.Y += R.VY;
				if (R.Frames <= 0)
				{
					R.TY = -R.TY * 0.6f;
					if (FMath::Abs(R.TY) < 0.1f)
					{
						R.Y = R.TY = R.VY = 0.f;
						if (R.VZ == 0.f) { R.Mode = 0; }
					}
					else
					{
						R.VY = (R.TY - R.Y) / 6.f;
					}
				}
			}
			if (R.VZ != 0.f)
			{
				R.Z += R.VZ;
				if (R.Frames <= 0)
				{
					const bool bHard = R.Mode == 7;
					R.TZ = -R.TZ * (bHard ? 0.7f : 0.6f);
					if (FMath::Abs(R.TZ) < 0.1f)
					{
						R.Z = R.TZ = R.VZ = 0.f;
						if (R.VY == 0.f) { R.Mode = 0; }
					}
					else
					{
						R.VZ = (R.TZ - R.Z) / (bHard ? 13.f : 6.f);
					}
				}
			}
			if (R.Frames <= 0)
			{
				if (R.Mode != 7)
				{
					R.Frames = 6;
				}
				else
				{
					R.Frames = 13;
					if (R.TZ > 0.f) { R.Mode = 6; }
				}
			}
		}
	}
}

void ANMRopes::UpdatePresentation(float Alpha)
{
	if (!bBuilt)
	{
		BuildMesh(true, Alpha);
	}
	BuildMesh(false, Alpha);
	UpdateRopeParams(Alpha);
}

void ANMRopes::UpdateRopeParams(float Alpha)
{
	// per side: rope i's apex / up / out now and last frame, and the outward normal (M_NM_Rope's parameters); -NMRopeTest=<cm> holds side 0's top rope up by that much
	static const FName NowNames[9] = { "RopeNowA0", "RopeNowY0", "RopeNowZ0", "RopeNowA1", "RopeNowY1", "RopeNowZ1", "RopeNowA2", "RopeNowY2", "RopeNowZ2" };
	static const FName LastNames[9] = { "RopeLastA0", "RopeLastY0", "RopeLastZ0", "RopeLastA1", "RopeLastY1", "RopeLastZ1", "RopeLastA2", "RopeLastY2", "RopeLastZ2" };
	static float TestLift = 0.f;
	static const bool bTest = FParse::Value(FCommandLine::Get(), TEXT("NMRopeTest="), TestLift);
	for (int32 S = 0; S < 4; ++S)
	{
		UMaterialInstanceDynamic* M = SideMaterials[S];
		if (!M)
		{
			continue;
		}
		float Now[9];
		for (int32 i = 0; i < 3; ++i)
		{
			const FRope& R = Ropes[S][i];
			const FRope& P = Prev[S][i];
			Now[3 * i + 0] = FMath::Clamp(R.Along * AlongScale(), -223.f, 223.f);
			Now[3 * i + 1] = FMath::Lerp(P.Y, R.Y, Alpha);
			Now[3 * i + 2] = FMath::Lerp(P.Z, R.Z, Alpha);
		}
		if (bTest && S == 0)
		{
			Now[6] = 0.f;
			Now[7] += TestLift;
		}
		for (int32 k = 0; k < 9; ++k)
		{
			M->SetScalarParameterValue(NowNames[k], Now[k]);
			M->SetScalarParameterValue(LastNames[k], LastParams[S][k]);
		}
		const FVector2D N = RingFrame.RotateDir(NM::Mirror(Outward(S)));
		M->SetScalarParameterValue(TEXT("RopeNx"), N.X);
		M->SetScalarParameterValue(TEXT("RopeNy"), N.Y);
		FMemory::Memcpy(LastParams[S], Now, sizeof(Now));
	}
}

void ANMRopes::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildMesh(true, 1.f);
}

void ANMRopes::BuildMesh(bool bCreate, float Alpha)
{
	// the shadow tubes keep the CPU tent (hidden casters need no motion vectors)
	TArray<FVector> Tube[2];
	for (int32 S = 0; S < 4; ++S)
	{
		const FVector2D N = Outward(S), A = AlongAxis(S);
		for (int32 i = 0; i < 3; ++i)
		{
			const FRope& R = Ropes[S][i];
			const FRope& P = Prev[S][i];
			const float Y = FMath::Lerp(P.Y, R.Y, Alpha), Z = FMath::Lerp(P.Z, R.Z, Alpha);
			for (int32 p = 0; p < NumPoints; ++p)
			{
				const float X = PointAt(p);
				const float W = (Y != 0.f || Z != 0.f) ? TentWeight(X * AlongScale(), R.Along * AlongScale()) : 0.f;
				const FVector2D C = N * (Dims.RopePlane + W * Z) + A * X;
				for (int32 k = 0; k < TubeSides; ++k)
				{
					const float Ang = 2.f * PI * float(k) / float(TubeSides);
					const FVector2D G = C + N * (TubeRadius * FMath::Cos(Ang));
					// built in game space, mirrored into the actor's local (drawn) frame
					Tube[S & 1].Add(NM::Mirror(FVector(G.X, G.Y, Dims.RopeHeights[i] + W * Y + TubeRadius * FMath::Sin(Ang))));
				}
			}
		}
	}
	UProceduralMeshComponent* Tubes[2] = { ShadowTubes.Get(), ShadowTubesX.Get() };
	if (!bCreate)
	{
		for (int32 T = 0; T < 2; ++T)
		{
			Tubes[T]->UpdateMeshSection(0, Tube[T], {}, {}, {}, {});
		}
		return;
	}
	TArray<int32> TubeTris;
	for (int32 Rope = 0; Rope < 6; ++Rope)
	{
		for (int32 p = 0; p < NumPoints - 1; ++p)
		{
			const int32 t = (Rope * NumPoints + p) * TubeSides, u = t + TubeSides;
			for (int32 k = 0; k < TubeSides; ++k)
			{
				const int32 k1 = (k + 1) % TubeSides;
				if (NM::DrawSpace())
				{
					TubeTris.Append({ t + k, u + k1, u + k, t + k, t + k1, u + k1 });
				}
				else
				{
					TubeTris.Append({ t + k, u + k, u + k1, t + k, u + k1, t + k1 });
				}
			}
		}
	}
	for (int32 T = 0; T < 2; ++T)
	{
		Tubes[T]->CreateMeshSection(0, Tube[T], TubeTris, {}, {}, {}, {}, false);
	}
	UMaterialInterface* RopeMat = RopeMaterial ? RopeMaterial.Get() : LoadObject<UMaterialInterface>(nullptr, NMPaths::RopeMaterial);
	const FColor CrossColour[4] = { RopeColourTop, RopeColourBottom, RopeColourSides, RopeColourSides };
	for (int32 S = 0; S < 4; ++S)
	{
		if (RopeMat)
		{
			SideMaterials[S] = UMaterialInstanceDynamic::Create(RopeMat, this);
		}
		const FVector2D N = Outward(S), A = AlongAxis(S);
		for (int32 i = 0; i < 3; ++i)
		{
			TArray<FVector> Verts;
			TArray<FVector2D> UV0, UV1;
			TArray<FColor> Colours;
			TArray<int32> Tris;
			for (int32 p = 0; p < NumPoints; ++p)
			{
				const float X = PointAt(p);
				for (int32 c = 0; c < 4; ++c)
				{
					const FVector2D G = N * (Dims.RopePlane + Cross[c].X) + A * X;
					Verts.Add(NM::Mirror(FVector(G.X, G.Y, Dims.RopeHeights[i] + Cross[c].Y)));
					UV0.Add(FVector2D::ZeroVector);
					UV1.Add(FVector2D(X * AlongScale(), float(i)));
					Colours.Add(CrossColour[c]);
				}
				if (p + 1 < NumPoints)
				{
					const int32 a = p * 4, b = a + 4;
					if (NM::DrawSpace())
					{
						Tris.Append({ a + 0, b + 1, a + 1, a + 0, b + 0, b + 1 });
						Tris.Append({ a + 2, b + 3, a + 3, a + 2, b + 2, b + 3 });
					}
					else
					{
						Tris.Append({ a + 0, a + 1, b + 1, a + 0, b + 1, b + 0 });
						Tris.Append({ a + 2, a + 3, b + 3, a + 2, b + 3, b + 2 });
					}
				}
			}
			if (UProceduralMeshComponent* C = RopeMeshes[S * 3 + i])
			{
				C->CreateMeshSection(0, Verts, Tris, {}, UV0, UV1, {}, {}, Colours, {}, false);
				if (SideMaterials[S])
				{
					C->SetMaterial(0, SideMaterials[S]);
				}
			}
		}
	}
	bBuilt = true;
	UpdateRopeParams(Alpha);
}
