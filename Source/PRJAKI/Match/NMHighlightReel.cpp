#include "Match/NMHighlightReel.h"
#include "FX/NMMatchFxData.h"

#include "Camera/NMMatchCamera.h"
#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchPlayerController.h"
#include "Match/NMReplay.h"
#include "Wrestler/NMWrestler.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/TextBlock.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMReel, Log, All);

namespace
{
	namespace Btn
	{
		constexpr int32 A = 1, B = 2, X = 4, Y = 8, LB = 0x10, RB = 0x20, View = 0x40, Menu = 0x80, L3 = 0x100, R3 = 0x200, DLeft = 0x400, DDown = 0x800;
	}
	constexpr float Deadzone = 0.25f;
	constexpr float Aspect = 16.f / 9.f;
	constexpr float MinFov = 2.f, MaxFov = 60.f;
	constexpr float RadPerFrame = 0.005f;
	constexpr float MaxPitch = 89.f;
	constexpr int32 MinRecords = 21;

	const TCHAR* const LockBones[5] = { TEXT("pelvis"), TEXT("chest"), TEXT("head"), TEXT("hand.R"), TEXT("foot.R") };
	FVector PresetEye(int32 I)
	{
		const TArray<FVector>& L = UNMMoveCamerasData::Get().ReelRingsideEyes;
		return L.IsValidIndex(I) ? L[I] : FVector(480.f, -180.f, 220.f);
	}

	inline float Dead(float V) { return FMath::Abs(V) < Deadzone ? 0.f : V; }
	inline float VerticalToHorizontal(float V) { return FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(V * 0.5f)) * Aspect)); }
	inline float HorizontalToVertical(float H) { return FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(H * 0.5f)) / Aspect)); }
}

bool UNMHighlightWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return true;
	}
	Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("NMReel"));
	WidgetTree->RootWidget = Root;
	const auto Anchored = [this](UWidget* W, const FVector2D& Pos, const FVector2D& Size)
	{
		UCanvasPanelSlot* S = Root->AddChildToCanvas(W);
		S->SetAnchors(FAnchors(0.5f, 1.f));
		S->SetAlignment(FVector2D(0.5f, 1.f));
		S->SetPosition(Pos);
		S->SetSize(Size);
	};
	BarBack = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	BarBack->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.6f));
	Anchored(BarBack, FVector2D(0.f, -64.f), FVector2D(800.f, 8.f));
	BarFill = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	BarFill->SetColorAndOpacity(FLinearColor(1.f, 0.55f, 0.02f, 1.f));
	Anchored(BarFill, FVector2D(0.f, -64.f), FVector2D(0.f, 8.f));
	StatusText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Anchored(StatusText, FVector2D(0.f, -76.f), FVector2D(800.f, 26.f));
	HintText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Anchored(HintText, FVector2D(0.f, -14.f), FVector2D(1240.f, 44.f));
	for (UTextBlock* T : { StatusText.Get(), HintText.Get() })
	{
		FSlateFontInfo Font = T->GetFont();
		Font.Size = T == StatusText ? 18 : 14;
		T->SetFont(Font);
		T->SetJustification(ETextJustify::Center);
		T->SetShadowOffset(FVector2D(1.f, 1.f));
		T->SetShadowColorAndOpacity(FLinearColor::Black);
		T->SetAutoWrapText(true);
	}
	return true;
}

void UNMHighlightWidget::Show(bool bVisible, float Progress, const FString& Status, const FString& Hints)
{
	if (Root)
	{
		Root->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (!bVisible)
	{
		return;
	}
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(BarFill->Slot))
	{
		const float W = 800.f * FMath::Clamp(Progress, 0.f, 1.f);
		S->SetSize(FVector2D(W, 8.f));
		S->SetPosition(FVector2D(-400.f + W * 0.5f, -64.f));
	}
	StatusText->SetText(FText::FromString(Status));
	HintText->SetText(FText::FromString(Hints));
}

void UNMHighlightReel::Setup(ANMMatchGameMode* InGM, UNMInstantReplay* InReplay, const TArray<ANMWrestler*>& InWrestlers)
{
	GM = InGM;
	Replay = InReplay;
	Wrestlers.Reset();
	for (ANMWrestler* W : InWrestlers)
	{
		Wrestlers.Add(W);
	}
}

