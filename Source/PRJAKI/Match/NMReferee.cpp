#include "Match/NMReferee.h"
#include "Match/NMRefereePrivate.h"
#include "Match/RunIns/NMRunIns.h"
#include "Match/Types/RoyalRumble/NMRumble.h"
#include "Arena/NMArena.h"
#include "Scenes/NMVictory.h"
#include "Engine/Texture2D.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

#include "Wrestler/NMWrestler.h"
#include "FX/NMMatchFX.h"
#include "Match/NMMatchEvents.h"
#include "Arena/NMCrowd.h"
#include "Match/NMMatchGameMode.h"
#include "Match/NMReplay.h"
#include "Camera/NMMatchCamera.h"
#include "Arena/NMProps.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Core/NMPaths.h"
#include "Match/NMMatchData.h"

DEFINE_LOG_CATEGORY(LogNMReferee);

namespace
{
	// The banners and the 2D referee's animations are each game's DA_<Game>_MatchHud.
	const FNMBannerScript& DecisionBanner(const UNMMatchHudData& H, int32 I)
	{
		static const FNMBannerScript None;
		return H.Decisions.IsValidIndex(I) ? H.Decisions[I] : None;
	}

	FLinearColor Rgba(int32 R, int32 G, int32 B, float A)
	{
		return FLinearColor(R / 255.f, G / 255.f, B / 255.f, FMath::Clamp(A, 0.f, 255.f) / 255.f);
	}

	/** x0 = X - W sx ax, y0 = Y - H sy ay. */
	void PlaceSprite(FNMHudSprite& S, FName Tex, float X, float Y, float W, float H, float SX, float SY, float AX, float AY, const FLinearColor& C)
	{
		S.Texture = Tex;
		S.TopLeft = FVector2D(X - W * SX * AX, Y - H * SY * AY);
		S.Size = FVector2D(W * SX, H * SY);
		S.Color = C;
		S.bVisible = C.A > 0.f;
	}
}

namespace
{
	// Set: 0 VPW2's, 1 Revenge's, 2 WrestleMania 2000's referee animations
	const FNMRefereeAnim& RefAnimOf(int32 A, int32 Set)
	{
		const UNMMatchHudData& H = Set == 1 ? UNMMatchHudData::Revenge() : Set == 2 ? UNMMatchHudData::WM2000() : UNMMatchHudData::VPW2();
		const int32 I = FMath::Clamp(A, 0, 10);
		if (H.RefereeAnimations.IsValidIndex(I) && H.RefereeAnimations[I].Frames.Num() > 0 && H.RefereeAnimations[I].Updates.Num() >= H.RefereeAnimations[I].Frames.Num())
		{
			return H.RefereeAnimations[I];
		}
		static const FNMRefereeAnim Still = [] { FNMRefereeAnim N; N.Frames = { 0 }; N.Updates = { 1 }; return N; }();
		return Still;
	}

	const FNMShownDecision& RvShown(int32 I)
	{
		static const FNMShownDecision None;
		const TArray<FNMShownDecision>& L = UNMMatchHudData::Revenge().ShownDecisions;
		return L.IsValidIndex(I) ? L[I] : None;
	}

	FName TextureName(const TSoftObjectPtr<UTexture2D>& T)
	{
		return T.IsNull() ? NAME_None : FName(*T.ToSoftObjectPath().GetAssetName());
	}
}

ANMReferee::ANMReferee()
{
	PrimaryActorTick.bCanEverTick = false;
}

ANMReferee::FSlotSave& ANMReferee::SlotSave(int32 Slot)
{
	static FSlotSave Saves[NM::MaxBodies];
	return Saves[FMath::Clamp(Slot, 0, NM::MaxBodies - 1)];
}

void ANMReferee::ResetSlotSaves()
{
	for (int32 I = 0; I < NM::MaxBodies; ++I)
	{
		SlotSave(I) = FSlotSave();
	}
}

ANMReferee* ANMReferee::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ANMMatchGameMode* GM = World ? World->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
	return GM ? GM->GetReferee() : nullptr;
}

void ANMReferee::AddWrestler(ANMWrestler* In)
{
	if (In && NumW < NM::MaxBodies)
	{
		Wrestlers[NumW] = In;
		ResetPinTrack(NumW);
		++NumW;
		if (Replay)
		{
			Replay->AddBody(In);
		}
	}
}

void ANMReferee::ReplaceWrestler(int32 Slot, ANMWrestler* In)
{
	if (In && Slot >= 0 && Slot < NumW)
	{
		Wrestlers[Slot] = In;
		if (Replay)
		{
			Replay->ReplaceBody(Slot, In);
		}
	}
}

void ANMReferee::SetRumble(UNMRumble* In)
{
	Rumble = In;
}

bool ANMReferee::NoCount() const
{
	// func_800ED9C4
	return bMatchOver || (Rumble && Rumble->IsFrozen()) || bAreaLock || bAreaArrival;
}

void ANMReferee::BeginAreaArrival()
{
	// back from an area change: the clock, the falls and the count-out's own state are kept
	if (Replay)
	{
		Replay->ClearRecords();
	}
	HudPinClear();
	PinnedIndex = -1;
	for (int32 I = 0; I < NumW; ++I)
	{
		ResetPinTrack(I);
	}
	CountOutReset();
	if (Phase == ENMMatchPhase::Fight || Phase == ENMMatchPhase::Intro)
	{
		IntroTimer = 30;
		Phase = ENMMatchPhase::Intro;
		bAreaArrival = true;
	}
	UE_LOG(LogNMReferee, Log, TEXT("NMREF area arrival: phase 1 again at %s (no bell, no FIGHT!)"), *ClockText());
}

void ANMReferee::AddReplayBody(ANMWrestler* W2)
{
	if (Replay)
	{
		Replay->AddBody(W2);
	}
}

void ANMReferee::Setup(const FNMMatchRules& InRules, ANMWrestler* W0, ANMWrestler* W1, UNMMatchFX* InFX, bool bSkipIntro)
{
	Rules = InRules;
	RuleWord = Rules.RuleWord();
	Arena = ANMWorldSettings::ArenaOf(this);
	// a Royal Rumble keeps No Mercy's Victory Type (its own result table)
	VictoryType = Arena && !Rules.IsRoyalRumble() ? Arena->VictoryType : ENMVictoryType::NoMercy;
	int32 VicSwitch = -1;   // -NMVictoryType=0 No Mercy, 1 VPW2, 2 Def Jam, 3 WCW/nWo Revenge, whatever the arena says
	if (FParse::Value(FCommandLine::Get(), TEXT("NMVictoryType="), VicSwitch) && VicSwitch >= 0 && VicSwitch <= 3)
	{
		VictoryType = ENMVictoryType(VicSwitch);
	}
	bRefereeSprite = Arena && Arena->Referee == ENMRefereeStyle::VPW2 && Arena->RefereeFrames.Num() == 18;
	// Revenge's referee is on the HUD only in a match of two wrestlers
	bRvReferee = Arena && Arena->Referee == ENMRefereeStyle::Revenge && Arena->RefereeFrames.Num() == 19 && !Rules.IsTag() && !Rules.IsThreeWay()
		&& !Rules.IsRoyalRumble() && !Rules.IsGuestReferee();
	bRefereeSprite |= bRvReferee;
	bWmReferee = Arena && Arena->Referee == ENMRefereeStyle::WM2000 && Arena->RefereeFrames.Num() == 19 && !Rules.IsTag() && !Rules.IsThreeWay()
		&& !Rules.IsRoyalRumble() && !Rules.IsGuestReferee();
	bRefereeSprite |= bWmReferee;
	RefAnimSet = bRvReferee ? 1 : bWmReferee ? 2 : 0;
	bWmCount = Arena && Arena->CountStyle == ENMCountStyle::WM2000;
	bWmFightBanner = false;
	bVPW2Digit = Arena && Arena->CountStyle == ENMCountStyle::VPW2 && Arena->PinDigitsWhite.Num() == 3 && Arena->PinDigitsRed.Num() == 3;
	bRvCount = Arena && Arena->CountStyle == ENMCountStyle::Revenge;
	RvFightT = RvPending = RvBanner = RvSmall = -1;
	RvResultText.Reset();
	CountLimit = Rules.RingOutCount();
	TimeLimit = Rules.TimeLimitMinutes();
	Wrestlers[0] = W0;
	Wrestlers[1] = W1;
	Wrestlers[2] = Wrestlers[3] = nullptr;
	NumW = 2;
	FX = InFX;
	if (FX && FX->GetCrowd())
	{
		// the official drives the crowd's pin reactions; the count voices belong to the HUD
		FX->GetCrowd()->bObservePins = false;
		FX->GetCrowd()->bPinHudSounds = false;
		FX->GetCrowd()->SetCountArena(Arena);
	}
	Clock[0] = Clock[1] = Clock[2] = 0;
	FMemory::Memzero(Falls, sizeof(Falls));
	CountFlags = CountLimit > 0 ? 1 : 0;
	CountOutReset();
	PinnedIndex = -1;
	PinShown = 0;
	for (int32 I = 0; I < NumW; ++I)
	{
		ResetPinTrack(I);
	}
	int32 ClockStart = 0;   // -NMClockStart=<seconds> starts the match clock there
	if (FParse::Value(FCommandLine::Get(), TEXT("NMClockStart="), ClockStart) && ClockStart > 0)
	{
		Clock[0] = ClockStart / 60;
		Clock[1] = ClockStart % 60;
	}
	{
		ANMPropManager* PropManager = nullptr;
		for (TActorIterator<ANMPropManager> It(GetWorld()); It && !PropManager; ++It)
		{
			PropManager = *It;
		}
		Replay = NewObject<UNMInstantReplay>(this);
		Replay->Reset(W0, W1, PropManager, FX);
		Replay->SetVPW2Windows(VictoryType == ENMVictoryType::VPW2);
		Replay->SetRevengeWindows(VictoryType == ENMVictoryType::Revenge, Rules.IsTag() || Rules.IsHandicap());
		Replay->SetWM2000Windows(VictoryType == ENMVictoryType::WM2000, Rules.IsTag() || Rules.IsHandicap());
	}
	CameraWord = 0;
	HudFrame = 0;
	bAnimSounds = true;
	IntroTimer = 30;
	Phase = ENMMatchPhase::Intro;
	if (bSkipIntro)
	{
		Phase = ENMMatchPhase::Fight;
		bSpiritBoxes = true;
		bIntroLocked = false;
	}
	UE_LOG(LogNMReferee, Log, TEXT("NMREF rules: %s%s"), *Rules.Describe(), bSkipIntro ? TEXT(" (no intro)") : TEXT(""));
}

