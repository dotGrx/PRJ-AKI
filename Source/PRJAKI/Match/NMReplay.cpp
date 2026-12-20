#include "Match/NMReplay.h"

#include "Wrestler/NMWrestler.h"
#include "Arena/NMProps.h"
#include "Match/Types/Cage/NMCage.h"
#include "FX/NMMatchFX.h"
#include "Arena/NMCrowd.h"
#include "Arena/NMRopes.h"
#include "FX/NMMistFX.h"
#include "FX/NMBloodSweat.h"
#include "Match/NMMatchGameMode.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Misc/ScopeExit.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMReplay, Log, All);

void UNMInstantReplay::Reset(ANMWrestler* W0, ANMWrestler* W1, ANMPropManager* InProps, UNMMatchFX* InFX)
{
	// func_801308FC
	Wrestlers[0] = W0;
	Wrestlers[1] = W1;
	Wrestlers[2] = Wrestlers[3] = nullptr;
	NumBodies = 2;
	Props = InProps;
	FX = InFX;
	Ring.Reset();
	Ring.SetNum(Size);
	Flags = 0;
	Head = 0;
	Start = End = Offset = Cursor = Sub = 0;
	Speed = 1;
	Passes = 0;
	Focus = 0;
	Other = 1;
	CameraWord = 0;
	BreakShown.Reset();
	BrokenSince.Reset();
}

void UNMInstantReplay::ClearRecords()
{
	// at an area change the buffer empties, so the replay only ever holds the area it plays in
	Ring.Reset();
	Ring.SetNum(Size);
	Flags = 0;
	Head = 0;
	Start = End = Offset = Cursor = Sub = 0;
	Speed = 1;
	Passes = 0;
	CameraWord = 0;
	BreakShown.Reset();
	BrokenSince.Reset();
}

void UNMInstantReplay::AddBody(ANMWrestler* W2)
{
	if (W2 && NumBodies < NM::MaxBodies)
	{
		Wrestlers[NumBodies++] = W2;
	}
}

void UNMInstantReplay::ReplaceBody(int32 Slot, ANMWrestler* In)
{
	if (In && Slot >= 0 && Slot < NumBodies)
	{
		Wrestlers[Slot] = In;
	}
}

void UNMInstantReplay::CaptureObjects(FNMReplayRecord& R) const
{
	// the port records every live object actor (NM: its 7 object rows)
	R.Objects.Reset();
	const UWorld* World = Wrestlers[0] ? Wrestlers[0]->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	for (TActorIterator<ANMObject> It(World); It; ++It)
	{
		ANMObject* O = *It;
		if (!IsValid(O))
		{
			continue;
		}
		FNMReplayObject E;
		E.Object = O;
		E.Holder = -1;
		for (int32 P = 0; P < NumBodies; ++P)
		{
			if (O->GetHolder() && O->GetHolder() == Wrestlers[P])
			{
				E.Holder = P;
			}
		}
		E.Pos = O->GetActorLocation();
		E.Rot = O->GetActorQuat();
		E.bShown = !O->IsHidden();
		E.bOpen = (O->GetFlags() & ANMObject::FlagOpen) != 0;
		if (O->IsBroken())
		{
			int32& Age = BrokenSince.FindOrAdd(O, -1);
			Age = FMath::Min(Age + 1, 0x7FFF);
			E.BrokenFor = Age;
		}
		else
		{
			BrokenSince.Remove(O);
		}
		R.Objects.Add(E);
	}
	R.Mists.Reset();
	for (TActorIterator<ANMMistFX> It(World); It; ++It)
	{
		if (IsValid(*It) && !It->bReplayCopy && !It->IsDone())
		{
			FNMReplayMist M;
			M.Serial = It->GetSerial();
			M.State = It->GetFaceState();
			M.Pos = It->GetLogicPos();
			R.Mists.Add(M);
		}
	}
}

