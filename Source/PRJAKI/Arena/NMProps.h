// No Mercy's ringside props and objects (Docs/NM_PropsWeapons.md)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/NMData.h"
#include "Arena/NMPropHull.h"
#include "NMProps.generated.h"

class ANMWrestler;
class UStaticMeshComponent;
class UDataTable;

/** Face interaction flags. */
namespace NMFace
{
	constexpr int32 ExitDown = 0x0004;
	constexpr int32 ClimbUp = 0x0008;
	constexpr int32 RunEntry = 0x0010;
	constexpr int32 Crowd = 0x0020;
	constexpr int32 PlaceGrab = 0x0040;
	constexpr int32 ThrowTarget = 0x0080;
	constexpr int32 WhipInto = 0x0100;
	constexpr int32 Backstage = 0x0200;
	constexpr int32 Post = 0x10000;
}

struct FNMObjFace;

struct FNMFace
{
	FVector2D A = FVector2D::ZeroVector, B = FVector2D::ZeroVector;
	FVector2D N = FVector2D::ZeroVector;
	int32 Id = 0;
	int32 Flags = 0;
	int32 Word26 = 0;
	int32 Axis = 0;
	class ANMProp* Owner = nullptr;
};

/** The common part of every NM prop: a type / id, the intact flag, its model, its sound row. */
UCLASS(Abstract, Blueprintable)
class PRJAKI_API ANMProp : public AActor
{
	GENERATED_BODY()

public:
	ANMProp();

	/** Static prop: the venue faces it adds to a face list (nothing once removed / broken). */
	virtual void GatherFaces(TArray<FNMFace>& Out) const {}
	bool IsIntact() const { return bIntact; }
	int32 GetPropType() const { return PropType; }
	/** The instant replay: show the model as it was in the replayed update. */
	virtual void ShowReplayLook(bool bIntactLook) { SetMeshesHidden(!bIntactLook); }
	void GatherHullFaces(ENMHullRole HullRole, TArray<FNMFace>& Out, bool bFreeStanding = false) const;
	/** The actor moved since the faces were last read. */
	bool HasMoved() const { return !LastTransform.Equals(GetActorTransform(), 1.e-3); }
	void MarkPlaced() { LastTransform = GetActorTransform(); }
	/** nm.PropDebug: show the hull components in game. */
	void ShowHulls(bool bShow);

protected:
	/** The Blueprint's model parts (static mesh components named Prefix*), in name order. */
	void LinkParts(const FString& Prefix);
	/** The ring model's pieces whose static mesh name starts with Prefix. */
	void LinkMeshes(const FString& Prefix);
	void SetMeshesHidden(bool bHide);
	/** A wall A -> B whose normal points away from Inside. */
	void AddWall(TArray<FNMFace>& Out, const FVector2D& A, const FVector2D& B, const FVector2D& Inside, int32 Id, int32 Flags) const;

