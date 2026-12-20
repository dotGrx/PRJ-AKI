// Where the match HUD puts things, per match type: UNMHudLayout is the baseline, each match type has its own subclass, and a Blueprint
// child can move things (the game mode's HudLayouts picks it). Positions are in NM's 480 x 240 HUD units at the 4:3 pixel scale;
// Anchor 0 follows the left screen edge on a wider screen, 1 the right one, 0.5 the centre.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "NMHudLayout.generated.h"

/** One spirit box. */
USTRUCT(BlueprintType)
struct FNMHudBox
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") FVector2D Frame = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") FVector2D Name = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") FVector2D Text = FVector2D::ZeroVector;
	/** The bar's fixed end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") FVector2D Bar = FVector2D::ZeroVector;
	/** The screen edge it follows: 0 left, 1 right, 0.5 centre. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") float Anchor = 0.f;
	/** Right-hand art; the bar grows leftward. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") bool bRight = false;

	static FNMHudBox Make(float X, float Y, bool bTop, bool bInRight, float InAnchor);
};

UCLASS(Abstract, Blueprintable, BlueprintType)
class PRJAKI_API UNMHudLayout : public UObject
{
	GENERATED_BODY()

public:
	UNMHudLayout();

	virtual FNMHudBox GetBox(int32 Slot, int32 NumSlots, float Width) const;
	virtual FVector2D GetCounter(int32 NumSlots, float Width) const { return Counter; }
	float GetClockY() const { return ClockY; }
	const TArray<float>& GetClockX() const { return ClockX; }

	static const UNMHudLayout* ForMatch(const class ANMMatchGameMode* GM);

protected:
	/** By slot. */
	UPROPERTY(EditDefaultsOnly, Category = "NM") TArray<FNMHudBox> Boxes;
	UPROPERTY(EditDefaultsOnly, Category = "NM") FVector2D Counter = FVector2D(215.f, 18.f);
	UPROPERTY(EditDefaultsOnly, Category = "NM") float ClockY = 208.f;
	UPROPERTY(EditDefaultsOnly, Category = "NM") TArray<float> ClockX;
};

/** A single. */
UCLASS(Blueprintable)
class PRJAKI_API UNMHudLayoutSingle : public UNMHudLayout
{
	GENERATED_BODY()
public:
	UNMHudLayoutSingle();
};

/** A guest referee single. */
UCLASS(Blueprintable)
class PRJAKI_API UNMHudLayoutGuestReferee : public UNMHudLayoutSingle
{
	GENERATED_BODY()
public:
	UNMHudLayoutGuestReferee();
};

/** A ladder match. */
UCLASS(Blueprintable)
class PRJAKI_API UNMHudLayoutLadder : public UNMHudLayoutSingle
{
	GENERATED_BODY()
};

/** A Royal Rumble. */
UCLASS(Blueprintable)
class PRJAKI_API UNMHudLayoutRoyalRumble : public UNMHudLayout
{
	GENERATED_BODY()
public:
	UNMHudLayoutRoyalRumble();
	virtual FNMHudBox GetBox(int32 Slot, int32 NumSlots, float Width) const override;
	virtual FVector2D GetCounter(int32 NumSlots, float Width) const override;

protected:
	/** The drawn width of a box. */
	UPROPERTY(EditDefaultsOnly, Category = "NM") float BoxWidth = 97.f;
	/** The corner boxes' margin from the screen's sides. */
	UPROPERTY(EditDefaultsOnly, Category = "NM") float EdgeMargin = 12.f;
	UPROPERTY(EditDefaultsOnly, Category = "NM") float TopY = 6.f;
	UPROPERTY(EditDefaultsOnly, Category = "NM") float BottomY = 216.f;
	UPROPERTY(EditDefaultsOnly, Category = "NM") float ClockWidth = 72.f;
	UPROPERTY(EditDefaultsOnly, Category = "NM") float CounterWidth = 44.f;
	UPROPERTY(EditDefaultsOnly, Category = "NM") float CounterUnderMiddleY = 34.f;
};

/** A Royal Rumble's Team Battle. */
UCLASS(Blueprintable)
class PRJAKI_API UNMHudLayoutTeamBattle : public UNMHudLayoutRoyalRumble
{
	GENERATED_BODY()
};

/** A tag team match. */
UCLASS(Blueprintable)
class PRJAKI_API UNMHudLayoutTag : public UNMHudLayoutRoyalRumble
{
	GENERATED_BODY()
};

/** A Triple Threat. */
UCLASS(Blueprintable)
class PRJAKI_API UNMHudLayoutTripleThreat : public UNMHudLayoutRoyalRumble
{
	GENERATED_BODY()
public:
	virtual FNMHudBox GetBox(int32 Slot, int32 NumSlots, float Width) const override;
};

/** A Handicap. */
UCLASS(Blueprintable)
class PRJAKI_API UNMHudLayoutHandicap : public UNMHudLayoutTripleThreat
{
	GENERATED_BODY()
};
