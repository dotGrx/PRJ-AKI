// PRJ AKI - a movie playing on anything with a material (Docs/PRJAKI_Movies.md)

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "NMMovie.generated.h"

class UBinkMediaPlayer;
class UBinkMediaTexture;
class UTexture;

UCLASS()
class PRJAKI_API UNMMovie : public UObject
{
	GENERATED_BODY()

public:
	/** Content/Movies/<Name>.bk2, playing at once. */
	static UNMMovie* Open(UObject* Outer, const FString& Name, bool bLoop);
	UTexture* GetTexture() const;
	/** Stops decoding while nothing shows it. */
	void SetPaused(bool bPaused);
	void Close();

private:
	UPROPERTY() TObjectPtr<UBinkMediaPlayer> Player;
	UPROPERTY() TObjectPtr<UBinkMediaTexture> Texture;
	bool bIsPaused = false;
};
