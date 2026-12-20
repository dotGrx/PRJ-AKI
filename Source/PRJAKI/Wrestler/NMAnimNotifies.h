// No Mercy's per-animation frame data as notifies, read by the match itself each 30 Hz game frame.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "NMAnimNotifies.generated.h"

/** Frame windows an animation can open. */
UENUM(BlueprintType)
enum class ENMWindow : uint8
{
	Active,          // Strike hit or grapple connect frames.
	Secondary,       // Second window; its meaning depends on the action.
	CommandAccept,   // Input is read.
	Invulnerable,    // Strikes and grabs skip the wrestler.
	Custom,
};

/** Single-frame events. */
UENUM(BlueprintType)
enum class ENMEvent : uint8
{
	Impact,          // Impact effect (Value = effect id).
	Contact,         // Damage / contact frame.
	ReversalPoint,   // A reversed move switches to the counter here.
	Transition,
	Posture,         // Posture on the last frame (Value).
	FacingChange,    // Facing change, committed at the end.
	Sound,
	Custom,
	PairPush,        // Pair body push off while frame <= Value.
	Loop,            // Restarts from frame 0.
	Effect,          // Sound, mat thud or rope impulse (Value).
	DownFrame,       // Down from this frame on.
	Location,        // End location (Value): 1 ring, 2 floor, 3 apron.
	BodyLand,        // The body lands; an object under it sounds.
	Camera,          // Move camera request.
	ReplayCue,       // Instant replay cue.
	CameraShake,     // Camera impact shake (Value = damage).
	Shout,           // The wrestler's shout Shouts[Value].
};

UCLASS(meta = (DisplayName = "NM Window"))
class PRJAKI_API UNMNotifyState_Window : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") ENMWindow Window = ENMWindow::Active;
	/** Optional data (e.g. reaction class for a hit window). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") int32 Value = 0;

	virtual FString GetNotifyName_Implementation() const override;
#if WITH_EDITOR
	virtual bool CanBePlaced(UAnimSequenceBase* Animation) const override { return true; }
#endif
};

UCLASS(meta = (DisplayName = "NM Event"))
class PRJAKI_API UNMNotify_Event : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") ENMEvent Event = ENMEvent::Impact;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM") int32 Value = 0;

	virtual FString GetNotifyName_Implementation() const override;
};

/** Gives a weapon swing Def Jam: Fight for NY's hit check for this span instead of No Mercy's. */
UCLASS(meta = (DisplayName = "Def Jam Weapon Hit Check"))
class PRJAKI_API UNMNotifyState_WeaponHit : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	/** How near the victim's head the weapon must pass, seen from above (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam", meta = (ClampMin = "0")) float HeadRadius = 16.5f;
	/** The same for his pelvis (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam", meta = (ClampMin = "0")) float BodyRadius = 24.75f;
	/** Max pelvis-to-pelvis distance tested (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam", meta = (ClampMin = "0")) float Reach = 247.5f;
	/** Checks a second. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Def Jam", meta = (ClampMin = "30", ClampMax = "240")) float ChecksPerSecond = 60.f;
	/** Baked by the import; a re-import replaces it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Def Jam", DisplayName = "From Fight for NY's Data") bool bFromData = false;

	virtual FString GetNotifyName_Implementation() const override;
#if WITH_EDITOR
	virtual bool CanBePlaced(UAnimSequenceBase* Animation) const override { return true; }
#endif
};

struct FNMWeaponHitNote
{
	float Start = 0.f;
	float End = 0.f;
	float HeadRadius = 16.5f;
	float BodyRadius = 24.75f;
	float Reach = 247.5f;
	float Rate = 60.f;
};

/** Where a Def Jam: Fight for NY spray leaves the head. */
UENUM(BlueprintType)
enum class ENMSprayDirection : uint8
{
	Right,           // 75 degrees to his right.
	Left,            // 75 degrees to his left.
	Down,            // Nearly straight down.
	Up,              // Nearly straight up.
	Forward,         // Ahead of him.
};

/** Whose head a Def Jam Blood / Sweat notify sprays from. */
UENUM(BlueprintType)
enum class ENMSprayTarget : uint8
{
	Opponent UMETA(ToolTip = "The wrestler this one is fighting: for a notify on an attack"),
	Self UMETA(ToolTip = "The wrestler playing the animation: for a notify on a reaction or a move's victim animation, as Fight for NY places them"),
};

