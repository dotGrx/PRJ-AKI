// The menu room's camera: its view for each main menu page and its path between them.
#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "NMMenuRoomData.generated.h"

/** Where the menu room's camera can stand. */
UENUM(BlueprintType)
enum class ENMMenuRoomView : uint8
{
	MultiPlay UMETA(DisplayName = "Multi Play"),
	SinglePlay UMETA(DisplayName = "Single Play"),
	Commissioner,
	OffRoom UMETA(DisplayName = "Off-room point (the title's)")
};

/** The camera's path from one menu room view to another. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMMenuRoomMove
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move")
	ENMMenuRoomView From = ENMMenuRoomView::MultiPlay;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move")
	ENMMenuRoomView To = ENMMenuRoomView::SinglePlay;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Move", meta = (ToolTip = "The camera's place on each menu update of the move, first to last (cm)."))
	TArray<FVector> Path;
};

/** The menu room's camera (DA_MenuRoomCamera). */
UCLASS(BlueprintType)
class PRJAKI_API UNMMenuRoomData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Views", meta = (ToolTip = "Where the camera stands for Multi Play (cm)."))
	FVector MultiPlay = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Views", meta = (ToolTip = "Where the camera stands for Single Play."))
	FVector SinglePlay = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Views", meta = (ToolTip = "Where the camera stands for the Commissioner page."))
	FVector Commissioner = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Views", meta = (ToolTip = "The off-room point the title's entrance starts from."))
	FVector OffRoom = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Moves", meta = (ToolTip = "The camera's moves between views. A pair with no move here cuts."))
	TArray<FNMMenuRoomMove> Moves;

	static const UNMMenuRoomData* Get();
	FVector Eye(ENMMenuRoomView V) const;
};
