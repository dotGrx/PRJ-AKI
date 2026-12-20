// The entrances, between the matchup screen and the bell (Docs/PRJAKI_Entrances.md).

#pragma once

#include "CoreMinimal.h"
#include "Core/NMTypes.h"
#include "UObject/Object.h"
#include "Blueprint/UserWidget.h"
#include "Camera/CameraActor.h"
#include "Engine/DataTable.h"
#include "GameFramework/Actor.h"
#include "UObject/Interface.h"
#include "Entrance/NMEntranceAsset.h"
#include "Entrance/NMRingFx.h"
#include "Entrance/NMRevengeStage.h"
#include "Entrance/NMWm2kStage.h"
#include "Story/NMStoryData.h"
#include "NMEntrance.generated.h"

class ALevelSequenceActor;
class ANMMatchGameMode;
class ANMWrestler;
class UAnimMontage;
class UImage;
class ULevelSequence;
class ULevelSequencePlayer;
class UMovieSceneSection;
class UMovieSceneSkeletalAnimationTrack;
class UStaticMeshComponent;
class UNMEntrance;
class UNMMovie;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UTexture2D;

UCLASS()
class PRJAKI_API UNMEntranceWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;
	void SetFade(const FLinearColor& Color);
	float GetFadeAlpha() const;
	void SetBanner(UTexture2D* Name, int32 Alpha);
	void SetPlate(UTexture2D* Frame, UTexture2D* Logo, UTexture2D* Name, UTexture2D* Alias, bool bReferee = false, bool bChampionLine = false, UTexture2D* With = nullptr);
	void SetPlateAlpha(int32 Alpha);
	void SetLetterbox(int32 Top, int32 Bottom);
	void SetSceneText(int32 Index, UTexture2D* Text, float X, float Top, float Width, float Height, float Alpha);
	void SetCardUnder(float Alpha);
	void SetCardSprite(int32 Index, UTexture2D* Text, float X, float Y, float Width, float Height, float Angle);
	static constexpr int32 NumCardSprites = 4;

private:
	void PlaceRect(UImage* Image, float X0, float Y0, float X1, float Y1);
	UPROPERTY() TObjectPtr<UImage> PlatePart[7];
	UPROPERTY() TObjectPtr<UImage> Banner;
	UPROPERTY() TObjectPtr<UTexture2D> BannerName;
	UPROPERTY() TObjectPtr<UImage> Bars[2];
	UPROPERTY() TObjectPtr<UImage> SceneText[2];
	UPROPERTY() TObjectPtr<UImage> CardUnder;
	UPROPERTY() TObjectPtr<UImage> CardSprite[NumCardSprites];
	UPROPERTY() TObjectPtr<UImage> Fade;
};

/** A row of DT_NM_EntranceAssign. The row's name is the wrestler's roster key. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMEntranceAssign : public FTableRowBase
{
	GENERATED_BODY()

	/** His entrance in an arena of each style. Any wrestler can use any of them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Entrance") TSoftObjectPtr<UNMEntranceAsset> NoMercy;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Entrance") TSoftObjectPtr<UNMEntranceAsset> VPW2;
	/** Def Jam Vendetta's pre-fight intro. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Entrance") TSoftObjectPtr<UNMEntranceAsset> DefJam;
	/** His victory scene where the Victory Type is Def Jam; empty: his victory taunt. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Entrance", DisplayName = "Def Jam Victory") TSoftObjectPtr<UNMEntranceAsset> DefJamVictory;
	/** WCW/nWo Revenge's. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Entrance") TSoftObjectPtr<UNMEntranceAsset> Revenge;
	/** WWF WrestleMania 2000's. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Entrance", DisplayName = "WrestleMania 2000") TSoftObjectPtr<UNMEntranceAsset> WM2000;

	const TSoftObjectPtr<UNMEntranceAsset>& For(ENMEntranceStyle Style) const
	{
		switch (Style)
		{
		case ENMEntranceStyle::VPW2: return VPW2;
		case ENMEntranceStyle::DefJam: return DefJam;
		case ENMEntranceStyle::Revenge: return Revenge;
		case ENMEntranceStyle::WM2000: return WM2000;
		default: return NoMercy;
		}
	}
};

enum class ENMStoryOp : uint8
{
	Card, Flash, Step, Set, Actor, Walk, Entrance, Camera, Dialog, Choice, Special, SkipIf, Rival, Participant, Money, Wait, EndStep, End,
	CreditsCast, CreditsStep, CreditsMusic
};

/** A Championship scene's SET: where the scene goes on. */
UENUM(BlueprintType)
enum class ENMStorySceneSet : uint8
{
	Black UMETA(ToolTip = "Nothing: black"),
	ChapterStage UMETA(DisplayName = "The Chapter's Entrance Stage"),
	ChapterRing UMETA(DisplayName = "The Chapter's Ring"),
	Hallway,
	PoolHall UMETA(DisplayName = "Pool Hall"),
	ParkingLot UMETA(DisplayName = "Parking Lot"),
	BoilerRoom UMETA(DisplayName = "Boiler Room"),
	LockerRoom UMETA(DisplayName = "Locker Room"),
};

/** How a SET comes in. */
UENUM(BlueprintType)
enum class ENMStorySceneTransition : uint8
{
	FastFromBlack UMETA(DisplayName = "Fast From Black"),
	FromWhite UMETA(DisplayName = "From White"),
	FromBlack UMETA(DisplayName = "From Black"),
	Dissolve,
};

/** A scene's SPECIAL: a sound, a crowd reaction, music or a particle preset. */
UENUM(BlueprintType)
enum class ENMStorySceneSpecial : uint8
{
	WhiteFlash UMETA(DisplayName = "White Flash And Impact (SFX_15)", ToolTip = "A white flash with the impact sound SFX_15."),
	CrowdReactionA UMETA(DisplayName = "Crowd Reaction (SFX_4A)", ToolTip = "A crowd reaction: sound SFX_4A."),
	CrowdReactionB UMETA(DisplayName = "Crowd Reaction (SFX_49)", ToolTip = "A crowd reaction: sound SFX_49."),
	CrowdCheer UMETA(DisplayName = "Crowd Cheer (Crowd Code 79)", ToolTip = "The crowd's cheer: crowd code 79."),
	Titantron UMETA(DisplayName = "Titantron 32 And Music 55", ToolTip = "Titantron 32 on the screen, and music 55."),
	TurnbuckleFlames UMETA(DisplayName = "Turnbuckle Flames (particle preset 3)"),
	CrowdFlashes UMETA(DisplayName = "Crowd Camera Flashes (particle preset 0)"),
	Music7 UMETA(DisplayName = "Music 7"),
	MusicOff UMETA(DisplayName = "Music Off"),
	MusicOffThen62 UMETA(DisplayName = "Music Off, Then Music 62 After 40 Updates"),
	BurstColumns UMETA(DisplayName = "Burst Columns (particle preset 5)"),
};