bool UNMHighlightReel::CanOpen() const
{
	return Replay && Replay->ReelCount() >= MinRecords;
}

void UNMHighlightReel::Open()
{
	if (bOpen || !CanOpen() || !GM)
	{
		return;
	}
	UWorld* World = GM->GetWorld();
	APlayerController* PC = UGameplayStatics::GetPlayerController(GM, 0);
	if (!PC || !PC->PlayerCameraManager)
	{
		return;
	}
	if (!Camera)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Camera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, Params);
		UCameraComponent* C = Camera->GetCameraComponent();
		C->bConstrainAspectRatio = false;
		C->bOverrideAspectRatioAxisConstraint = true;
		C->AspectRatioAxisConstraint = EAspectRatioAxisConstraint::AspectRatio_MaintainYFOV;
		C->SetAspectRatio(Aspect);
		NMNeutralPostProcess(C->PostProcessSettings);
		C->PostProcessBlendWeight = 1.f;
	}
	if (!Widget)
	{
		Widget = CreateWidget<UNMHighlightWidget>(PC, UNMHighlightWidget::StaticClass());
		if (Widget)
		{
			Widget->AddToViewport(50);
		}
	}
	EntryEye = Eye = PC->PlayerCameraManager->GetCameraLocation();
	const FRotator Rot = PC->PlayerCameraManager->GetCameraRotation();
	Yaw = Rot.Yaw;
	Pitch = FMath::Clamp(FRotator::NormalizeAxis(Rot.Pitch), -MaxPitch, MaxPitch);
	Roll = 0.f;
	EntryFov = Fov = FMath::Clamp(HorizontalToVertical(PC->PlayerCameraManager->GetFOVAngle()), MinFov, MaxFov);
	Pos = 0.f;
	bPlaying = false;
	bReverse = bSlow = false;
	bManual = false;
	bHudOn = true;
	AutoMode = AutoTarget = 0;
	Lock = -1;
	bLastCut = true;
	ScrubTicks = 0;
	PrevHeld = 0x7FFFFFFF;
	bCloseRequested = false;
	bOpen = true;
	for (ANMWrestler* W : Wrestlers)
	{
		if (W)
		{
			W->SaveReelPresentation();
		}
	}
	Replay->BeginReel();
	PC->SetViewTarget(Camera);
	UE_LOG(LogNMReel, Log, TEXT("NMREEL open: %d records"), Replay->ReelCount());
	ReelFrame = 0;
	ProbeCmds.Reset();
	bLogFrames = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
	FString CmdList;
	TArray<FString> Parts;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMReelCmds="), CmdList, false) && CmdList.ParseIntoArray(Parts, TEXT(";")) > 0)
	{
		for (const FString& Part : Parts)
		{
			FString At, Cmd;
			if (Part.Split(TEXT(":"), &At, &Cmd))
			{
				ProbeCmds.Emplace(FCString::Atoi(*At), Cmd.Replace(TEXT("~"), TEXT(" ")));
			}
		}
	}
}

void UNMHighlightReel::Close()
{
	if (!bOpen)
	{
		return;
	}
	bOpen = false;
	bCloseRequested = false;
	for (ANMWrestler* W : Wrestlers)
	{
		if (W && W->GetBodyMesh())
		{
			W->GetBodyMesh()->SetVisibility(true, true);
		}
	}
	Replay->EndReel();
	for (ANMWrestler* W : Wrestlers)
	{
		if (W)
		{
			W->RestoreReelPresentation();
		}
	}
	if (Widget)
	{
		Widget->Show(false, 0.f, FString(), FString());
	}
	UE_LOG(LogNMReel, Log, TEXT("NMREEL close"));
}

void UNMHighlightReel::SetProbe(float LX, float LY, float RX, float RY, float LT, float RT, int32 Buttons)
{
	bProbe = LX > -2.f;
	ProbePad.LX = LX;
	ProbePad.LY = LY;
	ProbePad.RX = RX;
	ProbePad.RY = RY;
	ProbePad.LT = LT;
	ProbePad.RT = RT;
	ProbePad.Held = Buttons;
}

