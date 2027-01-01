// Where the project's content lives: every asset path the code names is here, once. Docs/PRJAKI_ContentLayout.md
// Scripts/prjaki_paths.py is the scripts' side; keep the two in step.
#pragma once

#include "CoreMinimal.h"

namespace NMPaths
{
	// Roots
	inline constexpr const TCHAR* Core = TEXT("/Game/Core");
	inline constexpr const TCHAR* Materials = TEXT("/Game/Materials");
	inline constexpr const TCHAR* Characters = TEXT("/Game/Characters");
	inline constexpr const TCHAR* NoMercy = TEXT("/Game/NoMercy");
	inline constexpr const TCHAR* VPW2 = TEXT("/Game/VPW2");
	inline constexpr const TCHAR* DefJam = TEXT("/Game/DefJam/Vendetta");
	inline constexpr const TCHAR* FightForNY = TEXT("/Game/DefJam/FightForNY");
	inline constexpr const TCHAR* HCTP = TEXT("/Game/HCTP");
	inline constexpr const TCHAR* Revenge = TEXT("/Game/Revenge");
	inline constexpr const TCHAR* WM2000 = TEXT("/Game/WM2000");
	inline constexpr const TCHAR* Games[] = { NoMercy, VPW2, DefJam, FightForNY, HCTP, Revenge, WM2000 };

	/** A game's folder by its key; an unknown key is No Mercy's. */
	inline const TCHAR* Game(const FString& Key)
	{
		struct FKeyed { const TCHAR* Key; const TCHAR* Folder; };
		static const FKeyed Keys[] = { { TEXT("VPW2"), VPW2 }, { TEXT("DefJamVendetta"), DefJam }, { TEXT("DefJam"), DefJam },
			{ TEXT("FightForNY"), FightForNY }, { TEXT("HCTP"), HCTP }, { TEXT("Revenge"), Revenge }, { TEXT("WM2000"), WM2000 } };
		for (const FKeyed& K : Keys)
		{
			if (Key == K.Key)
			{
				return K.Folder;
			}
		}
		return NoMercy;
	}

	inline FString Character(const FString& Key) { return FString::Printf(TEXT("%s/%s"), Characters, *Key); }

	inline FString Object(const FString& Folder, const FString& Name) { return FString::Printf(TEXT("%s/%s.%s"), *Folder, *Name, *Name); }

	// Shared data (Core)
	inline constexpr const TCHAR* EngineData = TEXT("/Game/Core/Data/DA_NM_Engine.DA_NM_Engine");
	inline constexpr const TCHAR* RosterData = TEXT("/Game/Core/Data/DA_NM_Roster.DA_NM_Roster");
	inline constexpr const TCHAR* WeaponsTable = TEXT("/Game/Core/Data/DT_NM_Weapons.DT_NM_Weapons");
	inline constexpr const TCHAR* GenericTable = TEXT("/Game/Core/Data/DT_NM_Generic.DT_NM_Generic");
	inline constexpr const TCHAR* EntranceAssign = TEXT("/Game/Core/Data/DT_NM_EntranceAssign.DT_NM_EntranceAssign");
	inline constexpr const TCHAR* AITrees = TEXT("/Game/Core/AI/DA_AI_Trees.DA_AI_Trees");
	inline constexpr const TCHAR* AITreeFolder = TEXT("/Game/Core/AI");
	inline constexpr const TCHAR* RingBlueprint = TEXT("/Game/Core/Blueprints/BP_NM_Ring.BP_NM_Ring_C");
	inline constexpr const TCHAR* BarricadeSurface = TEXT("/Game/Core/Surfaces/PM_NM_Barricade.PM_NM_Barricade");
	inline constexpr const TCHAR* ReverbSubmix = TEXT("/Game/Core/Audio/Reverb/SM_NM_Reverb.SM_NM_Reverb");