void UNMInstantReplay::Record(bool bReplayOption, bool bRunIn)
{
	if (!Wrestlers[0] || !Wrestlers[1])
	{
		return;
	}
	TArray<FNMSprayMade> Sprays;
	{
		const ANMMatchGameMode* GM = Wrestlers[0]->GetWorld() ? Wrestlers[0]->GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
		if (UNMBloodSweat* BloodSweat = GM ? GM->GetBloodSweat() : nullptr)
		{
			BloodSweat->TakeMade(Sprays);
		}
	}
	Flags &= ~(0xF * NMReplayFlag::Eligible0);
	const int32 CueBodies = FMath::Min(NumBodies, 4);
	for (int32 P = 0; P < CueBodies; ++P)
	{
		if (Wrestlers[P] && Wrestlers[P]->ReplayEligible())
		{
			Flags |= NMReplayFlag::Eligible0 << P;
		}
	}
	if (!(Flags & NMReplayFlag::StopRecord))
	{
		FNMReplayRecord& R = Ring[Head];
		for (int32 P = 0; P < NumBodies; ++P)
		{
			Wrestlers[P]->CaptureReplayPose(R.Pose[P]);
		}
		CaptureObjects(R);
		R.Sprays.Reset();
		for (const FNMSprayMade& M : Sprays)
		{
			R.Sprays.Add((M.Who & 0xFF) | (int32(M.Direction) << 8) | (M.Amount << 16));
		}
		static const bool bLogSfx = FParse::Param(FCommandLine::Get(), TEXT("NMLogReplaySfx"));
		if (bLogSfx)
		{
			UE_LOG(LogNMReplay, Log, TEXT("NMREC %d | %s %d key 0x%X | %s %d key 0x%X"), Head, *GetNameSafe(R.Pose[0].Anim), R.Pose[0].Frame, R.Pose[0].KeyBits,
				*GetNameSafe(R.Pose[1].Anim), R.Pose[1].Frame, R.Pose[1].KeyBits);
		}
		R.bCage = false;
		if (const ANMCageActor* Cage = NMCage::Get())
		{
			R.bCage = Cage->IsStanding();
			R.CageNearAlpha = uint8(FMath::Clamp(FMath::RoundToInt(Cage->GetNearAlpha()), 0, 255));
			R.CageShake = int8(FMath::RoundToInt(Cage->ShakeOffset()));
		}
		R.PropBits = 0;
		if (Props)
		{
			if (Props->GetTable() && Props->GetTable()->IsIntact()) R.PropBits |= 0x2000;
			if (Props->GetSteps(0) && Props->GetSteps(0)->IsIntact()) R.PropBits |= 0x1000;
			if (Props->GetSteps(1) && Props->GetSteps(1)->IsIntact()) R.PropBits |= 0x800;
			R.TableBits = R.StepsBits = 0;
			for (int32 I = 0; I < Props->GetTables().Num() && I < 32; ++I)
			{
				R.TableBits |= Props->GetTables()[I]->IsIntact() ? 1 << I : 0;
			}
			for (int32 I = 0; I < Props->NumSteps() && I < 32; ++I)
			{
				R.StepsBits |= Props->GetSteps(I)->IsIntact() ? 1 << I : 0;
			}
			R.Entities.SetNum(Props->GetEntities().Num());
			for (int32 I = 0; I < R.Entities.Num(); ++I)
			{
				Props->GetEntities()[I]->CaptureReplay(R.Entities[I]);
			}
		}
		if (++Head > Size - 1)
		{
			Head = 0;
			Flags |= NMReplayFlag::Wrapped;
		}
	}
	if (bRunIn)
	{
		return;
	}
	// -NMForceReplayAt=<records>: a forced in-match replay of the last 60 updates
	{
		static int32 ForceAt = -1;
		static const bool bForce = FParse::Value(FCommandLine::Get(), TEXT("NMForceReplayAt="), ForceAt);
		static int32 Recorded = 0;
		int32 ForceLen = 60, ForcePasses = 1;   // -NMForceReplayLen=<records> -NMForceReplayPasses=<n>
		FParse::Value(FCommandLine::Get(), TEXT("NMForceReplayLen="), ForceLen);
		FParse::Value(FCommandLine::Get(), TEXT("NMForceReplayPasses="), ForcePasses);
		if (bForce && ++Recorded == ForceAt)
		{
			Other = 1;
			Start = Head;
			Flags = (NMReplayFlag::Eligible0) | (Flags & NMReplayFlag::Wrapped) | NMReplayFlag::Start;
			Passes = ForcePasses;
			Offset = -ForceLen;
			Speed = 1;
			Focus = 0;
			End = Start;
			UE_LOG(LogNMReplay, Log, TEXT("NMREPLAY forced by -NMForceReplayAt"));
		}
	}
	if (!(Flags & NMReplayFlag::Armed) && bReplayOption)
	{
		for (int32 P = 0; P < CueBodies; ++P)
		{
			ANMWrestler* W = Wrestlers[P];
			ANMWrestler* O = NumBodies > 2 && W && W->GetOpponent() ? W->GetOpponent() : P < 2 ? Wrestlers[1 - P].Get() : nullptr;
			if (W && O && W->IsLegal() && O->IsLegal() && W->GetAnimFrameNM() == W->ReplayCueFrame() + 15
				&& (Flags & (NMReplayFlag::Eligible0 << P)))
			{
				Other = O->GetSlot() < NumBodies && Wrestlers[O->GetSlot()] == O ? O->GetSlot() : 1 - P;
				Start = Head;
				Flags = (NMReplayFlag::Eligible0 << P) | (Flags & NMReplayFlag::Wrapped) | NMReplayFlag::Start;
				Passes = 2;
				Offset = -15;
				Speed = 1;
				Focus = P;
				End = Start;
				UE_LOG(LogNMReplay, Log, TEXT("NMREPLAY in-match cue: %s %s frame %d (cue %d), the last 15 updates x 2"),
					*W->GetDisplayName(), *W->GetAnimName().ToString(), W->GetAnimFrameNM(), W->ReplayCueFrame());
				break;
			}
		}
	}
	if (!(Flags & NMReplayFlag::Start))
	{
		return;
	}
	const double ProfT0 = FPlatformTime::Seconds();
	Start += Offset;
	if (Start > Size - 1)
	{
		Start -= Size;
	}
	if (Start < 0)
	{
		Start += Size;
		if (!(Flags & NMReplayFlag::Wrapped))
		{
			Start = 0;
		}
	}
	if (Flags & NMReplayFlag::Armed)
	{
		while (Ring[Start].Pose[Focus].Frame > 1)
		{
			int32 Prev = Start - 1;
			if (Prev < 0)
			{
				Prev = Start + Size - 1;
				if (!(Flags & NMReplayFlag::Wrapped))
				{
					Start = 0;
					break;
				}
			}
			Start = Prev;
		}
	}
	Sub = 0;
	Cursor = Start;
	ShownCursor = Cursor;
	ShownSubIndex = 0;
	bCutShown = true;
	CameraWord = ((Focus + 1) << 8) | 0xDE;
	Flags = (Flags & ~(NMReplayFlag::Start | NMReplayFlag::TableShown)) | 0xFA;
	TableShownBits = 0;
	BreakShown.Reset();
	for (int32 P = 0; P < NumBodies; ++P)
	{
		Wrestlers[P]->BeginReplayPose();
	}
	ProfPass = 0;
	ProfUpdates = 0;
	ProfMaxGap = ProfMaxPlay = ProfMaxPresent = 0.0;
	ProfMaxGapAt = -1;
	ProfLastPlay = FPlatformTime::Seconds();
	UE_LOG(LogNMReplay, Log, TEXT("NMREPLAY start: records %d..%d (head %d), speed 1/%d, passes %d, focus %s%s (start %.2f ms)"), Start, End, Head,
		Speed, Passes, *Wrestlers[Focus]->GetDisplayName(), (Flags & NMReplayFlag::Armed) ? TEXT(" (post-match)") : TEXT(" (in-match)"),
		(ProfLastPlay - ProfT0) * 1000.0);
}

