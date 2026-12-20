#include "Wrestler/NMCharacterLight.h"

#include "Engine/World.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMCharLight, Log, All);

namespace
{
	UMaterialParameterCollectionInstance* Collection(const UObject* WorldContext)
	{
		static TWeakObjectPtr<UMaterialParameterCollection> Asset;
		if (!Asset.IsValid())
		{
			Asset = LoadObject<UMaterialParameterCollection>(nullptr, NMPaths::CharacterLightParameters, nullptr, LOAD_NoWarn);
		}
		UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		return World && Asset.IsValid() ? World->GetParameterCollectionInstance(Asset.Get()) : nullptr;
	}
}

void NMCharacterLight::Set(const UObject* WorldContext, const FVector& Position, float Ambient)
{
	if (UMaterialParameterCollectionInstance* C = Collection(WorldContext))
	{
		C->SetVectorParameterValue(TEXT("LightPosition"), FLinearColor(Position.X, Position.Y, Position.Z, 0.f));
		C->SetScalarParameterValue(TEXT("Ambient"), Ambient);
		UE_LOG(LogNMCharLight, Verbose, TEXT("NMLIGHT (%.0f, %.0f, %.0f) ambient %.3f"), Position.X, Position.Y, Position.Z, Ambient);
	}
}

void NMCharacterLight::Reset(const UObject* WorldContext)
{
	Set(WorldContext, MatchPosition, MatchAmbient);
}
