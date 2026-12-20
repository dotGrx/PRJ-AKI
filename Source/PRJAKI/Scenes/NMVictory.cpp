
#include "Scenes/NMVictory.h"

#include "Arena/NMCrowd.h"
#include "Match/NMMatchEvents.h"
#include "FX/NMMatchFX.h"
#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchPlayerController.h"
#include "Audio/NMMusic.h"
#include "Match/NMReferee.h"
#include "Core/NMTime.h"
#include "Wrestler/NMWrestler.h"
#include "UI/NMVpw2Glyphs.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundBase.h"
#include "Core/NMPaths.h"
#include "Core/NMAssetIndex.h"
#include "Scenes/NMDefJamVictoryHudData.h"
#include "UI/NMBitmapFont.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMVictory, Log, All);

namespace
{
	const UNMDefJamVictoryHudData* DJHud()
	{
		return UNMDefJamVictoryHudData::Get();
	}
	const UNMBitmapFont* DJFont(bool bBanner)
	{
		const UNMDefJamVictoryHudData* H = DJHud();
		return H ? (bBanner ? H->BannerFont : H->MenuFont).Get() : nullptr;
	}

	constexpr double HudTick = 1.0 / 60.0;   // Def Jam's real step: its HUD and screens run on it while the world is slowed or stopped.
	constexpr float SlowMotion = 0.45f;      // The match step after FIGHTOVER, until the scene.
	constexpr int32 WordTicks = 140, PinAfterThree = 45;
	constexpr int32 DimTicks = 21;           // +0.03 a tick to 0.6: in float32 the 21st add passes it.
	constexpr int32 FadeTicks = 48, FadeHoldTicks = 12;
	constexpr int32 SmoothStopTicks = 60;

	constexpr int32 RevealTicks[10] = { 31, 31, 31, 31, 31, 61, 31, 31, 61, 31 };
	constexpr int32 RankAbove[5] = { 350000, 250000, 175000, 150000, 100000 };
	constexpr int32 BonusOf[3] = { 10000, 50000, 50000 };
	const TCHAR* const BonusLabel[4] = { TEXT("PIN BONUS"), TEXT("KNOCKOUT BONUS"), TEXT("SUBMISSION BONUS"), TEXT("WIN BONUS") };

	int32 DefJamRosterOf(const FString& Row)
	{
		return Row == TEXT("DefJamTest") ? 0 : Row == TEXT("BoneCrusher") ? 35 : -1;
	}

	FString Commas(int32 V)
	{
		FString S = FString::FromInt(FMath::Abs(V));
		for (int32 I = S.Len() - 3; I > 0; I -= 3)
		{
			S.InsertAt(I, TEXT(','));
		}
		return V < 0 ? TEXT("-") + S : S;
	}

	/** A Def Jam vertex colour (0x80 = 1.0, multiplying the art) as UMG's tint. */
	FLinearColor DJColour(int32 R, int32 G, int32 B, float A)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor(uint8(FMath::Clamp(R * 2, 0, 255)), uint8(FMath::Clamp(G * 2, 0, 255)), uint8(FMath::Clamp(B * 2, 0, 255))));
		C.A = FMath::Clamp(A, 0.f, 1.f);
		return C;
	}

	/** A float alpha as the GS gets it: uint(v x 128) (negatives 0), then / 128. */
	float GsAlpha(float V)
	{
		return V <= 0.f ? 0.f : FMath::Min(128.f, FMath::TruncToFloat(V * 128.f)) / 128.f;
	}
}

void UNMVictory::Setup(ANMMatchGameMode* InGM, ENMVictoryType InType)
{
	GM = InGM;
	Type = InType;
	FString List;
	TArray<FString> Parts;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMVicCmds="), List, false) && List.ParseIntoArray(Parts, TEXT(";")) > 0)
	{
		for (const FString& P : Parts)
		{
			FString At, Cmd;
			if (P.Split(TEXT(":"), &At, &Cmd))
			{
				ProbeCmds.Emplace(FCString::Atoi(*At), Cmd.Replace(TEXT("~"), TEXT(" ")));
			}
		}
	}
	// What this type plays later is loaded now: nothing is loaded mid-match.
	if (Type == ENMVictoryType::DefJam)
	{
		for (const TCHAR* N : { TEXT("DJ_Menu_WCOMMON1_B06_Select"), TEXT("DJ_Menu_WCOMMON1_B07_Edge"), TEXT("DJ_Menu_WCOMMON1_B08_Move"), TEXT("DJ_Menu_WCOMMON1_B09_Line"),
			TEXT("DJ_Menu_WCOMMON1_B03_Points") })
		{
			USoundBase* S = LoadObject<USoundBase>(nullptr, *NMPaths::Object(FString(NMPaths::DefJamAudio) + TEXT("/Menu"), N), nullptr, LOAD_NoWarn);
			UE_CLOG(!S, LogNMVictory, Error, TEXT("NMVIC no %s (Scripts/prjaki_import.py, PRJAKI_ONLY=victoryhud)"), N);
			Sounds.Add(N, S);
		}
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(GM, 0))
		{
			Widget = CreateWidget<UNMVictoryWidget>(PC, UNMVictoryWidget::StaticClass());
			if (Widget)
			{
				Widget->Victory = this;
				Widget->AddToViewport(45);
			}
		}
	}
	else if (Type == ENMVictoryType::VPW2)
	{
		for (int32 Id : { 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x2F, 0x30 })
		{
			const FString N = FString::Printf(TEXT("SFX_%02X"), Id);
			USoundBase* S = LoadObject<USoundBase>(nullptr, *NMPaths::Object(NMPaths::VPW2Voice, *N), nullptr, LOAD_NoWarn);
			UE_CLOG(!S, LogNMVictory, Error, TEXT("NMVIC no %s (Scripts/prjaki_import.py, PRJAKI_ONLY=voice)"), *N);
			Sounds.Add(N, S);
		}
		if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(GM))
		{
			UE_CLOG(!Music->LoadTrack(UNMMusicSubsystem::VPW2VictoryMusic), LogNMVictory, Error, TEXT("NMVIC no MUS_088 (PRJAKI_ONLY=music)"));
		}
	}
	else if (Type == ENMVictoryType::Revenge)
	{
		if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(GM))
		{
			UE_CLOG(!Music->LoadTrack(UNMMusicSubsystem::RevengeReplayMusic), LogNMVictory, Error, TEXT("NMVIC no MUS_203 (PRJAKI_ONLY=music)"));
		}
	}
	else if (Type == ENMVictoryType::WM2000)
	{
		for (int32 Id : { 1, 75, 77, 81, 82, 84, 87 })
		{
			USoundBase* S = LoadObject<USoundBase>(nullptr, *NMPaths::WM2000Sfx(Id), nullptr, LOAD_NoWarn);
			UE_CLOG(!S, LogNMVictory, Error, TEXT("NMVIC no SFX_WM_%03d (the WM2000 sfx import)"), Id);
			Sounds.Add(FString::Printf(TEXT("SFX_WM_%03d"), Id), S);
		}
	}
	UE_LOG(LogNMVictory, Log, TEXT("NMVIC victory type %s"), *UEnum::GetValueAsString(Type));
}

