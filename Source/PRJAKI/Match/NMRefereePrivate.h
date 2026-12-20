
#pragma once

#include "CoreMinimal.h"
#include "Match/NMMatchGameMode.h"
#include "Camera/NMMatchCamera.h"
#include "Match/NMMatchData.h"
#include "Engine/World.h"

DECLARE_LOG_CATEGORY_EXTERN(LogNMReferee, Log, All);

namespace
{
	inline bool DefJamCutsActive(const UObject* Ctx)
	{
		const ANMMatchGameMode* GM = Ctx->GetWorld() ? Ctx->GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
		const ANMMatchCamera* Cam = GM ? GM->GetMatchCamera() : nullptr;
		return Cam && Cam->AreDefJamCutsActive();
	}
}