	/** Weapons: the object type (the row W_<type> of DT_NM_Weapons). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") int32 PropType = 0;
	UPROPERTY(VisibleAnywhere, Category = "NM") bool bIntact = true;
	UPROPERTY(VisibleAnywhere, Category = "NM") int32 SoundRow = 0;
	UPROPERTY() TArray<TWeakObjectPtr<AActor>> Meshes;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	FTransform LastTransform = FTransform::Identity;
};

/** A static venue prop: walls built once, removed / broken during the match. */
UCLASS(Abstract)
class PRJAKI_API ANMStaticProp : public ANMProp
{
	GENERATED_BODY()

public:
	virtual void GatherFaces(TArray<FNMFace>& Out) const override;
	/** Hide the model and drop the faces (the steps picked up). */
	virtual void Remove();
	/** Whole and shown again at an area change (the steps put back, a chair standing). */
	virtual void Restore();
	/** The surface its faces are made of (impact sounds by the arena's style); null = NM's sound for the face. */
	UPROPERTY() TObjectPtr<class UNMPhysicalMaterial> Surface;

protected:
	TArray<FNMFace> Faces;
};

/** Barricade: solid, the crowd-weapon source, the aisle end. */
UCLASS()
class PRJAKI_API ANMBarricade : public ANMStaticProp
{
	GENERATED_BODY()
public:
	void Build();
	/** The back wall: notched while an announce table stands in it, straight otherwise. */
	virtual void GatherFaces(TArray<FNMFace>& Out) const override;
	/** Several rings without the barricade. */
	void AddOuterWalls(TArray<FNMFace>& Out, const FBox2D& World) const;
	bool CloseAisleEnd();
	TArray<TWeakObjectPtr<class ANMAnnounceTable>> Tables;
	/** A door entity stands at the aisle end. */
	bool bAisleDoor = false;
};

/** The ladder match's aisle gate, a quad across the aisle drawn only in a ladder match. */
UCLASS()
class PRJAKI_API ANMAisleGate : public AActor
{
	GENERATED_BODY()
public:
	ANMAisleGate();
	virtual void BeginPlay() override;
	UPROPERTY(VisibleAnywhere, Category = "NM") TObjectPtr<USceneComponent> GateRoot;
	UPROPERTY(VisibleAnywhere, Category = "NM") TObjectPtr<UStaticMeshComponent> Gate;
	void ShowForMatch(bool bLadder);
};

/** Ring skirt seen from the floor: the middles allow climb in, place / grab and throw in. */
UCLASS()
class PRJAKI_API ANMRingSkirt : public ANMStaticProp
{
	GENERATED_BODY()
public:
	void Build();
};

/** Ring steps: a wall, climbed to the apron from the front, picked up. */
UCLASS(Blueprintable)
class PRJAKI_API ANMRingSteps : public ANMStaticProp
{
	GENERATED_BODY()
public:
	void Build(class ANMPropManager* InManager, int32 InIndex);
	virtual void GatherFaces(TArray<FNMFace>& Out) const override;
	int32 GetIndex() const { return Index; }
	/** Where the wrestler stands to pick them up. */
	FVector2D PickSpot() const { return FVector2D(NM::DrawnToGame(GetActorTransform().TransformPosition(LocalPickSpot))); }
	/** The back of the footprint touches the ring skirt. */
	bool IsAgainstRing() const;

