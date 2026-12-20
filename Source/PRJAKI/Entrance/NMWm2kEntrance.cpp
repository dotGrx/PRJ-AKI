// WWF WrestleMania 2000's entrances in UNMEntrance (Docs/PRJAKI_Entrances.md). The sequences carry each part's start and its fixed
// keys; the walkers, directors and lights run here at WM2000's 30 updates a second.

#include "Entrance/NMEntrance.h"
#include "Entrance/NMStageFxData.h"
#include "Entrance/NMEntranceAsset.h"
#include "Entrance/NMWm2kStage.h"
#include "Entrance/NMRevengeStage.h"

#include "Animation/AnimMontage.h"
#include "Audio/NMMusic.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/NMData.h"
#include "Core/NMPaths.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "FrontEnd/NMMovie.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "Match/NMMatchGameMode.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Wrestler/NMCharacterLight.h"
#include "Wrestler/NMWrestler.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMWm2kEntrance, Log, All);

ANMWm2kStage::ANMWm2kStage()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Origin"));
	Tags.Add(TEXT("NMEntranceOrigin"));
}

namespace
{
	float WmFrames(const UAnimMontage* Anim)
	{
		return Anim ? FMath::Max(1.f, FMath::RoundToFloat(Anim->GetPlayLength() * 30.f) + 1.f) : 1.f;
	}

	/** func_800EBD3C: the direction of (Dx, Dz) in 4096ths of a turn, 0 toward +z, 0x400 toward +x; -1 for none. */
	int32 WmAngle(int32 Dx, int32 Dz)
	{
		if (Dx == 0 && Dz == 0)
		{
			return -1;
		}
		if (Dx == 0)
		{
			return Dz < 1 ? 0x800 : 0;
		}
		if (Dz == 0)
		{
			return Dx < 0 ? 0xC00 : 0x400;
		}
		int32 V = int32(FMath::Atan(double(Dz) / double(Dx)) * -4096.0 / (2.0 * UE_DOUBLE_PI));
		V += Dx >= 0 ? 0x400 : -0x400;
		return V & 0xFFF;
	}

	/** Step 4096ths an update toward Target the short way, onto it once it would pass. */
	int32 WmTurn(int32 Facing, int32 Target, int32 Step)
	{
		int32 A = Facing;
		if (A != Target)
		{
			if (((A - Target) & 0x800) == 0)
			{
				A -= Step;
				A = ((A - Target) & 0x800) != 0 ? Target : A;
			}
			else
			{
				A += Step;
				A = ((A - Target) & 0x800) == 0 ? Target : A;
			}
		}
		return A & 0xFFF;
	}

	constexpr float WmMat = 90.f;
	constexpr int32 WmRunSpeed = 12;
	constexpr int32 WmBelow = -400;

	int32 TronUpdates(ENMWm2kTronLength L)
	{
		return L == ENMWm2kTronLength::Long ? 0x168 : L == ENMWm2kTronLength::Medium ? 0xBD : 0x5A;
	}

}

void ANMEntranceEvents::Wm2000Intro() { if (Entrance.IsValid()) { Entrance->EventWm2000Intro(); } }
void ANMEntranceEvents::Wm2000Theme() { if (Entrance.IsValid()) { Entrance->EventWm2000Theme(); } }
void ANMEntranceEvents::Wm2000Tron() { if (Entrance.IsValid()) { Entrance->EventWm2000Tron(); } }
void ANMEntranceEvents::Wm2000Stage() { if (Entrance.IsValid()) { Entrance->EventWm2000Stage(); } }
void ANMEntranceEvents::Wm2000Ring() { if (Entrance.IsValid()) { Entrance->EventWm2000Ring(); } }

void ANMEntranceEvents::Wm2000Sound(int32 Sound)
{
	USoundBase* S = LoadObject<USoundBase>(nullptr, *NMPaths::WM2000Sfx(Sound), nullptr, LOAD_NoWarn);
	UE_CLOG(!S, LogNMWm2kEntrance, Error, TEXT("NMENT WM no sound SFX_WM_%03d"), Sound);
	if (S)
	{
		UGameplayStatics::PlaySound2D(this, S);
	}
}

const UNMEntranceAsset* UNMEntrance::WmOwn(int32 Body) const
{
	if (!Entrants.IsValidIndex(Body))
	{
		return nullptr;
	}
	return Entrants[Body].Entrance ? Entrants[Body].Entrance : Entrants[Body].RvOwn;   // a second has no parts: her own WM2000 entrance, for her clips
}

int32 UNMEntrance::WmTeamOf(int32 A, int32 B) const
{
	// func_800F9F48
	if (!WmWalks || !Wrestlers.IsValidIndex(A) || !Wrestlers.IsValidIndex(B) || !Entrants.IsValidIndex(A) || !Entrants.IsValidIndex(B))
	{
		return -1;
	}
	const UNMWrestlerData* Da = Wrestlers[A]->GetWrestlerData();
	const UNMWrestlerData* Db = Wrestlers[B]->GetWrestlerData();
	const auto Chose = [this](int32 Body, const TSoftObjectPtr<UNMMusicTrack>& Theme, int32 Tron)
	{
		// his own choices (his Walk-out Theme and his costume's Titantron), a second's too: the card gives her no theme of her own
		UAnimMontage* Walk = nullptr, * Idle = nullptr, * Pose = nullptr, * Taunt = nullptr;
		float Speed = 0.f;
		int32 OwnTron = 0, OwnTheme = 0;
		bool bVPW2 = false;
		Wrestlers[Body]->GetEntranceData(Walk, Idle, Pose, Taunt, Speed, OwnTron, OwnTheme, bVPW2);
		return OwnTheme == UNMMusicSubsystem::TrackNumber(Theme) && OwnTron == Tron;
	};
	for (int32 I = 0; I < WmWalks->Teams.Num(); ++I)
	{
		const FNMWm2kTeamEntrance& T = WmWalks->Teams[I];
		const UNMWrestlerData* F = T.First.Get();
		const UNMWrestlerData* S = T.Second.Get();
		if (!F && !T.First.IsNull())
		{
			F = T.First.LoadSynchronous();
		}
		if (!S && !T.Second.IsNull())
		{
			S = T.Second.LoadSynchronous();
		}
		const int32 First = F == Da && S == Db ? A : F == Db && S == Da ? B : -1;
		const int32 Second = First == A ? B : A;
		if (First >= 0 && Chose(First, T.FirstTheme, T.FirstTitantron) && Chose(Second, T.SecondTheme, T.SecondTitantron))
		{
			return I;
		}
	}
	return -1;
}

int32 UNMEntrance::WmCompanionOf(int32 Body) const
{
	if (!Entrants.IsValidIndex(Body))
	{
		return -1;
	}
	if (GM && GM->MatchRules.IsTag() && (Body & 1) == 0 && Entrants.IsValidIndex(Body + 1) && Entrants[Body + 1].SecondOf < 0 && WmTeamOf(Body, Body + 1) >= 0)
	{
		return Body + 1;
	}
	return Entrants[Body].Second;
}

ENMWm2kLighting UNMEntrance::WmStageLighting() const
{
	if (WmTeam >= 0 && WmWalks)
	{
		return WmWalks->Teams[WmTeam].StageLighting;
	}
	const UNMEntranceAsset* A = WmOwn(Who);
	return A ? A->WmStageLighting : ENMWm2kLighting::Neutral;
}

ENMWm2kLighting UNMEntrance::WmRingLighting() const
{
	if (WmTeam >= 0 && WmWalks)
	{
		return WmWalks->Teams[WmTeam].RingLighting;
	}
	const UNMEntranceAsset* A = WmOwn(Who);
	return A ? A->WmRingLighting : ENMWm2kLighting::Neutral;
}

ENMWm2kTronLength UNMEntrance::WmTronLength() const
{
	if (WmTeam >= 0 && WmWalks)
	{
		return WmWalks->Teams[WmTeam].TronLength;
	}
	const UNMEntranceAsset* A = WmOwn(Who);
	return A ? A->WmTronLength : ENMWm2kTronLength::Short;
}

ENMWm2kStageEvent UNMEntrance::WmStageEvent() const
{
	if (WmTeam >= 0 && WmWalks)
	{
		return WmWalks->Teams[WmTeam].StageEvent;
	}
	const UNMEntranceAsset* A = WmOwn(Who);
	return A ? A->WmStageEvent : ENMWm2kStageEvent::None;
}

int32 UNMEntrance::WmEmitterMode() const
{
	const ENMWm2kStageEmitter E = WmTeam >= 0 && WmWalks ? WmWalks->Teams[WmTeam].StageEmitter : WmOwn(Who) ? WmOwn(Who)->WmStageEmitter : ENMWm2kStageEmitter::None;
	return E == ENMWm2kStageEmitter::Mist ? 1 : E == ENMWm2kStageEmitter::RingOfFire ? 2 : 0;
}

