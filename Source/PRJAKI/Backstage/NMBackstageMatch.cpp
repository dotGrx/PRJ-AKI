// The backstage areas in a match: every area is loaded and hidden at the start; an area change only shows another.

#include "Backstage/NMBackstageMatch.h"

#include "Backstage/NMBackstage.h"
#include "Arena/NMArena.h"
#include "Match/NMMatchGameMode.h"
#include "Camera/NMMatchCamera.h"
#include "FX/NMMatchFX.h"
#include "Arena/NMCrowd.h"
#include "Match/NMReferee.h"
#include "UI/NMPauseMenu.h"
#include "Arena/NMProps.h"
#include "Arena/NMRingActor.h"
#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMCharacterLight.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Audio/NMReverb.h"
#include "AudioDevice.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMArea, Log, All);

void UNMBackstageMatch::LoadAreas(ANMMatchGameMode* InGM, int32 MatchArena)
{
	GM = InGM;
	UWorld* World = GM ? GM->GetWorld() : nullptr;
	ArenaVenue = MatchArena >= 0 && MatchArena <= 9 ? MatchArena : 0;
	NM::GMatchArena = ArenaVenue;
	NM::GVenue = ArenaVenue;
	const UNMArenaData* Arena = ANMWorldSettings::ArenaOf(GM);
	if (!World || !Arena || FParse::Param(FCommandLine::Get(), TEXT("NMNoBackstage")))
	{
		return;
	}
	TArray<TSoftObjectPtr<UWorld>> Maps;
	// the playing arena's stage area; -NMAllStageAreas loads all ten
	const bool bAllStages = FParse::Param(FCommandLine::Get(), TEXT("NMAllStageAreas"));
	for (int32 I = 0; I < Arena->StageAreas.Num(); ++I)
	{
		if ((I == ArenaVenue && MatchArena >= 0 && MatchArena <= 9) || bAllStages)
		{
			Maps.Add(Arena->StageAreas[I]);
		}
	}
	Maps.Append(Arena->BackstageRooms);
	int32 K = 0;
	for (const TSoftObjectPtr<UWorld>& Map : Maps)
	{
		if (Map.IsNull())
		{
			continue;
		}
		bool bOK = false;
		const FVector At = Arena->AreasOrigin + FVector(Arena->AreaSpacing * float(K), 0.f, 0.f);
		ULevelStreamingDynamic* S = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(World, Map, At, FRotator::ZeroRotator, bOK,
			FString::Printf(TEXT("NMArea_%s"), *FPackageName::GetShortName(Map.ToSoftObjectPath().GetLongPackageName())));
		if (S && bOK)
		{
			S->SetShouldBeVisible(true);
			Streams.Add(S);
			++K;
		}
		else
		{
			UE_LOG(LogNMArea, Error, TEXT("NMAREA could not load %s"), *Map.ToString());
		}
	}
	if (Streams.Num() == 0)
	{
		return;
	}
	World->FlushLevelStreaming(EFlushLevelStreamingType::Full);
	// a flush can leave a level still being made visible: flush again until every one is in
	for (int32 Tries = 0; Tries < 20; ++Tries)
	{
		bool bAll = true;
		for (const ULevelStreamingDynamic* S : Streams)
		{
			bAll &= S && S->IsLevelVisible();
		}
		if (bAll)
		{
			break;
		}
		World->FlushLevelStreaming(EFlushLevelStreamingType::Full);
	}
	for (TActorIterator<ANMBackstageArea> It(World); It; ++It)
	{
		Areas.Add(*It);
		It->SetShown(false);
	}
	FString Names;
	for (const ANMBackstageArea* A : Areas)
	{
		Names += FString::Printf(TEXT(" %d %s;"), A->Venue, *A->AreaName);
	}
	UE_LOG(LogNMArea, Log, TEXT("NMAREA loaded %d areas with the match (arena %d):%s"), Areas.Num(), ArenaVenue, *Names);
}