void UNMInstantReplay::Arm(int32 Winner, int32 Loser, int32 Code, int32 WinnerA2, bool bLoserFirstBlood)
{
	// func_8013111C
	if (Winner < 0 || Winner >= NumBodies)
	{
		return;
	}
	uint32 F = Flags | NMReplayFlag::Armed;
	if (bRevengeWindows && (Code == 0x10000 || Code == 0x2000 || Code == 0x4000))
	{
		if (Code == 0x10000)
		{
			Flags |= 0x300;
			Offset = -105;
			Start = Head - 90;
			F = Flags;
		}
		else if (Code == 0x2000)
		{
			Offset = -105;
			Start = Head + WinnerA2 + 3;
			F = Flags | 0x500;
		}
		else
		{
			Flags |= 0x900;
			Offset = bRevengeTeams ? -180 : -135;
			Start = bRevengeTeams ? Head + WinnerA2 + 3 : Head - 60;
			F = Flags;
		}
	}
	else if (Code == 0x10000)
	{
		Flags |= 0x300;
		Offset = -135;
		Start = bLoserFirstBlood ? Head + 3 : Head - 90;
		F = Flags;
	}
	else if (Code == 0x20000)
	{
		Offset = -60;
		Start = Head + WinnerA2 + 3;
		F = Flags | 0x1100;
	}
	else if (Code == 0x40000)
	{
		Offset = -150;
		Start = Head + WinnerA2 + 6;
		F = Flags | 0x2100;
	}
	else if (Code == 0x2000)
	{
		Offset = -135;
		Start = Head + WinnerA2 + 3;
		F = Flags | 0x500;
	}
	else if (Code == 0x4000)
	{
		Flags |= 0x900;
		Offset = bVPW2Windows ? -135 : -150;
		Start = Head - 60;
		if (bWM2000Windows)
		{
			Offset = bWM2000Teams ? -180 : -135;
			Start = bWM2000Teams ? Head + WinnerA2 + 3 : Head - 60;
		}
		F = Flags;
	}
	Flags = F;
	if (Start > Size - 1)
	{
		Start -= Size;
	}
	if (Start < 0)
	{
		Start += Size;
		if (!(Flags & NMReplayFlag::Wrapped))
		{
			Start = 0;
		}
	}
	Speed = 3;
	End = Start;
	Passes = 9999;
	Other = Loser;
	Focus = Winner;
	UE_LOG(LogNMReplay, Log, TEXT("NMREPLAY armed: code 0x%X, window end %d (head %d, winner A2 %d), offset %d"), Code, End, Head, WinnerA2, Offset);
}

