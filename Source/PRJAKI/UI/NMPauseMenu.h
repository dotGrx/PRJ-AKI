// The in-match pause menu (Docs/NM_PauseMenu.md). While it is up the game mode stops the world's clock, so everything freezes while
// the renderer goes on refining the still picture (the engine pause held TSR's history: a pixelated still).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Core/NMTypes.h"
#include "NMPauseMenu.generated.h"

class ANMMatchCamera;
class ANMReferee;
class UCanvasPanel;
class UImage;
class UNMCrowd;
class UTexture2D;

UCLASS()
class PRJAKI_API UNMPauseMenu : public UObject
{
	GENERATED_BODY()

public:
	void Setup(ANMReferee* InReferee, UNMCrowd* InCrowd, ANMMatchCamera* InCamera);
	void Step(const FNMPadFrame Pads[2], const bool bHuman[2], int32 MatchFrame);

	bool IsFrozen() const { return Result != 0; }

	int32 GetPanelStep() const { return DrawStep; }
	bool IsTextShown() const { return bText; }
	int32 GetPlayer() const { return Player; }
	int32 GetCursor() const { return Cursor; }
	int32 GetConfirm() const { return Confirm; }
	bool IsItemDisabled(int32 I) const { return Disabled[FMath::Clamp(I, 0, 6)]; }
	bool TakeReelRequest() { const bool b = bReelRequest; bReelRequest = false; return b; }
	void SetReelAvailable(bool bOn) { Disabled[6] = !bOn; }
	bool IsCameraOn() const { return bCameraOn; }

	static bool IsAttitudeOn() { return bAttitudeOn; }
	static void SetOptions(bool bAttitude, bool bReplay) { bAttitudeOn = bAttitude; bReplayOn = bReplay; bReplayKnown = true; }

	bool WantsQuit() const { return bQuit; }
	bool WantsRematch() const { return bRematch; }
	int32 GetExitTimer() const { return ExitTimer; }
	void SetFadingIn(bool bOn) { bFadingIn = bOn; }

private:
	bool StepPanel(bool bOpen);
	int32 RunMenu();
	void MoveSound() const;
	void SelectSound() const;

	UPROPERTY() TObjectPtr<ANMReferee> Referee;
	UPROPERTY() TObjectPtr<UNMCrowd> Crowd;
	UPROPERTY() TObjectPtr<ANMMatchCamera> Camera;

	int32 Owner = 0;
	int32 Result = 0;
	int32 ExitTimer = 0;
	int32 PanelStep = 0;
	int32 DrawStep = 0;
	int32 Player = 0;
	int32 Cursor = 0;
	int32 Confirm = 0;
	int32 SoundCounter = 3;
	bool bOverlayShown = false;
	bool bText = false;
	bool bReelRequest = false;
	bool Disabled[7] = { false, false, false, false, false, false, false };
	bool bCameraOn = true;
	bool bQuit = false;
	bool bRematch = false;
	bool bFadingIn = false;
	bool PrevUp[2] = { false, false };
	bool PrevDown[2] = { false, false };
	bool bUp = false;
	bool bDown = false;
	int32 OwnerPressed = 0;

	static bool bAttitudeOn;
	static bool bReplayKnown;
	static bool bReplayOn;
};

UCLASS()
class PRJAKI_API UNMPauseWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UImage* AddImage();
	UTexture2D* TextureFor(int32 Image, int32 Palette);
	void PlaceRect(UImage* Img, float X0, float Y0, float X1, float Y1) const;
	void Draw(int32& Used, int32 Image, int32 Palette);
	void DrawAt(int32& Used, int32 Image, int32 Palette, float X, float Y);

	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TArray<TObjectPtr<UImage>> Rects;
	UPROPERTY() TArray<TObjectPtr<UImage>> Sprites;
	UPROPERTY() TMap<int32, TObjectPtr<UTexture2D>> TextureCache;
	float OffsetX = 0.f, ScaleX = 1.f, ScaleY = 1.f;
};
