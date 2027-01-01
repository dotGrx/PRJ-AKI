// The front end: NM's menu overlay screens 1:1 (Docs/NM_FrontEnd.md). Logic at NM's fixed 30 Hz; drawn in the ROM's 480 x 240 layout.
// Dev switches: -NMFEPad1="<script>" / -NMFEPad2 drive a pad at 30 Hz, -NMFEAfter1 / -NMFEAfter2 the same after a match,
// -NMP2Pad / -NMNoP2Pad force the second-controller test, -NMFELog logs every update.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameModeBase.h"
#include "Blueprint/UserWidget.h"
#include "Components/Widget.h"
#include "Core/NMTypes.h"
#include "Core/NMGames.h"
#include "Core/NMControls.h"
#include "Core/NMGraphics.h"
#include "Arena/NMArena.h"
#include "Match/NMMatchGameMode.h"
#include "Core/NMData.h"
#include "Entrance/NMRevengeStage.h"
#include "NMFrontEnd.generated.h"

class UAnimMontage;
class UAudioComponent;
class UCameraComponent;
class UCanvasPanel;
class UImage;
class UNMAnimInstance;
class USkeletalMeshComponent;
class UTexture2D;

/** One menu wrestler: the model, its anim and its place in NM's menu space. */
UCLASS()
class PRJAKI_API ANMFrontEndModel : public AActor
{
	GENERATED_BODY()

public:
	ANMFrontEndModel();
	void SetWrestler(const FString& RosterRow, int32 Costume);
	void ClearWrestler();
	void Play(FName Anim, bool bLoop);
	void HoldPose() { bHoldPose = true; Frame = 0.f; }
	void Place(const FVector& NMPos, float Rot12, float CameraY, bool bNMDepth = true);
	bool Step();
	void SetStepFrames(float InFrames) { StepFrames = InFrames; }
	void Present(float Alpha, float DeltaSeconds);
	const FString& GetRow() const { return Row; }
	bool HasWrestler() const { return !Row.IsEmpty(); }
	bool IsShownThisFrame() const;
	UAnimMontage* FindAnim(FName Anim);
	const FNMWrestlerRow* GetRowData() const { return RowData.IsSet() ? &RowData.GetValue() : nullptr; }
	int32 GetShownCostume() const { return ShownCostume; }
	const UNMWrestlerData* GetWrestlerData() const { return WrestlerData; }

private:
	void FireHandEvents();

	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UNMHandParts> HandParts;
	UPROPERTY() TObjectPtr<UNMAnimInstance> Inst;
	UPROPERTY() TObjectPtr<UAnimMontage> Seq;
	UPROPERTY() TMap<FName, TObjectPtr<UAnimMontage>> Anims;
	TOptional<FNMWrestlerRow> RowData;
	int32 ShownCostume = -1;
	int32 ShowWait = 0;
	UPROPERTY() TObjectPtr<const UNMWrestlerData> WrestlerData;
	FString Row;
	float Frame = 0.f;
	float StepFrames = 1.f;
	int32 NumFrames = 1;
	bool bLoopAnim = true;
	bool bHoldPose = false;
};

UENUM()
enum class ENMFEScreen : uint8
{
	Select,
	Matchup,
	PostMatch,
	Title,
	Main,
	Arena,
	Options,
	Match,
	Player,
	Rules,
	Belt,
	Number,
	Teams,
	Result,
	Bracket,
	Card,
	Keyboard,
	StoryList,
	Story,
};

struct FNMStoryUi
{
	struct FElement { int32 X = 0, Y = 0, TargetX = 0, TargetY = 0, Flags = 0, State = 0; };
	static constexpr int32 NumElements = 13;
	FElement El[NumElements];
	int32 Layout = -1;
	int32 StageCount[10] = {};
	int32 MaxCount = 0;
	int32 Stages = 0;
	int32 ScrollX = 0, ScrollY = 0;
	int32 WantX = 0, WantY = 0;
	int32 SpeedX = 0, SpeedY = 0;
	int32 Cursor = 0;
	int32 LastState = -1;
	int32 ListCursor = 0;
	bool bRowDim[8] = {};
	bool bRowHidden[8] = {};
	int32 MenuState = 0;
	int32 MenuStep = 0;
};

struct FNMPpvState
{
	struct FRecord
	{
		int32 Belt = -1;
		int32 Ids[4] = { 0, 0, 0, 0 };
		int32 Types[4] = { 0, 0, 0, 0 };
		int32 Kind = 0;
		uint8 Rules[12] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
		int32 Minutes = 0, Seconds = 0;
		int32 Result = 0;
		int32 Method = 0;
		int32 WinnerId = 0;
	};
	static constexpr int32 Max = 15;
	FString Event, Place;
	int32 Arena = -1;
	int32 Count = 0;
	int32 Spare = 0;
	FRecord Rec[Max];
	bool Defined[Max] = {};
	int32 State = 0;
	int32 Shown = 0;
	int32 Playing = 0;
	int32 Cursor = 0;
	int32 Buttons = 0x104;
	int32 PanelMatch = -1;
	bool bPanelBlocked = false;
	int32 Busy = 0;
};

struct FNMPpvKeyboard
{
	int32 Entry = 0x510D;
	FString Buffer;
	int32 Caret = 0;
	int32 Col = 15, Row = 5;
	int32 Highlight = 5;
	bool bDecisionOff = true;
	int32 Pulse = 0;
};

struct FNMKotrState
{
	struct FRecord
	{
		int32 A = -1, B = -1;
		int32 Minutes = 0, Seconds = 0;
		int32 Result = 0;
		int32 Decision = 0;
	};
	static constexpr int32 Max = 16;
	FRecord Rec[Max];
	int32 Ids[Max] = {}, Costumes[Max] = {}, Pads[Max] = {};
	int32 Ids2[Max] = {}, Costumes2[Max] = {};
	int32 Tag[Max] = {};
	int32 Kind = 1;
	int32 Count = 16;
	int32 Left = 16, Right = 0;
	int32 Belt = -1;
	int32 Arena = 0;
	int32 Phase = 0;
	int32 Move = 0, MoveSpeed = 0;
	int32 Current = -1;
	int32 HiA = -1, HiB = -1;
	int32 Scroll = 360, ScrollVel = 0;
	int32 Page = 0;
	int32 Pending = 0;
	int32 Cursor = 20;
	int32 Buttons = 0x83;
	bool bTreeHidden = true;
	bool bPlatesShown = true;
	int32 Lift = -1, Lift2 = -1;
	int32 SwapCount = 0;
	FVector2D SwapFrom = FVector2D::ZeroVector, SwapTo = FVector2D::ZeroVector;
	int32 MoverEntrant = -1;
	FVector2D MoverPos = FVector2D::ZeroVector;
	int32 BannerAlpha = 0, BannerStored = 0;
	bool bResume = false;
};

/** The transition states this flow uses. */
UENUM()
enum class ENMFEFade : uint8
{
	None,
	ToScreen,
	EnterModels,
	ToMatch,
	ToScreenQuick,
	FromBlackQuick,
};

