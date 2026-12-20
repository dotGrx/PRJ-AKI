#include "Match/NMMatchPlayerController.h"
#include "Match/NMHighlightReel.h"
#include "Wrestler/NMWrestler.h"
#include "Match/NMMatchGameMode.h"
#include "Match/NMReferee.h"
#include "EngineUtils.h"
#include "Camera/NMMatchCamera.h"
#include "Arena/NMProps.h"
#include "UI/NMDebugMenu.h"
#include "Core/NMGameInstance.h"
#include "Core/NMTime.h"
#include "Core/NMControls.h"
#include "Kismet/GameplayStatics.h"
#include "UnrealClient.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Engine/LocalPlayer.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMInput, Log, All);

namespace
{
	UInputAction* MakeAction(UObject* Outer, const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* A = NewObject<UInputAction>(Outer, Name);
		A->ValueType = Type;
		A->bTriggerWhenPaused = true;
		return A;
	}

	void MapDir(UInputMappingContext* Ctx, UInputAction* Move, const FKey& Key, bool bVertical, bool bNegate, UObject* Outer)
	{
		FEnhancedActionKeyMapping& M = Ctx->MapKey(Move, Key);
		if (bVertical)
		{
			M.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Outer));
		}
		if (bNegate)
		{
			M.Modifiers.Add(NewObject<UInputModifierNegate>(Outer));
		}
	}
}

ANMMatchPlayerController::ANMMatchPlayerController()
{
	bShouldPerformFullTickWhenPaused = true;
}

void ANMMatchPlayerController::BuildActions()
{
	MoveAction = MakeAction(this, TEXT("IA_NM_Move"), EInputActionValueType::Axis2D);
	AnalogAction = MakeAction(this, TEXT("IA_NM_Analog"), EInputActionValueType::Axis2D);
	ButtonActions.Reset();
	ButtonBits.Reset();
	const UEnum* Buttons = StaticEnum<ENMControlButton>();
	for (int32 I = 0; I < Buttons->NumEnums() - 1; ++I)
	{
		const ENMControlButton B = ENMControlButton(Buttons->GetValueByIndex(I));
		ButtonActions.Add(MakeAction(this, *(TEXT("IA_NM_") + Buttons->GetNameStringByIndex(I)), EInputActionValueType::Boolean));
		ButtonBits.Add(NMControls::ButtonBit(B));
	}
}

int32 ANMMatchPlayerController::GamepadLayout() const
{
	const ULocalPlayer* LP = GetLocalPlayer();
	return FMath::Clamp(1 + (LP ? LP->GetLocalPlayerIndex() : 0), 1, NMControls::NumLayouts - 1);
}

void ANMMatchPlayerController::BuildMapping()
{
	// the sticks are fixed; every other key comes from DA_Controls and the player's own choices in the save
	Mapping = NewObject<UInputMappingContext>(this, TEXT("IMC_NoMercy"));
	Mapping->MapKey(MoveAction, EKeys::Gamepad_Left2D);
	Mapping->MapKey(AnalogAction, EKeys::Gamepad_Right2D);
	const UNMControlsData* Data = UNMControlsData::Get();
	if (!Data)
	{
		return;
	}
	static const TArray<FNMControlLayout> NoChanges;
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	const TArray<FNMControlLayout>& Layouts = GI ? GI->Options.Controls : NoChanges;
	const int32 Layouts2[2] = { 0, GamepadLayout() };
	for (const FNMControlRow& Row : Data->Rows)
	{
		TArray<FKey> Keys = Row.AlwaysKeys;
		for (const int32 L : Layouts2)
		{
			const FKey K = NMControls::KeyOf(Layouts, L, Row);
			if (K.IsValid())
			{
				Keys.AddUnique(K);
			}
		}
		for (const FKey& K : Keys)
		{
			if (Row.Kind == ENMControlKind::Button)
			{
				const int32 Index = ButtonBits.IndexOfByKey(NMControls::ButtonBit(Row.Button));
				if (Index != INDEX_NONE)
				{
					Mapping->MapKey(ButtonActions[Index], K);
				}
				continue;
			}
			const bool bVertical = Row.Direction == ENMControlDirection::Up || Row.Direction == ENMControlDirection::Down;
			const bool bNegate = Row.Direction == ENMControlDirection::Down || Row.Direction == ENMControlDirection::Left;
			MapDir(Mapping, Row.Kind == ENMControlKind::Move ? MoveAction : AnalogAction, K, bVertical, bNegate, this);
		}
	}
}

