// Match game mode: runs the match logic at No Mercy's fixed 30 Hz, with presentation interpolated every frame.
// 
// Dev switches (the front end's setup is used otherwise; the switches still win):
//   -NMP1=<CharacterId> -NMP2=<CharacterId>   -NMMove1=<hex slot>:<MD asset>[,...] / -NMMove2
//   -NMPad1="<script>" -NMPad2="<script>"     steps "<frames>*<buttons>[@<stickX>,<stickY>]", buttons A B R Z L S u d l r (C)
//   -NMP2Human  -NMCPU1 / -NMCPU2 / -NMNoCPU  -NMCPULevel=0..4  -NMAISeed=n  -NMLog  -NMNoIntro  -NMNoRestart  -NMNoStartFade
//   -NMRules=<preset 0..14> and the rule overrides in NMMatchRules.h
//   -NMCmds="<update>:<console command>;..."   -NMPauseCmds="<update>:<command>;..."
//   -NMCameraType=<nm | djv | wk | index> -NMDefJamCuts=0/1 -NMDebugAI=0/1 -NMDebugMenu

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Core/NMTypes.h"
#include "Match/NMMatchRules.h"
#include "Match/NMMatchCard.h"
#include "Match/NMStartPositions.h"
#include "NMMatchGameMode.generated.h"

class ANMWrestler;
class UNMGameInstance;
class ANMMatchCamera;
class UNMEngineConfig;
class UNMRosterData;
struct FNMStartContext;

USTRUCT()
struct FNMPadScriptStep
{
	GENERATED_BODY()
	int32 Frames = 1;
	int32 Held = 0;
	FVector2D Stick = FVector2D::ZeroVector;
	FVector2D Analog = FVector2D::ZeroVector;
};