bool UNMVictory::HasDefJamWord(int32 InCode, bool bLoserFirstBlood)
{
	// Def Jam's words are SUBMIT, K.O. and PIN; the other finishes have none.
	return InCode == 0x4000 || InCode == 0x2000 || (InCode == 0x10000 && !bLoserFirstBlood);
}

void UNMVictory::OnDecision(int32 InCode, int32 Winner, int32 Loser, bool bLoserFirstBlood)
{
	if (Type != ENMVictoryType::DefJam || Phase != ENMDJPhase::None)
	{
		return;
	}
	if (Winner < 0 || !GM->GetWrestler(Winner))
	{
		UE_LOG(LogNMVictory, Log, TEXT("NMVIC Def Jam: decision 0x%X has no winner: No Mercy's post-match"), InCode);
		return;
	}
	WinnerSlot = Winner;
	LoserSlot = Loser;
	Code = InCode;
	bWord = HasDefJamWord(InCode, bLoserFirstBlood);
	ANMWrestler* W = GM->GetWrestler(Winner);
	WinnerName = W->GetDisplayName().ToUpper() + TEXT(" WINS");
	Word = ENMDJWord::None;
	WordT = 0;
	PinWordIn = 0;
	if (InCode == 0x4000)
	{
		PinWordIn = PinAfterThree;
	}
	else if (InCode == 0x2000)
	{
		Word = ENMDJWord::Submit;
	}
	else if (InCode == 0x10000 && !bLoserFirstBlood)
	{
		Word = ENMDJWord::KO;
	}
	SetSlowMotion(SlowMotion);
	Phase = ENMDJPhase::Tail;
	DecisionRealTime = FPlatformTime::Seconds();
	DecisionUpdate = GM->GetMatchFrame();
	RealUpdates = 0;
	UE_LOG(LogNMVictory, Log, TEXT("NMVIC Def Jam FIGHTOVER at NMF %d: decision 0x%X, winner %s, word %d%s; the world at x %.2f"), DecisionUpdate, InCode,
		*W->GetDisplayName(), int32(Word), PinWordIn ? TEXT(" (PIN after the three)") : TEXT(""), SlowMotion);
}

void UNMVictory::SetSlowMotion(float Scale)
{
	UNMTimeSubsystem* Time = UNMTimeSubsystem::Get(GM);
	if (!Time)
	{
		return;
	}
	if (Scale >= 1.f)
	{
		Time->Release(SlowHandle);
	}
	else if (SlowHandle == INDEX_NONE)
	{
		SlowHandle = Time->PushWorldScale(TEXT("Def Jam fight over"), Scale);
	}
}

void UNMVictory::WinnerStands(ANMWrestler* W)
{
	if (Phase != ENMDJPhase::Tail || !W || GM->GetWrestler(WinnerSlot) != W)
	{
		return;
	}
	bSceneDue = true;
	UE_LOG(LogNMVictory, Log, TEXT("NMVIC Def Jam: %s stands free at NMF %d, %d updates after the decision (%.2f real s): the scene next update"), *W->GetDisplayName(),
		GM->GetMatchFrame(), GM->GetMatchFrame() - DecisionUpdate, FPlatformTime::Seconds() - DecisionRealTime);
}

void UNMVictory::StepMatchUpdate()
{
	if (Phase == ENMDJPhase::Tail)
	{
		++TailUpdates;
		if (bSceneDue)
		{
			bSceneDue = false;
			StartScene();   // On the next tick: the scene starts with the next update, so nothing else steps.
		}
	}
}

bool UNMVictory::HoldsMatch() const
{
	if (Type == ENMVictoryType::DefJam)
	{
		return Phase >= ENMDJPhase::Scene;
	}
	return bMicAppeal;
}

void UNMVictory::StartScene()
{
	ANMWrestler* W = GM->GetWrestler(WinnerSlot);
	SetSlowMotion(1.f);
	if (bWord)
	{
		GM->SetMatchHudShown(false);
	}
	else
	{
		GM->SetMatchHudBannersOnly(true);   // A finish Def Jam has no word for: No Mercy's banner shows, then the scene's.
	}
	const UDataTable* Assign = LoadObject<UDataTable>(nullptr, NMPaths::EntranceAssign, nullptr, LOAD_NoWarn);
	const FString Row = GM->RowOf(W);
	const FNMEntranceAssign* Rec = Assign ? Assign->FindRow<FNMEntranceAssign>(*Row, TEXT("NMVictory"), false) : nullptr;
	SceneAsset = Rec ? Rec->DefJamVictory.LoadSynchronous() : nullptr;
	if (!SceneAsset)
	{
		SceneAsset = LoadObject<UNMEntranceAsset>(nullptr, NMPaths::DefJamTauntVictory, nullptr, LOAD_NoWarn);
		UE_LOG(LogNMVictory, Log, TEXT("NMVIC %s has no Def Jam Victory: %s"), *Row, *GetNameSafe(SceneAsset));
	}
	const FNMEntrancePart* Part = nullptr;
	if (SceneAsset)
	{
		for (const FNMEntrancePart& P : SceneAsset->Parts)
		{
			if (P.Kind == ENMEntrancePartKind::Victory && P.Sequences.Num() > 0)
			{
				Part = &P;
				break;
			}
		}
	}
	Phase = ENMDJPhase::Scene;
	if (!Part)
	{
		UE_LOG(LogNMVictory, Error, TEXT("NMVIC no victory scene for %s (Scripts/prjaki_entrances.py, PRJAKI_ENTR_ONLY=DefJam,Assign): straight to the freeze"), *Row);
		EndScene();
		return;
	}
	Scene = NewObject<UNMEntrance>(this);
	Scene->StartAfterMatch(GM, *Part, W, this, FLinearColor(0.f, 0.f, 0.f, 0.f));
	UE_LOG(LogNMVictory, Log, TEXT("NMVIC Def Jam scene at NMF %d (%d tail updates, %.2f real s after the decision): %s"), GM->GetMatchFrame(), TailUpdates,
		FPlatformTime::Seconds() - DecisionRealTime, *GetNameSafe(SceneAsset));
}