void UNMInstantReplay::LogPassTiming()
{
	UE_LOG(LogNMReplay, Log, TEXT("NMREPLAY timing pass %d: %d updates, max wall gap %.1f ms (update %d), max play %.2f ms, max present %.2f ms"),
		ProfPass, ProfUpdates, ProfMaxGap * 1000.0, ProfMaxGapAt, ProfMaxPlay * 1000.0, ProfMaxPresent * 1000.0);
	++ProfPass;
	ProfUpdates = 0;
	ProfMaxGap = ProfMaxPlay = ProfMaxPresent = 0.0;
	ProfMaxGapAt = -1;
}

int32 UNMInstantReplay::Play(bool bMatchOver, bool bAnimSounds)
{
	const double ProfT0 = FPlatformTime::Seconds();
	if (ProfT0 - ProfLastPlay > ProfMaxGap)
	{
		ProfMaxGap = ProfT0 - ProfLastPlay;
		ProfMaxGapAt = ProfUpdates;
	}
	ProfLastPlay = ProfT0;
	++ProfUpdates;
	ON_SCOPE_EXIT
	{
		ProfMaxPlay = FMath::Max(ProfMaxPlay, FPlatformTime::Seconds() - ProfT0);
	};
	// func_8013140C
	int32 Word = CameraWord;
	bPassStart = (Flags & NMReplayFlag::FirstUpdate) != 0;
	if (!bPassStart)
	{
		Word &= 0xFF3F;
	}
	else if (UWorld* World = Wrestlers[0] ? Wrestlers[0]->GetWorld() : nullptr)
	{
		for (TActorIterator<ANMRopes> It(World); It; ++It)
		{
			It->ResetSide(0);
		}
	}
	Flags &= ~NMReplayFlag::FirstUpdate;
	ShownCursor = Cursor;
	bCutShown = (Flags & NMReplayFlag::NewAnimAll) != 0;
	Flags &= ~NMReplayFlag::NewAnimAll;
	const FNMReplayRecord& R = Ring[Cursor];
	static const bool bLogSfx = FParse::Param(FCommandLine::Get(), TEXT("NMLogReplaySfx"));
	if (bLogSfx)
	{
		UE_LOG(LogNMReplay, Log, TEXT("NMPLAY pass %d rec %d sub %d | %s %d key 0x%X | %s %d key 0x%X"), ProfPass, Cursor, Sub, *GetNameSafe(R.Pose[0].Anim), R.Pose[0].Frame,
			R.Pose[0].KeyBits, *GetNameSafe(R.Pose[1].Anim), R.Pose[1].Frame, R.Pose[1].KeyBits);
	}
	// sounds run on the update, so a slow render frame doesn't lose a record's sound
	for (int32 P = 0; P < NumBodies; ++P)
	{
		if (Wrestlers[P])
		{
			Wrestlers[P]->PlayReplayPoseSounds(R.Pose[P], bCutShown, bMatchOver, bAnimSounds, FX);
		}
		if (P == 0)
		{
			ApplyProps(R, bMatchOver);
			ApplyObjects(R, bMatchOver);
		}
	}
	ApplyMists(R);
	if (Sub == 0 && R.Sprays.Num() > 0)
	{
		const ANMMatchGameMode* GM = Wrestlers[0] && Wrestlers[0]->GetWorld() ? Wrestlers[0]->GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
		if (UNMBloodSweat* BloodSweat = GM ? GM->GetBloodSweat() : nullptr)
		{
			for (const int32 Packed : R.Sprays)
			{
				FNMSprayMade M;
				M.Who = Packed & 0xFF;
				M.Direction = ENMSprayDirection((Packed >> 8) & 0xFF);
				M.Amount = Packed >> 16;
				BloodSweat->ReplaySpray(M, 1.f / float(FMath::Max(1, Speed)));
			}
		}
	}
	if (Sub == 0)
	{
		Flags |= NMReplayFlag::NewRecord;
	}
	else
	{
		Flags &= ~NMReplayFlag::NewRecord;
	}
	ShownSubIndex = Sub;
	if (++Sub >= Speed)
	{
		Sub = 0;
		++Cursor;
	}
	if (Cursor > Size - 1)
	{
		Cursor = 0;
	}
	if (Cursor == End)
	{
		Cursor = Start;
		if (Passes != 9999)
		{
			--Passes;
		}
		if (Passes < 1)
		{
			Flags &= NMReplayFlag::Wrapped;
			LogPassTiming();
			UE_LOG(LogNMReplay, Log, TEXT("NMREPLAY end"));
			RestoreLive();
			return 0;
		}
		Flags = (Flags & ~NMReplayFlag::TableShown) | 0xF8;
		TableShownBits = 0;
		BreakShown.Reset();
		LogPassTiming();
		UE_LOG(LogNMReplay, Log, TEXT("NMREPLAY pass done (%d left), loop to %d"), Passes, Start);
	}
	return Word;
}