bool UNMEntrance::WmTronPulse() const
{
	if (WmTeam >= 0 && WmWalks)
	{
		return WmWalks->Teams[WmTeam].bTronPulse;
	}
	const UNMEntranceAsset* A = WmOwn(Who);
	return A && A->bWmTronPulse;
}

bool UNMEntrance::WmRises() const
{
	const bool bFloorOpens = WmStage && WmStage->Stage && WmStage->Stage->bRisingFloor;
	return bFloorOpens && (WmTeam >= 0 && WmWalks ? WmWalks->Teams[WmTeam].bRisingCamera : WmStageEvent() == ENMWm2kStageEvent::Rise);
}

bool UNMEntrance::WmPartnerArrived(int32 I) const
{
	// no partner counts as arrived
	const int32 O = 1 - I;
	return !WmWalkers.IsValidIndex(O) || WmWalkers[O].bPosing;
}

FTransform UNMEntrance::WmFrame() const
{
	return (WmPart == 1 || WmPart == 2) && WmStage ? WmStage->GetActorTransform() : RingPlace;
}

FTransform UNMEntrance::WmWalkerPlace(const FWmWalker& W) const
{
	// the walker is drawn at -x; the scene's drawn (x, y, z) is UE's (X, Z, Y); facing 0 is +z
	const float Ground = WmFloorUnder(W);
	const FTransform Local(FRotator(0.f, 90.f + float(W.Facing) * 360.f / 4096.f, 0.f), FVector(-W.X, W.Z, Ground + W.Y));
	return Local * WmFrame();
}

float UNMEntrance::WmFloorUnder(const FWmWalker& W) const
{
	// the ring walk: the arena floor, the apron and mat from his apron climb on. The stage: the set's own surface under him, else
	// the set's floor plane
	if (WmPart == 3 || WmPart == 0)
	{
		return W.bOnRing || (W.bRingSquare && FMath::Abs(W.X) < 300.f && FMath::Abs(W.Z) < 300.f) ? WmMat : 0.f;
	}
	if (!WmStage || !WmStage->Stage)
	{
		return 0.f;
	}
	const FTransform Frame = WmFrame();
	const FVector At = Frame.TransformPosition(FVector(-W.X, W.Z, 0.f));
	const FVector Up = Frame.GetRotation().GetUpVector();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(NMWm2kGround), true);
	float Best = -1.e9f;
	for (const TWeakObjectPtr<AActor>& A : SetActors)
	{
		if (!A.IsValid())
		{
			continue;
		}
		TInlineComponentArray<UStaticMeshComponent*> Pieces(A.Get());
		for (UStaticMeshComponent* Piece : Pieces)
		{
			FHitResult Hit;
			if (Piece && Piece->LineTraceComponent(Hit, At + Up * 80.f, At - Up * 80.f, Query))
			{
				Best = FMath::Max(Best, float(Frame.InverseTransformPosition(Hit.ImpactPoint).Z));
			}
		}
	}
	if (Best > -1.e8f)
	{
		return Best;
	}
	const UNMWm2kStageData* D = WmStage->Stage;
	const double Dx = -W.X, Dz = W.Z;
	const double Det = D->RowX.X * D->RowZ.Z - D->RowZ.X * D->RowX.Z;
	if (FMath::Abs(Det) < 1.e-9)
	{
		return 0.f;
	}
	const double Rx = (Dx * D->RowZ.Z - D->RowZ.X * Dz) / Det, Rz = (D->RowX.X * Dz - Dx * D->RowX.Z) / Det;
	return float(Rx * D->RowX.Y + Rz * D->RowZ.Y);
}

void UNMEntrance::EventWm2000Intro()
{
	// part 0, the arena intro
	WmPart = 0;
	WmTimer = 0;
	WmTeam = -1;
	WmPartner = WmCompanionOf(Who);
	if (WmPartner >= 0)
	{
		WmTeam = WmTeamOf(Who, WmPartner);
	}
	WmEndLeft = WmSkipLeft = 0;
	WmWalkers.Reset();
	ShowOnly(-1);
	ShowSet(false);
	WmStopTron();
	bWmShotHeld = false;
	WmLook = 1;
	for (int32 I = 0; I < 3; ++I)
	{
		WmScene[I] = WmSceneTarget[I] = 0x80;
	}
	WmSceneColour();
	PlayMusic = 0;
	PlayCue = 0;
	MusicFade = 0;
	bWmBackdrop = false;
	bWmRise = false;
	WmLoadFx(false);
	WmFx.Command(-1);
	WmFx.Command(0);
	WmPlaceStanders();
	UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM intro for %s at update %d%s"), *Wrestlers[Who]->GetDisplayName(), Updates,
		WmTeam >= 0 ? *FString::Printf(TEXT(" (team entrance %d with %s)"), WmTeam, *Wrestlers[WmPartner]->GetDisplayName()) : TEXT(""));
}

void UNMEntrance::EventWm2000Theme()
{
	const UNMEntranceAsset* A = WmOwn(Who);
	const bool bLate = WmTeam >= 0 && WmWalks ? WmWalks->Teams[WmTeam].bThemeWithTron : A && A->bWmThemeWithTron;
	if (!bLate)
	{
		EventStartTheme();
	}
}

void UNMEntrance::WmShowStage(bool bStage)
{
	ShowSet(bStage);
	if (!bStage)
	{
		NMCharacterLight::Reset(GM);
	}
}

void UNMEntrance::EventWm2000Tron()
{
	// part 1, the tron
	WmPart = 1;
	WmTimer = 0;
	WmShowStage(true);
	bWmShotHeld = ShotSeq.Active();   // BeginStep restarted the intro's curve where it stopped, in the stage's frame
	for (int32 I = 0; I < 3; ++I)
	{
		WmScene[I] = WmSceneTarget[I] = 0;
	}
	WmSceneColour();
	FadeFrom = FadeTo = 0.f;
	FadeLength = FadeUpdates = 1;
	WmStanders.Reset();
	bWmRise = WmRises();
	WmLoadFx(true);
	WmFx.Command(-1);
	WmFx.Command(0);
	WmStartTron();
	bWmBackdrop = WmMovie != nullptr;
	EventStartTheme();
	WmSetupWalkers(true);
	UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM tron %d for %d updates at update %d"), Entrants[Who].Tron, TronUpdates(WmTronLength()), Updates);
}

void UNMEntrance::EventWm2000Stage()
{
	// part 2, the stage walk
	WmPart = 2;
	WmTimer = 0;
	WmShowStage(true);
	bWmShotHeld = false;
	WmLook = 0;
	EventStartTheme();
	WmStanders.Reset();
	if (!bWmFxOnStage)
	{
		WmLoadFx(true);
	}
	WmFx.Command(-1);
	WmFx.Command(0);
	WmFx.SetMode(WmEmitterMode());
	bWmBackdrop = false;
	bWmRise = WmRises();
	WmSetupWalkers(true);
	const bool bRise = bWmRise;
	if (bRise)
	{
		WmRequest(1, 8, true);
	}
	else
	{
		if ((WmCamMask & 0x1F) == 0x1F)
		{
			WmCamMask = 0;   // WM2000 never needs it: four wrestlers at most
		}
		int32 R = FMath::RandRange(0, 4);
		while (WmCamMask & (1u << R))
		{
			R = FMath::RandRange(0, 4);
		}
		WmCamMask |= 1u << R;
		WmRequest(1, R + 3, true);
	}
	WmGate = bRise ? 1 : 0;
	UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM stage walk at update %d: %d walking%s"), Updates, WmWalkers.Num(), bRise ? TEXT(", rising") : TEXT(""));
}

void UNMEntrance::EventWm2000Ring()
{
	// part 3, the ring walk
	WmPart = 3;
	WmTimer = 0;
	WmShowStage(false);
	WmStopTron();
	bWmShotHeld = false;
	WmLook = 256;
	WmRingCam = -1;
	WmCounter = 0;
	{
		const UNMEntranceAsset* A = WmOwn(Who);
		WmPlan = WmTeam >= 0 && WmWalks ? (WmWalks->Teams[WmTeam].RingCameraPlan & 0xF) << 16 : A ? (A->WmRingCameraPlan & 0xF) << 4 : 0;
	}
	WmHold = 4;
	bWmBackdrop = false;
	bWmRise = false;
	WmLoadFx(false);
	WmFx.Command(-1);
	WmFx.Command(0);
	WmSetupWalkers(false);
	WmPlaceStanders();
	UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM ring walk at update %d: path %d, entry %d, %d standing"), Updates, WmWalkers.Num() ? WmWalkers[0].Path : -1,
		WmWalkers.Num() ? WmWalkers[0].EntryPath : -1, WmStanders.Num());
}

void UNMEntrance::WmEndPart()
{
	bPendingNext = true;
}

