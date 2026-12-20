// Championship checks (Docs/PRJAKI_Championship.md); prints NMSTORYTEST lines.
//   UnrealEditor-Cmd PRJAKI.uproject -run=NMStoryTest [-cast=1,3,...] [-scenarios=<in.json> -out=<out.json>]
//       [-feed -chapter=<n> -decision=<hex> [-player= -rival= -choice= -minutes= -venue= -bits= -hits=]]

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "NMStoryTestCommandlet.generated.h"

UCLASS()
class UNMStoryTestCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UNMStoryTestCommandlet();

	virtual int32 Main(const FString& Params) override;
};
