// What crosses a level load: the front end's selection for the match and how the last match ended.

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/SaveGame.h"
#include "Core/NMTypes.h"
#include "Match/NMMatchFacts.h"
#include "Story/NMStorySave.h"
#include "Core/NMControls.h"
#include "NMGameInstance.generated.h"

UENUM()
enum class ENMFrontEndEntry : uint8
{
	Boot,
	QuitMatch,
	Played,      // the match was decided: the Quit / Rematch screen
	KotrCrowning,   // King of the Ring's crowning scene is on its way
	KotrCrowned,
	PpvScene,       // a Pay Per View scene is on its way
	PpvSceneDone,
};

USTRUCT()
struct FNMRumbleHalf
{
	GENERATED_BODY()
	UPROPERTY() int32 Eliminations = 0;
	UPROPERTY() int32 TimesEliminated = 0;
	UPROPERTY() int32 ByVictim[NM::MaxBodies] = {};
	UPROPERTY() int32 Pins = 0;
	UPROPERTY() int32 Submissions = 0;
	UPROPERTY() int32 KOs = 0;
	UPROPERTY() int32 RingOuts = 0;
	UPROPERTY() int32 RingOutsWhileLost = 0;
};

USTRUCT()
struct FNMRumbleSlotResult
{
	GENERATED_BODY()
	UPROPERTY() FString Row;
	UPROPERTY() int32 WrestlerId = 0;
	UPROPERTY() int32 Costume = 0;
	UPROPERTY() int32 EntrantIndex = 0;
	UPROPERTY() bool bHuman = false;
	UPROPERTY() bool bCpu = false;
	UPROPERTY() FNMRumbleHalf Human;
	UPROPERTY() FNMRumbleHalf Cpu;
	UPROPERTY() int32 LastOutSeconds = -1;
	UPROPERTY() int32 Health = 0;
};

USTRUCT()
struct FNMMatchSetup
{
	GENERATED_BODY()
	/** A front end chose this match; a direct boot uses the -NM* switches. */
	UPROPERTY() bool bActive = false;
	UPROPERTY() FString Row[NM::MaxBodies];            // slot 0 = P1; slots 2 and on: a Royal Rumble's
	UPROPERTY() int32 WrestlerId[NM::MaxBodies] = {};
	UPROPERTY() int32 Costume[NM::MaxBodies] = {};      // Type - 1
	UPROPERTY() int32 Controller[NM::MaxBodies] = { 1, 0, 0, 0 };   // 0 = CPU, n = controller n (slots 4.. are always the CPU's)
	/** Championship: the backstage venue the match starts in; -1 the ring. */
	UPROPERTY() int32 StartVenue = -1;
	/** Rule 0x200000: every area's doors drawn closed, and no area change. */
	UPROPERTY() bool bDoorsClosed = false;
	UPROPERTY() TArray<FString> EntrantRows;
	UPROPERTY() TArray<int32> EntrantCostumes;
	/** How many entrants; the match draws any not in EntrantRows. */
	UPROPERTY() int32 EntrantCount = 4;
	/** Team Battle's team sizes (0 = not a Team Battle). */
	UPROPERTY() int32 TeamSize[4] = { 0, 0, 0, 0 };
	UPROPERTY() int32 RumbleOrder = 0;
	UPROPERTY() bool bRumbleResult = false;
	UPROPERTY() FNMRumbleSlotResult RumbleResult[NM::MaxBodies];
	/** How many RumbleResult rows are real. */
	UPROPERTY() int32 RumbleSlots = 4;
	UPROPERTY() int32 RumbleClockSeconds = 0;
	UPROPERTY() int32 Decision = 0;
	UPROPERTY() int32 Arena = 0;                  // 0..9 NM's menu order, 10 Korakuen Hall, 11 the Face Club
	UPROPERTY() int32 MatchFlags = 0x1000;        // NMMatchType flags: 0x1000 a single, + 0x100000 a ladder match
	UPROPERTY() int32 Belt = -1;                  // -1 none, 0..6 the title at stake
	/** The rule record as the RULES tab left it; false: a direct boot's command-line rules. */
	UPROPERTY() bool bRules = false;
	/** No Mercy's 12 bytes plus the port's Ring Capacity. */
	UPROPERTY() uint8 Rules[13] = { 0, 5, 3, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0 };
	/** The winning slot, -1 nobody; a tag match's first winner. */
	UPROPERTY() int32 Winner = -1;
	/** A tag match's winning team: 0 A, 1 B, -1 none. */
	UPROPERTY() int32 WinnerTeam = -1;
	UPROPERTY() FString RefRow;
	UPROPERTY() int32 RefId = 0;
	UPROPERTY() int32 RefCostume = 0;
	/** Decided by a DQ or a count-out, which keep the title where it is. */
	UPROPERTY() bool bTitleKept = false;
	/** King of the Ring: the bracket record it plays, -1 none. */
	UPROPERTY() int32 KotrMatch = -1;
	UPROPERTY() int32 ResultMinutes = 0;
	UPROPERTY() int32 ResultSeconds = 0;
	/** Pay Per View: the card record it plays, -1 none. */
	UPROPERTY() int32 PpvMatch = -1;
	/** 3 the opening scene, 4 the closing, 0 none. */
	UPROPERTY() int32 PpvScene = 0;
	/** The arena showed its own post-match screen, so the menus skip theirs. */
	UPROPERTY() bool bPostScreenShown = false;

