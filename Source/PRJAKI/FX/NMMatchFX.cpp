#include "FX/NMMatchFX.h"
#include "FX/NMMatchFxData.h"
#include "Backstage/NMBackstage.h"
#include "Match/Types/Cage/NMCage.h"

#include "Arena/NMArena.h"
#include "Audio/NMCommentary.h"
#include "Arena/NMCrowd.h"
#include "Core/NMData.h"
#include "Match/NMMatchEvents.h"
#include "Arena/NMKeyLight.h"
#include "Arena/NMRopes.h"
#include "Arena/NMRingActor.h"
#include "Wrestler/NMWrestler.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/PointLight.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Core/NMPaths.h"

namespace
{
}

void UNMMatchFX::Setup(UWorld* World, const TArray<ANMWrestler*>& Wrestlers, const TArray<TObjectPtr<ANMRingActor>>& InRings, const UNMEngineConfig* InConfig)
{
	Rings = InRings;
	Config = InConfig;
	for (ANMWrestler* W : Wrestlers)
	{
		W->OnAnimEvent.AddDynamic(this, &UNMMatchFX::OnAnimEvent);
		RingWrestlers.Add(W);
	}
	SetupShadows(World);
	const UNMArenaData* Arena = ANMWorldSettings::ArenaOf(World);
	UClass* CrowdClass = Arena && Arena->CrowdSound ? Arena->CrowdSound.Get() : UNMCrowd::StaticClass();
	Crowd = NewObject<UNMCrowd>(this, CrowdClass);
	Crowd->Setup(World, Wrestlers, InConfig);
	if (Arena && Arena->Commentary)
	{
		Commentary = NewObject<UNMCommentary>(this, Arena->Commentary.Get());
		Commentary->Setup(World, Wrestlers);
	}
}

UNMCrowd* UNMMatchFX::GetCrowd() const
{
	return Crowd;
}

namespace
{
	constexpr float ShadowShare = 0.8f;

	struct FRingKeys
	{
		FVector Centre = FVector::ZeroVector;
		TArray<FVector> Pos;
		float Candela = 0.f;
		float Atten = 0.f;
	};
}

void UNMMatchFX::Hear(ANMWrestler* W)
{
	if (W)
	{
		W->OnAnimEvent.AddUniqueDynamic(this, &UNMMatchFX::OnAnimEvent);
	}
}

void UNMMatchFX::SetWrestlers(const TArray<ANMWrestler*>& InWrestlers)
{
	RingWrestlers.Reset();
	for (ANMWrestler* W : InWrestlers)
	{
		RingWrestlers.Add(W);
	}
	if (Crowd)
	{
		Crowd->SetWrestlers(InWrestlers);
	}
	if (Commentary)
	{
		Commentary->SetWrestlers(InWrestlers);
	}
}

void UNMMatchFX::OnMatchEvent(const FNMMatchEvent& Event)
{
	FNMMatchEvent E = Event;
	E.Frame = EventFrame;
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLogEvents"));
	UE_CLOG(bLog, LogTemp, Log, TEXT("NMEVENT %s who %s other %s value %d at %d"), FNMMatchEvent::Name(E.Type), E.Who ? *E.Who->GetDisplayName() : TEXT("-"),
		E.Other ? *E.Other->GetDisplayName() : TEXT("-"), E.Value, E.Frame);
	if (Crowd)
	{
		Crowd->OnMatchEvent(E);
	}
	if (Commentary)
	{
		Commentary->OnMatchEvent(E);
	}
}