void UNMEntrance::WmStartTron()
{
	// the tron is drawn two ways: over the whole picture under the scene (the backdrop, every arena) and on the set's screen (only
	// Raw is War's and Sunday Night Heat's sets have one)
	WmStopTron();
	const int32 Tron = WmTeam >= 0 && WmWalks ? WmWalks->Teams[WmTeam].Tron : Entrants[Who].Tron;
	const UNMWm2kStageData* D = WmStage ? WmStage->Stage.Get() : nullptr;
	if (Tron <= 0 || !Camera)
	{
		return;
	}
	WmMovie = UNMMovie::Open(this, FString::Printf(TEXT("NM_Tron_WM2K_%02d"), Tron), true);
	if (!WmMovie)
	{
		UE_LOG(LogNMWm2kEntrance, Error, TEXT("NMENT WM no movie NM_Tron_WM2K_%02d"), Tron);
		return;
	}
	if (WmWalks && WmWalks->Sprite && WmWalks->TronBackdropLook)
	{
		WmBackdropMat = UMaterialInstanceDynamic::Create(WmWalks->TronBackdropLook, this);
		WmBackdropMat->SetTextureParameterValue(TEXT("Picture"), WmMovie->GetTexture());
		WmBackdrop = NMRevengeSprites::Make(Camera, WmWalks->Sprite, WmBackdropMat);
		// WM2000 draws the backdrop after the set and before the wrestlers: above the stage lights' sort priorities, behind the bodies
		// by depth (it sits at the far plane)
		WmBackdrop->SetTranslucentSortPriority(1000);
		WmBackdrop->SetVisibility(false);
	}
	else
	{
		UE_LOG(LogNMWm2kEntrance, Error, TEXT("NMENT WM no Titantron backdrop look in DA_WM_Walks (Scripts/prjaki_wm2k_stage_fx.py)"));
	}
	if (!D || D->Screen.Num() < 4 || !D->ScreenSprite || !D->ScreenLook)
	{
		UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM tron movie %s as the backdrop (the stage has no screen)"), *WmMovie->GetName());
		return;
	}
	WmScreenMat = UMaterialInstanceDynamic::Create(D->ScreenLook, this);
	WmScreenMat->SetTextureParameterValue(TEXT("Picture"), WmMovie->GetTexture());
	WmScreenMat->SetVectorParameterValue(TEXT("Part"), FLinearColor(0.f, 0.f, 1.f, 1.f));
	WmScreen = NMRevengeSprites::Make(Camera, D->ScreenSprite, WmScreenMat);
	UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM tron movie %s on the stage's screen"), *WmMovie->GetName());
}

void UNMEntrance::WmStopTron()
{
	if (WmScreen)
	{
		WmScreen->DestroyComponent();
		WmScreen = nullptr;
	}
	if (WmBackdrop)
	{
		WmBackdrop->DestroyComponent();
		WmBackdrop = nullptr;
	}
	bWmBackdrop = false;
	if (WmMovie)
	{
		WmMovie->Close();
		WmMovie = nullptr;
	}
}

void UNMEntrance::WmSetupWalkers(bool bStage)
{
	WmWalkers.Reset();
	const int32 Bodies[2] = { Who, WmPartner };
	const FNMWm2kTeamEntrance* T = WmTeam >= 0 && WmWalks ? &WmWalks->Teams[WmTeam] : nullptr;
	const bool bFloorOpens = WmStage && WmStage->Stage && WmStage->Stage->bRisingFloor;
	const UNMEntranceAsset* Lead = WmOwn(Who);
	// a leader WM2000 has no record of walks at his own clip's pace
	float ForeignSpeed = 0.f;
	if (WmForeign(Who))
	{
		WmForeignClip(Who, EWmAnim::Walk, &ForeignSpeed);
	}
	for (int32 K = 0; K < 2; ++K)
	{
		if (Bodies[K] < 0 || !Wrestlers.IsValidIndex(Bodies[K]))
		{
			continue;
		}
		FWmWalker& W = WmWalkers.AddDefaulted_GetRef();
		W.Body = Bodies[K];
		W.Own = WmOwn(W.Body);
		W.Speed = ForeignSpeed > 0.f ? FMath::RoundToInt(ForeignSpeed) : Lead ? Lead->WmWalkSpeed : 4;
		W.bStageMode = bStage;
		if (bStage)
		{
			// func_800F9C34
			if (T)
			{
				W.Path = T->bRisingCamera && bFloorOpens ? (K == 0 ? 9 : 10) : (K == 0 ? T->StagePaths.X : T->StagePaths.Y);
			}
			else if (WmPartner >= 0)
			{
				W.Path = bWmRise ? (K == 0 ? 9 : 10) : K;
			}
			else
			{
				W.Path = bWmRise ? 2 : 0;
			}
		}
		else if (!T && K == 1)
		{
			W.Path = 16;
			W.EntryPath = 37;
			W.bRun = false;
			W.bStaysOut = true;
			W.bPosing = true;
		}
		else
		{
			W.Path = T ? (K == 0 ? T->RingWalkPaths.X : T->RingWalkPaths.Y) : W.Own ? W.Own->WmRingWalkPath : 11;
			W.EntryPath = T ? (K == 0 ? T->RingEntryPaths.X : T->RingEntryPaths.Y) : W.Own ? W.Own->WmRingEntryPath : 29;
			W.bRun = T ? (K == 0 ? T->bFirstRuns : T->bSecondRuns) : W.Own && W.Own->bWmRuns;
			W.bStaysOut = K == 1 && T && T->bSecondStaysOut;
			W.bPosing = W.bStaysOut;
		}
		Entrants[W.Body].bShown = true;
		Wrestlers[W.Body]->SetActorHiddenInGame(false);
		WmPlay(W, bStage ? EWmAnim::Stand : (W.bRun ? EWmAnim::Run : EWmAnim::Walk), 0);
		WmPathStep(W);
		W.From = W.To = WmWalkerPlace(W);
		Wrestlers[W.Body]->SetActorTransform(W.To);
		RefreshEntrancePose(W.Body);
	}
	WmProgress = 0;
}

UAnimMontage* UNMEntrance::WmClip(const FWmWalker& W, EWmAnim Anim) const
{
	// func_800F5190
	const UNMEntranceAsset* A = W.Own;
	if (WmForeign(W.Body))
	{
		if (UAnimMontage* Own = WmForeignClip(W.Body, Anim))
		{
			return Own;
		}
	}
	switch (Anim)
	{
	case EWmAnim::Stand: return A && A->WmStand ? A->WmStand.Get() : WmWalks ? WmWalks->Stand.Get() : nullptr;
	case EWmAnim::Walk: return A && A->WmWalk ? A->WmWalk.Get() : WmWalks ? WmWalks->Walk.Get() : nullptr;
	case EWmAnim::Run: return WmWalks ? WmWalks->Run.Get() : nullptr;
	case EWmAnim::StagePose: return A ? A->WmStagePose.Get() : nullptr;
	case EWmAnim::StagePoseAfter: return A ? A->WmStagePoseAfter.Get() : nullptr;
	case EWmAnim::RingPose: return A ? A->WmRingPose.Get() : nullptr;
	case EWmAnim::RingPose2: return A ? A->WmRingPose2.Get() : nullptr;
	case EWmAnim::RingPoseAfter: return A ? A->WmRingPoseAfter.Get() : nullptr;
	case EWmAnim::Climb: return A ? A->WmClimb.Get() : nullptr;
	case EWmAnim::ClimbAfter: return A ? A->WmClimbAfter.Get() : nullptr;
	case EWmAnim::ApronClimb: return WmWalks ? WmWalks->ApronClimb.Get() : nullptr;
	case EWmAnim::Ropes: return WmWalks ? WmWalks->Ropes.Get() : nullptr;
	case EWmAnim::StepIn: return WmWalks ? WmWalks->StepIn.Get() : nullptr;
	case EWmAnim::SlideIn: return WmWalks ? WmWalks->SlideIn.Get() : nullptr;
	default: return nullptr;
	}
}

bool UNMEntrance::WmForeign(int32 Body) const
{
	return Wrestlers.IsValidIndex(Body) && Wrestlers[Body] && Wrestlers[Body]->GetRow().WalkoutStyle != ENMWalkoutStyle::WM2000;
}

UAnimMontage* UNMEntrance::WmForeignClip(int32 Body, EWmAnim Anim, float* OutSpeed) const
{
	// A wrestler WM2000 has no record of walks in DA_Entrance_Standard. His walk is his own game's, at his own pace, and his ring
	// pose in the ring's middle is his stick taunt (a corner pose may climb a turnbuckle, which the middle of the ring hasn't).
	// Everything else (stand, climbs, ropes) is WM2000's, everyone's
	if (!Wrestlers.IsValidIndex(Body) || !Wrestlers[Body] || (Anim != EWmAnim::Walk && Anim != EWmAnim::RingPose))
	{
		return nullptr;
	}
	UAnimMontage* Walk = nullptr, * Idle = nullptr, * Pose = nullptr, * Taunt = nullptr;
	float Speed = 0.f;
	int32 Tron = 0, Theme = 0;
	bool bVPW2 = false;
	Wrestlers[Body]->GetEntranceData(Walk, Idle, Pose, Taunt, Speed, Tron, Theme, bVPW2);
	if (OutSpeed)
	{
		*OutSpeed = Walk ? Speed : 0.f;
	}
	return Anim == EWmAnim::Walk ? Walk : Taunt;
}

