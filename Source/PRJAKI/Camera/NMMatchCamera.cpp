#include "Camera/NMMatchCamera.h"

void NMNeutralPostProcess(FPostProcessSettings& PP)
{
	PP.bOverride_AutoExposureMethod = true;
	PP.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PP.AutoExposureApplyPhysicalCameraExposure = 0;
	PP.bOverride_AutoExposureBias = true;
	PP.AutoExposureBias = 0.f;
	PP.bOverride_ToneCurveAmount = true;
	PP.ToneCurveAmount = 0.f;
	PP.bOverride_ExpandGamut = true;
	PP.ExpandGamut = 0.f;
	PP.bOverride_BloomIntensity = true;
	PP.BloomIntensity = 0.f;
	PP.bOverride_VignetteIntensity = true;
	PP.VignetteIntensity = 0.f;
	PP.bOverride_AmbientOcclusionIntensity = true;
	PP.AmbientOcclusionIntensity = 0.f;
	PP.bOverride_MotionBlurAmount = true;
	PP.MotionBlurAmount = 0.f;
	PP.bOverride_DynamicGlobalIlluminationMethod = true;
	PP.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
	PP.bOverride_ReflectionMethod = true;
	PP.ReflectionMethod = EReflectionMethod::None;
	PP.bOverride_LocalExposureHighlightContrastScale = true;
	PP.LocalExposureHighlightContrastScale = 1.f;
	PP.bOverride_LocalExposureShadowContrastScale = true;
	PP.LocalExposureShadowContrastScale = 1.f;
}

#include "Core/NMData.h"
#include "Core/NMGraphics.h"
#include "Wrestler/NMWrestler.h"
#include "Match/NMReferee.h"
#include "Arena/NMRingActor.h"
#include "Arena/NMArena.h"
#include "CrowdVATComponent.h"
#include "UObject/UObjectIterator.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

static TAutoConsoleVariable<int32> CVarFaceCam(TEXT("nm.FaceCam"), 0, TEXT("Probe: the view on this wrestler's face (1-based, 0 off)"));

DEFINE_LOG_CATEGORY(LogNMCamera);

TArray<TSharedPtr<FNMCameraType>> NMCreateCameraTypes()
{
	return { NMMakeCameraNoMercy(), NMMakeCameraDefJam(), NMMakeCameraWrestleKingdom() };
}

ANMMatchCamera::ANMMatchCamera()
{
	// This tick runs types on rendered frames after the meshes' anims evaluate and before the camera manager reads the view.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	SetRootComponent(Camera);
	Camera->bConstrainAspectRatio = false;
	// NM's FOV is vertical: keep it at any aspect ratio.
	Camera->bOverrideAspectRatioAxisConstraint = true;
	Camera->AspectRatioAxisConstraint = EAspectRatioAxisConstraint::AspectRatio_MaintainYFOV;
	Camera->SetAspectRatio(16.f / 9.f);

	// No Mercy draws everything unlit: fixed exposure 1, no tone curve or post effects, so its colours show as they are.
	FPostProcessSettings& PP = Camera->PostProcessSettings;
	NMNeutralPostProcess(PP);
	Camera->PostProcessBlendWeight = 1.f;

	Types = NMCreateCameraTypes();
}

namespace
{
	struct FNMAOParam { const TCHAR* Console; const TCHAR* Parameter; float Min, Max; };
	const FNMAOParam AOParams[] = {
		{ TEXT("strength"), TEXT("Strength"), 0.f, 100.f }, { TEXT("wrestlers"), TEXT("WrestlerStrength"), 0.f, 100.f }, { TEXT("crowd"), TEXT("CrowdStrength"), 0.f, 100.f },
		{ TEXT("radius"), TEXT("Radius"), 1.f, 2000.f }, { TEXT("contact"), TEXT("ContactStrength"), 0.f, 100.f }, { TEXT("contactradius"), TEXT("ContactRadius"), 0.5f, 500.f },
		{ TEXT("contrast"), TEXT("Contrast"), 0.1f, 20.f }, { TEXT("bias"), TEXT("Bias"), 0.f, 0.9f }, { TEXT("fadestart"), TEXT("FadeStart"), 0.f, 1.e6f },
		{ TEXT("fadeend"), TEXT("FadeEnd"), 1.f, 1.e6f }, { TEXT("samples"), TEXT("Samples"), 4.f, 48.f }, { TEXT("noise"), TEXT("Noise"), 0.f, 2.f },
		{ TEXT("gain"), TEXT("Gain"), 0.f, 1000.f },
	};
	const TCHAR* const AOQualities[4] = { TEXT("low"), TEXT("medium"), TEXT("high"), TEXT("ultra") };
	const float AOQualitySamples[4] = { 12.f, 20.f, 32.f, 48.f };
	const TCHAR* const AONoises[3] = { TEXT("none"), TEXT("still"), TEXT("moving") };
}