void UNMVictory::EndScene()
{
	if (UNMTimeSubsystem* Time = UNMTimeSubsystem::Get(GM))
	{
		if (FreezeHandle == INDEX_NONE)
		{
			FreezeHandle = Time->PushWorldScale(TEXT("Def Jam freeze"), 0.f);
		}
	}
	Phase = ENMDJPhase::Dim;
	DimTick = 0;
	DimAlpha = 0.f;
	UE_LOG(LogNMVictory, Log, TEXT("NMVIC Def Jam: the scene is over, the freeze (%.2f real s after the decision)"), FPlatformTime::Seconds() - DecisionRealTime);
}

void UNMVictory::SequenceEndMatchAudio()
{
	if (UNMMatchFX* FX = GM->GetMatchFX())
	{
		FNMMatchEvent E;
		E.Type = ENMMatchEvent::VictoryScene;
		E.Who = GM->GetWrestler(WinnerSlot);
		E.Frame = GM->GetMatchFrame();
		FX->OnMatchEvent(E);
	}
	UE_LOG(LogNMVictory, Log, TEXT("NMVIC ENDMATCH audio"));
}

void UNMVictory::SequenceLine(int32 Line, int32 Sfx)
{
	const FString Tex = FString::Printf(TEXT("txt_vp_appeal_%d_%d"), Appeal, Line);
	UTexture2D* T = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, Tex);
	if (!T)
	{
		UE_LOG(LogNMVictory, Log, TEXT("NMVIC appeal %d has no line %d"), Appeal, Line);
		return;
	}
	const FString N = FString::Printf(TEXT("SFX_%02X"), Sfx);
	if (TObjectPtr<USoundBase>* S = Sounds.Find(N))
	{
		if (*S)
		{
			UGameplayStatics::PlaySound2D(GM, *S);
		}
	}
	UE_LOG(LogNMVictory, Log, TEXT("NMVIC appeal %d line %d (%s), sound %s"), Appeal, Line, *Tex, *N);
}

bool UNMVictory::StartMicAppeal()
{
	if (Type != ENMVictoryType::VPW2 || bMicAppeal)
	{
		return bMicAppeal;
	}
	// A human winner holding a C button as the scene starts picks the appeal.
	const ANMReferee* R = GM->GetReferee();
	const int32 Winner = R ? R->GetWinnerIndex() : -1;
	ANMWrestler* W = GM->GetWrestler(Winner);
	const UNMArenaData* Arena = ANMWorldSettings::ArenaOf(GM);
	if (!W || GM->IsSlotCpu(Winner) || GM->GetSlotController(Winner) <= 0 || !Arena || Arena->AfterMatch.Sequences.Num() == 0)
	{
		UE_LOG(LogNMVictory, Log, TEXT("NMVIC VPW2: no mic appeal (%s)"), !W ? TEXT("no winner") : (GM->IsSlotCpu(Winner) || GM->GetSlotController(Winner) <= 0) ? TEXT("the winner is the CPU's")
			: TEXT("the arena has no After Match part"));
		return false;
	}
	const int32 Held = GM->GetSlotHeld(Winner);
	Appeal = (Held & int32(ENMButton::CUp)) ? 0 : (Held & int32(ENMButton::CDown)) ? 1 : (Held & int32(ENMButton::CLeft)) ? 4 : (Held & int32(ENMButton::CRight)) ? 5 : -1;
	if (Appeal < 0)
	{
		UE_LOG(LogNMVictory, Log, TEXT("NMVIC VPW2: no mic appeal (no C button held by %s)"), *W->GetDisplayName());
		return false;
	}
	bMicAppeal = true;
	GM->ExitMusic();   // The match is over: VPW2's ids below 0x13 stop here; a streamed theme plays on.
	GM->SetMatchHudShown(false);
	Scene = NewObject<UNMEntrance>(this);
	Scene->StartAfterMatch(GM, Arena->AfterMatch, W, this, FLinearColor::White);
	for (int32 Line = 0; Line < 2; ++Line)
	{
		const FString Tex = FString::Printf(TEXT("txt_vp_appeal_%d_%d"), Appeal, Line);
		UTexture2D* T = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, Tex);
		UE_CLOG(!T && Line == 0, LogNMVictory, Error, TEXT("NMVIC no %s (PRJAKI_ONLY=frontendfiles)"), *Tex);
		Scene->SetSceneTextBitmap(FString::Printf(TEXT("Appeal%d"), Line), T, T ? float(T->GetSizeY()) : 0.f);
	}
	UE_LOG(LogNMVictory, Log, TEXT("NMVIC VPW2 mic appeal %d for %s (buttons 0x%X)"), Appeal, *W->GetDisplayName(), Held);
	return true;
}

int32 UNMVictory::ReadPad(int32 Slot, int32& OutRepeat)
{
	OutRepeat = 0;
	const int32 C = GM->GetSlotController(Slot);
	ANMMatchPlayerController* PC = C > 0 ? Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(GM, C - 1)) : nullptr;
	if (!PC)
	{
		return 0;
	}
	const FNMPadFrame P = PC->ConsumePad();
	const int32 S = FMath::Clamp(Slot, 0, NM::MaxBodies - 1);
	int32 Dirs = (P.Stick.Y > 0.5f ? int32(ENMButton::DUp) : 0) | (P.Stick.Y < -0.5f ? int32(ENMButton::DDown) : 0);
	Dirs |= P.Held & (int32(ENMButton::DUp) | int32(ENMButton::DDown));
	OutRepeat = Dirs & ~PrevHeld[S];
	PrevHeld[S] = Dirs;
	return P.Pressed;
}

bool UNMVictory::IsHumanSlot(int32 Slot) const
{
	return Slot >= 0 && GM->GetWrestler(Slot) && !GM->IsSlotCpu(Slot) && GM->GetSlotController(Slot) > 0;
}

void UNMVictory::PlayMenuSound(const TCHAR* Name)
{
	if (TObjectPtr<USoundBase>* S = Sounds.Find(Name))
	{
		if (*S)
		{
			const float Vol = FCString::Strstr(Name, TEXT("B03")) ? 15100.f / 32767.f : 16000.f / 32767.f;
			UGameplayStatics::PlaySound2D(GM, *S, Vol);
		}
	}
	UE_LOG(LogNMVictory, Log, TEXT("NMVIC sound %s"), Name);
}

void UNMVictory::RunProbeCmds()
{
	while (ProbeCmds.Num() > 0 && ProbeCmds[0].Key <= RealUpdates)
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(GM, 0))
		{
			PC->ConsoleCommand(ProbeCmds[0].Value);
		}
		UE_LOG(LogNMVictory, Log, TEXT("NMVIC cmd %d: %s"), RealUpdates, *ProbeCmds[0].Value);
		ProbeCmds.RemoveAt(0);
	}
}

