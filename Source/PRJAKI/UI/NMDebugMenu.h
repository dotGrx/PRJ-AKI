// The debug menu (Docs/PRJAKI_DebugMenu.md): Tab in a match.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "NMDebugMenu.generated.h"

class UBorder;
class UCanvasPanel;
class UTextBlock;
class UVerticalBox;

UCLASS()
class PRJAKI_API UNMDebugMenu : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;

	void SetOpen(bool bOpen);
	bool IsOpen() const { return bIsOpen; }
	void MoveCursor(int32 Delta);
	void ChangeValue(int32 Delta);

	void SelectRow(int32 Index);
	void SetRowValue(const FString& RowNameOrIndex, const FString& ValueTextOrIndex);
	void LogRows() const;

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	struct FRow
	{
		FString Label;
		TArray<FString> Options;
		TFunction<int32()> Get;
		TFunction<void(int32)> Set;
		TFunction<FString()> Note;
		UBorder* Back = nullptr;
		UTextBlock* LabelText = nullptr;
		UTextBlock* ValueText = nullptr;
	};

	void BuildRows();
	void AddChoice(const TCHAR* Label, const TArray<FString>& Options, TFunction<int32()> Get, TFunction<void(int32)> Set, TFunction<FString()> Note = nullptr);
	void AddToggle(const TCHAR* Label, TFunction<bool()> Get, TFunction<void(bool)> Set, TFunction<FString()> Note = nullptr);
	void Refresh();
	UTextBlock* MakeText(const FString& Text, int32 Size, const FLinearColor& Colour, bool bBold = false);

	TArray<FRow> Rows;
	int32 Cursor = 0;
	bool bIsOpen = false;
	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TObjectPtr<UBorder> Panel;
	UPROPERTY() TObjectPtr<UVerticalBox> RowBox;
	UPROPERTY() TObjectPtr<UTextBlock> FrozenTag;
	int32 PathSlot = 0;
	UPROPERTY() TObjectPtr<UBorder> PathPanel;
	UPROPERTY() TObjectPtr<UTextBlock> PathText;
	void ShowPath();
};