	// Championship: -1 / false / empty = a match the menus start.

	UPROPERTY() int32 StoryChapter = -1;
	UPROPERTY() int32 CpuLevel = -1;
	UPROPERTY() TArray<int32> EntrantCpuLevels;
	/** 1 = the entrances, 0 = straight to the match; -1 = the usual rule. */
	UPROPERTY() int32 Entrances = -1;
	UPROPERTY() FNMBodyCondition StartCondition[4];
	UPROPERTY() int32 BeltCarried[4] = { -1, -1, -1, -1 };
	UPROPERTY() bool bStoryInterference = false;
	/** Every Championship match: slots 2 / 3 are run-ins. */
	UPROPERTY() bool bRunInRule = false;
	/** Each run-in slot's gate: 0x100 | s after s seconds, 0x200 | v in venue v. */
	UPROPERTY() int32 RunInGate[4] = { 0, 0, 0, 0 };
	UPROPERTY() FNMMatchFacts Facts;
};

USTRUCT()
struct FNMPpvRecord
{
	GENERATED_BODY()
	UPROPERTY() int32 Belt = -1;
	UPROPERTY() FString Row[4];
	UPROPERTY() int32 Costume[4] = {};
	UPROPERTY() int32 Kind = 0;
	UPROPERTY() TArray<uint8> Rules;
	UPROPERTY() int32 Minutes = 0;
	UPROPERTY() int32 Seconds = 0;
	UPROPERTY() int32 Result = 0;              // 0 unplayed, else the result code (a Rumble: the winner's Type + 1)
	UPROPERTY() int32 Method = 0;
	UPROPERTY() FString WinnerRow;
};

USTRUCT()
struct FNMPpvSave
{
	GENERATED_BODY()
	UPROPERTY() FString Event;
	UPROPERTY() FString Place;
	UPROPERTY() int32 Arena = -1;
	UPROPERTY() int32 Count = 0;
	UPROPERTY() int32 Spare = 0;
	UPROPERTY() TArray<FNMPpvRecord> Records;
};

USTRUCT()
struct FNMKotrEntrant
{
	GENERATED_BODY()
	UPROPERTY() FString Row;
	UPROPERTY() int32 Costume = 0;
	UPROPERTY() FString PartnerRow;
	UPROPERTY() int32 PartnerCostume = 0;
	UPROPERTY() int32 Pad = 0;            // single kinds: 0 CPU, 1 MAN
};

USTRUCT()
struct FNMKotrRecord
{
	GENERATED_BODY()
	UPROPERTY() int32 A = -1;
	UPROPERTY() int32 B = -1;
	UPROPERTY() int32 Minutes = 0;
	UPROPERTY() int32 Seconds = 0;
	UPROPERTY() int32 Result = 0;
	UPROPERTY() int32 Decision = 0;
};

USTRUCT()
struct FNMKotrSave
{
	GENERATED_BODY()
	UPROPERTY() int32 Kind = 0;           // 1 Single, 2 Tag, 0x10 Cage, 0x41 Ladder: Single, 0x42 Ladder: Tag; 0 none
	UPROPERTY() int32 Belt = -1;
	UPROPERTY() int32 Arena = 0;
	UPROPERTY() int32 Count = 0;
	UPROPERTY() TArray<uint8> Rules;
	UPROPERTY() TArray<FNMKotrEntrant> Entrants;
	UPROPERTY() TArray<FNMKotrRecord> Records;
};

USTRUCT()
struct FNMRemembered
{
	GENERATED_BODY()
	UPROPERTY() int32 PlayerRow = -1;
	UPROPERTY() int32 Belt = -1;
	UPROPERTY() int32 Count = -1;
};

USTRUCT()
struct FNMChampion
{
	GENERATED_BODY()
	UPROPERTY() FString Row;
	UPROPERTY() int32 Costume = 0;
	UPROPERTY() FString PartnerRow;
	UPROPERTY() int32 PartnerCostume = 0;
};

