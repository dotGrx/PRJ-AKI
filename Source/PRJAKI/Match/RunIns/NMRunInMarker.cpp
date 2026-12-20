#include "Match/RunIns/NMRunInMarker.h"

#include "Components/ArrowComponent.h"
#include "Components/BillboardComponent.h"
#include "EngineUtils.h"

ANMRunInMarker::ANMRunInMarker()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
#if WITH_EDITORONLY_DATA
	Arrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	if (Arrow)
	{
		Arrow->SetupAttachment(RootComponent);
		Arrow->ArrowSize = 2.f;
		Arrow->ArrowColor = FColor(255, 160, 0);
		Arrow->SetRelativeLocation(FVector(0.f, 0.f, 50.f));
	}
	Sprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (Sprite)
	{
		Sprite->SetupAttachment(RootComponent);
		Sprite->SetRelativeLocation(FVector(0.f, 0.f, 100.f));
	}
#endif
	SetHidden(true);
	SetActorEnableCollision(false);
}

const ANMRunInMarker* ANMRunInMarker::For(const UWorld* World, int32 RunInSide)
{
	const ANMRunInMarker* Any = nullptr, * Own = nullptr;
	for (TActorIterator<ANMRunInMarker> It(const_cast<UWorld*>(World)); It; ++It)
	{
		if (It->Side == RunInSide && (!Own || It->GetName() < Own->GetName()))
		{
			Own = *It;
		}
		else if (It->Side < 0 && (!Any || It->GetName() < Any->GetName()))
		{
			Any = *It;
		}
	}
	return Own ? Own : Any;
}
