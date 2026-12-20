
#include "Match/Types/Cage/NMCage.h"

#include "Arena/NMRingActor.h"
#include "Wrestler/NMWrestler.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMCage, Log, All);

namespace
{
	TWeakObjectPtr<ANMCageActor> GCage;

	FVector2D SideOut(int32 Side)
	{
		switch (Side & 3)
		{
		case 0: return FVector2D(0.f, 1.f);
		case 1: return FVector2D(1.f, 0.f);
		case 2: return FVector2D(0.f, -1.f);
		default: return FVector2D(-1.f, 0.f);
		}
	}
	FVector2D SideAlong(int32 Side)
	{
		return (Side & 1) ? FVector2D(0.f, 1.f) : FVector2D(1.f, 0.f);
	}

	float ExtentAlong(const UBoxComponent* B, const FVector& GameDir)
	{
		const FTransform& T = B->GetComponentTransform();
		const FVector E = B->GetScaledBoxExtent();
		float R = 0.f;
		for (int32 A = 0; A < 3; ++A)
		{
			const FVector WorldAxis = T.GetUnitAxis(EAxis::Type(A + 1));
			const FVector GameAxis = NM::Mirror(NM::Frame().UnrotateDir(WorldAxis));
			R += FMath::Abs(float(FVector::DotProduct(GameAxis, GameDir))) * float(E[A]);
		}
		return R;
	}
}

ANMCageActor* NMCage::Get()
{
	return GCage.Get();
}

void NMCage::Set(ANMCageActor* Cage)
{
	GCage = Cage;
}

ANMCageActor* NMCage::SetupMatch(UWorld* World, ANMRingActor* FirstRing, bool bCage)
{
	GCage = nullptr;
	if (!World)
	{
		return nullptr;
	}
	ANMCageActor* Use = nullptr;
	float Best = TNumericLimits<float>::Max();
	for (TActorIterator<ANMCageActor> It(World); It; ++It)
	{
		It->SetStanding(false);
		const float D = FirstRing ? FirstRing->DistanceTo(FVector2D(It->GetActorLocation())) : 0.f;
		if (bCage && (It->GetRing() == FirstRing || D < Best))
		{
			Best = It->GetRing() == FirstRing ? -1.f : D;
			Use = *It;
		}
	}
	if (!bCage)
	{
		return nullptr;
	}
	if (!Use)
	{
		UClass* CageClass = StaticLoadClass(ANMCageActor::StaticClass(), nullptr, NMPaths::CageBlueprint, nullptr,
			LOAD_NoWarn | LOAD_Quiet);
		const FTransform At = FirstRing ? FTransform(FRotator(0.f, float(FirstRing->GetActorRotation().Yaw), 0.f), FirstRing->GetActorLocation()) : FTransform::Identity;
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Use = World->SpawnActor<ANMCageActor>(CageClass ? CageClass : ANMCageActor::StaticClass(), At, P);
		UE_LOG(LogNMCage, Log, TEXT("NMCAGE spawned %s (%s)"), *GetNameSafe(Use), CageClass ? TEXT("BP_NM_Cage") : TEXT("the C++ class: no Blueprint, NM's numbers"));
	}
	if (Use)
	{
		Use->SetupForMatch(FirstRing);
		Use->LogVolumes();
		GCage = Use;
	}
	return Use;
}

UNMCageVolumeComponent::UNMCageVolumeComponent()
{
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetHiddenInGame(true);
	SetLineThickness(1.f);
	ShapeColor = FColor(255, 120, 40);
	Mobility = EComponentMobility::Movable;
}

ANMCageActor::ANMCageActor()
{
	PrimaryActorTick.bCanEverTick = false;
}

void ANMCageActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	bPartsGathered = false;
	GatherParts();
}

void ANMCageActor::BeginPlay()
{
	Super::BeginPlay();
	GatherParts();
	// a placed cage is down until a match or a scene stands it
	SetActorHiddenInGame(true);
	bStandingNow = false;
}

void ANMCageActor::GatherParts()
{
	if (bPartsGathered)
	{
		return;
	}
	bPartsGathered = true;
	WallMeshes.Reset();
	Volumes.Reset();
	WallRest.Reset();
	NearWallOuter = nullptr;
	TInlineComponentArray<UStaticMeshComponent*> MeshComps(this);
	for (UStaticMeshComponent* C : MeshComps)
	{
		if (C && C->GetName().StartsWith(TEXT("Wall_")))
		{
			WallMeshes.Add(C);
			WallRest.Add(C->GetRelativeLocation());
			if (C->GetName().StartsWith(TEXT("Wall_Zneg_Outer")))
			{
				NearWallOuter = C;
			}
		}
	}
	TInlineComponentArray<UNMCageVolumeComponent*> Vols(this);
	for (UNMCageVolumeComponent* V : Vols)
	{
		Volumes.Add(V);
	}
}