/** Whose wrestler a SKIP_IF tests (the operand's top nibble). */
UENUM(BlueprintType)
enum class ENMStorySceneWho : uint8
{
	Player,
	Rival,
	CastSlot1 UMETA(DisplayName = "Cast Slot 1"),
	CastSlot2 UMETA(DisplayName = "Cast Slot 2"),
	CastSlot3 UMETA(DisplayName = "Cast Slot 3"),
	CastSlot4 UMETA(DisplayName = "Cast Slot 4"),
	CastSlot5 UMETA(DisplayName = "Cast Slot 5"),
	CastSlot6 UMETA(DisplayName = "Cast Slot 6"),
	CastSlot7 UMETA(DisplayName = "Cast Slot 7"),
	CastSlot8 UMETA(DisplayName = "Cast Slot 8"),
};

struct FNMStoryOp
{
	ENMStoryOp Op = ENMStoryOp::Step;
	int32 Args[9] = { 0, 0, 0, 0, 0, 0, 0, 0, 0 };
	FString Text;
	FName Mark;
};

/** Gets a sequence's events when it plays outside the entrances. */
UINTERFACE(MinimalAPI)
class UNMSequenceHost : public UInterface
{
	GENERATED_BODY()
};

class PRJAKI_API INMSequenceHost
{
	GENERATED_BODY()

public:
	virtual void SequenceFade(const FLinearColor& Color, bool bIn, int32 Updates) {}
	virtual void SequenceMusic(int32 Id) {}
	virtual void SequenceCrowd() {}
	virtual class UNMCrowd* SequenceCrowdSound() { return nullptr; }
	virtual void SequenceSfx(int32 Id) {}
	virtual void SequenceEndMatchAudio() {}
	virtual void SequenceLine(int32 Line, int32 Sfx) {}
	virtual void SequenceStory(const FNMStoryOp& Op) {}
};

/** How a Text_ binding is drawn (ANMSequenceText::Style). */
UENUM(BlueprintType)
enum class ENMSequenceTextStyle : uint8
{
	/** No Mercy's overlay text bitmap. */
	Plain,
	/** Def Jam Vendetta's "<NAME> WINS" banner, driven by Clock. */
	DefJamBanner,
	/** No Mercy's 2D sprite (the title card's art), drawn by the entrance. */
	Sprite
};

/** A line of text over a sequence, drawn in NM's 480 x 240 frame. */
UCLASS()
class PRJAKI_API ANMSequenceText : public AActor
{
	GENERATED_BODY()

public:
	ANMSequenceText();
	/** 0..255: the text's alpha. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Sequence Text", meta = (ToolTip = "0 to 255: the text's opacity.")) float Alpha = 0.f;
	/** The bitmap's size, 1 = its own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Sequence Text") float Scale = 1.f;
	/** The height's own stretch, drawn down from the top; 1 = none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Sequence Text", meta = (ToolTip = "The height's own stretch, drawn down from the top; 1 = none. An overlay text's is (512 - its alpha) / 255.")) float Stretch = 1.f;
	/** The place in the 480 x 240 frame (Y is the top while FromTop is 1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Sequence Text") float X = 240.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Sequence Text") float Y = 120.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Sequence Text") float FromTop = 0.f;
	/** Its own animation clock, in that game's ticks; below 0 hidden. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Sequence Text") float Clock = -1.f;
	/** A Sprite's size in framebuffer pixels before its turn. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Sequence Text") float Width = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Sequence Text") float Height = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Sequence Text") float Angle = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Sequence Text") float Frame = 0.f;
	/** How it's drawn: set on the binding's template. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Sequence Text") ENMSequenceTextStyle Style = ENMSequenceTextStyle::Plain;
	/** A Sprite's pictures; Frame picks one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NM Sequence Text") TArray<TObjectPtr<UTexture2D>> Frames;
};

/** Whom Revenge's stage camera follows. */
UENUM(BlueprintType)
enum class ENMRevengeFollow : uint8
{
	Off UMETA(ToolTip = "The keyed look only."),
	Walker UMETA(DisplayName = "The Walker", ToolTip = "The one walking out (the entrant)."),
	Partner UMETA(DisplayName = "His Partner", ToolTip = "The one walking with him: his tag partner, else his manager."),
	Between UMETA(DisplayName = "Between Them", ToolTip = "The point half way between the walker and the one with him (the walker when he walks alone)."),
};

/** The in-game events a sequence's Events binding keys. */
UCLASS()
class PRJAKI_API ANMEntranceEvents : public AActor
{
	GENERATED_BODY()

public:
	TWeakObjectPtr<UNMEntrance> Entrance;
	TWeakObjectPtr<UObject> Host;

	/** A piece of music by NM's id (a scene's). */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance", meta = (ToolTip = "A piece of music by No Mercy's number (Pay Per View's scenes use 41 and 8).")) void PlayMusic(int32 Id);
	/** The crowd's ambience starts; it undoes a StopCrowd. */
	UFUNCTION(BlueprintCallable, Category = "NM Crowd", meta = (ToolTip = "The crowd's ambience starts at the crowd's level and keeps playing; it undoes a Stop Crowd.")) void StartCrowd();
	/** The crowd goes quiet until StartCrowd. */
	UFUNCTION(BlueprintCallable, Category = "NM Crowd", meta = (ToolTip = "The crowd goes quiet (the ambience fades over 30 updates, its other sounds over 2) and stays so until Start Crowd. A match's entrances give the match its crowd back when they end, as No Mercy's match restarts it.")) void StopCrowd();
	/** A crowd reaction by No Mercy's crowd code. */
	UFUNCTION(BlueprintCallable, Category = "NM Crowd", meta = (ToolTip = "A crowd reaction by No Mercy's crowd code (69 to 88, the animations' crowd codes; 79 a scene's SPECIAL 3), at the crowd's level. A code the arena's crowd engine maps to nothing plays nothing.")) void CrowdReaction(int32 Code);
	/** A crowd sound by its sfx id, at the crowd's level. */
	UFUNCTION(BlueprintCallable, Category = "NM Crowd") void CrowdSound(int32 Sfx);
	/** The crowd's level on No Mercy's scale; -1 gives it back. */
	UFUNCTION(BlueprintCallable, Category = "NM Crowd", meta = (ToolTip = "The crowd's level on No Mercy's scale (128 an arena's, 112 the hallway's, 80 the rooms'): the ambience is re-volumed at once and the reactions play at it, until another; -1 gives it back to the location's rule.")) void CrowdLevel(int32 Level);
	/** The 3D crowds' mood (0 calm .. 2 wild, 3 boos). */
	UFUNCTION(BlueprintCallable, Category = "NM Crowd") void CrowdMood(int32 Mood);