UNMHighlightReel::FPad UNMHighlightReel::ReadPad()
{
	FPad P;
	APlayerController* PC = UGameplayStatics::GetPlayerController(GM, 0);
	if (bProbe)
	{
		P = ProbePad;
	}
	else if (PC)
	{
		const auto Key = [PC](const FKey& K) { return PC->IsInputKeyDown(K); };
		const auto Axis = [PC](const FKey& K) { return PC->GetInputAnalogKeyState(K); };
		const auto Bit = [&](const FKey& Pad, const FKey& Board, int32 B) { P.Held |= Key(Pad) || Key(Board) ? B : 0; };
		P.LX = Dead(Axis(EKeys::Gamepad_LeftX)) + (Key(EKeys::D) ? 1.f : 0.f) - (Key(EKeys::A) ? 1.f : 0.f);
		P.LY = Dead(Axis(EKeys::Gamepad_LeftY)) + (Key(EKeys::W) ? 1.f : 0.f) - (Key(EKeys::S) ? 1.f : 0.f);
		P.RX = Dead(Axis(EKeys::Gamepad_RightX)) + (Key(EKeys::Right) ? 1.f : 0.f) - (Key(EKeys::Left) ? 1.f : 0.f);
		P.RY = Dead(Axis(EKeys::Gamepad_RightY)) + (Key(EKeys::Up) ? 1.f : 0.f) - (Key(EKeys::Down) ? 1.f : 0.f);
		P.LT = FMath::Max(Axis(EKeys::Gamepad_LeftTriggerAxis), Key(EKeys::Q) ? 1.f : 0.f);
		P.RT = FMath::Max(Axis(EKeys::Gamepad_RightTriggerAxis), Key(EKeys::E) ? 1.f : 0.f);
		Bit(EKeys::Gamepad_FaceButton_Bottom, EKeys::J, Btn::A);
		Bit(EKeys::Gamepad_FaceButton_Right, EKeys::Escape, Btn::B);
		Bit(EKeys::Gamepad_FaceButton_Left, EKeys::K, Btn::X);
		Bit(EKeys::Gamepad_FaceButton_Top, EKeys::I, Btn::Y);
		Bit(EKeys::Gamepad_LeftShoulder, EKeys::U, Btn::LB);
		Bit(EKeys::Gamepad_RightShoulder, EKeys::O, Btn::RB);
		Bit(EKeys::Gamepad_Special_Left, EKeys::Tab, Btn::View);
		Bit(EKeys::Gamepad_Special_Right, EKeys::Enter, Btn::Menu);
		Bit(EKeys::Gamepad_LeftThumbstick, EKeys::Z, Btn::L3);
		Bit(EKeys::Gamepad_RightThumbstick, EKeys::C, Btn::R3);
		Bit(EKeys::Gamepad_DPad_Left, EKeys::Comma, Btn::DLeft);
		Bit(EKeys::Gamepad_DPad_Down, EKeys::Period, Btn::DDown);
	}
	P.Pressed = P.Held & ~PrevHeld;
	PrevHeld = P.Held;
	return P;
}

void UNMHighlightReel::Tick(float DeltaSeconds)
{
	if (!bOpen)
	{
		return;
	}
	while (ProbeCmds.Num() > 0 && ProbeCmds[0].Key <= ReelFrame)
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(GM, 0))
		{
			PC->ConsoleCommand(ProbeCmds[0].Value);
		}
		ProbeCmds.RemoveAt(0);
	}
	if (bLogFrames && ReelFrame % 30 == 0)
	{
		UE_LOG(LogNMReel, Log, TEXT("NMREEL f%d pos %.1f %s manual %d lock %d eye %.0f %.0f %.0f yaw %.1f pitch %.1f roll %.1f fov %.2f"), ReelFrame, Pos, bPlaying ? TEXT("play") : TEXT("stop"), bManual ? 1 : 0, Lock, Eye.X, Eye.Y, Eye.Z, Yaw, Pitch, Roll, Fov);
	}
	++ReelFrame;
	// the reel's numbers are per 30 Hz frame: scaled to the rendered frame
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	const float Frames = Dt * 30.f;
	const FPad P = ReadPad();
	if (!bManual && (P.Pressed & Btn::B))
	{
		bCloseRequested = true;
		return;
	}
	if (P.Pressed & Btn::R3)
	{
		if (!bManual)
		{
			EnterManual();
		}
		else
		{
			bManual = false;
			bHudOn = true;
			Lock = -1;
		}
	}
	if (P.Pressed & Btn::View && !bManual)
	{
		bHudOn = !bHudOn;
	}
	StepPlayback(P, Frames);
	if (bManual)
	{
		StepManualCamera(P, Frames);
	}
	else
	{
		StepAutoCamera(Frames);
	}
	Replay->PresentReel(Pos, Dt, bLastCut);
	ApplyView();
	HideBodiesNearCamera();
	UpdateHud();
}