void UNMMatchFX::ObserveMatch()
{
	if (!Crowd && !Commentary)
	{
		return;
	}
	for (ANMWrestler* W : RingWrestlers)
	{
		if (!W || !W->IsLegal() || W->IsOffStage() || W->GetSideRole() != 0)
		{
			continue;
		}
		FNMObserved& O = Observed.FindOrAdd(W);
		ANMWrestler* Opp = W->GetOpponent();
		const ENMState S = W->GetFighterState();
		const bool bSpecial = W->IsSpecial();
		const int32 Slot = W->GetCurMoveSlot();
		const bool bSpecialMove = S == ENMState::MoveAttacker && (Slot == 0x46 || Slot == 0x51) && !W->IsCounterSide();
		const bool bHold = S == ENMState::HoldAttacker && W->IsCurMoveSubmission();
		const bool bCounter = S == ENMState::MoveAttacker && W->IsCounterSide();
		const bool bInRing = W->GetLocation() == ENMLocation::Ring;
		if (!O.bSeen)
		{
			O.bSeen = true;
			O.bSpecial = bSpecial;
			O.bInRing = bInRing;
		}
		auto Fire = [this, W](ENMMatchEvent T, ANMWrestler* Other, int32 Value)
		{
			FNMMatchEvent E;
			E.Type = T;
			E.Who = W;
			E.Other = Other;
			E.Value = Value;
			OnMatchEvent(E);
		};
		if (bSpecial && !O.bSpecial)
		{
			Fire(ENMMatchEvent::Special, Opp, 0);
		}
		if (bSpecialMove != O.bSpecialMove)
		{
			Fire(ENMMatchEvent::SpecialMove, Opp, bSpecialMove ? 1 : 0);
		}
		if (bHold && !O.bHold)
		{
			O.Victim = Opp;
			Fire(ENMMatchEvent::SubmissionHold, Opp, 0);
		}
		else if (!bHold && O.bHold && O.Victim.IsValid() && (O.Victim->GetLossFlags() & 0x20) == 0)
		{
			Fire(ENMMatchEvent::SubmissionEscape, O.Victim.Get(), 0);
		}
		if (bCounter && !O.bCounter)
		{
			Fire(ENMMatchEvent::Reversal, Opp, 0);
		}
		if (bInRing != O.bInRing)
		{
			Fire(ENMMatchEvent::RingOut, Opp, bInRing ? 0 : 1);
		}
		O.bSpecial = bSpecial;
		O.bSpecialMove = bSpecialMove;
		O.bHold = bHold;
		O.bCounter = bCounter;
		O.bInRing = bInRing;
	}
}

void UNMMatchFX::StepEntranceSound()
{
	++EventFrame;
	if (Commentary)
	{
		Commentary->Step(EventFrame);
	}
}

void UNMMatchFX::SetCommentaryPaused(bool bPaused)
{
	if (Commentary)
	{
		Commentary->SetPaused(bPaused);
	}
}

void UNMMatchFX::StopCommentary(float Seconds)
{
	if (Commentary)
	{
		Commentary->StopAll(Seconds);
	}
}