	/** The arena's record list this orbit plays. */
	UFUNCTION(BlueprintCallable, Category = "NM Ring Fx", meta = (ToolTip = "Which of the arena's record lists this orbit plays (its Ring Fx Lists); every effect of the last one stops.")) void RingFxList(int32 List);
	/** Every record with this set fires; -1 stops them all. */
	UFUNCTION(BlueprintCallable, Category = "NM Ring Fx", meta = (ToolTip = "Every record of the list with this set fires (its counter from 0, again if it was running); -1 stops them all.")) void RingFx(int32 Set);
	/** The scene's tint pulled toward (R, G, B) by Step each update. */
	UFUNCTION(BlueprintCallable, Category = "NM Ring Fx", meta = (ToolTip = "Every update from here on, the scene's tint is pulled toward (R, G, B) - 1 by Step a channel (128 is neutral; the effects' flashes add to it). The tint lights the arena, not the effects.")) void SceneTint(int32 R, int32 G, int32 B, int32 Step);
	/** The scene's tint set at once. */
	UFUNCTION(BlueprintCallable, Category = "NM Ring Fx", meta = (ToolTip = "The scene's tint set at once.")) void SceneTintSnap(int32 R, int32 G, int32 B);

	/** The stage part's opening shot, at random. */
	UFUNCTION(BlueprintCallable, Category = "NM Revenge", meta = (ToolTip = "The stage part's opening shot: one of Revenge's six at random, none these entrances have used yet, cut to at once.")) void RevengeLeadIn();
	/** The stage's lights start under a random light script. */
	UFUNCTION(BlueprintCallable, Category = "NM Revenge", meta = (ToolTip = "The stage's lights start under one of the arena's five light scripts at random (none used yet in these entrances), their colours and the stage's smoke fresh.")) void RevengeLights();
	/** The camera turns toward Target by Weight / 256 of the way. */
	UFUNCTION(BlueprintCallable, Category = "NM Revenge", meta = (ToolTip = "The camera turns toward Target, Height above his feet, Weight / 256 of the way (rising by Step an update to 256), never more than a degree behind him; a new target is eased into over Ease updates. Off: the keyed look.")) void RevengeFollow(ENMRevengeFollow Target, int32 Height, int32 Weight, int32 Step, int32 Ease);
	/** The stage part's walkers start down the stage path. */
	UFUNCTION(BlueprintCallable, Category = "NM Revenge", meta = (ToolTip = "The stage part's walkers start: he (and his partner or manager) walks the stage's path for its layout, from the back to the front.")) void RevengeStage();
	/** The walk to the ring starts. */
	UFUNCTION(BlueprintCallable, Category = "NM Revenge", meta = (ToolTip = "The walk to the ring starts: his path by his side and whether he runs, his ring end, the wrestlers already out standing in the ring, and the walk's own camera cuts. It goes on until everyone has stood.")) void RevengeWalk();
	/** The sequence waits for the walk's Progress, then resumes. */
	UFUNCTION(BlueprintCallable, Category = "NM Revenge", meta = (ToolTip = "The sequence waits here until the walk has reached Progress (1: at the front of the stage; 15: everyone has stood), then goes on from frame Resume.")) void RevengeHold(int32 Progress, int32 Resume);
	/** The walkers' progress is set and the sequence resumes. */
	UFUNCTION(BlueprintCallable, Category = "NM Revenge", meta = (ToolTip = "The walkers' progress becomes Progress and the sequence goes on from frame Resume.")) void RevengeProgress(int32 Progress, int32 Resume);
	/** Everyone on the stage poses; the leader's Pyro Frame fires the pyro. */
	UFUNCTION(BlueprintCallable, Category = "NM Revenge", meta = (ToolTip = "Everyone on the stage plays his stage pose; the leader's Pyro Frame fires the stage's pyro. The sequence runs on at most to frame Hold At while they pose, and goes on from frame Resume when every pose has ended.")) void RevengePose(int32 HoldAt, int32 Resume);

	/** The arena intro starts. */
	UFUNCTION(BlueprintCallable, Category = "NM WrestleMania 2000", meta = (ToolTip = "The arena intro starts: the match arena with the ring's light rig, nobody on show.")) void Wm2000Intro();
	/** His theme starts, unless his row holds it for the Titantron. */
	UFUNCTION(BlueprintCallable, Category = "NM WrestleMania 2000", meta = (ToolTip = "His theme starts, unless his entrance waits for the Titantron to start it.")) void Wm2000Theme();
	/** The Titantron part: his tron on the stage's screen. */
	UFUNCTION(BlueprintCallable, Category = "NM WrestleMania 2000", meta = (ToolTip = "The Titantron part: the stage set in the dark, his tron on the stage's screen, he stands at the back of the stage. It lasts his Tron Length.")) void Wm2000Tron();
	/** The stage walk. */
	UFUNCTION(BlueprintCallable, Category = "NM WrestleMania 2000", meta = (ToolTip = "The stage walk: one of the stage's cameras at random, he walks to the front, poses if he does, then on down the ramp.")) void Wm2000Stage();
	/** The walk to the ring and his ring entry. */
	UFUNCTION(BlueprintCallable, Category = "NM WrestleMania 2000", meta = (ToolTip = "The walk to the ring and his ring entry under the ring walk's own cameras, until his last pose is done.")) void Wm2000Ring();
	/** One of WrestleMania 2000's own sounds. */
	UFUNCTION(BlueprintCallable, Category = "NM WrestleMania 2000", meta = (ToolTip = "One of WrestleMania 2000's own sounds, by its number.")) void Wm2000Sound(int32 Sound);