	/** The object it becomes when picked up (the steps, type 19; a locker room chair, type 11). */
	virtual int32 PickedObjectType() const { return 19; }
	/** Which of NM's steps (0: +x +z, 1: -x -z); the array order of ANMPropManager::GetSteps. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") int32 StepsOrder = 0;
	/** The pick-up spot in the actor's frame. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") FVector LocalPickSpot = FVector::ZeroVector;

protected:
	int32 Index = 0;
	TWeakObjectPtr<class ANMPropManager> Manager;
};

/** The announce table; breaks under a move. */
UCLASS(Blueprintable)
class PRJAKI_API ANMAnnounceTable : public ANMStaticProp
{
	GENERATED_BODY()
public:
	virtual void Build();
	virtual void GatherFaces(TArray<FNMFace>& Out) const override;
	/** The table top gives way (everyone on top falls) and the models collapse. */
	void Break();
	/** Whole again, its pieces at rest. */
	virtual void Restore() override;
	/** The walls of the table top. */
	void GatherTopFaces(TArray<FNMFace>& Out) const;
	/** Over the top quad. */
	bool IsOver(const FVector2D& P) const;
	/** The height a body stands at on top (100 in NM). */
	float GetStandHeight() const;
	/** The object surface in game space, and the top walls' normals. */
	void GatherObjectTop(TArray<struct FNMObjFace>& Out) const;
	/** The body walls' height range. */
	void GetBodyZ(float& OutLo, float& OutHi) const;
	/** The back edge in game space. */
	bool GetBackEdge(FVector2D& A, FVector2D& B) const;
	/** The barricade cut its wall for this table: no back face of its own. */
	void SetInNotch(bool bIn) const { bInNotch = bIn; }
	/** The climb anims' override: the two planes beside the crossed face. */
	virtual void BuildClimbOverride(const FVector2D& FaceN, TArray<FNMFace>& Out) const;
	/** Start the collapse; slow = one step every 3 updates (the replay's slow motion). */
	virtual void StartBreakAnim(bool bSlow);
	/** Every model back to rest, shown, the animation off (the replay shows the table intact). */
	virtual void RestoreIntactLook();
	/** One update of the animation (every frame, replays included). */
	virtual void StepAnim();
	virtual void PresentAnim(float Alpha);
	/** The regression record (-NMLogProps): the models' world poses, as shown after this update. */
	virtual FString DescribePose() const;
	/** The model as NM shows it after the live break. */
	virtual void ShowGone();
	/** The location bit while standing on it. */
	virtual int32 TopLocationBit() const { return 0x40; }
	int32 GetAnimState() const { return AnimState; }
	/** Unused by the table (its replay look is the animation above). */
	virtual void ShowReplayLook(bool bIntactLook) override;
private:
	/** A hull component by role. */
	const UNMHullBoxComponent* Hull(ENMHullRole HullRole) const;
	/** The pose of piece K's pivot relative to the actor: rest + the current angle / drop. */
	FTransform PiecePose(int32 K) const;
	void ApplyPieces(float Alpha);
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Pivots;
	TArray<FTransform> RestPose, PrevPose, CurPose;
	float Angle[3] = { 0.f, 0.f, 0.f };
	float TopY = 0.f;
	uint8 AnimState = 0;
	uint8 Count = 0;
	bool bSlow = false;
	uint8 Sub = 0;
	bool bShownHidden = false;
	mutable bool bInNotch = false;
};

/** One face of the object collision lists. */
struct FNMObjFace
{
	FVector V[4];
	FVector N = FVector::UpVector;
	bool bGround = false;
};

/** A dynamic object: a weapon, or the steps once picked up. */
UCLASS(Blueprintable)
class PRJAKI_API ANMObject : public ANMProp
{
	GENERATED_BODY()

public:
	ANMObject();

	void InitObject(int32 InType, const FNMWeaponRow& InRow);
	/** An object placed in the level: resting where it stands; no ground under it -> it falls. */
	void InitPlaced(const FNMWeaponRow& InRow, class ANMPropManager* InManager);
	void StepObject(class ANMPropManager* Manager);
	void UpdatePresentation(float Alpha);
	void PlaySound(const ANMWrestler* W, int32 Col) const;
	void GetContactWorld(TArray<FVector>& Out) const;
	/** The circle through the contact points against the victim's head / pelvis. */
	bool CircleHits(const FVector2D& From, const ANMWrestler* Victim) const;
	/** The circle alone: its centre and radius on the ground plane and the height it is tested at. */
	bool HitCircle(const FVector2D& From, FVector2D& OutCentre, float& OutRadius, float& OutY) const;
	/** The held object's contact points in the holder's pose shown after the previous update. */
	void GetHeldContacts(TArray<FVector>& Out) const;
	static bool LogicBoneWorld(const ANMWrestler* W, int32 Frame, const TCHAR* Bone, FTransform& Out);
	/** The same at a time of the anim in seconds. */
	static bool LogicBoneWorldAt(const ANMWrestler* W, float Seconds, const TCHAR* Bone, FTransform& Out);
	/** The same for any clip of his, his model standing at Actor. */
	static bool LogicBonePose(const ANMWrestler* W, const class UAnimMontage* Seq, float Seconds, const FTransform& Actor, const TCHAR* Bone, FTransform& Out);
	bool GetHeldEndsAt(float Seconds, FVector& OutA, FVector& OutB) const;
	/** The held object's frame relative to the hand bone. */
	static FTransform GripRelative(const class USkeletalMeshComponent* M, FName Bone, const FVector& Grip);
	/** The same for a mesh asset (its skeleton's reference pose). */
	static FTransform GripRelativeOnMesh(const class USkeletalMesh* Asset, FName Bone, const FVector& Grip);
	/** Top quad crossed by a vertical segment (the feet / body-landing tests). */
	bool TopCrossedBy(const FVector& P, float Up, float Down) const;