ANMBackstageArea* UNMBackstageMatch::FindArea(int32 Venue) const
{
	for (ANMBackstageArea* A : Areas)
	{
		if (A && A->Venue == Venue)
		{
			return A;
		}
	}
	if (GM && GM->GetWorld() && Streams.Num() > 0)
	{
		for (TActorIterator<ANMBackstageArea> It(GM->GetWorld()); It; ++It)
		{
			if (It->Venue == Venue)
			{
				const_cast<UNMBackstageMatch*>(this)->Areas.AddUnique(*It);
				return *It;
			}
		}
	}
	return nullptr;
}

NM::FRingFrame UNMBackstageMatch::ActiveFrame() const
{
	return Active ? Active->GetFrame() : NM::FrameOf(nullptr);
}

void UNMBackstageMatch::Begin(int32 StartVenue, bool bInDoorsClosed)
{
	bDoorsClosed = bInDoorsClosed;
	if (GM && GM->PropManager)
	{
		GM->PropManager->SetDoorsClosed(bDoorsClosed);
	}
	SwitchTo(StartVenue >= 10 && FindArea(StartVenue) ? StartVenue : ArenaVenue);
	if (NM::InArea())
	{
		// a match that starts in a room behaves as one that arrived there
		if (GM && GM->PropManager)
		{
			GM->PropManager->SpawnAreaWeapons();
		}
	}
}

void UNMBackstageMatch::SwitchTo(int32 Venue, bool bAreaChange)
{
	ANMBackstageArea* New = Venue >= 10 ? FindArea(Venue) : nullptr;
	if (Active && Active != New)
	{
		Active->SetShown(false);
	}
	if (New)
	{
		New->SetShown(true);
	}
	Active = New;
	NM::SetVenue(New ? Venue : ArenaVenue, New ? New->GetFrame() : NM::FRingFrame());
	if (!GM)
	{
		return;
	}
	if (GM->PropManager)
	{
		GM->PropManager->SetActiveArea(New);
	}
	if (GM->MatchCamera)
	{
		GM->MatchCamera->SetArea(New ? &New->Camera : nullptr, NM::Venue(), bAreaChange);
	}
	if (New)
	{
		NMCharacterLight::Set(GM, New->GetActorLocation() + NMCharacterLight::MatchPosition, NMCharacterLight::MatchAmbient);
	}
	else
	{
		NMCharacterLight::Reset(GM);
	}
	if (UNMCrowd* Crowd = GM->MatchFX ? GM->MatchFX->GetCrowd() : nullptr)
	{
		Crowd->SetAreaLevel(NM::Venue(), New ? New->CrowdLevel : -1);
		Crowd->SetEffectsBase(New ? New->EffectsSend : 0);
	}
	if (UNMReverbSubsystem* Reverb = UNMReverbSubsystem::Get(GM))
	{
		Reverb->SetAreaPreset(New ? New->ReverbPreset.Get() : nullptr, NM::Venue());
	}
	if (GM->PauseMenu)
	{
		GM->PauseMenu->Setup(GM->Referee, GM->MatchFX ? GM->MatchFX->GetCrowd() : nullptr, GM->MatchCamera);
	}
	UE_LOG(LogNMArea, Log, TEXT("NMAREA venue %d: %s"), NM::Venue(), New ? *New->AreaName : TEXT("the arena's ring"));
}