void UNMVictory::Tick(float RealDelta, float DeltaSeconds)
{
	if (bMicAppeal && Scene)
	{
		UpdAcc += RealDelta;
		while (UpdAcc >= NM::FrameTime)
		{
			UpdAcc -= NM::FrameTime;
			++RealUpdates;
			RunProbeCmds();
		}
		Scene->Tick(DeltaSeconds);
		if (Scene->IsHolding() && !GM->IsActorBeingDestroyed())
		{
			UE_LOG(LogNMVictory, Log, TEXT("NMVIC VPW2 mic appeal over"));
			GM->LeaveAfterVictory(false, false);
		}
		return;
	}
	if (Type != ENMVictoryType::DefJam || Phase == ENMDJPhase::None)
	{
		return;
	}
	// This flow's own 30 Hz count since the decision, on real time. No Mercy's banner can still play over a held match, so the official's HUD steps here.
	UpdAcc += RealDelta;
	while (UpdAcc >= NM::FrameTime)
	{
		UpdAcc -= NM::FrameTime;
		++RealUpdates;
		RunProbeCmds();
		if (Phase >= ENMDJPhase::Scene && GM->IsMatchHudBannersOnly() && GM->GetReferee())
		{
			GM->GetReferee()->StepHudOnly();
		}
	}
	if (Phase == ENMDJPhase::Scene && Scene)
	{
		Scene->Tick(DeltaSeconds);
		if (Scene->IsHolding())
		{
			EndScene();
		}
	}
	else if (Phase >= ENMDJPhase::Dim && Scene)
	{
		Scene->Tick(DeltaSeconds);
	}
	HudAcc += FMath::Min(RealDelta, 0.25f);
	while (HudAcc >= HudTick)
	{
		HudAcc -= HudTick;
		StepHudTick();
	}
}

void UNMVictory::StepHudTick()
{
	++HudTicks;
	if (Phase == ENMDJPhase::Scene && Scene && HudTicks % 30 == 0)
	{
		for (const UNMEntrance::FSceneText& T : Scene->GetSceneTexts())
		{
			if (const ANMSequenceText* A = T.Actor.Get())
			{
				UE_LOG(LogNMVictory, Log, TEXT("NMVIC text %s at scene update %d: clock %.1f alpha %.0f x %.0f y %.0f"), *T.What, Scene->GetPartUpdate(), A->Clock, A->Alpha, A->X, A->Y);
			}
		}
	}
	if (PinWordIn > 0 && --PinWordIn == 0)
	{
		Word = ENMDJWord::Pin;
		WordT = 1;
	}
	else if (Word != ENMDJWord::None)
	{
		if (++WordT > WordTicks)
		{
			Word = ENMDJWord::None;
		}
	}
	int32 Repeat = 0;
	switch (Phase)
	{
	case ENMDJPhase::Dim:
	{
		for (int32 S = 0; S < 2; ++S)
		{
			ReadPad(S, Repeat);
		}
		++DimTick;
		DimAlpha = FMath::Min(0.6f, 0.03f * float(DimTick));
		if (DimTick < DimTicks)
		{
			break;
		}
		const bool bWinnerHuman = IsHumanSlot(WinnerSlot);
		const bool bLoserHuman = IsHumanSlot(LoserSlot);
		if (bWinnerHuman)
		{
			ANMWrestler* W = GM->GetWrestler(WinnerSlot);
			const ANMReferee* R = GM->GetReferee();
			FResults& Rs = Results;
			Rs = FResults();
			// Def Jam's score comes from per-move points the port's moves don't carry, so it is 0.
			Rs.Score = 0;
			Rs.BonusType = Code == 0x10000 ? 1 : Code == 0x2000 ? 2 : 0;
			Rs.Bonus = BonusOf[Rs.BonusType];
			const int32 Seconds = R ? R->GetClockMinutes() * 60 + R->GetClockSeconds() : 0;
			Rs.TimeBonus = FMath::Max(0, 100000 - 250 * Seconds);
			const float Max = FMath::Max(1.f, W->GetMaxHealth());
			Rs.HealthBonus = W->GetCondition() >= Max ? 100000 : int32(W->GetCondition() / Max * 50000.f);
			Rs.Total = Rs.Score + Rs.Bonus + Rs.TimeBonus + Rs.HealthBonus;
			Rs.Cash = Rs.Total / 100;
			Rs.Earnings = Rs.Cash;
			Rs.Rank = 5;
			for (int32 I = 0; I < 5; ++I)
			{
				if (Rs.Total > RankAbove[I])
				{
					Rs.Rank = I;
					break;
				}
			}
			Rs.Badge = WinnerSlot;
			Rs.IconRoster = DefJamRosterOf(GM->RowOf(W));
			Rs.Name = W->GetDisplayName().ToUpper();
			ResultsPadSlot = WinnerSlot;
			Phase = ENMDJPhase::Results;
			UE_LOG(LogNMVictory, Log, TEXT("NMVIC Def Jam results card: bonus %d %d, time %d (%d s), health %d, total %d, cash %d, rank %d"), Rs.BonusType, Rs.Bonus,
				Rs.TimeBonus, Seconds, Rs.HealthBonus, Rs.Total, Rs.Cash, Rs.Rank);
		}
		else if (bLoserHuman)
		{
			GOPadSlot = LoserSlot;
			GOTick = GOState = GOStateT = GOCursor = 0;
			Phase = ENMDJPhase::GameOver;
			UE_LOG(LogNMVictory, Log, TEXT("NMVIC Def Jam GAME OVER (pad of slot %d)"), GOPadSlot);
		}
		else
		{
			BeginFade();
		}
		break;
	}
	case ENMDJPhase::Results:
	{
		const int32 Pressed = ReadPad(ResultsPadSlot, Repeat);
		StepResults(Pressed);
		break;
	}
	case ENMDJPhase::GameOver:
	{
		const int32 Pressed = ReadPad(GOPadSlot, Repeat);
		StepGameOver(Pressed, Repeat);
		break;
	}
	case ENMDJPhase::Fade:
		if (++FadeT >= FadeTicks + FadeHoldTicks)
		{
			Phase = ENMDJPhase::Done;
			UE_LOG(LogNMVictory, Log, TEXT("NMVIC Def Jam exit: %s"), bRematch ? TEXT("REMATCH, the match again from its intro") : TEXT("the menus"));
			GM->LeaveAfterVictory(bRematch);
		}
		FadeAlpha = FMath::Min(1.f, float(FadeT) / float(FadeTicks));
		break;
	default:
		break;
	}
}