const TArray<float>& ANMMatchCamera::AmbientOcclusionBoosts()
{
	static const TArray<float> Steps = { 0.5f, 1.f, 1.5f, 2.f, 3.f };
	return Steps;
}

float ANMMatchCamera::AmbientOcclusionLookValue(FName Parameter, float Default) const
{
	float V = Default;
	return AOLook && AOLook->GetScalarParameterValue(FHashedMaterialParameterInfo(Parameter), V) ? V : Default;
}

void ANMMatchCamera::SetAmbientOcclusionOn(bool bOn)
{
	bAOOn = bOn;
	ApplyAmbientOcclusion();
}

bool ANMMatchCamera::IsAmbientOcclusionShownAlone() const
{
	return AOMaterial && AOMaterial->K2_GetScalarParameterValue(TEXT("ShowOnly")) > 0.5f;
}

void ANMMatchCamera::SetAmbientOcclusionShownAlone(bool bOn)
{
	AOChanged.Add(TEXT("ShowOnly"), bOn ? 1.f : 0.f);
	ApplyAmbientOcclusion();
}

void ANMMatchCamera::SetAmbientOcclusionBoost(int32 Index)
{
	AOBoost = FMath::Clamp(Index, 0, AmbientOcclusionBoosts().Num() - 1);
	ApplyAmbientOcclusion();
}

void ANMMatchCamera::ResetAmbientOcclusion()
{
	AOChanged.Reset();
	AOColour.Reset();
	AOBoost = 1;
	bAOOn = true;
	ApplyAmbientOcclusion();
}

void ANMMatchCamera::ApplyAmbientOcclusion()
{
	if (!AOMaterial)
	{
		return;
	}
	// The dynamic instance holds only the match's changes; the rest comes from the look's own instance.
	AOMaterial->ClearParameterValues();
	// the player's graphics settings go under the match's own changes
	const UNMGameUserSettings* Settings = UNMGameUserSettings::Get();
	const int32 Quality = Settings && !GIsEditor ? Settings->GetAmbientOcclusion() : 3;
	if (Quality == 1 || Quality == 2)
	{
		AOMaterial->SetScalarParameterValue(TEXT("Samples"), FMath::Min(AOQualitySamples[Quality - 1], AmbientOcclusionLookValue(TEXT("Samples"), 32.f)));
	}
	if (Settings && !GIsEditor && !Settings->IsAntiAliasingTemporal() && AmbientOcclusionLookValue(TEXT("Noise"), 2.f) > 1.5f)
	{
		// a grain that moves every frame only smooths out over frames
		AOMaterial->SetScalarParameterValue(TEXT("Noise"), 1.f);
	}
	for (const TPair<FName, float>& C : AOChanged)
	{
		AOMaterial->SetScalarParameterValue(C.Key, C.Value);
	}
	if (AOColour.IsSet())
	{
		AOMaterial->SetVectorParameterValue(TEXT("ShadowColour"), AOColour.GetValue());
	}
	if (AOBoost != 1)
	{
		const float* Mine = AOChanged.Find(TEXT("Strength"));
		AOMaterial->SetScalarParameterValue(TEXT("Strength"), (Mine ? *Mine : AmbientOcclusionLookValue(TEXT("Strength"), 1.f)) * AmbientOcclusionBoosts()[AOBoost]);
	}
	// Stays in the list with no weight, so turning it on again costs nothing.
	for (FWeightedBlendable& B : Camera->PostProcessSettings.WeightedBlendables.Array)
	{
		if (B.Object == AOMaterial)
		{
			B.Weight = bAOOn && Quality > 0 ? 1.f : 0.f;
		}
	}
}