void UNMHighlightReel::StepPlayback(const FPad& P, float Frames)
{
	const float Last = float(Replay->ReelCount() - 1);
	if ((P.Pressed & Btn::A && !bManual) || (P.Pressed & Btn::Menu))
	{
		const bool bAtEnd = bReverse ? Pos <= 0.f : Pos >= Last;
		bPlaying = !bPlaying || bAtEnd;
		if (bAtEnd)
		{
			Pos = bReverse ? Last : 0.f;
		}
	}
	if (!bManual)
	{
		if (P.Pressed & Btn::DLeft)
		{
			bReverse = !bReverse;
		}
		if (P.Pressed & Btn::DDown)
		{
			bSlow = !bSlow;
		}
		if (P.Pressed & Btn::X)
		{
			AutoMode = (AutoMode + 1) % 5;
		}
		if (P.Pressed & Btn::Y)
		{
			AutoTarget = (AutoTarget + 1) % 3;
		}
	}
	bLastCut = false;
	const int32 Scrub = bManual ? 0 : (P.RT > 0.5f ? 1 : P.LT > 0.5f ? -1 : 0);
	if (Scrub != 0)
	{
		// digital: fires every 4th tick, accelerating to +-3.4 frames a tick
		bPlaying = false;
		bLastCut = true;
		ScrubAcc += Frames;
		if (ScrubTicks == 0 || ScrubAcc >= 4.f)
		{
			ScrubAcc = FMath::Max(0.f, ScrubAcc - 4.f);
			++ScrubTicks;
			ScrubVel = ScrubTicks <= 2 ? float(Scrub) : float(Scrub) * 1.7f + ScrubVel * 0.5f;
			Pos += ScrubTicks <= 2 ? ScrubVel : 0.f;
		}
		if (ScrubTicks > 2)
		{
			Pos += ScrubVel * Frames;
		}
	}
	else
	{
		ScrubTicks = 0;
		ScrubAcc = 0.f;
		ScrubVel = 0.f;
	}
	if (bPlaying)
	{
		bLastCut = bReverse;
		Pos += (bReverse ? -1.f : 1.f) * (bSlow ? 0.5f : 1.f) * Frames;
	}
	if (Pos <= 0.f || Pos >= Last)
	{
		Pos = FMath::Clamp(Pos, 0.f, Last);
		if (bPlaying && (bReverse ? Pos <= 0.f : Pos >= Last))
		{
			bPlaying = false;
		}
	}
}

FVector UNMHighlightReel::TargetPoint() const
{
	FVector Sum = FVector::ZeroVector;
	int32 N = 0;
	for (int32 I = 0; I < Wrestlers.Num() && I < 2; ++I)
	{
		if ((AutoTarget == 0 || AutoTarget == I + 1) && Wrestlers[I] && Wrestlers[I]->GetBodyMesh())
		{
			Sum += Wrestlers[I]->GetBodyMesh()->GetBoneLocation(TEXT("pelvis"));
			++N;
		}
	}
	return N > 0 ? Sum / float(N) : FVector(0.f, 0.f, 120.f);
}

FVector UNMHighlightReel::LockPoint() const
{
	const int32 Who = Lock / 5, Node = Lock % 5;
	if (Wrestlers.IsValidIndex(Who) && Wrestlers[Who] && Wrestlers[Who]->GetBodyMesh())
	{
		return Wrestlers[Who]->GetBodyMesh()->GetBoneLocation(LockBones[Node]);
	}
	return FVector(0.f, 0.f, 120.f);
}

