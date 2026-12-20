// The match official (Docs/NM_Referee.md). No Mercy's normal match has no referee character: the official is the match loop plus the
// HUD. The game mode steps it at 30 Hz around the wrestlers' update (PreStep before, PostStep after).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "Match/NMMatchRules.h"
#include "Core/NMTypes.h"
#include "Match/NMMatchEvents.h"
#include "Match/NMMatchData.h"
#include "NMReferee.generated.h"

class ANMWrestler;
class UNMMatchFX;
class UNMInstantReplay;
enum class ENMVictoryType : uint8;

UENUM(BlueprintType)
enum class ENMMatchPhase : uint8
{
	Setup,
	Intro,
	Fight,
	Decided,
	PostMatch,
	Exit,
};

/** One sprite of the official HUD in the 480 x 240 HUD framebuffer (top-left + drawn size, straight-alpha tint). */
USTRUCT(BlueprintType)
struct FNMHudSprite
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "NM") FName Texture;
	UPROPERTY(BlueprintReadOnly, Category = "NM") FVector2D TopLeft = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "NM") FVector2D Size = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "NM") FLinearColor Color = FLinearColor::White;   // sRGB 0..1 + alpha
	UPROPERTY(BlueprintReadOnly, Category = "NM") bool bVisible = false;
	UPROPERTY() TObjectPtr<class UTexture2D> Direct;
	UPROPERTY() float Anchor = 0.5f;                   // which screen edge it moves with on a wider screen
};

namespace NMHudSlot
{
	constexpr int32 Referee = 0, PinGlow = 1, PinWhite = 2, CountGlowTens = 3, CountWhiteTens = 4, CountGlowOnes = 5, CountWhiteOnes = 6,
		Banner0 = 7, RvFightA = 11, RvFightB = 12, RvSmallText = 13, RvSmallGlow = 14, RvDecision = 15, Num = 16;
}

UCLASS()
class PRJAKI_API ANMReferee : public AInfo
{
	GENERATED_BODY()

public:
	ANMReferee();

	void Setup(const FNMMatchRules& InRules, ANMWrestler* W0, ANMWrestler* W1, UNMMatchFX* InFX, bool bSkipIntro);
	void PreStep();
	void PostStep();

	const FNMMatchRules& GetRules() const { return Rules; }
	uint32 GetRuleWord() const { return RuleWord; }
	bool HasRule(uint32 Bits) const { return (RuleWord & Bits) != 0; }
	ENMMatchPhase GetPhase() const { return Phase; }
	bool IsFighting() const { return Phase == ENMMatchPhase::Fight; }
	bool IsMatchOver() const { return bMatchOver; }
	bool InputsLocked() const { return Phase == ENMMatchPhase::Intro || bMatchOver || bAreaLock; }
	void BeginAreaArrival();
	bool IsAreaArrival() const { return bAreaArrival; }
	int32 GetArrivalTimer() const { return bAreaArrival ? IntroTimer : -1; }
	void SetAreaLock(bool bOn) { bAreaLock = bOn; }
	bool IsAreaLocked() const { return bAreaLock || bAreaArrival; }
	bool IsAreaTransit() const { return bAreaLock; }
	bool NoCount() const;
	int32 GetClockMinutes() const { return Clock[0]; }
	int32 GetClockSeconds() const { return Clock[1]; }
	int32 GetClockTicks() const { return Clock[2]; }
	int32 GetElapsedSeconds() const { return Clock[0] * 60 + Clock[1]; }
	void GetShownClock(int32& OutMinutes, int32& OutSeconds) const;
	bool IsIronMan() const { return (RuleWord & NMRule::IronMan) != 0; }
	int32 GetFalls(int32 Slot) const { return Slot >= 0 && Slot < NM::MaxBodies ? Falls[Slot] : 0; }
	void CreditFall(class ANMWrestler* Victim, int32 Slot);
	bool IsClockShown() const { return Phase >= ENMMatchPhase::Fight; }
	int32 GetPinnedIndex() const { return PinnedIndex; }
	int32 GetPinCount(int32 I) const { return I >= 0 && I < 4 ? PinTimer[I][1] : 0; }
	int32 GetPinTicks(int32 I) const { return I >= 0 && I < 4 ? PinTimer[I][2] : 0; }
	bool IsCountOutOn() const { return (CountFlags & 1) != 0; }
	bool IsCountOutCounting() const { return (CountFlags & 2) != 0; }
	int32 GetCountOutRemaining() const { return CountRemaining; }
	int32 GetCountOutShown() const { return CountShown; }
	int32 GetDecision() const { return Decision; }
	int32 GetWinnerIndex() const { return WinnerIndex; }
	int32 GetLoserIndex() const { return LoserIndex; }
	int32 GetFocusIndex() const { return FocusIndex; }
	bool IsWinnerCameraOn() const { return bWinnerCamera; }
	void SetWinnerCamera(bool bOn) { bWinnerCamera = bOn; }
	int32 GetCameraWord() const { return CameraWord; }
	bool IsHudLocked() const { return bHudLocked; }
	bool IsIntroLocked() const { return bIntroLocked; }
	bool IsReplayPlaying() const;
	bool IsReplayArmed() const;
	void StartReplay();
	void StopReplayRecording();
	void UpdateReplayPresentation(float Alpha, float DeltaSeconds);
	bool IsReplayPromptShown() const;
	UNMInstantReplay* GetReplay() const { return Replay; }
	void AddReplayBody(ANMWrestler* W2);
	void AddWrestler(ANMWrestler* In);
	void ReplaceWrestler(int32 Slot, ANMWrestler* In);
	void SetRumble(class UNMRumble* In);
	int32 GetNumWrestlers() const { return NumW; }
	void PlaySystemSfx(int32 Sfx) { PlaySfx(Sfx); }
	int32 GetMargin() const { return Margin; }
	int32 GetInterferencePending() const { return InterferencePending; }
	void AddInterference(int32 Bits) { InterferencePending |= Bits; }
	void ClearInterference(int32 Bits) { InterferencePending &= ~Bits; }
	void SetRunIns(class UNMRunIns* In) { RunIns = In; }
	FString ClockText() const { return FString::Printf(TEXT("%d:%02d"), Clock[0], Clock[1]); }