void UNMVictory::StepResults(int32 Pressed)
{
	FResults& Rs = Results;
	const bool bButton = (Pressed & (int32(ENMButton::A) | int32(ENMButton::Start))) != 0;
	if (Rs.State < 9 && bButton)
	{
		Rs.State = 9;
		Rs.T = 0;
		UE_LOG(LogNMVictory, Log, TEXT("NMVIC results: the button: to the rank"));
		return;
	}
	if (Rs.State == 11)
	{
		if (bButton)
		{
			PlayMenuSound(TEXT("DJ_Menu_WCOMMON1_B06_Select"));
			UE_LOG(LogNMVictory, Log, TEXT("NMVIC results: done"));
			BeginFade();
		}
		return;
	}
	if (Rs.State == 10)
	{
		Rs.State = 11;
		return;
	}
	if (Rs.T == 0)
	{
		if (Rs.State == 5 || Rs.State == 8 || Rs.State == 9)
		{
			PlayMenuSound(TEXT("DJ_Menu_WCOMMON1_B03_Points"));
		}
		else if (Rs.State >= 1 && Rs.State != 7)
		{
			PlayMenuSound(TEXT("DJ_Menu_WCOMMON1_B09_Line"));
		}
	}
	if (++Rs.T >= RevealTicks[Rs.State])
	{
		Rs.T = 0;
		++Rs.State;
	}
}

void UNMVictory::StepGameOver(int32 Pressed, int32 Repeat)
{
	++GOTick;
	switch (GOState)
	{
	case 0:
	case 1:
		if (++GOStateT > 30)
		{
			GOStateT = 0;
			++GOState;
		}
		break;
	case 2:
		if (++GOStateT >= 5)
		{
			GOStateT = 0;
			GOState = 3;
		}
		break;
	case 3:
		if (Repeat & int32(ENMButton::DUp))
		{
			PlayMenuSound(GOCursor == 1 ? TEXT("DJ_Menu_WCOMMON1_B08_Move") : TEXT("DJ_Menu_WCOMMON1_B07_Edge"));
			GOCursor = 0;
		}
		else if (Repeat & int32(ENMButton::DDown))
		{
			PlayMenuSound(GOCursor == 0 ? TEXT("DJ_Menu_WCOMMON1_B08_Move") : TEXT("DJ_Menu_WCOMMON1_B07_Edge"));
			GOCursor = 1;
		}
		else if (Pressed & (int32(ENMButton::A) | int32(ENMButton::Start)))
		{
			PlayMenuSound(TEXT("DJ_Menu_WCOMMON1_B06_Select"));
			GOState = 4;
			bRematch = GOCursor == 0;
			UE_LOG(LogNMVictory, Log, TEXT("NMVIC GAME OVER: %s"), bRematch ? TEXT("REMATCH") : TEXT("QUIT"));
			BeginFade();
		}
		break;
	default:
		break;
	}
}

void UNMVictory::BeginFade()
{
	Phase = ENMDJPhase::Fade;
	FadeT = 0;
	if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(GM))
	{
		Music->Step(0, SmoothStopTicks, 0);
	}
	if (UNMMatchFX* FX = GM->GetMatchFX())
	{
		if (UNMCrowd* Crowd = FX->GetCrowd())
		{
			Crowd->FadeAllOut(SmoothStopTicks);
		}
	}
	UE_LOG(LogNMVictory, Log, TEXT("NMVIC Def Jam fade and SmoothStop (%.2f real s after the decision)"), FPlatformTime::Seconds() - DecisionRealTime);
}

bool UNMVictoryWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return true;
	}
	Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("NMVictory"));
	WidgetTree->RootWidget = Root;
	for (int32 I = 0; I < 240; ++I)
	{
		UImage* Img = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Img))
		{
			S->SetAutoSize(false);
		}
		Img->SetVisibility(ESlateVisibility::Hidden);
		Pool.Add(Img);
	}
	return true;
}

UTexture2D* UNMVictoryWidget::Tex(const TCHAR* Name)
{
	if (TObjectPtr<UTexture2D>* Found = Cache.Find(Name))
	{
		return *Found;
	}
	UTexture2D* T = LoadObject<UTexture2D>(nullptr, *NMPaths::Object(NMPaths::DefJamHUD, Name), nullptr, LOAD_NoWarn);
	UE_CLOG(!T, LogNMVictory, Error, TEXT("NMVIC no HUD/DefJam/%s (Scripts/prjaki_def_jam_victory_hud.py, PRJAKI_ONLY=victoryhud)"), Name);
	Cache.Add(Name, T);
	return T;
}

UTexture2D* UNMVictoryWidget::JapaneseFont()
{
	if (TObjectPtr<UTexture2D>* Found = Cache.Find(TEXT("vpw2_font_glyphs")))
	{
		return *Found;
	}
	UTexture2D* T = NMVpw2Glyphs::Atlas();
	Cache.Add(TEXT("vpw2_font_glyphs"), T);
	return T;
}

namespace
{
	/** The banner font's glyph height in texels, so VPW2's 25-texel letters stand as tall. */
	float BannerJapaneseScale()
	{
		const UNMBitmapFont* B = DJFont(true);
		return B && B->Glyphs.Num() > 0 ? float(B->Glyphs[0].Height) / float(NMVpw2Glyphs::Height()) : 2.f;
	}
	const FNMFontGlyph* BannerGlyph(const UNMBitmapFont* B, TCHAR Ch)
	{
		const FNMFontGlyph* G = nullptr;
		for (const FNMFontGlyph& Gl : B ? B->Glyphs : TArray<FNMFontGlyph>())
		{
			G = Gl.Character.Len() > 0 && Gl.Character[0] == Ch ? &Gl : G;
		}
		return G;
	}
}

void UNMVictoryWidget::Put(UTexture2D* T, float X0, float Y0, float X1, float Y1, float U0, float V0, float U1, float V1, const FLinearColor& C)
{
	if (!Pool.IsValidIndex(Used) || C.A <= 0.f || X1 <= X0 || Y1 <= Y0)
	{
		return;
	}
	UImage* Img = Pool[Used++];
	FSlateBrush Brush;
	if (T)
	{
		Brush.SetResourceObject(T);
		const float W = FMath::Max(1.f, float(T->GetSizeX())), H = FMath::Max(1.f, float(T->GetSizeY()));
		Brush.SetUVRegion(FBox2f(FVector2f(U0 / W, V0 / H), FVector2f(U1 / W, V1 / H)));
	}
	Img->SetBrush(Brush);
	Img->SetColorAndOpacity(C);
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Img->Slot))
	{
		S->SetPosition(FVector2D(OffsetX + X0 * Scale, Y0 * Scale));
		S->SetSize(FVector2D((X1 - X0) * Scale, (Y1 - Y0) * Scale));
	}
	Img->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UNMVictoryWidget::PutFill(float X0, float Y0, float X1, float Y1, const FLinearColor& C)
{
	Put(nullptr, X0, Y0, X1, Y1, 0.f, 0.f, 1.f, 1.f, C);
}