	// Master materials
	inline constexpr const TCHAR* AmbientOcclusionMaterial = TEXT("/Game/Materials/Lighting/M_NM_AmbientOcclusion.M_NM_AmbientOcclusion");
	inline constexpr const TCHAR* AmbientOcclusionLook = TEXT("/Game/Materials/Lighting/M_NM_AmbientOcclusion_Inst.M_NM_AmbientOcclusion_Inst");
	inline constexpr const TCHAR* ArenaMaterial = TEXT("/Game/Materials/Arenas/M_NM_Arena.M_NM_Arena");
	inline constexpr const TCHAR* ArenaFadeMaterial = TEXT("/Game/Materials/Arenas/M_NM_ArenaFade.M_NM_ArenaFade");
	inline constexpr const TCHAR* MatShadowedMaterial = TEXT("/Game/Materials/Arenas/M_NM_MatShadowed.M_NM_MatShadowed");
	inline constexpr const TCHAR* RopeMaterial = TEXT("/Game/Materials/Ring/M_NM_Rope.M_NM_Rope");
	inline constexpr const TCHAR* FXSpriteMaterial = TEXT("/Game/Materials/FX/M_NM_FXSprite.M_NM_FXSprite");
	inline constexpr const TCHAR* StageTintMaterial = TEXT("/Game/Materials/FX/M_NM_StageTint.M_NM_StageTint");
	inline constexpr const TCHAR* SurfaceSplatMaterial = TEXT("/Game/Materials/FX/M_NM_SurfaceSplat.M_NM_SurfaceSplat");
	inline constexpr const TCHAR* ShadowMaterial = TEXT("/Game/Materials/FX/M_NM_Shadow.M_NM_Shadow");
	inline constexpr const TCHAR* FrontEndBackdropMaterial = TEXT("/Game/Materials/UI/M_NM_FEBackdrop.M_NM_FEBackdrop");
	inline constexpr const TCHAR* CrowdParameters = TEXT("/Game/Materials/Parameters/MPC_NM_Crowd.MPC_NM_Crowd");
	inline constexpr const TCHAR* CharacterLightParameters = TEXT("/Game/Materials/Parameters/MPC_NM_CharacterLight.MPC_NM_CharacterLight");

	// Maps
	inline constexpr const TCHAR* MatchMap = TEXT("/Game/NoMercy/Maps/NM_Match");
	inline constexpr const TCHAR* FrontEndMap = TEXT("/Game/NoMercy/Maps/NM_FrontEnd");
	inline constexpr const TCHAR* KorakuenMap = TEXT("/Game/VPW2/Maps/NM_Korakuen");
	inline constexpr const TCHAR* BudokanMap = TEXT("/Game/VPW2/Maps/NM_Budokan");
	inline constexpr const TCHAR* DomeMap = TEXT("/Game/VPW2/Maps/NM_Dome");
	inline constexpr const TCHAR* StadiumMap = TEXT("/Game/VPW2/Maps/NM_Stadium");
	inline constexpr const TCHAR* FaceClubMap = TEXT("/Game/DefJam/Vendetta/Maps/NM_DefJamFaceClub");
	inline constexpr const TCHAR* FFNYTestMap = TEXT("/Game/DefJam/FightForNY/Maps/NM_FFNYTest");
	inline constexpr const TCHAR* NitroMap = TEXT("/Game/Revenge/Maps/NM_Nitro");
	inline constexpr const TCHAR* SouledOutMap = TEXT("/Game/Revenge/Maps/NM_SouledOut");
	inline constexpr const TCHAR* SuperBrawlMap = TEXT("/Game/Revenge/Maps/NM_SuperBrawl");
	inline constexpr const TCHAR* BashAtTheBeachMap = TEXT("/Game/Revenge/Maps/NM_BashAtTheBeach");
	inline constexpr const TCHAR* HalloweenHavocMap = TEXT("/Game/Revenge/Maps/NM_HalloweenHavoc");
	inline constexpr const TCHAR* StarrcadeMap = TEXT("/Game/Revenge/Maps/NM_Starrcade");
	inline constexpr const TCHAR* WMRawIsWarMap = TEXT("/Game/WM2000/Maps/NM_WMRawIsWar");
	inline constexpr const TCHAR* WMSundayNightHeatMap = TEXT("/Game/WM2000/Maps/NM_WMSundayNightHeat");
	inline constexpr const TCHAR* WMRoyalRumbleMap = TEXT("/Game/WM2000/Maps/NM_WMRoyalRumble");
	inline constexpr const TCHAR* WMKingOfTheRingMap = TEXT("/Game/WM2000/Maps/NM_WMKingOfTheRing");
	inline constexpr const TCHAR* WMSurvivorSeriesMap = TEXT("/Game/WM2000/Maps/NM_WMSurvivorSeries");
	inline constexpr const TCHAR* WMWrestleManiaMap = TEXT("/Game/WM2000/Maps/NM_WMWrestleMania");
	inline constexpr const TCHAR* WMSummerSlamMap = TEXT("/Game/WM2000/Maps/NM_WMSummerSlam");