FString ANMMatchCamera::DescribeAmbientOcclusion() const
{
	if (!AOMaterial)
	{
		return FString::Printf(TEXT("none (%s)"), bAOAllowed ? TEXT("M_NM_AmbientOcclusion is not built") : TEXT("-NMNoAO"));
	}
	const auto Val = [this](const TCHAR* Parameter) { return AOMaterial->K2_GetScalarParameterValue(FName(Parameter)); };
	const FLinearColor Colour = AOMaterial->K2_GetVectorParameterValue(TEXT("ShadowColour"));
	const int32 Samples = FMath::RoundToInt(Val(TEXT("Samples")));
	const int32 Noise = FMath::Clamp(FMath::RoundToInt(Val(TEXT("Noise"))), 0, 2);
	const int32 Changed = AOChanged.Num() + (AOColour.IsSet() ? 1 : 0) + (AOBoost != 1 ? 1 : 0);
	return FString::Printf(TEXT("look %s (%s)%s: %s, strength %.2f (wrestlers x %.2f, crowd x %.2f), radius %.0f, contact %.2f at %.0f, contrast %.2f, bias %.2f, colour (%.2f, %.2f, %.2f), fade %.0f..%.0f, %d samples, noise %s%s"),
		*GetNameSafe(AOLook), *AOWhose, Changed ? *FString::Printf(TEXT(" + %d change(s) for this match"), Changed) : TEXT(""), bAOOn ? TEXT("on") : TEXT("off"),
		Val(TEXT("Strength")), Val(TEXT("WrestlerStrength")), Val(TEXT("CrowdStrength")), Val(TEXT("Radius")), Val(TEXT("ContactStrength")), Val(TEXT("ContactRadius")),
		Val(TEXT("Contrast")), Val(TEXT("Bias")), Colour.R, Colour.G, Colour.B, Val(TEXT("FadeStart")), Val(TEXT("FadeEnd")), Samples, AONoises[Noise],
		Val(TEXT("ShowOnly")) > 0.5f ? TEXT(", shown alone") : TEXT(""));
}

bool ANMMatchCamera::SetAmbientOcclusionValue(const FString& Name, const TArray<FString>& Values)
{
	const FString N = Name.ToLower();
	const bool bHave = Values.Num() > 0;
	const float V = bHave ? FCString::Atof(*Values[0]) : 0.f;
	const auto OnOff = [&](bool bDefault) { return !bHave ? bDefault : (Values[0].Equals(TEXT("on"), ESearchCase::IgnoreCase) || V != 0.f); };
	if (N == TEXT("reset")) { ResetAmbientOcclusion(); return true; }
	if (N == TEXT("on")) { bAOOn = OnOff(true); }
	else if (N == TEXT("off")) { bAOOn = false; }
	else if (N == TEXT("only") || N == TEXT("view")) { AOChanged.Add(TEXT("ShowOnly"), OnOff(!IsAmbientOcclusionShownAlone()) ? 1.f : 0.f); }
	else if (!bHave) { return false; }
	else if (N == TEXT("quality"))
	{
		int32 Q = FMath::Clamp(FCString::Atoi(*Values[0]), 0, 3);
		for (int32 I = 0; I < 4; ++I) { if (Values[0].Equals(AOQualities[I], ESearchCase::IgnoreCase)) { Q = I; } }
		AOChanged.Add(TEXT("Samples"), AOQualitySamples[Q]);
	}
	else if (N == TEXT("noise") && !FChar::IsDigit(Values[0][0]))
	{
		int32 Q = INDEX_NONE;
		for (int32 I = 0; I < 3; ++I) { if (Values[0].Equals(AONoises[I], ESearchCase::IgnoreCase)) { Q = I; } }
		if (Q == INDEX_NONE) { return false; }
		AOChanged.Add(TEXT("Noise"), float(Q));
	}
	else if ((N == TEXT("colour") || N == TEXT("color")) && Values.Num() >= 3)
	{
		AOColour = FLinearColor(FCString::Atof(*Values[0]), FCString::Atof(*Values[1]), FCString::Atof(*Values[2]), 1.f);
	}
	else
	{
		const FNMAOParam* Found = nullptr;
		for (const FNMAOParam& P : AOParams)
		{
			if (N == P.Console || N == FString(P.Parameter).ToLower()) { Found = &P; }
		}
		if (!Found) { return false; }
		AOChanged.Add(Found->Parameter, FMath::Clamp(V, Found->Min, Found->Max));
	}
	ApplyAmbientOcclusion();
	return true;
}