void UNMMatchFX::SetupShadows(UWorld* World)
{
	// Receivers keep their textures. They cast nothing themselves, so the floor keeps No Mercy's look apart from real caster shadows.
	UMaterialInterface* MatMaster = LoadObject<UMaterialInterface>(nullptr, NMPaths::MatShadowedMaterial, nullptr, LOAD_NoWarn);
	int32 Receivers = 0;
	TMap<ANMRingActor*, TArray<ANMKeyLight*>> Placed;
	TMap<ANMBackstageArea*, TArray<ANMKeyLight*>> AreaLights;
	for (TActorIterator<ANMKeyLight> It(World); It; ++It)
	{
		if (ANMBackstageArea* Area = ANMBackstageArea::AreaOf(*It))
		{
			AreaLights.FindOrAdd(Area).Add(*It);
			continue;
		}
		ANMRingActor* Of = Rings.Contains(It->Ring) ? It->Ring.Get() : nullptr;
		for (int32 R = 0; R < Rings.Num() && !Rings.Contains(It->Ring); ++R)
		{
			if (!Of || FVector::DistSquared(Rings[R]->GetActorLocation(), It->GetActorLocation()) < FVector::DistSquared(Of->GetActorLocation(), It->GetActorLocation()))
			{
				Of = Rings[R];
			}
		}
		if (Of)
		{
			Placed.FindOrAdd(Of).Add(*It);
		}
	}
	const auto MakeReceiver = [&](UStaticMeshComponent* MatPrim, const FRingKeys& Keys)
	{
		const TArray<FVector>& KeyPos = Keys.Pos;
		++Receivers;
		MatPrim->SetCastShadow(false);
		// The mat divides out exactly its four keys, so a map's own lights (channel 0) must not reach it.
		MatPrim->SetLightingChannels(false, true, true);
		for (int32 I = 0; I < MatPrim->GetNumMaterials(); ++I)
		{
			UTexture* Tex = nullptr;
			UMaterialInterface* Parent = MatMaster;
			if (UMaterialInterface* Old = MatPrim->GetMaterial(I))
			{
				Old->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("BaseColorTexture")), Tex);
				FLinearColor Unused;
				if (Old->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("LightPos0")), Unused))
				{
					const UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Old);
					Parent = Dynamic && Dynamic->Parent ? Dynamic->Parent.Get() : Old;
				}
			}
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Parent, this);
			if (Tex)
			{
				MID->SetTextureParameterValue(TEXT("BaseColorTexture"), Tex);
			}
			MID->SetScalarParameterValue(TEXT("ShadowShare"), ShadowShare);
			MID->SetScalarParameterValue(TEXT("LightCandela"), Keys.Candela);
			MID->SetScalarParameterValue(TEXT("AttenRadius"), Keys.Atten);
			for (int32 K = 0; K < KeyPos.Num(); ++K)
			{
				MID->SetVectorParameterValue(*FString::Printf(TEXT("LightPos%d"), K), FLinearColor(KeyPos[K].X, KeyPos[K].Y, KeyPos[K].Z, 0.f));
			}
			MatPrim->SetMaterial(I, MID);
		}
	};
	TArray<FRingKeys> RingKeys;
	for (ANMRingActor* Ring : Rings)
	{
		if (!Ring->bKeyLights)
		{
			continue;
		}
		TArray<ANMKeyLight*> Mine = Placed.FindRef(Ring);
		Mine.Sort([](const ANMKeyLight& A, const ANMKeyLight& B) { return A.Corner != B.Corner ? A.Corner < B.Corner : A.GetName() < B.GetName(); });
		if (Mine.Num() == 0)
		{
			// The match spawns no lights: a ring with none in the map keeps its own materials and gets no shadows.
			UE_LOG(LogTemp, Warning, TEXT("NMSHADOW %s has Key Lights on but the map has no NM Key Light for it: no shadows on this ring (select the ring in the editor, Place Key Lights, save the map)"), *Ring->GetName());
			continue;
		}
		if (Mine.Num() != 4)
		{
			UE_LOG(LogTemp, Warning, TEXT("NMSHADOW %s has %d NM Key Lights in the map: the mat's material divides out exactly four (Place Key Lights on the ring makes its four again)"), *Ring->GetName(), Mine.Num());
			Mine.SetNum(FMath::Min(Mine.Num(), 4));
		}
		FRingKeys Keys;
		Keys.Centre = Ring->GetActorLocation();
		const UPointLightComponent* First = Cast<UPointLightComponent>(Mine[0]->GetLightComponent());
		Keys.Candela = First->Intensity * ULocalLightComponent::GetUnitsConversionFactor(First->IntensityUnits, ELightUnits::Candelas);
		Keys.Atten = First->AttenuationRadius;
		for (ANMKeyLight* Light : Mine)
		{
			const UPointLightComponent* L = Cast<UPointLightComponent>(Light->GetLightComponent());
			if (!FMath::IsNearlyEqual(L->Intensity, First->Intensity, 0.01f) || !FMath::IsNearlyEqual(L->AttenuationRadius, First->AttenuationRadius, 0.5f) || L->LightingChannels.bChannel0)
			{
				UE_LOG(LogTemp, Warning, TEXT("NMSHADOW %s: %s differs from the ring's first key light (intensity %.1f vs %.1f, radius %.0f vs %.0f) or lights channel 0: the mat will not come out at its own colour"),
					*Ring->GetName(), *Light->GetName(), L->Intensity, First->Intensity, L->AttenuationRadius, First->AttenuationRadius);
			}
			KeyLights.Add(Light);
			Keys.Pos.Add(Light->GetActorLocation());
		}
		if (Rings.Num() > 1 && Keys.Atten > NMKey::MultiRingAttenuation + 0.5f)
		{
			UE_LOG(LogTemp, Warning, TEXT("NMSHADOW %s: %d rings and its key lights reach %.0f: they add to the next ring's mat (Place Key Lights on each ring sets %.0f)"),
				*Ring->GetName(), Rings.Num(), Keys.Atten, NMKey::MultiRingAttenuation);
		}
		TArray<UStaticMeshComponent*> Pieces;
		Ring->GetRingMeshes(Pieces);
		for (UStaticMeshComponent* MatPrim : Pieces)
		{
			if (!MatMaster || !Ring->IsShadowReceiver(MatPrim))
			{
				continue;
			}
			MakeReceiver(MatPrim, Keys);
		}
		RingKeys.Add(Keys);
		// The rope-tie wires are too thin to cast: their shadows were stray hairlines on the mat.
		for (UStaticMeshComponent* C : Pieces)
		{
			if (!Ring->IsShadowReceiver(C) && C->GetStaticMesh())
			{
				const FString PieceName = C->GetStaticMesh()->GetName();
				const bool bCast = !PieceName.Contains(TEXT("RopeTies")) && !PieceName.Contains(TEXT("Ring_Ties")) && !C->bHiddenInGame;
				C->SetCastShadow(bCast);
				C->bCastDynamicShadow = bCast;
				if (bCast)
				{
					C->SetLightingChannels(true, true, true);
				}
			}
		}
		Ring->SetShadowCaster();
	}
	for (TPair<ANMBackstageArea*, TArray<ANMKeyLight*>>& AL : AreaLights)
	{
		TArray<ANMKeyLight*>& Mine = AL.Value;
		Mine.Sort([](const ANMKeyLight& A, const ANMKeyLight& B) { return A.Corner != B.Corner ? A.Corner < B.Corner : A.GetName() < B.GetName(); });
		Mine.SetNum(FMath::Min(Mine.Num(), 4));
		if (Mine.Num() == 0)
		{
			continue;
		}
		FRingKeys Keys;
		Keys.Centre = AL.Key->GetActorLocation();
		const UPointLightComponent* First = Cast<UPointLightComponent>(Mine[0]->GetLightComponent());
		Keys.Candela = First->Intensity * ULocalLightComponent::GetUnitsConversionFactor(First->IntensityUnits, ELightUnits::Candelas);
		Keys.Atten = First->AttenuationRadius;
		for (ANMKeyLight* Light : Mine)
		{
			KeyLights.Add(Light);
			Keys.Pos.Add(Light->GetActorLocation());
		}
		RingKeys.Add(Keys);
	}
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		UStaticMeshComponent* C = It->GetStaticMeshComponent();
		if (!C || !C->GetStaticMesh())
		{
			continue;
		}
		// Only the ring's own pieces cast: the arena is unlit decoration between the key lights and the ring.
		if (It->ActorHasTag(TEXT("NMShadowReceiver")))
		{
			const FRingKeys* Nearest = nullptr;
			for (const FRingKeys& R : RingKeys)
			{
				if (!Nearest || FVector::DistSquared(R.Centre, C->Bounds.Origin) < FVector::DistSquared(Nearest->Centre, C->Bounds.Origin))
				{
					Nearest = &R;
				}
			}
			if (Nearest && MatMaster)
			{
				MakeReceiver(C, *Nearest);
			}
			continue;
		}
		const bool bRing = It->ActorHasTag(TEXT("NMShadowCaster")) || (C->GetStaticMesh()->GetPathName().StartsWith(NMPaths::RingFolder)
			&& !C->GetStaticMesh()->GetName().Contains(TEXT("RopeTies")));
		C->SetCastShadow(bRing);
		C->bCastDynamicShadow = bRing;
		if (bRing)
		{
			C->SetLightingChannels(true, true, true);
		}
	}
	SetupCameraFade(World);
	for (TActorIterator<ANMWrestler> It(World); It; ++It)
	{
		if (USkeletalMeshComponent* M = It->GetBodyMesh())
		{
			M->SetLightingChannels(true, true, true);
			// -NMBodyMat1=<material path> / -NMBodyMat2=<material path>: puts a material on every slot of that wrestler's body for this run.
			FString BodyMat;
			if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMBodyMat%d="), It->GetSlot() + 1), BodyMat))
			{
				if (UMaterialInterface* Override = LoadObject<UMaterialInterface>(nullptr, *BodyMat))
				{
					for (int32 I = 0; I < M->GetNumMaterials(); ++I)
					{
						M->SetMaterial(I, Override);
					}
					UE_LOG(LogTemp, Log, TEXT("NMBODYMAT %s wears %s"), *GetNameSafe(*It), *Override->GetPathName());
				}
				else
				{
					UE_LOG(LogTemp, Error, TEXT("NMBODYMAT %s: no material at %s"), *GetNameSafe(*It), *BodyMat);
				}
			}
			SetupTNALighting(World, M);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("NMSHADOW rings %d, key lights %d, receivers %d, master %s"), Rings.Num(), KeyLights.Num(), Receivers, MatMaster ? *MatMaster->GetName() : TEXT("missing"));
}

