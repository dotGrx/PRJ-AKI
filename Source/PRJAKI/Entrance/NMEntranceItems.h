// Entrance items: what a wrestler carries to the ring (Docs/PRJAKI_EntranceItems.md).

#pragma once

#include "CoreMinimal.h"
#include "Core/NMData.h"

class AActor;
class USceneComponent;
class USkeletalMeshComponent;
class UNiagaraComponent;

namespace NMEntranceItems
{
	PRJAKI_API const TArray<FNMEntranceItem>* ForCostume(const FString& Row, int32 Costume);
	/** Null and a logged error when the weapon row or parts are missing. */
	PRJAKI_API USceneComponent* Hold(AActor* Owner, USkeletalMeshComponent* Body, const FNMEntranceItem& Item);
	PRJAKI_API void Release(USceneComponent* Root);
	PRJAKI_API UNiagaraComponent* PlayParticle(USceneComponent* Root, const FNMEntranceItem& Item);
	PRJAKI_API FName SocketName(ENMItemHand Hand);
	/** Editor: adds missing hand sockets; never moves one. Returns the meshes to save. */
	PRJAKI_API TArray<class USkeletalMesh*> AddItemSockets();
}
