// Checks the AKI character builders against the exporters' reference cases; prints NMAKICHECK lines, exits 0 when exact.
//   UnrealEditor-Cmd PRJAKI.uproject -run=NMAkiCheck [-library=<asset>] [-cases=<json>] [-assemble=N] [-vpw2 | -revenge | -wm2000] [-roster]
//       [-compare=<mesh>|<record hex>|<ring 0/1>]

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "NMAkiCheckCommandlet.generated.h"

UCLASS()
class UNMAkiCheckCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UNMAkiCheckCommandlet();

	virtual int32 Main(const FString& Params) override;

private:
	int32 CheckVpw2(class UNMAkiLibrary& Lib, const FString& CasesPath, int32 Assemble, const FString& Params);
	int32 CheckRevenge(class UNMAkiLibrary& Lib, const FString& CasesPath, int32 Assemble, const FString& Params);
	int32 CheckWm2k(class UNMAkiLibrary& Lib, const FString& CasesPath, int32 Assemble, const FString& Params);
	/** Returns the sections that differ. */
	int32 CompareBodies(class UNMAkiLibrary* Lib, const FString& Params);
};
