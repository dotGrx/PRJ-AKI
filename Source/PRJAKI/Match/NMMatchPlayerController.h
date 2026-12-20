// Player controller: Enhanced Input for No Mercy's N64 pad, its keys from DA_Controls and the player's choices (Docs/PRJAKI_Menus.md, Controls).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Core/NMTypes.h"
#include "InputActionValue.h"
#include "NMMatchPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;

UCLASS()
class PRJAKI_API ANMMatchPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ANMMatchPlayerController();

	FNMPadFrame ConsumePad();
	/** Builds the mapping again from DA_Controls and the saved choices (after Options is committed). */
	void RebuildMapping();
	/** Every key pressed since the last call, oldest first; a menu update can fall between frames, so presses are kept, not read as "just pressed". */
	TArray<FKey> TakePressedKeys();
	using APlayerController::InputKey;
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
	/** The controls layout of this player's controller. */
	int32 GamepadLayout() const;

	/** Optional: authored input assets instead of the built-in mapping. */
	UPROPERTY(EditAnywhere, Category = "Input") TObjectPtr<UInputMappingContext> MappingOverride;

	/** Dev: feed a real key event, e.g. "NMKey Gamepad_FaceButton_Bottom 1". */
	UFUNCTION(Exec) void NMKey(const FString& KeyName, float Value);
	/** Dev: NMKey on another local player's controller, e.g. "NMPadKey 1 Gamepad_FaceButton_Top 1". */
	UFUNCTION(Exec) void NMPadKey(int32 PlayerIndex, const FString& KeyName, float Value);
	/** Log the decoded pad every game frame (also -NMLogPad). */
	UFUNCTION(Exec) void NMLogPad(bool bOn) { bLogPad = bOn; }
	/** Dev: hold the match camera at a world eye / target; no arguments releases it. */
	UFUNCTION(Exec) void NMCamFix(float EX = 0.f, float EY = 0.f, float EZ = 0.f, float TX = 0.f, float TY = 0.f, float TZ = 0.f);
	/** Dev: the debug menu's Bust open on a slot. */
	UFUNCTION(Exec) void NMBustOpen(int32 Slot = 0, int32 On = 1);
	/** Dev: that side wants its run-in now. */
	UFUNCTION(Exec) void NMRunIn(int32 Side = 0);
	/** Dev: knock the match's ladder (kind 4 topples, 5 wobbles). */
	UFUNCTION(Exec) void NMLadderKnock(int32 Kind = 4, float DirX = 0.f, float DirZ = 1.f);
	/** Dev: the highlight reel's pad; lx below -2 releases it. */
	UFUNCTION(Exec) void NMReelPad(float LX, float LY, float RX, float RY, float LT, float RT, int32 Buttons);
	/** Dev: knock wrestler 0 / 1 out now. */
	UFUNCTION(Exec) void NMForceKO(int32 Slot);
	/** Dev: a loss flag on that slot (a Royal Rumble elimination). */
	UFUNCTION(Exec) void NMEliminate(int32 Slot, int32 Flag);
	/** Dev: put that slot's wrestler on the floor outside the ring. */
	UFUNCTION(Exec) void NMPutOut(int32 Slot);
	/** Dev: stand that slot on the floor at game (x, z), idle. */
	UFUNCTION(Exec) void NMPlace(int32 Slot, float X, float Z, float FacingDeg);
	UFUNCTION(Exec) void NMClimb(int32 Slot, int32 Corner);
	UFUNCTION(Exec) void NMWhipRun(int32 Slot = 1, float Yaw = 0.f, int32 Strong = 0);
	/** Dev: drive the debug menu: open, close, row <n>, set <row> <value>, dump. */
	UFUNCTION(Exec) void NMDebugMenu(const FString& Command);
	/** Dev: screenshot the viewport with UMG to that file. */
	UFUNCTION(Exec) void NMShotUI(const FString& Path);

protected:
	virtual void SetupInputComponent() override;
	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;

private:
	void BuildActions();
	void BuildMapping();
	void TickDebugMenu(float DeltaTime);
	void SetDebugMenuOpen(bool bOpen);
	bool IsDebugInputLocked() const;
	class UNMDebugMenu* EnsureDebugMenu();
	bool NavPressed(int32 Index, bool bHeld, float DeltaTime, bool bRepeat);
	int32 ReadHeld() const;
	FVector2D ReadAnalog() const;
	static bool AnalogDeflected(const FVector2D& A);
	static constexpr float AnalogThreshold = 0.5f;

	UPROPERTY() TObjectPtr<UInputMappingContext> Mapping;
	UPROPERTY() TObjectPtr<UInputAction> MoveAction;
	UPROPERTY() TObjectPtr<UInputAction> AnalogAction;
	FVector2D LatchedAnalog = FVector2D::ZeroVector;
	UPROPERTY() TArray<TObjectPtr<UInputAction>> ButtonActions;
	TArray<ENMButton> ButtonBits;
	TArray<FKey> PressedKeys;

	FInputActionValue ActionValue(const UInputAction* Action) const;

	int32 HeldSinceStep = 0;
	bool bLogPad = false;
	int32 PrevHeld = 0;

	UPROPERTY() TObjectPtr<class UNMDebugMenu> DebugMenu;
	int32 DebugHeldMask = 0;
	bool NavWasHeld[4] = { false, false, false, false };
	float NavRepeat[4] = { 0.f, 0.f, 0.f, 0.f };
	bool bDebugMenuSwitchRead = false;
};
