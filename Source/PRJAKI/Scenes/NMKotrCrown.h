// King of the Ring's crowning scene (Docs/PRJAKI_KingOfTheRing.md).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/GameModeBase.h"
#include "Core/NMTypes.h"
#include "Match/NMMatchGameMode.h"
#include "NMKotrCrown.generated.h"

class ACameraActor;
class ANMFrontEndModel;
class UCanvasPanel;
class UImage;
class UStaticMeshComponent;
class UTexture2D;

UCLASS()
class PRJAKI_API ANMKotrCrownGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ANMKotrCrownGameMode();
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** 255 = all black. */
	int32 GetBlack() const { return Black; }
	int32 GetWhite() const { return White; }
	int32 GetTextAlpha() const { return TextAlpha; }
	const FString& GetNameArt() const { return NameArt; }
	/** Empty for a single champion. */
	const FString& GetPartnerNameArt() const { return PartnerNameArt; }

private:
	void Step();
	int32 ReadPress();
	/** nullptr when he holds none. */
	UStaticMeshComponent* AttachBelt(ANMFrontEndModel* Model, const FString& Row, int32 Costume);
	void HoldItems(ANMFrontEndModel* Model, const FString& Row, int32 Costume);

	UPROPERTY() TObjectPtr<ANMFrontEndModel> Champion;
	UPROPERTY() TObjectPtr<ANMFrontEndModel> Partner;     // Tag tournament's second champion.
	UPROPERTY() TObjectPtr<UStaticMeshComponent> PartnerBelt;
	FString PartnerNameArt;
	bool bTeam = false;
	UPROPERTY() TObjectPtr<ACameraActor> Camera;
	UPROPERTY() TObjectPtr<class UNMCrowd> Crowd;   // Crowd ambience.
	UPROPERTY() TObjectPtr<class UNMKotrCrownWidget> Widget;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Belt;
	FString NameArt;
	double Accumulator = 0.0;
	int32 Update = 0;
	int32 Black = 255;
	int32 White = 0;
	int32 TextAlpha = 0;
	bool bLeaving = false;
	bool bTravelling = false;
	int32 PrevHeld[4] = { 0, 0, 0, 0 };
	TArray<FNMPadScriptStep> Script;   // -NMCrownPad1="<script>"
	TArray<TPair<int32, FString>> ProbeCmds;   // -NMCrownCmds="<update>:<command>;..."
	int32 ScriptStep = 0, ScriptFrame = 0;
};

UCLASS()
class PRJAKI_API UNMKotrCrownWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UImage* Add();
	void Place(UImage* Img, float X0, float Y0, float X1, float Y1, const FLinearColor& Color, bool bFullWidth = false);
	UTexture2D* Tex(const FString& Name);

	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TObjectPtr<UImage> Shade;
	UPROPERTY() TObjectPtr<UImage> BarTop;
	UPROPERTY() TObjectPtr<UImage> BarBottom;
	UPROPERTY() TObjectPtr<UImage> Congrats;
	UPROPERTY() TObjectPtr<UImage> Name;
	UPROPERTY() TObjectPtr<UImage> Name2;
	UPROPERTY() TObjectPtr<UImage> WhiteOut;
	UPROPERTY() TMap<FString, TObjectPtr<UTexture2D>> Cache;
	float OffsetX = 0.f, ScaleX = 1.f, ScaleY = 1.f, ViewW = 1.f;
};