void UNMHighlightReel::StepAutoCamera(float Frames)
{
	const FVector WantEye = AutoMode == 0 ? EntryEye : PresetEye(AutoMode - 1);
	const float Ease = 1.f - FMath::Pow(0.85f, Frames);
	Eye = FMath::Lerp(Eye, WantEye, Ease);
	const FRotator Look = (TargetPoint() - Eye).Rotation();
	Yaw += FMath::FindDeltaAngleDegrees(Yaw, Look.Yaw) * Ease;
	Pitch += (FRotator::NormalizeAxis(Look.Pitch) - Pitch) * Ease;
	Roll += (0.f - Roll) * Ease;
	Fov = FMath::Lerp(Fov, AutoMode == 0 ? EntryFov : 28.f, Ease);
}

float UNMHighlightReel::CameraSpeed() const
{
	return 1.f + 4.f * FMath::Clamp(Fov / 20.f, 0.f, 1.f);
}

void UNMHighlightReel::EnterManual()
{
	bManual = true;
	bPlaying = false;
	bHudOn = false;
	ManualHint = 6.f;
	Lock = -1;
	RiseVel = 0.f;
	PrevTrigger = 0;
	FovRate = 0.01f;
}

void UNMHighlightReel::ResetManual()
{
	const bool bHud = bHudOn;
	bManual = false;
	Eye = AutoMode == 0 ? EntryEye : PresetEye(AutoMode - 1);
	const FRotator Look = (TargetPoint() - Eye).Rotation();
	Yaw = Look.Yaw;
	Pitch = FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch), -MaxPitch, MaxPitch);
	Roll = 0.f;
	Fov = AutoMode == 0 ? EntryFov : 28.f;
	EnterManual();
	bHudOn = bHud;
}

void UNMHighlightReel::StepManualCamera(const FPad& P, float Frames)
{
	if (P.Pressed & Btn::L3)
	{
		ResetManual();
		return;
	}
	if (P.Pressed & Btn::A)
	{
		const int32 Count = FMath::Min(Wrestlers.Num(), 2) * 5;
		Lock = Lock + 1 >= Count ? -1 : Lock + 1;
		LockBlend = 0.f;
		AimOffset = FVector::ZeroVector;
		if (Lock >= 0)
		{
			OrbitDist = FMath::Max(10.f, FVector::Dist(Eye, LockPoint()));
			LockFrom = Eye + FRotator(Pitch, Yaw, 0.f).Vector() * OrbitDist;
		}
	}
	const float S = CameraSpeed();
	const float Rad = RadPerFrame * Frames;
	const float Deg = FMath::RadiansToDegrees(Rad);
	const bool bWider = (P.Held & Btn::B) != 0, bNarrower = (P.Held & Btn::Y) != 0;
	if (bWider != bNarrower)
	{
		Fov = FMath::Clamp(Fov + (bWider ? FovRate : -FovRate) * Frames, MinFov, MaxFov);
		FovRate = FMath::Min(0.5f, FovRate * FMath::Pow(1.05f, Frames));
	}
	else
	{
		FovRate = 0.01f;
	}
	if (P.Held & Btn::View)
	{
		if ((P.Held & Btn::LB) && (P.Held & Btn::RB))
		{
			Roll = 0.f;
		}
		else if (P.Held & Btn::LB)
		{
			Roll -= Deg;
		}
		else if (P.Held & Btn::RB)
		{
			Roll += Deg;
		}
	}
	if (Lock >= 0)
	{
		LockBlend = FMath::Min(1.f, LockBlend + 0.05f * Frames);
		OrbitDist = FMath::Max(10.f, OrbitDist + (P.LT - P.RT) * 6.f * S * Frames);
		Yaw += -P.LX * Deg * S;
		Pitch = FMath::Clamp(Pitch + P.LY * Deg * S, -MaxPitch, MaxPitch);
		const FRotator View(Pitch, Yaw, 0.f);
		AimOffset += (FRotationMatrix(View).GetUnitAxis(EAxis::Y) * P.RX + FRotationMatrix(View).GetUnitAxis(EAxis::Z) * P.RY) * S * Frames;
		const FVector Aim = FMath::Lerp(LockFrom, LockPoint(), LockBlend) + AimOffset;
		Eye = Aim - View.Vector() * OrbitDist;
		return;
	}
	const FRotator View(Pitch, Yaw, 0.f);
	Eye += (FRotationMatrix(View).GetUnitAxis(EAxis::Y) * P.LX + View.Vector() * P.LY) * S * Frames;
	Yaw += P.RX * Deg * S;
	Pitch = FMath::Clamp(Pitch + P.RY * Deg * S, -MaxPitch, MaxPitch);
	const float Trigger = P.RT - P.LT;
	const int32 Dir = Trigger > 0.05f ? 1 : Trigger < -0.05f ? -1 : 0;
	if (Dir != 0)
	{
		if (Dir != PrevTrigger)
		{
			RiseVel = 0.f;
		}
		RiseVel = FMath::Clamp(RiseVel + S * 0.11f * Trigger * Frames, -4.8f * S, 4.8f * S);
	}
	else
	{
		RiseVel *= FMath::Pow(0.9f, Frames);
		if (FMath::Abs(RiseVel) <= 0.009f)
		{
			RiseVel = 0.f;
		}
	}
	PrevTrigger = Dir;
	Eye.Z += RiseVel * Frames;
}