void ANMCageActor::SetupForMatch(ANMRingActor* InRing)
{
	GatherParts();
	if (!Ring)
	{
		Ring = InRing;
	}
	if (!Ring && GetWorld())
	{
		float Best = TNumericLimits<float>::Max();
		for (TActorIterator<ANMRingActor> It(GetWorld()); It; ++It)
		{
			const float D = It->DistanceTo(FVector2D(GetActorLocation()));
			if (D < Best)
			{
				Best = D;
				Ring = *It;
			}
		}
	}
	if (Ring && bFitToRing)
	{
		const float Half = Ring->GetDims().RopePlane + WallOutsideRopes;
		const float S = ModelHalf > 1.f ? Half / ModelHalf : 1.f;
		SetActorLocationAndRotation(Ring->GetActorLocation(), FRotator(0.f, float(Ring->GetActorRotation().Yaw), 0.f));
		SetActorScale3D(FVector(S, S, 1.f));
		UE_LOG(LogNMCage, Log, TEXT("NMCAGE %s stands on %s: walls at %.1f (scale %.3f)"), *GetName(), *Ring->GetName(), Half, S);
	}
	SetStanding(true);
}

void ANMCageActor::SetStanding(bool bStand)
{
	GatherParts();
	bStanding = bStand;
	bStandingNow = bStand;
	SetActorHiddenInGame(!bStand);
	if (Ring)
	{
		Ring->ShowCageVariant(bStand);
	}
	if (bStand && NearWallOuter && !NearWallMID)
	{
		UMaterialInterface* Base = NearWallMaterial ? NearWallMaterial.Get() : NearWallOuter->GetMaterial(0);
		if (Base)
		{
			NearWallMID = UMaterialInstanceDynamic::Create(Base, this);   // holds nothing but the run-time Alpha: the look is the instance's
			NearWallOuter->SetMaterial(0, NearWallMID);
		}
	}
	ShakeLeft = 0;
	NearAlpha = PrevNearAlpha = 0.f;
	bEscapeLatch = false;
	ApplyLook(0.f, 0.f);
	UE_LOG(LogNMCage, Log, TEXT("NMCAGE %s %s"), *GetName(), bStand ? TEXT("stands") : TEXT("is taken down"));
}

int32 ANMCageActor::SideOf(const FVector2D& P)
{
	const int32 A = NM::DegToAngle(FMath::RadiansToDegrees(FMath::Atan2(P.X, P.Y)));
	return ((A + 0x200) >> 10) & 3;
}

FNMCageWall ANMCageActor::Wall(int32 Side) const
{
	FNMCageWall W;
	W.Side = Side & 3;
	W.Out = SideOut(Side);
	W.Along = SideAlong(Side);
	FNMCageClimbBox B;
	W.Plane = ClimbBox(Side, B) ? B.Wall.Plane : ModelHalf;
	return W;
}

const UNMCageVolumeComponent* ANMCageActor::FindVolume(ENMCageVolumeRole InRole, int32 Side) const
{
	for (const UNMCageVolumeComponent* V : Volumes)
	{
		if (V && V->Role == InRole && V->Side == (Side & 3))
		{
			return V;
		}
	}
	return nullptr;
}

bool ANMCageActor::ClimbBox(int32 Side, FNMCageClimbBox& Out) const
{
	Out.Wall.Side = Side & 3;
	Out.Wall.Out = SideOut(Side);
	Out.Wall.Along = SideAlong(Side);
	const UNMCageVolumeComponent* V = FindVolume(ENMCageVolumeRole::Climb, Side);
	if (!V)
	{
		Out.Wall.Plane = ModelHalf;
		Out.Centre = Out.Wall.Out * ModelHalf;
		return false;
	}
	const FVector C = NM::DrawnToGame(V->GetComponentLocation());
	Out.Centre = FVector2D(C.X, C.Y);
	const float HalfOut = ExtentAlong(V, FVector(Out.Wall.Out, 0.f));
	Out.Wall.Plane = float(FVector2D::DotProduct(Out.Centre, Out.Wall.Out));
	(void)HalfOut;
	Out.LatHalf = ExtentAlong(V, FVector(Out.Wall.Along, 0.f));
	const float HalfY = ExtentAlong(V, FVector(0.f, 0.f, 1.f));
	Out.YLo = float(C.Z) - HalfY;
	Out.YHi = float(C.Z) + HalfY;
	Out.Radius = V->ProbeRadius;
	Out.TopFlags = V->TopFlags;
	Out.BottomFlags = V->BottomFlags;
	return true;
}

