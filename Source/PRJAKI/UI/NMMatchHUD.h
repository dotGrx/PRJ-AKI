// Development HUD.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "NMMatchHUD.generated.h"

UCLASS()
class PRJAKI_API ANMMatchHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	UPROPERTY(EditAnywhere, Category = "NM") bool bShowControls = false;
};