void UNMHighlightReel::ApplyView()
{
	UCameraComponent* C = Camera ? Camera->GetCameraComponent() : nullptr;
	if (C)
	{
		Camera->SetActorLocationAndRotation(Eye, FRotator(Pitch, Yaw, Roll));
		C->SetFieldOfView(VerticalToHorizontal(Fov));
	}
}

void UNMHighlightReel::HideBodiesNearCamera()
{
	// a body the camera is inside would fill the screen
	for (ANMWrestler* W : Wrestlers)
	{
		USkeletalMeshComponent* M = W ? W->GetBodyMesh() : nullptr;
		if (M)
		{
			const bool bNear = FVector::DistSquared(Eye, M->GetBoneLocation(TEXT("pelvis"))) < 2500.f || FVector::DistSquared(Eye, M->GetBoneLocation(TEXT("head"))) < 2500.f;
			if (M->IsVisible() == bNear)
			{
				M->SetVisibility(!bNear, true);
			}
		}
	}
}

void UNMHighlightReel::UpdateHud()
{
	if (!Widget)
	{
		return;
	}
	const int32 Count = Replay->ReelCount();
	const float Seconds = Pos / 30.f, Total = float(Count - 1) / 30.f;
	if (bManual)
	{
		if (ManualHint > 0.f)
		{
			ManualHint -= GM->GetWorld()->GetDeltaSeconds();
			Widget->Show(true, Total > 0.f ? Pos / float(Count - 1) : 0.f, TEXT("FREE CAMERA"),
				TEXT("L stick move    R stick look    LT RT down / up    View + LB RB dutch angle (both: level)    B Y wider / narrower    A lock on    L3 reset    Menu play / pause    R3 leave"));
		}
		else
		{
			Widget->Show(false, 0.f, FString(), FString());
		}
		return;
	}
	static const TCHAR* const Views[5] = { TEXT("Match view"), TEXT("Ringside 1"), TEXT("Ringside 2"), TEXT("Ringside 3"), TEXT("Ringside 4") };
	static const TCHAR* const Targets[3] = { TEXT("both"), TEXT("wrestler 1"), TEXT("wrestler 2") };
	const FString Status = FString::Printf(TEXT("%s %.1f / %.1f s   %s%s   %s, on %s"), bPlaying ? TEXT("PLAY") : TEXT("PAUSE"), Seconds, Total, bReverse ? TEXT("reverse ") : TEXT(""),
		bSlow ? TEXT("1/2") : TEXT("1x"), Views[AutoMode], Targets[AutoTarget]);
	Widget->Show(bHudOn, Total > 0.f ? Pos / float(Count - 1) : 0.f, Status,
		TEXT("A play / pause    LT RT scrub    D-pad left reverse    D-pad down slow    X view    Y target    R3 free camera    View hide    B back"));
}