UCLASS()
class PRJAKI_API ANMMatchGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ANMMatchGameMode();

	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void StepEntranceCrowd(int32 Update);
	void PresentEntranceCrowd();
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** Console: the ring volumes and NM's numbers drawn over them. -NMRingDebug starts with it on. */
	UFUNCTION(Exec) void NMRingDebug(int32 bOn);

	UFUNCTION(BlueprintPure, Category = "NM") ANMWrestler* GetWrestler(int32 Index) const { return Wrestlers.IsValidIndex(Index) ? Wrestlers[Index] : nullptr; }
	UFUNCTION(BlueprintPure, Category = "NM") int32 GetMatchFrame() const { return MatchFrame; }
	class UNMBloodSweat* GetBloodSweat() const { return BloodSweat; }
	bool IsP2Human() const { return bP2Human; }
	/** 0 = the CPU, n = controller n. */
	/** In a Royal Rumble this stays the menus' pad table through every Z + C toggle. Who has a slot now is IsSlotCpu. */
	int32 GetSlotController(int32 Slot) const { const int32 S = FMath::Clamp(Slot, 0, NM::MaxBodies - 1); return (bRumble || bTag || bThree) ? MenuPad[S] : (CpuControllers[S] ? 0 : SlotController[S]); }
	bool IsSlotCpu(int32 Slot) const { return CpuControllers[FMath::Clamp(Slot, 0, NM::MaxBodies - 1)] != nullptr; }
	class ANMAIController* GetCpuController(int32 Slot) const { return CpuControllers[FMath::Clamp(Slot, 0, NM::MaxBodies - 1)]; }
	/** A Royal Rumble binds its CPU slots to the spare controller numbers, so Z + C on one of them takes that wrestler over. */
	int32 GetBoundController(int32 Slot) const { const int32 S = FMath::Clamp(Slot, 0, NM::MaxBodies - 1); return (bRumble || bTag || bThree) ? BoundPad[S] : SlotController[S]; }
	bool IsTagMatch() const { return bTag; }
	/** Wrestlers[0..2] = slots 0..2 (a referee kind's guest referee is Wrestlers[3]). */
	bool IsThreeWayMatch() const { return bThree; }
	bool IsHandicapMatch() const { return bThree && bHandicap; }
	int32 NumMatchWrestlers() const { return bRumble ? RumbleSlots : bTag ? 4 : bThree ? 3 : 2; }
	ANMWrestler* GetGuestRefBody() const;
	/** The human always plays his team's legal man, so a tag swaps the partners' CPU bits. Neither AI is reset. */
	void OnTagSwap(ANMWrestler* In, ANMWrestler* Out);
	class UNMRumble* GetRumble() const { return Rumble; }
	class UNMRunIns* GetRunIns() const { return RunIns; }
	/** Built once before the entrances; empty before that. */
	const FNMMatchCard& GetMatchCard() const { return MatchCard; }
	const UNMStartPositions* GetStartData() const { return StartData; }
	int32 GetRumbleSlots() const { return bRumble ? RumbleSlots : 2; }
	int32 RosterIdOf(const ANMWrestler* W) const;
	void SwapEntrant(int32 Slot, ANMWrestler* New, int32 EntrantIndex);
	bool IsEntrantCameraOn() const;
	void SetEntrantCameraOn(bool bOn);
	bool IsEntrantCameraAllowedByArena() const;
	bool IsHoldingForPreload() const { return bReady && bHoldForPreload; }
	class ANMReferee* GetReferee() const { return Referee; }
	class UNMVictory* GetVictory() const { return Victory; }
	class UNMMatchFX* GetMatchFX() const { return MatchFX; }
	void SetMatchHudShown(bool bShown);
	void SetMatchHudBannersOnly(bool bOn) { bHudBannersOnly = bOn; }
	bool IsMatchHudBannersOnly() const { return bHudBannersOnly; }
	int32 GetSlotHeld(int32 Slot) const { return Slot >= 0 && Slot < NM::MaxBodies ? LastPads[Slot].Held : 0; }
	void ExitMusic();
	/** The Victory Type's own end: the match again (bRematch), or the menus. */
	void LeaveAfterVictory(bool bRematch, bool bScreenShown = true);
	class UNMPauseMenu* GetPauseMenu() const { return PauseMenu; }
	bool IsPausedByMenu() const;
	bool IsReelOpen() const;
	class UNMHighlightReel* GetReel() const { return Reel; }
	bool IsMatchOver() const;
	float GetStartFade() const { return StartFade / 255.f; }
	float GetAreaFade() const;
	static TArray<FNMPadScriptStep> ParseScript(const FString& Script);

	// the debug menu: the choices are kept on UNMGameInstance
	bool IsCpuAIOn() const { return bCpuAIOn; }
	void SetCpuAIOn(bool bOn);
	bool IsMatchMusicOn() const;
	void SetMatchMusicOn(bool bOn);
	int32 GetBgmVolume() const;
	void SetBgmVolume(int32 Level);
	bool HasCpu() const { for (const auto& C : CpuControllers) { if (C) { return true; } } return false; }
	int32 GetCameraType() const;
	void SetCameraType(int32 Index);
	int32 GetInstantFinisher() const;
	void SetInstantFinisher(int32 Who);
	int32 GetDamageState(int32 Slot) const;
	void SetDamageState(int32 Slot, int32 Option);
	bool IsBustOpen(int32 Slot) const;
	void SetBustOpen(int32 Slot, bool bOn);
	int32 GetDefJamBloodState(int32 Slot) const;
	void SetDefJamBloodState(int32 Slot, int32 State);
	static const TArray<float>& DefJamSweatSizes();
	int32 GetDefJamSweatSize() const;
	void SetDefJamSweatSize(int32 Index);
	bool IsDefJamCutsOn() const;
	void SetDefJamCutsOn(bool bOn);
	ANMMatchCamera* GetMatchCamera() const { return MatchCamera; }
	class UNMBackstageMatch* GetBackstage() const { return Backstage; }
	class ANMPropManager* GetPropManager() const { return PropManager; }
	int32 NumWrestlerSlots() const { return Wrestlers.Num(); }
	bool IsDebugFrozen() const { return bDebugFreeze; }
	void SetDebugFrozen(bool bOn);

	UPROPERTY(EditAnywhere, Category = "NM") TSoftObjectPtr<UNMEngineConfig> EngineConfig;
	UPROPERTY(EditAnywhere, Category = "NM") TSoftObjectPtr<UNMRosterData> Roster;
	FNMMatchRules MatchRules;
	/** The HUD layout of each match type: a Blueprint child of the type's UNMHudLayout class. Unset: the port's own class for the type. */
	UPROPERTY(EditAnywhere, Category = "NM|HUD") TMap<FName, TSubclassOf<class UNMHudLayout>> HudLayouts;