float UNMVictoryWidget::MenuText(const FString& S, const TCHAR* StyleName, float X, float Y, const FLinearColor& C, bool bDraw, float SX, float SY)
{
	// A VPW2 wrestler's Japanese letters use VPW2's own glyphs and advance.
	const UNMDefJamVictoryHudData* Hud = DJHud();
	const UNMBitmapFont* MenuFont = DJFont(false);
	if (!Hud || !MenuFont || Hud->TextStyles.Num() == 0)
	{
		return 0.f;
	}
	const FNMDefJamTextStyle* St = &Hud->TextStyles[0];
	for (const FNMDefJamTextStyle& T : Hud->TextStyles)
	{
		if (T.Name == StyleName)
		{
			St = &T;
		}
	}
	UTexture2D* Font = bDraw ? MenuFont->Atlas.LoadSynchronous() : nullptr;
	float Pen = X;
	for (const TCHAR Ch : S)
	{
		const FNMFontGlyph* G = MenuFont->Find(Ch);
		if (!G && NMVpw2Glyphs::Has(Ch))
		{
			const float K = St->WidthScale * 1.25f * SX;
			if (const FNMFontGlyph* J = NMVpw2Glyphs::Find(Ch); J && bDraw)
			{
				Put(JapaneseFont(), Pen, Y, Pen + J->Width * K, Y + St->Height * SY, float(J->X), float(J->Y), float(J->X + J->Width), float(J->Y + J->Height), C);
			}
			Pen += NMVpw2Glyphs::Advance(Ch) * K;
			continue;
		}
		if (!G || Ch == TEXT(' '))
		{
			Pen += St->SpaceAdvance * SX;
			continue;
		}
		const float W = FMath::FloorToFloat(float(G->Width) * 16.f * St->WidthScale) / 16.f * 1.25f * SX;
		if (bDraw)
		{
			Put(Font, Pen, Y, Pen + W, Y + St->Height * SY, float(G->X), float(G->Y), float(G->X + G->Width), float(G->Y + G->Height), C);
		}
		Pen += W;
	}
	return Pen - X;
}

float UNMVictoryWidget::BannerWidth(const FString& S, float SX) const
{
	float W = 0.f;
	const UNMBitmapFont* B = DJFont(true);
	for (const TCHAR Ch : S)
	{
		const FNMFontGlyph* G = BannerGlyph(B, Ch);
		if (!G && NMVpw2Glyphs::Has(Ch))
		{
			W += NMVpw2Glyphs::Advance(Ch) * BannerJapaneseScale() * SX;
			continue;
		}
		W += (G ? float(G->Width) : 16.f) * SX + 1.f;
	}
	return W;
}

void UNMVictoryWidget::BannerText(const FString& S, float X, float TopY, float SX, float SY, const FLinearColor& C)
{
	const UNMBitmapFont* B = DJFont(true);
	UTexture2D* Font = B ? B->Atlas.LoadSynchronous() : nullptr;
	float Pen = X;
	for (const TCHAR Ch : S)
	{
		const FNMFontGlyph* G = BannerGlyph(B, Ch);
		if (!G && NMVpw2Glyphs::Has(Ch))
		{
			const float K = BannerJapaneseScale();
			if (const FNMFontGlyph* J = NMVpw2Glyphs::Find(Ch))
			{
				Put(JapaneseFont(), Pen, TopY, Pen + J->Width * K * SX, TopY + J->Height * K * SY, float(J->X), float(J->Y), float(J->X + J->Width), float(J->Y + J->Height), C);
			}
			Pen += NMVpw2Glyphs::Advance(Ch) * K * SX;
			continue;
		}
		if (!G)
		{
			Pen += 16.f * SX + 1.f;
			continue;
		}
		const float W = float(G->Width) * SX, H = float(G->Height) * SY;
		Put(Font, Pen, TopY, Pen + W, TopY + H, float(G->X), float(G->Y), float(G->X + G->Width), float(G->Y + G->Height), C);
		Pen += W + 1.f;
	}
}

void UNMVictoryWidget::DrawWord(const UNMVictory* V)
{
	const ENMDJWord Wd = V->GetWord();
	if (Wd == ENMDJWord::None)
	{
		return;
	}
	const int32 T = V->GetWordT();
	UTexture2D* Art = Tex(Wd == ENMDJWord::KO ? TEXT("dj_word_ko") : Wd == ENMDJWord::Pin ? TEXT("dj_word_pin") : TEXT("dj_word_submit"));
	if (!Art)
	{
		return;
	}
	const float W = Wd == ENMDJWord::Submit ? 256.f : 128.f, H = 64.f, CX = 320.f, CY = 208.f;
	const float U1 = float(Art->GetSizeX()), V1 = float(Art->GetSizeY());
	if (T < 130)
	{
		const float A = T < 10 ? 0.05f * T : 0.5f - 0.025f * (T - 10);
		const float GW = (T < 10 ? 0.1f * T : 1.f + 0.3f * (T - 10)) * W, GH = (T < 10 ? 6.f - 0.5f * T : 1.f) * H;
		if (A > 0.f)
		{
			Put(Art, CX - GW * 0.5f, CY - GH * 0.5f, CX + GW * 0.5f, CY + GH * 0.5f, 0.f, 0.f, U1, V1, FLinearColor(1.f, 1.f, 1.f, GsAlpha(A)));
		}
	}
	const float SA = T < 10 ? 0.f : T < 130 ? 1.f : 1.f - 0.1f * (T - 130);
	const float O = T < 10 ? 0.f : FMath::Min(4.f, 0.1f * (T - 10));
	Put(Art, CX - W * 0.5f + O, CY - H * 0.5f + O, CX + W * 0.5f + O, CY + H * 0.5f + O, 0.f, 0.f, U1, V1, FLinearColor(0.f, 0.f, 0.f, GsAlpha(SA)));
	const float MA = T < 10 ? 0.1f * T : T < 130 ? 1.f : 1.f - 0.1f * (T - 130);
	const float G = T < 10 ? 20.f * (10 - T) : T < 130 ? 0.f : 4.f * (T - 130);
	Put(Art, CX - (W + G) * 0.5f, CY - (H + G) * 0.5f, CX + (W + G) * 0.5f, CY + (H + G) * 0.5f, 0.f, 0.f, U1, V1, FLinearColor(1.f, 1.f, 1.f, GsAlpha(MA)));
}