/** Fight for NY blood and sweat from the target's head on this frame, if his Character Data turns it on. */
UCLASS(meta = (DisplayName = "Def Jam Blood / Sweat"))
class PRJAKI_API UNMNotify_BloodSweat : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam") ENMSprayDirection Direction = ENMSprayDirection::Forward;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam") ENMSprayTarget Target = ENMSprayTarget::Opponent;
	/** The blow's damage for the amount table; -1 = the current move's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam") int32 Damage = -1;
	/** Baked by the import; a re-import replaces it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Def Jam", DisplayName = "From Fight for NY's Data") bool bFromData = false;

	virtual FString GetNotifyName_Implementation() const override;
#if WITH_EDITOR
	virtual bool CanBePlaced(UAnimSequenceBase* Animation) const override { return true; }
#endif
};

struct FNMSprayNote
{
	ENMSprayDirection Direction = ENMSprayDirection::Forward;
	ENMSprayTarget Target = ENMSprayTarget::Opponent;
	int32 Damage = -1;
};

/** Def Jam Vendetta's face poses. The names are ours. */
UENUM(BlueprintType)
enum class ENMDefJamFace : uint8
{
	NoKey = 0 UMETA(DisplayName = "0: Neutral (no key)", ToolTip = "Pose 0. As Def Jam reads it, 0 is no key on the face: the face blends from the last key to the next one past it. Only the clip's first and last notifies count as pose 0 when nothing else is around"),
	Neutral = 1 UMETA(DisplayName = "1: Neutral"),
	EyesShut = 2 UMETA(DisplayName = "2: Eyes Shut"),
	Wince = 3 UMETA(DisplayName = "3: Wince", ToolTip = "Eyes screwed shut, teeth bared"),
	Scream = 4 UMETA(DisplayName = "4: Scream", ToolTip = "Eyes screwed shut, jaw wide open"),
	Dazed = 5 UMETA(DisplayName = "5: Dazed", ToolTip = "Lids half down, lips apart"),
	Frown = 6 UMETA(DisplayName = "6: Frown", ToolTip = "Brow down, mouth shut"),
	Snarl = 7 UMETA(DisplayName = "7: Snarl", ToolTip = "Brow down, teeth bared"),
	TightLips = 8 UMETA(DisplayName = "8: Tight Lips", ToolTip = "Mouth corners pulled hard"),
	Sneer = 9 UMETA(DisplayName = "9: Sneer", ToolTip = "Teeth showing"),
	WideEyed = 10 UMETA(DisplayName = "10: Wide-Eyed", ToolTip = "Eyes wide, lips apart"),
	Pose11 = 11 UMETA(DisplayName = "11: (as 10)", ToolTip = "Past the library's last pose: Def Jam's data has a few; they show pose 10"),
	Pose12 = 12 UMETA(DisplayName = "12: (as 10)", ToolTip = "Past the library's last pose: Def Jam's data has a few; they show pose 10"),
};

/** Def Jam Vendetta's lip poses. 0 is no key. */
UENUM(BlueprintType)
enum class ENMDefJamLips : uint8
{
	NoKey = 0 UMETA(DisplayName = "0: None (no key)"),
	Closed = 1 UMETA(DisplayName = "1: Closed"),
	ClosedWide = 2 UMETA(DisplayName = "2: Closed, Wide"),
	TeethNarrow = 3 UMETA(DisplayName = "3: Teeth, Narrow"),
	TeethSlit = 4 UMETA(DisplayName = "4: Teeth, Slit"),
	TeethWide = 5 UMETA(DisplayName = "5: Teeth, Wide"),
	OpenWide = 6 UMETA(DisplayName = "6: Open, Wide"),
	OpenAh = 7 UMETA(DisplayName = "7: Open (Ah)"),
	OpenOh = 8 UMETA(DisplayName = "8: Open (Oh)"),
	TeethSmall = 9 UMETA(DisplayName = "9: Teeth, Small (Ee)"),
	TeethRound = 10 UMETA(DisplayName = "10: Teeth, Round (Oo)"),
	TeethFlat = 11 UMETA(DisplayName = "11: Teeth, Flat"),
};

/** Def Jam Vendetta's face and lip key, shown on a Def Jam style wrestler with face bones. 0 is no key. */
UCLASS(meta = (DisplayName = "Def Jam Face"))
class PRJAKI_API UNMNotify_DefJamFace : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam") ENMDefJamFace Face = ENMDefJamFace::Neutral;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam") ENMDefJamLips Lips = ENMDefJamLips::NoKey;
	/** Baked by the import; a re-import replaces it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Def Jam", DisplayName = "From Def Jam's Data") bool bFromData = false;

	virtual FString GetNotifyName_Implementation() const override;
#if WITH_EDITOR
	virtual bool CanBePlaced(UAnimSequenceBase* Animation) const override { return true; }
#endif
};

/** Def Jam Vendetta's eye clip for this animation. Put one anywhere on the clip. */
UCLASS(meta = (DisplayName = "Def Jam Eyes"))
class PRJAKI_API UNMNotify_DefJamEyes : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam", meta = (ClampMin = "0", ClampMax = "191")) int32 EyeClip = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Def Jam", DisplayName = "From Def Jam's Data") bool bFromData = false;

	virtual FString GetNotifyName_Implementation() const override;
