#include "Arena/NMArena.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "CrowdVATCrowdAsset.h"
#include "CrowdVATLibrary.h"
#include "Engine/World.h"
#include "Sound/SoundBase.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Core/NMPaths.h"

const TCHAR* NMArena::MapOf(int32 Id)
{
	struct FMapOf { int32 Id; const TCHAR* Map; };
	static const FMapOf Maps[] = { { Korakuen, NMPaths::KorakuenMap }, { FaceClub, NMPaths::FaceClubMap }, { FFNYTest, NMPaths::FFNYTestMap },
		{ Budokan, NMPaths::BudokanMap }, { Dome, NMPaths::DomeMap }, { Stadium, NMPaths::StadiumMap },
		{ Nitro, NMPaths::NitroMap }, { SouledOut, NMPaths::SouledOutMap }, { SuperBrawl, NMPaths::SuperBrawlMap },
		{ BashAtTheBeach, NMPaths::BashAtTheBeachMap }, { HalloweenHavoc, NMPaths::HalloweenHavocMap }, { Starrcade, NMPaths::StarrcadeMap },
		{ WMRawIsWar, NMPaths::WMRawIsWarMap }, { WMSundayNightHeat, NMPaths::WMSundayNightHeatMap }, { WMRoyalRumble, NMPaths::WMRoyalRumbleMap },
		{ WMKingOfTheRing, NMPaths::WMKingOfTheRingMap }, { WMSurvivorSeries, NMPaths::WMSurvivorSeriesMap }, { WMWrestleMania, NMPaths::WMWrestleManiaMap },
		{ WMSummerSlam, NMPaths::WMSummerSlamMap } };
	for (const FMapOf& M : Maps)
	{
		if (M.Id == Id)
		{
			return M.Map;
		}
	}
	return NMPaths::MatchMap;
}

USoundBase* UNMArenaData::CountSoundFor(int32 Sfx) const
{
	const TObjectPtr<USoundBase>* Found = CountStyle != ENMCountStyle::NoMercy ? CountSounds.Find(Sfx) : nullptr;
	return Found ? Found->Get() : nullptr;
}

bool UNMArenaData::IsCountSoundSilent(int32 Sfx) const
{
	return CountStyle != ENMCountStyle::NoMercy && SilentCountSounds.Contains(Sfx);
}

const UNMArenaData* ANMWorldSettings::ArenaOf(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ANMWorldSettings* Settings = World ? Cast<ANMWorldSettings>(World->GetWorldSettings()) : nullptr;
	return Settings ? Settings->ArenaData.Get() : nullptr;
}

void ANMWorldSettings::BeginPlay()
{
	Super::BeginPlay();
	if (!ArenaData)
	{
		return;
	}
	for (UCrowdVATCrowdAsset* Crowd : ArenaData->Crowds)
	{
		if (Crowd)
		{
			UCrowdVATLibrary::SpawnCrowd(this, Crowd, FTransform::Identity);
		}
	}
}

ANMArenaOverlays::ANMArenaOverlays()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ANMArenaOverlays::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		for (int32 S = 0; S < 4; ++S)
		{
			if (It->ActorHasTag(FName(*FString::Printf(TEXT("NMOverlay%d"), S))))
			{
				Sides[S].Add(*It);
			}
		}
		if (It->ActorHasTag(TEXT("NMFaceCamera")))
		{
			FaceCamera.Add(*It);
		}
	}
}

void ANMArenaOverlays::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Cam)
	{
		return;
	}
	const FVector Eye = Cam->GetCameraLocation();
	// Def Jam's lamps turn about the actor's own pivot to face the view
	for (const TWeakObjectPtr<AActor>& A : FaceCamera)
	{
		if (A.IsValid())
		{
			const FVector D = Cam->GetCameraRotation().Vector();
			A->SetActorRotation(FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(float(D.Y), float(D.X))) + 90.f, 0.f));
		}
	}
	const int32 Mask = (Eye.X <= -EyeDistance ? 1 : 0) | (Eye.Y >= EyeDistance ? 2 : 0) | (Eye.X >= EyeDistance ? 4 : 0) | (Eye.Y <= -EyeDistance ? 8 : 0);
	if (Mask != ShownMask)
	{
		ShownMask = Mask;
		for (int32 S = 0; S < 4; ++S)
		{
			for (const TWeakObjectPtr<AActor>& A : Sides[S])
			{
				if (A.IsValid())
				{
					A->SetActorHiddenInGame((Mask & (1 << S)) == 0);
				}
			}
		}
	}
}