void UNMMatchFX::SetupTNALighting(UWorld* World, USkeletalMeshComponent* Body)
{
	// Character-master bodies light themselves, so they sit on channel 0 alone; a hidden copy casts their key-light shadows.
	bool bTNA = false;
	for (int32 I = 0; I < Body->GetNumMaterials() && !bTNA; ++I)
	{
		UMaterialInterface* Mat = Body->GetMaterial(I);
		const FString Base = Mat && Mat->GetBaseMaterial() ? Mat->GetBaseMaterial()->GetName() : FString();
		bTNA = Base == TEXT("M_TNA_Character") || Base == TEXT("M_AllStars_Character") || Base == TEXT("M_AllStars_Character2");
	}
	if (!bTNA)
	{
		return;
	}
	Body->SetLightingChannels(true, false, false);
	Body->SetCastShadow(false);
	USkeletalMeshComponent* Shadow = NewObject<USkeletalMeshComponent>(Body->GetOwner(), TEXT("TNAShadowProxy"));
	Shadow->SetSkeletalMesh(Body->GetSkeletalMeshAsset());
	Shadow->SetupAttachment(Body);
	Shadow->SetLeaderPoseComponent(Body);
	Shadow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shadow->SetHiddenInGame(true);
	Shadow->SetCastShadow(true);
	Shadow->bCastDynamicShadow = true;
	Shadow->bCastHiddenShadow = true;
	Shadow->SetLightingChannels(false, true, true);
	Shadow->RegisterComponent();
	UE_LOG(LogTemp, Log, TEXT("NMTNA %s: TNA body (its character light is in the material), shadow proxy on the key channels"), *GetNameSafe(Body->GetOwner()));
}