	/** Room objects: lying at rest at At (game x, z, height) with these four angles. */
	void InitResting(const FVector& At, int32 InA50, int32 InA54, int32 InA58, int32 InA5C);
	/** Release modes: 0 knocked loose, 1 put down, 2 laid flat, 3 thrown, 4 deleted. */
	void Release(int32 Mode, ANMWrestler* From);
	void Acquire(ANMWrestler* By);

	ANMWrestler* GetHolder() const { return Holder.Get(); }
	ANMWrestler* GetOwnerWrestler() const { return OwnerWrestler.Get(); }
	/** The ring whose frame Pos / Vel are in: where it was spawned / last held. */
	class ANMRingActor* GetRing() const { return ObjRing.Get(); }
	void SetRing(class ANMRingActor* InRing);
	bool IsResting() const { return (Flags & 0x0004) != 0 && !Holder.IsValid(); }
	bool IsLive() const { return (Flags & 0x0080) != 0 && !(Flags & 0x0400); }
	/** Low catch: deflected, no longer a live projectile. */
	void Deflect() { Flags = (Flags & ~0x0080) | 0x0020; ReleasePoint = Pos; }
	/** Game space: held = where the hand shows it (drawn, mirrored back), else the logic position. */
	FVector GetObjectLocation() const { return Holder.IsValid() ? NM::DrawnToGame(GetActorLocation()) : Pos; }
	const FNMWeaponRow& GetRow() const { return Row; }
	int32 GetClassIndex() const { return Row.ClassIndex; }
	bool Wears() const { return Row.Durability > 0; }
	bool IsBroken() const { return bBroken; }
	int32 GetHp() const { return Hp; }
	/** Lying still and whole: a broken weapon stays on the floor and is never offered for pick-up. */
	bool IsPickable() const { return IsResting() && !bBroken; }
	float DamageScale() const;
	/** Takes Cost off its hit points; at 0 it breaks. */
	bool Wear(int32 Cost, const ANMWrestler* At);
	void Break(const ANMWrestler* At);
	/** The break's effects where the weapon broke, and (bSound) its break recording. */
	void PlayBreakEffects(const ANMWrestler* At, float TimeScale = 1.f, bool bSound = true, int32 AgeUpdates = 0);
	/** Whole or broken, with the matching place in the hand. */
	virtual void ShowReplayLook(bool bIntactLook) override;
	bool PlayRowSound(const TArray<FNMWeaponSound>& Set, const ANMWrestler* W) const;
	void PlayGrab(const ANMWrestler* W) const { PlayRowSound(Row.GrabSounds, W); }
	/** The held object's frame in the holder's hand bone. */
	FTransform HeldRelative(const class USkeletalMeshComponent* M, FName Bone) const;
	/** The thrown object hit someone (one hit per target): it flies on. */
	TWeakObjectPtr<ANMWrestler> LastHit;

