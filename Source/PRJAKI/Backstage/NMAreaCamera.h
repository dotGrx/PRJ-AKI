// A backstage area's camera constants. Docs/NM_Backstage.md

#pragma once

#include "CoreMinimal.h"
#include "NMAreaCamera.generated.h"

/** Which area camera frames the fight here. */
UENUM(BlueprintType)
enum class ENMAreaCameraForm : uint8
{
	StageArea UMETA(DisplayName = "Stage area (func_800E30D8 cases 10..19)"),
	Hallway UMETA(DisplayName = "Hallway (func_800E30D8 case 20)"),
	Room UMETA(DisplayName = "Room (func_800E30D8 cases 21, 23, 24)"),
	RingWide UMETA(DisplayName = "Ring wide camera (func_800E28C0, room 22)")
};

/** An area's camera constants; No Mercy's are the defaults. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMAreaCamera
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") ENMAreaCameraForm Form = ENMAreaCameraForm::Room;
	/** Eye height over the hips. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") float EyeHeight = 50.f;
	/** Stage area: extra eye height per unit of the wrestlers' spread while they are closer across than in depth; the wide value is used otherwise. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") float EyeHeightPerSpreadNear = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") float EyeHeightPerSpreadWide = 0.8f;
	/** Extra eye height per unit of the wrestlers' depth apart (hallways use a small negative value, rooms 1). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") float EyeHeightPerDz = 1.f;
	/** Eye distance back from the nearest hip. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") float EyeBack = 400.f;
	/** Stage area: extra eye distance back per unit of depth apart while the wrestlers are closer across than in depth. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") float EyeBackPerDzNear = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") float EyeBackPerDx = 1.2f;
	/** Hallway: extra eye distance back per unit of the wrestlers' depth apart. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") float EyeBackPerDz = 0.f;
	/** Target height over the hips. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") float TargetHeight = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") float TargetHeightPerDz = 0.f;
	/** Keep the middle's x within these limits. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") bool bClampX = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera", meta = (EditCondition = "bClampX")) float ClampXMin = -310.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera", meta = (EditCondition = "bClampX")) float ClampXMax = 310.f;
	/** The ring code's wide framing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera|Ring Wide") float WideZoomReset = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera|Ring Wide") float WideEyeHeight = 120.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera|Ring Wide") float WideEyeHeightPerZoom = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera|Ring Wide") float WideEyeBackPerZoom = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera|Ring Wide") float WideEyeBackMin = 200.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera|Ring Wide") float WideEyeBackFloor = 220.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera|Ring Wide") float WideTargetPerZoom = -5.f;
	/** How far a goal must move before the camera follows. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") float GoalStepXY = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") float GoalStepZ = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Camera") float Ease = 0.1f;
};