void UNMInstantReplay::ApplyProps(const FNMReplayRecord& R, bool bMatchOver)
{
	if (!Props)
	{
		return;
	}
	for (int32 I = 0; I < Props->GetTables().Num() && I < 32; ++I)
	{
		ANMAnnounceTable* T = Props->GetTables()[I];
		if (R.TableBits & (1 << I))
		{
			TableShownBits |= 1 << I;
			T->RestoreIntactLook();
		}
		else if (TableShownBits & (1 << I))
		{
			TableShownBits &= ~(1 << I);
			if (!bMatchOver && FX && FX->GetCrowd())
			{
				FX->GetCrowd()->PlayVoice(0x33, 1.f, false, true);
			}
			T->StartBreakAnim(bMatchOver);
		}
	}
	for (int32 S = 0; S < Props->NumSteps() && S < 32; ++S)
	{
		Props->GetSteps(S)->ShowReplayLook((R.StepsBits & (1 << S)) != 0);
	}
	if (ANMCageActor* Cage = NMCage::Get(); Cage && R.bCage)
	{
		Cage->ShowReplayCageLook(float(R.CageNearAlpha), float(R.CageShake));
	}
	for (int32 I = 0; I < Props->GetEntities().Num() && I < R.Entities.Num(); ++I)
	{
		Props->GetEntities()[I]->ShowReplay(R.Entities[I], 1.f / float(FMath::Max(1, Speed)), !bMatchOver);
	}
}