	static constexpr int32 FlagUpright = 0x0100;
	static constexpr int32 FlagWobble = 0x2000;
	static constexpr int32 FlagTopple = 0x4000;
	static constexpr int32 FlagOpen = 0x8000;
	int32 GetFlags() const { return Flags; }
	bool IsLadder() const { return PropType == 25; }
	bool IsUpright() const { return (Flags & FlagUpright) != 0; }
	/** Row 6: the ladder standing open. */
	void InitLadderStanding(const FVector& At);
	/** Row 3: the prize, hanging with no velocity and no gravity. */
	void InitPrize(const FVector& At, int32 InA50, int32 InA54, int32 InA58);
	/** The two halves open to 9.5 degrees (bOpen) or close, over that many rendered updates. */
	void SetHinge(bool bOpen, int32 Frames);
	float GetHingeDeg() const { return HingeDeg; }
	/** The replay: the halves shown open or closed, the logic's own angle untouched. */
	void ShowReplayHinge(bool bOpen);
	void ShowLiveHinge() { ReplayHingeShown = -1; ApplyHinge(); }
	int32 ReplayHingeShown = -1;
	/** How far the ladder is turned from standing upright (drawn axes, ring-local). */
	FQuat LadderTilt() const;
	int32 GetA50() const { return A50; }
	int32 GetA54() const { return A54; }
	FQuat GetLogicOrientation() const { return Orientation(); }
	/** A mounting wrestler's collision push moves the ladder with him. */
	void NudgeLadder(const FVector2D& D) { Pos.X += D.X; Pos.Y += D.Y; SavedPos.X += D.X; SavedPos.Y += D.Y; }
	/** Something disturbed the standing ladder. */
	void KnockLadder(int32 Kind, const FVector2D& Dir);
	/** For a ladder being stood up: released upright, pinned down at 10 an update with no gravity. */
	void ReleaseUpright(ANMWrestler* From);
	/** The ladder's heading F, 12-bit (0 = +z, 0x400 = +x). */
	int32 LadderHeading12() const;
	bool IsToppling() const { return (Flags & FlagTopple) != 0; }
	/** Can be lifted: resting, not toppling, nobody on it. */
	bool IsLadderFree() const { return Climber[0] == -1 && Climber[1] == -1 && !(Flags & FlagTopple); }
	/** The climbers of side 0 / side 1: wrestler slots, -1 = free. */
	int32 Climber[2] = { -1, -1 };

protected:
	void Collide(ANMPropManager* Manager, FVector& Out);
	void LieFlat();
	FQuat Orientation() const;
	/** The four angles from a world rotation and the root yaw. */
	void AnglesFromWorld(const FQuat& World, const FQuat& Root);
	void CacheContacts();

	UPROPERTY(VisibleAnywhere, Category = "NM") TObjectPtr<USceneComponent> Model;
	UPROPERTY() FNMWeaponRow Row;
	TWeakObjectPtr<ANMWrestler> Holder, OwnerWrestler;
	TWeakObjectPtr<ANMPropManager> Manager;
	TWeakObjectPtr<class ANMRingActor> ObjRing;
	int32 Flags = 0x0004;
	FVector Pos = FVector::ZeroVector, PrevPos = FVector::ZeroVector, Vel = FVector::ZeroVector, Acc = FVector::ZeroVector;
	FVector ReleasePoint = FVector::ZeroVector;
	/** The four angles (12-bit, NM drawn space). */
	int32 A50 = 0, A54 = 0, A58 = 0, A5C = 0, Spin = 0;
	FQuat PrevQuat = FQuat::Identity;
	TArray<FVector> Contacts;
	/** The contact points in the actor's frame (Hull_Contact). */
	TArray<FVector> ContactLocal;
	int32 Timer = 0;
	/** The stand-up timer, the wobble, the topple. */
	void StepLadder(ANMPropManager* M);
	int32 WobbleCount = 0;
	FVector SavedPos = FVector::ZeroVector;
	int32 Rate50 = 0, Rate54 = 0, Acc50 = 0, Acc54 = 0;
	bool bStandOnRelease = false;
	/** One rendered update of the hinge, the two halves turned about the top. */
	void StepHinge();
	void ApplyHinge();
	float HingeDeg = 0.f;
	bool bHingeClosing = false;
	int32 HingeFrames = 0;
	bool bHingeBuilt = false;
	TArray<FTransform> HingeRest;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> HingeParts;
	TArray<int8> HingeSide;
	int32 Hp = 0;
	bool bBroken = false;
	FVector BrokeAt = FVector::ZeroVector;
	bool bLookBroken = false;
	bool bPartsBuilt = false;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> WholeParts;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> BrokenParts;
	friend class ANMPropManager;
};

/** Owns the venue's props and the object rows; the wrestlers query it for faces, weapons and the table. */
UCLASS()
class PRJAKI_API ANMPropManager : public AActor
{
	GENERATED_BODY()

public:
	ANMPropManager();