	// No Mercy
	inline constexpr const TCHAR* NoMercyAudio = TEXT("/Game/NoMercy/Audio");
	inline constexpr const TCHAR* CrowdLoopSound = TEXT("/Game/NoMercy/Audio/AMB_CrowdLoop.AMB_CrowdLoop");
	inline constexpr const TCHAR* CrowdSound = TEXT("/Game/NoMercy/Audio/AMB_Crowd.AMB_Crowd");
	inline constexpr const TCHAR* NoMercyHUD = TEXT("/Game/NoMercy/HUD");
	inline constexpr const TCHAR* NoMercyFrontEnd = TEXT("/Game/NoMercy/FrontEnd");
	inline constexpr const TCHAR* MenuRoom = TEXT("/Game/NoMercy/MenuRoom");
	inline constexpr const TCHAR* RingMeshes = TEXT("/Game/NoMercy/Ring/nm_ring/StaticMeshes");
	inline constexpr const TCHAR* RingFolder = TEXT("/Game/NoMercy/Ring");
	inline constexpr const TCHAR* AisleGateMesh = TEXT("/Game/NoMercy/AisleGate/nm_aisle_gate/StaticMeshes/nm_aisle_gate.nm_aisle_gate");
	inline constexpr const TCHAR* AisleGateBlueprint = TEXT("/Game/NoMercy/Blueprints/Props/BP_NM_AisleGate.BP_NM_AisleGate_C");
	inline constexpr const TCHAR* CageBlueprint = TEXT("/Game/NoMercy/Blueprints/Props/BP_NM_Cage.BP_NM_Cage_C");
	inline constexpr const TCHAR* BeltMeshes = TEXT("/Game/NoMercy/Belts/nm_belts/StaticMeshes");
	inline constexpr const TCHAR* BeltMaterials = TEXT("/Game/NoMercy/Belts/nm_belts/Materials");
	inline constexpr const TCHAR* AkiLibrary = TEXT("/Game/NoMercy/AKI/NM/DA_AKI_NM.DA_AKI_NM");
	inline constexpr const TCHAR* AkiLibraryVPW2 = TEXT("/Game/VPW2/AKI/DA_AKI_VPW2.DA_AKI_VPW2");
	inline constexpr const TCHAR* AkiLibraryRevenge = TEXT("/Game/Revenge/AKI/DA_AKI_Revenge.DA_AKI_Revenge");
	inline constexpr const TCHAR* AkiLibraryWM2000 = TEXT("/Game/WM2000/AKI/DA_AKI_WM2000.DA_AKI_WM2000");
	inline constexpr const TCHAR* MoveFXSystem = TEXT("/Game/NoMercy/FX/NS_NM_MoveFX.NS_NM_MoveFX");
	inline constexpr const TCHAR* MistAtlas = TEXT("/Game/NoMercy/FX/mist_atlas.mist_atlas");
	inline constexpr const TCHAR* StageGlowSystem = TEXT("/Game/NoMercy/Entrances/Stage/NS_NM_StageGlow.NS_NM_StageGlow");
	inline constexpr const TCHAR* RingFxPresets = TEXT("/Game/NoMercy/Entrances/RingFx/DA_RingFxPresets.DA_RingFxPresets");
	inline constexpr const TCHAR* TitleCards = TEXT("/Game/NoMercy/Entrances/TitleCard");
	inline constexpr const TCHAR* PayPerViewScenes = TEXT("/Game/NoMercy/Entrances/PPV");
	inline constexpr const TCHAR* StoryData = TEXT("/Game/NoMercy/Story/DA_Story.DA_Story");
	inline constexpr const TCHAR* StoryScreen = TEXT("/Game/NoMercy/Story/DA_Story_Screen.DA_Story_Screen");
	inline constexpr const TCHAR* StoryFolder = TEXT("/Game/NoMercy/Story");
	inline constexpr const TCHAR* StoryUI = TEXT("/Game/NoMercy/Story/UI");
	inline constexpr const TCHAR* StoryScenes = TEXT("/Game/NoMercy/StoryScenes");
	inline constexpr const TCHAR* StorySceneCameras = TEXT("/Game/NoMercy/StoryScenes/Cameras");
	inline constexpr const TCHAR* StoryCredits = TEXT("/Game/NoMercy/StoryScenes/Credits/LS_StoryCredits.LS_StoryCredits");
	inline constexpr const TCHAR* MenuMusicIntro = TEXT("/Game/NoMercy/FrontEnd/mus_016_intro.mus_016_intro");
	inline constexpr const TCHAR* MenuMusicLoop = TEXT("/Game/NoMercy/FrontEnd/mus_016.mus_016");
	inline constexpr const TCHAR* MenuMusic = TEXT("/Game/NoMercy/FrontEnd/mus_014.mus_014");
	inline constexpr const TCHAR* NameFont = TEXT("/Game/NoMercy/HUD/font_name.font_name");