void UNMEntrance::RefreshEntrancePose(int32 Body)
{
	if (!Wrestlers.IsValidIndex(Body) || !Wrestlers[Body])
	{
		return;
	}
	if (USkeletalMeshComponent* Mesh = Wrestlers[Body]->GetBodyMesh())
	{
		Mesh->TickAnimation(0.f, false);
		Mesh->RefreshBoneTransforms();
	}
}

void UNMEntrance::WmPlay(FWmWalker& W, EWmAnim Anim, int32 Blend)
{
	if (W.Anim == Anim || !Entrants.IsValidIndex(W.Body))
	{
		return;
	}
	W.Anim = Anim;
	W.ClipUpdates = 0;
	UAnimMontage* Clip = WmClip(W, Anim);
	FEntrant& E = Entrants[W.Body];
	// a clip he has none of counts as ended at once, as a length-0 file does in WM2000; meanwhile he shows his stand
	W.bNoClip = Clip == nullptr;
	if (!Clip && Anim != EWmAnim::Stand)
	{
		Clip = WmClip(W, EWmAnim::Stand);
	}
	const bool bLoop = W.bNoClip || Anim == EWmAnim::Stand || Anim == EWmAnim::Walk || Anim == EWmAnim::Run;
	if (Clip)
	{
		EntrantAnims.AddUnique(Clip);
		Play(E, Clip, bLoop, Blend);
		E.Rate = 1.f;
		E.bSounds = !bLoop;
	}
	else
	{
		E.Anim = nullptr;
	}
	if (W.bCarry)
	{
		// the clip starts from the pose the last one left him in, at his new place, in this frame already
		if (Clip)
		{
			Wrestlers[W.Body]->CarryEntrancePose(W.Carry);
		}
		W.bCarry = false;
		RefreshEntrancePose(W.Body);
	}
	if (bLog)
	{
		UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM %s plays %s (%d) at update %d, progress %d"), *Wrestlers[W.Body]->GetDisplayName(), *GetNameSafe(Clip), int32(Anim), Updates, W.Progress);
	}
}

bool UNMEntrance::WmAnimEnded(const FWmWalker& W) const
{
	if (!Entrants.IsValidIndex(W.Body))
	{
		return true;
	}
	const FEntrant& E = Entrants[W.Body];
	return W.bNoClip || !E.Anim || (!E.bLoop && float(W.ClipUpdates) >= WmFrames(E.Anim));
}

void UNMEntrance::WmPlaceFromBody(FWmWalker& W)
{
	// func_800F50CC: the walker takes the place his clip left him at, the next clip blends from that pose
	if (!Wrestlers.IsValidIndex(W.Body))
	{
		return;
	}
	ANMWrestler* Body = Wrestlers[W.Body];
	const FTransform Before = Body->GetActorTransform();
	const FVector Local = WmFrame().InverseTransformPosition(Body->GetEntrancePelvis());
	if (bLog)
	{
		const USkeletalMeshComponent* Skel = Body->FindComponentByClass<USkeletalMeshComponent>();
		const FVector Root = Skel ? WmFrame().InverseTransformPosition(Skel->GetBoneLocation(TEXT("root"))) : FVector::ZeroVector;
		UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM %s placed from his clip at update %d: walker %.1f %.1f -> pelvis %.1f %.1f (root %.1f %.1f)"), *Body->GetDisplayName(), Updates,
			W.X, W.Z, -Local.X, Local.Y, -Root.X, Root.Y);
	}
	// -NMWmRootPlace: the clip's root instead (the clips keep their root still, so the walker stays)
	static const bool bRootPlace = FParse::Param(FCommandLine::Get(), TEXT("NMWmRootPlace"));
	if (bRootPlace)
	{
		const USkeletalMeshComponent* Skel = Body->FindComponentByClass<USkeletalMeshComponent>();
		const FVector Root = Skel ? WmFrame().InverseTransformPosition(Skel->GetBoneLocation(TEXT("root"))) : FVector(-W.X, W.Z, 0.f);
		W.X = -Root.X;
		W.Z = Root.Y;
	}
	else
	{
		W.X = -Local.X;
		W.Z = Local.Y;
	}
	W.From = W.To = WmWalkerPlace(W);
	Body->SetActorTransform(W.To);
	W.Carry = Before;
	W.bCarry = true;
}

int32 UNMEntrance::WmPathStep(FWmWalker& W)
{
	// func_8012BFC0: one update on his path. Returns how far he went
	if (!WmWalks || !WmWalks->Paths.IsValidIndex(W.Path) || WmWalks->Paths[W.Path].Points.Num() == 0)
	{
		return 0;
	}
	const TArray<FNMWm2kPathPoint>& Pts = WmWalks->Paths[W.Path].Points;
	const int32 Speed = W.Anim == EWmAnim::Run ? WmRunSpeed : W.Speed;
	if (W.Point == 0)
	{
		W.X = float(Pts[0].X);
		W.Z = float(Pts[0].Z);
		W.Y = Pts[0].bBelow ? float(WmBelow) : 0.f;
		W.Facing = Pts[0].Facing & 0xF00;
		W.Point = 1;
		if (Pts.IsValidIndex(1))
		{
			const int32 Dir = WmAngle(int32(float(Pts[1].X) - W.X), int32(float(Pts[1].Z) - W.Z));
			W.Facing = Dir >= 0 ? Dir : W.Facing;
		}
		return 0;
	}
	if (!Pts.IsValidIndex(W.Point))
	{
		return 0;
	}
	const FNMWm2kPathPoint& Pt = Pts[W.Point];
	const int32 Fp = Pt.Code * 4;
	if (W.Progress < Fp && W.Progress >= Fp - 3)
	{
		return 0;
	}
	const float TargetY = Pt.bBelow ? float(WmBelow) : 0.f;
	if (W.bStageMode && TargetY != W.Y)
	{
		W.Y += FMath::Clamp(TargetY - W.Y, -4.f, 4.f);
		return 0;
	}
	const int32 Dx = int32(float(Pt.X) - W.X), Dz = int32(float(Pt.Z) - W.Z);
	const int32 Dir = WmAngle(Dx, Dz);
	int32 Moved = 0, Heading = W.Facing;
	bool bArrived = false;
	if (Dir < 0)
	{
		bArrived = true;
	}
	else
	{
		W.Facing = WmTurn(W.Facing, Dir, 0x40);
		Moved = int32(FMath::Sqrt(float(Dx * Dx + Dz * Dz)));
		bArrived = Moved < Speed;
		Moved = FMath::Min(Moved, Speed);
		const int32 Sum = Dir + W.Facing;
		Heading = (Sum + (Sum < 0 ? 1 : 0)) / 2;
	}
	const float H = FMath::DegreesToRadians(float(Heading) * 360.f / 4096.f);
	W.X += float(Moved) * FMath::Sin(H);
	W.Z += float(Moved) * FMath::Cos(H);
	if (bArrived)
	{
		if (Pt.bTurnFirst)
		{
			const int32 Target = Pt.Facing & 0xF00;
			W.Facing = WmTurn(W.Facing, Target, 0x80);
			bArrived = W.Facing == Target;
		}
		if (bArrived)
		{
			if (W.Progress >= Fp)
			{
				++W.Point;
			}
			else if (W.Progress < Fp - 3)
			{
				W.Progress = Fp - 3;
			}
		}
	}
	return Moved;
}

void UNMEntrance::WmStageScript(FWmWalker& W)
{
	const bool bMine = W.Progress == WmProgress;
	switch (W.Progress)
	{
	case 0: case 1: case 2: case 7:
		WmPlay(W, EWmAnim::Stand);
		break;
	case 3: case 4: case 8:
		if (bMine)
		{
			WmPlay(W, EWmAnim::Walk);
		}
		break;
	case 5:
		if (WmOwn(Who) && WmOwn(Who)->bWmPosesOnStage)
		{
			WmPlay(W, EWmAnim::Stand);
		}
		break;
	case 6:
		if (!bMine)
		{
			WmPlay(W, EWmAnim::Stand);
		}
		else if (W.Anim != EWmAnim::StagePose && W.Anim != EWmAnim::StagePoseAfter)
		{
			WmPlay(W, EWmAnim::StagePose);
		}
		else if (W.Anim == EWmAnim::StagePose && WmAnimEnded(W))
		{
			WmPlaceFromBody(W);
			WmPlay(W, EWmAnim::StagePoseAfter);
			++W.Progress;
		}
		break;
	default:
		break;
	}
}