	void HudRopeBreak();
	void RingBell(int32 Finish = 0);
	ENMVictoryType GetVictoryType() const { return VictoryType; }
	void WinnerStands(ANMWrestler* W);
	void StepHudOnly() { StepHud(); }
	bool IsGuestRefMatch() const { return Rules.IsGuestReferee(); }
	void GuestPinCount(ANMWrestler* Pinned, int32 N);
	void GuestCountTwo(ANMWrestler* Pinned);
	void GuestCountOut();

	const FNMHudSprite& GetHudSprite(int32 Slot) const { return Hud[FMath::Clamp(Slot, 0, NMHudSlot::Num - 1)]; }
	bool AreSpiritBoxesShown() const { return bSpiritBoxes; }
	float GetWhiteFade() const { return WhiteFade / 255.f; }
	const FString& GetRevengeResultText() const { return RvResultText; }
	float GetRevengeResultTop() const { return RvResultTop; }
	bool IsRevengeResultShown() const { return !RvResultText.IsEmpty() && !IsReplayPlaying(); }
	bool CanPause() const { return bSpiritBoxes && !bHudLocked && !bExit && !bQuitFade; }
	void QuitMatch();
	void BeginQuitFade() { bQuitFade = true; }
	bool IsQuitFading() const { return bQuitFade; }
	bool GetReplayOption() const { return Rules.bReplay; }
	void SetReplayOption(bool bOn) { Rules.bReplay = bOn; }

	static ANMReferee* Get(const UObject* WorldContext);
	/** The condition each slot carries between matches. Process-wide like NM's RDRAM. */
	struct FSlotSave { uint8 B[8] = { 0xFF, 50, 50, 50, 50, 50, 0, 0 }; };
	static FSlotSave& SlotSave(int32 Slot);
	static void ResetSlotSaves();
	void SetCpuSlot(int32 I, bool bCpu);
	void SetRawPressed(int32 Mask) { RawPressed = Mask; }

private:
	void StepPins();
	bool StepClock();
	bool StepCountOut();
	void CountOutReset();
	void CountOutCount();
	bool CheckLossFlag(int32 Flag);
	bool CheckLossFlagRumble(int32 Flag);
	void RecordElimination(int32 Credit, int32 Loser, int32 Code);
	bool DecideCountOut();
	bool DecideTimeUp();
	int32 TeamLegal(int32 Team) const;
	int32 TagCredit(int32 LostIndex) const;
	int32 LossCredit(int32 LostIndex) const;
	void RecordDecision(int32 Winner, int32 Loser, int32 Code);
	void RecordDecisionSets(int32 WinMask, int32 LoseMask, int32 Code);
	bool DecideCountOutThree();
	void ResetPinTrack(int32 I);
	static bool TickTimer(int32 T[3], int32 Rate);