void UNMInstantReplay::ApplyObjects(const FNMReplayRecord& R, bool bMatchOver)
{
	// NM's weapons never break: a pass shows a break once, at the first record that has it broken
	constexpr int32 MaxAge = 45;
	for (const FNMReplayObject& E : R.Objects)
	{
		ANMObject* O = E.Object.Get();
		if (!O || !E.bShown)
		{
			continue;
		}
		if (E.BrokenFor < 0)
		{
			BreakShown.Remove(O);
			continue;
		}
		bool bSeen = false;
		BreakShown.Add(O, &bSeen);
		if (bSeen || E.BrokenFor > MaxAge)
		{
			continue;
		}
		const bool bSound = !bMatchOver && E.BrokenFor == 0;
		O->ShowReplayLook(false);
		O->PlayBreakEffects(nullptr, 1.f / float(FMath::Max(1, Speed)), bSound, E.BrokenFor);
		UE_LOG(LogNMReplay, Log, TEXT("NMREPLAY %s breaks again (record %d, %d update(s) old, speed 1/%d, %s)"), *O->GetRow().WeaponName, Cursor, E.BrokenFor, Speed,
			bSound ? TEXT("with its sound") : TEXT("silent"));
	}
}

void UNMInstantReplay::ApplyMists(const FNMReplayRecord& R)
{
	UWorld* World = Wrestlers[0] ? Wrestlers[0]->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	for (TActorIterator<ANMMistFX> It(World); It; ++It)
	{
		if (!It->bReplayCopy)
		{
			It->SetActorHiddenInGame(true);
		}
	}
	TSet<int32> Shown;
	for (const FNMReplayMist& M : R.Mists)
	{
		TObjectPtr<ANMMistFX>& Mist = ReplayMists.FindOrAdd(M.Serial);
		if (!IsValid(Mist))
		{
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Mist = World->SpawnActor<ANMMistFX>(ANMMistFX::StaticClass(), M.Pos, FRotator::ZeroRotator, P);
			if (Mist)
			{
				Mist->InitReplay(M.Serial, M.State);
			}
		}
		if (Mist)
		{
			Mist->ReplayShow(M.Pos);
			Shown.Add(M.Serial);
		}
	}
	for (TPair<int32, TObjectPtr<ANMMistFX>>& E : ReplayMists)
	{
		if (IsValid(E.Value) && !Shown.Contains(E.Key))
		{
			E.Value->ReplayHide();
		}
	}
}

