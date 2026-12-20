// Story viewer without the Slate:
//   -run=NMStoryViewer -play=<chapter>:<scene>[:post] [-player= -partner= -rival= -choice= -extra= -pidfile= -keep]
//       plays a scene in a hidden game process;
//   -run=NMStoryViewer -check [-out=<file>] runs the model's checks.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "NMStoryViewerCommandlet.generated.h"

UCLASS()
class UNMStoryViewerCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UNMStoryViewerCommandlet();

	virtual int32 Main(const FString& Params) override;
};