bool ANMReferee::TickTimer(int32 T[3], int32 Rate)
{
	// func_80138E30
	if (++T[2] < Rate)
	{
		return false;
	}
	T[2] = 0;
	if (++T[1] >= 60)
	{
		T[1] = 0;
		++T[0];
	}
	return true;
}

void ANMReferee::PlaySfx(int32 Sfx, int32 EffectsBase)
{
	// func_800173C0
	if (Arena && Arena->IsCountSoundSilent(Sfx))
	{
		UE_LOG(LogNMReferee, Log, TEXT("NMREF sfx %d: none in this count style (Silent Count Sounds)"), Sfx);
		return;
	}
	if (FX && FX->GetCrowd())
	{
		const UAudioComponent* Voice = FX->GetCrowd()->PlayVoice(Sfx, 1.f, false, true, Arena ? Arena->CountSoundFor(Sfx) : nullptr, EffectsBase);
		UE_CLOG(Sfx == 1, LogNMReferee, Log, TEXT("NMBELL sfx 1 (decision 0x%X, phase %d, audio %s)"), Decision, int32(Phase), Voice ? TEXT("on") : TEXT("off: -nosound or no channel"));
	}
}

void ANMReferee::SetCpuSlot(int32 I, bool bCpu)
{
	if (I >= 0 && I < NM::MaxBodies)
	{
		bCpuSlot[I] = bCpu;
		if (FX)
		{
			FX->SetHumanSlot(I, !bCpu);
		}
	}
}

void ANMReferee::RingBell(int32 Finish)
{
	if (VictoryType == ENMVictoryType::DefJam && UNMVictory::IsDefJamFinish(Finish) && !IsIronMan())
	{
		// Def Jam's end has no bell: its finishes are announced by their word (UNMVictory)
		UE_LOG(LogNMReferee, Log, TEXT("NMBELL none: Def Jam's Victory Type (finish flag 0x%X)"), Finish);
		return;
	}
	PlaySfx(1);
}

void ANMReferee::WinnerStands(ANMWrestler* Who)
{
	const ANMMatchGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
	if (UNMVictory* V = GM ? GM->GetVictory() : nullptr)
	{
		V->WinnerStands(Who);
	}
}

void ANMReferee::PreStep()
{
	if (!W(0) || !W(1))
	{
		return;
	}
	switch (Phase)
	{
	case ENMMatchPhase::Decided:
		FocusIndex = WinnerIndex;
		if (WinnerIndex >= 0 && LoserIndex >= 0 && bCpuSlot[WinnerIndex] && !bCpuSlot[LoserIndex])
		{
			FocusIndex = LoserIndex;
		}
		// func_80119C28: in a tag match or handicap the first winner's partner gets the winner mark too
		if (WinnerIndex >= 0 && (Rules.IsTag() || Rules.IsHandicap()))
		{
			ANMWrestler* Win = W(WinnerIndex);
			ANMWrestler* Mate = Win ? Win->GetTagPartner() : nullptr;
			if (Mate && !Win->IsGuestRef() && !Mate->IsGuestRef())
			{
				Mate->AddLossFlags(4);
			}
		}
		bMatchOver = true;
		PostTimer = 0;
		break;
	default:
		break;
	}
}