UCLASS()
class PRJAKI_API ANMFrontEndGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	/** The matchup screen's layout per match type. */
	UPROPERTY(EditAnywhere, Category = "NM|Matchup") TMap<FName, TSubclassOf<class UNMMatchupLayout>> MatchupLayouts;

	ANMFrontEndGameMode();
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	ENMFEScreen GetScreen() const { return Screen; }
	int32 GetFade() const { return Fade; }                 // < 0 black alpha, > 0 white alpha
	int32 GetCurSlot() const { return CurSlot; }
	static constexpr int32 MaxSlots = 40;
	int32 GetSlotId(int32 I) const { return SlotId[FMath::Clamp(I, 0, MaxSlots - 1)]; }
	int32 GetSlotCostume(int32 I) const { return SlotCostume[FMath::Clamp(I, 0, MaxSlots - 1)]; }
	int32 GetSlotController(int32 I) const { return Controller[FMath::Clamp(I, 0, MaxSlots - 1)]; }
	int32 GetPage() const { return Page; }
	int32 GetOldPage() const { return OldPage; }
	int32 GetTile() const { return Tile; }
	int32 GetCostume() const { return Costume; }
	int32 GetSlide() const { return Slide; }
	int32 GetPanelAlpha() const { return PanelAlpha; }
	int32 GetSweep() const { return Sweep; }
	int32 GetPulse() const { return Pulse; }
	int32 GetPostCursor() const { return PostCursor; }
	bool IsVpwLayout() const { return Screen == ENMFEScreen::Select && IsVpwPage(Page); }
	static bool IsVpwPage(int32 P) { return P >= VpwPage() && P < VpwPage() + VpwPageCount(); }
	static int32 VpwPageCount();
	bool IsRevengeLayout() const { return Screen == ENMFEScreen::Select && IsRevengePage(Page); }
	static bool IsRevengePage(int32 P) { return RevengePageCount() > 0 && P >= RevengePage() && P < RevengePage() + RevengePageCount(); }
	static int32 RevengePage();
	static int32 RevengePageCount();
	static FString RevengeBanner(int32 P);
	bool IsWm2kLayout() const { return Screen == ENMFEScreen::Select && IsWm2kPage(Page); }
	static bool IsWm2kPage(int32 P) { return Wm2kPageCount() > 0 && P >= Wm2kPage() && P < Wm2kPage() + Wm2kPageCount(); }
	static int32 Wm2kPage();
	static int32 Wm2kPageCount();
	static FString Wm2kBanner(int32 P);
	int32 GetWmFly() const { return WmFly; }
	static constexpr int32 WmFlyUpdates = 14;
	int32 GetWmZoom() const { return VpwZoom; }
	int32 GetScreenAge() const { return UpdateCount - ScreenAt; }
	bool IsFadingToMatch() const { return FadeState == ENMFEFade::ToMatch; }
	int32 GetFadeTimer() const { return FadeTimer; }
	struct FSelectLayout
	{
		ENMGame Game;
		int32 First;
		int32 Count;
	};
	static TConstArrayView<FSelectLayout> SelectLayouts();
	static ENMGame GameOfPage(int32 P);
	static int32 LayoutOfPage(int32 P) { return int32(GameOfPage(P)); }
	static int32 GroupEntries();
	static int32 GroupEntryPage(int32 Entry);
	static int32 GroupEntryOf(int32 P);
	static ENMGame GroupEntryGame(int32 Entry);
	int32 GetRvSlide() const { return RvSlide; }
	int32 GetRvSlideDir() const { return RvSlideDir; }
	int32 GetFocusTimer() const { return FocusTimer; }
	int32 GetRvFocusTicks() const { return RvTicks(FocusTimer); }
	int32 GetRvUpdates() const { return RvUpdates(); }
	static constexpr int32 RvSlideUpdates = 15;
	bool IsGroupList() const { return bGroupList; }
	int32 GetGroupCursor() const { return GroupCursor; }
	int32 GetGroupOpen() const { return GroupOpen; }
	int32 GetUpdateCount() const { return UpdateCount; }
	int32 GetMainPage() const { return MainPage; }
	int32 GetMainCursor() const { return MainCursor[MainPage]; }
	int32 GetArenaRow() const { return ArenaRow; }
	int32 GetArenaCategory() const { return ArenaCategory; }
	static constexpr int32 ArenaCategories = NMArena::NumCategories;
	ENMGame GetArenaGame() const { return NMArena::GameOfCategory(ArenaCategory); }
	bool IsArenaVpw() const { return Screen == ENMFEScreen::Arena && GetArenaGame() == ENMGame::VPW2; }
	bool IsArenaRevenge() const { return Screen == ENMFEScreen::Arena && GetArenaGame() == ENMGame::Revenge; }
	bool IsArenaWm2k() const { return Screen == ENMFEScreen::Arena && GetArenaGame() == ENMGame::WM2000; }
	int32 GetArenaRowAge() const { return UpdateCount - ArenaRowAt; }
	int32 GetArenaRowTimer() const { return RvTicks(UpdateCount - ArenaRowAt); }
	bool IsVpwCard() const;
	bool IsRevengeCard() const;
	bool IsWm2kCard() const;
	bool IsWm2kView() const { return IsWm2kLayout() || IsWm2kCard(); }
	static bool Wm2kCardModel(int32 I, int32 N, FVector& Pos, float& Rot, FName& Clip);
	static FName Wm2kSelectClip(int32 Id, int32 Which);
	int32 Wm2kArenaRow() const;
	int32 RevengeStageRow() const;
	static bool IsTab(ENMFEScreen S)
	{
		return S == ENMFEScreen::Match || S == ENMFEScreen::Player || S == ENMFEScreen::Arena || S == ENMFEScreen::Rules || S == ENMFEScreen::Belt || S == ENMFEScreen::Number;
	}
	int32 GetMenuMode() const
	{
		return (MenuMatchFlags & 0x20000000) ? 2 : (MenuMatchFlags & 0x10000000) ? 3 : (MenuMatchFlags & 0x40000000) ? 8 : KindModeOfFlags(MenuMatchFlags);
	}
	int32 KindMode() const { return (MenuMatchFlags & 0x60000000) ? KindModeOfFlags(MenuMatchFlags) : GetMenuMode(); }
	static int32 KindModeOfFlags(int32 F) { return (F & 0x4000) ? 1 : (F & 0x80000) ? 4 : (F & 0x100000) ? 5 : (F & 0x8000000) ? 6 : 0; }
	bool IsTagKind() const { return (MenuMatchFlags & 0x2000) != 0; }
	bool IsTripleKind() const { return (MenuMatchFlags & 0x8000) != 0; }
	bool IsHandicapKind() const { return (MenuMatchFlags & 0x20000) != 0; }
	bool IsThreeWayKind() const { return (MenuMatchFlags & 0x28000) != 0; }
	/** The steel cage kind. NM's own bit 0x10000 is Team Battle's; the port keeps that in 0x4000000, so 0x10000 here is only the cage. */
	bool IsCageKind() const { return (MenuMatchFlags & 0x10000) != 0; }
	bool IsRefKind() const { return KindMode() == 4; }
	int32 MatchWrestlers() const { return IsTagKind() ? 4 : IsThreeWayKind() ? 3 : 2; }
	int32 SelectSlotOfMatch(int32 M) const { return IsRefKind() ? (M + 1) % NumSlots() : M; }
	int32 NumSlots() const
	{
		return GetMenuMode() == 8 && StorySelectSlots > 0 ? StorySelectSlots
			: KindMode() == 1 ? RumbleSlots : KindMode() == 4 ? (IsThreeWayKind() ? 4 : 3) : GetMenuMode() == 3 && KotrSelectSlots > 0 ? KotrSelectSlots
			: IsTagKind() ? 4 : IsThreeWayKind() ? 3 : 2;
	}
	int32 PlayerRowTiles(int32 Row, const TCHAR* Out[7]) const;
	int32 GetRumbleOrder() const { return GetMenuMode() == 2 ? 0 : FMath::Clamp(SessMatch, 0, 2); }
	int32 GetRumbleCount() const { return RumbleCount; }
	int32 GetNumberShown() const { return NumShown; }
	int32 GetNumberTurnTo() const { return NumTurnTo; }
	int32 GetNumberTurn() const { return NumTurnPos; }
	int32 GetTeamSize(int32 T) const { return TeamSize[T & 3]; }
	bool IsTeamBattle() const { return KindMode() == 1 && TeamSize[0] != 0; }
	int32 TeamOfSlot(int32 Slot) const;
	int32 StarterSlot(int32 M) const;
	int32 RingCapacity() const;
	int32 StarterCount() const;
	int32 ResultSlots() const;
	int32 ResultRowCount() const { return ResultSlots() + 6; }
	int32 GetEntrantId(int32 I) const { return EntrantIds.IsValidIndex(I) ? EntrantIds[I] : 0; }
	int32 GetEntrantType(int32 I) const { return EntrantTypes.IsValidIndex(I) ? EntrantTypes[I] : 0; }
	int32 NumEntrants() const { return EntrantIds.Num(); }
	int32 GetTeamCursor() const { return TeamCursor; }
	bool IsTeamView() const { return bTeamView; }
	int32 GetTeamEdit(int32 T) const { return TeamEdit[T & 3]; }
	int32 GetTeamRest() const { return TeamRest; }
	int32 GetResultRows() const { return ResultRows; }
	bool AreResultButtonsUp() const { return ResultRows >= ResultRowCount(); }
	int32 GetResultCursor() const { return ResultCursor; }
	int32 GetResultWinner() const { return ResultWinner; }
	int32 ChampionSlot() const { return KindMode() == 1 || GetMenuMode() == 3 ? 0 : IsTagKind() ? 2 : NumSlots() - 1; }
	int32 GetSeatedPartner() const { return SeatedPartner; }
	int32 SlotLabelPad(int32 Slot) const
	{
		const int32 Pad = GetSlotController(Slot);
		return KindMode() != 1 && (Slot & 1) && Slot < 4 && Pad == GetSlotController(Slot - 1) ? 0 : Pad;
	}
	const FNMKotrState& GetKotr() const { return Kr; }
	static bool KotrSlots(int32 N, int32 Match, FIntPoint& A, FIntPoint& B, FIntPoint& W);
	static void KotrHalves(int32 N, int32& OutLeft, int32& OutRight) { OutLeft = N <= 8 ? N : N / 2 + (N & 1); OutRight = N <= 8 ? 0 : N / 2; }
	int32 KotrItemEntrant(int32 Item) const;
	int32 KotrEntrantItem(int32 E) const { return E < Kr.Left ? E + 1 : E - Kr.Left + 9; }
	FVector2D KotrItemPos(int32 Item) const;
	int32 KotrLastPage() const { return Kr.Count < 5 ? 1 : Kr.Count < 9 ? 2 : Kr.Count == 9 ? 5 : 6; }
	int32 KotrButton(int32 Index) const;
	bool KotrButtonsBlocked() const { return Kr.Lift >= 0; }
	FString KotrMatchupLine(int32& OutLogoX) const;
	bool IsKotrOptions() const { return bKotrOptions; }
	int32 GetKotrOptionsButton() const { return KotrOptionsCursor; }
	bool AreRulesLocked() const { return bRulesLocked; }
	int32 GetPostDecision() const { return PostDecision; }
	int32 GetPostMinutes() const { return PostMinutes; }
	int32 GetPostSeconds() const { return PostSeconds; }
	int32 GetPostBannerAlpha() const { return PostBannerAlpha; }
	int32 GetPostTagResult() const { return (PostDecision & 0x200) || PostWinnerTeam == 0 ? 1 : (PostDecision & 0x100) || PostWinnerTeam == 1 ? 2 : 3; }
	int32 GetPostResultCode() const { return ResultCodeOf(PostDecision, IsTripleKind() ? 4 : (IsTagKind() || IsHandicapKind()) ? 0xA : 1, PostWinnerTeam); }
	static int32 ResultCodeOf(int32 Decision, int32 KindBits, int32 WinnerTeam = -1);
	static int32 ResultMethod(int32 Word, bool bSingleKind) { return KotrDecisionIndex(Word, bSingleKind); }
	bool IsKotrEnding() const { return KotrEndTimer >= 0 && Screen == ENMFEScreen::Bracket; }
	int32 GetKotrSelectOutAlpha() const { return KrSelectOut.Alpha; }
	int32 GetKotrSelectPage() const { return KrSelectPage; }
	int32 GetKotrRandomOut() const { return KrRandomOut; }
	const FNMPpvState& GetPpv() const { return Ppv; }
	const FNMPpvKeyboard& GetKeyboard() const { return Kb; }
	int32 PpvButton(int32 Index) const;
	bool IsPpvBackdrop() const;
	static int32 PpvRowKind(int32 Row);
	static bool PpvKindPlayable(int32 Kind) { return Kind >= 0 && Kind <= 16; }
	static int32 PpvKindFlags(int32 Kind);
	static int32 PpvKindWord(int32 Kind);
	bool IsPpvOptions() const { return bPpvOptions; }
	int32 GetPpvOptionsButton() const { return PpvOptionsCursor; }
	bool ArePpvRowsUp() const { return bPpvRows; }
	int32 GetPpvRow() const { return PpvRow; }
	bool IsPpvRulesView() const { return bPpvRulesView; }
	int32 GetDialogKind() const { return DialogKind; }
	bool IsPpvLeaving() const { return PpvEndTimer >= 0; }
	const FNMStoryUi& GetStoryUi() const { return St; }
	int32 StoryItem(int32 I) const;
	bool IsStoryOptionPrompt() const;
	bool IsStoryOverlayUp() const;
	bool IsStoryOptions() const { return bPpvOptions && GetMenuMode() == 8; }
	int32 GetStoryBlack() const { return StoryBlack; }
	void ProbeStory(int32 NmScreen);
	int32 PlayerRowCount() const { return KindMode() == 1 || IsTagKind() ? 8 : IsTripleKind() ? 7 : IsHandicapKind() ? 6 : 4; }
	static float PlayerTileCentre(int32 Tiles, int32 K);
	static int32 MatchRowCount(int32 Mode);
	static int32 MatchRowFile(int32 Mode, int32 Row);
	static bool MatchRowEnabled(int32 Mode, int32 Row);
	int32 GetMatchRow() const { return MatchRow; }
	int32 PlayerRowPad(int32 Row, int32 Slot) const;
	bool PlayerRowEnabled(int32 Row) const;
	int32 GetPlayerRow() const { return PlayerRow; }
	int32 GetRuleCount() const;
	int32 GetRuleId(int32 Row) const;
	static int32 RuleValueCount(int32 Id);
	static int32 RuleByte(int32 Id);
	int32 GetRuleValue(int32 Row) const { return RuleEdit[RuleByte(GetRuleId(Row))]; }
	int32 GetRuleRow() const { return RuleRow; }
	int32 BeltRowCount() const { return IsTagKind() ? 2 : 7; }
	int32 BeltOfRow(int32 Row) const;
	int32 BeltRowFile(int32 Row) const;
	int32 BeltRowHalfWidth(int32 Row) const;
	bool BeltRowEnabled(int32 Row) const;
	int32 GetBeltRow() const { return BeltRow; }
	bool IsBeltTabOpen() const;
	int32 GetBelt() const { return Belt; }
	int32 ChampionId(int32 InBelt, int32* OutCostume = nullptr) const;
	int32 GetSeatedChampion() const { return SeatedChampion; }
	int32 GetDialogState() const { return DialogState; }
	int32 GetDialogDim() const { return DialogDim; }
	int32 GetDialogChoice() const { return DialogChoice; }
	int32 ArenaIdNow() const;
	int32 GetOptionRow() const { return OptionRow; }
	int32 GetOptionValue(int32 Row) const { return OptionEdit[Row]; }
	/** The Controls screen inside Options (Docs/PRJAKI_Menus.md, Controls). */
	bool IsControls() const { return bControls; }
	/** 0: the Options rows shown, 1: the Controls rows, between them while they cross-fade. */
	float GetControlsBlend() const;
	int32 GetControlsLayout() const { return ControlsLayout; }
	int32 GetControlsColumn() const { return ControlsColumn; }
	/** -1 the device row, -2 Reset to Defaults, else the row in the column. */
	int32 GetControlsRow() const { return ControlsRow; }
	bool IsControlsWaiting() const { return bControlsWait; }
	const TArray<FNMControlLayout>& GetControlsEdit() const { return ControlsEdit; }
	bool IsLayoutConnected(int32 Layout) const;
	/** The data rows of a column, in order (indices into DA_Controls' rows). */
	static TArray<int32> ControlsColumnRows(int32 Column);
	/** The Graphics screen inside Options (Docs/PRJAKI_Graphics.md). */
	bool IsGraphics() const { return bGraphics; }
	float GetGraphicsBlend() const;
	int32 GetGraphicsColumn() const { return GraphicsColumn; }
	/** -1 the buttons under the rows (column 0 Apply, 1 Reset to Defaults), else the row in the column. */
	int32 GetGraphicsRow() const { return GraphicsRow; }
	const FNMGraphicsEdit& GetGraphicsEdit() const { return GraphicsEdit; }
	bool IsGraphicsChanged() const { return !(GraphicsEdit == GraphicsWas); }
	/** Seconds left to keep a display change, or -1 when none waits for an answer. */
	int32 GetGraphicsKeepSeconds() const;
	int32 GetGraphicsKeepChoice() const { return GraphicsKeepChoice; }
	static TArray<int32> GraphicsColumnRows(int32 Column);
	bool IsRoomMoving() const { return RoomMove >= 0 || RoomPendingTo >= 0; }

	struct FItemFade
	{
		int32 Alpha = 0;
		int32 Speed = 0;
		int32 Rise = 0;
		int32 Shown() const { return (Rise > 0 && Rise < 3) ? 0 : Alpha; }
	};
	int32 GetRowsAlpha(ENMFEScreen Of) const { return FadeOf(Of).Shown(); }
	int32 GetPressStartAlpha() const { return bPressShown ? FMath::Min(255, PressCount * 8) : 0; }
	int32 GetTitleDim() const { return TitleDim; }
	int32 GetMessageAlpha() const { return MessageAlpha; }
	int32 GetPromptAlpha() const { return PromptAlpha; }
	int32 GetGlowPulse() const { return GlowPulse; }
	bool IsStackDimmed() const { return IsRoomMoving() && !bRoomEntrance; }
	struct FLineBurst
	{
		int32 T = 0;
		int32 Speed[4] = { 0, 0, 0, 0 };
		int32 Page = 0, Row = 0;
		bool bDown = false;
	};
	static constexpr int32 NumBursts = 7;
	const FLineBurst& GetBurst(int32 I) const { return Bursts[I]; }
	static constexpr int32 GroupOpenFrames = 6;
	int32 FocusedId() const;
	static int32 PageCount();
	static int32 PageSize(int32 PageIndex);
	static int32 PageWrestler(int32 PageIndex, int32 I);
	static int32 IdOfRow(const FString& Row);
	static UTexture2D* Portrait(int32 Id, int32 CostumeIndex);
	bool CanPick(int32 Id) const;