	void Setup(const TArray<ANMWrestler*>& InWrestlers, const TArray<TObjectPtr<class ANMRingActor>>& InRings);
	/** The match's bodies changed (a Royal Rumble entrant took a slot). */
	void SetWrestlers(const TArray<ANMWrestler*>& InWrestlers) { Wrestlers.Reset(); for (ANMWrestler* W : InWrestlers) { Wrestlers.Add(W); } }
	void StepProps();
	void UpdatePresentation(float Alpha);
	/** The furniture animation, every update including replays: the table collapse. */
	void StepVenue();
	void PresentVenue(float Alpha);

	/** The floor face list (venue 0) with every intact prop. */
	const TArray<FNMFace>& GetFloorFaces() const;
	const FNMFace* FindPushedFace(const FVector2D& Pelvis, const FVector2D& Stick, int32 Flags) const;
	ANMRingSteps* GetSteps(int32 Index) const { return Steps.IsValidIndex(Index) ? Steps[Index].Get() : nullptr; }
	int32 NumSteps() const { return Steps.Num(); }
	/** The placed announce tables, in actor-name order. */
	const TArray<TObjectPtr<ANMAnnounceTable>>& GetTables() const { return Tables; }
	/** The placed Fight for NY props (NMFFNYEntity.h), in name order. */
	const TArray<TObjectPtr<class ANMFFNYEntity>>& GetEntities() const { return Entities; }
	class UNMFFNYHotspotComponent* NearestEntityHotspot(const FVector2D& P, float MaxOut, FNMFace& OutFace, class ANMFFNYEntity*& OutEntity) const;
	class UNMFFNYHotspotComponent* HotspotAlong(const FVector2D& P, const FVector2D& Dir, float Reach, FNMFace& OutFace, class ANMFFNYEntity*& OutEntity) const;
	ANMAnnounceTable* GetTable() const { return Tables.Num() ? Tables[0].Get() : nullptr; }
	/** The intact table whose top quad contains P (game space of the active ring). */
	ANMAnnounceTable* FindTableOver(const FVector2D& P) const;
	/** Any table (intact or not) whose top quad contains P: where a -NMOut=table start stands. */
	ANMAnnounceTable* FindAnyTableOver(const FVector2D& P) const;
	/** The height of the surface a lying object at P is drawn on. */
	float SurfaceUnder(const FVector2D& P) const;

	/** A crowd weapon or a given type, held by W. */
	ANMObject* SpawnObject(int32 Type, ANMWrestler* W);
	/** The arena holds four loose weapons at once, a ladder match's prize among them, and one more for each set of ring steps no longer in place. */
	bool HasFreeObjectRow() const;
	/** Somebody is on these ring steps. */
	bool StepsInUse(int32 Index) const;
	/** The nearest resting object within 100 (xz) of P and -15..80 above the base. */
	ANMObject* FindRestingObject(const FVector& P, float BaseZ) const;
	/** The first free resting object over P, or within R of it. */
	ANMObject* FindObjectNearJoint(const FVector& P, float R) const;
	/** The crowd's weapon for this reach. */
	int32 PickCrowdType() const;
	/** The arena's ticked games (UNMArenaData::WeaponPools; No Mercy alone without arena data). */
	int32 CrowdPoolMask() const;
	/** That type's game is one the arena ticks. */
	bool InCrowdPool(int32 Type) const;
	int32 OwnObjectFor(const ANMWrestler* W) const;
	int32 RunInObjectFor(const ANMWrestler* W) const;
	/** The Aisle Weapon Draw whose area holds P (game space of the active ring), or null. */
	class ANMAisleWeaponDraw* FindAisleDraw(const FVector2D& P) const;
	const FNMMoveRow* GenericRecord(int32 Index) const;
	const FNMMoveRow* WeaponRecord(const FNMWeaponRow& Weapon, int32 K) const;
	/** A row of the generic table by name (VPW2's mount records VM_<index>). */
	const FNMMoveRow* NamedRecord(const TCHAR* Name) const;