void UNMMatchFX::SetupCameraFade(UWorld* World)
{
	// No Mercy draws the arena without a Z buffer; with one, coplanar stage layers z-fight, so each later layer moves 4 mm toward the ring.
	static const TCHAR* StageOrder[] = { TEXT("Stage_EntranceLogo"), TEXT("Stage_Deck"), TEXT("Stage_FrontFace"), TEXT("Stage_Ramp"),
		TEXT("Stage_Truss"), TEXT("Screen_RawIsWar"), TEXT("Screen_Frame"), TEXT("Screen_FrameCentre"), TEXT("Stage_CentrePillar"),
		TEXT("Stage_EntranceArch"), TEXT("WarTowers_Upper"), TEXT("WarTowers_Lower"), TEXT("Stage_AisleFloor") };
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		UStaticMeshComponent* C = It->GetStaticMeshComponent();
		const FString Name = C && C->GetStaticMesh() ? C->GetStaticMesh()->GetName() : FString();
		for (int32 I = 0; I < UE_ARRAY_COUNT(StageOrder); ++I)
		{
			if (Name == StageOrder[I])
			{
				C->SetMobility(EComponentMobility::Movable);
				const float Toward = C->Bounds.Origin.Y > 0.f ? -1.f : 1.f;
				It->AddActorWorldOffset(FVector(0.f, Toward * 0.4f * float(I), 0.f));
			}
		}
	}
	UMaterialInterface* Fade = LoadObject<UMaterialInterface>(nullptr, NMPaths::ArenaFadeMaterial, nullptr, LOAD_NoWarn);
	if (!Fade)
	{
		return;
	}
	int32 Flagged = 0;
	TArray<UStaticMeshComponent*> FadeCandidates;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		FadeCandidates.Add(It->GetStaticMeshComponent());
	}
	for (ANMRingActor* Ring : Rings)
	{
		Ring->GetRingMeshes(FadeCandidates);
	}
	for (UStaticMeshComponent* C : FadeCandidates)
	{
		if (!C || !C->GetStaticMesh())
		{
			continue;
		}
		const FString Name = C->GetStaticMesh()->GetName();
		const bool bFlag = (C->GetOwner() && C->GetOwner()->ActorHasTag(TEXT("NMCameraFade"))) || C->ComponentHasTag(TEXT("NMCameraFade"))
			|| CameraFadePrefixes.ContainsByPredicate([&Name](const FString& P) { return Name.StartsWith(P); });
		if (!bFlag)
		{
			continue;
		}
		++Flagged;
		for (int32 I = 0; I < C->GetNumMaterials(); ++I)
		{
			UMaterialInterface* Old = C->GetMaterial(I);
			if (UMaterialInstanceDynamic* Shadowed = Cast<UMaterialInstanceDynamic>(Old);
				Shadowed && Shadowed->GetBaseMaterial() && Shadowed->GetBaseMaterial()->GetName() == TEXT("M_NM_MatShadowed"))
			{
				Shadowed->SetScalarParameterValue(TEXT("CameraFade"), 1.f);
				continue;
			}
			UTexture* Tex = nullptr;
			float Gamma = 0.f;
			const bool bGamma = Old && Old->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("VCGamma")), Gamma);
			if (Old)
			{
				Old->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("BaseColorTexture")), Tex);
			}
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Fade, this);
			if (Tex)
			{
				MID->SetTextureParameterValue(TEXT("BaseColorTexture"), Tex);
			}
			if (bGamma)
			{
				MID->SetScalarParameterValue(TEXT("VCGamma"), Gamma);
			}
			const bool bMasked = Old && Old->GetBaseMaterial() && Old->GetBaseMaterial()->GetName().Contains(TEXT("Masked"));
			MID->SetScalarParameterValue(TEXT("UseTexAlpha"), bMasked ? 1.f : 0.f);
			C->SetMaterial(I, MID);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("NMFADE %d props dither away near the camera"), Flagged);
}