bool ANMCageActor::RopeBand(ENMCageVolumeRole InRole, int32 Side, float& OutPlane, float& OutDepth, float& OutLatHalf, float& OutClamp, float& OutAlign,
	float& OutRunProbe) const
{
	const UNMCageVolumeComponent* V = FindVolume(InRole, Side);
	if (!V)
	{
		return false;
	}
	const FVector2D N = SideOut(Side);
	const FVector C = NM::DrawnToGame(V->GetComponentLocation());
	const float HalfOut = ExtentAlong(V, FVector(N, 0.f));
	OutPlane = float(FVector2D::DotProduct(FVector2D(C.X, C.Y), N)) + HalfOut;
	OutDepth = HalfOut * 2.f;
	OutLatHalf = ExtentAlong(V, FVector(SideAlong(Side), 0.f));
	OutClamp = V->ClampHalf;
	OutAlign = V->AlignInside;
	OutRunProbe = V->RunProbe;
	return true;
}

float ANMCageActor::ClimbDownHalf(int32 Side) const
{
	const UNMCageVolumeComponent* V = FindVolume(ENMCageVolumeRole::ClimbDown, Side);
	return V ? ExtentAlong(V, FVector(SideAlong(Side), 0.f)) : NM::Ring().RopePlane;
}

bool ANMCageActor::Escape(int32 Side, float& OutDropHeight, float& OutSpeed, float& OutFloorY) const
{
	const UNMCageVolumeComponent* V = FindVolume(ENMCageVolumeRole::EscapeOutside, Side);
	if (!V)
	{
		OutDropHeight = 218.f;
		OutSpeed = 2.61f;
		OutFloorY = 0.f;
		return false;
	}
	OutDropHeight = V->DropHeight;
	OutSpeed = V->DescentSpeed;
	const FVector C = NM::DrawnToGame(V->GetComponentLocation());
	OutFloorY = float(C.Z) - ExtentAlong(V, FVector(0.f, 0.f, 1.f));
	return true;
}

void ANMCageActor::StartShake()
{
	if (bStandingNow)
	{
		ShakeLeft = ShakeUpdates;
	}
}

void ANMCageActor::StepMatch(const TArray<TObjectPtr<ANMWrestler>>& Wrestlers)
{
	if (!bStandingNow)
	{
		return;
	}
	NM::FRingScope Scope(Ring);
	const bool bShaking = ShakeLeft > 0;
	if (ShakeLeft > 0)
	{
		--ShakeLeft;
	}
	int32 R = 0;
	float Hip = -TNumericLimits<float>::Max();
	for (const ANMWrestler* W : Wrestlers)
	{
		if (!W || !W->IsInMatch() || W->IsHidden())
		{
			continue;
		}
		Hip = FMath::Max(Hip, W->GetShownPelvisHeight());
		if (W->IsOnCage() && SideOf(W->GetGround()) == 2)
		{
			R = FMath::Max(R, W->GetCageState() == 0xC5 ? 2 : 1);
		}
	}
	if (R == 2)
	{
		bEscapeLatch = true;
	}
	float Target = 0.f;
	if (bEscapeLatch || R != 0)
	{
		const float K = FMath::Clamp((Hip - NearWallHipLow) / FMath::Max(1.f, NearWallHipRange), 0.f, 1.f);
		Target = K <= 0.f ? 0.f : (bEscapeLatch ? 255.f : K * 255.f);
	}
	// on a change: up by at most 8 an update, down at once
	PrevNearAlpha = NearAlpha;
	NearAlpha = Target > NearAlpha ? FMath::Min(Target, NearAlpha + NearWallRisePerUpdate) : Target;
	(void)bShaking;
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
	if (bLog)
	{
		static int32 Update = 0;
		FString Line = FString::Printf(TEXT("NMCG %d near %.0f shake %.0f"), ++Update, NearAlpha, ShakeOffset());
		for (const ANMWrestler* W : Wrestlers)
		{
			if (W)
			{
				Line += TEXT(" | ") + W->CageLogPart();
			}
		}
		UE_LOG(LogNMCage, Log, TEXT("%s"), *Line);
	}
	if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("nm.PropDebug")))
	{
		if (V->GetInt() != 0)
		{
			DrawDebug();
		}
	}
}

void ANMCageActor::StepScene(const FVector& EyeWorld)
{
	if (!bStandingNow)
	{
		return;
	}
	if (ShakeLeft > 0)
	{
		--ShakeLeft;
	}
	const FVector Centre = Ring ? Ring->GetActorLocation() : GetActorLocation();
	const float D = float(FVector2D::Distance(FVector2D(EyeWorld), FVector2D(Centre)));
	PrevNearAlpha = NearAlpha = D < NearWallEyeRadius ? 0.f : 255.f;
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
	static float LoggedAlpha = -1.f;
	if (bLog && NearAlpha != LoggedAlpha)
	{
		LoggedAlpha = NearAlpha;
		UE_LOG(LogNMCage, Log, TEXT("NMCGE the eye %.0f from the ring's centre: near wall %s"), D, NearAlpha > 0.f ? TEXT("drawn") : TEXT("hidden"));
	}
}

