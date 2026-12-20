#include "Match/NMStartPositions.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Arena/NMArena.h"
#include "Core/NMData.h"
#include "Match/NMMatchRules.h"
#include "Core/NMTypes.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMStart, Log, All);

const FNMStartSpot* UNMStartPositions::Find(int32 Player, ENMStartRole Role, FName Layout) const
{
	// a named layout that places a player replaces all his own spots (No Tag: P2 is in the ring, not on the apron)
	bool bLayoutHasPlayer = false;
	const FNMStartSpot* Own = nullptr;
	for (const FNMStartSpot& S : Spots)
	{
		if (S.Player != Player)
		{
			continue;
		}
		if (!Layout.IsNone() && S.Layout == Layout)
		{
			bLayoutHasPlayer = true;
			if (S.Role == Role)
			{
				return &S;
			}
		}
		else if (S.Layout.IsNone() && S.Role == Role && !Own)
		{
			Own = &S;
		}
	}
	return bLayoutHasPlayer ? nullptr : Own;
}

float UNMStartPositions::FacingOf(const FNMStartSpot& Spot, int32 OpponentPlayer) const
{
	const auto Toward = [&Spot](const FVector2D& P)
	{
		const FVector2D D = P - Spot.Position;
		return D.IsNearlyZero() ? 0.f : float(FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)));
	};
	switch (Spot.Facing)
	{
	case ENMStartFacing::Yaw:
		return Spot.Yaw;
	case ENMStartFacing::RingCentre:
		return Toward(FVector2D::ZeroVector);
	case ENMStartFacing::Player:
		if (const FNMStartSpot* Other = Find(Spot.FacePlayer))
		{
			return Toward(Other->Position);
		}
		return 0.f;
	default:
		if (const FNMStartSpot* Other = OpponentPlayer > 0 ? Find(OpponentPlayer) : nullptr)
		{
			return Toward(Other->Position);
		}
		return Toward(FVector2D::ZeroVector);
	}
}

ENMMatchKind NMStart::KindOf(const FNMMatchRules& Rules)
{
	if (Rules.IsRoyalRumble())
	{
		return ENMMatchKind::RoyalRumble;
	}
	if (Rules.IsCage())
	{
		return ENMMatchKind::Cage;
	}
	if (Rules.IsThreeWay())
	{
		const bool bTriple = Rules.IsTripleThreat();
		if (Rules.IsLadder())
		{
			return bTriple ? ENMMatchKind::LadderTripleThreat : ENMMatchKind::LadderHandicap;
		}
		if (Rules.IsGuestReferee())
		{
			return bTriple ? ENMMatchKind::RefereeTripleThreat : ENMMatchKind::RefereeHandicap;
		}
		if (Rules.IsIronMan())
		{
			return bTriple ? ENMMatchKind::IronManTripleThreat : ENMMatchKind::IronManHandicap;
		}
		return bTriple ? ENMMatchKind::TripleThreat : ENMMatchKind::Handicap;
	}
	if (Rules.IsTag())
	{
		return Rules.IsLadder() ? ENMMatchKind::LadderTag : Rules.IsIronMan() ? ENMMatchKind::IronManTag : ENMMatchKind::Tag;
	}
	if (Rules.IsGuestReferee())
	{
		return ENMMatchKind::RefereeSingle;
	}
	if (Rules.IsLadder())
	{
		return ENMMatchKind::LadderSingle;
	}
	if (Rules.IsIronMan())
	{
		return ENMMatchKind::IronManSingle;
	}
	return ENMMatchKind::Single;
}

const UNMStartPositions* NMStart::For(const UNMArenaData* Arena, const UNMEngineConfig* Config, ENMMatchKind Kind)
{
	if (Arena)
	{
		if (const TObjectPtr<UNMStartPositions>* Own = Arena->StartPositionOverrides.Find(Kind); Own && *Own)
		{
			return Own->Get();
		}
	}
	if (Config)
	{
		if (const TObjectPtr<UNMStartPositions>* Def = Config->StartPositions.Find(Kind); Def && *Def)
		{
			return Def->Get();
		}
	}
	UE_LOG(LogNMStart, Error, TEXT("NMSTART no start positions for %s: DA_NM_Engine's Start Positions has none (Scripts/prjaki_import.py PRJAKI_ONLY=startpositions)"),
		*UEnum::GetValueAsString(Kind));
	return nullptr;
}

FVector NMStart::GameToRingLocal(const FVector2D& Game, float Height)
{
	const FVector2D L = NM::Mirror(Game);
	return FVector(L.X, L.Y, Height);
}

FVector2D NMStart::RingLocalToGame(const FVector& Local)
{
	return NM::Mirror(FVector2D(Local.X, Local.Y));
}

float NMStart::GameToRingLocalYaw(float Yaw)
{
	return NM::DrawSpace() ? FRotator::NormalizeAxis(180.f - Yaw) : Yaw;
}

