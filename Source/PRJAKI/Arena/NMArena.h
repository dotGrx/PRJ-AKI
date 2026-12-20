// PRJ AKI - arenas

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"
#include "Entrance/NMEntranceAsset.h"
#include "Entrance/NMRingFx.h"
#include "Core/NMTypes.h"
#include "Core/NMGames.h"
#include "Arena/NMSurface.h"
#include "Arena/NMAmbientOcclusion.h"
#include "Match/NMStartPositions.h"
#include "NMArena.generated.h"

namespace NMArena
{
	/** Arena ids: 0..9 are NM's menu order; Korakuen Hall is VPW2's AKI Hall. */
	constexpr int32 Raw = 0;
	constexpr int32 Korakuen = 10;
	constexpr int32 FaceClub = 11;
	/** The bare arena with one of each Fight for NY prop. */
	constexpr int32 FFNYTest = 12;
	/** VPW2's other three venues, its arena select's rows 0, 1 and 3. */
	constexpr int32 Budokan = 13;
	constexpr int32 Dome = 14;
	constexpr int32 Stadium = 15;

	/** Arena select's VPW2 list, top to bottom: VPW2's four in its own order, then the port's two. */
	constexpr int32 VpwRows = 6;
	constexpr int32 VpwRowArena[VpwRows] = { Budokan, Dome, Korakuen, Stadium, FaceClub, FFNYTest };
	/** The VPW2 list's row of an arena, or -1 for one of No Mercy's. */
	constexpr int32 VpwRowOf(int32 Id)
	{
		for (int32 R = 0; R < VpwRows; ++R)
		{
			if (VpwRowArena[R] == Id)
			{
				return R;
			}
		}
		return -1;
	}
	/** One of VPW2's own venues (its pre-match card, its entrances). */
	constexpr bool IsVpw2Venue(int32 Id) { return Id == Korakuen || Id == Budokan || Id == Dome || Id == Stadium; }

	/** WCW/nWo Revenge's six arenas, in its arena select's order. */
	constexpr int32 Nitro = 16;
	constexpr int32 SouledOut = 17;
	constexpr int32 SuperBrawl = 18;
	constexpr int32 BashAtTheBeach = 19;
	constexpr int32 HalloweenHavoc = 20;
	constexpr int32 Starrcade = 21;
	/** Arena select's REVENGE list, top to bottom. */
	constexpr int32 RevengeRows = 6;
	constexpr int32 RevengeRowArena[RevengeRows] = { Nitro, SouledOut, SuperBrawl, BashAtTheBeach, HalloweenHavoc, Starrcade };
	/** The REVENGE list's row of an arena, or -1. */
	constexpr int32 RevengeRowOf(int32 Id)
	{
		for (int32 R = 0; R < RevengeRows; ++R)
		{
			if (RevengeRowArena[R] == Id)
			{
				return R;
			}
		}
		return -1;
	}
	/** One of Revenge's own arenas (its pre-match card, its entrances). */
	constexpr bool IsRevengeVenue(int32 Id) { return RevengeRowOf(Id) >= 0; }

	/** WWF WrestleMania 2000's seven arenas, in its arena index order. */
	constexpr int32 WMRawIsWar = 22;
	constexpr int32 WMSundayNightHeat = 23;
	constexpr int32 WMRoyalRumble = 24;
	constexpr int32 WMKingOfTheRing = 25;
	constexpr int32 WMSurvivorSeries = 26;
	constexpr int32 WMWrestleMania = 27;
	constexpr int32 WMSummerSlam = 28;
	constexpr int32 WM2000Rows = 7;
	inline constexpr int32 WM2000RowArena[WM2000Rows] = { WMRawIsWar, WMSundayNightHeat, WMRoyalRumble, WMKingOfTheRing, WMSurvivorSeries, WMWrestleMania,
		WMSummerSlam };
	constexpr bool IsWM2000Venue(int32 Id) { return Id >= WMRawIsWar && Id <= WMSummerSlam; }
	/** The WRESTLEMANIA 2000 list's row of an arena (its arena order), or -1. */
	constexpr int32 WM2000RowOf(int32 Id) { return IsWM2000Venue(Id) ? Id - WMRawIsWar : -1; }