void ANMMatchPlayerController::RebuildMapping()
{
	if (MappingOverride || !MoveAction)
	{
		return;
	}
	UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (Sub && Mapping)
	{
		Sub->RemoveMappingContext(Mapping);
	}
	BuildMapping();
	if (Sub)
	{
		Sub->AddMappingContext(Mapping, 0);
	}
}

bool ANMMatchPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (Params.Event == IE_Pressed)
	{
		if (PressedKeys.Num() >= 16)
		{
			PressedKeys.RemoveAt(0);
		}
		PressedKeys.Add(Params.Key);
	}
	return Super::InputKey(Params);
}

TArray<FKey> ANMMatchPlayerController::TakePressedKeys()
{
	TArray<FKey> Out = MoveTemp(PressedKeys);
	PressedKeys.Reset();
	return Out;
}

void ANMMatchPlayerController::NMPadKey(int32 PlayerIndex, const FString& KeyName, float Value)
{
	if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(this, PlayerIndex)))
	{
		PC->NMKey(KeyName, Value);
	}
	else
	{
		UE_LOG(LogNMInput, Warning, TEXT("NMPadKey: no player %d"), PlayerIndex);
	}
}

void ANMMatchPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (!MoveAction)
	{
		BuildActions();
		BuildMapping();
	}
	// read action values back by action, never through the returned references: the bindings array reallocates
	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(InputComponent))
	{
		EIC->BindActionValue(MoveAction);
		EIC->BindActionValue(AnalogAction);
		for (UInputAction* Act : ButtonActions)
		{
			EIC->BindActionValue(Act);
		}
	}
	bLogPad = FParse::Param(FCommandLine::Get(), TEXT("NMLogPad"));
}

void ANMMatchPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		Sub->AddMappingContext(MappingOverride ? MappingOverride.Get() : Mapping.Get(), 0);
	}
	SetInputMode(FInputModeGameOnly());
	bShowMouseCursor = false;
}

FInputActionValue ANMMatchPlayerController::ActionValue(const UInputAction* Action) const
{
	const UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(InputComponent);
	return EIC && Action ? EIC->GetBoundActionValue(Action) : FInputActionValue();
}

int32 ANMMatchPlayerController::ReadHeld() const
{
	int32 Held = 0;
	for (int32 i = 0; i < ButtonActions.Num(); ++i)
	{
		if (ActionValue(ButtonActions[i]).Get<bool>())
		{
			Held |= int32(ButtonBits[i]);
		}
	}
	if (AnalogDeflected(ReadAnalog()))
	{
		Held |= int32(ENMButton::Taunt);
	}
	return Held;
}

FVector2D ANMMatchPlayerController::ReadAnalog() const
{
	FVector2D A = AnalogAction ? ActionValue(AnalogAction).Get<FVector2D>() : FVector2D::ZeroVector;
	if (A.Size() > 1.f)
	{
		A.Normalize();
	}
	return A;
}

bool ANMMatchPlayerController::AnalogDeflected(const FVector2D& A)
{
	// func_80118368
	return FMath::Abs(A.X) >= AnalogThreshold || FMath::Abs(A.Y) >= AnalogThreshold;
}

void ANMMatchPlayerController::NMClimb(int32 Slot, int32 Corner)
{
	if (const ANMMatchGameMode* GM = GetWorld()->GetAuthGameMode<ANMMatchGameMode>())
	{
		if (ANMWrestler* W = GM->GetWrestler(Slot))
		{
			W->DevClimb(Corner);
		}
	}
}

void ANMMatchPlayerController::NMWhipRun(int32 Slot, float Yaw, int32 Strong)
{
	if (const ANMMatchGameMode* GM = GetWorld()->GetAuthGameMode<ANMMatchGameMode>())
	{
		if (ANMWrestler* W = GM->GetWrestler(Slot))
		{
			W->DevWhipRun(Yaw, Strong != 0);
		}
	}
}