void ANMReferee::PostStep()
{
	if (!W(0) || !W(1))
	{
		return;
	}
	const bool bPlaying = Replay && Replay->IsPlaying();
	// a replay after the decision turns the anim sounds off until the next match
	if (bPlaying && bHudLocked)
	{
		bAnimSounds = false;
	}
	CameraWord = 0;
	if (!bPlaying && Replay && Phase != ENMMatchPhase::Setup)
	{
		bool bEntry = false;
		int32 Legal = 0;
		for (int32 I = 0; I < NumW; ++I)
		{
			Legal += W(I)->IsLegal() ? 1 : 0;
		}
		if (Rumble)
		{
			bEntry = Rumble->GetLockSlot() >= 0 || Legal >= 3;
		}
		else if (Rules.IsTag() || Rules.IsThreeWay())
		{
			bEntry = Legal >= 3;
		}
		else if (RunIns)
		{
			bEntry = RunIns->IsEntering();
		}
		Replay->Record(Rules.bReplay && !DefJamCutsActive(this), bEntry);
	}
	switch (Phase)
	{
	case ENMMatchPhase::Intro:
		if (bAreaArrival)
		{
			// after an area change there is no FIGHT! and no bell
			if (--IntroTimer < 0)
			{
				bAreaArrival = false;
				Phase = ENMMatchPhase::Fight;
				UE_LOG(LogNMReferee, Log, TEXT("NMREF area arrival over: the fight goes on at %s"), *ClockText());
			}
			break;
		}
		if (--IntroTimer < 0)
		{
			if (VictoryType == ENMVictoryType::Revenge)
			{
				RvFightT = 0;
			}
			else if (VictoryType == ENMVictoryType::WM2000)
			{
				StartBanner(UNMMatchHudData::WM2000().Fight, true);
				bWmFightBanner = true;
			}
			else
			{
				StartBanner(UNMMatchHudData::NoMercy().Fight);
			}
			RefereePlay(9);
			// the boxes come up on FIGHT!'s first frame, as the original shows it
			bSpiritBoxes = true;
			bIntroLocked = VictoryType == ENMVictoryType::Revenge || VictoryType == ENMVictoryType::WM2000;
			bFightBannerSeen = true;
			Phase = ENMMatchPhase::Fight;
			UE_LOG(LogNMReferee, Log, TEXT("NMREF bell: fight"));
			SoundEvent(ENMMatchEvent::MatchStart, nullptr, 0);
		}
		break;
	case ENMMatchPhase::Fight:
	{
		if (bPlaying)
		{
			CameraWord = Replay->Play(false, bAnimSounds);
			break;
		}
		if (bAreaLock)
		{
			break;
		}
		StepPins();
		bool bDecided = StepClock();
		bDecided = bDecided || StepCountOut();
		static const int32 Order[9] = { 0x8, 0x40, 0x20, 0x10, 0x100, 0x200, 0x400, 0x800, 0x1000 };
		for (int32 I = 0; I < 9 && !bDecided; ++I)
		{
			bDecided = CheckLossFlag(Order[I]);
		}
		if (bDecided)
		{
			Phase = ENMMatchPhase::Decided;
		}
		else if (Rumble && Rumble->GetCameraWord() != 0)
		{
			CameraWord = Rumble->GetCameraWord();
		}
		break;
	}
	case ENMMatchPhase::Decided:
		Phase = ENMMatchPhase::PostMatch;
		break;
	case ENMMatchPhase::PostMatch:
	{
		if (bWinnerCamera && FocusIndex >= 0 && !NM::InArea())
		{
			CameraWord = ((FocusIndex + 1) << 8) | 0x20;
		}
		if (bPlaying)
		{
			CameraWord = Replay->Play(true, bAnimSounds);
		}
		{
			const ANMMatchGameMode* VicGM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
			const UNMVictory* Vic = VicGM ? VicGM->GetVictory() : nullptr;
			if (Vic && Vic->OwnsPostMatch())
			{
				break;
			}
		}
		++PostTimer;
		if (VictoryType == ENMVictoryType::Revenge)
		{
			// Revenge: no timeout
			if (PostTimer == 90)
			{
				BuildRevengeResult();
			}
			if (PostTimer > 90 && (RawPressed & 0xD000))
			{
				PostTimer = 30000;
				UE_LOG(LogNMReferee, Log, TEXT("NMREF post-match (Revenge): A / B / Start -> out"));
			}
		}
		else if (VictoryType == ENMVictoryType::WM2000)
		{
			// WrestleMania 2000: no timeout
			if (PostTimer == 90)
			{
				BuildRevengeResult();
			}
			if (PostTimer > 90 && (RawPressed & 0xD000))
			{
				if (Replay && !Replay->IsPlaying() && Replay->IsArmed())
				{
					bWinnerCamera = false;
					Replay->RequestStart();
					UE_LOG(LogNMReferee, Log, TEXT("NMREF post-match (WrestleMania 2000): button -> replay"));
				}
				else
				{
					PostTimer = 30000;
					UE_LOG(LogNMReferee, Log, TEXT("NMREF post-match (WrestleMania 2000): A / B / Start -> out"));
				}
			}
		}
		else if (PostTimer > 90)
		{
			if (PostTimer > 270)
			{
				PostTimer = 271;
				// VPW2: waits for a button for ever
				if ((!Replay || !Replay->IsArmed()) && VictoryType != ENMVictoryType::VPW2)
				{
					PostTimer = 30000;
				}
			}
			if (RawPressed & 0xD00F)
			{
				if (Replay && !Replay->IsPlaying() && Replay->IsArmed())
				{
					bWinnerCamera = false;
					Replay->RequestStart();
					UE_LOG(LogNMReferee, Log, TEXT("NMREF post-match: button -> replay"));
				}
				else
				{
					PostTimer = 30000;
				}
			}
		}
		if (PostTimer >= 30000)
		{
			for (int32 I = 0; I < NumW; ++I)
			{
				if (const ANMWrestler* Wr = Wrestlers[I])
				{
					FSlotSave& S = SlotSave(I);
					S.B[0] = uint8(FMath::Clamp(int32(Wr->GetCondition()), 0, 255));
					S.B[1] = uint8(int32(Wr->GetBodyPart(0)));
					S.B[4] = uint8(int32(Wr->GetBodyPart(1)));
					S.B[2] = uint8(int32(Wr->GetBodyPart(2)));
					S.B[3] = uint8(int32(Wr->GetBodyPart(3)));
					S.B[5] = uint8(int32(Wr->GetBodyPart(4)));
					S.B[6] = Wr->IsBleeding() ? 1 : 0;
					S.B[7] = uint8(Wr->GetTiredPart());
					UE_LOG(LogNMReferee, Log, TEXT("NMREF slot save %d: health %d parts %d %d %d %d %d bleeding %d"), I, S.B[0], S.B[1], S.B[4],
						S.B[2], S.B[3], S.B[5], S.B[6]);
				}
			}
			bExit = true;
			Phase = ENMMatchPhase::Exit;
			UE_LOG(LogNMReferee, Log, TEXT("NMREF exit"));
		}
		break;
	}
	case ENMMatchPhase::Exit:
		if (bWinnerCamera && FocusIndex >= 0 && !NM::InArea())
		{
			CameraWord = ((FocusIndex + 1) << 8) | 0x20;
		}
		if (bPlaying)
		{
			CameraWord = Replay->Play(true, bAnimSounds);
		}
		WhiteFade = FMath::Min(255.f, WhiteFade + 8.f);
		break;
	default:
		break;
	}
	if (bQuitFade && Phase != ENMMatchPhase::Exit)
	{
		WhiteFade = FMath::Min(255.f, WhiteFade + 8.f);
	}
	StepHud();
}

// pins (func_801163C4)

void ANMReferee::ResetPinTrack(int32 I)
{
	PinnedIndex = -1;
	PinShown = 0;
	if (I >= 0 && I < NM::MaxBodies)
	{
		PinTimer[I][0] = PinTimer[I][1] = PinTimer[I][2] = 0;
	}
}

void ANMReferee::StepPins()
{
	if (Rules.IsGuestReferee())
	{
		// with a guest referee the count is his: this only tracks the pinned slot
		if (PinnedIndex != -1)
		{
			if (!W(PinnedIndex)->IsPinFlag())
			{
				HudPinClear();
				ResetPinTrack(PinnedIndex);
			}
			return;
		}
		for (int32 I = 0; I < NumW; ++I)
		{
			if (W(I)->IsPinFlag() && !(CountFlags & 2))
			{
				PinnedIndex = I;
				return;
			}
		}
		return;
	}
	if (PinnedIndex != -1)
	{
		ANMWrestler* P = W(PinnedIndex);
		if (!P->IsPinFlag())
		{
			const int32 Count = PinTimer[PinnedIndex][1], Ticks = PinTimer[PinnedIndex][2];
			if (Count == 2 && Ticks > 19)
			{
				if (!bHudLocked)
				{
					if (VictoryType == ENMVictoryType::Revenge)
					{
						StartRevengeSmall(1);
					}
					else if (VictoryType == ENMVictoryType::WM2000)
					{
						StartBanner(UNMMatchHudData::WM2000().CountTwo);
					}
					else
					{
						StartBanner(UNMMatchHudData::NoMercy().CountTwo);
					}
					RefereePlay(2);
				}
			}
			else if (RefAnim == 1)
			{
				RefereeStop();
			}
			if (FX && FX->GetCrowd())
			{
				FX->GetCrowd()->OnPinBroken(P, Count, Ticks);
			}
			SoundEvent(ENMMatchEvent::KickOut, P, Count);
			UE_LOG(LogNMReferee, Log, TEXT("NMREF pin broken on %s at %d + %d%s"), *P->GetDisplayName(), Count, Ticks,
				Count == 2 && Ticks > 19 ? TEXT(" (near fall)") : TEXT(""));
			HudPinClear();
			ResetPinTrack(PinnedIndex);
			return;
		}
		TickTimer(PinTimer[PinnedIndex], 30);
		const int32 Count = PinTimer[PinnedIndex][1];
		if (PinShown == Count)
		{
			return;
		}
		PinShown = Count;
		HudPinCount(Count);
		if (FX && FX->GetCrowd())
		{
			FX->GetCrowd()->OnPinCount(P, Count);
		}
		SoundEvent(ENMMatchEvent::PinCount, P, Count);
		UE_LOG(LogNMReferee, Log, TEXT("NMREF pin count %d on %s"), Count, *P->GetDisplayName());
		if (PinShown != 3)
		{
			return;
		}
		P->AddLossFlags(8);
		ResetPinTrack(PinnedIndex);
		return;
	}
	for (int32 I = 0; I < NumW; ++I)
	{
		if (W(I)->IsPinFlag() && !(CountFlags & 2))
		{
			PinnedIndex = I;
			UE_LOG(LogNMReferee, Log, TEXT("NMREF pin on %s"), *W(I)->GetDisplayName());
			SoundEvent(ENMMatchEvent::PinStart, W(I), W(I)->GetLocation() == ENMLocation::Ring ? 1 : 0);
			return;
		}
	}
}

// clock (func_80116AC4)

bool ANMReferee::StepClock()
{
	if (TickTimer(Clock, 30))
	{
		for (int32 I = 0; I < NumW; ++I)
		{
			W(I)->AdvanceDamageHistory();
		}
		if ((RuleWord & NMRule::Interference) && Clock[0] > 9 && !(Rules.IsStory() && bInterferenceLatch))
		{
			const int32 Chance = Rules.IsStory() ? 250 : 500;
			bInterferenceLatch = bInterferenceLatch || Rules.IsStory();
			if (FMath::RandRange(0, 999) <= Chance)
			{
				if (!(InterferencePending & 0x70))
				{
					UE_LOG(LogNMReferee, Log, TEXT("NMREF interference: both sides want their run-ins from %d:%02d"), Clock[0], Clock[1]);
				}
				InterferencePending |= 0x30;
			}
			else if (Rules.IsStory())
			{
				UE_LOG(LogNMReferee, Log, TEXT("NMREF interference: the story's one clock roll (250) failed at %d:%02d"), Clock[0], Clock[1]);
			}
		}
	}
	if (TimeLimit > 0 && Clock[0] == TimeLimit && Clock[1] == 0 && Clock[2] == 0)
	{
		RingBell();
		return DecideTimeUp();
	}
	return false;
}

