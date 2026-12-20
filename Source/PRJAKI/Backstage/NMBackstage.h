// The backstage areas and the placeable actors a wrestler meets there. Docs/PRJAKI_Backstage.md

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Arena/NMProps.h"
#include "Backstage/NMAreaCamera.h"
#include "NMBackstage.generated.h"

class UArrowComponent;
class UBillboardComponent;
class UNMArenaData;
class UNMReverbPreset;

namespace NMVenue
{
	constexpr int32 FirstStage = 10;
	constexpr int32 Hallway = 20;
	constexpr int32 PoolHall = 21;
	constexpr int32 ParkingLot = 22;
	constexpr int32 BoilerRoom = 23;
	constexpr int32 LockerRoom = 24;
	inline bool IsStage(int32 V) { return V >= 10 && V <= 19; }
	inline bool IsRoom(int32 V) { return V >= 21 && V <= 24; }
	inline bool IsArea(int32 V) { return V >= 10; }
}

/** An animated screen of a stage area. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMAreaPanel
{
	GENERATED_BODY()
	/** The screen's mesh actor in this map. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "NM Backstage") TObjectPtr<AActor> Screen;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Backstage") TArray<TObjectPtr<class UTexture2D>> Frames;
	/** Updates per frame. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Backstage") int32 Period = 4;
	/** The screen material's texture parameter. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Backstage") FName TextureParameter = TEXT("BaseColorTexture");
};

/** One backstage area: one per area map, at the map's origin. */
UCLASS(meta = (DisplayName = "NM Backstage Area"))
class PRJAKI_API ANMBackstageArea : public AActor
{
	GENERATED_BODY()

public:
	ANMBackstageArea();
	virtual void BeginPlay() override;