void UNMMatchFX::OnAnimEvent(ANMWrestler* Wrestler, ENMEvent Event, int32 Code)
{
	if (!Wrestler)
	{
		return;
	}
	const FVector2D Pelvis = Wrestler->GetPelvisGround();
	if (Event == ENMEvent::Shout)
	{
		PlayShout(Wrestler, Code, Pelvis);
		return;
	}
	if (Event == ENMEvent::Sound)
	{
		PlaySfx(Code, &Pelvis, false, Wrestler);
		return;
	}
	if (Event != ENMEvent::Effect)
	{
		return;
	}
	HandleEffect(Wrestler, Code, Pelvis, Wrestler->GetFighterState() == ENMState::Run || Wrestler->GetFighterState() == ENMState::Ropes, true);
}

void UNMMatchFX::ReplayEffect(ANMWrestler* Wrestler, int32 Code, const FVector2D& Pelvis, bool bRunning, bool bAnimSounds)
{
	// Replayed sound codes play only while anim sounds are on (the post-match replay is silent).
	if (Wrestler)
	{
		HandleEffect(Wrestler, Code, Pelvis, bRunning, bAnimSounds);
	}
}

void UNMMatchFX::HandleEffect(ANMWrestler* Wrestler, int32 Code, const FVector2D& Pelvis, bool bRunning, bool bAnimSounds)
{
	if (Code >= 0x01 && Code <= 0xA9)
	{
		if (!bAnimSounds)
		{
			return;
		}
		StartRumble(Wrestler, Code);
		if (Code == 0x27 || Code == 0x28)
		{
			// Sfx 38 / 39 shake the cage for 20 updates; a replay's events come here too, so its shake plays again.
			if (ANMCageActor* Cage = NMCage::Get())
			{
				Cage->StartShake();
			}
		}
		const float OverRing = NM::Ring().SkirtPlane;
		const bool bOverRing = FMath::Abs(Pelvis.X) < OverRing && FMath::Abs(Pelvis.Y) < OverRing;
		int32 Sound = Code;
		if (!bOverRing)
		{
			if (Code == 0x06 || Code == 0x0D)
			{
				return;
			}
			if (Code >= 0x18 && Code <= 0x1D)
			{
				Sound = Code >= 0x1C ? 9 : 8;
			}
		}
		else if (Code >= 0x18 && Code <= 0x1D)
		{
			if (ANMRingActor* WRing = Wrestler->GetRing())
			{
				WRing->BounceMat((Code - 0x18) >> 1);
			}
			UE_LOG(LogTemp, Log, TEXT("NMMAT bounce %d by %s (%s)"), (Code - 0x18) >> 1, *Wrestler->GetDisplayName(), *Wrestler->GetAnimName().ToString());
		}
		const int32 Sfx = Config && Config->SoundCodeToSfx.IsValidIndex(Sound) ? Config->SoundCodeToSfx[Sound] : Sound - 1;
		if (Sfx < 0 && !(Code >= 0x45 && Code <= 0x58))
		{
			return;
		}
		if (Code >= 0x45 && Code <= 0x58)
		{
			if (Crowd)
			{
				Crowd->OnCrowdCode(Code);
			}
			return;
		}
		PlaySfx(Sfx, &Pelvis, Code == 0x21 || Code == 0x22 || Sfx == 0x2E, Wrestler);
	}
	else if (Code >= 0xC9 && Code <= 0xD1 && Wrestler->GetRopes() && !bRunning)
	{
		const int32 Side = FMath::Abs(Pelvis.Y) >= FMath::Abs(Pelvis.X) ? (Pelvis.Y >= 0.f ? 0 : 2) : (Pelvis.X >= 0.f ? 1 : 3);
		Wrestler->GetRopes()->Impulse(Code - 0xC8, Side, float(FVector2D::DotProduct(Pelvis, ANMRopes::AlongAxis(Side))), Wrestler);
	}
	else if (Code == 0xD2 && Wrestler->GetRopes())
	{
		const ENMLocation L = Wrestler->GetLocationArea();
		if (L != ENMLocation::Floor && L != ENMLocation::Table)
		{
			UE_LOG(LogTemp, Log, TEXT("NMMAT ring shake by %s"), *Wrestler->GetDisplayName());
			Wrestler->GetRopes()->Impulse(10, 0, 0.f, Wrestler);
		}
	}
	else if (Code >= 0xDC && Code <= 0xF3 && Wrestler->GetRopes())
	{
		Wrestler->GetRopes()->LimbEvent(Wrestler, Code);
	}
}