void UNMEntrance::WmRingScript(int32 I)
{
	// func_8012D4A8
	FWmWalker& W = WmWalkers[I];
	if (W.bStander)
	{
		return;
	}
	const bool bPartner = WmPartnerArrived(I);
	const TArray<FNMWm2kPathPoint>* Pts = WmWalks && WmWalks->Paths.IsValidIndex(W.Path) ? &WmWalks->Paths[W.Path].Points : nullptr;
	const auto PointFlagPose = [&](int32 K) { return Pts && Pts->IsValidIndex(K) && (*Pts)[K].bPose; };
	const bool bHasPose2 = W.Own && W.Own->WmRingPose2;
	switch (W.Progress)
	{
	case 1:
	case 5:
		if (PointFlagPose(W.Point))
		{
			if (W.Anim == EWmAnim::RingPose2)
			{
				if (WmAnimEnded(W))
				{
					W.bPoseDone = true;
					W.Progress += 3;
				}
			}
			else if (W.Anim == EWmAnim::RingPose)
			{
				if (WmAnimEnded(W))
				{
					if (bHasPose2)
					{
						WmPlay(W, EWmAnim::RingPose2);
					}
					else
					{
						W.Progress += 3;
						W.bPoseDone = true;
					}
				}
			}
			else
			{
				W.bPosing = true;
				WmPlay(W, bPartner ? EWmAnim::RingPose : EWmAnim::Stand);
			}
		}
		else
		{
			W.Progress += 3;
		}
		break;
	case 9:
		if (W.bStaysOut)
		{
			WmPlay(W, EWmAnim::Stand);
			W.bPosing = W.bPoseDone = true;
			W.Progress = 15;
		}
		else if (W.bRun)
		{
			WmPlay(W, EWmAnim::SlideIn);
			W.Progress += 2;
		}
		else if (W.Anim != EWmAnim::ApronClimb)
		{
			WmPlay(W, EWmAnim::ApronClimb);
		}
		else if (WmAnimEnded(W))
		{
			// no placement here: the ropes clip plays from the same base, on the floor
			WmPlay(W, EWmAnim::Ropes);
			++W.Progress;
		}
		break;
	case 10:
		if (W.Anim == EWmAnim::StepIn && Entrants.IsValidIndex(W.Body) && W.ClipUpdates >= 10)
		{
			Entrants[W.Body].Frame = WmFrames(Entrants[W.Body].Anim) - 1.f;
			W.ClipUpdates = MAX_int32 / 2;
		}
		if (!WmAnimEnded(W))
		{
			break;
		}
		if (W.Anim == EWmAnim::Ropes)
		{
			W.bOnRing = true;
			WmPlaceFromBody(W);
			WmPlay(W, EWmAnim::StepIn);
			break;
		}
		if (W.Anim == EWmAnim::RingPose)
		{
			WmPlay(W, EWmAnim::Climb);
		}
		else if (WmWalks && WmWalks->Paths.IsValidIndex(W.EntryPath) && WmWalks->Paths[W.EntryPath].Points.Num() > 0 && WmWalks->Paths[W.EntryPath].Points[0].bPose)
		{
			W.bPosing = true;
			if (bPartner)
			{
				WmPlay(W, EWmAnim::RingPose);
			}
		}
		else
		{
			WmPlay(W, EWmAnim::Climb);
		}
		++W.Progress;
		break;
	case 11:
		if (W.Anim == EWmAnim::StepIn)
		{
			if (bPartner)
			{
				WmPlay(W, EWmAnim::RingPose);
			}
			break;
		}
		if (!WmAnimEnded(W))
		{
			break;
		}
		if (W.Anim == EWmAnim::RingPose2)
		{
			W.bPoseDone = true;
			WmPlay(W, EWmAnim::Climb);
		}
		else if (W.Anim == EWmAnim::RingPose)
		{
			if (bHasPose2)
			{
				WmPlay(W, EWmAnim::RingPose2);
			}
			else
			{
				WmPlay(W, EWmAnim::Climb);
				W.bPoseDone = true;
			}
		}
		else
		{
			++W.Progress;
			W.bOnRing = false;
			W.bRingSquare = true;
			WmPlaceFromBody(W);
			W.Path = W.EntryPath;
			W.Point = 1;
			WmPlay(W, W.Anim == EWmAnim::Climb ? EWmAnim::ClimbAfter : EWmAnim::Stand);
		}
		break;
	case 13:
		if (bWmCurve)
		{
			break;
		}
		if (Pts && Pts->IsValidIndex(W.Point + 1) && (*Pts)[W.Point + 1].Code == 7)
		{
			W.Progress = 15;
			WmPlay(W, EWmAnim::Stand);
		}
		else
		{
			W.bPosing = true;
			WmPlay(W, bPartner ? EWmAnim::RingPose : EWmAnim::Stand);
			++W.Progress;
		}
		break;
	case 14:
		if (W.Anim == EWmAnim::Stand)
		{
			if (bPartner)
			{
				WmPlay(W, EWmAnim::RingPose);
			}
			break;
		}
		if (!WmAnimEnded(W))
		{
			break;
		}
		if (W.Anim == EWmAnim::RingPose && bHasPose2)
		{
			WmPlay(W, EWmAnim::RingPose2);
			break;
		}
		if (PointFlagPose(W.Point + 1))
		{
			++W.Point;
			W.Progress = 12;
			WmPlay(W, EWmAnim::Walk);
		}
		else
		{
			W.bPoseDone = true;
			WmPlaceFromBody(W);
			WmPlay(W, EWmAnim::RingPoseAfter);
			++W.Progress;
		}
		break;
	case 15:
		if (W.Anim != EWmAnim::RingPoseAfter || WmAnimEnded(W))
		{
			WmPlay(W, EWmAnim::Stand);
		}
		break;
	default:
		WmPlay(W, W.bRun && W.Progress < 9 ? EWmAnim::Run : EWmAnim::Walk);
		break;
	}
	if (W.Progress == 12 || W.Progress < 9)
	{
		WmPathStep(W);
	}
}