void UNMVictoryWidget::DrawBanner(const UNMVictory* V)
{
	const UNMEntrance* Scene = V->GetScene();
	if (!Scene)
	{
		return;
	}
	for (const UNMEntrance::FSceneText& St : Scene->GetSceneTexts())
	{
		// Drawn by this host by binding name: a spawned binding doesn't hand over its template's Style at run time.
		const ANMSequenceText* A = St.Actor.Get();
		if (!A || St.What != TEXT("Winner") || A->Clock < 0.f || A->Clock > 200.f)
		{
			continue;
		}
		const int32 T = FMath::FloorToInt(A->Clock);
		const FString& S = V->GetWinnerName();
		const float CX = A->X, LineY = A->Y;
		if (T < 130)
		{
			const float GA = T < 10 ? 0.05f * T : 0.5f - 0.025f * (T - 10);
			const float SX = T < 10 ? 0.1f * T : 1.f + 0.3f * (T - 10), SY = T < 10 ? 6.f - 0.5f * T : 1.f;
			if (GA > 0.f)
			{
				BannerText(S, CX - BannerWidth(S, SX) * 0.5f, 240.f - 25.f * SY + LineY, SX, SY, FLinearColor(1.f, 1.f, 1.f, GsAlpha(GA)));
			}
		}
		const float SA = T < 10 ? 0.f : T < 130 ? 1.f : FMath::Max(0.f, 1.f - 0.1f * (T - 130));
		const float O = T < 10 ? 0.f : FMath::Min(4.f, 0.1f * (T - 10));
		BannerText(S, CX + O - BannerWidth(S, 1.f) * 0.5f, 215.f + O + LineY, 1.f, 1.f, FLinearColor(0.f, 0.f, 0.f, GsAlpha(SA)));
		const float MS = T < 10 ? 1.f + 0.05f * (10 - T) : T < 130 ? 1.f : FMath::Min(1.5f, 1.f + 0.05f * (T - 130));
		const float MA = T < 10 ? 0.1f * T : T < 130 ? 1.f : FMath::Max(0.f, 1.f - 0.1f * (T - 130));
		BannerText(S, CX - BannerWidth(S, MS) * 0.5f, 240.f - 25.f * MS + LineY, MS, MS, FLinearColor(1.f, 1.f, 1.f, GsAlpha(MA)));
	}
}

void UNMVictoryWidget::DrawResults(const UNMVictory* V)
{
	const UNMVictory::FResults& Rs = V->GetResults();
	const FLinearColor White = DJColour(128, 128, 128, 1.f), Yellow = DJColour(128, 120, 0, 1.f), Shadow(0.f, 0.f, 0.f, 1.f);
	PutFill(43.f, 25.f, 597.f, 425.f, FLinearColor(0.f, 0.f, 0.f, 89.f / 128.f));
	Put(Tex(TEXT("dj_results_header_left")), 43.f, 25.f, 320.f, 115.f, 0.f, 0.f, 255.f, 63.f, White);
	Put(Tex(TEXT("dj_results_header_right")), 320.f, 25.f, 597.f, 115.f, 0.f, 0.f, 255.f, 63.f, White);
	Put(Tex(TEXT("dj_results_title")), 61.f, 41.f, 317.f, 76.f, 0.f, 0.f, 256.f, 32.f, White);
	if (Rs.IconRoster >= 0)
	{
		const FString Icon = FString::Printf(TEXT("dj_icon_roster%02d"), Rs.IconRoster);
		Put(Tex(*Icon), 405.f, 36.f, 441.f, 83.f, 0.f, 0.f, 64.f, 64.f, White);
	}
	const int32 P = FMath::Clamp(Rs.Badge, 0, 3) + 1;
	Put(Tex(*FString::Printf(TEXT("dj_badge_corner_p%d"), P)), 401.f, 28.f, 427.f, 54.f, 0.f, 0.f, 25.f, 25.f, White);
	Put(Tex(*FString::Printf(TEXT("dj_badge_number_p%d"), P)), 403.f, 30.f, 416.f, 49.f, 0.f, 0.f, 12.f, 18.f, White);
	MenuText(Rs.Name, TEXT("name"), 450.938f, 47.946f, Shadow);
	MenuText(Rs.Name, TEXT("name"), 448.984f, 45.938f, White);
	const bool bBonus = Rs.BonusType != 4;
	const float TimeY = bBonus ? 169.f : 147.f;
	struct FLabel { const TCHAR* Text; const TCHAR* Style; float Y; FLinearColor C; };
	const FLabel Labels[] = {
		{ TEXT("SCORE"), TEXT("label"), 125.f, White },
		{ bBonus ? BonusLabel[FMath::Clamp(Rs.BonusType, 0, 3)] : nullptr, TEXT("label"), 147.f, White },
		{ TEXT("TIME BONUS"), TEXT("label"), TimeY, White },
		{ TEXT("HEALTH BONUS"), TEXT("label"), TimeY + 22.f, White },
		{ TEXT("TOTAL POINTS"), TEXT("big"), TimeY + 44.f, Yellow },
		{ TEXT("CASH FROM POINTS"), TEXT("label"), 255.f, White },
		{ TEXT("TOTAL EARNINGS"), TEXT("big"), 277.f, Yellow },
		{ TEXT("FINAL GRADE"), TEXT("big"), 360.f, Yellow } };
	for (const FLabel& L : Labels)
	{
		if (L.Text)
		{
			MenuText(L.Text, L.Style, 61.953f + 2.031f, L.Y + 2.009f, Shadow);
			MenuText(L.Text, L.Style, 61.953f, L.Y, L.C);
		}
	}
	const auto Figure = [this, &White](const FString& S, float Y)
	{
		const float W = MenuText(S, TEXT("figure"), 0.f, 0.f, White, false);
		MenuText(S, TEXT("figure"), 490.f - W * 0.5f, Y, White);
	};
	const auto Counted = [this](const FString& S, float Y, int32 T)
	{
		T = FMath::Min(T, 30);
		if (T < 30)
		{
			const float GA = T < 10 ? 0.1f * T : 1.f - 0.05f * (T - 10);
			const float GX = T < 10 ? 3.f - 0.2f * T : 1.f + 0.075f * (T - 10), GY = T < 10 ? 3.f - 0.2f * T : 1.f;
			const float W = MenuText(S, TEXT("big"), 0.f, 0.f, FLinearColor::White, false, GX, GY);
			MenuText(S, TEXT("big"), 490.f - W * 0.5f, Y, DJColour(128, 120, 0, GsAlpha(GA)), true, GX, GY);
		}
		if (T >= 10)
		{
			const float F = 1.5f - 0.05f * (T - 10);
			const FLinearColor C = T < 30 ? DJColour(128, FMath::Max(0, int32(128.f - 8.f * F)), FMath::Max(0, int32(128.f - 128.f * F)), 1.f) : DJColour(128, 120, 0, 1.f);
			const float W = MenuText(S, TEXT("big"), 0.f, 0.f, C, false);
			MenuText(S, TEXT("big"), 490.f - W * 0.5f, Y, C);
		}
	};
	const auto Reached = [&Rs](int32 State) { return Rs.State > State || (Rs.State == State); };
	const auto LineT = [&Rs](int32 State) { return Rs.State > State ? 30 : Rs.T; };
	if (Reached(1)) { Figure(Commas(Rs.Score), 125.f); }
	if (Reached(2) && bBonus) { Figure(Commas(Rs.Bonus), 147.f); }
	if (Reached(3)) { Figure(Commas(Rs.TimeBonus), TimeY); }
	if (Reached(4)) { Figure(Commas(Rs.HealthBonus), TimeY + 22.f); }
	if (Reached(5)) { Counted(Commas(Rs.Total), TimeY + 44.f, LineT(5)); }
	if (Reached(6)) { Figure(TEXT("$") + Commas(Rs.Cash), 255.f); }
	if (Reached(8)) { Counted(TEXT("$") + Commas(Rs.Earnings), 277.f, LineT(8)); }
	if (Reached(9))
	{
		const int32 T = FMath::Min(LineT(9), 30);
		UTexture2D* Rank = Tex(*FString::Printf(TEXT("dj_rank_%d"), FMath::Clamp(Rs.Rank, 0, 5)));
		const float RU = Rank ? float(Rank->GetSizeX()) : 63.f, RV = Rank ? float(Rank->GetSizeY()) : 41.f;
		if (T < 30)
		{
			const float GA = T < 10 ? 0.1f * T : 1.f - 0.05f * (T - 10);
			const float GX = T < 10 ? 3.f - 0.2f * T : 1.f + 0.075f * (T - 10), GY = T < 10 ? 3.f - 0.2f * T : 1.f;
			Put(Rank, 449.5f - (GX - 1.f) * 40.5f, 342.f - (GY - 1.f) * 26.5f, 530.5f + (GX - 1.f) * 40.5f, 395.f + (GY - 1.f) * 26.5f, 0.f, 0.f, RU, RV,
				FLinearColor(1.f, 1.f, 1.f, GsAlpha(GA)));
		}
		if (T >= 10)
		{
			Put(Rank, 449.5f, 342.f, 530.5f, 395.f, 0.f, 0.f, RU, RV, White);
		}
	}
	if (Rs.State == 11)
	{
		Put(Tex(TEXT("dj_results_continue")), 258.f, 430.f, 382.f, 448.f, 0.f, 0.f, 124.f, 18.f, White);
	}
}