#if WITH_EDITOR
	virtual bool CanBePlaced(UAnimSequenceBase* Animation) const override { return true; }
#endif
};

/** Def Jam: Fight for NY's two face tracks. */
UENUM(BlueprintType)
enum class ENMFFNYFaceTrack : uint8
{
	Brow UMETA(ToolTip = "Palette 0: Squint, L_Brow, R_Brow (A_FFF3, 13 poses)"),
	Mouth UMETA(ToolTip = "Palette 1: R_Lip, L_Lip, BotLip, Sneer, and the corners' moves (A_FFF4, 15 poses)")
};

/** Def Jam: Fight for NY's brow or mouth key, shown on a wrestler with Fight for NY's face bones. */
UCLASS(meta = (DisplayName = "FFNY Face"))
class PRJAKI_API UNMNotify_FFNYFace : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fight for NY") ENMFFNYFaceTrack Track = ENMFFNYFaceTrack::Brow;
	/** Brow 0..12, mouth 0..14; 0 is the rest. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fight for NY", meta = (ClampMin = "0", ClampMax = "14")) int32 Pose = 0;
	/** Baked by the import; a re-import replaces it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Fight for NY", DisplayName = "From Fight for NY's Data") bool bFromData = false;

	virtual FString GetNotifyName_Implementation() const override;
#if WITH_EDITOR
	virtual bool CanBePlaced(UAnimSequenceBase* Animation) const override { return true; }
#endif
};

/** Def Jam: Fight for NY's face clip for this animation. Put one anywhere on the clip. */
UCLASS(meta = (DisplayName = "FFNY Face Clip"))
class PRJAKI_API UNMNotify_FFNYFaceClip : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fight for NY", meta = (ClampMin = "0")) int32 Clip = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category = "Fight for NY", DisplayName = "From Fight for NY's Data") bool bFromData = false;

	virtual FString GetNotifyName_Implementation() const override;
#if WITH_EDITOR
	virtual bool CanBePlaced(UAnimSequenceBase* Animation) const override { return true; }
#endif
};

struct FNMFaceKey
{
	float Time = 0.f;
	uint8 Face = 0;
	uint8 Lips = 0;
};

struct FNMFFNYFaceKey
{
	float Time = 0.f;
	uint8 Pose = 0;
};

struct FNMFrameNotifies
{
	uint32 ActiveWindows = 0;
	TArray<TPair<ENMEvent, int32>, TInlineAllocator<4>> Events;
	TArray<FNMSprayNote, TInlineAllocator<2>> Sprays;

	bool In(ENMWindow W) const { return (ActiveWindows & (1u << uint32(W))) != 0; }
};

namespace NMNotifies
{
	/** Windows open on Frame and events placed exactly on it. */
	PRJAKI_API FNMFrameNotifies Query(const class UAnimSequenceBase* Seq, int32 Frame);
	PRJAKI_API bool FindWindow(const class UAnimSequenceBase* Seq, ENMWindow Window, int32& OutFirst, int32& OutLast);
	PRJAKI_API bool FindEvent(const class UAnimSequenceBase* Seq, ENMEvent Event, int32& OutValue, int32* OutFrame = nullptr);
	PRJAKI_API int32 EventValueAt(const class UAnimSequenceBase* Seq, ENMEvent Event, int32 Frame, int32 Default = 0);
	/** True when the sprays are authored for that target. */
	PRJAKI_API bool HasSprays(const class UAnimSequenceBase* Seq, ENMSprayTarget Target);
	PRJAKI_API bool FindWeaponHit(const class UAnimSequenceBase* Seq, FNMWeaponHitNote& Out);
	PRJAKI_API void DefJamFace(const class UAnimSequenceBase* Seq, TArray<FNMFaceKey>& OutKeys, int32& OutEyeClip);
	PRJAKI_API void FFNYFace(const class UAnimSequenceBase* Seq, TArray<FNMFFNYFaceKey>& OutBrow, TArray<FNMFFNYFaceKey>& OutMouth, int32& OutClip);
}