void UNMMatchFX::Step()
{
	// -NMFireCode=<update>,<slot>,<code>[,...]: fires a sound code at that update.
	{
		static TArray<FString> Fire;
		static const bool bFire = [] { FString V; if (FParse::Value(FCommandLine::Get(), TEXT("NMFireCode="), V, false)) { V.ParseIntoArray(Fire, TEXT(",")); } return Fire.Num() > 0; }();
		static int32 FireUpdate = 0;
		++FireUpdate;
		for (int32 I = 0; bFire && I + 2 < Fire.Num(); I += 3)
		{
			const int32 Slot = FCString::Atoi(*Fire[I + 1]);
			if (FCString::Atoi(*Fire[I]) == FireUpdate && RingWrestlers.IsValidIndex(Slot))
			{
				const int32 Code = FCString::Atoi(*Fire[I + 2]);
				UE_LOG(LogTemp, Log, TEXT("NMFIRE code 0x%X slot %d"), Code, Slot);
				HandleEffect(RingWrestlers[Slot], Code, RingWrestlers[Slot]->GetPelvisGround(), false, true);
			}
		}
	}
	++EventFrame;
	ObserveMatch();
	if (Crowd)
	{
		Crowd->Step();
	}
	if (Commentary)
	{
		Commentary->Step(EventFrame);
	}
	for (ANMRingActor* Ring : Rings)
	{
		Ring->StepMat();
	}
	if (ANMCageActor* Cage = NMCage::Get())
	{
		Cage->StepMatch(RingWrestlers);
	}
	if (!Crowd || !Crowd->IsPaused())
	{
		StepRumble();
	}
	for (int32 I = 0; I < RingWrestlers.Num() && I < 2; ++I)
	{
		if (RingWrestlers[I])
		{
			HudSpirit[I] = RingWrestlers[I]->GetDisplayedSpirit();
		}
	}
}

void UNMMatchFX::SetHumanSlot(int32 Slot, bool bHuman)
{
	if (Slot >= 0 && Slot < 2)
	{
		bHumanSlot[Slot] = bHuman;
	}
}

void UNMMatchFX::SetMotor(int32 Port, bool bOn)
{
	FNMRumble& R = Rumble[Port];
	// -nosound: rumble only logs and the pad stays still.
	static const bool bNoOutput = FParse::Param(FCommandLine::Get(), TEXT("nosound")) || FParse::Param(FCommandLine::Get(), TEXT("NMNoRumble"));
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLogReplaySfx"));
	UE_CLOG(bLog, LogTemp, Log, TEXT("NMRUMBLE port %d motor %d (left %d, on %d, off %d)"), Port, bOn ? 1 : 0, R.Count, R.OnTime, R.OffTime);
	if (bNoOutput)
	{
		R.Handle = bOn ? 1 : 0;
		return;
	}
	const UWorld* World = GetOuter() ? GetOuter()->GetWorld() : nullptr;
	APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, Port) : nullptr;
	if (!PC)
	{
		return;
	}
	if (bOn && R.Handle == 0)
	{
		// The pak has one motor, on or off: every channel at full until the pattern stops it.
		R.Handle = PC->PlayDynamicForceFeedback(1.f, -1.f, true, true, true, true, EDynamicForceFeedbackAction::Start);
	}
	else if (!bOn && R.Handle != 0)
	{
		PC->PlayDynamicForceFeedback(0.f, 0.f, true, true, true, true, EDynamicForceFeedbackAction::Stop, R.Handle);
		R.Handle = 0;
	}
}

void UNMMatchFX::StopRumbleMotors()
{
	for (int32 Port = 0; Port < 2; ++Port)
	{
		if (Rumble[Port].Handle != 0)
		{
			SetMotor(Port, false);
		}
	}
}

void UNMMatchFX::StartRumble(const ANMWrestler* Wrestler, int32 Code)
{
	const UNMPadRumbleData& Pad = UNMPadRumbleData::Get();
	const int32 Pre = Pad.PatternOfEvent.IsValidIndex(Code) ? Pad.PatternOfEvent[Code] : 0;
	const FNMRumblePattern Pat = Pad.Patterns.IsValidIndex(Pre) ? Pad.Patterns[Pre] : FNMRumblePattern();
	const int32 Port = Wrestler ? Wrestler->GetSlot() : -1;
	if (Code >= 0x39 || Port < 0 || Port > 1 || !bHumanSlot[Port] || Pre == 0)
	{
		return;
	}
	FNMRumble& R = Rumble[Port];
	R.Count = Pat.Pulses;
	R.OnTime = Pat.OnUpdates;
	R.OffTime = Pat.OffUpdates;
	if (Wrestler->IsLegal() && Wrestler->GetOpponent() && Wrestler->GetOpponent()->IsLegal() && Wrestler->RumbleBoost())
	{
		R.Count = Pat.Pulses > 1 ? Pat.Pulses + 1 : Pat.Pulses + 2;
		R.OnTime += Pat.Pulses > 1 ? 1 : 0;
		R.OffTime += Pat.Pulses > 1 ? 1 : 0;
	}
	R.Count &= 0x7F;
	R.bOn = false;
	R.Timer = 0;
}