USTRUCT()
struct FNMOptions
{
	GENERATED_BODY()
	UPROPERTY() int32 Difficulty = 1;
	UPROPERTY() int32 Attitude = 0;     // 0 On
	UPROPERTY() int32 Replay = 0;       // 0 On
	UPROPERTY() int32 Camera = 0;
	UPROPERTY() int32 Sound = 0;
	UPROPERTY() int32 Music = 0;
	UPROPERTY() int32 Bgm = 1;
	/** The Royal Rumble's entrant camera. 0 On; an arena's data can turn it off too. */
	UPROPERTY() int32 EntrantCamera = 0;
	/** The player's changes to the controls: the keyboard, then controllers 1 to 4 (NMControls.h). */
	UPROPERTY() TArray<FNMControlLayout> Controls;
};

/** The debug menu's choices; they last for the session. */
USTRUCT()
struct FNMDebugSettings
{
	GENERATED_BODY()
	UPROPERTY() bool bCpuAI = true;
	UPROPERTY() int32 CameraType = 0;
	UPROPERTY() bool bDefJamCuts = false;
	UPROPERTY() bool bMenuOpen = false;
	UPROPERTY() bool bMatchMusic = true;
	UPROPERTY() int32 BgmVolume = 1;
	UPROPERTY() int32 InstantFinisher = 0;    // 0 off, 1 P1, 2 P2, 3 both: permanently in SPECIAL
	UPROPERTY() int32 DamageState[2] = { 0, 0 };   // per slot: 0 none, 1 head, 2 body, 3 arms, 4 legs, 5 legs under 10
	UPROPERTY() int32 BustOpen[2] = { 0, 0 };
	UPROPERTY() int32 DefJamBlood[2] = { 0, 0 };   // per slot: 0 his own health, 1 fresh, 2 hurt, 3 worn
	UPROPERTY() int32 DefJamSweatSize = 0;
	UPROPERTY() bool bSwitchesRead = false;   // -NMCameraType / -NMDebugAI are the first match's start values
};

/** The saved data: "PRJAKISave" and a backup copy written after every good save. Normalize brings an older file up. */
UCLASS()
class PRJAKI_API UNMSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	static constexpr int32 CurrentVersion = 6;
	static constexpr int32 NumChaptersSeenBytes = 49;
	static constexpr int32 MoneyCap = 99999990;
	static constexpr int32 NumRemembered = 24;
	static constexpr int32 NumRuleSets = 14;
	static constexpr int32 NumTitles = 7;
	static constexpr int32 KotrMax = 16;
	static constexpr int32 PpvMax = 15;
	UPROPERTY() int32 Version = CurrentVersion;
	UPROPERTY() FNMOptions Options;
	UPROPERTY() TArray<FNMRemembered> Remembered;
	/** 14 rule sets of 13 bytes, by match kind. */
	UPROPERTY() TArray<uint8> RuleSets;
	/** World Heavyweight, Tag Team, Intercontinental, European, Hardcore, Light Heavyweight, Women's. */
	UPROPERTY() TArray<FNMChampion> Champions;
	/** Bit n: title n can be put at stake. */
	UPROPERTY() int32 TitlesUnlocked = 0;
	UPROPERTY() FNMKotrSave Kotr;
	UPROPERTY() FNMPpvSave Ppv;
	UPROPERTY() FNMStorySave Story;
	/** Version 6: one bit per chapter ever on a won path. */
	UPROPERTY() TArray<uint8> ChaptersSeen;
	UPROPERTY() int32 Money = 0;
	/** Version 6: the wrestler unlock bits. */
	UPROPERTY() int32 WrestlerUnlocks = 0;
	void ClearStory();
	static int32 StoryTitleOf(int32 Chapter);
	bool IsChapterSeen(int32 Chapter) const
	{
		return Chapter > 0 && (Chapter >> 3) < ChaptersSeen.Num() && (ChaptersSeen[Chapter >> 3] >> (Chapter & 7) & 1) != 0;
	}
	bool Normalize();
	void ClearKotr();
	void ClearPpv();
	/** func_800E35E4 */
	int32 TitleBusy(int32 Belt) const
	{
		int32 W = Belt >= 0 && Kotr.Kind != 0 && Kotr.Belt == Belt ? 1 : 0;
		W |= Belt >= 0 && Story.Chapter != 0 && StoryTitleOf(Story.Chapter) == Belt ? 2 : 0;
		for (const FNMPpvRecord& R : Ppv.Records)
		{
			W |= Belt >= 0 && R.Belt == Belt ? 0x10 : 0;
		}
		return W;
	}
};