	/** Arena select's No Mercy list: NM's menu order, row = arena id. */
	constexpr int32 NmRows = 8;
	inline constexpr int32 NmRowArena[NmRows] = { 0, 1, 2, 3, 4, 5, 6, 7 };

	/** Arena select's categories, switched with left / right in this order. */
	struct FCategory
	{
		ENMGame Game;
		const int32* Rows;
		int32 NumRows;
	};
	inline constexpr FCategory Categories[] = {
		{ ENMGame::NoMercy, NmRowArena, NmRows },
		{ ENMGame::VPW2, VpwRowArena, VpwRows },
		{ ENMGame::Revenge, RevengeRowArena, RevengeRows },
		{ ENMGame::WM2000, WM2000RowArena, WM2000Rows },
	};
	constexpr int32 NumCategories = UE_ARRAY_COUNT(Categories);

	/** A category's row of an arena, or -1. */
	constexpr int32 RowIn(int32 Cat, int32 Id)
	{
		if (Cat < 0 || Cat >= NumCategories)
		{
			return -1;
		}
		for (int32 R = 0; R < Categories[Cat].NumRows; ++R)
		{
			if (Categories[Cat].Rows[R] == Id)
			{
				return R;
			}
		}
		return -1;
	}
	/** The category an arena is listed in: another game's list that has it, else No Mercy's (0). */
	constexpr int32 CategoryOf(int32 Id)
	{
		for (int32 C = 1; C < NumCategories; ++C)
		{
			if (RowIn(C, Id) >= 0)
			{
				return C;
			}
		}
		return 0;
	}
	/** The category of a game, -1 if it has none. */
	constexpr int32 CategoryOfGame(ENMGame G)
	{
		for (int32 C = 0; C < NumCategories; ++C)
		{
			if (Categories[C].Game == G)
			{
				return C;
			}
		}
		return -1;
	}
	/** The game whose category a row belongs to. */
	constexpr ENMGame GameOfCategory(int32 Cat) { return Cat >= 0 && Cat < NumCategories ? Categories[Cat].Game : ENMGame::NoMercy; }
	/** The arena of a category's row (clamped to the list). */
	constexpr int32 ArenaOfRow(int32 Cat, int32 Row)
	{
		const FCategory& C = Categories[Cat >= 0 && Cat < NumCategories ? Cat : 0];
		return C.Rows[Row < 0 ? 0 : Row >= C.NumRows ? C.NumRows - 1 : Row];
	}
	/** The game whose own venue an arena is (its card, its entrances). */
	constexpr ENMGame VenueGame(int32 Id)
	{
		return IsVpw2Venue(Id) ? ENMGame::VPW2 : IsRevengeVenue(Id) ? ENMGame::Revenge : IsWM2000Venue(Id) ? ENMGame::WM2000 : ENMGame::NoMercy;
	}

	/** The map to open for an arena. */
	const TCHAR* MapOf(int32 Id);
}