private:
	struct FMenuPad { int32 Held = 0, Pressed = 0, Repeat = 0; FVector2D Analog = FVector2D::ZeroVector; };

	void StepMenu();
	void StepSelect(const FMenuPad& P);
	void StepGroupList(const FMenuPad& P);
	void StepTitle(const FMenuPad& P);
	void StepMain(const FMenuPad& P);
	void StepArena(const FMenuPad& P);
	void StepOptions(const FMenuPad& P);
	void StepControls(const FMenuPad& P);
	void EnterControls(bool bEnter);
	void StepGraphics(const FMenuPad& P);
	void EnterGraphics(bool bEnter);
	void ApplyGraphics();
	void StepMatchTab(const FMenuPad& P);
	void StepPlayerTab(const FMenuPad& P);
	void StepRulesTab(const FMenuPad& P);
	void StepBeltTab(const FMenuPad& P);
	bool StepDialog(const FMenuPad& P);
	void EnterMode(int32 MatchFlags);
	void BuildNumberTab();
	void StoreNumber();
	void StepNumberTab(const FMenuPad& P);
	void StepNumberTurn();
	void SetRumbleSlots();
	void EnterTeams(bool bView);
	void StepTeams(const FMenuPad& P);
	void BuildEntrants();
	void AfterLastPick();
	void EnterResult();
	void StepResult(const FMenuPad& P);
	void WriteRumbleChampion();
	void RestoreRumble(const struct FNMMatchSetup& S);
	void ProbeResult();                           // -NMFEStart=result: a table of made-up numbers
	bool AllTypesTaken() const;
	void EnterKotr();
	void KotrAfterLastPick();
	void KotrEnterSeeding();
	void KotrPlacePlates(bool bReset);
	void KotrBracketPhase();
	void KotrResumeState();
	void KotrRebuild();
	int32 KotrStepMatch(int32 Dir);
	int32 KotrStepPlayed(int32 Dir);
	void KotrSetButtons(int32 Set);
	void KotrMatchButtons();
	void KotrResetRecords();
	void KotrStepScroll();
	void StepBracket(const FMenuPad& P);
	int32 KotrSeedingInput(int32 Buttons);
	void KotrAction(int32 Action);
	void KotrBack();
	void KotrLiftPlate(int32 Mode, int32 ItemMinusOne);
	void KotrSwapEnd();
	void KotrDecision();
	void KotrPlay();
	void KotrSkip();
	void KotrSimulate();
	void StepKotrApply();
	void KotrToCrowning(int32 Winner);
	void KotrStoreBlock();
	bool KotrLoadBlock();
	void KotrRememberRecord();
	void KotrCommitMatchRow();
	static int32 KotrKindFlags(int32 Kind);
	void BuildKotrNumber();
	void StoreKotrNumber();
	void KotrFromMatch(const struct FNMMatchSetup& S, bool bDecided);
	void KotrEndOfCrowning();
	void StepKotrOptions(const FMenuPad& P);
	static int32 KotrDecisionIndex(int32 Word, bool bSingleKind);
	void KotrProbe();                             // -NMFEStart=bracket: a made-up tournament's seeding (-NMFEKotrDecide=1: its bracket)
	void EnterPpv();
	void PpvOpen();
	bool PpvLoadBlock();
	void PpvStoreBlock();
	void PpvSetButtons(int32 Set) { Ppv.Buttons = Set; }
	void PpvFirstEmpty();
	void PpvShowState(int32 Code);
	void PpvNextMatch();
	int32 PpvFirstUnplayed() const;
	bool PpvRecordEmpty(int32 Match) const { return Match < 0 || Match >= FNMPpvState::Max || Ppv.Rec[Match].Ids[0] == 0; }
	void StepCard(const FMenuPad& P);
	void PpvAction(int32 Id);
	void PpvBack();
	void PpvDecision();
	void PpvToSetup();
	void PpvEditMatch();
	void PpvCommitMatchRow();
	void PpvAfterLastPick();
	void PpvCommitEdit();
	void PpvSetupMatch(int32 Match);
	void PpvPlay();
	void PpvSkip();
	void PpvSimulate();
	int32 PpvResultCode(int32 Decision, int32 Kind) const;
	void PpvWriteResult(int32 Code, int32 Minutes, int32 Seconds, int32 Decision, int32 WinnerId, int32 WinnerType);
	void PpvNoteRules();
	void PpvToScene(int32 Scene);
	void PpvFromMatch(const struct FNMMatchSetup& S, bool bDecided);
	void PpvFromScene(const struct FNMMatchSetup& S);
	void PpvPostQuit();
	void PpvOpenKeyboard(int32 Entry);
	void StepKeyboard(const FMenuPad& P);
	void PpvKeyboardDone(bool bDecision);
	void PpvKeyboardTail();
	void StepPpvRulesView(const FMenuPad& P);
	void StepPpvRows(const FMenuPad& P);
	void PpvRowsUp();
	void StepPpvOptions(const FMenuPad& P);
	void StepPpvLeaving();
	void PpvStoreArena();
	void PpvStoreNumber();
	void PpvProbe();                              // -NMFEStart=ppv: a card made up from the switches
	uint32 PpvRand();
	void EnterStory();
	void StoryGo(int32 NmScreen, bool bCut);
	void StoryOpenList();
	void StepStoryList(const FMenuPad& P);
	void StepStory(const FMenuPad& P);
	void StepStoryOverlay();
	void StoryPerFrame();
	void StoryItems(int32 State);
	void StoryMapBuild();
	void StoryMapTarget();
	void StoryMapStep(bool bPadScroll);
	void StepStoryMenuState();
	void StoryAfterLastPick();
	void StoryToRules();
	void StoryFromMatch(const struct FNMMatchSetup& S, bool bDecided);
	void StoryPostNext();
	void StorySceneStarted();
	void OnStoryEvent(const struct FNMStoryEventInfo& Info);
	void BuildMatchTab();
	void CommitMatchTab();
	void BuildPlayerTab();
	void WritePlayerRow(int32 Row);
	void BuildRulesTab();
	void CommitRulesTab();
	void BuildBeltTab();
	void PickBeltRow(int32 Row);
	void CommitArenaTab();
	void FillSkippedTabs();
	void GoTab(ENMFEScreen To, int32 Sound);
	void TabToMain();
	void GoToSelect(ENMFEScreen From);
	void EnterSelectFrom(ENMFEScreen From);
	void SeatChampion();
	void RememberMatchStart();
	void WriteChampion();
	int32 RememberedIndex() const;
	int32 RuleSetSlot() const;
	int32 PadCount() const { return PadsConnected; }
	void CommitOptions();
	void UpdateMusic();
	void UpdateRoom();
	void SetupRoom();
	void StartRoomMove(int32 From, int32 To);
	void StepRoom();
	FVector RoomEyeNow() const;
	int32 NavigateVpw(int32 Dirs) const;
	void StepMatchup(const FMenuPad& P);
	void StepPost(const FMenuPad& P);
	void StepFade();
	void StepModels();
	void ReadPads();
	FMenuPad PadForSlot(int32 Slot);
	int32 Navigate(int32 Dirs);
	bool TileBlocked(int32 I) const;
	int32 NearestTile(int32 I) const;
	int32 FreeCostume(int32 Id) const;
	bool CostumeTaken(int32 Id, int32 C) const;
	void TurnPage(int32 Dir, bool bSlide);
	void EnterPage(int32 TileWanted);
	void Confirm();
	void BackOut();
	void RandomPick();
	void BeginToScreen(ENMFEScreen To);
	void CutToScreen(ENMFEScreen To);
	void StepMenuAnim();
	void StepItemFade(FItemFade& F, bool bCurrent);
	FItemFade& FadeOf(ENMFEScreen Of)
	{
		switch (Of)
		{
		case ENMFEScreen::Title: return TitleFade;
		case ENMFEScreen::Arena: return ArenaFade;
		case ENMFEScreen::Options: return OptionsFade;
		case ENMFEScreen::Match: return MatchFade;
		case ENMFEScreen::Player: return PlayerFade;
		case ENMFEScreen::Rules: return RulesFade;
		case ENMFEScreen::Belt: return BeltFade;
		case ENMFEScreen::Number: return NumberFade;
		case ENMFEScreen::Bracket: return BracketFade;
		case ENMFEScreen::Card: return CardFade;
		case ENMFEScreen::Keyboard: return KeyboardFade;
		case ENMFEScreen::StoryList: return StoryListFade;
		case ENMFEScreen::Story: return StoryFade;
		default: return MainFade;
		}
	}
	const FItemFade& FadeOf(ENMFEScreen Of) const { return const_cast<ANMFrontEndGameMode*>(this)->FadeOf(Of); }
	/** func_80111158's two locks: the cursor's item at alpha 255 and the screen's enter counter at 0. */
	bool MenuInputOpen() const;
	void StartBurst(int32 PageIndex, int32 Row, bool bDown);
	void ApplyScreen();
	void LeaveToMatch();
	void Sfx(int32 Code);
	void StartMusic(int32 Id);
	void SetupStage();
	void UpdateCamera();
	void UpdateBackdrop();
	void SetupRevengeStages();
	static FVector RevengeToPort(const FVector& P);
	void ShowRevengeStage(int32 Row);
	/** Revenge runs at 20 updates a second: two for every three of the menus' 30. */
	int32 RvUpdates() const { return (UpdateCount * 2) / 3; }
	static int32 RvTicks(int32 MenuUpdates) { return (MenuUpdates * 2) / 3; }
	void StepRevengeStage();
	void PresentRevengeStage();
	static FString RowOf(int32 Id);

	ENMFEScreen Screen = ENMFEScreen::Select;
	ENMFEScreen NextScreen = ENMFEScreen::Select;
	ENMFEFade FadeState = ENMFEFade::None;
	int32 Fade = 0xFF;
	int32 FadeTimer = 0;
	int32 SlotId[MaxSlots] = { 0 };
	int32 SlotCostume[MaxSlots] = { 0 };
	int32 Controller[MaxSlots] = { 1 };
	int32 CurSlot = 0;
	int32 RumbleCount = 4;
	int32 SessCount = -1;
	int32 RumbleSlots = 4;
	int32 TeamSize[4] = { 0, 0, 0, 0 };
	int32 NumAsked = 1, NumShown = 1, NumTurnTo = 1;
	int32 NumTurnPos = 0, NumTurnVel = 0;
	int32 TeamCursor = 0;
	bool bTeamView = false;
	int32 TeamEdit[4] = { 1, 1, 1, 1 };
	int32 TeamRest = 0;
	TArray<int32> EntrantIds;
	TArray<int32> EntrantTypes;
	int32 ResultRows = 0;
	int32 ResultCursor = 0;
	int32 ResultWinner = -1;
	int32 Page = 0, OldPage = 0;
	int32 Tile = 0;
	int32 TileMemory = 0;
	int32 Costume = 0;
	int32 Slide = 0;
	int32 SlideVel = 0;
	int32 FocusTimer = 0;
	int32 PanelAlpha = 0;
	int32 Sweep = 0;
	int32 Pulse = 0;
	bool bPulseUp = false;
	int32 PostCursor = 0;
	static int32 VpwPage();
	bool bGroupList = false;
	int32 GroupCursor = 0;
	int32 GroupOpen = 0;
	int32 VpwZoom = 128;
	int32 MainPage = 0;
	int32 MenuMatchFlags = 0x1000;
	int32 MainCursor[3] = { 0, 0, 1 };
	int32 ArenaRow = 0;
	int32 ArenaCategory = 0;
	int32 ArenaRowAt = 0;
	int32 RvSlide = 0;
	int32 RvSlideTicks = 0;
	int32 RvSlideDir = 1;
	int32 WmFly = 0;
	bool bWmFlyToSelect = false;
	int32 ScreenAt = 0;
	int32 OptionRow = 0;
	int32 OptionEdit[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };   // the copy Start commits and B drops (the eighth: the port's entrant camera)
	bool bControls = false;
	int32 ControlsAt = -100;
	int32 ControlsLayout = 0;
	int32 ControlsColumn = 0;
	int32 ControlsRow = -1;
	bool bControlsWait = false;
	int32 ControlsWaitAt = 0;
	bool bControlsCopied = false;
	TArray<FNMControlLayout> ControlsEdit;   // part of Options' copy
	bool bGraphics = false;
	int32 GraphicsAt = -100;
	int32 GraphicsColumn = 0;
	int32 GraphicsRow = 0;
	FNMGraphicsEdit GraphicsEdit, GraphicsWas;   // its own copy: Apply commits, B drops
	double GraphicsKeepUntil = 0.;
	int32 GraphicsKeepChoice = 0;
	int32 MusicPlaying = 0;
	bool bRoomShown = false;
	bool bFromTitle = false;
	bool bLoadLogged = false;
	FItemFade TitleFade, MainFade, ArenaFade, OptionsFade, MatchFade, PlayerFade, RulesFade, BeltFade, NumberFade, BracketFade;
	bool bInputOpen = false;
	int32 EnterCount[15] = { 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88 };
	int32 EnterStep[15] = { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10 };
	static int32 EnterIndexOf(ENMFEScreen S, int32 InMainPage)
	{
		return S == ENMFEScreen::Arena ? 3 : S == ENMFEScreen::Options ? 4 : S == ENMFEScreen::Match ? 5 : S == ENMFEScreen::Player ? 6 : S == ENMFEScreen::Rules ? 7 : S == ENMFEScreen::Belt ? 8
			: S == ENMFEScreen::Number ? 9 : S == ENMFEScreen::Bracket ? 10 : S == ENMFEScreen::Card ? 11 : S == ENMFEScreen::Keyboard ? 12 : S == ENMFEScreen::StoryList ? 13
			: S == ENMFEScreen::Story ? 14 : InMainPage;
	}
	FNMStoryUi St;
	FItemFade StoryListFade, StoryFade;
	int32 StorySelectSlots = 0;
	int32 StoryBlack = 0;
	bool bStoryRules = false;
	bool bStoryPost = false;
	FDelegateHandle StoryEventHandle;