void UNMMatchFX::StepRumble()
{
	for (int32 Port = 0; Port < 2; ++Port)
	{
		FNMRumble& R = Rumble[Port];
		if (R.Count == 0)
		{
			continue;
		}
		if (R.Timer >= 1)
		{
			--R.Timer;
		}
		else if (!R.bOn)
		{
			R.bOn = true;
			R.Timer = R.OnTime;
			SetMotor(Port, true);
		}
		else
		{
			R.bOn = false;
			R.Timer = R.OffTime;
			SetMotor(Port, false);
			--R.Count;
		}
	}
}

void UNMMatchFX::UpdatePresentation(float Alpha)
{
	if (Crowd)
	{
		Crowd->UpdatePresentation();
	}
	for (ANMRingActor* Ring : Rings)
	{
		const float Offset = Ring->PresentMat(Alpha);
		for (ANMWrestler* W : RingWrestlers)
		{
			if (W && Offset != 0.f && W->GetRing() == Ring && W->GetLocationArea() == ENMLocation::Ring)
			{
				W->AddActorWorldOffset(FVector(0.f, 0.f, Offset));
			}
		}
	}
}

void UNMMatchFX::PlayShout(const ANMWrestler* Wrestler, int32 Voice, const FVector2D& Where)
{
	USoundBase* Shout = Wrestler ? Wrestler->GetShout(Voice) : nullptr;
	if (!Shout || !Crowd)
	{
		return;
	}
	const float Volume = UNMCrowd::DistanceVolume(GetOuter() ? GetOuter()->GetWorld() : nullptr, Where);
	UE_LOG(LogTemp, Log, TEXT("NMSFX shout %d of %s (%s) vol %.2f"), Voice, *Wrestler->GetDisplayName(), *Shout->GetName(), Volume);
	Crowd->PlayVoice(171, Volume, false, false, Shout, Crowd->GetEffectsBase());
}

void UNMMatchFX::PlaySfx(int32 SfxId, const FVector2D* Where, bool bNoOverlap, const ANMWrestler* Who)
{
	if (!Crowd)
	{
		return;
	}
	if ((bNoOverlap || SfxId == 0x2E) && Crowd->IsSfxPlaying(SfxId))
	{
		return;
	}
	const ANMWrestler* W = Who ? Who : (RingWrestlers.Num() > 0 ? RingWrestlers[0].Get() : nullptr);
	const bool bFlag = !W || W->HasBodyTypeFlag();
	if (SfxId > 0xAA && !bFlag)
	{
		return;
	}
	// Through the crowd engine's channel pool so the handle is shared. Id 0x15 is always full volume.
	const float Volume = (Where && SfxId != 0x15) ? UNMCrowd::DistanceVolume(GetOuter() ? GetOuter()->GetWorld() : nullptr, *Where) : 1.f;
	// Id 0x21 without the flag plays 0x23 and stores its handle there, so the one-instance test above never sees it, as in NM.
	const int32 Play = (SfxId == 0x21 && !bFlag) ? 0x23 : SfxId;
	const int32 Base = Crowd->GetEffectsBase();
	UE_LOG(LogTemp, Log, TEXT("NMSFX %d vol %.2f%s"), Play, Volume, Base ? *FString::Printf(TEXT(" base %d"), Base) : TEXT(""));
	Crowd->PlayVoice(Play, Volume, true, false, nullptr, Base);
	const int32 Slot = W ? W->GetSlot() : -1;
	if (SfxId == 0x20 && Slot >= 0 && Slot < 2 && HudSpirit[Slot] <= 0x13)
	{
		const int32 Extra = bFlag ? 0xB3 : 0xB4;
		UE_LOG(LogTemp, Log, TEXT("NMSFX %d vol %.2f%s"), Extra, Volume, Base ? *FString::Printf(TEXT(" base %d"), Base) : TEXT(""));
		Crowd->PlayVoice(Extra, Volume, true, false, nullptr, Base);
	}
}