/** Def Jam: Fight for NY's twelve wall moves ("sticky attacks"), in moveset slot order. */
UENUM(meta = (Bitflags))
enum class ENMFFNYWallMove : uint8
{
	WallRam UMETA(DisplayName = "Wall Ram (Z115): head rammed in at waist height"),
	WallBeatdown UMETA(DisplayName = "Wall Beatdown (Z109): a long beating, head driven in at standing height"),
	WallPullAndStrike UMETA(DisplayName = "Wall Pull And Strike (Z301): pulled off the wall, struck, dropped"),
	WallRunAttack UMETA(DisplayName = "Wall Run Attack (Z303): the attacker runs up a tall wall"),
	WallHeadSlams UMETA(DisplayName = "Wall Head Slams (Z305): three head slams"),
	WallStrikes UMETA(DisplayName = "Wall Strikes (Z307): strikes against the wall"),
	WallChokeThrow UMETA(DisplayName = "Wall Choke Throw (Z309): lifted by the neck, thrown out"),
	HighWallSlam UMETA(DisplayName = "High Wall Slam (Z403): lifted, head slammed in high"),
	LowWallDrive UMETA(DisplayName = "Low Wall Drive (Z405): taken down, head driven in low"),
	SeatedWallDrive UMETA(DisplayName = "Seated Wall Drive (Z407): sat at the wall, head driven in"),
	SeatedWallStrike UMETA(DisplayName = "Seated Wall Strike (Z409): sitting at the wall, struck"),
	OverTheWall UMETA(DisplayName = "Over The Wall (Z411): thrown onto what stands behind the wall"),
	Num UMETA(Hidden)
};

/** Def Jam: Fight for NY's hotspot attacks. */
UENUM(meta = (Bitflags))
enum class ENMFFNYHotspotMove : uint8
{
	WallFlipSlam UMETA(DisplayName = "Wall Flip Slam (Z311): swung up and over, back and head into the wall high"),
	UprightWallSlam UMETA(DisplayName = "Upright Wall Slam (Z313): slammed upright into the wall"),
	LowHeadRam UMETA(DisplayName = "Low Head Ram (Z315): head rammed into the wall low"),
	HeadfirstWallThrow UMETA(DisplayName = "Headfirst Wall Throw (Z317): thrown head first and low, legs in the air"),
	WallClimbAttack UMETA(DisplayName = "Wall Climb Attack (Z319): the attacker goes up the wall and comes down on him"),
	SlamOntoTheTop UMETA(DisplayName = "Slam Onto The Top (Z401): hoisted and put down on what stands behind the wall"),
	ThroughTheWall UMETA(DisplayName = "Through The Wall (Z105): driven back and through it"),
	WallFootDDT UMETA(DisplayName = "Wall Foot DDT (Z107): both go down at the foot of the wall"),
	Num UMETA(Hidden)
};

namespace NMArena
{
	constexpr int32 WallMoveBit(ENMFFNYWallMove M) { return 1 << int32(M); }
	constexpr int32 BarricadeWallMoves = ((1 << int32(ENMFFNYWallMove::Num)) - 1) & ~(WallMoveBit(ENMFFNYWallMove::WallRunAttack) | WallMoveBit(ENMFFNYWallMove::OverTheWall));
	/** The ring post's default list: Fight for NY's own list for its pillars. */
	constexpr int32 PostWallMoves = WallMoveBit(ENMFFNYWallMove::WallBeatdown) | WallMoveBit(ENMFFNYWallMove::WallHeadSlams) | WallMoveBit(ENMFFNYWallMove::WallChokeThrow)
		| WallMoveBit(ENMFFNYWallMove::HighWallSlam);
}

/** Who officiates in an arena. */
UENUM(BlueprintType)
enum class ENMRefereeStyle : uint8
{
	/** NM's singles match: nobody on screen, the count is the big digit and voices. */
	NoMercy,
	/** VPW2's: the referee's picture on the HUD, with his own frames for each count and decision. */
	VPW2,
	Revenge UMETA(DisplayName = "WCW/nWo Revenge", ToolTip = "WCW/nWo Revenge's: VPW2's referee picture (the same engine) with Revenge's 19 frames (Referee Frames) and its own FIGHT! anim, in a singles match only"),
	WM2000 UMETA(DisplayName = "WWF WrestleMania 2000", ToolTip = "WrestleMania 2000's: the referee's picture on the HUD as Revenge's (19 frames in Referee Frames, a singles match only), its FIGHT! anim skipping frame 15, which none of its anims use")
};