bool ANMReferee::DecideTimeUp()
{
	if (IsIronMan())
	{
		// an Ironman tag: only legal members' falls count at time up, though the HUD shows both
		const bool bTagTeams = (Rules.IsTag() && NumW >= 4) || (Rules.IsHandicap() && NumW >= 3);
		if (Rules.IsTripleThreat() && NumW >= 3)
		{
			// NM's quirk, kept: the ring gather rewrites the list from its start, so with a man outside it can name the wrong slot
			int32 Idx[NM::MaxBodies] = {}, F[NM::MaxBodies] = {};
			int32 N = 0;
			for (int32 I = 0; I < NumW; ++I)
			{
				if (W(I)->IsLegal())
				{
					Idx[N] = I;
					F[N] = Falls[I];
					++N;
				}
			}
			int32 R = 0;
			for (int32 I = 0; I < NumW; ++I)
			{
				const ENMLocation L = W(I)->GetLocationArea();
				if (W(I)->IsLegal() && (L == ENMLocation::Ring || L == ENMLocation::Apron) && R < N)
				{
					Idx[R++] = I;
				}
			}
			for (int32 P = 0; P < N - 1; ++P)
			{
				for (int32 Q = 0; Q < N - 1 - P; ++Q)
				{
					if (F[Q] < F[Q + 1])
					{
						Swap(F[Q], F[Q + 1]);
						Swap(Idx[Q], Idx[Q + 1]);
					}
				}
			}
			UE_LOG(LogNMReferee, Log, TEXT("NMIRON time up (triple): falls %d %d %d, sorted slots %d %d %d (%d %d %d)"), Falls[0], Falls[1], Falls[2], Idx[0], Idx[1], Idx[2], F[0], F[1], F[2]);
			if (N >= 2 && F[0] != F[1])
			{
				RecordDecision(Idx[0], Idx[1], 0x1008400);
				return true;
			}
			RecordDecision(-1, -1, 0x9400);
			return true;
		}
		int32 TeamFalls[2] = { 0, 0 };
		for (int32 I = 0; bTagTeams && I < NumW; ++I)
		{
			TeamFalls[W(I)->IsTeamB() ? 1 : 0] += W(I)->IsLegal() ? Falls[I] : 0;
		}
		const int32 A = bTagTeams ? TeamFalls[0] : Falls[0], B = bTagTeams ? TeamFalls[1] : Falls[1];
		if (bTagTeams)
		{
			UE_LOG(LogNMReferee, Log, TEXT("NMIRON time up: team falls %d - %d"), A, B);
			if (A != B)
			{
				RecordDecision(TeamLegal(A > B ? 0 : 1), TeamLegal(A > B ? 1 : 0), 0x1008400);
				return true;
			}
			RecordDecision(-1, -1, 0x9400);
			return true;
		}
		UE_LOG(LogNMReferee, Log, TEXT("NMIRON time up: falls %d - %d"), A, B);
		if (A != B)
		{
			RecordDecision(A > B ? 0 : 1, A > B ? 1 : 0, 0x1008400);
			return true;
		}
	}
	RecordDecision(-1, -1, 0x9400);
	return true;
}

void ANMReferee::GetShownClock(int32& OutMinutes, int32& OutSeconds) const
{
	if (!IsIronMan() || TimeLimit <= 0)
	{
		OutMinutes = Clock[0];
		OutSeconds = Clock[1];
		return;
	}
	if (Clock[0] >= TimeLimit)
	{
		OutMinutes = OutSeconds = 0;
		return;
	}
	OutMinutes = Clock[1] == 0 ? TimeLimit - Clock[0] : TimeLimit - Clock[0] - 1;
	OutSeconds = Clock[1] == 0 ? 0 : 60 - Clock[1];
}

// count-out (func_801166B8)

void ANMReferee::CountOutReset()
{
	CountTimer[0] = CountTimer[1] = CountTimer[2] = 0;
	CountRemaining = CountLimit;
	CountShown = 0;
	CountFlags &= ~2;
	HudCountOutReset();
}

void ANMReferee::CountOutCount()
{
	CountTimer[0] = CountTimer[1] = CountTimer[2] = 0;
	++CountShown;
	--CountRemaining;
	HudCountOut(CountShown);
	if (CountShown > 0)
	{
		CountFlags |= 2;
	}
	UE_LOG(LogNMReferee, Log, TEXT("NMREF count-out %d (%d left)"), CountShown, CountRemaining);
}

bool ANMReferee::StepCountOut()
{
	if (!(CountFlags & 1))
	{
		return false;
	}
	if (NM::InArea())
	{
		CountOutReset();
		return false;
	}
	// the apron counts as in
	bool bOut = false;
	for (int32 I = 0; I < NumW; ++I)
	{
		if (W(I)->IsLegal() && W(I)->GetLocationArea() != ENMLocation::Ring && W(I)->GetLocationArea() != ENMLocation::Apron)
		{
			bOut = true;
		}
	}
	if (!bOut)
	{
		CountOutReset();
		return false;
	}
	if (NoCount())
	{
		return false;
	}
	if (CountRemaining != 0)
	{
		if (Rules.IsGuestReferee())
		{
			return false;
		}
		if (PinnedIndex != -1)
		{
			return false;
		}
		TickTimer(CountTimer, 30);
		const int32 Gap = CountRemaining < 3 ? 4 : CountRemaining < 6 ? 3 : 2;
		if (CountTimer[1] == Gap)
		{
			CountOutCount();
		}
		return false;
	}
	if (IsIronMan())
	{
		RingBell();
		bool bTeamOut[2] = { false, false };
		for (int32 I = 0; I < NumW; ++I)
		{
			const ENMLocation L = W(I)->GetLocationArea();
			bTeamOut[W(I)->IsTeamB() ? 1 : 0] |= W(I)->IsLegal() && L != ENMLocation::Ring && L != ENMLocation::Apron;
		}
		for (int32 I = 0; I < NumW; ++I)
		{
			if (W(I)->IsLegal() && (W(I)->GetLocationArea() == ENMLocation::Ring || W(I)->GetLocationArea() == ENMLocation::Apron)
				&& (!(Rules.IsTag() || Rules.IsHandicap()) || bTeamOut[W(I)->IsTeamB() ? 0 : 1]))
			{
				CreditFall(nullptr, I);
			}
		}
		CountOutReset();
		return false;
	}
	if (DecideCountOut())
	{
		RingBell();
		return true;
	}
	return false;
}

bool ANMReferee::DecideCountOut()
{
	if (Rules.IsThreeWay() && NumW >= 3)
	{
		return DecideCountOutThree();
	}
	if (Rules.IsTag() && NumW >= 4)
	{
		bool bOut[2] = { false, false };
		for (int32 I = 0; I < NumW; ++I)
		{
			const ENMLocation L = W(I)->GetLocationArea();
			if (W(I)->IsLegal() && !W(I)->IsLost() && (L == ENMLocation::Floor || L == ENMLocation::Table))
			{
				bOut[W(I)->IsTeamB() ? 1 : 0] = true;
			}
		}
		if (bOut[0] == bOut[1])
		{
			RecordDecision(-1, -1, 0x101400);
		}
		else
		{
			const int32 OutTeam = bOut[0] ? 0 : 1;
			int32 Loser = -1;
			for (int32 I = 0; I < NumW && Loser < 0; ++I)
			{
				const ENMLocation L = W(I)->GetLocationArea();
				Loser = (W(I)->IsLegal() && (W(I)->IsTeamB() ? 1 : 0) == OutTeam && (L == ENMLocation::Floor || L == ENMLocation::Table)) ? I : -1;
			}
			RecordDecision(TeamLegal(1 - OutTeam), Loser, 0x80400);
		}
		return true;
	}
	const bool bOutA = W(0)->GetLocationArea() == ENMLocation::Floor || W(0)->GetLocationArea() == ENMLocation::Table;
	const bool bOutB = W(1)->GetLocationArea() == ENMLocation::Floor || W(1)->GetLocationArea() == ENMLocation::Table;
	if (bOutA == bOutB)
	{
		RecordDecision(-1, -1, 0x101400);
	}
	else
	{
		RecordDecision(bOutA ? 1 : 0, bOutA ? 0 : 1, 0x80400);
	}
	return true;
}

// decisions