namespace
{
	// NMAO [<name> <value>... | reset]: show or change the ambient occlusion for this match.
	FAutoConsoleCommandWithWorldAndArgs GNMAOCmd(TEXT("NMAO"),
		TEXT("The ambient occlusion look. No arguments: prints which material instance the match plays and its values. NMAO <name> <value> changes one for this match: strength, wrestlers, crowd, radius, contact, contactradius, contrast, bias, fadestart, fadeend, quality, samples, noise, gain, colour r g b, on, off, only, reset. What stays is set in the instance"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ANMMatchCamera* Cam = nullptr;
			for (TActorIterator<ANMMatchCamera> It(World); It; ++It)
			{
				Cam = *It;
				break;
			}
			if (!Cam)
			{
				UE_LOG(LogNMCamera, Warning, TEXT("NMAO: no match camera here"));
				return;
			}
			if (Args.Num() > 0)
			{
				TArray<FString> Values = Args;
				Values.RemoveAt(0);
				if (!Cam->SetAmbientOcclusionValue(Args[0], Values))
				{
					UE_LOG(LogNMCamera, Warning, TEXT("NMAO: '%s' is not a value that can be set that way"), *FString::Join(Args, TEXT(" ")));
					return;
				}
			}
			UE_LOG(LogNMCamera, Log, TEXT("NMAO %s"), *Cam->DescribeAmbientOcclusion());
		}));
}

void ANMMatchCamera::ApplyVerticalFov(float Deg)
{
	if (Deg == AppliedVFov)
	{
		return;
	}
	AppliedVFov = Deg;
	const float HalfV = FMath::DegreesToRadians(Deg * 0.5f);
	Camera->SetFieldOfView(FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(HalfV) * 16.f / 9.f)));
}

void ANMMatchCamera::Setup(const UNMEngineConfig* InConfig, const TArray<ANMWrestler*>& InWrestlers, int32 InitialType)
{
	Config = InConfig;
	// -NMNoAO turns ambient occlusion off.
	bAOAllowed = !FParse::Param(FCommandLine::Get(), TEXT("NMNoAO"));
	if (AOMaterial)
	{
		const UObject* Old = AOMaterial;
		Camera->PostProcessSettings.WeightedBlendables.Array.RemoveAll([Old](const FWeightedBlendable& B) { return B.Object == Old; });
		AOMaterial = nullptr;
	}
	const UNMArenaData* Arena = ANMWorldSettings::ArenaOf(this);
	AOLook = (Arena && Arena->bOwnAmbientOcclusion) ? Arena->AmbientOcclusionMaterial.Get() : nullptr;
	AOWhose = AOLook ? TEXT("the arena's own") : TEXT("the game's");
	if (!AOLook && Config)
	{
		AOLook = Config->AmbientOcclusionMaterial.LoadSynchronous();
	}
	if (!AOLook)
	{
		AOLook = LoadObject<UMaterialInterface>(nullptr, NMAmbientOcclusion::DefaultLook(), nullptr, LOAD_NoWarn);
	}
	if (!AOLook)
	{
		AOLook = LoadObject<UMaterialInterface>(nullptr, NMAmbientOcclusion::BaseMaterial(), nullptr, LOAD_NoWarn);
		AOWhose = TEXT("no instance found: the material's own defaults");
	}
	if (bAOAllowed && AOLook)
	{
		AOMaterial = UMaterialInstanceDynamic::Create(AOLook, this);
		Camera->PostProcessSettings.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, AOMaterial));
	}
	for (TObjectIterator<UCrowdVATComponent> It; It; ++It)
	{
		if (It->GetWorld() == GetWorld())
		{
			It->SetRenderCustomDepth(true);
			It->SetCustomDepthStencilValue(NMStencil::Crowd);
		}
	}
	ResetAmbientOcclusion();
	UE_LOG(LogNMCamera, Log, TEXT("NMAO %s"), *DescribeAmbientOcclusion());
	Wrestlers.Reset();
	for (ANMWrestler* W : InWrestlers)
	{
		Wrestlers.Add(W);
	}
	// -NMNoMoveCam: every camera request reads as 0.
	bMoveCams = !FParse::Param(FCommandLine::Get(), TEXT("NMNoMoveCam"));
	ActiveType = Types.IsValidIndex(InitialType) ? InitialType : 0;
	Types[ActiveType]->Reset();
	BlendTotal = BlendStep = 0;
	StepCamera(true);
	ApplyPose(1.f);
}