/** Whose count the crowd sees and hears: the pin digit and the count's sounds. */
UENUM(BlueprintType)
enum class ENMCountStyle : uint8
{
	/** NM's digit art and sound bank. */
	NoMercy,
	/** VPW2's digit art and its count sounds, from the fields below. */
	VPW2,
	Revenge UMETA(DisplayName = "WCW/nWo Revenge", ToolTip = "WCW/nWo Revenge's pin and count-out digits, their timing, and its sounds (Count Sounds, Silent Count Sounds)"),
	WM2000 UMETA(DisplayName = "WWF WrestleMania 2000", ToolTip = "WrestleMania 2000's pin and count-out digits (its own art, wm_pin_* and wm_count_*) on No Mercy's timing, which WrestleMania 2000 shares, and its sounds (Count Sounds, Silent Count Sounds)")
};

/** Whose music plays during a match. */
UENUM(BlueprintType)
enum class ENMMatchMusic : uint8
{
	NoMercy UMETA(DisplayName = "No Mercy", ToolTip = "NM's six match tracks (MUS_001..006)"),
	VPW2 UMETA(DisplayName = "Virtual Pro-Wrestling 2", ToolTip = "VPW2's match music"),
	DefJam UMETA(DisplayName = "Def Jam Vendetta", ToolTip = "Def Jam Vendetta's match music"),
	Revenge UMETA(DisplayName = "WCW/nWo Revenge", ToolTip = "WCW/nWo Revenge's: the arena always plays its own track (Own Match Track), as Revenge plays each arena's own music"),
	WM2000 UMETA(DisplayName = "WWF WrestleMania 2000", ToolTip = "WrestleMania 2000's six match tracks (its sequences 0x440..0x445, MUS_290..295), picked as No Mercy picks its six")
};

/** Whose in-match HUD an arena shows: the spirit boxes, their tags and texts, the clock. */
UENUM(BlueprintType)
enum class ENMMatchHud : uint8
{
	NoMercy UMETA(DisplayName = "No Mercy", ToolTip = "No Mercy's spirit boxes, name plates and clock"),
	WM2000 UMETA(DisplayName = "WWF WrestleMania 2000", ToolTip = "WrestleMania 2000's: its ATTITUDE plates (the player number or C on them), SPECIAL!, DANGER, GET IN, TAP! and clock digits, on No Mercy's layout and rules (WrestleMania 2000's meter code is No Mercy's in effect); no name plate and no LOSING IT!, which WrestleMania 2000 hasn't")
};

/** How a decided match ends in an arena: whose end of match plays, from the decision to the menus. */
UENUM(BlueprintType)
enum class ENMVictoryType : uint8
{
	NoMercy UMETA(DisplayName = "No Mercy", ToolTip = "No Mercy's post-match: the winner's victory taunt under the winner camera, the instant replay, his theme, the white fade and Quit / Rematch"),
	VPW2 UMETA(DisplayName = "Virtual Pro-Wrestling 2", ToolTip = "No Mercy's post-match with VPW2's differences: no timeout, its replay windows, music rule, banners and REPLAY, no second victory part, its mic appeal after the match"),
	DefJam UMETA(DisplayName = "Def Jam Vendetta", ToolTip = "Def Jam Vendetta's: the finish word, the slowed tail, the winner's victory scene (his entrance assignment's Def Jam Victory), the freeze and dim, the results card or GAME OVER"),
	Revenge UMETA(DisplayName = "WCW/nWo Revenge", ToolTip = "WCW/nWo Revenge's: its FIGHT! and decision banners, the music stopping at the decision (its replay track during a replay), its replay windows, the result text (<name> Wins!) 90 updates after the decision, out on A, B or Start with no timeout"),
	WM2000 UMETA(DisplayName = "WWF WrestleMania 2000", ToolTip = "WrestleMania 2000's: its FIGHT! and banners (a time up shows Draw), the match music until 90 updates after the decision and then the winner's theme, the result text (<name> Wins!) at 90, the first A, B or Start starting the replay and the next leaving, no timeout, its replay windows, its REPLAY art")
};