void UNMEntrance::WmRequest(int32 From, int32 To, bool bReset)
{
	// func_800EE730 / func_800EE92C
	if (!bReset && bWmCurve)
	{
		return;
	}
	const FString Name = From == To ? FString::Printf(TEXT("WM_%d"), To) : FString::Printf(TEXT("WM_%d_%d"), From, To);
	const FString Path = FString::Printf(TEXT("%s/LS_Shot_%s"), *NMPaths::EntranceStyleFolder(TEXT("WM2000")), *Name);
	if (!FPackageName::DoesPackageExist(Path))
	{
		if (bLog)
		{
			UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM no camera %s (not in WM2000's table)"), *Name);
		}
		return;
	}
	PendingShot = *Name;
	bWmShotHeld = false;
	WmCamNode = To;
	bWmCurve = true;
	UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM camera %s at update %d"), *Name, Updates);
}

void UNMEntrance::WmStageDirector()
{
	const UNMEntranceAsset* A = WmOwn(Who);
	const bool bPose = A && A->bWmPosesOnStage;
	const auto SetAll = [this](int32 P) { for (FWmWalker& W : WmWalkers) { W.Progress = P; } };
	switch (WmProgress)
	{
	case 0:
		if (WmTimer >= 0xE0)
		{
			WmTimer = 0x40;
		}
		break;
	case 1:
		SetAll(4);
		break;
	case 4:
		if (WmTimer >= 0xF0)
		{
			WmTimer = 0xF0;
		}
		break;
	case 5:
		if (bPose)
		{
			SetAll(6);
		}
		else
		{
			SetAll(8);
			WmRequest(3, 12, true);
			WmTimer = 0x100;
		}
		break;
	case 6:
		WmTimer = FMath::Clamp(WmTimer, 0x100, 0x150);
		if (WmTimer == 0x100)
		{
			WmRequest(9, 10, true);
		}
		break;
	case 7:
		SetAll(8);
		for (FWmWalker& W : WmWalkers)
		{
			++W.Point;
		}
		WmRequest(3, 12, true);
		break;
	case 8:
		WmTimer = FMath::Max(WmTimer, 0x100);
		break;
	default:
		break;
	}
}

void UNMEntrance::WmRingDirector()
{
	const int32 P = WmProgress;
	const bool bTeam = WmTeam >= 0;
	const int32 Code = WmPlan;
	if (P >= 12)
	{
		if (Code == 0x10)
		{
			int32 C = WmRingCam < 12 ? 14 : WmRingCam;
			if (P >= 14)
			{
				C += (C & 1) ? 0 : 1;
			}
			else
			{
				C += (C & 1) ? 1 : 0;
			}
			if (C != WmRingCam)
			{
				WmRingCam = C;
				WmRequest(0, C + 4, false);
			}
		}
		else if (P >= 14)
		{
			if (WmRingCam != 14)
			{
				WmRingCam = 14;
				WmRequest(0, 17, false);
			}
		}
		else if (WmRingCam != 12)
		{
			WmRingCam = 12;
			WmRequest(16, 16, false);
		}
		return;
	}
	if (P >= 9)
	{
		if (P >= 10)
		{
			if (WmRingCam != 10)
			{
				WmRingCam = 10;
				const int32 To = Code == 0x70 || Code == 0x70000 ? 45 : Code == 0x20 ? 40 : Code == 0 || Code == 0x30 ? 43 : Code == 0x60000 || Code == 0xA0 ? 47 : -1;
				if (To > 0)
				{
					WmRequest(0, To, false);
				}
			}
		}
		else if (WmRingCam != 9)
		{
			WmRingCam = 9;
			const int32 To = Code == 0x80 ? 46 : Code == 0x20 ? 39 : Code == 0 || Code == 0x30 || Code == 0xA0 || Code == 0x60000 ? 42 : Code == 0x70 || Code == 0x70000 ? 44 : Code == 0x80000 ? 17 : -1;
			if (To > 0)
			{
				WmRequest(0, To, true);
			}
			else
			{
				WmRequest(48, 48, true);
			}
		}
		return;
	}
	if (P >= 4)
	{
		if (WmRingCam != 4)
		{
			WmRingCam = 4;
			const int32 Early = bTeam && WmWalks ? (WmWalks->Teams[WmTeam].WalkCameraPlan & 0xF) << 8 : Code;
			if (Early == 0x600 || Early == 0x70)
			{
				WmRequest(0, 51, true);
			}
			else if (Early == 0x800)
			{
				WmRequest(0, 41, true);
			}
			else
			{
				WmRequest(49, 49, true);
			}
		}
		return;
	}
	if (WmRingCam != 3)
	{
		WmRingCam = 3;
		WmRequest(0, bTeam ? 38 : 15, false);
	}
}

void UNMEntrance::WmLightProgram(ENMWm2kLighting Program)
{
	// func_800FAEC8
	const int32 T = WmTimer;
	FIntVector C(128, 128, 128);
	int32 Step = 16;
	bool bNow = false;
	const TArray<FNMLightProgram>& Programs = UNMWm2kStageFxData::Get().LightPrograms;
	if (const FNMLightStep* P = Programs.IsValidIndex(int32(Program)) ? Programs[int32(Program)].At(T) : nullptr)
	{
		C = FIntVector(P->Colour.R, P->Colour.G, P->Colour.B);
		Step = P->Ease;
		bNow = P->Ease == 0;
	}
	const int32 Want[3] = { C.X, C.Y, C.Z };
	for (int32 I = 0; I < 3; ++I)
	{
		if (bNow)
		{
			WmScene[I] = Want[I];
		}
		else
		{
			const int32 Target = Want[I] - 1;
			WmScene[I] = WmScene[I] < Target ? FMath::Min(WmScene[I] + Step, Target) : FMath::Max(WmScene[I] - Step, Target);
		}
	}
}

void UNMEntrance::WmSceneColour()
{
	// the scene colour (128 neutral) lights the set and the wrestlers: the entrance's tint (M_NM_StageTint over the view)
	if (TintMat && Camera)
	{
		Camera->GetCameraComponent()->PostProcessSettings.AddBlendable(TintMat, 1.f);
		TintMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(WmScene[0] / 255.f, WmScene[1] / 255.f, WmScene[2] / 255.f, 1.f));
	}
}

void UNMEntrance::WmRingShowStep()
{
	const UNMEntranceAsset* A = WmOwn(Who);
	const ENMWm2kRingShow Show = A ? A->WmRingShow : ENMWm2kRingShow::None;
	const int32 P = WmProgress;
	bool bDim = false;
	const auto Lights = [this](int32 Cmd)
	{
		const bool bNew = Cmd != 0 || !WmFx.IsIdle();
		WmFx.Command(Cmd);
		UE_CLOG(bNew, LogNMWm2kEntrance, Log, TEXT("NMENT WM ring lights %d at update %d (counter %d)"), Cmd, Updates, WmCounter);
	};
	switch (Show)
	{
	case ENMWm2kRingShow::Flashes:
		if (P != 14)
		{
			WmCounter = 0;
		}
		else
		{
			if ((WmCounter & 3) == 0 && (FMath::Rand() & 3) == 0)
			{
				for (int32 I = 0; I < 3; ++I)
				{
					WmScene[I] = FMath::Clamp(WmScene[I] + 32, 0, 255);
				}
			}
			++WmCounter;
		}
		break;
	case ENMWm2kRingShow::Sparks:
		if (P == 9)
		{
			UE_CLOG(WmFx.GetMode() != 3, LogNMWm2kEntrance, Log, TEXT("NMENT WM ring emitter on at update %d"), Updates);
			WmFx.SetMode(3);
		}
		else if (P < 11)
		{
			WmCounter = 0;
		}
		else
		{
			if (WmCounter >= 150)
			{
				UE_CLOG(WmFx.GetMode() != 0, LogNMWm2kEntrance, Log, TEXT("NMENT WM ring emitter off at update %d"), Updates);
				WmFx.SetMode(0);
			}
			bDim = WmCounter >= 180;
			++WmCounter;
		}
		break;
	case ENMWm2kRingShow::Volley:
		if (P < 14)
		{
			WmCounter = 0;
		}
		else
		{
			const int32 Cmd = WmCounter == 0x3F ? 7 : WmCounter == 0x52 ? 8 : WmCounter == 0x65 ? 9 : WmCounter == 0x7B ? 7 : 0;
			if (Cmd)
			{
				Lights(Cmd);
			}
			bDim = WmCounter >= 0x97;
			++WmCounter;
		}
		break;
	case ENMWm2kRingShow::LatePyro:
		if (P < 14)
		{
			WmCounter = 0;
		}
		else
		{
			if (WmCounter == 0xE6)
			{
				Lights(1);
			}
			bDim = WmCounter >= 0xFB;
			++WmCounter;
		}
		break;
	case ENMWm2kRingShow::Burst:
		if (P == 14)
		{
			if (WmCounter == 0xD0)
			{
				Lights(10);
			}
			++WmCounter;
		}
		else if (P >= 15)
		{
			Lights(0);
			bDim = true;
		}
		break;
	default:
		break;
	}
	if (bDim)
	{
		for (int32 I = 0; I < 3; ++I)
		{
			const int32 Target = 0x7F;
			WmScene[I] = WmScene[I] < Target ? FMath::Min(WmScene[I] + 8, Target) : FMath::Max(WmScene[I] - 8, Target);
		}
	}
	else
	{
		WmLightProgram(WmRingLighting());
	}
}

void UNMEntrance::WmGateStep()
{
	const UNMWm2kStageData* D = WmStage ? WmStage->Stage.Get() : nullptr;
	if (!D || D->Gate.Num() == 0)
	{
		return;
	}
	if (WmProgress >= 5)
	{
		WmGate = FMath::Min(WmGate + 1, 0x80);
	}
	else if (WmTimer >= 8 && WmGate < 0x40)
	{
		++WmGate;
	}
	const int32 S3 = (WmGate & 0x40) ? 0x40 - (WmGate & 0x3F) : (WmGate & 0x3F);
	const float Angle = ((WmGate >> 7) & 3) == 0 ? float(S3) * D->GateSwing / 64.f : 0.f;
	for (const TWeakObjectPtr<AActor>& A : SetActors)
	{
		const AStaticMeshActor* Mesh = Cast<AStaticMeshActor>(A.Get());
		if (!Mesh || !Mesh->GetStaticMeshComponent() || !Mesh->GetStaticMeshComponent()->GetStaticMesh())
		{
			continue;
		}
		const FName MeshName = Mesh->GetStaticMeshComponent()->GetStaticMesh()->GetFName();
		for (const FNMWm2kGateDoor& Door : D->Gate)
		{
			if (Door.Mesh != MeshName)
			{
				continue;
			}
			if (!WmGateRest.Contains(MeshName))
			{
				WmGateRest.Add(MeshName, Mesh->GetActorTransform());
			}
			// the set's (x, y, z) is the mesh's (X, Z, Y); NM's turn goes the other way to UE's yaw
			const FTransform& Rest = WmGateRest[MeshName];
			const FVector Pivot(Door.Hinge.X, Door.Hinge.Z, Door.Hinge.Y);
			const float Yaw = Door.bOtherWay ? -Angle : Angle;
			const FTransform Turn = FTransform(-Pivot) * FTransform(FRotator(0.f, Yaw, 0.f)) * FTransform(Pivot);
			A->SetActorTransform(Turn * Rest);
		}
	}
}

