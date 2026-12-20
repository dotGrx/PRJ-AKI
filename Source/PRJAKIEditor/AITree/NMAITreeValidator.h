// On save, flags anything in a BT_NM_* tree its runner cannot run.

#pragma once

#include "CoreMinimal.h"
#include "EditorValidatorBase.h"
#include "NMAITreeValidator.generated.h"

UCLASS()
class PRJAKIEDITOR_API UNMAITreeValidator : public UEditorValidatorBase
{
	GENERATED_BODY()

protected:
	virtual bool CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const override;
	virtual EDataValidationResult ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context) override;
};