bool UNMBackstageMatch::RequestChange(ANMWrestler* Mover, ANMWrestler* Partner, const FNMFace& Door)
{
	// func_800EDCF4
	if (!GM || !Mover || bRequest)
	{
		return false;
	}
	if ((GM->PropManager && GM->PropManager->IsLadderMatch()) || bDoorsClosed)
	{
		return false;
	}
	const ANMDoor* D = Cast<ANMDoor>(Door.Owner);
	const int32 Here = NM::Venue();
	const int32 To = D ? D->LeadsTo(Here, ArenaVenue) : (Door.Id == 0x0A && !NM::InArea() ? Here + 10 : -1);
	if (To < 0 || (To >= 10 && !FindArea(To)) || (To < 10 && !NM::InArea()))
	{
		UE_LOG(LogNMArea, Warning, TEXT("NMAREA door 0x%X from venue %d leads to %d: nothing loaded there, refused"), Door.Id, Here, To);
		return false;
	}
	PrevVenue = Here;
	Requested = To;
	bRequest = true;
	// never hidden through a door without the hide flag, else after 4 updates (a runner 6)
	const bool bRunner = Partner == nullptr;
	const int32 Hide = (!D || D->bHideBodies) ? (bRunner ? 6 : 4) : 10000;
	Mover->StartAreaLeave(Hide, bRunner);
	if (Partner)
	{
		Partner->StartAreaLeave(Hide, false);
	}
	Order.Reset();
	Order.Emplace(Mover, bRunner ? 0x100 : 0x200);
	if (Partner)
	{
		Order.Emplace(Partner, 0x400);
	}
	TArray<TPair<float, ANMWrestler*>> Rest;
	for (int32 I = 0; I < GM->Wrestlers.Num(); ++I)
	{
		ANMWrestler* W = GM->Wrestlers[I];
		if (W && W != Mover && W != Partner && !W->IsOffStage())
		{
			Rest.Emplace(float(FVector2D::Distance(W->GetGroundPos(), Mover->GetGroundPos())), W);
		}
	}
	Rest.Sort([](const TPair<float, ANMWrestler*>& A, const TPair<float, ANMWrestler*>& B) { return A.Key < B.Key; });
	for (const TPair<float, ANMWrestler*>& R : Rest)
	{
		Order.Emplace(R.Value, 0);
	}
	Walker = Mover;
	UE_LOG(LogNMArea, Log, TEXT("NMAREA request: %s%s through door 0x%X, venue %d -> %d (hide %d)"), *Mover->GetDisplayName(), Partner ? *FString::Printf(TEXT(" with %s"),
		*Partner->GetDisplayName()) : TEXT(" alone"), Door.Id, Here, To, Hide);
	return true;
}

bool UNMBackstageMatch::IsLocked() const
{
	if (GM && GM->Referee && GM->Referee->IsAreaArrival())
	{
		return true;
	}
	for (const TObjectPtr<ANMWrestler>& W : GM ? GM->Wrestlers : TArray<TObjectPtr<ANMWrestler>>())
	{
		if (W && W->IsInAreaTransit())
		{
			return true;
		}
	}
	return false;
}

bool UNMBackstageMatch::PreStep()
{
	if (!GM)
	{
		return false;
	}
	// no world collision in the first two updates of phase 1 after an arrival
	NM::GWorldCollisionOff = GM->Referee && GM->Referee->IsAreaArrival() && GM->Referee->GetArrivalTimer() > 28;
	bool bPair = false;
	for (const TObjectPtr<ANMWrestler>& W : GM->Wrestlers)
	{
		bPair |= W && W->IsAreaPairOrLeaving();
	}
	if (!bRequest)
	{
		if (bPair)
		{
			if (PairCount == 0)
			{
				Fade = FMath::Min(255, Fade + 0x20);
			}
			else
			{
				--PairCount;
			}
		}
		else if (bFadeIn)
		{
			Fade = FMath::Max(0, Fade - 0x20);
			bFadeIn = Fade > 0;
		}
		return false;
	}
	if (Fade < 255)
	{
		Fade = FMath::Min(255, Fade + 0x30);
		return false;
	}
	Rebuild();
	bRequest = false;
	bFadeIn = true;
	PairCount = 18;
	return true;
}