float NMStart::RingLocalToGameYaw(float Yaw)
{
	return NM::DrawSpace() ? FRotator::NormalizeAxis(180.f - Yaw) : Yaw;
}

namespace
{
	FLinearColor RoleColour(ENMStartRole Role)
	{
		switch (Role)
		{
		case ENMStartRole::Partner: return FLinearColor(0.1f, 0.5f, 1.f);
		case ENMStartRole::Second: return FLinearColor(1.f, 0.4f, 0.8f);
		case ENMStartRole::RunIn: return FLinearColor(1.f, 0.6f, 0.f);
		case ENMStartRole::Referee: return FLinearColor(0.9f, 0.9f, 0.9f);
		default: return FLinearColor(0.1f, 0.9f, 0.2f);
		}
	}

	const TCHAR* RoleName(ENMStartRole Role)
	{
		switch (Role)
		{
		case ENMStartRole::Partner: return TEXT(" partner");
		case ENMStartRole::Second: return TEXT(" second");
		case ENMStartRole::RunIn: return TEXT(" run-in");
		case ENMStartRole::Referee: return TEXT(" referee");
		default: return TEXT("");
		}
	}

	float AreaHeight(ENMStartArea Area)
	{
		return Area == ENMStartArea::Ring ? 90.f : Area == ENMStartArea::Apron ? 90.f : 0.f;
	}

	int32 PreviewOpponent(ENMMatchKind Kind, int32 Player)
	{
		const bool bTriple = Kind == ENMMatchKind::TripleThreat || Kind == ENMMatchKind::LadderTripleThreat || Kind == ENMMatchKind::RefereeTripleThreat
			|| Kind == ENMMatchKind::IronManTripleThreat;
		const bool bHandicap = Kind == ENMMatchKind::Handicap || Kind == ENMMatchKind::LadderHandicap || Kind == ENMMatchKind::RefereeHandicap
			|| Kind == ENMMatchKind::IronManHandicap;
		if ((bTriple || bHandicap) && Player >= 1 && Player <= 3)
		{
			static const int32 Triple[3] = { 2, 3, 1 }, Handicap[3] = { 3, 3, 1 };
			return (bTriple ? Triple : Handicap)[Player - 1];
		}
		return Player == 1 ? 2 : Player == 2 ? 1 : -1;
	}
}

ANMStartPositionPreview::ANMStartPositionPreview()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	ApronBox = CreateDefaultSubobject<UBoxComponent>(TEXT("Apron"));
	ApronBox->SetupAttachment(RootComponent);
	ApronBox->SetBoxExtent(FVector(280.f, 280.f, 45.f));
	ApronBox->SetRelativeLocation(FVector(0.f, 0.f, 45.f));
	ApronBox->ShapeColor = FColor(80, 160, 255);
	ApronBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ApronBox->SetHiddenInGame(true);
	RopeBox = CreateDefaultSubobject<UBoxComponent>(TEXT("Ropes"));
	RopeBox->SetupAttachment(RootComponent);
	RopeBox->SetBoxExtent(FVector(230.f, 230.f, 60.f));
	RopeBox->SetRelativeLocation(FVector(0.f, 0.f, 150.f));
	RopeBox->ShapeColor = FColor(255, 80, 80);
	RopeBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RopeBox->SetHiddenInGame(true);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cyl(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	DiscMesh = Cyl.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	DiscMaterial = Mat.Object;
	SetActorEnableCollision(false);
}

void ANMStartPositionPreview::Resolve()
{
	const UNMArenaData* A = Arena ? Arena.Get() : ANMWorldSettings::ArenaOf(this);
	const UNMEngineConfig* Config = LoadObject<UNMEngineConfig>(nullptr, NMPaths::EngineData, nullptr, LOAD_NoWarn);
	Shown = const_cast<UNMStartPositions*>(NMStart::For(A, Config, Kind));
}

TArray<int32> ANMStartPositionPreview::ShownSpots() const
{
	TArray<int32> Out;
	if (!Shown)
	{
		return Out;
	}
	for (int32 I = 0; I < Shown->Spots.Num(); ++I)
	{
		const FNMStartSpot& S = Shown->Spots[I];
		if ((!Layout.IsNone() && S.Layout == Layout) || (S.Layout.IsNone() && Shown->Find(S.Player, S.Role, Layout) == &S))
		{
			Out.Add(I);
		}
	}
	return Out;
}

void ANMStartPositionPreview::LoadFromAsset()
{
	Resolve();
	Handles.Reset();
	if (Shown)
	{
		for (const int32 Index : ShownSpots())
		{
			const FNMStartSpot& S = Shown->Spots[Index];
			const int32 Opp = PreviewOpponent(Kind, S.Player);
			const float Yaw = NMStart::GameToRingLocalYaw(Shown->FacingOf(S, Opp));
			Handles.Add(FTransform(FRotator(0.f, Yaw, 0.f), NMStart::GameToRingLocal(S.Position, AreaHeight(S.Area))));
		}
	}
	LoadedFrom = Shown;
	Rebuild();
}