	// VPW2
	inline constexpr const TCHAR* VPW2Voice = TEXT("/Game/VPW2/Voice");
	inline constexpr const TCHAR* VPW2HUD = TEXT("/Game/VPW2/HUD");
	inline constexpr const TCHAR* VPW2FrontEnd = TEXT("/Game/VPW2/FrontEnd");
	inline constexpr const TCHAR* ArenaSelectBuildings = TEXT("/Game/VPW2/ArenaSelect");

	// WCW/nWo Revenge
	inline constexpr const TCHAR* RevengeHUD = TEXT("/Game/Revenge/HUD");
	inline constexpr const TCHAR* RevengeFrontEnd = TEXT("/Game/Revenge/FrontEnd");
	inline constexpr const TCHAR* RevengeAudio = TEXT("/Game/Revenge/Audio");
	inline constexpr const TCHAR* RevengeSfxFolder = TEXT("/Game/Revenge/Audio/SFX");
	inline FString RevengeSfx(int32 Id)
	{
		return FString::Printf(TEXT("%s/SFX_RV_%03d.SFX_RV_%03d"), RevengeSfxFolder, Id, Id);
	}

	// WWF WrestleMania 2000
	inline constexpr const TCHAR* WM2000HUD = TEXT("/Game/WM2000/HUD");
	inline constexpr const TCHAR* WM2000FrontEnd = TEXT("/Game/WM2000/FrontEnd");
	inline constexpr const TCHAR* WM2000SfxFolder = TEXT("/Game/WM2000/Audio/SFX");
	inline FString WM2000Sfx(int32 Id)
	{
		return FString::Printf(TEXT("%s/SFX_WM_%03d.SFX_WM_%03d"), WM2000SfxFolder, Id, Id);
	}

	// Def Jam Vendetta
	inline constexpr const TCHAR* FaceClub = TEXT("/Game/DefJam/Vendetta/Arenas/FaceClub");
	inline constexpr const TCHAR* DefJamAudio = TEXT("/Game/DefJam/Vendetta/Audio");
	inline constexpr const TCHAR* DefJamFaceClubAudio = TEXT("/Game/DefJam/Vendetta/Audio/DA_DJ_Audio_FaceClub.DA_DJ_Audio_FaceClub");
	inline constexpr const TCHAR* DefJamHUD = TEXT("/Game/DefJam/Vendetta/HUD");
	inline constexpr const TCHAR* DefJamEntrances = TEXT("/Game/DefJam/Vendetta/Entrances");
	inline constexpr const TCHAR* DefJamTauntVictory = TEXT("/Game/DefJam/Vendetta/Entrances/DA_Victory_Taunt.DA_Victory_Taunt");

	// Fight for NY
	inline constexpr const TCHAR* FightForNYBloodSweat = TEXT("/Game/DefJam/FightForNY/FX/BloodSweat");