void UNMVictoryWidget::DrawGameOver(const UNMVictory* V)
{
	const int32 Tick = V->GetGameOverTick();
	PutFill(-1000.f, -1000.f, 2000.f, 2000.f, FLinearColor(0.f, 0.f, 0.f, GsAlpha(FMath::Min(1.f, float(Tick + 1) / 60.f))));
	const int32 State = V->GetGameOverState();
	if (State >= 1)
	{
		UTexture2D* Title = Tex(TEXT("dj_gameover"));
		const int32 T = State == 1 ? FMath::Min(30, Tick - 31) : 30;
		const float W = 313.f, H = 64.f, CX = 320.f, CY = 190.f;
		const float GA = T < 10 ? 0.05f * T : 0.5f - 0.025f * (T - 10);
		const float GW = (T < 10 ? 0.1f * T : 1.f + 0.3f * (T - 10)) * W, GH = (T < 10 ? 6.f - 0.5f * T : 1.f) * H;
		if (GA > 0.f)
		{
			Put(Title, CX - GW * 0.5f, CY - GH * 0.5f, CX + GW * 0.5f, CY + GH * 0.5f, 0.f, 0.f, 256.f, 64.f, FLinearColor(1.f, 1.f, 1.f, GsAlpha(GA)));
		}
		const float MA = T < 10 ? 0.1f * T : 1.f;
		const float G = T < 10 ? 20.f * (10 - T) : 0.f;
		Put(Title, CX - (W + G) * 0.5f, CY - (H + G) * 0.5f, CX + (W + G) * 0.5f, CY + (H + G) * 0.5f, 0.f, 0.f, 256.f, 64.f, FLinearColor(1.f, 1.f, 1.f, GsAlpha(MA)));
	}
	if (State >= 3)
	{
		static const TCHAR* const Items[2] = { TEXT("REMATCH"), TEXT("QUIT") };
		static const float Tops[2] = { 289.955f, 319.955f };
		for (int32 I = 0; I < 2; ++I)
		{
			const FLinearColor C = I == V->GetGameOverCursor() ? DJColour(128, 120, 0, 1.f) : DJColour(128, 128, 128, 1.f);
			const float W = MenuText(Items[I], TEXT("menu"), 0.f, 0.f, C, false);
			MenuText(Items[I], TEXT("menu"), 320.f - W * 0.5f, Tops[I], C);
		}
		const float Y = 292.f + 30.f * V->GetGameOverCursor();
		Put(Tex(TEXT("dj_cursor")), 240.f, Y, 272.f, Y + 24.f, 0.f, 0.f, 31.f, 23.f, DJColour(128, 128, 128, 1.f));
	}
}

void UNMVictoryWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const UNMVictory* V = Victory.Get();
	if (!V || !Root)
	{
		return;
	}
	const FVector2D Size = MyGeometry.GetLocalSize();
	Scale = Size.Y / 480.f;
	OffsetX = (Size.X - Size.Y * 4.f / 3.f) * 0.5f;
	Used = 0;
	const ENMDJPhase Ph = V->GetPhase();
	if (Ph != ENMDJPhase::None)
	{
		DrawWord(V);
		DrawBanner(V);
		if (Ph >= ENMDJPhase::Dim)
		{
			const float A = GsAlpha(V->GetDimAlpha());
			PutFill(-1000.f, -1000.f, 2000.f, 2000.f, FLinearColor(0.f, 0.f, 0.f, A));
		}
		if (V->ShowsResults() && Ph >= ENMDJPhase::Results)
		{
			DrawResults(V);
		}
		if (V->ShowsGameOver() && Ph >= ENMDJPhase::GameOver)
		{
			DrawGameOver(V);
		}
		if (Ph >= ENMDJPhase::Fade)
		{
			PutFill(-1000.f, -1000.f, 2000.f, 2000.f, FLinearColor(0.f, 0.f, 0.f, V->GetFadeAlpha()));
		}
	}
	for (int32 I = Used; I < Pool.Num(); ++I)
	{
		Pool[I]->SetVisibility(ESlateVisibility::Hidden);
	}
}
