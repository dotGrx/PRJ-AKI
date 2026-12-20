// The match HUD (UMG), No Mercy's singles HUD 1:1 (Docs/NM_HUD.md).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Core/NMTypes.h"
#include "NMMatchWidget.generated.h"

class UImage;
class UTexture2D;
class UCanvasPanel;

UCLASS()
class PRJAKI_API UNMMatchWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	struct FSide
	{
		UImage* Name = nullptr;
		UImage* Frame = nullptr;
		UImage* Bar = nullptr;
		UImage* Special = nullptr;
		UImage* Danger = nullptr;
		UImage* LosingIt = nullptr;
		UImage* Tap = nullptr;
		UImage* GetIn = nullptr;
		bool bForceDark = false;
		UImage* Combo = nullptr;
		int32 ComboShown = -1;
		UTexture2D* FrameTex = nullptr;
		UTexture2D* FrameFlashTex = nullptr;
		UTexture2D* FrameDarkTex = nullptr;
		FString NameLoaded;
		bool bTagSet = false;
		const class ANMWrestler* Shown = nullptr;
		int32 Phase = 0;
		int32 SpecialBlink = 0;
	};

	UImage* AddImage(UTexture2D* Tex);
	void Place(UImage* Image, float X, float Y, float W, float H, float Anchor) const;
	static UTexture2D* HudTexture(const FString& Name);

	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TArray<TObjectPtr<UImage>> Images;
	UPROPERTY() TArray<TObjectPtr<UTexture2D>> Textures;

	FSide Sides[NM::MaxBodies];
	UPROPERTY() TObjectPtr<const class UNMHudLayout> Layout;
	UImage* RumbleCount[3] = {};
	UImage* TeamCount[4][2] = {};
	UImage* CountPlate = nullptr;
	UImage* CountNumber = nullptr;
	UTexture2D* CountTex[11] = {};
	UImage* NameStrip = nullptr;
	UImage* NameText = nullptr;
	const class ANMWrestler* NameShownFor = nullptr;
	/** Found for every entrant at match start: nothing is loaded after the bell. */
	TMap<const class ANMWrestler*, UTexture2D*> EntrantNames;   // each texture is also in Textures, which keeps it
	bool bEntrantNamesFound = false;
	UImage* Timer[5] = {};
	UImage* Official[16] = {};
	UCanvasPanel* RvResultBox = nullptr;
	TArray<UImage*> RvResultGlyphs;
	TArray<FVector2D> RvResultAt;
	TArray<FVector2D> RvResultSize;
	FString RvResultShown;
	FVector2D RvResultBoxSize = FVector2D::ZeroVector;
	void BuildRevengeResult(const FString& Text, bool bWm2k = false);
	UImage* Fade = nullptr;
	UImage* ReplayPrompt = nullptr;
	bool bReplayPromptVPW2 = false;
	int32 ReplayPromptType = -1;
	UPROPERTY() TMap<FName, TObjectPtr<UTexture2D>> OfficialTextures;
	UTexture2D* Digits[11] = {};
	UTexture2D* ComboTex[11] = {};
	UTexture2D* RvComboTex[2][11] = {};
	double PulseClock = 0.0;
	bool bAttitude = true;
	int32 WmHud = -1;
	void ApplyMatchHud();
	float Spare = 0.f, ScaleX = 1.f, ScaleY = 1.f;
};