	// Game data assets, each built by its import step (PRJAKI_ONLY=<step>).
	inline constexpr const TCHAR* SelectScreenData = TEXT("/Game/NoMercy/FrontEnd/Data/DA_FE_SelectScreen.DA_FE_SelectScreen");
	inline constexpr const TCHAR* KotrBracketData = TEXT("/Game/NoMercy/FrontEnd/Data/DA_FE_KingOfTheRing.DA_FE_KingOfTheRing");
	inline constexpr const TCHAR* PpvLayoutData = TEXT("/Game/NoMercy/FrontEnd/Data/DA_FE_PayPerView.DA_FE_PayPerView");
	inline constexpr const TCHAR* MenuRoomCamera = TEXT("/Game/NoMercy/MenuRoom/DA_MenuRoomCamera.DA_MenuRoomCamera");
	inline constexpr const TCHAR* SfxStems = TEXT("/Game/NoMercy/Audio/DA_NM_SfxStems.DA_NM_SfxStems");
	inline constexpr const TCHAR* MusicTable = TEXT("/Game/NoMercy/Music/DA_NM_MusicTable.DA_NM_MusicTable");
	inline constexpr const TCHAR* PauseMenuArt = TEXT("/Game/NoMercy/HUD/PauseMenu/DA_PauseMenuArt.DA_PauseMenuArt");
	inline constexpr const TCHAR* RevengeBigFont = TEXT("/Game/Revenge/HUD/DA_Font_RvBig.DA_Font_RvBig");
	inline constexpr const TCHAR* WM2000BigFont = TEXT("/Game/WM2000/HUD/DA_Font_WmBig.DA_Font_WmBig");
	inline constexpr const TCHAR* VPW2NameFont = TEXT("/Game/VPW2/HUD/DA_Font_Vpw2Names.DA_Font_Vpw2Names");
	inline constexpr const TCHAR* NoMercyMenuFont = TEXT("/Game/NoMercy/FrontEnd/DA_Font_NmMenu.DA_Font_NmMenu");
	inline constexpr const TCHAR* ControlsData = TEXT("/Game/Core/Data/DA_Controls.DA_Controls");
	inline constexpr const TCHAR* GraphicsData = TEXT("/Game/Core/Data/DA_Graphics.DA_Graphics");
	inline constexpr const TCHAR* StoryBoxFonts = TEXT("/Game/NoMercy/StoryScenes/UI/DA_StoryBoxFonts.DA_StoryBoxFonts");
	inline constexpr const TCHAR* DefJamVictoryHud = TEXT("/Game/DefJam/Vendetta/HUD/DA_DJ_VictoryHud.DA_DJ_VictoryHud");
	inline constexpr const TCHAR* DefJamShoulders = TEXT("/Game/DefJam/Vendetta/Animation/DA_DJ_Shoulders.DA_DJ_Shoulders");
	inline constexpr const TCHAR* FFNYFaceMap = TEXT("/Game/DefJam/FightForNY/Animation/DA_FFNY_FaceMap.DA_FFNY_FaceMap");
	inline constexpr const TCHAR* MatchRules = TEXT("/Game/NoMercy/Data/DA_NM_MatchRules.DA_NM_MatchRules");
	inline constexpr const TCHAR* MatchHudNoMercy = TEXT("/Game/NoMercy/HUD/DA_NM_MatchHud.DA_NM_MatchHud");
	inline constexpr const TCHAR* MatchHudVPW2 = TEXT("/Game/VPW2/HUD/DA_VPW2_MatchHud.DA_VPW2_MatchHud");
	inline constexpr const TCHAR* MatchHudRevenge = TEXT("/Game/Revenge/HUD/DA_RV_MatchHud.DA_RV_MatchHud");
	inline constexpr const TCHAR* MatchHudWM2000 = TEXT("/Game/WM2000/HUD/DA_WM_MatchHud.DA_WM_MatchHud");
	inline constexpr const TCHAR* PropSounds = TEXT("/Game/NoMercy/Data/DA_NM_PropSounds.DA_NM_PropSounds");
	inline constexpr const TCHAR* MatchMusicVPW2 = TEXT("/Game/VPW2/Music/DA_VPW2_MatchMusic.DA_VPW2_MatchMusic");
	inline constexpr const TCHAR* MatchMusicDefJam = TEXT("/Game/DefJam/Vendetta/Music/DA_DJ_MatchMusic.DA_DJ_MatchMusic");
	inline constexpr const TCHAR* MatchMusicWM2000 = TEXT("/Game/WM2000/Music/DA_WM_MatchMusic.DA_WM_MatchMusic");
	inline constexpr const TCHAR* AITuning = TEXT("/Game/Core/AI/DA_AI_Tuning.DA_AI_Tuning");
	inline constexpr const TCHAR* MoveTuning = TEXT("/Game/NoMercy/Data/DA_NM_MoveTuning.DA_NM_MoveTuning");
	inline constexpr const TCHAR* MenuScreens = TEXT("/Game/NoMercy/FrontEnd/Data/DA_FE_MenuScreens.DA_FE_MenuScreens");
	inline constexpr const TCHAR* RevengeFrontEndData = TEXT("/Game/Revenge/FrontEnd/Data/DA_RV_FrontEnd.DA_RV_FrontEnd");
	inline constexpr const TCHAR* WM2000FrontEndData = TEXT("/Game/WM2000/FrontEnd/Data/DA_WM_FrontEnd.DA_WM_FrontEnd");
	inline constexpr const TCHAR* EntranceLights = TEXT("/Game/NoMercy/Entrances/DA_NM_EntranceLights.DA_NM_EntranceLights");
	inline constexpr const TCHAR* WM2000StageFx = TEXT("/Game/WM2000/Entrances/DA_WM_StageFx.DA_WM_StageFx");
	inline constexpr const TCHAR* RevengeStageFxData = TEXT("/Game/Revenge/Entrances/Stage/DA_RV_StageFx.DA_RV_StageFx");
	inline constexpr const TCHAR* MoveCameras = TEXT("/Game/NoMercy/Data/DA_NM_MoveCameras.DA_NM_MoveCameras");
	inline constexpr const TCHAR* PadRumble = TEXT("/Game/NoMercy/Data/DA_NM_PadRumble.DA_NM_PadRumble");
	inline constexpr const TCHAR* FFNYBloodSweat = TEXT("/Game/DefJam/FightForNY/FX/BloodSweat/DA_FFNY_BloodSweat.DA_FFNY_BloodSweat");
	inline constexpr const TCHAR* PauseMenuLayout = TEXT("/Game/NoMercy/HUD/PauseMenu/DA_PauseMenuLayout.DA_PauseMenuLayout");

