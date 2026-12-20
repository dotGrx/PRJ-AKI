// Where each game-data asset loads from.
#include "AI/NMAITuningData.h"
#include "Audio/NMAudioTablesData.h"
#include "FrontEnd/NMWm2kFrontEndData.h"
#include "Wrestler/NMMoveTuningData.h"
#include "FrontEnd/NMMenuScreensData.h"
#include "Entrance/NMStageFxData.h"
#include "FX/NMMatchFxData.h"
#include "Core/NMPaths.h"
#include "Scenes/NMDefJamVictoryHudData.h"
#include "UI/NMPauseArtData.h"
#include "UI/NMStoryBoxFontsData.h"
#include "Wrestler/NMDefJamFaceTablesData.h"

const UNMPauseArtData* UNMPauseArtData::Get() { return Cast<UNMPauseArtData>(LoadResident(NMPaths::PauseMenuArt, StaticClass())); }
const UNMStoryBoxFontsData* UNMStoryBoxFontsData::Get() { return Cast<UNMStoryBoxFontsData>(LoadResident(NMPaths::StoryBoxFonts, StaticClass())); }
const UNMDefJamVictoryHudData* UNMDefJamVictoryHudData::Get() { return Cast<UNMDefJamVictoryHudData>(LoadResident(NMPaths::DefJamVictoryHud, StaticClass())); }
const UNMSfxStemsData* UNMSfxStemsData::Get() { return Cast<UNMSfxStemsData>(LoadResident(NMPaths::SfxStems, StaticClass())); }
const UNMMusicTableData* UNMMusicTableData::Get() { return Cast<UNMMusicTableData>(LoadResident(NMPaths::MusicTable, StaticClass())); }
const UNMDefJamShoulderData* UNMDefJamShoulderData::Get() { return Cast<UNMDefJamShoulderData>(LoadResident(NMPaths::DefJamShoulders, StaticClass())); }
const UNMFFNYFaceMapData* UNMFFNYFaceMapData::Get() { return Cast<UNMFFNYFaceMapData>(LoadResident(NMPaths::FFNYFaceMap, StaticClass())); }
const UNMAITuningData& UNMAITuningData::Get()
{
	const UNMAITuningData* D = Cast<UNMAITuningData>(LoadResident(NMPaths::AITuning, StaticClass()));
	return D ? *D : *GetDefault<UNMAITuningData>();
}
const UNMEntranceLightsData& UNMEntranceLightsData::Get()
{
	const UNMEntranceLightsData* D = Cast<UNMEntranceLightsData>(LoadResident(NMPaths::EntranceLights, StaticClass()));
	return D ? *D : *GetDefault<UNMEntranceLightsData>();
}
const UNMWm2kStageFxData& UNMWm2kStageFxData::Get()
{
	const UNMWm2kStageFxData* D = Cast<UNMWm2kStageFxData>(LoadResident(NMPaths::WM2000StageFx, StaticClass()));
	return D ? *D : *GetDefault<UNMWm2kStageFxData>();
}
const UNMRevengeStageFxData& UNMRevengeStageFxData::Get()
{
	const UNMRevengeStageFxData* D = Cast<UNMRevengeStageFxData>(LoadResident(NMPaths::RevengeStageFxData, StaticClass()));
	return D ? *D : *GetDefault<UNMRevengeStageFxData>();
}
const UNMMoveCamerasData& UNMMoveCamerasData::Get()
{
	const UNMMoveCamerasData* D = Cast<UNMMoveCamerasData>(LoadResident(NMPaths::MoveCameras, StaticClass()));
	return D ? *D : *GetDefault<UNMMoveCamerasData>();
}
const UNMPadRumbleData& UNMPadRumbleData::Get()
{
	const UNMPadRumbleData* D = Cast<UNMPadRumbleData>(LoadResident(NMPaths::PadRumble, StaticClass()));
	return D ? *D : *GetDefault<UNMPadRumbleData>();
}
const UNMBloodSweatData& UNMBloodSweatData::Get()
{
	const UNMBloodSweatData* D = Cast<UNMBloodSweatData>(LoadResident(NMPaths::FFNYBloodSweat, StaticClass()));
	return D ? *D : *GetDefault<UNMBloodSweatData>();
}
const UNMPauseLayoutData& UNMPauseLayoutData::Get()
{
	const UNMPauseLayoutData* D = Cast<UNMPauseLayoutData>(LoadResident(NMPaths::PauseMenuLayout, StaticClass()));
	return D ? *D : *GetDefault<UNMPauseLayoutData>();
}
const UNMWm2kFrontEndData& UNMWm2kFrontEndData::Get()
{
	const UNMWm2kFrontEndData* D = Cast<UNMWm2kFrontEndData>(LoadResident(NMPaths::WM2000FrontEndData, StaticClass()));
	return D ? *D : *GetDefault<UNMWm2kFrontEndData>();
}
const UNMMenuScreensData& UNMMenuScreensData::Get()
{
	const UNMMenuScreensData* D = Cast<UNMMenuScreensData>(LoadResident(NMPaths::MenuScreens, StaticClass()));
	return D ? *D : *GetDefault<UNMMenuScreensData>();
}
const UNMRevengeFrontEndData& UNMRevengeFrontEndData::Get()
{
	const UNMRevengeFrontEndData* D = Cast<UNMRevengeFrontEndData>(LoadResident(NMPaths::RevengeFrontEndData, StaticClass()));
	return D ? *D : *GetDefault<UNMRevengeFrontEndData>();
}
const UNMMoveTuningData& UNMMoveTuningData::Get()
{
	const UNMMoveTuningData* D = Cast<UNMMoveTuningData>(LoadResident(NMPaths::MoveTuning, StaticClass()));
	return D ? *D : *GetDefault<UNMMoveTuningData>();
}
const UNMPropSoundsData* UNMPropSoundsData::Get() { return Cast<UNMPropSoundsData>(LoadResident(NMPaths::PropSounds, StaticClass())); }
const UNMMatchMusicData* UNMMatchMusicData::VPW2() { return Cast<UNMMatchMusicData>(LoadResident(NMPaths::MatchMusicVPW2, StaticClass())); }
const UNMMatchMusicData* UNMMatchMusicData::DefJam() { return Cast<UNMMatchMusicData>(LoadResident(NMPaths::MatchMusicDefJam, StaticClass())); }
const UNMMatchMusicData* UNMMatchMusicData::WM2000() { return Cast<UNMMatchMusicData>(LoadResident(NMPaths::MatchMusicWM2000, StaticClass())); }