FString ANMMatchCamera::GetCameraTypeName(int32 Index) const
{
	return Types.IsValidIndex(Index) ? FString(Types[Index]->GetName()) : FString();
}

int32 ANMMatchCamera::FindCameraType(const FString& IdOrIndex) const
{
	for (int32 I = 0; I < Types.Num(); ++I)
	{
		if (IdOrIndex.Equals(Types[I]->GetId(), ESearchCase::IgnoreCase) || IdOrIndex.Equals(Types[I]->GetName(), ESearchCase::IgnoreCase))
		{
			return I;
		}
	}
	return IdOrIndex.IsNumeric() && Types.IsValidIndex(FCString::Atoi(*IdOrIndex)) ? FCString::Atoi(*IdOrIndex) : INDEX_NONE;
}

void ANMMatchCamera::SetCameraType(int32 Index, int32 BlendUpdates)
{
	if (!Types.IsValidIndex(Index) || Index == ActiveType)
	{
		return;
	}
	BlendFrom = LastShown;
	ActiveType = Index;
	Types[ActiveType]->Reset();
	BlendTotal = BlendUpdates;
	BlendStep = 0;
	StepCamera(true);
	UE_LOG(LogNMCamera, Log, TEXT("NMCAMTYPE %s (blend %d updates)"), Types[ActiveType]->GetId(), BlendUpdates);
}

FVector ANMMatchCamera::HipPosition(const ANMWrestler* W) const
{
	USkeletalMeshComponent* Mesh = W->FindComponentByClass<USkeletalMeshComponent>();
	const int32 Bone = Mesh ? Mesh->GetBoneIndex(TEXT("pelvis")) : INDEX_NONE;
	if (Mesh && Mesh->HandleExistingParallelEvaluationTask(true, true))
	{
		// Wait for this frame's pose: at an anim switch an earlier read would be off by a frame.
		static const bool bLogWait = FParse::Param(FCommandLine::Get(), TEXT("NMLogCam"));
		UE_CLOG(bLogWait, LogNMCamera, Log, TEXT("NMCAM %s: waited for the pose's evaluation before the hip sample"), *W->GetName());
	}
	return NM::Frame().WorldToLocal(Bone != INDEX_NONE ? FVector(Mesh->GetBoneLocation(TEXT("pelvis"))) : W->GetFocusPoint());
}

void ANMMatchCamera::StepCamera(bool bCut)
{
	if (!Config)
	{
		return;
	}
	UpdateCameraRing();
	NM::FRingScope RingScope(CamRing);
	FNMCameraContext C;
	if (!BuildContext(C))
	{
		return;
	}
	if (bCutNext)
	{
		bCutNext = false;
		const bool bEased = bAreaChangeNext && Types[ActiveType]->ResetForAreaChange();
		if (!bEased)
		{
			Types[ActiveType]->Reset();
			bCut = true;
		}
		bAreaChangeNext = false;
		BlendStep = BlendTotal;
	}
	Types[ActiveType]->Step(C, bCut);
	if (!bCut && BlendStep < BlendTotal)
	{
		++BlendStep;
	}
}

void ANMMatchCamera::SetWrestlers(const TArray<ANMWrestler*>& InWrestlers)
{
	Wrestlers.Reset();
	for (ANMWrestler* W : InWrestlers)
	{
		Wrestlers.Add(W);
	}
}