private:
	void StepMatch();
	FNMPadFrame NextPad(int32 Player);
	void StepPause(bool bLogicRan);
	void StepMusic();
	void LeaveMatch();
	/** The winner's post-match scene as the scene mode's map options, or "" when there is none. */
	FString WinnerSceneOptions() const;
	void NoteResultForMenus(struct FNMMatchSetup& Setup) const;
	int32 StartFadeDelay = 1;
	double ShaderHoldStart = 0.0;
	double ShaderQuietSince = 0.0;
	int32 ShaderQuietFrames = 0;
	int32 StartFade = 0;
	bool bFromFrontEnd = false;
	FString SpawnedRow[NM::MaxBodies];
	bool bRumble = false;
	int32 RumbleSlots = 4;
	UPROPERTY() TObjectPtr<class UNMRumble> Rumble;
	UPROPERTY() TObjectPtr<class UNMRunIns> RunIns;
	bool bSideBodies = false;
	UPROPERTY() TArray<TObjectPtr<ANMWrestler>> Retired;
	int32 CpuLevel = 2;
	int32 CpuSeed = 0;
	void RebindBodies();
	bool RumbleHolds(int32 Slot) const;
	int32 MenuPad[NM::MaxBodies] = { 1, 0, 0, 0 };
	int32 BoundPad[NM::MaxBodies] = { 1, 2, 3, 4 };
	int32 RumbleTeams[4] = { 0, 0, 0, 0 };
	bool bPauseRight[NM::MaxBodies] = { true, false, false, false };
	/** Every slot's CPU, made with the match: Z + C hands a slot to it or takes it back. */
	UPROPERTY() TObjectPtr<class ANMAIController> RumbleAI[NM::MaxBodies];
	FNMPadFrame RumbleRaw[NM::MaxBodies];
	FNMPadFrame ReadController(int32 Slot);
	void RumbleToggle(int32 Slot);
	int32 VictoryMusic() const;
	bool bTag = false;
	FNMPadFrame ReadPadOf(int32 Controller);
	bool bThree = false;
	bool bHandicap = false;
	bool SlotPads() const { return bTag || bThree; }
	void LogThreeWay() const;
	bool bGuestRef = false;
	bool bRefSignalled = false;
	// StartPlay's steps for each match kind, called in this order; each is in its kind's folder
	void StartGuestReferee(FNMStartContext& Ctx);
	void StartGuestRefereePads();
	void StartBackstage(FNMStartContext& Ctx);
	void StartRumble(FNMStartContext& Ctx);
	void StartTag(FNMStartContext& Ctx);
	void StartThreeWay(FNMStartContext& Ctx);
	void StartTagBodies();
	void StartThreeWayBodies();
	void StartRumbleBodies(FNMStartContext& Ctx);
	void StartGuestRefereeBody(FNMStartContext& Ctx);
	void StartRunIns(FNMStartContext& Ctx);
	void StartLadder();
	void StartCage();
	void StartRumbleReferee(FNMStartContext& Ctx);
	void StartBackstageVenue();
	void LogRumble() const;
	void LogTag() const;
	void LogBackstage() const;
	void LogRunIns() const;
	// Championship (NMMatchGameModeStory.cpp)
	/** -NMStory=<chapter type 0..19>: a direct boot as a chapter's match. Before anything reads the setup. */
	void ApplyStoryProbe(UNMGameInstance* GI, const class UNMRosterData* Table);
	void StartStorySlots(const UNMGameInstance* GI);
	void StartStoryRules(const UNMGameInstance* GI);
	int32 StoryCpuLevel(int32 Level) const;
	/** 1 the entrances, 0 none, -1 the usual rule. */
	int32 StoryEntrances() const;
	void WriteFacts(struct FNMMatchSetup* Setup, bool bDecided);
	bool bStory = false;
	bool bStorySetup = false;
	bool bFactsWritten = false;
	bool bStoryProbe = false;
	bool bSideHuman[NM::MaxBodies] = {};
public:
	void NoteDecisionFacts();
	/** A Championship chapter's belt for that slot's entrance whoever the champion is (Out -1 none). False: the usual rule. */
	bool GetStoryBelt(int32 Slot, int32& Out) const;
	bool IsStoryMatch() const { return bStory; }
	bool IsBodyCpu(const ANMWrestler* W) const { const int32 I = Wrestlers.IndexOfByKey(W); return I != INDEX_NONE && I < NM::MaxBodies && CpuControllers[I] != nullptr; }
	int32 GetRunInGate(int32 Slot) const;
	int32 GetEntrantCpuLevel(int32 EntrantIndex) const;
	bool IsGuestRefMatch() const { return bGuestRef; }
	// Championship's scenes (Scenes/NMStorySceneMode.cpp): ?NMScene=<row> starts no match
	bool IsSceneMode() const { return StoryScene != nullptr; }
	class UNMStoryScenePlayer* GetStorySceneForEvents() const { return StoryScene; }
	const UNMEngineConfig* GetEngineConfigForScenes() const { return Config; }
	const TArray<TObjectPtr<class ANMRingActor>>& GetRingsForScenes() const { return Rings; }