public:
	static bool bChampionshipLocked;
	bool IsStoryRules() const { return bStoryRules; }
private:
	FNMKotrState Kr;
	int32 KotrSelectSlots = 0;
	bool bKotrOptions = false;
	int32 KotrOptionsCursor = 0;
	bool bRulesLocked = false;
	int32 KotrEndTimer = -1;
	int32 KotrChampion = -1;
	int32 KrLastMinutes = 0, KrLastSeconds = 0, KrLastDecision = 0;
	int32 PostDecision = 0, PostMinutes = 0, PostSeconds = 0, PostBannerAlpha = 0, PostBannerStored = 0;
	FItemFade KrSelectOut;
	int32 KrSelectPage = 0;
	int32 KrRandomOut = 0;
	FNMPpvState Ppv;
	FNMPpvKeyboard Kb;
	FItemFade CardFade, KeyboardFade;
	bool bPpvOptions = false;
	int32 PpvOptionsCursor = 0;
	bool bPpvRows = false;
	int32 PpvRow = 0;
	bool bPpvRulesView = false;
	int32 PpvEndTimer = -1;
	int32 PpvEndScene = 0;
	ENMFEScreen PpvTabFrom = ENMFEScreen::Card;
	uint32 PpvRandState = 0;
	int32 PpvSimWord = 0;
	int32 PpvSimTime = 0;
	int32 PpvSimCountOut = 0;
	int32 PpvSimFlags = 0x1000;
	int32 DialogKind = 0;
	int32 EnterIndex() const { return EnterIndexOf(Screen, MainPage); }
	void ArmEnter(ENMFEScreen S) { const int32 I = EnterIndexOf(S, MainPage); EnterCount[I] = 0x88; EnterStep[I] = 0x10; }
	int32 MatchRow = 0;
	int32 PlayerRow = 0;
	int32 RuleRow = 0;
	int32 BeltRow = 0;
	int32 SessMatch = -1;
	int32 SessPlayer = -1;
	bool bSessRules = false;
	int32 SessBelt = -2;
	// 13 bytes: NM's twelve and the port's own Ring Capacity byte (FNMMatchRules::RecordBytes)
	uint8 RuleEdit[13] = { 0, 5, 3, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0 };
	uint8 RuleRecord[13] = { 0, 5, 3, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0 };
	bool bRulesLoaded = false;
	int32 Belt = -1;
	bool bPlayerWritten = false;
	ENMFEScreen SelectFrom = ENMFEScreen::Arena;
	ENMFEScreen TeamsFrom = ENMFEScreen::Match;
	int32 SeatedChampion = 0;
	int32 SeatedPartner = 0;
	bool bRematch = false;
	int32 PostBelt = -1, PostWinner = -1;
	int32 PostWinnerTeam = -1;
	bool bAutoPostQuit = false;