bool ANMMatchCamera::BuildContext(FNMCameraContext& C) const
{
	C.Config = Config;
	for (const TWeakObjectPtr<ANMWrestler>& W : Wrestlers)
	{
		// A wrestler 14 m away would zoom the camera out to a speck.
		if (W.IsValid() && W->GetRing() == CamRing)
		{
			C.Wrestlers.Add(W.Get());
			C.Hips.Add(HipPosition(W.Get()));
			C.Slots.Add(W->GetSlot());
			C.Lost.Add(W->IsLost() || W->IsHidden());
		}
	}
	if (C.Hips.Num() < 1)
	{
		return false;
	}
	const ANMReferee* Ref = ANMReferee::Get(this);
	C.CameraWord = Ref ? Ref->GetCameraWord() : 0;
	C.bHudLocked = Ref && Ref->IsHudLocked();
	C.bReplay = Ref && Ref->IsReplayPlaying();
	C.bMoveCams = bMoveCams;
	C.bCage = Ref && Ref->GetRules().IsCage();
	C.bWideCamera = bWideCamera;
	C.bForceWide = bForceWide;
	C.bRumble = bRumbleCamera;
	C.bThreeWay = bThreeWayCamera;
	C.bFrameAll = bFrameAll;
	C.bCountAll = bCountAll;
	C.bDefJamCuts = bDefJamCuts;
	C.Venue = Venue;
	C.AreaCam = bAreaCam ? &AreaCam : nullptr;
	return true;
}

void ANMMatchCamera::SetArea(const FNMAreaCamera* InArea, int32 InVenue, bool bAreaChange)
{
	bAreaCam = InArea != nullptr;
	if (InArea)
	{
		AreaCam = *InArea;
	}
	Venue = InVenue;
	bCutNext = true;
	bAreaChangeNext = bAreaChange;
	UE_LOG(LogNMCamera, Log, TEXT("NMCAM venue %d: %s"), Venue, bAreaCam ? *UEnum::GetValueAsString(AreaCam.Form) : TEXT("the ring's cameras"));
}

bool ANMMatchCamera::AreDefJamCutsActive() const
{
	return bDefJamCuts && Types.IsValidIndex(ActiveType) && FCString::Stricmp(Types[ActiveType]->GetId(), TEXT("djv")) == 0;
}

void ANMMatchCamera::OnCameraShakeNotify(float Damage)
{
	if (Types[ActiveType]->OnCameraShakeNotify(Damage))
	{
		return;
	}
	ShakeOff = Damage / 60.f * -4.f - 1.f;
	ShakeLimit = -(ShakeOff * 0.7f);
	ShakeRate = -(ShakeOff * 0.5f);
	ShakeTime = 0.f;
	bShake = true;
	UE_LOG(LogNMCamera, Log, TEXT("NMCAM shake damage %.1f"), Damage);
}

void ANMMatchCamera::StepSharedShake(float DeltaSeconds)
{
	PrevShakeLift = ShakeLift;
	if (!bShake)
	{
		ShakeLift = 0.f;
		return;
	}
	ShakeTime += DeltaSeconds;
	while (bShake && ShakeTime >= 1.f / 60.f)
	{
		ShakeTime -= 1.f / 60.f;
		ShakeOff += ShakeRate;
		if (FMath::Abs(ShakeLimit) <= FMath::Abs(ShakeOff))
		{
			ShakeOff = ShakeLimit * 0.7f;
			ShakeRate = -(ShakeRate * 0.7f);
			ShakeLimit = -ShakeOff;
		}
		if (FMath::Abs(ShakeLimit) < 0.1f)
		{
			bShake = false;
			ShakeOff = 0.f;
		}
	}
	ShakeLift = ShakeOff * (98.f / 10.56f);
}

void ANMMatchCamera::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bFramePending || !Config)
	{
		return;
	}
	bFramePending = false;
	if (Types[ActiveType]->RunsOnRenderedFrames())
	{
		{
			NM::FRingScope RingScope(CamRing);
			FNMCameraContext C;
			if (BuildContext(C))
			{
				Types[ActiveType]->OnRenderedFrame(C, DeltaSeconds);
			}
		}
		ApplyPose(PendingAlpha);
	}
}

void ANMMatchCamera::UpdateCamera(float Alpha)
{
	if (Types[ActiveType]->RunsOnRenderedFrames())
	{
		bFramePending = true;
		PendingAlpha = Alpha;
		return;
	}
	ApplyPose(Alpha);
}