	/** The rebuild after a prop changed (steps removed, table broken, an actor moved). */
	void RebuildFaces();
	/** Dev switches -NMTableAt, -NMTable2At, -NMStepsAt, -NMPlaceObj. */
	void ApplyDevPlacement();
	static void BuildRingObjectFaces(TArray<FNMObjFace>& OutRing, TArray<FNMObjFace>& OutFloor);
	/** Several rings without the barricade. */
	FBox2D OuterFloor = FBox2D(ForceInit);
	void BuildOuterFloor(TArray<FNMFace>& InOutFloorFaces, TArray<FNMObjFace>& InOutObjFloor) const;
	const TArray<FNMObjFace>& ObjectFaces(const FVector& B) const;
	void SetFx(class UNMMatchFX* InFx) { Fx = InFx; }
	void SetupLadderMatch(bool bBelt);
	bool IsLadderMatch() const { return bLadderMatch; }
	ANMObject* GetLadder() const { return Ladder; }
	ANMObject* GetPrize() const { return Prize; }
	/** -NMLogProps: the per-update regression record and the current face lists. */
	void LogProps() const;
	void LogFaces(const TCHAR* Why) const;
	class UNMMatchFX* GetFx() const { return Fx; }

	/** The area the match is in (null: the ring). */
	void SetActiveArea(class ANMBackstageArea* Area);
	class ANMBackstageArea* GetActiveArea() const { return ActiveArea; }
	/** At an area change: every object freed, in a hand or lying. */
	void ClearObjects();
	/** Every raised area and chair of the active area whole again. */
	void RestoreAreaProps();
	/** The active room's weapons laid (its ANMRoomWeapons). */
	void SpawnAreaWeapons();
	/** The doors of the active area, or of the arena's map while in the ring. */
	const TArray<TObjectPtr<class ANMDoor>>& GetDoors() const { return Doors; }
	/** The active area's door that leads to Venue (the arrival side of a door change), or null. */
	class ANMDoor* FindDoorTo(int32 Venue, int32 MatchArena) const;
	/** The door whose face this is (null: not a door). */
	class ANMDoor* DoorOf(const FNMFace& F) const;
	/** The locker table's faces are no throw target while their chair stands in front of them. */
	bool IsThrowBlockedByChair(const FNMFace& F) const;
	/** The Championship's rule: every door of every area drawn closed and refused. */
	void SetDoorsClosed(bool bClosed);

private:
	/** Builds an area's prop lists the first time it is entered. */
	void GatherAreaProps(class ANMBackstageArea* Area);
	UPROPERTY() TObjectPtr<class ANMBackstageArea> ActiveArea;
	UPROPERTY() TArray<TObjectPtr<ANMAnnounceTable>> RingTables;
	UPROPERTY() TArray<TObjectPtr<ANMRingSteps>> RingSteps;
	UPROPERTY() TArray<TObjectPtr<class ANMFFNYEntity>> RingEntities;
	UPROPERTY() TArray<TObjectPtr<class ANMDoor>> RingDoors;
	UPROPERTY() TArray<TObjectPtr<class ANMDoor>> Doors;
	UPROPERTY() TArray<TObjectPtr<class ANMWall>> AreaWalls;
	UPROPERTY() TArray<TObjectPtr<class ANMBackstageArea>> BuiltAreas;
	bool bDoorsClosed = false;

	void BuildTableLists(TArray<TArray<FNMObjFace>>& OutTables, TArray<FNMObjFace>& InOutFloor) const;
	void DrawHullDebug() const;
	UPROPERTY() TArray<TObjectPtr<UClass>> PreloadedObjectClasses;
	TArray<TArray<FNMObjFace>> ObjTables;
	TMap<const class ANMRingActor*, TArray<TArray<FNMObjFace>>> ExtraObjTables;