void ANMCageActor::UpdatePresentation(float Alpha)
{
	if (!bStandingNow || bReplayLook)
	{
		return;
	}
	ApplyLook(FMath::Lerp(PrevNearAlpha, NearAlpha, Alpha), ShakeOffset());
}

void ANMCageActor::ShowReplayCageLook(float NearA, float Shake)
{
	bReplayLook = true;
	ApplyLook(NearA, Shake);
	// -NMLog: log the replayed look whenever it changes
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
	static float LoggedA = -1.f, LoggedShake = 0.f;
	if (bLog && (NearA != LoggedA || Shake != LoggedShake))
	{
		LoggedA = NearA;
		LoggedShake = Shake;
		UE_LOG(LogNMCage, Log, TEXT("NMCGR the replay shows near %.0f shake %.0f"), NearA, Shake);
	}
}

void ANMCageActor::ShowLiveLook()
{
	bReplayLook = false;
	ApplyLook(NearAlpha, ShakeOffset());
}

void ANMCageActor::ApplyLook(float NearA, float Shake)
{
	for (int32 I = 0; I < WallMeshes.Num(); ++I)
	{
		if (UStaticMeshComponent* C = WallMeshes[I])
		{
			const FVector Rest = WallRest.IsValidIndex(I) ? WallRest[I] : FVector::ZeroVector;
			C->SetRelativeLocation(Rest + FVector(0.f, 0.f, Shake));
		}
	}
	if (NearWallOuter)
	{
		const bool bShow = NearA > 0.5f;
		NearWallOuter->SetVisibility(bShow);
		if (NearWallMID)
		{
			NearWallMID->SetScalarParameterValue(TEXT("Alpha"), FMath::Clamp(NearA / 255.f, 0.f, 1.f));
		}
	}
}

void ANMCageActor::DrawDebug() const
{
#if ENABLE_DRAW_DEBUG
	NM::FRingScope Scope(Ring);
	UWorld* World = GetWorld();
	for (int32 S = 0; S < 4; ++S)
	{
		FNMCageClimbBox B;
		if (!ClimbBox(S, B))
		{
			continue;
		}
		const float L = B.LatHalf - B.Radius;
		const FVector2D P = B.Wall.Out * B.Wall.Plane;
		auto W = [&](float Lat, float Y) { return NM::GameToDrawn(FVector(P + B.Wall.Along * Lat, Y)); };
		const FColor Col(255, 60, 255);
		DrawDebugLine(World, W(-L, B.YLo + B.Radius), W(L, B.YLo + B.Radius), Col, false, 0.1f, SDPG_Foreground, 1.f);
		DrawDebugLine(World, W(-L, B.YHi - B.Radius), W(L, B.YHi - B.Radius), Col, false, 0.1f, SDPG_Foreground, 1.f);
		DrawDebugLine(World, W(-L, B.YLo + B.Radius), W(-L, B.YHi - B.Radius), Col, false, 0.1f, SDPG_Foreground, 1.f);
		DrawDebugLine(World, W(L, B.YLo + B.Radius), W(L, B.YHi - B.Radius), Col, false, 0.1f, SDPG_Foreground, 1.f);
	}
#endif
}

void ANMCageActor::LogVolumes() const
{
	NM::FRingScope Scope(Ring);
	for (int32 S = 0; S < 4; ++S)
	{
		FNMCageClimbBox B;
		const bool bVol = ClimbBox(S, B);
		float Plane = 0.f, Depth = 0.f, Lat = 0.f, Clamp = 0.f, Align = 0.f, Probe = 0.f;
		const bool bOn = RopeBand(ENMCageVolumeRole::ClimbOn, S, Plane, Depth, Lat, Clamp, Align, Probe);
		float Drop = 0.f, Speed = 0.f, Floor = 0.f;
		const bool bEsc = Escape(S, Drop, Speed, Floor);
		UE_LOG(LogNMCage, Log, TEXT("NMCAGEVOL side %d: climb%s plane %.1f lateral +-%.1f y %.1f..%.1f r %.0f | climb-on%s rope %.1f depth %.1f +-%.1f clamp %.0f align %.0f | down +-%.1f | escape%s drop %.0f speed %.2f floor %.1f"),
			S, bVol ? TEXT("") : TEXT(" (none)"), B.Wall.Plane, B.LatHalf, B.YLo, B.YHi, B.Radius, bOn ? TEXT("") : TEXT(" (none)"), Plane, Depth, Lat, Clamp, Align,
			ClimbDownHalf(S), bEsc ? TEXT("") : TEXT(" (none)"), Drop, Speed, Floor);
	}
}
