
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Wrestler/NMAkiLibrary.h"
#include "NMHandSet.generated.h"

enum class ENMHandSet : uint8;

/** One side's shared models: hand models by hand body then variant, finger models by variant. */
USTRUCT(BlueprintType)
struct FNMHandSide
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hands") TArray<FNMAkiIds> HandsByBody;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hands") FNMAkiIds Fingers;
};

UCLASS(BlueprintType)
class PRJAKI_API UNMHandSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** By node: the variant each hand state shows. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hands") TArray<FNMAkiIds> StateVariants;
	/** By side: 0 left, 1 right. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hands") TArray<FNMHandSide> Sides;
	/** 1 when variant 0 is the wrestler's own part (No Mercy), 0 when it is a shared model (VPW2). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hands") int32 VariantBase = 1;
	/** The states the setter keeps (VPW2's drops 0x13). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hands") int32 States = 0x14;
	/** A wrestler at rest shows the shared variant 0 model (VPW2), not his own parts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hands") bool bSharedAtRest = false;
	/** The folder the shared hand and finger models are in. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hands", meta = (ContentDir, LongPackageName)) FDirectoryPath ModelFolder;
	/** A model's name prefix, followed by its file number in four hex digits. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hands") FString ModelNamePrefix;

	static const UNMHandSet* For(ENMHandSet Set);
};