void ANMMatchPlayerController::NMEliminate(int32 Slot, int32 Flag)
{
	if (const ANMMatchGameMode* GM = GetWorld()->GetAuthGameMode<ANMMatchGameMode>())
	{
		if (ANMWrestler* W = GM->GetWrestler(Slot))
		{
			W->AddLossFlags(Flag > 0 ? Flag : 8);
		}
	}
}

void ANMMatchPlayerController::NMPutOut(int32 Slot)
{
	if (const ANMMatchGameMode* GM = GetWorld()->GetAuthGameMode<ANMMatchGameMode>())
	{
		if (ANMWrestler* W = GM->GetWrestler(Slot))
		{
			W->DevPutOnFloor();
		}
	}
}

void ANMMatchPlayerController::NMPlace(int32 Slot, float X, float Z, float FacingDeg)
{
	if (const ANMMatchGameMode* GM = GetWorld()->GetAuthGameMode<ANMMatchGameMode>())
	{
		if (ANMWrestler* W = GM->GetWrestler(Slot))
		{
			W->DevPlaceAt(FVector2D(X, Z), FacingDeg);
		}
	}
}

void ANMMatchPlayerController::NMForceKO(int32 Slot)
{
	if (const ANMMatchGameMode* GM = GetWorld()->GetAuthGameMode<ANMMatchGameMode>())
	{
		if (ANMWrestler* W = GM->GetWrestler(Slot))
		{
			W->DevForceKnockOut();
		}
	}
}

void ANMMatchPlayerController::NMReelPad(float LX, float LY, float RX, float RY, float LT, float RT, int32 Buttons)
{
	if (const ANMMatchGameMode* GM = GetWorld()->GetAuthGameMode<ANMMatchGameMode>(); GM && GM->GetReel())
	{
		GM->GetReel()->SetProbe(LX, LY, RX, RY, LT, RT, Buttons);
	}
}

void ANMMatchPlayerController::NMCamFix(float EX, float EY, float EZ, float TX, float TY, float TZ)
{
	const FVector E(EX, EY, EZ), T(TX, TY, TZ);
	for (TActorIterator<ANMMatchCamera> It(GetWorld()); It; ++It)
	{
		It->SetFixedView(!E.IsNearlyZero() || !T.IsNearlyZero(), E, T);
	}
}

void ANMMatchPlayerController::NMBustOpen(int32 Slot, int32 On)
{
	if (ANMMatchGameMode* GM = GetWorld()->GetAuthGameMode<ANMMatchGameMode>())
	{
		GM->SetBustOpen(Slot, On != 0);
	}
}

void ANMMatchPlayerController::NMRunIn(int32 Side)
{
	if (const ANMMatchGameMode* GM = GetWorld()->GetAuthGameMode<ANMMatchGameMode>(); GM && GM->GetReferee())
	{
		GM->GetReferee()->AddInterference(0x10 << FMath::Clamp(Side, 0, 1));
	}
}

void ANMMatchPlayerController::NMLadderKnock(int32 Kind, float DirX, float DirZ)
{
	for (TActorIterator<ANMPropManager> It(GetWorld()); It; ++It)
	{
		if (ANMObject* Ladder = It->GetLadder())
		{
			Ladder->KnockLadder(Kind, FVector2D(DirX, DirZ));
		}
	}
}

void ANMMatchPlayerController::NMKey(const FString& KeyName, float Value)
{
	const FKey Key(*KeyName);
	if (!Key.IsValid())
	{
		UE_LOG(LogNMInput, Warning, TEXT("NMKey: unknown key %s"), *KeyName);
		return;
	}
	if (Key.IsAxis1D())
	{
		InputKey(FInputKeyParams(Key, double(Value), 0.f, 1, true));
	}
	else
	{
		InputKey(FInputKeyParams(Key, Value > 0.5f ? IE_Pressed : IE_Released, 1.0, Key.IsGamepadKey()));
	}
	UE_LOG(LogNMInput, Log, TEXT("NMKey %s %.2f"), *KeyName, Value);
}