bool ANMReferee::CheckLossFlag(int32 Flag)
{
	if (Rules.IsRoyalRumble())
	{
		return CheckLossFlagRumble(Flag);
	}
	if (IsIronMan())
	{
		for (int32 I = 0; I < NumW; ++I)
		{
			ANMWrestler* L = W(I);
			if (!(L->GetLossFlags() & Flag))
			{
				continue;
			}
			L->ClearLossFlags(Flag);
			if (Flag == 0x400)
			{
				CreditFall(nullptr, L->GetFoulWinner());
			}
			else
			{
				L->AddLossFlags(1);
				CreditFall(L, (Rules.IsTag() || Rules.IsThreeWay()) ? LossCredit(I) : NumW == 2 ? 1 - I : (L->GetOpponent() ? L->GetOpponent()->GetSlot() : 1 - I));
			}
		}
		return false;
	}
	// func_80116CDC
	int32 Code = 0;
	switch (Flag)
	{
	case 0x8: Code = 0x4000; break;
	case 0x40: Code = 0x10000; break;
	case 0x20: Code = 0x2000; break;
	case 0x400: Code = 0x20000; break;
	case 0x800: Code = 0x40000; break;
	case 0x1000: Code = 0x2000000; break;
	case 0x200: Code = 0x810000; break;
	default: return false;
	}
	if (Flag == 0x200)
	{
		bool bAll = true, bAny = false;
		for (int32 I = 0; I < NumW; ++I)
		{
			if (W(I)->IsLegal() && !W(I)->IsGuestRef())
			{
				bAll = bAll && (W(I)->GetLossFlags() & Flag) != 0;
				bAny = bAny || (W(I)->GetLossFlags() & Flag) != 0;
			}
		}
		if (bAny && bAll)
		{
			for (int32 I = 0; I < NumW; ++I)
			{
				W(I)->ClearLossFlags(Flag);
			}
			RingBell();
			RecordDecision(-1, -1, Code | 0x400);
			return true;
		}
	}
	for (int32 I = 0; I < NumW; ++I)
	{
		ANMWrestler* L = W(I);
		if (!(L->GetLossFlags() & Flag))
		{
			continue;
		}
		L->ClearLossFlags(Flag);
		const int32 Winner = Flag == 0x400 ? L->GetFoulWinner()
			: (Flag == 0x200 && Rules.IsThreeWay()) ? (L->GetOpponent() && L->GetOpponent()->GetSlot() < NumW ? L->GetOpponent()->GetSlot() : -1)
			: (Rules.IsTag() || Rules.IsThreeWay()) ? LossCredit(I) : 1 - I;
		// func_8011723C
		L->AddLossFlags(1);
		if (Flag == 0x200)
		{
			RingBell();
		}
		RecordDecision(Winner, I, Code | 0x400);
		if (Replay && Code != 0x2000000 && Flag != 0x200 && Winner >= 0 && Winner < NumW && !DefJamCutsActive(this) && VictoryType != ENMVictoryType::DefJam)
		{
			Replay->Arm(Winner, I, Code, W(Winner)->GetAnimFramesLeftNM(), (L->GetLossFlags() & 0x80) != 0);
		}
		return true;
	}
	return false;
}

void ANMReferee::QuitMatch()
{
	RecordDecision(-1, -1, 0x1400);
	Decision = 0;
}

void ANMReferee::SoundEvent(ENMMatchEvent Type, ANMWrestler* Who, int32 Value)
{
	if (FX)
	{
		FNMMatchEvent E;
		E.Type = Type;
		E.Who = Who;
		E.Other = Who ? Who->GetOpponent() : nullptr;
		E.Value = Value;
		FX->OnMatchEvent(E);
	}
}

void ANMReferee::RecordDecision(int32 Winner, int32 Loser, int32 Code)
{
	// func_80118A20
	for (int32 I = 0; I < NumW; ++I)
	{
		W(I)->ClearLossFlags(4);
	}
	Decision = Code;
	WinnerIndex = Winner;
	LoserIndex = Loser;
	if (Winner >= 0)
	{
		W(Winner)->AddLossFlags(4);
		Decision |= 1 << Winner;
	}
	if (Loser >= 0)
	{
		W(Loser)->AddLossFlags(1);
		W(Loser)->SetLegal(false);
		Decision |= 0x10 << Loser;
	}
	if ((Rules.IsTag() || Rules.IsHandicap()) && Winner >= 0 && Loser >= 0)
	{
		Decision |= W(Winner)->IsTeamB() ? 0x100 : 0x200;
	}
	Margin =(Winner >= 0 && Loser >= 0) ? FMath::TruncToInt(FMath::Max(0.f, W(Winner)->GetCondition() - W(Loser)->GetCondition()) * 0.39215686f) : 0;
	SoundEvent(ENMMatchEvent::MatchEnd, Winner >= 0 ? W(Winner) : nullptr, Code);
	if (!bHudLocked)
	{
		ResultDelay = 30;
		ResultIndex = -1;
		switch (Code)
		{
		case 0x4400: RefereePlay(3); break;
		case 0x2400: RefereePlay(5); break;
		case 0x80400: case 0x101400: case 0x81400: RefereePlay(7); break;
		case 0x10400: case 0x9400: case 0x1008400: RefereePlay(10); break;
		default: break;
		}
		if (VictoryType == ENMVictoryType::WM2000 && (Code & 0x1000) && !(Code & (0x8000 | 0x20000 | 0x680000 | 0x100000)))
		{
			RefereePlay(10);
		}
		if (Code & 0x8000) ResultIndex = 4;
		else if (Code & 0x20000) ResultIndex = 7;
		else if (Code & 0x680000) ResultIndex = 2;
		else if (Code & 0x100000) ResultIndex = 5;
		else if (Code & 0x1000) { ResultIndex = 6; ResultDelay = 0; }
		else if (Code & 0x4000) ResultIndex = 0;
		else if (Code & 0x2000) ResultIndex = 1;
		else if (Code & 0x10000) ResultIndex = 3;
		if (Decision & 0x400)
		{
			if (ResultIndex == 0 && (Code & 0x1000))
			{
				ResultIndex = 6;
				ResultDelay = 0;
			}
			bHudLocked = true;
			bIntroLocked = true;
		}
		if (VictoryType == ENMVictoryType::Revenge && ResultIndex >= 0 && ResultIndex != 7)
		{
			// Revenge's banner by its own checks in its order; a DQ, which Revenge hasn't, keeps No Mercy's banner
			const int32 Rv = (Code & 0x8000) ? 4 : (Code & 0x1000) ? 6 : (Code & 0x4000) ? 0 : (Code & 0x2000) ? 1 : (Code & 0x10000) ? 3
				: (Code & 0x680000) ? 2 : (Code & 0x100000) ? 5 : -1;
			if (Rv >= 0)
			{
				RefereePlay(RvShown(Rv).RefereeAnimation);
				RvPending = Rv;
				RvDelay = Rv == 6 ? 0 : 30;
				ResultIndex = -1;
			}
		}
		const bool bFirstBlood = Loser >= 0 && (W(Loser)->GetLossFlags() & 0x80) != 0;
		if (VictoryType == ENMVictoryType::DefJam && (Decision & 0x400) && Winner >= 0 && UNMVictory::HasDefJamWord(Code & ~0x400, bFirstBlood))
		{
			ResultIndex = -1;
		}
	}
	if (Decision & 0x400)
	{
		const ANMMatchGameMode* VicGM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
		if (UNMVictory* Vic = VicGM ? VicGM->GetVictory() : nullptr)
		{
			Vic->OnDecision(Code & ~0x400, Winner, Loser, Loser >= 0 && (W(Loser)->GetLossFlags() & 0x80) != 0);
		}
	}
	if (Rumble && (Decision & 0x400))
	{
		Rumble->WriteResult(Decision, Winner);
	}
	if (Decision & 0x400)
	{
		if (ANMMatchGameMode* FactsGM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr)
		{
			FactsGM->NoteDecisionFacts();
		}
	}
	static const TCHAR* Names[8] = { TEXT("pinfall"), TEXT("submission"), TEXT("count-out"), TEXT("TKO"), TEXT("time up"),
		TEXT("double count-out"), TEXT("draw"), TEXT("DQ") };
	UE_LOG(LogNMReferee, Log, TEXT("NMMATCH decision 0x%X at %d:%02d: %s, winner %s, loser %s, margin %d"), Decision, Clock[0], Clock[1],
		ResultIndex >= 0 ? Names[ResultIndex] : TEXT("-"), Winner >= 0 ? *W(Winner)->GetDisplayName() : TEXT("none"),
		Loser >= 0 ? *W(Loser)->GetDisplayName() : TEXT("none"), Margin);
}

// HUD

void ANMReferee::HudPinCount(int32 N)
{
	// func_800E01A4
	if (bHudLocked || N < 1 || N > 3)
	{
		return;
	}
	if (N != PinDigit)
	{
		PinDigit = N;
		PinT = 0;
		PlaySfx(111 + N);
		RefereePlay(1);
	}
}

void ANMReferee::HudPinClear()
{
	// func_800E0158
	if (PinDigit > 0 && PinDigit < 3)
	{
		PinDigit = 0;
	}
}

void ANMReferee::HudCountOut(int32 N)
{
	// func_800E0FB4
	if (bHudLocked || N < 1 || N > 20)
	{
		return;
	}
	if (N != CountDigit || bCountFrozen)
	{
		CountDigit = N;
		CountT = 0;
		bCountFrozen = false;
		PlaySfx(87 + N);
		RefereePlay(6);
	}
}