ANMLensFlares::ANMLensFlares()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	CardMesh = Plane.Object;
}

void ANMLensFlares::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildCards();
}

void ANMLensFlares::BeginPlay()
{
	Super::BeginPlay();
	bool bWhole = Quads.Num() == Cards.Num();
	for (const UStaticMeshComponent* C : Quads)
	{
		bWhole = bWhole && IsValid(C);
	}
	if (!bWhole)
	{
		for (UStaticMeshComponent* C : Quads)
		{
			if (IsValid(C))
			{
				C->DestroyComponent();
			}
		}
		BuildCards();
	}
	bShown = true;
}

void ANMLensFlares::BuildCards()
{
	Quads.Reset();
	Mats.Reset();
	for (const FNMLensFlareCard& Card : Cards)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		C->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(CardMesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetTranslucentSortPriority(1000);
		UMaterialInstanceDynamic* M = Material ? UMaterialInstanceDynamic::Create(Material, this) : nullptr;
		if (M)
		{
			M->SetTextureParameterValue(TEXT("Texture"), Card.Texture);
			M->SetScalarParameterValue(TEXT("Alpha"), PeakAlpha);
			C->SetMaterial(0, M);
		}
		// in the editor: facing -Y at full peak, so they can be seen and placed
		const FVector2D Mid = (Card.Min + Card.Max) * 0.5, Size = Card.Max - Card.Min;
		C->SetRelativeLocationAndRotation(FVector(Mid.X, 0.f, Card.Height + Mid.Y), FRotator(0.f, 0.f, 90.f));
		C->SetRelativeScale3D(FVector(Size.X / 100.f, Size.Y / 100.f, 1.f));
		C->RegisterComponent();
		Quads.Add(C);
		Mats.Add(M);
	}
}

void ANMLensFlares::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Cam || Quads.Num() == 0)
	{
		return;
	}
	// func_8001E93C: only while the eye is below what it looks at
	const FVector Pivot = GetActorLocation();
	const FVector Eye = Cam->GetCameraLocation(), F = Cam->GetCameraRotation().Vector(), E = Eye - Pivot;
	const float D = FMath::Abs(FMath::Atan2(float(-F.X), float(-F.Y)) - FMath::Atan2(float(E.X), float(E.Y)));
	const bool bShow = F.Z > 0.f && Window - D > 0.f && !E.IsNearlyZero();
	if (bShow != bShown)
	{
		bShown = bShow;
		for (UStaticMeshComponent* C : Quads)
		{
			if (C)
			{
				C->SetHiddenInGame(!bShow);
			}
		}
	}
	if (!bShow)
	{
		return;
	}
	const float Alpha = FMath::Square((Window - D) / Window) * PeakAlpha;
	// one turn for every card, facing the eye with world up; the material is two-sided
	const FVector N = E.GetSafeNormal();
	FVector Right = FVector::CrossProduct(FVector::UpVector, -N).GetSafeNormal();
	if (Right.IsNearlyZero())
	{
		Right = FVector::RightVector;
	}
	const FVector Up = FVector::CrossProduct(Right, N).GetSafeNormal();
	const FQuat Turn = FMatrix(Right, Up, FVector::CrossProduct(Right, Up), FVector::ZeroVector).ToQuat();
	for (int32 I = 0; I < Quads.Num() && I < Cards.Num(); ++I)
	{
		if (!Quads[I])
		{
			continue;
		}
		const FNMLensFlareCard& Card = Cards[I];
		const FVector2D Mid = (Card.Min + Card.Max) * 0.5;
		Quads[I]->SetWorldLocationAndRotation(Pivot + FVector(0.f, 0.f, Card.Height) + Right * Mid.X + Up * Mid.Y, Turn);
		if (Mats.IsValidIndex(I) && Mats[I])
		{
			Mats[I]->SetScalarParameterValue(TEXT("Alpha"), Alpha);
		}
	}
}