bool ANMMatchPlayerController::IsDebugInputLocked() const
{
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	return GI && GI->Debug.bMenuOpen;
}

UNMDebugMenu* ANMMatchPlayerController::EnsureDebugMenu()
{
	if (!DebugMenu && IsPrimaryPlayer())
	{
		DebugMenu = CreateWidget<UNMDebugMenu>(this, UNMDebugMenu::StaticClass());
		if (DebugMenu)
		{
			DebugMenu->AddToViewport(100);
		}
	}
	return DebugMenu;
}

void ANMMatchPlayerController::SetDebugMenuOpen(bool bOpen)
{
	UNMDebugMenu* Menu = EnsureDebugMenu();
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (!Menu || !GI || bOpen == GI->Debug.bMenuOpen)
	{
		return;
	}
	GI->Debug.bMenuOpen = bOpen;
	Menu->SetOpen(bOpen);
	if (!bOpen)
	{
		// buttons held through the close wait for release; not the stick, which never rests at exactly zero
		DebugHeldMask = ReadHeld();
		HeldSinceStep = 0;
		LatchedAnalog = FVector2D::ZeroVector;
	}
	UE_LOG(LogNMInput, Log, TEXT("NMDEBUG menu %s"), bOpen ? TEXT("open") : TEXT("closed"));
}

bool ANMMatchPlayerController::NavPressed(int32 Index, bool bHeld, float DeltaTime, bool bRepeat)
{
	static constexpr float FirstDelay = 0.35f, Repeat = 0.12f;
	bool bFire = false;
	if (bHeld && !NavWasHeld[Index])
	{
		bFire = true;
		NavRepeat[Index] = FirstDelay;
	}
	else if (bHeld && bRepeat)
	{
		NavRepeat[Index] -= DeltaTime;
		if (NavRepeat[Index] <= 0.f)
		{
			bFire = true;
			NavRepeat[Index] = Repeat;
		}
	}
	NavWasHeld[Index] = bHeld;
	return bFire;
}

void ANMMatchPlayerController::TickDebugMenu(float DeltaTime)
{
	if (!IsPrimaryPlayer())
	{
		return;
	}
	if (!bDebugMenuSwitchRead)
	{
		bDebugMenuSwitchRead = true;
		if (FParse::Param(FCommandLine::Get(), TEXT("NMDebugMenu")))
		{
			SetDebugMenuOpen(true);
		}
	}
	const auto Just = [this](const FKey& K) { return WasInputKeyJustPressed(K); };
	const auto Down = [this](const FKey& K) { return IsInputKeyDown(K); };
	const ANMMatchGameMode* DebugGM = GetWorld()->GetAuthGameMode<ANMMatchGameMode>();
	if (DebugGM && DebugGM->IsReelOpen())
	{
		return;
	}
	if (Just(EKeys::Tab) || Just(EKeys::Gamepad_Special_Left))
	{
		SetDebugMenuOpen(!IsDebugInputLocked());
		return;
	}
	if (!IsDebugInputLocked())
	{
		NavWasHeld[0] = NavWasHeld[1] = NavWasHeld[2] = NavWasHeld[3] = false;
		return;
	}
	const float LX = GetInputAnalogKeyState(EKeys::Gamepad_LeftX), LY = GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
	const bool bUp = Down(EKeys::Up) || Down(EKeys::W) || Down(EKeys::Gamepad_DPad_Up) || LY >= 0.5f;
	const bool bDown = Down(EKeys::Down) || Down(EKeys::S) || Down(EKeys::Gamepad_DPad_Down) || LY <= -0.5f;
	const bool bLeft = Down(EKeys::Left) || Down(EKeys::A) || Down(EKeys::Gamepad_DPad_Left) || LX <= -0.5f;
	const bool bRight = Down(EKeys::Right) || Down(EKeys::D) || Down(EKeys::Gamepad_DPad_Right) || LX >= 0.5f;
	UNMDebugMenu* Menu = EnsureDebugMenu();
	if (NavPressed(0, bUp, DeltaTime, true)) { Menu->MoveCursor(-1); }
	if (NavPressed(1, bDown, DeltaTime, true)) { Menu->MoveCursor(1); }
	if (NavPressed(2, bLeft, DeltaTime, false)) { Menu->ChangeValue(-1); }
	if (NavPressed(3, bRight, DeltaTime, false)) { Menu->ChangeValue(1); }
	if (Just(EKeys::Enter) || Just(EKeys::Gamepad_FaceButton_Bottom) || Just(EKeys::J))
	{
		Menu->ChangeValue(1);
	}
	if (Just(EKeys::Escape) || Just(EKeys::Gamepad_FaceButton_Right))
	{
		SetDebugMenuOpen(false);
	}
}

