// A game's select pages must follow each other.
#pragma once

#include "CoreMinimal.h"
#include "Core/NMTableAsset.h"
#include "NMSelectScreenData.generated.h"

class UAnimMontage;
class UNMWrestlerData;
class UTexture2D;

/** Whose select layout a page belongs to. */
UENUM(BlueprintType)
enum class ENMSelectLayout : uint8
{
	NoMercy UMETA(DisplayName = "No Mercy"),
	VPW2 UMETA(DisplayName = "Virtual Pro-Wrestling 2"),
	Revenge UMETA(DisplayName = "WCW/nWo Revenge"),
	WM2000 UMETA(DisplayName = "WWF WrestleMania 2000")
};

/** One page of the select screen. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMSelectPage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Page", meta = (ToolTip = "The page's name, as its game shows it (for finding it here; the screen draws its own label art)."))
	FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Page", meta = (ToolTip = "Whose select layout the page belongs to. A game's pages must follow each other."))
	ENMSelectLayout Layout = ENMSelectLayout::NoMercy;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Page", meta = (ToolTip = "The wrestlers on the page's tiles, in tile order (left to right, top to bottom; at most nine)."))
	TArray<TSoftObjectPtr<UNMWrestlerData>> Wrestlers;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Page", meta = (ToolTip = "WCW/nWo Revenge's and WrestleMania 2000's pages: the stable's banner over the page. None on the others."))
	TSoftObjectPtr<UTexture2D> Banner;
	/** Each tile's Wrestler Id, so the menus need not load every Character Data. */
	UPROPERTY()
	TArray<int32> WrestlerIds;
};

/** One selectable wrestler. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMSelectWrestler
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler", meta = (ToolTip = "The wrestler."))
	TSoftObjectPtr<UNMWrestlerData> Wrestler;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler", meta = (ToolTip = "His portrait for each costume, Type 1 to 4."))
	TArray<TSoftObjectPtr<UTexture2D>> Portraits;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestler", meta = (ToolTip = "WCW/nWo Revenge's wrestlers: the pose he holds on the select screen. None: the usual one."))
	TSoftObjectPtr<UAnimMontage> SelectPose;
	/** His Character Data's Wrestler Id. */
	UPROPERTY()
	int32 WrestlerId = 0;
};

/** Superstar Select's pages and wrestlers. */
UCLASS(BlueprintType)
class PRJAKI_API UNMSelectScreenData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pages", meta = (ToolTip = "Every page, in the order R turns them: No Mercy's, VPW2's, WCW/nWo Revenge's, then WrestleMania 2000's."))
	TArray<FNMSelectPage> Pages;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestlers", meta = (ToolTip = "Every wrestler the select screen can show, with his portraits."))
	TArray<FNMSelectWrestler> Wrestlers;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wrestlers", meta = (ToolTip = "The portrait shown for a wrestler who is not in Wrestlers."))
	TSoftObjectPtr<UTexture2D> UnknownPortrait;

	static const UNMSelectScreenData* Get();

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif
};