public:
	bool IsAutoPostQuit() const { return bAutoPostQuit; }
private:
	bool bPostTitleKept = false;
	int32 DialogState = 0, DialogTimer = 0, DialogDim = 0, DialogChoice = 1;
	bool bDialogYes = false;
	ENMFEScreen DialogFrom = ENMFEScreen::Rules;
	int32 PressCount = 1;
	bool bPressUp = true;
	bool bPressShown = false;
	int32 TitleState = 0;
	int32 TitleTimer = 0;
	int32 TitleDim = 0;
	int32 MessageAlpha = 0, PromptAlpha = 0;
	bool bMessageAsked = false, bPromptAsked = false;
	int32 GlowPulse = 0;
	bool bGlowUp = true;
	FLineBurst Bursts[NumBursts];
	int32 RoomPendingFrom = -1, RoomPendingTo = -1;
	bool bRoomEntrance = false;
	int32 RoomView = 0;
	int32 RoomMove = -1;
	int32 RoomStep = 0;
	float RoomAlpha = 0.f;
	int32 IdleLoops = 0;
	bool bTaunt = false;
	int32 WmSelectCount = 0;
	FName WmSelectPlaying;
	FName Wm2kPlayableSelectClip(ANMFrontEndModel* M, int32 Id, int32 Which) const;
	float ModelYawInput = 0.f;
	int32 ModelZoom = 0;
	int32 UpdateCount = 0;
	double Accumulator = 0.0;
	double ToMatchDelay = 0.0;
	bool bTravelling = false;
	bool bBackOnEnter = false;
	/** Matchup confirmed; the card stays up until the match's assets are resident, so the black fade is short. */
	bool bMatchConfirmed = false;
	bool bClearOnEnter = false;
	bool bLog = false;

	TArray<FNMPadScriptStep> Scripts[4];
	TArray<TPair<int32, FString>> ProbeCmds;   // -NMFECmds: console commands at menu updates
	int32 ScriptStep[4] = { 0, 0, 0, 0 };
	int32 ScriptFrame[4] = { 0, 0, 0, 0 };
	int32 PrevHeld[4] = { 0, 0, 0, 0 };
	int32 RepeatCount[4][16];
	FMenuPad Pads[4];
	bool bP2Connected = false;
	int32 PadsConnected = 1;
	int32 ForcePads = 0;            // -NMFEPad2 / 3 / 4 or -NMPads=<n> make that many count as plugged in

	UPROPERTY() TObjectPtr<ANMFrontEndModel> Models[NM::MaxBodies];
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<AActor> Stage;
	UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Backdrop;
	float BackdropKey = 0.f;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> BackdropMat;
	UPROPERTY() TObjectPtr<UTexture2D> BgSelect;
	UPROPERTY() TObjectPtr<UTexture2D> BgVs;
	UPROPERTY() TObjectPtr<UTexture2D> BgVpw;
	UPROPERTY() TObjectPtr<UTexture2D> BgVpwCard;
	/** WrestleMania 2000's menu backgrounds. */
	UPROPERTY() TObjectPtr<UTexture2D> BgWmMenu;
	UPROPERTY() TObjectPtr<UTexture2D> BgWmArena;
	UPROPERTY() TObjectPtr<UTexture2D> BgWmCard[7];
	/** -NMFEPortraitBg: a flat grey behind WrestleMania 2000's select model, for portrait shots. */
	UPROPERTY() TObjectPtr<UTexture2D> BgPortrait;
	UTexture2D* PortraitBackdrop();
	UPROPERTY() TObjectPtr<UTexture2D> BgTitle;
	UPROPERTY() TObjectPtr<UTexture2D> BgKotr;
	UPROPERTY() TObjectPtr<UTexture2D> BgPpv;
	/** Revenge's menus clear to black behind their stage. */
	UPROPERTY() TObjectPtr<UTexture2D> BgBlack;
	/** Revenge's menu stage parts. */
	UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> RvSetParts;
	TArray<int32> RvSetRow;
	UPROPERTY() TArray<TObjectPtr<UNMRevengeStageData>> RvStageData;
	FNMRevengeStageFx RvFx;
	TArray<FNMRevengeQuad> RvQuads, RvPrevQuads;
	int32 RvStageShown = -1;
	int32 RvFxSteps = 0;
	double RvFxClock = 0.0;
	int32 RvScreenCounter = 0;
	int32 RvCaptures = 0;
	int32 RvCaptureStep = -2;
	UPROPERTY() TArray<TObjectPtr<class UNiagaraComponent>> RvSprites;
	TArray<TWeakObjectPtr<UMaterialInterface>> RvSpriteLooks;
	UPROPERTY() TArray<TObjectPtr<class UNiagaraComponent>> RvScreenSprites;
	UPROPERTY() TArray<TObjectPtr<class UMaterialInstanceDynamic>> RvScreenMats;
	UPROPERTY() TObjectPtr<class USceneCaptureComponent2D> RvCapture;
	UPROPERTY() TArray<TObjectPtr<class UTextureRenderTarget2D>> RvLive;
	UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> RoomParts;
	UPROPERTY() TObjectPtr<class UNMMovie> TvMovie;
	UPROPERTY() TObjectPtr<class USceneComponent> BuildingSpin;
	UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> BuildingParts;
	TArray<int32> BuildingRow;
	int32 BuildingShownRow = -1;
	UPROPERTY() TObjectPtr<UTexture2D> BgShown;
	UPROPERTY() TObjectPtr<UAudioComponent> Music;
	UPROPERTY() TObjectPtr<class UNMFrontEndWidget> Widget;
	bool bMusicIntro = false;
	FString StoryLoop;
	bool bMusicPending = false;
	bool bMenuMusicStarted = false;
};