/** An arena's rules. */
UCLASS(BlueprintType)
class PRJAKI_API UNMArenaData : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Who counts the pins, the count-out and the decisions. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Referee") ENMRefereeStyle Referee = ENMRefereeStyle::NoMercy;

	/** The referee's HUD frames: VPW2's 18, WCW/nWo Revenge's 19, WWF WrestleMania 2000's 19. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Referee") TArray<TObjectPtr<class UTexture2D>> RefereeFrames;

	/** The pin digit's art and the count's sounds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Count") ENMCountStyle CountStyle = ENMCountStyle::NoMercy;

	/** VPW2 style: digits 1, 2, 3, the white layer and the red one. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Count") TArray<TObjectPtr<class UTexture2D>> PinDigitsWhite;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Count") TArray<TObjectPtr<class UTexture2D>> PinDigitsRed;

	/** Which sound replaces which of NM's count sfx ids; an id not listed keeps NM's sound. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Count") TMap<int32, TObjectPtr<class USoundBase>> CountSounds;

	/** NM's count sfx ids that make no sound here. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Count", DisplayName = "Silent Count Sounds") TArray<int32> SilentCountSounds;

	/** The sound to play instead of NM's sfx in the count, or null to play NM's. */
	class USoundBase* CountSoundFor(int32 Sfx) const;
	/** The count style has no sound for this NM sfx (Silent Count Sounds): nothing plays. */
	bool IsCountSoundSilent(int32 Sfx) const;

	/** Whose in-match HUD shows here (the spirit boxes, the clock). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match HUD", DisplayName = "Match HUD") ENMMatchHud MatchHud = ENMMatchHud::NoMercy;

	/** The music during a match here. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", DisplayName = "Match Music") ENMMatchMusic MatchMusic = ENMMatchMusic::NoMercy;
	/** With Match Music WCW/nWo Revenge: the one track this arena plays. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", DisplayName = "Own Match Track", meta = (ToolTip = "With Match Music set to WCW/nWo Revenge: the one track this arena always plays.")) TSoftObjectPtr<class UNMMusicTrack> OwnMatchTrack;

	/** Whose impact sounds the surfaces play here (the barricade's, ...). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", DisplayName = "Impact Style") ENMImpactStyle ImpactStyle = ENMImpactStyle::NoMercy;

	/** The crowd's sound engine here: No Mercy's (NM Crowd, also when unset) or a variant derived from it, such as Def Jam Vendetta's (NM Def Jam Crowd). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", DisplayName = "Crowd Sound") TSubclassOf<class UNMCrowd> CrowdSound;

	/** Who commentates here: nobody (unset: No Mercy has no commentary) or a game's commentary derived from NM Commentary, such as Def Jam's (NM Def Jam Commentary). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", DisplayName = "Commentary") TSubclassOf<class UNMCommentary> Commentary;

	/** No Mercy's reverb here, in the ring and the stage area. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound", DisplayName = "Reverb Preset") TObjectPtr<class UNMReverbPreset> ReverbPreset;

	/** The games whose weapons the crowd hands out here (C-left into the barricade), drawn from DT_NM_Weapons' pools. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapons", DisplayName = "Crowd Weapon Pools", meta = (Bitmask, BitmaskEnum = "/Script/PRJAKI.ENMWeaponPool"))
	int32 WeaponPools = 1;

	/** On: this arena has its own ambient occlusion look, the material instance below. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient Occlusion", DisplayName = "Own Ambient Occlusion") bool bOwnAmbientOcclusion = false;
	/** This arena's look: another material instance of M_NM_AmbientOcclusion (make one by duplicating M_NM_AmbientOcclusion_Inst). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient Occlusion", DisplayName = "Own Ambient Occlusion Material", meta = (EditCondition = "bOwnAmbientOcclusion"))
	TObjectPtr<class UMaterialInterface> AmbientOcclusionMaterial;

	/** Def Jam: Fight for NY's environmental moves. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam", DisplayName = "Def Jam Fight for NY Environmental Moves") bool bDefJamEnvironmentalMoves = false;

	/** The wall moves a strong grapple may give on a wrestler leaning on the barricade. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam", DisplayName = "Barricade Wall Moves",
		meta = (Bitmask, BitmaskEnum = "/Script/PRJAKI.ENMFFNYWallMove", EditCondition = "bDefJamEnvironmentalMoves"))
	int32 DefJamBarricadeMoves = NMArena::BarricadeWallMoves;

	/** The same for a wrestler leaning on a ring post (whipped into it on the floor). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Def Jam", DisplayName = "Ring Post Wall Moves",
		meta = (Bitmask, BitmaskEnum = "/Script/PRJAKI.ENMFFNYWallMove", EditCondition = "bDefJamEnvironmentalMoves"))
	int32 DefJamPostMoves = NMArena::PostWallMoves;

	/** Off: no entrances here, the match starts with both in the ring (Def Jam has none). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrances") bool bEntrances = true;

	/** Which entrances this arena plays: a wrestler's entrance of this style. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrances") ENMEntranceStyle EntranceStyle = ENMEntranceStyle::NoMercy;

	/** Plays in order before the first wrestler's entrance (Def Jam's venue flyover: an Intro part, nobody on show). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrances") TArray<FNMEntrancePart> BeforeEntrances;

	/** Plays in order once both wrestlers have had their entrance. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrances") TArray<FNMEntrancePart> AfterEntrances;

	/** This arena's own opening shot, played instead of every wrestler's Intro part here. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrances", DisplayName = "Own Intro") FNMEntrancePart OwnIntro;
	/** No Mercy's ring-orbit variants. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrances", DisplayName = "Ring Orbit Variants") TMap<int32, FNMEntrancePart> RingOrbitVariants;
	/** A tron code that picks the ring orbit's variant in place of the style word (Chris Jericho's tron gives 0x40). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrances", DisplayName = "Ring Orbit Tron Variants") TMap<int32, int32> RingOrbitTronVariants;
	/** The ring orbit's effect emitters: NM drawn units in the ring's frame, (x, height, z), +z toward the stage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrances", DisplayName = "Ring Fx Emitters") TArray<FVector> RingFxEmitters;
	/** The record lists (0..4) a variant picks (RingFxList). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrances", DisplayName = "Ring Fx Lists") TArray<FNMRingFxList> RingFxLists;

	/** How a decided match ends here: No Mercy's, VPW2's, Def Jam Vendetta's or WCW/nWo Revenge's end of match. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Victory", DisplayName = "Victory Type") ENMVictoryType VictoryType = ENMVictoryType::NoMercy;

	/** VPW2: the scene after the post-match's white fade when the winner is a human holding a C button (VPW2's mic appeal): a Victory part. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Victory", DisplayName = "After Match") FNMEntrancePart AfterMatch;

	/** The plate behind his name on the walk: its frame, whose middle stretches, and the arena's logo. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrances") TObjectPtr<class UTexture2D> NameplateFrame;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrances") TObjectPtr<class UTexture2D> NameplateLogo;

	/** The glows on this arena's stage during a walk, each a Niagara sprite (NS_NM_StageGlow), and their look. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrances") TArray<FNMStageGlow> StageGlows;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Entrances") TObjectPtr<class UMaterialInterface> StageGlowMaterial;

	/** The Royal Rumble: the camera goes to the aisle and then to the entrant running in, and the match holds still meanwhile. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Royal Rumble") bool bRumbleEntrantCamera = true;
	/** The Royal Rumble: how far up the aisle from the ring's centre an entrant appears. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Royal Rumble") float RumbleEntryDistance = 2450.f;
	/** This arena's own start positions for a match type, in place of DA_NM_Engine's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match Start", DisplayName = "Start Position Overrides") TMap<ENMMatchKind, TObjectPtr<class UNMStartPositions>> StartPositionOverrides;

	/** The 3D crowds this arena loads when play begins: each one stands where it was painted. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd") TArray<TObjectPtr<class UCrowdVATCrowdAsset>> Crowds;

	/** The backstage areas: the stage area of each of No Mercy's arenas, by its id (0 RAW is WAR .. 9 Armageddon). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Backstage", DisplayName = "Stage Areas") TArray<TSoftObjectPtr<UWorld>> StageAreas;
	/** The rooms behind every stage area. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Backstage", DisplayName = "Backstage Rooms") TArray<TSoftObjectPtr<UWorld>> BackstageRooms;
	/** Where the areas stand in this map's world. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Backstage") FVector AreasOrigin = FVector(0.f, 0.f, -30000.f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Backstage") float AreaSpacing = 8000.f;
};

/** The project's World Settings: a map's arena rules. */
UCLASS()
class PRJAKI_API ANMWorldSettings : public AWorldSettings
{
	GENERATED_BODY()

public:
	/** This map's rules. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Arena") TObjectPtr<UNMArenaData> ArenaData;

	/** The running map's rules; null in a map with none. */
	static const UNMArenaData* ArenaOf(const UObject* WorldContext);