void UNMBackstageMatch::Rebuild()
{
	ANMPropManager* Props = GM->PropManager;
	if (Props)
	{
		Props->ClearObjects();
	}
	const int32 From = PrevVenue;
	SwitchTo(Requested, true);
	if (Props)
	{
		// every breakable and both chairs whole again
		Props->RestoreAreaProps();
		Props->SpawnAreaWeapons();
	}
	ANMDoor* Back = Props ? Props->FindDoorTo(From, ArenaVenue) : nullptr;
	Arrive(Back, From);
	if (GM->Referee)
	{
		GM->Referee->BeginAreaArrival();
	}
	NM::GWorldCollisionOff = true;
	UE_LOG(LogNMArea, Log, TEXT("NMAREA rebuilt at black: venue %d (from %d), arrival by %s"), NM::Venue(), From, Back ? *Back->GetName() : TEXT("no door: the area's middle"));
}

void UNMBackstageMatch::Arrive(ANMDoor* By, int32 FromVenue)
{
	FVector2D Spot(0.f, 0.f);
	float Facing = 90.f;
	if (By)
	{
		By->GetArrival(Spot, Facing);
	}
	else if (!NM::InArea())
	{
		Spot = FVector2D(0.f, 770.f);
		Facing = -90.f;
	}
	ANMWrestler* W0 = GM->Wrestlers.Num() > 0 ? GM->Wrestlers[0].Get() : nullptr;
	ANMWrestler* WalkerW = Walker.Get();
	for (const TPair<TWeakObjectPtr<ANMWrestler>, int32>& E : Order)
	{
		ANMWrestler* W = E.Key.Get();
		if (!W)
		{
			continue;
		}
		FVector2D At = Spot;
		if ((E.Value & 0x400) && WalkerW)
		{
			const float F = WalkerW->GetFacing();
			const float R = FMath::DegreesToRadians(F), RX = FMath::DegreesToRadians(F + (NM::DrawSpace() ? -90.f : 90.f));
			At = WalkerW->GetGroundPos() + FVector2D(FMath::Cos(R), FMath::Sin(R)) * 50.f + FVector2D(FMath::Cos(RX), FMath::Sin(RX)) * -45.f;
		}
		if (W->GetEntryStep() >= 0)
		{
			W->RestartEntryAtArea(Spot, Facing);   // an entrant or a run-in still coming
			continue;
		}
		W->PlaceAtArrival(At, Facing, E.Value, W0 ? W0->GetAreaVel() : FVector2D::ZeroVector);
	}
	for (const TPair<TWeakObjectPtr<ANMWrestler>, int32>& E : Order)
	{
		ANMWrestler* W = E.Key.Get();
		if (W && W->GetAreaState() != 0xBE && W->GetEntryStep() < 0 && W->GetOpponent())
		{
			const FVector2D D = W->GetOpponent()->GetGroundPos() - W->GetGroundPos();
			if (!D.IsNearlyZero())
			{
				W->SetFacingNow(FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)));
			}
		}
	}
	for (const TPair<TWeakObjectPtr<ANMWrestler>, int32>& E : Order)
	{
		if (ANMWrestler* W = E.Key.Get())
		{
			W->SnapAfterArrival();
		}
	}
	UE_LOG(LogNMArea, Log, TEXT("NMAREA arrival at (%.0f, %.0f) facing %.0f: %d bodies"), Spot.X, Spot.Y, Facing, Order.Num());
}

void UNMBackstageMatch::PostStep()
{
	if (!GM)
	{
		return;
	}
	bool bTransit = false;
	for (const TObjectPtr<ANMWrestler>& W : GM->Wrestlers)
	{
		bTransit |= W && W->IsInAreaTransit();
	}
	if (GM->Referee)
	{
		GM->Referee->SetAreaLock(bTransit);
	}
	++PanelCount;
	if (Active)
	{
		Active->StepPanels(PanelCount);
	}
}

void UNMBackstageMatch::ShowArea(int32 Venue)
{
	SwitchTo(Venue);
}

FString UNMBackstageMatch::Describe() const
{
	return FString::Printf(TEXT("venue %d fade %d request %d -> %d pair %d"), NM::Venue(), Fade, bRequest ? 1 : 0, Requested, PairCount);
}