void UNMInstantReplay::Present(float Alpha, float DeltaSeconds)
{
	if (!IsPlaying())
	{
		return;
	}
	const double ProfT0 = FPlatformTime::Seconds();
	ON_SCOPE_EXIT
	{
		ProfMaxPresent = FMath::Max(ProfMaxPresent, FPlatformTime::Seconds() - ProfT0);
	};
	// eased toward the next record (NM shows it unchanged for 3 updates)
	const int32 NextI = ShownCursor + 1 > Size - 1 ? 0 : ShownCursor + 1;
	const float T = FMath::Clamp((float(ShownSubIndex) + Alpha) / float(FMath::Max(1, Speed)), 0.f, 1.f);
	PresentRecord(ShownCursor, NextI != End ? NextI : -1, T, float(Speed), bCutShown, DeltaSeconds);
}

void UNMInstantReplay::BeginReel()
{
	ReelShown = -1;
}

void UNMInstantReplay::EndReel()
{
	ReelShown = -1;
	RestoreLive();
}

void UNMInstantReplay::PresentReel(float Position, float DeltaSeconds, bool bCut)
{
	const int32 Count = ReelCount();
	if (Count <= 0)
	{
		return;
	}
	const int32 Oldest = (Flags & NMReplayFlag::Wrapped) ? Head : 0;
	const int32 At = FMath::Clamp(FMath::FloorToInt(Position), 0, Count - 1);
	const int32 I = (Oldest + At) % Size;
	const int32 NextI = At + 1 < Count ? (Oldest + At + 1) % Size : -1;
	const bool bCutNow = bCut || ReelShown < 0;
	if (I != ReelShown)
	{
		ReelShown = I;
		ApplyMists(Ring[I]);
		if (Props)
		{
			for (int32 T = 0; T < Props->GetTables().Num() && T < 32; ++T)
			{
				ANMAnnounceTable* Table = Props->GetTables()[T];
				if (Ring[I].TableBits & (1 << T))
				{
					Table->RestoreIntactLook();
				}
				else
				{
					Table->ShowGone();
				}
			}
			for (int32 S = 0; S < Props->NumSteps() && S < 32; ++S)
			{
				Props->GetSteps(S)->ShowReplayLook((Ring[I].StepsBits & (1 << S)) != 0);
			}
			for (int32 E = 0; E < Props->GetEntities().Num() && E < Ring[I].Entities.Num(); ++E)
			{
				Props->GetEntities()[E]->ShowReplayStates(Ring[I].Entities[E]);
			}
			if (ANMCageActor* Cage = NMCage::Get(); Cage && Ring[I].bCage)
			{
				Cage->ShowReplayCageLook(float(Ring[I].CageNearAlpha), float(Ring[I].CageShake));
			}
		}
	}
	PresentRecord(I, NextI, FMath::Frac(FMath::Max(0.f, Position)), 1.f, bCutNow, DeltaSeconds);
}

