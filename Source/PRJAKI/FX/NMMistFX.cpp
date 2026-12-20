#include "FX/NMMistFX.h"

#include "Wrestler/NMWrestler.h"
#include "Arena/NMRingActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMMist, Log, All);

namespace
{
	constexpr int32 FrameCount[7] = { 14, 14, 14, 14, 14, 14, 12 };   // D_80052CB4
	constexpr int32 FirstFrame[7] = { 12, 12, 12, 12, 12, 12, 0 };     // D_80052CBC
	// D_80052CC4: the prim colour (RGBA) per state
	constexpr uint8 Prim[7][4] = { { 0, 255, 0, 127 }, { 0, 0, 255, 127 }, { 255, 0, 0, 127 }, { 255, 255, 255, 127 },
		{ 255, 0, 191, 127 }, { 31, 31, 31, 191 }, { 255, 96, 0, 191 } };
	constexpr int32 StateOfModel[8] = { 0, 1, 2, 3, 4, 5, 2, 0 };     // D_80052CE4

	/** A joint in game space; the row's logic runs in game space like NM's object rows. */
	FVector BoneOf(const ANMWrestler* W, const TCHAR* Name)
	{
		const USkeletalMeshComponent* M = W ? W->GetBodyMesh() : nullptr;
		if (!M)
		{
			return W ? NM::DrawnToGame(W->GetActorLocation()) : FVector::ZeroVector;
		}
		return NM::DrawnToGame(M->GetBoneIndex(Name) != INDEX_NONE ? FVector(M->GetBoneLocation(Name)) : W->GetActorLocation() + FVector(0.f, 0.f, 160.f));
	}
}

ANMMistFX::ANMMistFX()
{
	PrimaryActorTick.bCanEverTick = true;
	Fx = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Fx"));
	SetRootComponent(Fx);
	Fx->SetAutoActivate(false);
	Fx->SetCastShadow(false);
}

void ANMMistFX::Launch(const ANMWrestler* Attacker, const ANMWrestler* Victim, int32 Kind)
{
	State = Kind == 1 ? StateOfModel[FMath::RandRange(0, 7)] : 6;
	LogicRing = NM::ActiveRing();
	FrameShown = 0;
	Timer = 0;
	bDone = false;
	// The attacker's neck + 20 forward; height = the mean of both heads.
	const FVector Neck = BoneOf(Attacker, TEXT("neck"));
	const FVector AHead = BoneOf(Attacker, TEXT("head")), VHead = BoneOf(Victim, TEXT("head"));
	const float F = Attacker->GetFacing();
	Pos = Neck + FVector(FMath::Cos(FMath::DegreesToRadians(F)), FMath::Sin(FMath::DegreesToRadians(F)), 0.f) * 20.f;
	Pos.Z = (AHead.Z + VHead.Z) * 0.5f;
	PrevPos = Pos;
	const FVector D = VHead - AHead;
	const float Dist = FVector2D(D.X, D.Y).Size();
	Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
	Speed = Dist * 0.121212125f;
	Decel = -(Dist * 0.01f);
	VY = D.Z * 0.033333335f;
	AY = 0.f;
	static int32 NextSerial = 0;
	Serial = ++NextSerial;
	SetupVisual();
	SetActorLocation(NM::GameToDrawn(Pos));
	UE_LOG(LogNMMist, Log, TEXT("NMMIST %s -> %s: type 0x%X, state %d"), *Attacker->GetDisplayName(), *Victim->GetDisplayName(),
		Kind == 1 ? 0x20 : 0x1F, State);
}

void ANMMistFX::SetupVisual()
{
	UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, NMPaths::MoveFXSystem, nullptr, LOAD_NoWarn);
	bHasSystem = System != nullptr;
	if (!System)
	{
		Fx->SetVisibility(false);
		UE_LOG(LogNMMist, Warning, TEXT("NMMIST NS_NM_MoveFX not built (prjaki_move_fx_particles.py, NMNiagara): the FX is not drawn, the face state still applies"));
		return;
	}
	Fx->SetAsset(System);
	const uint8* C = Prim[State];
	Fx->SetVariableLinearColor(TEXT("User.Tint"), FLinearColor(FColor(C[0], C[1], C[2], C[3])));
	ShowFrame(FirstFrame[State]);
	Fx->SetVisibility(true);
	Fx->Activate(true);
}

void ANMMistFX::ShowFrame(int32 Frame)
{
	Fx->SetVariableFloat(TEXT("User.Frame"), float(Frame));
}

void ANMMistFX::StepFlipBook()
{
	if (--Timer < 0)
	{
		if (FrameShown < FrameCount[State])
		{
			ShowFrame(FirstFrame[State] + FrameShown);
			++FrameShown;
		}
		else
		{
			bDone = true;
			bCacheEmpty = true;
			Fx->SetVisibility(false);
		}
		Timer = 1;
	}
}

void ANMMistFX::InitReplay(int32 InSerial, int32 InState)
{
	LogicRing = NM::ActiveRing();
	Serial = InSerial;
	State = InState;
	bReplayCopy = true;
	bCacheEmpty = true;
	SetupVisual();
	Fx->SetVisibility(false);
}

void ANMMistFX::ReplayShow(const FVector& InPos)
{
	if (bCacheEmpty)
	{
		bCacheEmpty = false;
		bDone = false;
		FrameShown = 0;
		Timer = 0;
		PrevPos = InPos;
		Fx->SetVisibility(bHasSystem);
	}
	else
	{
		PrevPos = Pos;
	}
	Pos = InPos;
	SinceStep = 0.f;
	StepFlipBook();
}

void ANMMistFX::ReplayHide()
{
	bCacheEmpty = true;
	Fx->SetVisibility(false);
}

bool ANMMistFX::Step()
{
	if (bDone)
	{
		return false;
	}
	SinceStep = 0.f;
	PrevPos = Pos;
	const float R = FMath::DegreesToRadians(Yaw);
	Pos += FVector(FMath::Cos(R) * Speed, FMath::Sin(R) * Speed, VY);
	Speed += Decel;
	if (Speed <= 1.f) Speed = 1.f;
	VY += AY;
	if (VY <= 1.f) VY = 1.f;
	StepFlipBook();
	UE_LOG(LogNMMist, Log, TEXT("NMMIST row %d: pos %.1f %.1f %.1f speed %.2f vy %.2f frame %d%s"), Serial, Pos.X, Pos.Y, Pos.Z, Speed, VY,
		FirstFrame[State] + FrameShown - 1, bDone ? TEXT(" done") : TEXT(""));
	return !bDone;
}

void ANMMistFX::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	SinceStep += DeltaSeconds;
	NM::FRingScope RingScope(LogicRing.Get());
	// Pos is game space, drawn at (-x, y, z) like every object row.
	SetActorLocation(NM::GameToDrawn(FMath::Lerp(PrevPos, Pos, FMath::Clamp(SinceStep * 30.f, 0.f, 1.f))));
}