UCLASS()
class PRJAKI_API UNMGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	static UNMGameInstance* Get(const UObject* WorldContext);

	UPROPERTY() FNMMatchSetup Setup;
	UPROPERTY() ENMFrontEndEntry Entry = ENMFrontEndEntry::Boot;
	UPROPERTY() int32 LastPage = 0;
	UPROPERTY() int32 LastTile = 0;
	UPROPERTY() int32 LastArena = 0;
	UPROPERTY() int32 MainPage = 0;
	UPROPERTY() FNMOptions Options;
	UPROPERTY() FNMDebugSettings Debug;
	/**
	 * Reads the saved data once a session. A hidden run (-unattended) neither reads nor writes it unless -NMSave is given.
	 * bWait false returns false while the worker still has the file.
	 */
	bool LoadSave(bool bWait = true);
	/** Writes the save through a worker, then the backup; bNow writes on this thread. */
	void WriteSave(bool bNow = false);
	bool IsSaveLoaded() const { return bSaveLoaded; }
	bool IsSaveReading() const { return bSaveReading; }
	UNMSaveGame* GetSave();
	FNMRemembered& Remembered(int32 Index) { return GetSave()->Remembered[FMath::Clamp(Index, 0, UNMSaveGame::NumRemembered - 1)]; }
	FNMChampion& Champion(int32 Belt) { return GetSave()->Champions[FMath::Clamp(Belt, 0, UNMSaveGame::NumTitles - 1)]; }
	bool IsTitleUnlocked(int32 Belt) { return Belt >= 0 && Belt < UNMSaveGame::NumTitles && (GetSave()->TitlesUnlocked >> Belt & 1) != 0; }
	/** Any title can be put at stake; false dims the BELT tab and every path skips it. */
	bool AnyTitleUnlocked() { return (GetSave()->TitlesUnlocked & 0x7F) != 0; }
	void GetRuleSet(int32 Slot, uint8* Out);
	void SetRuleSet(int32 Slot, const uint8* In);
	void ApplyOptions();
	UPROPERTY() int32 MatchMusicId = -1;

	/** Streams everything from the front end's boot and keeps it resident; PRESS START waits for IsEverythingLoaded. */
	void PreloadMatch();
	void TickLoad(bool bWaiting);
	bool IsMatchPreloaded() const { return (!MenuAssets.IsValid() || MenuAssets->HasLoadCompleted()) && (!MatchAssets.IsValid() || MatchAssets->HasLoadCompleted()); }
	/** Latched once the asset and shader counts have stayed at zero for a moment, so PRESS START can't be withdrawn. */
	bool IsEverythingLoaded() const { return !MenuAssets.IsValid() || bBootLoaded; }
	int32 PipelinesRemaining() const;
	int32 ShadersRemaining() const;
	bool bRematchNext = false;
	bool bSaveLoaded = false;
	float GetLoadProgress() const;
	struct FLoadStatus
	{
		bool bShaders = false;
		int32 Done = 0;
		int32 Total = 0;
	};
	FLoadStatus GetLoadStatus() const;
	virtual void Init() override;
	virtual void Shutdown() override;
	/** -NMLogLoad: a line every half second from either game mode's tick, for measuring a load. */
	void LogLoadTick(const TCHAR* Where, float DeltaSeconds);

private:
	void SetLoadBudget(float Milliseconds);
	void BeginReadSave();
	void OnSaveRead(const FString& Slot, const int32 UserIndex, USaveGame* Loaded);
	void OnSaveWritten(const FString& Slot, const int32 UserIndex, bool bOk);
	void AdoptSave(UNMSaveGame* Loaded, const TCHAR* From);
	UPROPERTY() TObjectPtr<UNMSaveGame> Save;
	UPROPERTY() TObjectPtr<UNMSaveGame> ReadSave;
	bool bSaveReading = false;
	bool bSaveReadDone = false;
	bool bSaveWriting = false;
	bool bSaveDirty = false;                          // WriteSave was asked again meanwhile: once more when it returns
	bool bBackupNext = false;                         // the write in flight is the first slot's: the backup follows it
	FStreamableManager Streamable;
	TSharedPtr<FStreamableHandle> MenuAssets;
	TSharedPtr<FStreamableHandle> MatchAssets;
	int32 MenuCount = 0;
	int32 MatchCount = 0;
	double LoadStart = 0.0;
	bool bBootLoaded = false;
	double QuietSince = 0.0;
	int32 QuietFrames = 0;
	float DefaultBudget = -1.f;
	float Budget = -1.f;
	mutable int32 MostCompiling = 0;
	mutable float ShownProgress = 0.f;
};