	UPROPERTY() TArray<TObjectPtr<ANMWrestler>> Wrestlers;
	UPROPERTY() TArray<TObjectPtr<class ANMRingActor>> Rings;
	UPROPERTY() TArray<TObjectPtr<ANMRingSkirt>> ExtraSkirts;
	UPROPERTY() TObjectPtr<ANMBarricade> Barricade;
	UPROPERTY() TObjectPtr<ANMRingSkirt> Skirt;
	UPROPERTY() TArray<TObjectPtr<ANMRingSteps>> Steps;
	UPROPERTY() TArray<TObjectPtr<ANMAnnounceTable>> Tables;
	UPROPERTY() TArray<TObjectPtr<class ANMFFNYEntity>> Entities;
	UPROPERTY() TArray<TObjectPtr<ANMObject>> Objects;
	UPROPERTY() TObjectPtr<UDataTable> WeaponTable;
	UPROPERTY() TObjectPtr<UDataTable> GenericTable;
	/** Every object model of both tables, loaded at match start (ANMObject::InitObject resolves them on spawn). */
	UPROPERTY() TArray<TObjectPtr<class UStaticMesh>> PreloadedObjectMeshes;
	TArray<FNMFace> FloorFaces;
	TArray<FNMObjFace> ObjRing, ObjFloor;
	TArray<FNMObjFace> ObjNone;
	UPROPERTY() TObjectPtr<class UNMMatchFX> Fx;
	bool bLadderMatch = false;
	UPROPERTY() TObjectPtr<ANMObject> Ladder;
	UPROPERTY() TObjectPtr<ANMObject> Prize;
};

/** One row of an Aisle Weapon Draw's chances: from this much spirit up, this many chances in a thousand. */
USTRUCT(BlueprintType)
struct FNMSpiritChance
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM", DisplayName = "Spirit At Least", meta = (ClampMin = 0, ClampMax = 100)) int32 SpiritAtLeast = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM", DisplayName = "Chance In 1000", meta = (ClampMin = 0, ClampMax = 1000)) int32 ChanceInThousand = 0;
};

/** WCW/nWo Revenge's weapon from behind the stage. */
UCLASS(Blueprintable, meta = (DisplayName = "NM Aisle Weapon Draw"))
class PRJAKI_API ANMAisleWeaponDraw : public AActor
{
	GENERATED_BODY()

public:
	ANMAisleWeaponDraw();

	/** Where it can be done: a wrestler on the floor whose feet are inside it. +X is the way up the aisle. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Aisle Weapon Draw") TObjectPtr<class UBoxComponent> Area;
	/** He must face up the aisle within this many degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Aisle Weapon Draw", DisplayName = "Facing Angle", meta = (ClampMin = "0", ClampMax = "180")) float FacingAngle = 60.f;
	/** How long he is gone, in updates. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Aisle Weapon Draw", DisplayName = "Run Out Updates", meta = (ClampMin = "1")) int32 RunOutUpdates = 30;
	/** On the way back he runs on this far past the stage end before he is free. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Aisle Weapon Draw", DisplayName = "Stop Inside", meta = (ClampMin = "0")) float StopInside = 40.f;
	/** The chance that he finds something, by his spirit: the first row whose Spirit At Least he has. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Aisle Weapon Draw", DisplayName = "Chance By Spirit") TArray<FNMSpiritChance> ChanceBySpirit;

	/** The way up the aisle in game space (the active ring's frame). */
	FVector2D AisleDirection() const;
	/** P (game space) is inside the Area's footprint. */
	bool Holds(const FVector2D& P) const;
	/** How far P (game space) is inside the stage end, along the aisle; negative beyond it. */
	float InsideStageEnd(const FVector2D& P) const;
	/** P (game space) moved across the aisle onto the Area's middle line. */
	FVector2D OntoMiddleLine(const FVector2D& P) const;
	/** His chance in a thousand for this spirit. */
	int32 ChanceFor(float Spirit) const;

#if WITH_EDITORONLY_DATA
private:
	UPROPERTY() TObjectPtr<class UArrowComponent> Arrow;
#endif
};