	/** The wrestler's own theme starts. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void StartTheme();
	/** The music fades out over this many 30 Hz updates. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void StopTheme(int32 Updates);
	/** An announcer's clip, VOX_<Clip in hex>. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void PlayClip(int32 Clip);
	/** His corner, his name, his banner and his pose are announced. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void CallWrestler();
	/** A sound effect, SFX_<Id in hex>. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void PlaySfx(int32 Id);
	/** The wrestler's own tron, full screen. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void ShowTron();
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void HideTron();
	/** The screen clears from whatever colour it's at. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void FadeIn(int32 Updates);
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void FadeToBlack(int32 Updates);
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void FadeToWhite(int32 Updates);
	/** The camera cuts to the shot LS_Shot_<Shot>. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void CutToShot(FName Shot);
	/** His entrance's Pose starts. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void PlayPose();
	/** His nameplate fades in until the next part. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void ShowNameplate();
	/** The flash on the cut to the stage. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void StageFlash();
	/** The steel cage stands on the arena's ring, or comes down. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance", meta = (ToolTip = "The steel cage stands on the arena's ring, with the ring's cage variant, or comes down (Championship's cage scene set): the match's cage, else one placed in the level, else BP_NM_Cage on the first ring.")) void StandCage(bool bStand);
	/** A backstage area shown and framed (below 10: the arena). */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance", meta = (ToolTip = "A backstage area shown and framed (Championship's backstage scene sets): No Mercy's venue (10 to 24), or below 10 the arena again. The area must be loaded with the match (its arena data's Backstage lists); the sequence's own cameras and bodies are its business.")) void ShowArea(int32 Venue);
	/** His stick taunt where he stands; the part ends with it. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance", meta = (ToolTip = "His stick taunt from where he stands, with its sounds. The part ends when it ends.")) void PlayTaunt();
	/** A line of his; it stops when the part ends. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void PlayLine(class USoundBase* Line);
	/** His costume's entrance item in his hand. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void HoldItem(int32 Item);
	/** Takes item Item out of his hand (-1: all of them). */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void ReleaseItem(int32 Item);
	/** The particle of an item in his hand, once. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void PlayItemParticle(int32 Item);

	/** Every body but the entrant out of view. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void HideOthers();
	/** The arena's end-of-match sound. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void EndMatchAudio();
	/** The winner's mic appeal line, if he has it. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void ShowLine(int32 Line, int32 Sfx);
	/** Black bars over the frame (0, 0: none). */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance") void Letterbox(int32 Top, int32 Bottom);
	/** The move in this slot of his own moveset, where he stands. */
	UFUNCTION(BlueprintCallable, Category = "NM Entrance", meta = (ToolTip = "The move in this slot of his own moveset (235: his victory taunt) where he stands, with its sounds, as Play Taunt plays the stick's. The part ends when it ends.")) void PlaySlot(int32 Slot);

	/** The opening's chapter card on or off. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene", meta = (ToolTip = "The opening's chapter card (layout 4) on (1) or off (0); it shows over updates 1 to 60.")) void StoryCard(int32 On);
	/** The dissolve to the new picture. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene", meta = (ToolTip = "The dissolve: the last picture laid over the new one, fading out ever faster.")) void StoryFlash();
	/** A scene step starts. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene", meta = (ToolTip = "A step starts: the text box closes, the fade heads to clear (at speed 16), the light value goes to 4 and the last special is cleared.")) void StoryStep(int32 Index);
	/** SET: where the scene goes on and how it comes in. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene") void StorySet(ENMStorySceneSet Set, bool bCage, ENMStorySceneTransition Transition);
	/** ACTOR: a cast slot placed, posed and holding Item. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene", meta = (ToolTip = "ACTOR: cast slot Slot at No Mercy's (X, Y, Z) of the set, facing Facing (4096 a full turn), playing Anim (an animation code; -5 the stance idle) from its first frame, holding Item (a held object type, -1 none). Look Height: the camera's look-at height. Look Match: the animation's look-at flag.")) void StoryActor(int32 Slot, int32 X, int32 Y, int32 Z, int32 Facing, int32 Anim, int32 Item, int32 LookHeight, int32 LookMatch);
	/** A walk along Points, Speed units an update. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene", meta = (ToolTip = "A walk from where ACTOR put him along Points (x,y,z,facing;...), Speed units an update.")) void StoryWalk(int32 Slot, int32 Speed, const FString& Points);
	/** The entrance hand-off for a cast slot. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene", meta = (ToolTip = "The entrance hand-off: cast slot Slot's entrance (Pair: slots Slot and Slot + 1, on No Mercy's paired paths), on the stage (Ring 0).")) void StoryEntrance(int32 Slot, int32 Pair, int32 Ring);
	/** CAMERA: LS_StoryCam_<Camera>, looking at LookMask's cast slots. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene") void StoryCamera(int32 Camera, int32 LookMask);
	/** DIALOG: a text box and its text. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene") void StoryDialog(int32 Mode, const FString& Text);
	/** CHOICE: the prompt's lines, then the options'. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene") void StoryChoice(int32 Options, const FString& Text);
	/** SPECIAL: a sound, a crowd reaction, music or particles. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene") void StorySpecial(ENMStorySceneSpecial Special);
	/** SKIP_IF on a wrestler: jumps to Target when Who is Wrestler. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene") void StorySkipIfWrestler(ENMStorySceneWho Who, class UNMWrestlerData* Wrestler, bool bJumpWhenNot, FName Target);
	/** SKIP_IF on the last CHOICE's answer. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene") void StorySkipIfChoice(int32 Choice, bool bJumpWhenNot, FName Target);
	/** SET_RIVAL: the story's rival from a cast slot; 0 clears it. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene") void StoryRival(int32 CastSlot, int32 PartnerCastSlot);
	/** SET_PARTICIPANT from a cast slot. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene") void StoryParticipant(ENMStoryParticipant Participant, int32 CastSlot);
	/** MONEY: the story's earnings change. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene") void StoryMoney(int32 Change);
	/** The step's wait. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene", meta = (ToolTip = "The step's wait: Kind (the scene player's wait kinds), Updates for a counted one and the tick it ends at (A cuts an actor's, a camera's or a SET's); the others hold the sequence at their mark until their condition is met.")) void StoryWait(int32 Kind, int32 Updates, int32 EndTick);
	/** The fade to Target before the next step. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene", meta = (ToolTip = "The fade to Target (255 white, -255 black) at 32 an update before the next step, which starts once it is there.")) void StoryEndStep(int32 Target);
	/** END: the white, then the story (SceneEnded). */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene") void StoryEnd();

	/** A credits actor, built and hidden. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene", meta = (ToolTip = "A credits record's actor for actor Slot: the wrestler in his costume (1 to 4), built, hidden until a step shows him.")) void CreditsCast(int32 Slot, class UNMWrestlerData* Wrestler, int32 Costume);
	/** A credits step: actor Slot placed, posed and moving. */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene", meta = (ToolTip = "A step of the credits record's script: actor Slot at No Mercy's (X, Y, Z) facing Facing (4096 a full turn), Anim (an animation code) from its first frame, moving Move units an update along his facing (0 still).")) void CreditsStep(int32 Slot, int32 X, int32 Y, int32 Z, int32 Facing, int32 Anim, int32 Move);
	/** The credits' music from here on (0: off over Fade). */
	UFUNCTION(BlueprintCallable, Category = "NM Story Scene", meta = (ToolTip = "The credits' music from here on, asked for again every update: music Id (0: off, fading over Fade).")) void CreditsMusic(int32 Id, int32 Fade);
private:
	void Story(ENMStoryOp Op, std::initializer_list<int32> Args, const FString& Text = FString(), FName Mark = NAME_None);
};

/** The entrance's camera, keyed by a sequence. */
UCLASS()
class PRJAKI_API ANMEntranceCamera : public ACameraActor
{
	GENERATED_BODY()

public:
	ANMEntranceCamera(const FObjectInitializer& ObjectInitializer);

	/** 0: the keyed look. 1: on the wrestler. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Entrance") float AimWeight = 0.f;
	/** Vertical field of view, degrees; 0: the entrances' 33. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Entrance") float VerticalFov = 0.f;
	/** The cast slots a Championship scene's view turns to. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category = "NM Story Scene", meta = (ToolTip = "A Championship scene's look-at: the cast slots the view turns to (1, 2, 4 and 8 for slots 0 to 3, added together), worked out while it plays. 0: the keyed look.")) int32 LookMask = 0;

	static FVector StoryLookPoint(const FVector& Eye, const FVector& Forward, const FVector& Target, int32 K);
};

/** Stands in for the entrant while edited in Sequencer. */
UCLASS()
class PRJAKI_API ANMEntrancePerformer : public AActor
{
	GENERATED_BODY()

public:
	ANMEntrancePerformer();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NM Entrance") TObjectPtr<USkeletalMeshComponent> Mesh;
};

USTRUCT()
struct FNMEntranceSeq
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<ULevelSequence> Seq;
	UPROPERTY() TObjectPtr<ALevelSequenceActor> Actor;
	UPROPERTY() TObjectPtr<ULevelSequencePlayer> Player;
	UPROPERTY() TObjectPtr<UMovieSceneSkeletalAnimationTrack> AnimTrack[NM::MaxBodies];
	double Time = 0.0;
	double Evaluated = -1.0;
	int32 Length = 0;
	float TicksPerUpdate = 800.f;
	bool Active() const { return Player != nullptr; }
};

UCLASS()
class PRJAKI_API UNMEntrance : public UObject
{
	GENERATED_BODY()

public:
	void Start(ANMMatchGameMode* InGM, const struct FNMMatchCard& Card);
	bool IsActive() const { return bActive; }
	void SetRematch(bool bInRematch) { bRematch = bInRematch; }
	int32 GetTitleCard() const { return CardTitle; }

	void StartStory(ANMMatchGameMode* InGM, const struct FNMMatchCard& Card, bool bPair, const TArray<int32>& Belts);
	int32 GetPlayedTheme() const { return PlayMusic; }
	int32 GetPlayedCue() const { return PlayCue; }
	static class UStaticMeshComponent* AttachBeltTo(ANMWrestler* W, int32 Belt, const FString& Row);

	void StartAfterMatch(ANMMatchGameMode* InGM, const FNMEntrancePart& Part, ANMWrestler* Winner, UObject* Host, const FLinearColor& Cover);
	bool IsAfterMatch() const { return bAfterMatch; }
	bool IsHolding() const { return bHolding; }
	int32 GetPartUpdate() const { return PartSeq ? FMath::FloorToInt(PartSeq->Time) : 0; }
	struct FSceneText
	{
		FString What;
		TWeakObjectPtr<ANMSequenceText> Actor;
	};
	const TArray<FSceneText>& GetSceneTexts() const { return SceneTexts; }
	void SetSceneTextBitmap(const FString& What, UTexture2D* Bitmap, float Height);
	UNMEntranceWidget* GetWidget() const { return Widget; }

	static const FName BeltSocket;
	static FTransform BeltDefault(const class USkeletalMesh* Mesh);
	static class UStaticMesh* BeltModel(int32 WrestlerId, int32 Costume);
	static TArray<class USkeletalMesh*> AddBeltSockets();
	void Tick(float DeltaSeconds);

	void EventStartTheme();
	void EventStopTheme(int32 Updates);
	void EventPlayClip(int32 Clip);
	void EventCallWrestler();
	void EventPlaySfx(int32 Id);
	void EventRingFxList(int32 List);
	void EventRingFx(int32 Set);
	void EventSceneTint(int32 R, int32 G, int32 B, int32 Step);
	void EventSceneTintSnap(int32 R, int32 G, int32 B);
	class UNMCrowd* EventCrowd() const;
	void EventShowTron();
	void EventHideTron();
	void EventFade(const FLinearColor& Color, float From, float To, int32 Updates);
	void EventFadeIn(int32 Updates);
	void EventShowNameplate();
	void EventStageFlash();
	void EventCutToShot(FName Shot);
	void EventPlayPose();
	void EventPlayTaunt();
	void EventPlayLine(class USoundBase* Line);
	void EventHoldItem(int32 Item);
	void EventReleaseItem(int32 Item);
	void EventPlayItemParticle(int32 Item);
	void EventHideOthers();
	void EventEndMatchAudio();
	void EventShowLine(int32 Line, int32 Sfx);
	void EventLetterbox(int32 Top, int32 Bottom);
	void EventPlaySlot(int32 Slot);
	void EventRevengeLeadIn();
	void EventRevengeLights();
	void EventRevengeFollow(ENMRevengeFollow Target, int32 Height, int32 Weight, int32 Step, int32 Ease);
	void EventRevengeStage();
	void EventRevengeWalk();
	void EventRevengeHold(int32 Progress, int32 Resume);
	void EventRevengeProgress(int32 Progress, int32 Resume);
	void EventRevengePose(int32 HoldAt, int32 Resume);
	void EventWm2000Intro();
	void EventWm2000Theme();
	void EventWm2000Tron();
	void EventWm2000Stage();
	void EventWm2000Ring();

private:
	struct FStep
	{
		const FNMEntrancePart* Source = nullptr;
		int32 Who = -1;
		bool bAfter = false;
	};
	struct FEntrant
	{
		UAnimMontage* Idle = nullptr;
		UAnimMontage* Taunt = nullptr;
		bool bTaunting = false;
		const UNMEntranceAsset* Entrance = nullptr;
		bool bVPW2 = false;
		int32 Tron = 0;
		int32 Music = 0;
		int32 ThemeCue = 0;
		UAnimMontage* Anim = nullptr;
		const UMovieSceneSection* Section = nullptr;
		float Rate = 1.f;
		float Frame = 0.f;
		int32 EventFrame = -1;
		int32 NameClip = -1;
		UTexture2D* Name = nullptr;
		UTexture2D* Alias = nullptr;
		bool bLoop = true, bShown = false, bSounds = false;
		class UStaticMeshComponent* Belt = nullptr;
		TMap<int32, class USceneComponent*> Items;
		FName ItemWalk, ItemPose;
		int32 ItemAnimsFrom = -1;
		bool bChampionLine = false;
		int32 Second = -1, SecondOf = -1;
		FName OwnWalk;
		FName OwnPose;
		int32 Style = 0;
		UTexture2D* With = nullptr;
		const UNMEntranceAsset* RvOwn = nullptr;
	};
	void HoldItemFor(int32 Index, int32 Item);
	void ReleaseItemFor(int32 Index, int32 Item);
	UPROPERTY() TObjectPtr<AActor> Nobody;
	int32 BeltFor(const ANMWrestler* W, const FString& Row) const;
	void AttachBelt(FEntrant& E, ANMWrestler* W, const FString& Row);
	void StepUpdate();
	void Advance(FNMEntranceSeq& S, double Time);
	bool StartSeq(FNMEntranceSeq& S, ULevelSequence* Seq, const FTransform& TransformOrigin, double StartTime = 0.0);
	void StopSeq(FNMEntranceSeq& S);
	const UNMEntranceAsset* LoadEntrance(int32 Slot, const FString& Row, const class UDataTable* Assign) const;
	void BuildSteps();
	void BeginStep(int32 Index);
	void SkipToNextWrestler();
	void SkipToAfter();
	void SkipToEnd();
	void ShowSet(bool bShow);
	void StartStageFx();
	void StopStageFx();
	void StepStageFx();
	void PresentStageGlows();
	void Finish();
	void FlushPending();
	void ShowOnly(int32 Shown);
	void Play(FEntrant& E, UAnimMontage* Anim, bool bLoop, int32 BlendUpdates = 5);
	void SyncAnims(const FTransform (&Before)[NM::MaxBodies]);
	void StepAim();
	void PresentAll(float Alpha, float DeltaSeconds);
	void PlayVoice(int32 Clip);
	void StopVoice();
	void StepHallAnnounce(FEntrant& E);
	void StepBanner(const FEntrant& E, bool bShow);
	FTransform MirrorFor(int32 Slot) const;
	ULevelSequence* SidedSequence(ULevelSequence* Seq, int32 Slot, bool& bTwin) const;
	void StopLine();

	bool bRevenge = false;
	bool bRvProbe = false;   // -NMRevengeEntrances
	UPROPERTY() TObjectPtr<ANMRevengeStage> RvStage;
	UPROPERTY() TObjectPtr<const UNMRevengeWalkData> RvWalks;
	FNMRevengeStageFx RvFx;
	bool bRvStageFx = false;
	UPROPERTY() TArray<TObjectPtr<class UNiagaraComponent>> RvSprites;
	TArray<TWeakObjectPtr<UMaterialInterface>> RvSpriteLooks;
	TArray<FNMRevengeQuad> RvQuads, RvPrevQuads;
	float RvBlend = 1.f;
	uint32 RvShotMask = 0, RvLightMask = 0;
	static int32 RvPick(uint32& Mask, int32 N);
	void StartRevengeStageFx();
	void StopRevengeStageFx();
	void StepRevengeStageFx();
	void PresentRevengeStageFx(float Alpha = 1.f);
	UPROPERTY() TArray<TObjectPtr<class UTextureRenderTarget2D>> RvLive;
	UPROPERTY() TObjectPtr<class USceneCaptureComponent2D> RvCapture;
	UPROPERTY() TArray<TObjectPtr<class UNiagaraComponent>> RvScreenSprites;
	UPROPERTY() TArray<TObjectPtr<class UMaterialInstanceDynamic>> RvScreenMats;
	int32 RvScreenCounter = 0;
	void PresentRevengeScreens(const FTransform& Frame);
	enum class ERvAnim : uint8 { None, Stand, Walk, Run, Climb, SlideIn, Ropes, StagePose, RingPose };
	struct FRvWalker
	{
		int32 Body = -1;
		int32 Path = -1, RingEnd = -1;
		int32 Point = 0, Progress = 0;
		bool bRunInRing = false;
		bool bManager = false, bStander = false;
		float X = 0.f, Y = 0.f, Z = 0.f;
		int32 Facing = 0;
		ERvAnim Anim = ERvAnim::None;
		FTransform From, To;
		FTransform Carry;
		bool bCarry = false;
	};
	TArray<FRvWalker> RvWalkers;
	bool bRvWalk = false;
	int32 RvSide = 0;
	int32 RvHoldProgress = -1, RvHoldResume = 0;
	int32 RvPoseHoldAt = -1, RvPoseResume = 0;
	int32 RvAfterPose = 0;
	int32 RvProgress() const;
	int32 RvPathStep(FRvWalker& W);
	void RvJump(FRvWalker& W, int32 N);
	void RvPlay(FRvWalker& W, ERvAnim Anim, int32 Blend = 5);
	bool RvAnimEnded(const FRvWalker& W) const;
	void RvPlaceFromBody(FRvWalker& W);
	void StepRevengeWalkers();
	void StepRevengeWalkScript(int32 I);
	void StepRevengeDirector();
	void PresentRevengeWalkers(float Alpha);
	FTransform RvFrame() const;
	float RvGround(const FRvWalker& W) const;
	float RvFloorUnder(const FRvWalker& W) const;
	/** -NMEntFeet: his feet against the floor every frame. */
	void LogRevengeFeet(const FRvWalker& W) const;
	FTransform RvWalkerPlace(const FRvWalker& W) const;
	UAnimMontage* RevengeClip(int32 Body, ERvAnim Anim, float& OutRate) const;
	int32 RevengeStyleOf(int32 Body) const;
	int32 RevengeCompanionOf(int32 Body) const;
	void PlaceRevengeStanders();
	void RvRequest(int32 From, int32 To);
	int32 RvCamNode = -1;
	bool RvCurveRunning() const;
	int32 RvDirectorCut = -1;
	bool bRvRingShot = false, bRvPartnerShot = false;
	ENMRevengeFollow RvFollow = ENMRevengeFollow::Off;
	float RvHeight = 140.f;
	int32 RvWeight = 0, RvWeightStep = 0, RvEase = 0, RvEaseLeft = 0;
	FVector RvTarget = FVector::ZeroVector, RvTargetFrom = FVector::ZeroVector;
	float RvPitch = 0.f, RvYaw = 0.f;
	bool bRvAngles = false;
	FVector RvFollowPoint() const;
	void StepRevengeAim();
	bool bRvPosing = false;
	int32 RvLeader = -1, RvPoseUpdates = 0;
	float RvLeaderFrameBefore = 0.f;
	bool bRvPyroFired = false;
	void StepRevengePoses();
	int32 RvSkipLeft = 0;
	int32 RvSkipButton = 0;
	bool StepRevengeSkip(bool bStart, bool bB, bool bA);
	double StepSeconds = 1.0 / 30.0;

	bool bWm2k = false;
	UPROPERTY() TObjectPtr<ANMWm2kStage> WmStage;
	UPROPERTY() TObjectPtr<const UNMWm2kWalkData> WmWalks;
	enum class EWmAnim : uint8 { None, Stand, Walk, Run, StagePose, StagePoseAfter, RingPose, RingPose2, RingPoseAfter, Climb, ClimbAfter, ApronClimb, Ropes, StepIn, SlideIn };
	struct FWmWalker
	{
		int32 Body = -1;
		int32 Path = -1, EntryPath = -1;
		int32 Point = 0, Progress = 0;
		int32 Speed = 4;
		bool bRun = false, bStaysOut = false, bStageMode = true;
		bool bPosing = false, bPoseDone = false;
		bool bStander = false;
		bool bOnRing = false;
		int32 ClipUpdates = 0;
		bool bRingSquare = false;
		float X = 0.f, Y = 0.f, Z = 0.f;
		int32 Facing = 0x800;
		EWmAnim Anim = EWmAnim::None;
		FTransform From, To;
		FTransform Carry;
		bool bCarry = false;
		bool bNoClip = false;
		const class UNMEntranceAsset* Own = nullptr;
	};
	TArray<FWmWalker> WmWalkers;
	int32 WmPart = -1;
	int32 WmTimer = 0;
	int32 WmProgress = 0;
	int32 WmRingCam = -1;
	int32 WmPlan = 0;
	int32 WmCounter = 0;
	int32 WmGate = 0;
	int32 WmSkipLeft = 0, WmSkipButton = 0;
	int32 WmEndLeft = 0;
	int32 WmTeam = -1;
	int32 WmPartner = -1;
	uint32 WmCamMask = 0;
	int32 WmScene[3] = { 0x80, 0x80, 0x80 };
	int32 WmSceneTarget[3] = { 0x80, 0x80, 0x80 };
	int32 WmSceneStep = 16;
	int32 WmLook = 0;
	int32 WmCamNode = -1;
	bool bWmCurve = false;
	UPROPERTY() TObjectPtr<class UNiagaraComponent> WmScreen;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> WmScreenMat;
	UPROPERTY() TObjectPtr<class UNMMovie> WmMovie;
	bool bWmShotHeld = false;
	int32 WmTronLeft = 0;
	TMap<FName, FTransform> WmGateRest;
	FNMWm2kStageFx WmFx;
	UPROPERTY() TArray<TObjectPtr<class UNiagaraComponent>> WmSprites;
	TArray<TWeakObjectPtr<UMaterialInterface>> WmSpriteLooks;
	TArray<FNMRevengeQuad> WmQuads, WmPrevQuads;
	UPROPERTY() TObjectPtr<class UNiagaraComponent> WmBackdrop;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> WmBackdropMat;
	bool bWmBackdrop = false;
	bool bWmRise = false;
	bool bWmFxOnStage = false;
	int32 WmHold = 0;
	TArray<FWmWalker> WmStanders;
	void WmLoadFx(bool bStage);
	void WmStepFx();
	void WmPresentFx(float Alpha);
	void WmStopFx();
	void WmPlaceStanders();
	int32 WmEmitterMode() const;
	bool WmTronPulse() const;
	bool WmPartnerArrived(int32 I) const;
	bool WmRises() const;
	const UNMEntranceAsset* WmOwn(int32 Body) const;
	void WmRequest(int32 From, int32 To, bool bReset);
	void WmShowStage(bool bStage);
	void WmStartTron();
	void WmStopTron();
	void WmSetupWalkers(bool bStage);
	void WmPlay(FWmWalker& W, EWmAnim Anim, int32 Blend = 5);
	UAnimMontage* WmClip(const FWmWalker& W, EWmAnim Anim) const;
	bool WmForeign(int32 Body) const;
	UAnimMontage* WmForeignClip(int32 Body, EWmAnim Anim, float* OutSpeed = nullptr) const;
	void RefreshEntrancePose(int32 Body);
	bool WmAnimEnded(const FWmWalker& W) const;
	void WmPlaceFromBody(FWmWalker& W);
	int32 WmPathStep(FWmWalker& W);
	void WmStageScript(FWmWalker& W);
	void WmRingScript(int32 I);
	void WmStageDirector();
	void WmRingDirector();
	void WmLightProgram(ENMWm2kLighting Program);
	void WmRingShowStep();
	void WmSceneColour();
	void WmGateStep();
	void StepWm2k();
	void PresentWm2k(float Alpha);
	void StepWm2kAim();
	bool StepWm2kSkip(bool bStart, bool bSkip);
	void WmEndPart();
	FTransform WmFrame() const;
	FTransform WmWalkerPlace(const FWmWalker& W) const;
	float WmFloorUnder(const FWmWalker& W) const;
	int32 WmTeamOf(int32 A, int32 B) const;
	int32 WmCompanionOf(int32 Body) const;
	ENMWm2kLighting WmStageLighting() const;
	ENMWm2kLighting WmRingLighting() const;
	ENMWm2kTronLength WmTronLength() const;
	ENMWm2kStageEvent WmStageEvent() const;
	FVector WmFollowPoint() const;
	float WmPitch = 0.f, WmYaw = 0.f;
	bool bWmAngles = false;

	UPROPERTY() TObjectPtr<ANMMatchGameMode> GM;
	UPROPERTY() TObjectPtr<const class UNMArenaData> Arena;
	UPROPERTY() TArray<TObjectPtr<const UNMEntranceAsset>> Entrances;   // seen by the GC
	UPROPERTY() TArray<TObjectPtr<ANMWrestler>> Wrestlers;
	UPROPERTY() TObjectPtr<ANMEntranceCamera> Camera;
	UPROPERTY() TObjectPtr<ANMEntranceEvents> Events;
	UPROPERTY() TObjectPtr<UNMEntranceWidget> Widget;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Screen;
	UPROPERTY() TObjectPtr<UNMMovie> Movie;
	UPROPERTY() FNMEntranceSeq ShotSeq;
	UPROPERTY() FNMEntranceSeq MotionSeq;
	TArray<TWeakObjectPtr<AActor>> SetActors;
	TArray<FEntrant> Entrants;
	UPROPERTY() TArray<TObjectPtr<UAnimMontage>> EntrantAnims;   // seen by the GC
	UPROPERTY() TArray<TObjectPtr<UTexture2D>> EntrantNames;

	bool bActive = false;
	bool bStory = false;
	bool bStoryPair = false;
	TMap<TWeakObjectPtr<const ANMWrestler>, int32> StoryBelts;
	void PlaceStoryPair();
	bool bHasSet = false;
	bool bHasLocker = false;
	FVector Origin = FVector::ZeroVector;
	TArray<FStep> Steps;
	int32 StepIndex = -1;
	ENMEntrancePartKind Part = ENMEntrancePartKind::Intro;
	FNMEntranceSeq* PartSeq = nullptr;
	int32 Who = 0;
	uint32 StageShotsUsed = 0;
	UPROPERTY() TObjectPtr<UTexture2D> GuestRefereeLine;
	int32 SkipLeft = 0;
	bool bSkipIsStart = false;
	double Accumulator = 0.0;
	int32 PlayMusic = 0;
	int32 PlayCue = 0;
	int32 MusicFade = 30;
	FName PendingShot;
	bool bPendingNext = false;
	bool bPendingPose = false;
	bool bSkipToFade = false;

	FLinearColor FadeColor = FLinearColor::Black;
	float FadeFrom = 0.f, FadeTo = 0.f;
	int32 FadeLength = 0, FadeUpdates = 0;
	float Flash = 0.f;
	int32 FlashStep = 1;
	int32 PlateT = -1;

	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> TintMat;
	UPROPERTY() TArray<TObjectPtr<class UNiagaraComponent>> GlowFx;
	TArray<int32> GlowColor;
	bool bStageFx = false;
	int32 Tint[3] = { 0x80, 0x80, 0x80 };
	FNMRingFxRunner RingFx;
	int32 RingFxListIndex = -1;
	bool bSceneTint = false;
	int32 SceneTintTarget[3] = { 0x80, 0x80, 0x80 };
	int32 SceneTintStep = 0x40;
	void StepRingFx();
	void StopRingFx();
	int32 StageT = 0;
	int32 GlowN = 0;

	bool bShotCut = true;
	FVector FocusPoint = FVector::ZeroVector;
	FRotator AimRot = FRotator::ZeroRotator;
	FQuat CamRot = FQuat::Identity, PrevCamRot = FQuat::Identity;

	UPROPERTY() TObjectPtr<class UAudioComponent> Voice;
	UPROPERTY() TObjectPtr<class UAudioComponent> LineAudio;
	FTransform RingPlace = FTransform::Identity;
	int32 VoiceLeft = 0;
	int32 AnnouncePhase = -1;
	int32 AnnounceTimer = 0;
	int32 BannerAlpha = 0;
	bool bPosePending = false;

	TArray<TPair<int32, FString>> ProbeCmds;
	int32 Updates = 0;
	bool bLog = false, bLogPelvis = false;
	// -NMEntFrames=<dir>[,<first>,<last>]: a shot of every rendered frame
	FString FrameShotDir;
	int32 FrameShotFirst = 0, FrameShotLast = MAX_int32, FrameShotCount = 0;
	void ProbeFrame(float Alpha);

	void SpawnPlayers(APlayerController* PC);
	void StepAfterMatchSkip(int32 Pressed);
	void PresentSceneTexts();
	bool bAfterMatch = false;
	bool bHolding = false;
	UPROPERTY() FNMEntrancePart AfterPart;
	TWeakObjectPtr<UObject> AfterHost;
	UPROPERTY() TArray<TObjectPtr<ANMSequenceText>> SceneTextActors;
	TArray<FSceneText> SceneTexts;
	struct FSceneBitmap
	{
		TWeakObjectPtr<UTexture2D> Bitmap;
		float Height = 0.f;
	};
	TMap<FString, FSceneBitmap> SceneBitmaps;
	UPROPERTY() TArray<TObjectPtr<UTexture2D>> SceneBitmapRefs;

	void StepCard(bool bStart, bool bSkip);
	void PresentCard();
	void EndCard();
	bool bRematch = false;
	int32 CardTitle = -1;
	int32 CardFadeAt = -1;
	int32 CardEndAt = -1;
	bool bCardStart = false;
	TArray<FSceneText> CardSprites;
	UPROPERTY() TArray<TObjectPtr<ANMSequenceText>> CardSpriteActors;
	UPROPERTY() TObjectPtr<const UNMEntranceAsset> TitleCardAsset;
};