void UNMEntrance::WmLoadFx(bool bStage)
{
	WmQuads.Reset();
	WmPrevQuads.Reset();
	bWmFxOnStage = bStage;
	const UNMWm2kStageData* D = bStage && WmStage ? WmStage->Stage.Get() : nullptr;
	if (!WmWalks || (bStage && !D))
	{
		WmFx.Unload();
		return;
	}
	if (!WmWalks->Sprite || WmWalks->LightLooks.Num() < 10 || !WmWalks->PuffLook)
	{
		UE_LOG(LogNMWm2kEntrance, Error, TEXT("NMENT WM no stage effect looks in DA_WM_Walks (Scripts/prjaki_wm2k_stage_fx.py)"));
	}
	const UNMWm2kStageData* Root = D ? D : GetDefault<UNMWm2kStageData>();
	const FQuat Frame = bStage ? WmStage->GetActorQuat() : RingPlace.GetRotation();
	WmFx.Load(D ? D->Lights : WmWalks->RingLights, D ? D->Emitter : WmWalks->RingEmitter, WmWalks, Root->RowX, Root->RowY, Root->RowZ, Frame,
		bStage ? WmEmitterMode() : 0);
	UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM fx %s: %d lights, emitter mode %d, %d puffs warmed up"), bStage ? TEXT("stage") : TEXT("ring rig"),
		D ? D->Lights.Num() : WmWalks->RingLights.Num(), WmFx.GetMode(), WmFx.PuffCount());
}

void UNMEntrance::WmStepFx()
{
	if (!WmFx.IsLoaded())
	{
		return;
	}
	Swap(WmPrevQuads, WmQuads);
	int32 Sound = -1;
	WmFx.Step(WmQuads, WmScene, Sound);
	USoundBase* S = !WmWalks ? nullptr : Sound == 32 ? WmWalks->FlameSound.Get() : Sound == 33 ? WmWalks->FountainSound.Get() : Sound == 34 ? WmWalks->LaunchSound.Get() : nullptr;
	if (S)
	{
		UGameplayStatics::PlaySound2D(GM, S);
	}
	if (bLog && (Sound >= 0 || Updates % 10 == 0))
	{
		UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM fx u%d part %d timer %d: %d lit, %d puffs, %d quads, mode %d, scene %d %d %d%s"), Updates, WmPart, WmTimer,
			WmFx.LitCount(), WmFx.PuffCount(), WmQuads.Num(), WmFx.GetMode(), WmScene[0], WmScene[1], WmScene[2],
			Sound >= 0 ? *FString::Printf(TEXT(", sound %d"), Sound) : TEXT(""));
	}
}

void UNMEntrance::WmPresentFx(float Alpha)
{
	// blended between the last two updates; the puffs turned to the camera's plane on every rendered frame
	UNiagaraSystem* Sys = WmWalks ? WmWalks->Sprite.Get() : nullptr;
	if (!WmFx.IsLoaded() || !Sys || !Camera)
	{
		for (UNiagaraComponent* C : WmSprites)
		{
			if (C && C->IsVisible())
			{
				C->SetVisibility(false);
			}
		}
		return;
	}
	const FTransform Frame = WmFrame();
	const UCameraComponent* View = Camera->GetCameraComponent();
	const FVector Facing = -View->GetForwardVector(), ViewUp = View->GetUpVector();
	TArray<FNMRevengeQuad> Quads = WmQuads;
	for (FNMRevengeQuad& Q : Quads)
	{
		if (Q.bFaceCamera)
		{
			Q.Normal = Facing;
			Q.Up = ViewUp;
		}
	}
	NMRevengeSprites::Present(Camera, Sys, Quads, WmSprites, WmSpriteLooks,
		[&Frame](const FVector& P) { return Frame.TransformPosition(FVector(P.X, P.Z, P.Y)); }, Frame.GetScale3D().X,
		Frame.GetRotation().RotateVector(FVector(0.f, -1.f, 0.f)), Frame.GetRotation().RotateVector(FVector(0.f, 0.f, 1.f)), &WmPrevQuads, Alpha);
}

void UNMEntrance::WmStopFx()
{
	WmFx.Unload();
	WmQuads.Reset();
	WmPrevQuads.Reset();
	bWmFxOnStage = false;
	for (UNiagaraComponent* C : WmSprites)
	{
		if (C)
		{
			C->DestroyComponent();
		}
	}
	WmSprites.Reset();
	WmSpriteLooks.Reset();
	WmStanders.Reset();
}

void UNMEntrance::WmPlaceStanders()
{
	// func_8012E0E4
	WmStanders.Reset();
	if (!WmWalks || !GM)
	{
		return;
	}
	int32 NumWrestlers = 0;
	for (const FEntrant& E : Entrants)
	{
		NumWrestlers += E.SecondOf < 0 ? 1 : 0;
	}
	const int32 First = WmPartner >= 0 ? 2 : 1;
	for (int32 K = 0; K < Who && K <= 3 - First && Entrants.IsValidIndex(K); ++K)
	{
		if (Entrants[K].SecondOf >= 0 || K == WmPartner || !Wrestlers.IsValidIndex(K))
		{
			continue;
		}
		const int32 Code = K == 4 ? 10 : GM->MatchRules.IsTag() ? K + 2 : GM->MatchRules.IsThreeWay() || NumWrestlers > 2 ? K + 6 : K;
		if (!WmWalks->StandSpots.IsValidIndex(Code))
		{
			UE_LOG(LogNMWm2kEntrance, Error, TEXT("NMENT WM no stand spot %d in DA_WM_Walks (Scripts/prjaki_entrances.py, PRJAKI_ENTR_ONLY=WM2000)"), Code);
			continue;
		}
		const FNMWm2kStandSpot& S = WmWalks->StandSpots[Code];
		FWmWalker& W = WmStanders.AddDefaulted_GetRef();
		W.Body = K;
		W.Own = WmOwn(K);
		W.bStander = true;
		W.Progress = 15;
		W.X = float(S.X);
		W.Z = float(S.Z);
		W.bOnRing = FMath::Abs(S.X) < 300 && FMath::Abs(S.Z) < 300;
		W.Facing = S.Facing & 0xFFF;
		Entrants[K].bShown = true;
		Wrestlers[K]->SetActorHiddenInGame(false);
		WmPlay(W, EWmAnim::Stand, 0);
		W.From = W.To = WmWalkerPlace(W);
		Wrestlers[K]->SetActorTransform(W.To);
		RefreshEntrancePose(K);
		UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM %s stands at spot %d (%d, %d) facing %d"), *Wrestlers[K]->GetDisplayName(), Code, S.X, S.Z, W.Facing);
	}
}

void UNMEntrance::StepWm2k()
{
	++WmTimer;
	bWmCurve = !PendingShot.IsNone() || (ShotSeq.Active() && ShotSeq.Length > 1 && ShotSeq.Time < double(ShotSeq.Length - 1) && !bWmShotHeld);
	for (FWmWalker& W : WmWalkers)
	{
		W.From = W.To;
		++W.ClipUpdates;
	}
	{
		int32 P = 15;
		bool bAny = false;
		for (const FWmWalker& W : WmWalkers)
		{
			if (!W.bStander)
			{
				P = FMath::Min(P, W.Progress);
				bAny = true;
			}
		}
		WmProgress = bAny ? P : 0;
	}
	switch (WmPart)
	{
	case 1:
	{
		for (FWmWalker& W : WmWalkers)
		{
			WmStageScript(W);   // he stands at his path's first point the whole tron, so a rise waits for the stage walk
		}
		for (int32 I = 0; I < 3; ++I)
		{
			WmScene[I] = 0;
		}
		WmLook = FMath::Min(256, WmLook + 1);
		if (WmTimer >= TronUpdates(WmTronLength()))
		{
			WmEndPart();
		}
		break;
	}
	case 2:
	{
		WmStageDirector();
		for (FWmWalker& W : WmWalkers)
		{
			WmPathStep(W);
			WmStageScript(W);
		}
		// func_800FB2B0
		{
			int32 Cmd[2] = { -2, -2 };
			switch (WmStageEvent())
			{
			case ENMWm2kStageEvent::LightsAt40: Cmd[0] = WmTimer == 40 ? 1 : -2; break;
			case ENMWm2kStageEvent::LightsEvery45: Cmd[0] = WmTimer % 45 == 0 ? 2 : -2; break;
			case ENMWm2kStageEvent::Rise:
				if (bWmRise)
				{
					Cmd[0] = WmTimer == 16 ? 3 : -2;
					Cmd[1] = WmProgress == 1 ? 4 : -2;
				}
				if (WmProgress == 1) { WmGate = 0; }
				break;
			default: break;
			}
			for (const int32 C : Cmd)
			{
				if (C != -2)
				{
					WmFx.Command(C);
					UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM stage lights %d at update %d (timer %d, progress %d)"), C, Updates, WmTimer, WmProgress);
				}
			}
		}
		bWmBackdrop = WmMovie && WmTronPulse() && WmTimer >= 17 && (WmTimer & 0x18) == 0 && WmProgress < 4;
		WmLightProgram(WmStageLighting());
		WmGateStep();
		WmLook = FMath::Min(256, WmLook + 1);
		if (WmEndLeft == 0 && WmTimer >= 0x160)
		{
			WmEndLeft = 18;
			EventFade(FLinearColor::Black, 0.f, 1.f, 16);
		}
		break;
	}
	case 3:
	{
		if (WmHold > 0)
		{
			if (--WmHold == 0)
			{
				WmTimer = 0;
			}
			break;
		}
		WmRingDirector();
		WmRingShowStep();
		for (int32 I = 0; I < WmWalkers.Num(); ++I)
		{
			WmRingScript(I);
		}
		bool bDone = WmWalkers.Num() > 0;
		for (const FWmWalker& W : WmWalkers)
		{
			bDone &= W.bPoseDone;
		}
		if (WmEndLeft == 0 && bDone)
		{
			WmEndLeft = 18;
			EventFade(FLinearColor::Black, 0.f, 1.f, 16);
		}
		break;
	}
	default:
		break;
	}
	WmStepFx();
	WmSceneColour();
	if (WmEndLeft > 0 && --WmEndLeft == 0)
	{
		WmEndPart();
	}
	for (FWmWalker& W : WmWalkers)
	{
		W.To = WmWalkerPlace(W);
	}
	if (bLog && Updates % 10 == 0 && WmWalkers.Num() > 0)
	{
		const FWmWalker& W = WmWalkers[0];
		UE_LOG(LogNMWm2kEntrance, Log, TEXT("NMENT WM u%d part %d timer %d walker 0 at %.1f %.1f %.1f facing %d point %d progress %d anim %d"), Updates, WmPart, WmTimer,
			W.X, W.Y, W.Z, W.Facing, W.Point, W.Progress, int32(W.Anim));
	}
}