void ANMReferee::HudCountOutReset()
{
	// func_800E0F14. An Iron Man's count-out fall leaves its "10" / "20" up until the next number or a reset
	if (CountDigit < CountLimit || bCountFrozen)
	{
		CountDigit = 0;
		CountT = -1;
		bCountFrozen = false;
	}
	else if (CountDigit > 0)
	{
		bCountFrozen = true;
	}
	if (RefAnim == 6)
	{
		RefereeStop();
	}
}

void ANMReferee::HudRopeBreak()
{
	if (VictoryType == ENMVictoryType::Revenge)
	{
		StartRevengeSmall(0);
	}
	else if (VictoryType == ENMVictoryType::WM2000)
	{
		StartBanner(UNMMatchHudData::WM2000().RopeBreak);
	}
	else
	{
		StartBanner(UNMMatchHudData::NoMercy().RopeBreak);
	}
	RefereePlay(8);
}

void ANMReferee::RefereePlay(int32 Anim)
{
	if (bRefereeSprite)
	{
		RefAnim = Anim;
		RefIndex = 0;
		RefTimer = RefAnimOf(Anim, RefAnimSet).Updates[0];
		UE_LOG(LogNMReferee, Log, TEXT("NMREF sprite anim %d"), Anim);
	}
}

void ANMReferee::RefereeStop()
{
	// func3_800EFBAC
	RefAnim = 0;
}

void ANMReferee::StepRefereeHolds()
{
	for (int32 I = 0; I < NumW; ++I)
	{
		const ANMWrestler* A = W(I);
		const bool bHold = A->State == ENMState::HoldAttacker && A->CurMove.bSubmission && A->CurMove.Continuation != 2;
		if (bHold && !bRefHold[I])
		{
			const ANMWrestler* V = A->GetOpponent();
			if ((V->Location == ENMLocation::Ring || (RuleWord & NMRule::FallsAnywhere)) && A->IsLegal() && V->IsLegal())
			{
				RefereePlay(4);
			}
		}
		else if (!bHold && bRefHold[I] && !(A->HoldBits & (4 | 8)) && A->IsLegal() && A->GetOpponent() && A->GetOpponent()->IsLegal() && !bHudLocked)
		{
			RefereeStop();
		}
		bRefHold[I] = bHold;
	}
}

void ANMReferee::StepReferee(bool bHide)
{
	if (!bRefereeSprite)
	{
		return;
	}
	StepRefereeHolds();
	if (RefAnim != 0 && --RefTimer <= 0)
	{
		const FNMRefereeAnim& Cur = RefAnimOf(RefAnim, RefAnimSet);
		if (++RefIndex >= Cur.Frames.Num() && RefAnim != 4)
		{
			RefereeStop();
		}
		else
		{
			RefIndex %= Cur.Frames.Num();
			RefTimer = Cur.Updates[RefIndex];
		}
	}
	if (RefAnim != 0)
	{
		RefFrame = RefAnimOf(RefAnim, RefAnimSet).Frames[RefIndex];
		RefX = 128 - RefX < 2 ? 128 : RefX + (128 - RefX) / 2;
	}
	else
	{
		RefX = RefX >= 20 ? RefX - 20 : 0;
	}
	FNMHudSprite& S = Hud[NMHudSlot::Referee];
	S.bVisible = RefX > 0 && !bHide;
	S.Direct = Arena->RefereeFrames[RefFrame];
	S.Anchor = 1.f;
	S.Size = FVector2D(128.f, 128.f);
	S.TopLeft = FVector2D(480.f - RefX, RefFrame < 5 ? 80.f : 111.f);
	S.Color = FLinearColor::White;
}

void ANMReferee::YouGotIt()
{
	StartBanner(UNMMatchHudData::NoMercy().YouGotIt);
}

bool ANMReferee::StartBanner(const FNMBannerScript& InScript, bool bIsWmFight)
{
	// func_800DCC74
	if (bScriptOn)
	{
		return false;
	}
	ActiveScript = InScript;   // a copy: an edit of the asset mid-banner can't pull its steps away
	bScriptOn = true;
	bScriptIsWmFight = bIsWmFight;
	ScriptPC = 0;
	RunBanner();
	return true;
}

void ANMReferee::RunBanner()
{
	// func_800DCC9C
	while (bScriptOn)
	{
		if (ScriptPC >= ActiveScript.Steps.Num())
		{
			bool bBusy = false;
			for (const FBannerChannel& C : Banner)
			{
				bBusy |= C.T > 0;
			}
			if (!bBusy)
			{
				bScriptOn = false;
				bScriptIsWmFight = false;
			}
			return;
		}
		const FNMBannerStep& Step = ActiveScript.Steps[ScriptPC];
		FBannerChannel& C = Banner[Step.Layer & 3];
		if (C.T > 0)
		{
			return;
		}
		if (Step.Action == ENMBannerAction::Move)
		{
			const int32 Dur = Step.Time & 7;
			C.T = Dur ? 4 * (Dur - 1) + 1 : 0;
			C.TX = float(Step.X & 0xFF) * 2.f;
			C.TY = float(Step.Y & 0xFF);
			C.TA = float(Step.Alpha & 0xFF);
			if (Step.bWide) C.SX = 4.f;
			if (Step.bTall) C.SY = 3.f;
			if (C.T == 0)
			{
				C.X = C.TX; C.Y = C.TY; C.A = C.TA;
			}
		}
		else if (Step.Action == ENMBannerAction::PlaySound)
		{
			if (ActiveScript.Sounds == ENMBannerSounds::VPW2)
			{
				// VPW2's sfx table doesn't retrigger
				const FString Name = FString::Printf(TEXT("SFX_%02X"), Step.Sound);
				if (USoundBase* S = LoadObject<USoundBase>(nullptr, *NMPaths::Object(NMPaths::VPW2Voice, *Name), nullptr, LOAD_NoWarn))
				{
					UGameplayStatics::PlaySound2D(this, S);
				}
				UE_LOG(LogNMReferee, Log, TEXT("NMREF VPW2 banner sound %s"), *Name);
			}
			else if (ActiveScript.Sounds == ENMBannerSounds::WM2000)
			{
				if (USoundBase* S = LoadObject<USoundBase>(nullptr, *NMPaths::WM2000Sfx(Step.Sound), nullptr, LOAD_NoWarn))
				{
					UGameplayStatics::PlaySound2D(this, S);
				}
				UE_LOG(LogNMReferee, Log, TEXT("NMREF WrestleMania 2000 banner sound SFX_WM_%03d"), Step.Sound);
			}
			else
			{
				PlaySfx(Step.Sound, Step.bReverb ? 30 : 0);
			}
		}
		else
		{
			if (C.bHasSprite && C.A > 0.f)
			{
				C.A = 0.f;
				return;
			}
			C.Texture = TextureName(Step.Sprite);
			C.bHasSprite = true;
			C.A = 0.f;
		}
		++ScriptPC;
	}
}