	// Entrances by style
	inline constexpr const TCHAR* EntranceStyles[] = { TEXT("Raw"), TEXT("Hall"), TEXT("DefJam"), TEXT("Revenge"), TEXT("WM2000") };
	inline constexpr const TCHAR* RevengeWalks = TEXT("/Game/Revenge/Entrances/Revenge/DA_RV_Walks.DA_RV_Walks");
	inline constexpr const TCHAR* RevengeEntrances = TEXT("/Game/Revenge/Entrances");
	inline constexpr const TCHAR* RevengeStageFx = TEXT("/Game/Revenge/Entrances/Stage");
	inline constexpr const TCHAR* Wm2kWalks = TEXT("/Game/WM2000/Entrances/WM2000/DA_WM_Walks.DA_WM_Walks");

	/** The folder of a style's shared entrance pieces; a character's own entrance is in Characters/<Key>/Entrances/<Style>. */
	inline FString EntranceStyleFolder(const TCHAR* Style)
	{
		struct FStyled { const TCHAR* Style; const TCHAR* Folder; };
		static const FStyled Styles[] = { { TEXT("Raw"), TEXT("/Game/NoMercy/Entrances/Raw") }, { TEXT("Hall"), TEXT("/Game/VPW2/Entrances/Hall") },
			{ TEXT("Revenge"), TEXT("/Game/Revenge/Entrances/Revenge") }, { TEXT("WM2000"), TEXT("/Game/WM2000/Entrances/WM2000") } };
		for (const FStyled& S : Styles)
		{
			if (FCString::Strcmp(Style, S.Style) == 0)
			{
				return S.Folder;
			}
		}
		return DefJamEntrances;
	}
}