private:
	bool StartSceneMode();
	UPROPERTY() TObjectPtr<class UNMStoryScenePlayer> StoryScene;
public:
	const FString& GetSpawnedRow(int32 I) const { return SpawnedRow[I]; }
	FString RowOf(const ANMWrestler* W) const { const int32 I = Wrestlers.IndexOfByKey(W); return I != INDEX_NONE ? SpawnedRow[I] : FString(); }
private:

	UPROPERTY() TObjectPtr<const UNMEngineConfig> Config;
	UPROPERTY() TArray<TObjectPtr<ANMWrestler>> Wrestlers;
	UPROPERTY() TObjectPtr<ANMMatchCamera> MatchCamera;

	TArray<FNMPadScriptStep> Scripts[NM::MaxBodies];
	int32 ScriptStep[NM::MaxBodies] = {};
	int32 ScriptFrame[NM::MaxBodies] = {};
	int32 ScriptPrevHeld[NM::MaxBodies] = {};
	bool bP2Human = false;
	int32 SlotController[NM::MaxBodies] = { 1, 0, 0, 0 };   // 0 = nobody: a sparring dummy
	/** The slot's CPU, while it has the slot. */
	UPROPERTY() TObjectPtr<class ANMAIController> CpuControllers[NM::MaxBodies];
	float StepCamYaw = 90.f;
	bool bCpuAIOn = true;
	bool bDebugFreeze = false;
	double FreezeAccumulator = 0.0;
	/** Replaces the engine pause, which froze TSR's history and pixelated the picture. Off while the highlight reel plays. */
	void SetWorldStopped(bool bStop);
	int32 StopRequest = INDEX_NONE;
	TArray<TPair<int32, FString>> ProbeCmds;
	TArray<TPair<int32, FString>> PauseCmds;
	int32 PauseFrame = 0;
	bool bLogStates = false;

	double Accumulator = 0.0;
	double MenuAccumulator = 0.0;
	FNMPadFrame LastPads[NM::MaxBodies];
	FNMPadFrame WatchPad;
	bool bWatchPadRead = false;
	UPROPERTY() TObjectPtr<class UNMPauseMenu> PauseMenu;
	UPROPERTY() TObjectPtr<class UNMPauseWidget> PauseWidget;
	int32 MatchFrame = 0;
	int32 MusicId = 0;
	int32 MusicFade = 30;
	FNMMatchCard MatchCard;
	ENMMatchKind StartKind = ENMMatchKind::Single;
	UPROPERTY() TObjectPtr<const UNMStartPositions> StartData;
	int32 MusicDelay = 90;
	int32 MatchMusic = 0;
	int32 RunInMusic = -1;
	int32 RunInHold = -1;
	int32 RunInAsked = -1;
	bool bMusicLatched = false;
	bool bMusicExit = false;
	int32 MusicCostume[4] = { 0, 0, 0, 0 };
	UPROPERTY() TObjectPtr<class UMaterialParameterCollection> CrowdFrames;
	void SetCrowdFrames(int32 Frame);
	/** The level's rings, the match's first ring first. */
	UPROPERTY() TArray<TObjectPtr<class ANMRingActor>> Rings;
	void SetupRings();
	bool bRingDebug = false;
	UPROPERTY() TObjectPtr<class ANMPropManager> PropManager;
	UPROPERTY() TObjectPtr<class UNMBackstageMatch> Backstage;
	friend class UNMBackstageMatch;
	int32 StartVenue = -1;
	bool bDoorsClosed = false;
	UPROPERTY() TObjectPtr<class UNMMatchWidget> HudWidget;
	UPROPERTY() TObjectPtr<class UNMHighlightReel> Reel;
	UPROPERTY() TObjectPtr<class UNMEntrance> Entrance;
	bool bEntranceChecked = false;
	int32 ReelPauseWait = 0;   // the live pose has to reach the bodies before the clock stops again
	void OpenReel();
	void CloseReel();
	UPROPERTY() TObjectPtr<class UNMMatchFX> MatchFX;
	/** Def Jam: Fight for NY's blood and sweat sprays and their stains. */
	UPROPERTY() TObjectPtr<class UNMBloodSweat> BloodSweat;
	UPROPERTY() TObjectPtr<class ANMReferee> Referee;
	UPROPERTY() TObjectPtr<class UNMVictory> Victory;
	bool bPostScreenShown = false;
	bool bHudBannersOnly = false;
	/** loaded with the match, not at the first hit */
	UPROPERTY() TArray<TObjectPtr<UObject>> FXPreload;
	bool bRestartQueued = false;
	bool bReady = false;
	bool bHoldForPreload = false;
};