	void StepHud();
	void HudPinCount(int32 N);
	void HudPinClear();
	void HudCountOut(int32 N);
	void HudCountOutReset();
	bool StartBanner(const struct FNMBannerScript& Script, bool bIsWmFight = false);
public:
	void YouGotIt();
private:
	void RunBanner();
	void PlaySfx(int32 Sfx, int32 EffectsBase = 0);

	ANMWrestler* W(int32 I) const { return Wrestlers[I]; }

	UPROPERTY() TObjectPtr<ANMWrestler> Wrestlers[NM::MaxBodies];
	int32 NumW = 2;
	UPROPERTY() TObjectPtr<class UNMRumble> Rumble;
	UPROPERTY() TObjectPtr<UNMMatchFX> FX;
	void SoundEvent(ENMMatchEvent Type, ANMWrestler* Who, int32 Value);
	UPROPERTY() TObjectPtr<UNMInstantReplay> Replay;
	int32 CameraWord = 0;
	int32 HudFrame = 0;
	bool bAnimSounds = true;
	FNMMatchRules Rules;
	uint32 RuleWord = 0;
	int32 CountLimit = 0;
	int32 TimeLimit = 0;

	ENMMatchPhase Phase = ENMMatchPhase::Setup;
	int32 IntroTimer = 30;
	int32 PostTimer = 0;
	bool bMatchOver = false;
	bool bWinnerCamera = false;
	bool bExit = false;
	bool bQuitFade = false;
	int32 Clock[3] = { 0, 0, 0 };
	int32 Falls[NM::MaxBodies] = {};
	int32 PinnedIndex = -1;
	int32 PinShown = 0;
	int32 PinTimer[NM::MaxBodies][3] = {};
	int32 CountFlags = 0;
	int32 CountRemaining = 0;
	int32 CountShown = 0;
	int32 CountTimer[3] = { 0, 0, 0 };
	int32 Decision = 0;
	int32 WinnerIndex = -1, LoserIndex = -1, FocusIndex = -1;
	int32 Margin = 0;
	int32 InterferencePending = 0;
	UPROPERTY() TObjectPtr<class UNMRunIns> RunIns;
	bool bInterferenceLatch = false;
	bool bAreaArrival = false;
	bool bAreaLock = false;

	FNMHudSprite Hud[NMHudSlot::Num];

	void RefereePlay(int32 Anim);
	void RefereeStop();
	void StepRefereeHolds();
	void StepReferee(bool bHide);
	bool bRefereeSprite = false;
	bool bVPW2Digit = false;
	bool bRvReferee = false;
	bool bRvCount = false;
	int32 RvFightT = -1;
	int32 RvPending = -1, RvDelay = 0;
	int32 RvBanner = -1, RvBannerT = 0;
	int32 RvSmall = -1, RvSmallT = 0;
	FString RvResultText;
	float RvResultTop = 140.f;
	void StartRevengeSmall(int32 Which);
	void StepRevengeBanners();
	void BuildRevengeResult();
	bool bWmReferee = false;
	bool bWmCount = false;
	bool bWmFightBanner = false;
	int32 RefAnimSet = 0;
	UPROPERTY() TObjectPtr<const class UNMArenaData> Arena;
	ENMVictoryType VictoryType = ENMVictoryType(0);
	int32 RefAnim = 0, RefIndex = 0, RefTimer = 0, RefX = 0, RefFrame = 0;
	bool bRefHold[NM::MaxBodies] = {};
	bool bHudLocked = false;
	bool bIntroLocked = true;
	bool bSpiritBoxes = false;
	int32 PinDigit = 0, PinT = 0;
	int32 CountDigit = 0, CountT = -1;
	bool bCountFrozen = false;
	int32 ResultIndex = -1, ResultDelay = 0;
	bool bFightBannerSeen = false;
	struct FBannerChannel
	{
		FName Texture;
		FLinearColor Tint = FLinearColor::White;
		float X = 240.f, Y = 120.f, A = 0.f, SX = 2.f, SY = 1.5f;
		float TX = 240.f, TY = 120.f, TA = 0.f;
		int32 T = 0;
		bool bHasSprite = false;
	};
	FBannerChannel Banner[4];
	FNMBannerScript ActiveScript;
	bool bScriptOn = false;
	bool bScriptIsWmFight = false;
	int32 ScriptPC = 0;
	float WhiteFade = 0.f;
	bool bCpuSlot[NM::MaxBodies] = {};
	int32 RawPressed = 0;
};