void ANMMatchPlayerController::NMDebugMenu(const FString& Command)
{
	TArray<FString> Args;
	Command.ParseIntoArrayWS(Args);
	const FString Verb = Args.Num() > 0 ? Args[0] : FString();
	if (Verb == TEXT("open") || Verb == TEXT("close"))
	{
		SetDebugMenuOpen(Verb == TEXT("open"));
		return;
	}
	if (UNMDebugMenu* Menu = EnsureDebugMenu())
	{
		if (Verb == TEXT("row") && Args.Num() > 1)
		{
			Menu->SelectRow(FCString::Atoi(*Args[1]));
		}
		else if (Verb == TEXT("set") && Args.Num() > 2)
		{
			Args.RemoveAt(0);
			const FString Row = Args[0].Replace(TEXT("_"), TEXT(" "));
			Args.RemoveAt(0);
			Menu->SetRowValue(Row, FString::Join(Args, TEXT(" ")));
		}
		else if (Verb == TEXT("dump"))
		{
			Menu->LogRows();
		}
		else
		{
			UE_LOG(LogNMInput, Warning, TEXT("NMDebugMenu: open | close | row <n> | set <row> <value> | dump (got \"%s\")"), *Command);
		}
	}
}

void ANMMatchPlayerController::NMShotUI(const FString& Path)
{
	FScreenshotRequest::RequestScreenshot(Path, true, false);
	UE_LOG(LogNMInput, Log, TEXT("NMSHOTUI %s"), *Path);
}

void ANMMatchPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	TickDebugMenu(UNMTimeSubsystem::RealDelta(this, DeltaTime));
	HeldSinceStep |= ReadHeld();
	const FVector2D A = ReadAnalog();
	if (AnalogDeflected(A))
	{
		LatchedAnalog = A;
	}
}

FNMPadFrame ANMMatchPlayerController::ConsumePad()
{
	FNMPadFrame F;
	if (IsDebugInputLocked())
	{
		F.Released = PrevHeld;
		PrevHeld = 0;
		HeldSinceStep = 0;
		LatchedAnalog = FVector2D::ZeroVector;
		return F;
	}
	int32 Now = ReadHeld();
	DebugHeldMask &= Now;
	Now &= ~DebugHeldMask;
	HeldSinceStep &= ~DebugHeldMask;
	F.Held = Now | (HeldSinceStep & ~PrevHeld);
	F.Pressed = F.Held & ~PrevHeld;
	F.Released = PrevHeld & ~F.Held;
	F.Stick = ActionValue(MoveAction).Get<FVector2D>();
	if (F.Stick.Size() > 1.f)
	{
		F.Stick.Normalize();
	}
	F.Analog = ReadAnalog();
	if (!AnalogDeflected(F.Analog) && F.IsHeld(ENMButton::Taunt))
	{
		F.Analog = LatchedAnalog;
	}
	LatchedAnalog = FVector2D::ZeroVector;
	PrevHeld = F.Held;
	HeldSinceStep = 0;
	if (bLogPad && (F.Held || F.Released || !F.Stick.IsNearlyZero()))
	{
		UE_LOG(LogNMInput, Log, TEXT("pad held %04X pressed %04X released %04X stick (%.2f, %.2f) analog (%.2f, %.2f)"), F.Held, F.Pressed, F.Released, F.Stick.X, F.Stick.Y, F.Analog.X, F.Analog.Y);
	}
	return F;
}