void ANMMatchCamera::ApplyPose(float Alpha)
{
	FNMCameraPose P = Types[ActiveType]->GetPose(Alpha);
	if (BlendStep < BlendTotal)
	{
		const float W = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((BlendStep + Alpha) / float(BlendTotal), 0.f, 1.f));
		P.Eye = FMath::Lerp(BlendFrom.Eye, P.Eye, W);
		P.Target = FMath::Lerp(BlendFrom.Target, P.Target, W);
		P.Roll = FMath::Lerp(BlendFrom.Roll, P.Roll, W);
		P.VerticalFov = FMath::Lerp(BlendFrom.VerticalFov, P.VerticalFov, W);
	}
	LastShown = P;
	ApplyVerticalFov(P.VerticalFov);
	StepSharedShake(GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f);
	const FVector Lift(0.f, 0.f, ShakeLift);
	const FVector E = (bFixed ? FixedEye : P.Eye) + Lift;
	const FVector T = (bFixed ? FixedTarget : P.Target) + Lift;
	const NM::FRingFrame F = NM::FrameOf(CamRing);
	FVector WE = F.LocalToWorld(E), WT = F.LocalToWorld(T);
	// -NMFaceCam=<slot> [-NMFaceCamDist=<cm>]: the view on that wrestler's face.
	static float FaceCamDist = 70.f;
	static bool bFaceCamRead = false;
	if (!bFaceCamRead)
	{
		bFaceCamRead = true;
		int32 Slot = 0;
		if (FParse::Value(FCommandLine::Get(), TEXT("NMFaceCam="), Slot))
		{
			CVarFaceCam->Set(Slot);
		}
		FParse::Value(FCommandLine::Get(), TEXT("NMFaceCamDist="), FaceCamDist);
	}
	const int32 FaceCam = CVarFaceCam.GetValueOnGameThread();
	if (FaceCam > 0 && Wrestlers.IsValidIndex(FaceCam - 1) && Wrestlers[FaceCam - 1].IsValid())
	{
		if (const USkeletalMeshComponent* Body = Wrestlers[FaceCam - 1]->GetBodyMesh())
		{
			const FVector Head = Body->GetSocketLocation(TEXT("head"));
			FVector Fwd = Body->GetComponentTransform().TransformVectorNoScale(FVector(0.f, -1.f, 0.f));   // A wrestler faces -Y in component space.
			Fwd.Z = 0.f;
			Fwd = Fwd.GetSafeNormal();
			WT = Head + FVector(0.f, 0.f, 12.f);
			WE = WT + Fwd * FaceCamDist;
		}
	}
	FRotator Rot = (WT - WE).Rotation();
	Rot.Roll = bFixed ? 0.f : P.Roll;
	SetActorLocationAndRotation(WE, Rot);
	// -NMLogCam: the view of every rendered frame.
	static const bool bLogFrames = FParse::Param(FCommandLine::Get(), TEXT("NMLogCam"));
	if (bLogFrames)
	{
		const float Dt = GetWorld()->GetDeltaSeconds();
		LogClock += Dt;
		UE_LOG(LogNMCamera, Log, TEXT("NMCAMF %d t %.4f dt %.4f eye %.2f %.2f %.2f tgt %.2f %.2f %.2f fov %.2f yaw %.3f pitch %.3f"),
			++LogFrame, LogClock, Dt, WE.X, WE.Y, WE.Z, WT.X, WT.Y, WT.Z, P.VerticalFov, Rot.Yaw, Rot.Pitch);
	}
}

void ANMMatchCamera::UpdateCameraRing()
{
	const ANMWrestler* W0 = Wrestlers.Num() > 0 ? Wrestlers[0].Get() : nullptr;
	const ANMRingActor* R = W0 ? W0->GetRing() : nullptr;
	if (R == CamRing)
	{
		return;
	}
	const NM::FRingFrame From = CamRing ? CamRing->GetRingFrame() : NM::FRingFrame();
	const NM::FRingFrame To = R ? R->GetRingFrame() : NM::FRingFrame();
	Types[ActiveType]->ExpressInFrame(From, To);
	for (FVector* V : { &BlendFrom.Eye, &BlendFrom.Target, &LastShown.Eye, &LastShown.Target })
	{
		*V = To.WorldToLocal(From.LocalToWorld(*V));
	}
	CamRing = R;
}