	/** Loads the arena's crowds (UNMArenaData::Crowds). */
	virtual void BeginPlay() override;

	/** The engine's dilation times the time system's world scale. */
	virtual float GetEffectiveTimeDilation() const override { return Super::GetEffectiveTimeDilation() * NMTimeScale; }
	/** UNMTimeSubsystem only. */
	void SetNMTimeScale(float Scale) { NMTimeScale = FMath::Max(Scale, 0.f); }

private:
	float NMTimeScale = 1.f;
};

/** Place one in a map whose set has near-side parts. */
UCLASS()
class PRJAKI_API ANMArenaOverlays : public AActor
{
	GENERATED_BODY()

public:
	ANMArenaOverlays();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** How far out on a side the camera must be before that side shows. */
	UPROPERTY(EditAnywhere, Category = "NM Arena") float EyeDistance = 500.f;

private:
	TArray<TWeakObjectPtr<AActor>> Sides[4];
	TArray<TWeakObjectPtr<AActor>> FaceCamera;
	int32 ShownMask = -1;
};

/** One card of a lens flare: a sprite-sheet frame facing the eye, on the actor's vertical at its height. */
USTRUCT(BlueprintType)
struct PRJAKI_API FNMLensFlareCard
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Lens Flare") TObjectPtr<class UTexture2D> Texture;
	/** Above the actor, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Lens Flare") float Height = 500.f;
	/** The card in its own plane, cm: x to the eye's right, y up. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Lens Flare") FVector2D Min = FVector2D(-50.f, -50.f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Lens Flare") FVector2D Max = FVector2D(50.f, 50.f);
};

/** The arena lights' lens flare: a column of cards above the actor, shown while the eye looks up along its line to the actor, each facing the eye. */
UCLASS()
class PRJAKI_API ANMLensFlares : public AActor
{
	GENERATED_BODY()

public:
	ANMLensFlares();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Lens Flare") TArray<FNMLensFlareCard> Cards;
	/** M_NM_LensFlare or an instance of it: Texture, Alpha. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Lens Flare") TObjectPtr<class UMaterialInterface> Material;
	/** The angle within which they show, in radians. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Lens Flare") float Window = 0.2f;
	/** The alpha straight on: 128 of 255. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "NM Lens Flare") float PeakAlpha = 128.f / 255.f;

private:
	void BuildCards();
	/** The engine's 1 m plane, the card's shape. */
	UPROPERTY() TObjectPtr<class UStaticMesh> CardMesh;
	// Made by the construction script and never saved; a cooked game makes them in BeginPlay.
	UPROPERTY(Transient) TArray<TObjectPtr<class UStaticMeshComponent>> Quads;
	UPROPERTY(Transient) TArray<TObjectPtr<class UMaterialInstanceDynamic>> Mats;
	bool bShown = true;
};
