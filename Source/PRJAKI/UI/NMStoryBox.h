// Championship scenes' 2D in NM's 480 x 240 frame, shown 4:3 in the middle of the view.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "NMStoryBox.generated.h"

class UNMStoryScenePlayer;
class UTexture2D;

UCLASS()
class PRJAKI_API UNMStoryBoxWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetPlayer(UNMStoryScenePlayer* InPlayer) { Player = InPlayer; }
	static int32 TypedBytes(const FString& Text);

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	struct FFont
	{
		FString Prefix;
		int32 Advance = -3;
		int32 Space = 4;
		int32 Height = 17;
		int32 Margin = 1;
		int32 NamePlate = 0;
	};
	struct FPiece
	{
		UTexture2D* Tex = nullptr;
		float X = 0.f;
		int32 FirstByte = 0;
		int32 Bytes = 1;
		float TypedWidth = 0.f;
	};
	struct FLine
	{
		TArray<FPiece> Pieces;
		float Width = 0.f;
		int32 Stride = 0;
		int32 Bytes = 0;
		int32 Margin = 1;
	};
	FFont SmallFont(bool bBubble) const;
	FFont BigFont() const;
	UTexture2D* Tex(const FString& Name) const;
	FLine Layout(const FString& Line, const FFont& Font) const;
	void Draw(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, UTexture2D* T, float X0, float Y0, float W, float H, const FLinearColor& C,
		float U1 = 1.f) const;
	void Fill(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FLinearColor& C) const;
	void DrawLine(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FLine& L, float X, float Y, float Height, int32 TypedBytes,
		const FLinearColor& C) const;
	void DrawBubble(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, float X0, float Y0, float W, float H, int32 T) const;

	TWeakObjectPtr<UNMStoryScenePlayer> Player;
	mutable TMap<FString, TWeakObjectPtr<UTexture2D>> Textures;
	UPROPERTY() TArray<TObjectPtr<UTexture2D>> Held;
	mutable FSlateBrush Brush;
	mutable float OffsetX = 0.f, ScaleX = 1.f, ScaleY = 1.f, ViewW = 1.f, ViewH = 1.f;
};