void ANMStartPositionPreview::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Resolve();
	if (Shown != LoadedFrom.Get() || (Shown && Handles.Num() != ShownSpots().Num()))
	{
		LoadFromAsset();
		return;
	}
	Rebuild();
}

void ANMStartPositionPreview::Rebuild()
{
	ApronBox->SetVisibility(bDrawRing);
	RopeBox->SetVisibility(bDrawRing);
	if (!Shown)
	{
		return;
	}
	const TArray<int32> Index = ShownSpots();
	for (int32 I = 0; I < Index.Num() && I < Handles.Num(); ++I)
	{
		const FNMStartSpot& S = Shown->Spots[Index[I]];
		const FVector At = Handles[I].GetLocation();
		const FLinearColor Colour = RoleColour(S.Role);
		auto Make = [this](UClass* Class) -> USceneComponent*
		{
			USceneComponent* C = NewObject<USceneComponent>(this, Class, NAME_None, RF_Transient);
			C->CreationMethod = EComponentCreationMethod::UserConstructionScript;
			C->SetupAttachment(RootComponent);
			return C;
		};
		UStaticMeshComponent* Disc = Cast<UStaticMeshComponent>(Make(UStaticMeshComponent::StaticClass()));
		Disc->SetStaticMesh(DiscMesh);
		Disc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Disc->SetCastShadow(false);
		Disc->SetRelativeLocation(At + FVector(0.f, 0.f, 1.f));
		Disc->SetRelativeScale3D(FVector(0.6f, 0.6f, 0.02f));
		if (UMaterialInstanceDynamic* M = DiscMaterial ? UMaterialInstanceDynamic::Create(DiscMaterial, this) : nullptr)
		{
			M->SetVectorParameterValue(TEXT("Color"), Colour);
			Disc->SetMaterial(0, M);
		}
		Disc->RegisterComponent();
		UTextRenderComponent* Label = Cast<UTextRenderComponent>(Make(UTextRenderComponent::StaticClass()));
		Label->SetText(FText::FromString(FString::Printf(TEXT("P%d%s"), S.Player, RoleName(S.Role))));
		Label->SetTextRenderColor(Colour.ToFColor(true));
		Label->SetHorizontalAlignment(EHTA_Center);
		Label->SetWorldSize(28.f);
		Label->SetRelativeLocation(At + FVector(0.f, 0.f, 200.f));
		Label->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
		Label->RegisterComponent();
		const int32 Opp = PreviewOpponent(Kind, S.Player);
		UArrowComponent* Arrow = Cast<UArrowComponent>(Make(UArrowComponent::StaticClass()));
		Arrow->ArrowColor = Colour.ToFColor(true);
		Arrow->ArrowSize = 1.5f;
		Arrow->SetHiddenInGame(true);
		Arrow->SetRelativeLocation(At + FVector(0.f, 0.f, 20.f));
		Arrow->SetRelativeRotation(FRotator(0.f, NMStart::GameToRingLocalYaw(Shown->FacingOf(S, Opp)), 0.f));
		Arrow->RegisterComponent();
	}
}

#if WITH_EDITOR
void ANMStartPositionPreview::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	const FName Prop = Event.MemberProperty ? Event.MemberProperty->GetFName() : NAME_None;
	if (Prop == GET_MEMBER_NAME_CHECKED(ANMStartPositionPreview, Handles) && bWriteToAsset)
	{
		WriteBack();
	}
	if (Prop == GET_MEMBER_NAME_CHECKED(ANMStartPositionPreview, Kind) || Prop == GET_MEMBER_NAME_CHECKED(ANMStartPositionPreview, Arena) || Prop == GET_MEMBER_NAME_CHECKED(ANMStartPositionPreview, Layout))
	{
		LoadedFrom = nullptr;
	}
	Super::PostEditChangeProperty(Event);
}
#endif

void ANMStartPositionPreview::WriteBack()
{
	const TArray<int32> Index = ShownSpots();
	if (!Shown || Handles.Num() != Index.Num())
	{
		return;
	}
	Shown->Modify();
	for (int32 I = 0; I < Handles.Num(); ++I)
	{
		FNMStartSpot& S = Shown->Spots[Index[I]];
		const FVector2D G = NMStart::RingLocalToGame(Handles[I].GetLocation());
		S.Position = FVector2D(FMath::RoundToFloat(G.X), FMath::RoundToFloat(G.Y));
		if (S.Facing == ENMStartFacing::Yaw)
		{
			S.Yaw = FMath::RoundToFloat(NMStart::RingLocalToGameYaw(float(Handles[I].Rotator().Yaw)));
		}
	}
	Shown->MarkPackageDirty();
}
