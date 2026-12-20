// The matchup screen's layout per match type; the places are No Mercy's.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "NMMatchupLayout.generated.h"

USTRUCT(BlueprintType)
struct FNMMatchupModel
{
	GENERATED_BODY()
	/** NM's menu space (x, height, z: more negative z is nearer the camera). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") FVector Pos = FVector::ZeroVector;
	/** NM angle units (0x1000 = a turn; 0x800 faces the camera). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") float Rot = 2048.f;
	/** 1 = NM's size. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") float Scale = 1.f;
};

/** One name line in the 480 x 240 screen. */
USTRUCT(BlueprintType)
struct FNMMatchupName
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") float X = 216.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") float Y = 195.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") float Height = 15.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") float MaxWidth = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") bool bRightAlign = true;
	/** Centred on X; wins over bRightAlign. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM") bool bCentre = false;
};

UCLASS(Abstract, Blueprintable, BlueprintType)
class PRJAKI_API UNMMatchupLayout : public UObject
{
	GENERATED_BODY()

public:
	UNMMatchupLayout();

	virtual FNMMatchupModel GetModel(int32 I, int32 Count) const;
	virtual FNMMatchupName GetName(int32 I, int32 Count) const;
	virtual float GetBandBottom(int32 Count) const { return 200.f; }
	virtual bool ShowsPlate(int32 Count) const { return true; }

	static const UNMMatchupLayout* ForMenu(const class ANMFrontEndGameMode* GM);

protected:
	UPROPERTY(EditDefaultsOnly, Category = "NM") TArray<FNMMatchupModel> Models;
	UPROPERTY(EditDefaultsOnly, Category = "NM") TArray<FNMMatchupName> Names;
};

/** A single: the two facing each other. */
UCLASS(Blueprintable)
class PRJAKI_API UNMMatchupLayoutSingle : public UNMMatchupLayout
{
	GENERATED_BODY()
public:
	UNMMatchupLayoutSingle();
};

/** A guest referee single: the referee in the middle, further back. */
UCLASS(Blueprintable)
class PRJAKI_API UNMMatchupLayoutGuestReferee : public UNMMatchupLayoutSingle
{
	GENERATED_BODY()
public:
	UNMMatchupLayoutGuestReferee();
};

/** A ladder match: the single's. */
UCLASS(Blueprintable)
class PRJAKI_API UNMMatchupLayoutLadder : public UNMMatchupLayoutSingle
{
	GENERATED_BODY()
};

/** A steel cage match: the single's layout, as its own type. */
UCLASS(Blueprintable)
class PRJAKI_API UNMMatchupLayoutCage : public UNMMatchupLayoutSingle
{
	GENERATED_BODY()
};

/** A Royal Rumble: two a side; more than four are spread and scaled to fit. */
UCLASS(Blueprintable)
class PRJAKI_API UNMMatchupLayoutRoyalRumble : public UNMMatchupLayout
{
	GENERATED_BODY()
public:
	UNMMatchupLayoutRoyalRumble();
	virtual FNMMatchupModel GetModel(int32 I, int32 Count) const override;
	virtual FNMMatchupName GetName(int32 I, int32 Count) const override;
	virtual float GetBandBottom(int32 Count) const override { return Count > 4 ? 236.f : 200.f; }
	virtual bool ShowsPlate(int32 Count) const override { return Count <= 4; }

protected:
	/** More than four: each side's span, depth and scale. */
	UPROPERTY(EditDefaultsOnly, Category = "NM") float SpanInner = 30.f;
	UPROPERTY(EditDefaultsOnly, Category = "NM") float SpanOuter = 100.f;
	UPROPERTY(EditDefaultsOnly, Category = "NM") float Depth = -1000.f;
	UPROPERTY(EditDefaultsOnly, Category = "NM") float DepthStagger = 40.f;
	UPROPERTY(EditDefaultsOnly, Category = "NM") float ScaleK = 2.6f;
	UPROPERTY(EditDefaultsOnly, Category = "NM") float ScaleBias = 0.6f;
	/** A scaled model is lifted by (1 - scale) x this, keeping its head in place. */
	UPROPERTY(EditDefaultsOnly, Category = "NM") float HeadHeight = 150.f;
	/** More than four: the names' top, their room to the bottom of the band, their widest. */
	UPROPERTY(EditDefaultsOnly, Category = "NM") float NamesTop = 180.f;
	UPROPERTY(EditDefaultsOnly, Category = "NM") float NamesRoom = 52.f;
	UPROPERTY(EditDefaultsOnly, Category = "NM") float NamesMaxWidth = 104.f;
};

/** A Royal Rumble's Team Battle: each team's first man. */
UCLASS(Blueprintable)
class PRJAKI_API UNMMatchupLayoutTeamBattle : public UNMMatchupLayoutRoyalRumble
{
	GENERATED_BODY()
};

/** A tag team match: two a side, turned toward the middle. */
UCLASS(Blueprintable)
class PRJAKI_API UNMMatchupLayoutTag : public UNMMatchupLayout
{
	GENERATED_BODY()
public:
	UNMMatchupLayoutTag();
};

/** A triple threat: one each side and one in the middle behind. */
UCLASS(Blueprintable)
class PRJAKI_API UNMMatchupLayoutTripleThreat : public UNMMatchupLayout
{
	GENERATED_BODY()
public:
	UNMMatchupLayoutTripleThreat();
};

/** A handicap: the pair on the left, the lone man on the right. */
UCLASS(Blueprintable)
class PRJAKI_API UNMMatchupLayoutHandicap : public UNMMatchupLayout
{
	GENERATED_BODY()
public:
	UNMMatchupLayoutHandicap();
};

/** Referee: Triple Threat: the three with the referee last. */
UCLASS(Blueprintable)
class PRJAKI_API UNMMatchupLayoutRefereeTriple : public UNMMatchupLayout
{
	GENERATED_BODY()
public:
	UNMMatchupLayoutRefereeTriple();
};

/** Referee: Handicap (NM's layout 19). */
UCLASS(Blueprintable)
class PRJAKI_API UNMMatchupLayoutRefereeHandicap : public UNMMatchupLayout
{
	GENERATED_BODY()
public:
	UNMMatchupLayoutRefereeHandicap();
};