bool UNMEntrance::StepWm2kSkip(bool bStart, bool bSkip)
{
	if (WmSkipLeft == 0 && (bStart || bSkip))
	{
		WmSkipButton = bStart ? 2 : 1;
		WmSkipLeft = 16;
		EventFade(FLinearColor::Black, FadeLength > 0 ? FMath::Lerp(FadeFrom, FadeTo, FMath::Clamp(float(FadeUpdates) / FadeLength, 0.f, 1.f)) : 0.f, 1.f, 16);
	}
	if (WmSkipLeft > 0 && --WmSkipLeft == 0)
	{
		if (WmSkipButton == 2)
		{
			Finish();
		}
		else if (WmPart == 0)
		{
			SkipToNextWrestler();
		}
		else
		{
			BeginStep(StepIndex + 1);
		}
		return true;
	}
	return false;
}

FVector UNMEntrance::WmFollowPoint() const
{
	const auto At = [this](int32 K) -> FVector
	{
		if (!WmWalkers.IsValidIndex(K) || !Wrestlers.IsValidIndex(WmWalkers[K].Body))
		{
			return FVector::ZeroVector;
		}
		return Wrestlers[WmWalkers[K].Body]->GetEntrancePelvis() + WmFrame().GetRotation().RotateVector(FVector(0.f, 0.f, 50.f));
	};
	return WmWalkers.Num() > 1 && WmTeam >= 0 ? (At(0) + At(1)) * 0.5f : At(0);
}

void UNMEntrance::StepWm2kAim()
{
	// func_800EEAD8
	if (!Camera)
	{
		return;
	}
	const FVector Eye = Camera->GetActorLocation();
	const FVector Own = Camera->GetActorForwardVector();
	FQuat Rot = Camera->GetActorQuat();
	if (WmPart > 0 && WmWalkers.Num() > 0 && WmLook > 0)
	{
		const FRotator Exact = (WmFollowPoint() - Eye).Rotation();
		const float ExactPitch = float(Exact.Pitch), ExactYaw = float(Exact.Yaw);
		if (!bWmAngles)
		{
			WmPitch = ExactPitch;
			WmYaw = ExactYaw;
			bWmAngles = true;
		}
		WmYaw = ExactYaw + FMath::Clamp(FMath::FindDeltaAngleDegrees(ExactYaw, WmYaw), -1.f, 1.f);
		WmPitch = ExactPitch + FMath::Clamp(FMath::FindDeltaAngleDegrees(ExactPitch, WmPitch), -1.f, 1.f);
		const FVector Follow = FRotator(WmPitch, WmYaw, 0.f).Vector();
		const FVector Look = FMath::Lerp(Own * 500.f, Follow * 500.f, float(WmLook) / 256.f);
		Rot = FRotationMatrix::MakeFromXZ(Look, Camera->GetActorUpVector()).ToQuat();
	}
	else
	{
		bWmAngles = false;
	}
	PrevCamRot = bShotCut ? Rot : CamRot;
	CamRot = Rot;
	bShotCut = false;
}

void UNMEntrance::PresentWm2k(float Alpha)
{
	for (const FWmWalker& W : WmWalkers)
	{
		if (Wrestlers.IsValidIndex(W.Body))
		{
			FTransform T;
			T.Blend(W.From, W.To, Alpha);
			Wrestlers[W.Body]->SetActorTransform(T);
		}
	}
	for (const FWmWalker& W : WmStanders)
	{
		if (Wrestlers.IsValidIndex(W.Body))
		{
			Wrestlers[W.Body]->SetActorTransform(W.To);
		}
	}
	WmPresentFx(Alpha);
	// the tron over the whole picture, drawn after the set and before the wrestlers: the set under it is black, so only its lights
	// show through. Here: the set's meshes hidden while the layer is up, the layer a quad at the far plane
	if (WmBackdrop && Camera)
	{
		const bool bShow = bWmBackdrop && WmMovie && (WmPart == 1 || WmPart == 2);
		if (bShow)
		{
			const UCameraComponent* View = Camera->GetCameraComponent();
			const float Dist = 4000.f * WmFrame().GetScale3D().X * 0.98f;
			const float VFov = Camera->VerticalFov > 0.f ? Camera->VerticalFov : 33.f;
			const float H = 2.f * Dist * FMath::Tan(FMath::DegreesToRadians(VFov * 0.5f));
			WmBackdrop->SetWorldLocation(View->GetComponentLocation() + View->GetForwardVector() * Dist);
			WmBackdrop->SetVariableVec2(TEXT("User.Size"), FVector2D(H * 16.f / 9.f, H));
			WmBackdrop->SetVariableFloat(TEXT("User.Roll"), 0.f);
			WmBackdrop->SetVariableFloat(TEXT("User.Frame"), 0.f);
			WmBackdrop->SetVariableLinearColor(TEXT("User.Env"), FLinearColor::White);
			WmBackdrop->SetVariableLinearColor(TEXT("User.Prim"), FLinearColor::White);
			WmBackdrop->SetVariableVec3(TEXT("User.Normal"), -View->GetForwardVector());
			WmBackdrop->SetVariableVec3(TEXT("User.Up"), View->GetUpVector());
		}
		if (WmBackdrop->IsVisible() != bShow)
		{
			WmBackdrop->SetVisibility(bShow);
			ShowSet(!bShow);
			UE_CLOG(bLog, LogNMWm2kEntrance, Log, TEXT("NMENT WM tron backdrop %s at update %d (part %d, timer %d)"), bShow ? TEXT("on") : TEXT("off"), Updates, WmPart, WmTimer);
		}
	}
	const UNMWm2kStageData* D = WmStage ? WmStage->Stage.Get() : nullptr;
	if (WmScreen && D && D->Screen.Num() >= 4)
	{
		const FTransform Frame = WmStage->GetActorTransform();
		FVector P[4];
		for (int32 I = 0; I < 4; ++I)
		{
			const FVector Dr = D->SetToScene(D->Screen[I]);
			P[I] = Frame.TransformPosition(FVector(Dr.X, Dr.Z, Dr.Y));
		}
		const FVector Across = P[1] - P[0], Down = P[2] - P[0];
		// a centimetre to the viewer's side of the set's own screen, so it is not lost in it
		const FVector Mid = (P[0] + P[1] + P[2] + P[3]) * 0.25f;
		FVector Facing = FVector::CrossProduct(Across, Down).GetSafeNormal();
		if (Camera && FVector::DotProduct(Camera->GetCameraComponent()->GetComponentLocation() - Mid, Facing) < 0.f)
		{
			Facing = -Facing;
		}
		WmScreen->SetWorldLocation(Mid + Facing * 1.f);
		WmScreen->SetVariableVec2(TEXT("User.Size"), FVector2D(Across.Size(), Down.Size()));
		WmScreen->SetVariableFloat(TEXT("User.Roll"), 0.f);
		WmScreen->SetVariableFloat(TEXT("User.Frame"), 0.f);
		WmScreen->SetVariableLinearColor(TEXT("User.Env"), FLinearColor::White);
		WmScreen->SetVariableLinearColor(TEXT("User.Prim"), FLinearColor::White);
		WmScreen->SetVariableVec3(TEXT("User.Normal"), FVector::CrossProduct(Across, Down).GetSafeNormal());
		WmScreen->SetVariableVec3(TEXT("User.Up"), (-Down).GetSafeNormal());
		WmScreen->SetVisibility(WmPart == 1 || WmPart == 2);
	}
}
