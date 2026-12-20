// Runs No Mercy's reverb network on float64 (wet L, wet R) files, to check it against the reference model.
//   UnrealEditor-Cmd PRJAKI.uproject -run=NMReverbTest -in=<file> -out=<file> | -dir=<folder> [-rate=28805]

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "NMReverbTestCommandlet.generated.h"

UCLASS()
class UNMReverbTestCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UNMReverbTestCommandlet();

	virtual int32 Main(const FString& Params) override;
};