void UNMInstantReplay::PresentRecord(int32 I, int32 NextI, float T, float Rate, bool bCut, float DeltaSeconds)
{
	const FNMReplayRecord& R = Ring[I];
	const bool bHasNext = NextI >= 0;
	for (int32 P = 0; P < NumBodies; ++P)
	{
		if (Wrestlers[P] && R.Pose[P].bValid && R.Pose[P].bHidden)
		{
			bHidTouched[P] = true;
		}
		if (Wrestlers[P] && (Wrestlers[P]->IsRunIn() || bHidTouched[P]))
		{
			Wrestlers[P]->SetActorHiddenInGame(!R.Pose[P].bValid || R.Pose[P].bHidden);
		}
		if (Wrestlers[P] && R.Pose[P].bValid)
		{
			Wrestlers[P]->PresentReplayPose(R.Pose[P], bHasNext ? &Ring[NextI].Pose[P] : nullptr, T, DeltaSeconds, Rate, bCut, FX);
		}
	}
	const UWorld* World = Wrestlers[0] ? Wrestlers[0]->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	const FNMReplayRecord* N = bHasNext ? &Ring[NextI] : nullptr;
	for (TActorIterator<ANMObject> It(World); It; ++It)
	{
		ANMObject* O = *It;
		const FNMReplayObject* E = R.Objects.FindByPredicate([O](const FNMReplayObject& X) { return X.Object.Get() == O; });
		if (!E || !E->bShown)
		{
			O->SetActorHiddenInGame(true);
			continue;
		}
		O->SetActorHiddenInGame(false);
		O->ShowReplayLook(E->BrokenFor < 0);
		if (O->IsLadder())
		{
			O->ShowReplayHinge(E->bOpen);
		}
		if (E->Holder >= 0 && Wrestlers[E->Holder])
		{
			USkeletalMeshComponent* M = Wrestlers[E->Holder]->GetBodyMesh();
			if (M && O->GetRootComponent()->GetAttachParent() != M)
			{
				const FName Bone = M->GetBoneIndex(TEXT("hand.R")) != INDEX_NONE ? FName(TEXT("hand.R")) : FName(TEXT("hand_R"));
				O->AttachToComponent(M, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Bone);
				O->SetActorRelativeTransform(O->HeldRelative(M, Bone));
			}
			continue;
		}
		if (O->GetRootComponent()->GetAttachParent())
		{
			O->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		}
		const FNMReplayObject* E2 = N ? N->Objects.FindByPredicate([O](const FNMReplayObject& X) { return X.Object.Get() == O; }) : nullptr;
		if (E2 && E2->Holder < 0)
		{
			O->SetActorLocationAndRotation(FMath::Lerp(E->Pos, E2->Pos, T), FQuat::Slerp(E->Rot, E2->Rot, T));
		}
		else
		{
			O->SetActorLocationAndRotation(E->Pos, E->Rot);
		}
	}
}

void UNMInstantReplay::RestoreLive()
{
	for (int32 P = 0; P < NumBodies; ++P)
	{
		if (bHidTouched[P] && Wrestlers[P] && !Wrestlers[P]->IsRunIn())
		{
			Wrestlers[P]->SetActorHiddenInGame(Wrestlers[P]->IsAisleHidden());
		}
		bHidTouched[P] = false;
	}
	for (TPair<int32, TObjectPtr<ANMMistFX>>& E : ReplayMists)
	{
		if (IsValid(E.Value))
		{
			E.Value->Destroy();
		}
	}
	ReplayMists.Reset();
	if (UWorld* World = Wrestlers[0] ? Wrestlers[0]->GetWorld() : nullptr)
	{
		for (TActorIterator<ANMMistFX> It(World); It; ++It)
		{
			It->SetActorHiddenInGame(false);
		}
	}
	if (ANMCageActor* Cage = NMCage::Get())
	{
		Cage->ShowLiveLook();
	}
	for (ANMWrestler* W : Wrestlers)
	{
		if (W)
		{
			W->EndReplayPose();
		}
	}
	if (const UWorld* World = Wrestlers[0] ? Wrestlers[0]->GetWorld() : nullptr)
	{
		for (TActorIterator<ANMObject> It(World); It; ++It)
		{
			ANMObject* O = *It;
			O->SetActorHiddenInGame(false);
			O->ShowReplayLook(!O->IsBroken());
			if (O->IsLadder())
			{
				O->ShowLiveHinge();
			}
			if (!O->GetHolder() && O->GetRootComponent()->GetAttachParent())
			{
				O->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			}
		}
	}
	if (Props)
	{
		for (ANMAnnounceTable* T : Props->GetTables())
		{
			// a replay cut before the break would leave a broken table standing: show it gone
			if (T->IsIntact())
			{
				T->RestoreIntactLook();
			}
			else if (T->GetAnimState() == 0)
			{
				T->ShowGone();
			}
		}
		for (int32 S = 0; S < Props->NumSteps(); ++S)
		{
			if (ANMRingSteps* St = Props->GetSteps(S))
			{
				St->ShowReplayLook(St->IsIntact());
			}
		}
		for (ANMFFNYEntity* E : Props->GetEntities())
		{
			E->RestoreLive();
		}
	}
}