	/** No Mercy's venue number: 10..19 a stage area, 20 the hallway, 21..24 the rooms. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Backstage") int32 Venue = 20;
	/** The game's own word for the area. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Backstage") FString AreaName;
	/** The area camera's numbers for this venue. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Backstage") FNMAreaCamera Camera;
	/** The crowd's level here (128 = the ring's). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Backstage|Sound", meta = (ClampMin = "0", ClampMax = "255")) int32 CrowdLevel = 0x50;
	/** No Mercy's reverb base here. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Backstage|Sound", meta = (ClampMin = "0", ClampMax = "127")) int32 EffectsSend = 0;
	/** The reverb preset here; None uses the arena's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Backstage|Sound", DisplayName = "Reverb Preset") TObjectPtr<UNMReverbPreset> ReverbPreset;
	/** Start position overrides for a match that starts here. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Backstage") TObjectPtr<UNMArenaData> AreaData;
	/** A stage area's animated screens. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Backstage") TArray<FNMAreaPanel> Panels;
	void StepPanels(int32 Clock);

	NM::FRingFrame GetFrame() const;
	void SetShown(bool bShown);
	bool IsShown() const { return bShown; }
	void GatherFloor(TArray<struct FNMObjFace>& Out) const;
	bool IsOverFloor(const FVector2D& P) const;
	static ANMBackstageArea* AreaOf(const AActor* A);
	static ANMBackstageArea* Find(const UWorld* World, int32 Venue);

private:
	bool bShown = true;
	UPROPERTY(VisibleAnywhere, Category = "NM Backstage") TObjectPtr<UBillboardComponent> Sprite;
	UPROPERTY() TArray<TObjectPtr<class UMaterialInstanceDynamic>> PanelMats;
};

/** A floor of an area, editable as a volume. */
UCLASS(meta = (DisplayName = "NM Area Floor"))
class PRJAKI_API ANMAreaFloor : public AActor
{
	GENERATED_BODY()

public:
	ANMAreaFloor();
	/** Its top is the floor (Role ObjectTop). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Area Floor") TObjectPtr<UNMHullBoxComponent> Hull_Floor;
	/** No Mercy's face id of the surface. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Floor") int32 FaceId = 0;
	/** The corners of a floor that is not a rectangle (actor frame, cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Area Floor", meta = (MakeEditWidget = true)) TArray<FVector> Corners;
	void GetQuadWorld(FVector Out[4]) const;
	bool ContainsWorld(const FVector2D& P) const;
};

/** One wall face of an area. */
UCLASS(meta = (DisplayName = "NM Wall"))
class PRJAKI_API ANMWall : public ANMStaticProp
{
	GENERATED_BODY()

public:
	ANMWall();
	void Build();
	virtual void GatherFaces(TArray<FNMFace>& Out) const override;
	void GetHullZ(float& OutLo, float& OutHi) const;
	/** The surface sound kind; -1 picks it by the face's flags. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Wall") int32 SoundKind = -1;
	/** In the bodies' collision lists. Off: thrown objects only. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Wall") bool bForBodies = true;
	/** In the objects' collision lists. Off: bodies only. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Wall") bool bForObjects = true;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Wall") TObjectPtr<UNMHullBoxComponent> Hull_Body;
};

/** A wall the crowd hands a weapon over. */
UCLASS(Blueprintable, meta = (DisplayName = "NM Weapon Wall"))
class PRJAKI_API ANMWeaponWall : public ANMWall
{
	GENERATED_BODY()

public:
	ANMWeaponWall();
	/** The reach anim into it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Wall") int32 ReachAnim = 0x3056;
};

/** Where a door leads. */
UENUM(BlueprintType)
enum class ENMDoorTo : uint8
{
	Venue UMETA(DisplayName = "An area (Destination Venue)", ToolTip = "The low byte: a fixed area"),
	ArenaStageArea UMETA(DisplayName = "The arena's stage area (0x8000: venue + 10)", ToolTip = "From an arena's ring: the stage area of the arena being played"),
	Ring UMETA(DisplayName = "The ring (0x4000: venue - 10)", ToolTip = "From a stage area: its arena's ring"),
	MatchStageArea UMETA(DisplayName = "The match arena's stage area (0x2000)", ToolTip = "From the hallway: the stage area of the arena the match began in")
};

/** How the CPU aims its backstage whip at the way back. */
UENUM(BlueprintType)
enum class ENMCPUWayBack : uint8
{
	None UMETA(DisplayName = "Not the way back"),
	Heading UMETA(DisplayName = "Heading (-z, diagonally toward x = 0 past 180)", ToolTip = "The stage areas and the hallway: the D-pad along the arrow, turned 45 degrees toward the area's middle line when farther than CPU Heading Half Width from it"),
	Point UMETA(DisplayName = "Point", ToolTip = "The rooms: the D-pad toward the CPU Target point")
};

/** A door: bodies whipped into it go through to the area behind it. */
UCLASS(Blueprintable, meta = (DisplayName = "NM Door"))
class PRJAKI_API ANMDoor : public ANMWall
{
	GENERATED_BODY()

public:
	ANMDoor();
	virtual void BeginPlay() override;
	virtual void GatherFaces(TArray<FNMFace>& Out) const override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Door") ENMDoorTo Destination = ENMDoorTo::Venue;
	/** The venue it leads to (20 the hallway, 21..24 the rooms). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Door", meta = (EditCondition = "Destination == ENMDoorTo::Venue")) int32 DestinationVenue = 20;
	/** Hide the bodies going through a few updates in. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Door") bool bHideBodies = true;
	/** A run-in who comes while the match is here enters by this door. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Door") bool bRunInEntry = false;
	/** The CPU's whip back toward the ring aims here. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Door|CPU") ENMCPUWayBack CPUWayBack = ENMCPUWayBack::None;
	/** Distance from the middle line beyond which the CPU turns toward it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Door|CPU") float CPUHeadingHalfWidth = 180.f;
	/** The door's open and closed looks. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "NM Door") TArray<TObjectPtr<AActor>> OpenLook;
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "NM Door") TArray<TObjectPtr<AActor>> ClosedLook;

	/** Where bodies coming in through this door stand and face. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Door") TObjectPtr<UArrowComponent> Arrival;
	/** The CPU's whip target or heading. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Door") TObjectPtr<UArrowComponent> CPUTarget;

	ANMBackstageArea* GetArea() const { return ANMBackstageArea::AreaOf(this); }
	int32 LeadsTo(int32 FromVenue, int32 MatchArena) const;
	void GetArrival(FVector2D& OutPos, float& OutFacingDeg, float Back = 0.f) const;
	void GetCPUTarget(FVector2D& OutPoint, FVector2D& OutHeading) const;
	void SetClosed(bool bClosed);
	void SetLadderClosed(bool bOn) { bLadderClosed = bOn; }
	bool IsClosed() const { return bClosed; }

private:
	bool bClosed = false;
	bool bLadderClosed = false;
};

/** How a raised area comes apart. */
UENUM(BlueprintType)
enum class ENMRaisedBreak : uint8
{
	None UMETA(DisplayName = "Unbreakable (the trailer)"),
	PoolTable UMETA(DisplayName = "Pool table (set 11: legs gone, top and rails drop, rails tip out)"),
	LockerTable UMETA(DisplayName = "Locker table (set 14: two halves split and fall)")
};

/** A raised area of a room, like the announce table. */
UCLASS(Blueprintable, meta = (DisplayName = "NM Raised Area"))
class PRJAKI_API ANMRaisedArea : public ANMAnnounceTable
{
	GENERATED_BODY()

public:
	ANMRaisedArea();
	/** The location bit while a wrestler is on top. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Raised Area") int32 LocationBit = 0x100;
	/** The intact bit; 0 unbreakable. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Raised Area") int32 IntactBit = 8;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Raised Area") ENMRaisedBreak BreakStyle = ENMRaisedBreak::PoolTable;
	/** The throw-onto bit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Raised Area") int32 ThrowOntoBit = 0x40;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Raised Area") int32 TossOffBit = 0x80;
	/** The pieces' turn, NM degrees about y. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Raised Area") float PiecesYawNM = 0.f;
	/** Its sides sound as a box. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Raised Area") bool bBoxSound = true;
	/** The climb planes used while getting on or off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Raised Area") TArray<int32> ClimbPlaneIds;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Raised Area", meta = (MakeEditWidget = true)) TArray<FVector> ClimbPlaneA;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Raised Area", meta = (MakeEditWidget = true)) TArray<FVector> ClimbPlaneB;

	virtual void Build() override;
	virtual int32 TopLocationBit() const override { return LocationBit; }
	virtual void BuildClimbOverride(const FVector2D& FaceN, TArray<FNMFace>& Out) const override;
	virtual void StartBreakAnim(bool bSlow) override;
	virtual void RestoreIntactLook() override;
	virtual void StepAnim() override;
	virtual void PresentAnim(float Alpha) override;
	virtual void ShowGone() override;
	virtual void ShowReplayLook(bool bIntactLook) override;
	virtual FString DescribePose() const override;
	bool IsBreakable() const { return BreakStyle != ENMRaisedBreak::None; }

private:
	void ApplyRaised(float Alpha);
	FTransform PieceAt(int32 K) const;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Pieces;
	TArray<FTransform> PieceRest, PiecePrev, PieceCur;
	TArray<bool> PieceHidden;
	int32 BreakState = 0;
	int32 BreakCount = 0;
	int32 BreakDelay = 0;
	bool bBreakSlow = false;
	bool bAllHidden = false;
};

/** One of the locker room's folding chairs. */
UCLASS(Blueprintable, meta = (DisplayName = "NM Locker Chair"))
class PRJAKI_API ANMLockerChair : public ANMRingSteps
{
	GENERATED_BODY()

public:
	ANMLockerChair();
	/** Which chair: 0 chair A, 1 chair B. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Locker Chair") int32 ChairIndex = 0;
	/** The object it becomes (11, the chair). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Locker Chair") int32 ObjectType = 11;
	/** The table face freed once this chair is gone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Locker Chair") int32 FreesTableFace = 0xC5;
	virtual void GatherFaces(TArray<FNMFace>& Out) const override;
	virtual int32 PickedObjectType() const override { return ObjectType; }
};

/** A weapon a room may have lying in it, and its weight (per mille). */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMRoomWeapon
{
	GENERATED_BODY()
	/** The object type (a DT_NM_Weapons row). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Room Weapons") int32 Type = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Room Weapons") int32 Weight = 100;
};

/** The weapons lying in a room, drawn by weight on every arrival. */
UCLASS(Blueprintable, meta = (DisplayName = "NM Room Weapons"))
class PRJAKI_API ANMRoomWeapons : public AActor
{
	GENERATED_BODY()

public:
	ANMRoomWeapons();
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Room Weapons") TArray<FNMRoomWeapon> Weapons;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Room Weapons") int32 Count = 3;
	/** Where they lie, in the actor's frame (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Room Weapons", meta = (MakeEditWidget = true)) TArray<FVector> Spots;
	void Spawn(class ANMPropManager* Props) const;

private:
	UPROPERTY(VisibleAnywhere, Category = "NM Room Weapons") TObjectPtr<UBillboardComponent> Sprite;
};
