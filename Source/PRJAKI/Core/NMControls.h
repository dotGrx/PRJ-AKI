// The pad's controls: the default keys of every input (DA_Controls, PRJAKI_ONLY=controls) and the player's own choices in the save.
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Core/NMTableAsset.h"
#include "Core/NMTypes.h"
#include "NMControls.generated.h"

struct FNMOptions;

UENUM(BlueprintType)
enum class ENMControlKind : uint8
{
	Button,
	Move UMETA(ToolTip = "One direction of the control stick."),
	Analog UMETA(ToolTip = "One direction of the analog stick (taunts)."),
};

UENUM(BlueprintType)
enum class ENMControlButton : uint8
{
	A, B, Z, L, R, Start,
	CUp UMETA(DisplayName = "C-up"),
	CDown UMETA(DisplayName = "C-down"),
	CLeft UMETA(DisplayName = "C-left"),
	CRight UMETA(DisplayName = "C-right"),
};

UENUM(BlueprintType)
enum class ENMControlDirection : uint8
{
	Up, Down, Left, Right,
};

/** One input the player can change. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMControlRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control", meta = (ToolTip = "The name the save keeps the player's choice under. Never rename one that has shipped."))
	FName Action;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control", meta = (ToolTip = "What the Controls screen calls it."))
	FString Label;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control", meta = (ToolTip = "0: the left column, 1: the right."))
	int32 Column = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control")
	ENMControlKind Kind = ENMControlKind::Button;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control", meta = (EditCondition = "Kind == ENMControlKind::Button", EditConditionHides))
	ENMControlButton Button = ENMControlButton::A;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control", meta = (EditCondition = "Kind != ENMControlKind::Button", EditConditionHides))
	ENMControlDirection Direction = ENMControlDirection::Up;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control", meta = (ToolTip = "The keyboard's key unless the player picks another."))
	FKey KeyboardKey;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control", meta = (ToolTip = "A controller's button unless the player picks another. None: a controller has no button for it (see Fixed On Controllers)."))
	FKey GamepadKey;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control", meta = (ToolTip = "Shown greyed in place of a button when a controller can't change it, e.g. Right Stick."))
	FString FixedOnControllers;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control", meta = (ToolTip = "Keys that always do it as well and can't be changed, e.g. Escape for Start."))
	TArray<FKey> AlwaysKeys;
};

/** A shorter name for a key than the engine's own. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMKeyName
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Key")
	FKey Key;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Key")
	FString Name;
};

/** The controls and the Controls screen's words (DA_Controls). */
UCLASS(BlueprintType)
class PRJAKI_API UNMControlsData : public UNMTableAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Controls", meta = (ToolTip = "Every input, in the screen's order within each column."))
	TArray<FNMControlRow> Rows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Controls", meta = (ToolTip = "Keys the player can never pick: they keep their own job (Escape backs out, a controller's View button cancels)."))
	TArray<FKey> ReservedKeys;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Controls", meta = (ToolTip = "Names shown for keys; any other key shows the engine's name."))
	TArray<FNMKeyName> KeyNames;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen")
	FString KeyboardName = TEXT("Keyboard");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen", meta = (ToolTip = "%d is the controller's number."))
	FString ControllerName = TEXT("Controller %d");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen")
	FString NotConnected = TEXT("Not connected");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen")
	FString PressKey = TEXT("Press a key");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen")
	FString PressButton = TEXT("Press a button");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen")
	FString ResetToDefaults = TEXT("Reset to Defaults");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen", meta = (ToolTip = "Seconds a key is waited for before the change is dropped."))
	float WaitSeconds = 5.f;

	static const UNMControlsData* Get();
};

/** The player's key for one input on one device. */
USTRUCT()
struct PRJAKI_API FNMControlBind
{
	GENERATED_BODY()
	UPROPERTY() FName Action;
	UPROPERTY() FKey Key;
};

/** One device's changes from the defaults. */
USTRUCT()
struct PRJAKI_API FNMControlLayout
{
	GENERATED_BODY()
	UPROPERTY() TArray<FNMControlBind> Binds;
};

namespace NMControls
{
	/** Layout 0 is the keyboard, 1 to 4 the controllers. */
	constexpr int32 NumLayouts = 5;

	inline bool IsGamepadLayout(int32 Layout) { return Layout > 0; }
	PRJAKI_API ENMButton ButtonBit(ENMControlButton B);
	/** Whether the device can change this row (a controller can't change a stick). */
	PRJAKI_API bool CanChange(const FNMControlRow& Row, int32 Layout);
	/** The key the player uses for a row: his own choice, else the default. */
	PRJAKI_API FKey KeyOf(const TArray<FNMControlLayout>& Layouts, int32 Layout, const FNMControlRow& Row);
	/** Sets a row's key; a row of the same device that had the key gets the row's old one. */
	PRJAKI_API void SetKey(TArray<FNMControlLayout>& Layouts, int32 Layout, const FNMControlRow& Row, const FKey& Key);
	PRJAKI_API void ResetLayout(TArray<FNMControlLayout>& Layouts, int32 Layout);
	/** Whether the device can take the key: keyboard keys for the keyboard, a controller's buttons for a controller, never a reserved key or a stick. */
	PRJAKI_API bool Accepts(int32 Layout, const FKey& Key);
	PRJAKI_API FString NameOf(const FKey& Key);
}