/**
 * King of the Ring's tree lines: a widget of its own, the canvas's first child, so the lines lie under every image
 * (a UUserWidget's NativePaint draws over its children).
 */
UCLASS()
class PRJAKI_API UNMKotrLines : public UWidget
{
	GENERATED_BODY()
public:
	void SetQuads(TArray<FVector2f>&& Points, TArray<FColor>&& Colors);
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
private:
	TSharedPtr<SWidget> Lines;
};

UCLASS()
class PRJAKI_API UNMFrontEndWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual bool Initialize() override;
	void DrawLiveFrame(class UCanvas* Canvas, const FVector2D& Size) const;

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UTexture2D* Tex(const FString& Name);
	UTexture2D* File(int32 FileId);
	void Put(UTexture2D* T, float X0, float Y0, float X1, float Y1, const FLinearColor& Color = FLinearColor::White, bool bFullWidth = false);
	void PutText(const FString& Name, float X, float Y, int32 Alpha, float MaxW, float MaxH);
	void DrawSelect(const ANMFrontEndGameMode* GM);
	void DrawPage(const ANMFrontEndGameMode* GM, int32 PageIndex, float DX, float Opacity, bool bCurrent);
	void DrawRightPanel(const ANMFrontEndGameMode* GM);
	void DrawNamePanel(const ANMFrontEndGameMode* GM);
	void DrawMatchup(const ANMFrontEndGameMode* GM);
	void DrawMatchupVpw(const ANMFrontEndGameMode* GM);
	void DrawPost(const ANMFrontEndGameMode* GM);
	void DrawTitle(const ANMFrontEndGameMode* GM);
	void DrawMain(const ANMFrontEndGameMode* GM);
	void DrawArena(const ANMFrontEndGameMode* GM);
	void DrawArenaVpw(const ANMFrontEndGameMode* GM);
	void DrawOptions(const ANMFrontEndGameMode* GM);
	void DrawHeader(int32 Page, int32 SubFile);
	void DrawMainRows(const ANMFrontEndGameMode* GM, int32 Alpha, bool bLive);
	void DrawPageStack(const ANMFrontEndGameMode* GM);
	void DrawArenaRows(const ANMFrontEndGameMode* GM);
	void DrawOptionsRows(const ANMFrontEndGameMode* GM);
	void DrawControlsRows(const ANMFrontEndGameMode* GM, float Alpha);
	void DrawGraphicsRows(const ANMFrontEndGameMode* GM, float Alpha);
	void DrawGraphicsKeep(const ANMFrontEndGameMode* GM, bool bFull);
	/** Text in No Mercy's menu font (DA_Font_NmMenu), scaled to fit MaxW; Align -1 left, 0 centre, 1 right. */
	void PutMenuText(const FString& Text, float X, float Y, float Scale, float MaxW, int32 Align, const FLinearColor& Color);
	void DrawTab(const ANMFrontEndGameMode* GM);
	void DrawTabChrome(const ANMFrontEndGameMode* GM);
	void DrawTabRows(const ANMFrontEndGameMode* GM, ENMFEScreen Of, int32 Alpha, bool bLive);
	void DrawMatchRows(const ANMFrontEndGameMode* GM, int32 Alpha, bool bLive);
	void DrawPlayerRows(const ANMFrontEndGameMode* GM, int32 Alpha, bool bLive);
	void DrawRulesRows(const ANMFrontEndGameMode* GM, int32 Alpha, bool bLive);
	void DrawBeltRows(const ANMFrontEndGameMode* GM, int32 Alpha, bool bLive);
	void DrawDialog(const ANMFrontEndGameMode* GM);
	void DrawNumberRows(const ANMFrontEndGameMode* GM, int32 Alpha);
	void DrawRumblePanel(const ANMFrontEndGameMode* GM);
	void DrawMatchupRumble(const ANMFrontEndGameMode* GM);
	void DrawTeams(const ANMFrontEndGameMode* GM);
	void DrawResult(const ANMFrontEndGameMode* GM);
	void DrawBracket(const ANMFrontEndGameMode* GM);
	void DrawKotrPlate(const ANMFrontEndGameMode* GM, int32 Entrant, float U, float V, int32 Flags, int32 Alpha, float Scale = 1.f);
	void DrawKotrBanner(const ANMFrontEndGameMode* GM);
	void DrawResultBanner(float Y, int32 Alpha, int32 IdA, int32 CostA, int32 IdB, int32 CostB, int32 Result, int32 TagA, int32 TagB, int32 Minutes, int32 Seconds,
		int32 Method, int32 IdA2 = 0, int32 CostA2 = 0, int32 IdB2 = 0, int32 CostB2 = 0, int32 Lines = -1, bool bTripleCode = false);
	void DrawKotrButtons(const ANMFrontEndGameMode* GM, int32 Alpha);
	void DrawKotrOptionsButtons(const ANMFrontEndGameMode* GM);
	void DrawCard(const ANMFrontEndGameMode* GM);
	void DrawPpvSetupRows(const ANMFrontEndGameMode* GM, int32 Alpha);
	void DrawPpvHeader(const ANMFrontEndGameMode* GM);
	void DrawPpvPanel(const ANMFrontEndGameMode* GM, int32 Alpha);
	void DrawPpvButtons(const ANMFrontEndGameMode* GM, int32 Alpha);
	void DrawKeyboard(const ANMFrontEndGameMode* GM);
	void DrawPpvMatchRows(const ANMFrontEndGameMode* GM, int32 Alpha, bool bLive);
	void DrawPpvMatchupRows(const ANMFrontEndGameMode* GM);
	void DrawPpvOptionsButtons(const ANMFrontEndGameMode* GM);
	void DrawStoryList(const ANMFrontEndGameMode* GM);
	void DrawStory(const ANMFrontEndGameMode* GM);
	void DrawStoryOverlay(const ANMFrontEndGameMode* GM);
	void DrawStoryElement(const ANMFrontEndGameMode* GM, int32 E, float X, float Y, int32 TextFlags, int32 Alpha);
	void DrawStoryMap(const ANMFrontEndGameMode* GM, float X, float Y, int32 Alpha);
	void DrawStoryMoney(const ANMFrontEndGameMode* GM, float X, float Y, bool bWide, int32 Alpha);
	void PutStoryText(UTexture2D* T, float X, float Y, int32 TextFlags, float Alpha, float MaxW = 0.f);
	float PutStoryTyped(const FString& Text, TCHAR Font, float X, float Y, int32 TextFlags, float Alpha, float MaxW = 0.f);
	float StoryTypedWidth(const FString& Text, TCHAR Font, float* OutH = nullptr);
	void PutStoryQuad(const FVector2f P[4], const FColor& C, const FBox2f& Clip);
	float PutTyped(const FString& Text, TCHAR Font, float X, float Y, float SX, float SY, const FLinearColor& Color, bool bCentre = true);
	float TypedWidth(const FString& Text, TCHAR Font, float* OutHeight = nullptr);
	void PutTypedFit(const FString& Text, TCHAR Font, float X0, float Y0, float X1, float Y1, float Span, const FLinearColor& Color);
	float LeftEdge() const { return -OffsetX / FMath::Max(ScaleX, 0.001f); }
	float RightEdge() const { return 480.f + OffsetX / FMath::Max(ScaleX, 0.001f); }
	void PutShaded(float X0, float Y0, float X1, float Y1, const FColor& TL, const FColor& TR, const FColor& BL, const FColor& BR);
	void BuildKotrLines(const ANMFrontEndGameMode* GM, int32 Alpha);
	void PutFitSpan(UTexture2D* T, float X0, float Y0, float X1, float Y1, float Span, const FLinearColor& Color);
	struct FKotrVert { FVector2f Pos; FColor Color; };
	TArray<FKotrVert> KotrLineVerts;
	UPROPERTY() TObjectPtr<UNMKotrLines> KotrLines;
	void PutUV(UTexture2D* T, float X0, float Y0, float X1, float Y1, float U0, float V0, float U1, float V1, const FLinearColor& Color = FLinearColor::White);
	void PutTurned(UTexture2D* T, float X0, float Y0, float X1, float Y1, const FLinearColor& Color);
	float PutNumber(const TCHAR* Set, int32 Value, float X, float Y, float MaxW, float MaxH, const FLinearColor& Color = FLinearColor::White);
	void PutInBox(UTexture2D* T, float X0, float Y0, float X1, float Y1, const FLinearColor& Color = FLinearColor::White);
	TArray<uint8> PoolState;
	void PutFitText(UTexture2D* T, float X0, float Y0, float X1, float Y1, const FLinearColor& Color);
	void PutLabelRow(const ANMFrontEndGameMode* GM, UTexture2D* Label, float U, float V, float HalfW, bool bFocus, bool bEnabled, int32 Alpha);
	void PutOverlayText(const FString& Name, float X, float Top, int32 Alpha, bool bRight);
	void PutFlat(float X0, float Y0, float X1, float Y1, const FLinearColor& Color, bool bFullWidth = false);
	float AlphaScale = 1.f;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	void PutBand(const TCHAR* Name);
	void DrawSelectVpw(const ANMFrontEndGameMode* GM);
	void DrawSelectRevenge(const ANMFrontEndGameMode* GM);
	void DrawRevengePage(const ANMFrontEndGameMode* GM, int32 PageIndex, float DU, int32 Alpha, bool bCurrent, int32 Tumble);
	void DrawRevengeHeaders(const ANMFrontEndGameMode* GM, float DV = 0.f, float Alpha = 1.f);
	void DrawArenaRevenge(const ANMFrontEndGameMode* GM);
	void DrawMatchupRevenge(const ANMFrontEndGameMode* GM);
	void DrawSelectWm2k(const ANMFrontEndGameMode* GM);
	void DrawWm2kPage(const ANMFrontEndGameMode* GM, int32 PageIndex, float DX, bool bCurrent, float Alpha = 1.f);
	void DrawWm2kHeaders(const ANMFrontEndGameMode* GM, bool bSelect);
	void DrawArenaWm2k(const ANMFrontEndGameMode* GM);
	void DrawMatchupWm2k(const ANMFrontEndGameMode* GM);
	void PutQuad(UTexture2D* T, const FVector2D P[4], const FLinearColor& Color = FLinearColor::White);
	void PutWm2kFrame(float X0, float Y0, float X1, float Y1, float Alpha = 1.f);
	void PutSpun(UTexture2D* T, float X0, float Y0, float X1, float Y1, float Degrees, const FLinearColor& Color = FLinearColor::White);
	void DrawVpwList(const ANMFrontEndGameMode* GM, int32 PageIndex, float DX, float Opacity, bool bCurrent);
	void DrawVpwGroups(const ANMFrontEndGameMode* GM);
	void PutPlain(UTexture2D* T, float X, float Y, float MaxW, float MaxH, const FLinearColor& Color = FLinearColor::White);

	/** NM's name-plate font for the precache's line, and a brush per glyph cell. */
	UPROPERTY() TObjectPtr<UTexture2D> LoadFont;
	mutable TArray<FSlateBrush> LoadGlyphs;

	UPROPERTY() TObjectPtr<UCanvasPanel> Root;
	UPROPERTY() TArray<TObjectPtr<UImage>> Pool;
	UPROPERTY() TObjectPtr<UImage> FadeImage;
	UPROPERTY() TMap<FString, TObjectPtr<UTexture2D>> Cache;
	int32 Used = 0;
	float OffsetX = 0.f, ScaleX = 1.f, ScaleY = 1.f, ViewW = 1.f;
};
