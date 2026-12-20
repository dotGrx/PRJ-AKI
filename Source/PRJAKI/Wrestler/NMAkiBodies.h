// Assembled AKI bodies, built once per appearance and kept; the boot preload builds every modular costume, so nothing is built mid-match.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "Wrestler/NMAkiAppearance.h"
#include "NMAkiBodies.generated.h"

class USkeletalMesh;
class UTexture2D;
class UNMAkiLibrary;
struct FNMAkiNode;

UCLASS()
class PRJAKI_API UNMAkiBodies : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	static UNMAkiBodies* Get();

	/** Null when the appearance has no library or reaches data the library lacks. */
	USkeletalMesh* Body(const FNMAkiAppearance& Appearance, bool bRing);
	USkeletalMesh* BodyFromRecord(UNMAkiLibrary* Library, const TArray<uint8>& Record, bool bRing);
	void Flush();
	int32 Num() const { return Kept.Num(); }

	static const FName IndexTextureParam;
	static const FName PaletteTextureParam;
	static const FName KeyTextureParam;
	static const FName RampTextureParam;
	static const FName TexSizeParam;
	static FName WindowColourParam(int32 Window, bool bB);

	/** A composed part texture as the material reads it; exposed for the check. */
	static UTexture2D* IndexTexture(UObject* Outer, const FNMAkiNode& Node);
	static UTexture2D* PaletteTexture(UObject* Outer, const FNMAkiNode& Node);
	static UTexture2D* KeyTexture(UObject* Outer, const FNMAkiNode& Node, int32 MaskA, int32 MaskB, int32 ShiftA, int32 ShiftB);

private:
	UPROPERTY(Transient) TMap<FString, TObjectPtr<USkeletalMesh>> Kept;

	USkeletalMesh* Assemble(UNMAkiLibrary& Library, const TArray<uint8>& Record, bool bRing, const FString& Key);
};