void ANMReferee::StepHud()
{
	const bool bPaused = IsReplayPlaying();
	++HudFrame;
	StepReferee(bPaused);
	// func_800DD340
	FNMHudSprite& PG = Hud[NMHudSlot::PinGlow];
	FNMHudSprite& PW = Hud[NMHudSlot::PinWhite];
	PG.bVisible = PW.bVisible = false;
	if (PinDigit > 0 && !bPaused && bVPW2Digit)
	{
		// func_800EA0BC
		auto Layer = [this](FNMHudSprite& S, UTexture2D* Tex, float SX, const FLinearColor& C)
		{
			PlaceSprite(S, NAME_None, 240.f, 10.f, 64.f, 64.f, SX, 1.5f, 0.5f, -0.2f, C);
			S.Direct = Tex;
		};
		UTexture2D* WhiteTex = Arena->PinDigitsWhite[PinDigit - 1];
		UTexture2D* RedTex = Arena->PinDigitsRed[PinDigit - 1];
		if (PinT <= 5)
		{
			Layer(PW, RedTex, 7.f - PinT, Rgba(255, 0, 0, 95.f + 32.f * PinT));
		}
		else if (PinT <= 26)
		{
			Layer(PG, WhiteTex, 2.f, Rgba(255, 255, 255, PinT <= 23 ? 255.f : 255.f - 90.f * (PinT - 24)));
		}
		if (++PinT >= 28)
		{
			PinDigit = 0;
		}
	}
	else if (PinDigit > 0 && !bPaused && bRvCount)
	{
		PG.Direct = PW.Direct = nullptr;
		if (PinT <= 5)
		{
			const float S = float(3.0 - 0.33 * PinT);
			PlaceSprite(PG, FName(*FString::Printf(TEXT("rv_pin_glow_%d"), PinDigit)), 240.f, 10.f, 64.f, 64.f, S, S, 0.5f, -0.2f, Rgba(255, 255, 255, 95.f + 32.f * PinT));
		}
		else if (PinT <= 26)
		{
			PlaceSprite(PW, FName(*FString::Printf(TEXT("rv_pin_white_%d"), PinDigit)), 240.f, 10.f, 64.f, 64.f, 2.f, 1.5f, 0.5f, -0.2f,
				Rgba(255, 255, 255, PinT <= 23 ? 255.f : 255.f - 90.f * (PinT - 24)));
		}
		if (++PinT >= 27)
		{
			PinDigit = 0;
		}
	}
	else if (PinDigit > 0 && !bPaused)
	{
		const FName White(*(bWmCount ? FString::Printf(TEXT("wm_pin_white_%d"), PinDigit) : FString::Printf(TEXT("pin_%d_white_mask"), PinDigit)));
		const FName Glow(*(bWmCount ? FString::Printf(TEXT("wm_pin_red_%d"), PinDigit) : FString::Printf(TEXT("pin_%d_glow_mask"), PinDigit)));
		if (PinT <= 5)
		{
			PlaceSprite(PG, Glow, 240.f, 10.f, 64.f, 64.f, 7.f - PinT, 1.5f, 0.5f, -0.2f, Rgba(255, 0, 0, 95.f + 32.f * PinT));
		}
		else if (PinT <= 26)
		{
			const float A = PinT <= 23 ? 255.f : 255.f - 90.f * (PinT - 24);
			PlaceSprite(PW, White, 240.f, 10.f, 64.f, 64.f, 2.f, 1.5f, 0.5f, -0.2f, Rgba(255, 255, 255, A));
		}
		if (++PinT >= 28)
		{
			PinDigit = 0;
		}
	}
	// func_800DD5F4
	if (bCountFrozen && bPaused)
	{
		bCountFrozen = false;
		CountDigit = 0;
		CountT = -1;
	}
	for (int32 S = NMHudSlot::CountGlowTens; S <= NMHudSlot::CountWhiteOnes && !bCountFrozen; ++S)
	{
		Hud[S].bVisible = false;
	}
	if (CountDigit > 0 && CountT >= 0 && !bPaused && !bCountFrozen)
	{
		const int32 N = CountDigit;
		const bool b20 = CountLimit >= 20;
		const int32 Lo = b20 ? 15 : 5, Mid = b20 ? 18 : 8;
		const FColor Target = N <= Lo ? FColor(0, 255, 175) : N <= Mid ? FColor(255, 255, 0) : FColor(255, 0, 0);
		const int32 Base = b20 ? 10 : 0;
		const int32 Rel = N - Base;
		const int32 D = (Rel < 5 || Rel == 10) ? 28 : Rel <= 7 ? 58 : 88;
		const int32 T = CountT;
		const float DigitX = bRefereeSprite ? 160.f : 0.f, DigitY = bRefereeSprite ? 52.f : 16.f;
		auto Draw = [&](int32 GlowSlot, int32 WhiteSlot, int32 Digit, float BaseX)
		{
			const float X = BaseX + DigitX;
			Hud[GlowSlot].Anchor = Hud[WhiteSlot].Anchor = bRefereeSprite ? 1.f : 0.5f;
			const FName White(*(bRvCount ? FString::Printf(TEXT("rv_count_white_%d"), Digit) : bWmCount ? FString::Printf(TEXT("wm_count_white_%d"), Digit)
				: FString::Printf(TEXT("count_%d_white_mask"), Digit)));
			const FName Glow(*(bRvCount ? FString::Printf(TEXT("rv_count_glow_%d"), Digit) : bWmCount ? FString::Printf(TEXT("wm_count_glow_%d"), Digit)
				: FString::Printf(TEXT("count_%d_glow_mask"), Digit)));
			if (bRvCount)
			{
				if (T <= 5)
				{
					PlaceSprite(Hud[GlowSlot], Glow, X, DigitY, 32.f, 32.f, 1.5f, 1.5f, 0.5f, 0.f, Rgba(255, 255, 255, 255.f));
					PlaceSprite(Hud[WhiteSlot], White, X, DigitY, 32.f, 32.f, 1.5f, 1.5f, 0.5f, 0.f, Rgba(255, 255, 255, 255.f));
				}
				else if (T <= 29)
				{
					auto Ch = [T](int32 Tg) { return int32(uint8(255 - ((255 - Tg) / 24) * (T - 6))); };
					PlaceSprite(Hud[GlowSlot], Glow, X, DigitY, 32.f, 32.f, 1.5f, 1.5f, 0.5f, 0.f,
						Rgba(Ch(Target.R), Ch(Target.G), Ch(Target.B), 255.f - 10.f * (T - 6)));
					PlaceSprite(Hud[WhiteSlot], White, X, DigitY, 32.f, 32.f, 1.5f, 1.5f, 0.5f, 0.f, Rgba(255, 255, 255, 255.f));
				}
				else if (T < 30 + D)
				{
					PlaceSprite(Hud[WhiteSlot], White, X, DigitY, 32.f, 32.f, 1.5f, 1.5f, 0.5f, 0.f,
						Rgba(255, 255, 255, 255.f - float(T - 30) * float(255 / D)));
				}
				return;
			}
			if (T <= 2)
			{
				PlaceSprite(Hud[GlowSlot], Glow, X, DigitY, 32.f, 32.f, 1.5f, 1.5f, 0.5f, 0.f, Rgba(255, 255, 255, 255.f));
			}
			else if (T <= 29)
			{
				auto Ch = [T](int32 Tg) { return int32(uint8(255 - ((255 - Tg) / 24) * (T - 3))); };
				PlaceSprite(Hud[GlowSlot], Glow, X, DigitY, 32.f, 32.f, 1.5f, 1.5f, 0.5f, 0.f,
					Rgba(Ch(Target.R), Ch(Target.G), Ch(Target.B), 255.f - 9.f * (T - 3)));
				PlaceSprite(Hud[WhiteSlot], White, X, DigitY, 32.f, 32.f, 1.5f, 1.5f, 0.5f, 0.f, Rgba(255, 255, 255, 255.f));
			}
			else if (T < 30 + D)
			{
				PlaceSprite(Hud[WhiteSlot], White, X, DigitY, 32.f, 32.f, 1.5f, 1.5f, 0.5f, 0.f,
					Rgba(255, 255, 255, 255.f - float(T - 30) * float(255 / D)));
			}
		};
		if (N >= 10)
		{
			Draw(NMHudSlot::CountGlowTens, NMHudSlot::CountWhiteTens, N / 10, 223.f);
			Draw(NMHudSlot::CountGlowOnes, NMHudSlot::CountWhiteOnes, N % 10, 256.f);
		}
		else
		{
			Draw(NMHudSlot::CountGlowOnes, NMHudSlot::CountWhiteOnes, N, 240.f);
		}
		if (++CountT >= 30 + D)
		{
			CountT = -1;
			CountDigit = 0;
		}
	}
	if (ResultIndex >= 0)
	{
		if (ResultDelay < 1)
		{
			const bool bEliminated = Rules.IsRoyalRumble() && ResultIndex != 4 && ResultIndex != 6 && ResultIndex != 7;
			const bool bVpw2 = VictoryType == ENMVictoryType::VPW2 && !bEliminated && ResultIndex != 7;
			const bool bWm2k = VictoryType == ENMVictoryType::WM2000 && !bEliminated && ResultIndex != 7;
			StartBanner(bEliminated ? UNMMatchHudData::NoMercy().Eliminated : DecisionBanner(bVpw2 ? UNMMatchHudData::VPW2() : bWm2k ? UNMMatchHudData::WM2000()
				: UNMMatchHudData::NoMercy(), ResultIndex));
			ResultIndex = -1;
		}
		else
		{
			--ResultDelay;
		}
	}
	if (RvPending >= 0)
	{
		if (RvDelay < 1)
		{
			RvBanner = RvPending;
			RvBannerT = 0;
			RvPending = -1;
		}
		else
		{
			--RvDelay;
		}
	}
	StepRevengeBanners();
	// func_800DCC9C
	for (int32 I = 0; I < 4; ++I)
	{
		FBannerChannel& C = Banner[I];
		if (C.T > 0)
		{
			const float K = 1.f / float(C.T);
			C.X += (C.TX - C.X) * K;
			C.Y += (C.TY - C.Y) * K;
			C.A += (C.TA - C.A) * K;
			C.SX += (2.f - C.SX) * K;
			C.SY += (1.5f - C.SY) * K;
			--C.T;
		}
		FNMHudSprite& S = Hud[NMHudSlot::Banner0 + I];
		if (C.bHasSprite && C.A > 0.5f)
		{
			PlaceSprite(S, C.Texture, C.X, C.Y, 128.f, 32.f, C.SX, C.SY, 0.5f, 0.5f, Rgba(255, 255, 255, C.A));
		}
		else
		{
			S.bVisible = false;
		}
	}
	RunBanner();
	if (bWmFightBanner && !(bScriptOn && bScriptIsWmFight))
	{
		bWmFightBanner = false;
		if (!bHudLocked)
		{
			bIntroLocked = false;
		}
		UE_LOG(LogNMReferee, Log, TEXT("NMREF WrestleMania 2000 FIGHT! over: the match music from here"));
	}
	if (bFightBannerSeen && !bScriptOn)
	{
		bFightBannerSeen = false;
	}
}

