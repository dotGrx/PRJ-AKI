// The arena's Victory Type: how a decided match ends (Docs/PRJAKI_Victory.md). Def Jam runs Vendetta's own end of match, its HUD
// stepping on real time at 60 Hz.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Arena/NMArena.h"
#include "Entrance/NMEntrance.h"
#include "Core/NMTypes.h"
#include "NMVictory.generated.h"

class ANMMatchGameMode;
class ANMWrestler;
class UCanvasPanel;
class UImage;
class USoundBase;
class UTexture2D;

enum class ENMDJWord : uint8 { None = 0, KO = 1, Pin = 2, Submit = 3 };

enum class ENMDJPhase : uint8 { None, Tail, Scene, Dim, Results, GameOver, Fade, Done };

UCLASS()
class PRJAKI_API UNMVictory : public UObject, public INMSequenceHost
{
	GENERATED_BODY()

public:
	void Setup(ANMMatchGameMode* InGM, ENMVictoryType InType);
	ENMVictoryType GetType() const { return Type; }

	/** No Mercy's banner and bell give way to Def Jam's own word. */
	static bool HasDefJamWord(int32 Code, bool bLoserFirstBlood);
	static bool IsDefJamFinish(int32 LossFlag) { return LossFlag == 0x8 || LossFlag == 0x20 || LossFlag == 0x40; }
	void OnDecision(int32 Code, int32 Winner, int32 Loser, bool bLoserFirstBlood);
	bool OwnsPostMatch() const { return Type == ENMVictoryType::DefJam && WinnerSlot >= 0; }

	void WinnerStands(ANMWrestler* W);

	void StepMatchUpdate();
	bool HoldsMatch() const;
	void Tick(float RealDelta, float DeltaSeconds);
	/** True when VPW2's mic appeal plays. */
	bool StartMicAppeal();
	bool IsMicAppealRunning() const { return bMicAppeal && Scene && !Scene->IsHolding(); }

	virtual void SequenceEndMatchAudio() override;
	virtual void SequenceLine(int32 Line, int32 Sfx) override;

	ENMDJPhase GetPhase() const { return Phase; }
	ENMDJWord GetWord() const { return Word; }
	int32 GetWordT() const { return WordT; }
	const UNMEntrance* GetScene() const { return Scene; }
	const FString& GetWinnerName() const { return WinnerName; }
	float GetDimAlpha() const { return DimAlpha; }
	float GetFadeAlpha() const { return FadeAlpha; }
	struct FResults
	{
		int32 Score = 0, BonusType = 0, Bonus = 0, TimeBonus = 0, HealthBonus = 0, Total = 0, Cash = 0, Earnings = 0, Rank = 5;
		int32 State = 0, T = 0;
		int32 Badge = 0;
		int32 IconRoster = -1;
		FString Name;
	};
	const FResults& GetResults() const { return Results; }
	bool ShowsResults() const { return ResultsPadSlot >= 0; }
	bool ShowsGameOver() const { return GOPadSlot >= 0; }
	int32 GetGameOverTick() const { return GOTick; }
	int32 GetGameOverState() const { return GOState; }
	int32 GetGameOverCursor() const { return GOCursor; }

private:
	void StartScene();
	void EndScene();
	void StepHudTick();
	void StepResults(int32 Pressed);
	void StepGameOver(int32 Pressed, int32 Repeat);
	void BeginFade();
	void SetSlowMotion(float Scale);
	void PlayMenuSound(const TCHAR* Name);
	int32 ReadPad(int32 Slot, int32& OutRepeat);
	bool IsHumanSlot(int32 Slot) const;
	void RunProbeCmds();

	UPROPERTY() TObjectPtr<ANMMatchGameMode> GM;
	UPROPERTY() TObjectPtr<UNMEntrance> Scene;
	UPROPERTY() TObjectPtr<class UNMVictoryWidget> Widget;
	UPROPERTY() TObjectPtr<const class UNMEntranceAsset> SceneAsset;
	UPROPERTY() TMap<FString, TObjectPtr<USoundBase>> Sounds;
	ENMVictoryType Type = ENMVictoryType::NoMercy;

	ENMDJPhase Phase = ENMDJPhase::None;
	int32 WinnerSlot = -1, LoserSlot = -1, Code = 0;
	bool bWord = false;
	bool bSceneDue = false;
	ENMDJWord Word = ENMDJWord::None;
	int32 WordT = 0;
	int32 PinWordIn = 0;
	int32 SlowHandle = INDEX_NONE, FreezeHandle = INDEX_NONE;
	double HudAcc = 0.0, UpdAcc = 0.0;
	int32 HudTicks = 0, RealUpdates = 0, TailUpdates = 0, DecisionUpdate = 0;
	double DecisionRealTime = 0.0;
	FString WinnerName;
	int32 DimTick = 0;
	float DimAlpha = 0.f;
	FResults Results;
	int32 ResultsPadSlot = -1;
	int32 GOTick = 0, GOState = 0, GOStateT = 0, GOCursor = 0, GOPadSlot = -1;
	bool bRematch = false;
	int32 FadeT = 0;
	float FadeAlpha = 0.f;
	int32 PrevHeld[NM::MaxBodies] = {};
	TArray<TPair<int32, FString>> ProbeCmds;   // -NMVicCmds="<update>:<console command>;..."

	bool bMicAppeal = false;
	int32 Appeal = 0;
};

/** Def Jam's end-of-match HUD, in a 640 x 480 frame shown 4:3. */
UCLASS()
class PRJAKI_API UNMVictoryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;
	TWeakObjectPtr<UNMVictory> Victory;

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UTexture2D* Tex(const TCHAR* Name);
	/** For VPW2 wrestlers' Japanese names. */
	UTexture2D* JapaneseFont();
	void Put(UTexture2D* T, float X0, float Y0, float X1, float Y1, float U0, float V0, float U1, float V1, const FLinearColor& C);
	void PutFill(float X0, float Y0, float X1, float Y1, const FLinearColor& C);
	float MenuText(const FString& S, const TCHAR* Style, float X, float Y, const FLinearColor& C, bool bDraw = true, float SX = 1.f, float SY = 1.f);
	float BannerWidth(const FString& S, float SX) const;
	void BannerText(const FString& S, float X, float TopY, float SX, float SY, const FLinearColor& C);
	void DrawWord(const UNMVictory* V);
	void DrawBanner(const UNMVictory* V);
	void DrawResults(const UNMVictory* V);
	void DrawGameOver(const UNMVictory* V);

	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TArray<TObjectPtr<UImage>> Pool;
	UPROPERTY() TMap<FString, TObjectPtr<UTexture2D>> Cache;
	int32 Used = 0;
	float OffsetX = 0.f, Scale = 1.f;
};