// WCW/nWo Revenge's banners and result text

void ANMReferee::StartRevengeSmall(int32 Which)
{
	// func_80096E34
	RvSmall = Which;
	RvSmallT = 0;
	if (Which == 0)
	{
		PlaySfx(110);
	}
}

void ANMReferee::StepRevengeBanners()
{
	for (int32 S : { NMHudSlot::RvFightA, NMHudSlot::RvFightB, NMHudSlot::RvSmallText, NMHudSlot::RvSmallGlow, NMHudSlot::RvDecision })
	{
		Hud[S].bVisible = false;
		Hud[S].Direct = nullptr;
	}
	if (RvFightT >= 0)
	{
		const int32 T = RvFightT;
		auto Put = [this](int32 Slot, const TCHAR* Tex, float A)
		{
			PlaceSprite(Hud[Slot], Tex, 240.f, 100.f, 128.f, 32.f, 2.f, 1.5f, 0.5f, 0.5f, Rgba(255, 255, 255, A));
		};
		if (T <= 3)
		{
			Put(NMHudSlot::RvFightA, TEXT("rv_banner_fight_1_glow"), 63.f * T);
		}
		else if (T <= 5)
		{
			Put(NMHudSlot::RvFightA, TEXT("rv_banner_fight_1_glow"), 255.f - 127.f * (T - 4));
			Put(NMHudSlot::RvFightB, TEXT("rv_banner_fight_glow"), 127.f * (T - 4));
		}
		else if (T <= 7)
		{
			Put(NMHudSlot::RvFightA, TEXT("rv_banner_fight_glow"), 255.f - 127.f * (T - 6));
			Put(NMHudSlot::RvFightB, TEXT("rv_banner_fight_1"), 127.f * (T - 6));
		}
		else if (T <= 9)
		{
			Put(NMHudSlot::RvFightA, TEXT("rv_banner_fight_1"), 255.f - 127.f * (T - 8));
			Put(NMHudSlot::RvFightB, TEXT("rv_banner_fight"), 127.f * (T - 8));
		}
		else if (T <= 19)
		{
			Put(NMHudSlot::RvFightA, TEXT("rv_banner_fight"), 255.f);
		}
		else if (T <= 23)
		{
			Put(NMHudSlot::RvFightA, TEXT("rv_banner_fight"), 255.f - 63.f * (T - 20));
		}
		if (T == 16)
		{
			PlaySfx(1);
			PlaySfx(108);
			UE_LOG(LogNMReferee, Log, TEXT("NMREF Revenge FIGHT!: the bell and sfx 0x4C"));
		}
		if (T >= 24)
		{
			RvFightT = -1;
			if (!bHudLocked)
			{
				bIntroLocked = false;
			}
			UE_LOG(LogNMReferee, Log, TEXT("NMREF Revenge FIGHT! over: the match music from here"));
		}
		else
		{
			++RvFightT;
		}
	}
	if (RvBanner >= 0)
	{
		const FNMShownDecision& Shown = RvShown(RvBanner);
		const int32 T = RvBannerT;
		FNMHudSprite& S = Hud[NMHudSlot::RvDecision];
		if (T <= 5)
		{
			const float K = float(3.0 - 0.33 * T);
			PlaceSprite(S, TextureName(Shown.Glow), 240.f, 42.f, 128.f, 32.f, K, K, 0.5f, -0.2f, Rgba(255, 255, 255, 95.f + 32.f * T));
		}
		else if (T <= 56)
		{
			PlaceSprite(S, TextureName(Shown.Text), 240.f, 42.f, 128.f, 32.f, 2.f, 1.5f, 0.5f, -0.2f, Rgba(255, 255, 255, T <= 53 ? 255.f : 255.f - 90.f * (T - 54)));
		}
		if (T == 6)
		{
			PlaySfx(Shown.Sound);
		}
		if (++RvBannerT >= 57)
		{
			RvBanner = -1;
		}
	}
	if (RvSmall >= 0)
	{
		const int32 T = RvSmallT;
		const FString Base = RvSmall == 0 ? TEXT("rv_banner_rope_break") : TEXT("rv_banner_two_count");
		const float X = T <= 11 ? 540.f - 25.f * T : 240.f;
		const float TextA = T <= 41 ? 255.f : 255.f - 12.f * (T - 42);
		const float GlowA = T <= 14 ? 255.f : T <= 23 ? 255.f - 30.f * (T - 15) : 0.f;
		PlaceSprite(Hud[NMHudSlot::RvSmallText], FName(*Base), X, 130.f, 128.f, 32.f, 2.f, 1.5f, 0.5f, -0.2f, Rgba(255, 255, 255, TextA));
		if (GlowA > 0.f)
		{
			PlaceSprite(Hud[NMHudSlot::RvSmallGlow], FName(*(Base + TEXT("_glow"))), X, 130.f, 128.f, 32.f, 2.f, 1.5f, 0.5f, -0.2f, Rgba(255, 255, 255, GlowA));
		}
		if (++RvSmallT >= 63)
		{
			RvSmall = -1;
		}
	}
}

void ANMReferee::BuildRevengeResult()
{
	// func_80097EF4 (the leading space of " Draw!" is Revenge's own)
	auto Name = [this](int32 I) { return I >= 0 && I < NumW && W(I) ? W(I)->GetDisplayName() : FString(); };
	const int32 Win = WinnerIndex;
	int32 LastLoser = -1, HumanLosers = 0;
	for (int32 I = 0; I < FMath::Min(NumW, 4); ++I)
	{
		if (Decision & (0x10 << I))
		{
			LastLoser = I;
			HumanLosers += bCpuSlot[I] ? 0 : 1;
		}
	}
	const bool bJudged = false;
	FString S;
	if (Rules.IsTag() || Rules.IsHandicap())
	{
		const bool bLone = Rules.IsHandicap() && Win == 2;
		if (bJudged)
		{
			S += TEXT("Win on a decision!\n\n#x");
		}
		if (Win >= 0)
		{
			S += bLone ? Name(Win) : Name(Win & ~1) + (VictoryType == ENMVictoryType::WM2000 ? TEXT(" &\n") : TEXT(" &\n\n")) + (bJudged ? TEXT("#x") : TEXT(""))
				+ Name(Win | 1);
		}
		S += bJudged ? TEXT(" ") : Win < 0 ? TEXT("Draw!") : bLone ? TEXT(" Wins!") : TEXT(" Win!");
	}
	else if (Win < 0)
	{
		S = TEXT(" Draw!");
	}
	else
	{
		const int32 Who = (!bCpuSlot[Win] || HumanLosers != 1 || LastLoser < 0) ? Win : LastLoser;
		if (bJudged)
		{
			S += Who == Win ? TEXT("Win on a decision!\n\n#x") : TEXT("Lose on a decision!\n\n#x");
		}
		S += Name(Who);
		S += bJudged ? TEXT(" ") : Who == Win ? TEXT(" Wins!") : TEXT(" Loses!");
	}
	RvResultText = S;
	RvResultTop = bJudged ? 110.f : 140.f;
	UE_LOG(LogNMReferee, Log, TEXT("NMREF Revenge result text at post-match 90: \"%s\" (decision 0x%X)"), *S.Replace(TEXT("\n"), TEXT("|")), Decision);
}

// the instant replay

bool ANMReferee::IsReplayPlaying() const
{
	return Replay && Replay->IsPlaying();
}

bool ANMReferee::IsReplayArmed() const
{
	return Replay && Replay->IsArmed();
}

void ANMReferee::StartReplay()
{
	if (Replay)
	{
		Replay->RequestStart();
		UE_LOG(LogNMReferee, Log, TEXT("NMREF post-match: the victory stance starts the replay"));
	}
}

void ANMReferee::StopReplayRecording()
{
	if (Replay)
	{
		Replay->StopRecording();
	}
}

void ANMReferee::UpdateReplayPresentation(float Alpha, float DeltaSeconds)
{
	if (Replay && Replay->IsPlaying())
	{
		Replay->Present(Alpha, DeltaSeconds);
	}
}

bool ANMReferee::IsReplayPromptShown() const
{
	// func_800DE58C
	return IsReplayPlaying() && (HudFrame & 0xC) != 0;
}
