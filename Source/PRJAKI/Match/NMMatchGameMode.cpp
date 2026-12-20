#include "Match/NMMatchGameMode.h"
#include "Wrestler/NMAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Match/NMMatchGameModePrivate.h"

#include "Arena/NMArena.h"
#include "Scenes/NMStoryScenePlayer.h"
#include "Match/Types/Cage/NMCage.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Core/NMData.h"
#include "Camera/NMMatchCamera.h"
#include "UI/NMMatchHUD.h"
#include "Match/NMMatchPlayerController.h"
#include "Wrestler/NMWrestler.h"
#include "Arena/NMRopes.h"
#include "Arena/NMRingActor.h"
#include "UI/NMMatchWidget.h"
#include "Entrance/NMEntrance.h"
#include "Match/Types/RoyalRumble/NMRumble.h"
#include "FrontEnd/NMFrontEnd.h"
#include "Match/NMHighlightReel.h"
#include "FX/NMMatchFX.h"
#include "FX/NMBloodSweat.h"
#include "Arena/NMProps.h"
#include "Backstage/NMBackstage.h"
#include "Backstage/NMBackstageMatch.h"
#include "AI/NMAIController.h"
#include "Match/NMReferee.h"
#include "Match/NMMatchTally.h"
#include "Match/RunIns/NMRunIns.h"
#include "FX/NMMistFX.h"
#include "Audio/NMMusic.h"
#include "Arena/NMCrowd.h"
#include "UI/NMPauseMenu.h"
#include "Core/NMTime.h"
#include "Core/NMGameInstance.h"
#include "Story/NMStoryData.h"
#include "Scenes/NMVictory.h"
#include "PipelineStateCache.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY(LogNMMatch);

ANMMatchGameMode::ANMMatchGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	PrimaryActorTick.bTickEvenWhenPaused = true;   // the pause menu runs on real time while the world's clock is stopped
	PlayerControllerClass = ANMMatchPlayerController::StaticClass();
	HUDClass = ANMMatchHUD::StaticClass();
	DefaultPawnClass = nullptr;
	EngineConfig = TSoftObjectPtr<UNMEngineConfig>(FSoftObjectPath(NMPaths::EngineData));
	Roster = TSoftObjectPtr<UNMRosterData>(FSoftObjectPath(NMPaths::RosterData));
}

TArray<FNMPadScriptStep> ANMMatchGameMode::ParseScript(const FString& Script)
{
	TArray<FNMPadScriptStep> Out;
	TArray<FString> Steps;
	Script.ParseIntoArray(Steps, TEXT(";"));
	for (const FString& S : Steps)
	{
		FNMPadScriptStep Step;
		FString Count, Rest;
		if (!S.Split(TEXT("*"), &Count, &Rest))
		{
			Count = S;
		}
		Step.Frames = FMath::Max(1, FCString::Atoi(*Count));
		// "N*buttons@sx,sy#ax,ay": walk stick after '@', analog stick after '#'
		FString Head = Rest, AnalogStr;
		const bool bAnalog = Rest.Split(TEXT("#"), &Head, &AnalogStr);
		FString Buttons = Head, Stick;
		if (Head.Split(TEXT("@"), &Buttons, &Stick))
		{
			FString X, Y;
			Stick.Split(TEXT(","), &X, &Y);
			Step.Stick = FVector2D(FCString::Atof(*X), FCString::Atof(*Y));
		}
		if (bAnalog)
		{
			FString X, Y;
			AnalogStr.Split(TEXT(","), &X, &Y);
			Step.Analog = FVector2D(FCString::Atof(*X), FCString::Atof(*Y));
			if (FMath::Abs(Step.Analog.X) >= 0.5f || FMath::Abs(Step.Analog.Y) >= 0.5f)
			{
				Step.Held |= int32(ENMButton::Taunt);
			}
		}
		for (TCHAR C : Buttons)
		{
			switch (C)
			{
			case 'A': Step.Held |= int32(ENMButton::A); break;
			case 'B': Step.Held |= int32(ENMButton::B); break;
			case 'R': Step.Held |= int32(ENMButton::R); break;
			case 'Z': Step.Held |= int32(ENMButton::Z); break;
			case 'T': Step.Held |= int32(ENMButton::Taunt); break;
			case 'L': Step.Held |= int32(ENMButton::L); break;
			case 'S': Step.Held |= int32(ENMButton::Start); break;
			case 'u': Step.Held |= int32(ENMButton::CUp); break;
			case 'd': Step.Held |= int32(ENMButton::CDown); break;
			case 'l': Step.Held |= int32(ENMButton::CLeft); break;
			case 'r': Step.Held |= int32(ENMButton::CRight); break;
			case '^': Step.Held |= int32(ENMButton::DUp); break;
			case 'v': Step.Held |= int32(ENMButton::DDown); break;
			case '<': Step.Held |= int32(ENMButton::DLeft); break;
			case '>': Step.Held |= int32(ENMButton::DRight); break;
			default: break;
			}
		}
		Out.Add(Step);
	}
	return Out;
}

void ANMMatchGameMode::StartPlay()
{
	Super::StartPlay();
	{
		int32 RandSeed = 0;   // -NMRandSeed=<n>: the game thread's FMath::Rand stream starts fixed
		if (FParse::Value(FCommandLine::Get(), TEXT("NMRandSeed="), RandSeed))
		{
			FMath::RandInit(RandSeed);
		}
	}
	// -NMCarrySlots keeps the last match's carried condition instead of the menus' reset to full
	if (!FParse::Param(FCommandLine::Get(), TEXT("NMCarrySlots")))
	{
		ANMReferee::ResetSlotSaves();
	}
	FXPreload.Reset();
	for (const TCHAR* Path : { NMPaths::MoveFXSystem, NMPaths::MistAtlas,
		NMPaths::FXSpriteMaterial })
	{
		if (UObject* O = LoadObject<UObject>(nullptr, Path, nullptr, LOAD_NoWarn))
		{
			FXPreload.Add(O);
		}
	}

	Config = EngineConfig.LoadSynchronous();
	if (!Config)
	{
		UE_LOG(LogNMMatch, Warning, TEXT("No %s: using built-in defaults"), *EngineConfig.ToString());
		Config = NewObject<UNMEngineConfig>(this);
	}
	UNMRosterData* Table = Roster.LoadSynchronous();
	if (!Table || Table->Wrestlers.Num() == 0)
	{
		UE_LOG(LogNMMatch, Error, TEXT("No roster %s - run Scripts/prjaki_import.py"), *Roster.ToString());
		return;
	}
	if (StartSceneMode())
	{
		return;
	}

	const auto KeyOf = [Table](int32 I) { return Table->Wrestlers[I].GetAssetName().RightChop(3); };
	FString P1 = KeyOf(0), P2 = Table->Wrestlers.Num() > 1 ? KeyOf(1) : P1;
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	ApplyStoryProbe(GI, Table);   // -NMStory=<chapter type>: a direct boot as a Championship chapter's setup
	bFromFrontEnd = GI && GI->Setup.bActive;
	if (bFromFrontEnd)
	{
		P1 = GI->Setup.Row[0];
		P2 = GI->Setup.Row[1];
	}
	StartStorySlots(GI);
	FParse::Value(FCommandLine::Get(), TEXT("NMP1="), P1);
	FParse::Value(FCommandLine::Get(), TEXT("NMP2="), P2);
	FString Script;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMPad1="), Script, false)) { Scripts[0] = ParseScript(Script); }
	if (FParse::Value(FCommandLine::Get(), TEXT("NMPad2="), Script, false)) { Scripts[1] = ParseScript(Script); }
	if (FParse::Value(FCommandLine::Get(), TEXT("NMPad3="), Script, false)) { Scripts[2] = ParseScript(Script); }
	if (FParse::Value(FCommandLine::Get(), TEXT("NMPad4="), Script, false)) { Scripts[3] = ParseScript(Script); }
	const bool bSecondPad = FParse::Param(FCommandLine::Get(), TEXT("NMP2Human"));
	SlotController[0] = bFromFrontEnd ? FMath::Clamp(GI->Setup.Controller[0], 0, 2) : 1;
	SlotController[1] = bFromFrontEnd ? FMath::Clamp(GI->Setup.Controller[1], 0, 2) : bSecondPad ? 2 : 0;
	bP2Human = bSecondPad || (bFromFrontEnd && SlotController[1] != 0);
	if (bFromFrontEnd && (SlotController[0] == 2 || SlotController[1] == 2) && !UGameplayStatics::GetPlayerController(this, 1))
	{
		if (GetGameInstance() && GetGameInstance()->GetGameViewportClient())
		{
			GetGameInstance()->GetGameViewportClient()->SetForceDisableSplitscreen(true);
		}
		UGameplayStatics::CreatePlayer(this, 1, true);
	}
	bLogStates = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
	{
		FString CmdList;
		TArray<FString> Parts;
		if (FParse::Value(FCommandLine::Get(), TEXT("NMCmds="), CmdList, false) && CmdList.ParseIntoArray(Parts, TEXT(";")) > 0)
		{
			for (const FString& Part : Parts)
			{
				FString At, Cmd;
				if (Part.Split(TEXT(":"), &At, &Cmd))
				{
					ProbeCmds.Emplace(FCString::Atoi(*At), Cmd);
				}
			}
			ProbeCmds.StableSort([](const TPair<int32, FString>& A, const TPair<int32, FString>& B) { return A.Key < B.Key; });
		}
		if (FParse::Value(FCommandLine::Get(), TEXT("NMPauseCmds="), CmdList, false) && CmdList.ParseIntoArray(Parts, TEXT(";")) > 0)
		{
			for (const FString& Part : Parts)
			{
				FString At, Cmd;
				if (Part.Split(TEXT(":"), &At, &Cmd))
				{
					PauseCmds.Emplace(FCString::Atoi(*At), Cmd);
				}
			}
			PauseCmds.StableSort([](const TPair<int32, FString>& A, const TPair<int32, FString>& B) { return A.Key < B.Key; });
		}
	}

	FNMStartContext Ctx;
	Ctx.Table = Table;
	Ctx.GI = GI;
	Ctx.KeyOf = KeyOf;
	Ctx.P1 = P1;
	Ctx.P2 = P2;
	TArray<FString>& RowNames = Ctx.RowNames;
	RowNames = { P1, P2 };
	SpawnedRow[0] = P1;
	SpawnedRow[1] = P2;
	FVector2D (&Spots)[NM::MaxBodies] = Ctx.Spots;
	MatchRules = FNMMatchRules::FromCommandLine();
	if (GI && GI->Setup.bActive && GI->Setup.bRules)
	{
		// func_80135EE8
		const bool bReplay = MatchRules.bReplay;
		MatchRules = FNMMatchRules::FromRecord(GI->Setup.Rules, GI->Setup.MatchFlags, FNMMatchRules::RecordBytes);
		MatchRules.bReplay = bReplay;
		UE_LOG(LogNMMatch, Log, TEXT("NMMATCH rules from the menus: %s"), *MatchRules.Describe());
	}
	else if (GI && GI->Setup.bActive && (uint32(GI->Setup.MatchFlags) & NMMatchType::Ladder))
	{
		const bool bReplay = MatchRules.bReplay;
		MatchRules = FNMMatchRules::Ladder(GI->Setup.Belt >= 0);
		MatchRules.bReplay = bReplay;
	}
	StartStoryRules(GI);
	UNMPhysicalMaterial::SetActiveStyle(ANMWorldSettings::ArenaOf(this) ? ANMWorldSettings::ArenaOf(this)->ImpactStyle : ENMImpactStyle::NoMercy);
	StartGuestReferee(Ctx);
	bThree = MatchRules.IsThreeWay() && !MatchRules.IsRoyalRumble() && !MatchRules.IsTag();
	bHandicap = bThree && MatchRules.IsHandicap();
	StartGuestRefereePads();
	StartKind = NMStart::KindOf(MatchRules);
	StartBackstage(Ctx);
	const UNMArenaData* StartArena = Ctx.StartArena;
	StartData = NMStart::For(StartArena, Config, StartKind);
	for (int32 I = 0; I < NM::MaxBodies && StartData; ++I)
	{
		if (const FNMStartSpot* S = StartData->Find(I + 1))
		{
			Spots[I] = S->Position;
		}
	}
	UE_LOG(LogNMMatch, Log, TEXT("NMSTART %s: %s (%d spots)"), *UEnum::GetValueAsString(StartKind), *GetNameSafe(StartData), StartData ? StartData->Spots.Num() : 0);
	StartRumble(Ctx);
	TArray<FNMRumbleEntrant>& RumbleList = Ctx.RumbleList;
	StartTag(Ctx);
	const bool (&bTagCpu)[4] = Ctx.bTagCpu;
	StartThreeWay(Ctx);
	const bool (&bThreeCpu)[3] = Ctx.bThreeCpu;
	const int32 NumStart = RowNames.Num();
	for (int32 i = 0; i < NumStart; ++i)
	{
		FString Spot;   // -NMStart1=x,z
		if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMStart%d="), i + 1), Spot, false))
		{
			FString X, Z;
			if (Spot.Split(TEXT(","), &X, &Z))
			{
				Spots[i] = FVector2D(FCString::Atof(*X), FCString::Atof(*Z));
			}
		}
	}
	SetupRings();
	for (int32 i = 0; i < NumStart; ++i)
	{
		const UNMWrestlerData* WData = Table->FindWrestler(RowNames[i]);
		if (!WData)
		{
			UE_LOG(LogNMMatch, Error, TEXT("Roster has no wrestler %s"), *RowNames[i]);
			return;
		}
		if (!WData->Moveset || !WData->Attributes.HasBody())
		{
			UE_LOG(LogNMMatch, Error, TEXT("%s has stats but no body or moveset yet (Docs/NM_WrestlerStats.md)"), *RowNames[i]);
			return;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ANMWrestler* W = GetWorld()->SpawnActor<ANMWrestler>(ANMWrestler::StaticClass(), FTransform::Identity, Params);
		int32 StartRing = 0;   // -NMStartRing1=<n>: starts in that ring (-NMStart1 stays ring-local)
		FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMStartRing%d="), i + 1), StartRing);
		W->SetRing(Rings[FMath::Clamp(StartRing, 0, Rings.Num() - 1)]);
		NM::FRingScope SpawnScope(W->GetRing());
		static const int32 TripleTarget[3] = { 1, 2, 0 }, HandicapTarget[3] = { 2, 2, 0 };
		const int32 Target = bRumble ? UNMRumble::StartTarget(i, RumbleSlots) : bTag ? (MatchRules.IsNoTag() ? i ^ 2 : (i & 2) ^ 2)
			: bThree ? (bHandicap ? HandicapTarget[i] : TripleTarget[i]) : 1 - i;
		const FVector2D To = Spots[Target] - Spots[i];
		if (bRumble)
		{
			W->SetCostumeOverride(RumbleList[UNMRumble::StartIndex(i, RumbleTeams)].Costume);
		}
		if ((bTag || bThree) && i >= 2 && bFromFrontEnd)
		{
			W->SetCostumeOverride(GI->Setup.Costume[i] & 3);
		}
		float StartFacing = FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X));
		const bool bTagPartnerSpot = bTag && !MatchRules.IsNoTag() && (i & 1);
		const FNMStartSpot* Own = StartData ? StartData->Find(i + 1, bTagPartnerSpot ? ENMStartRole::Partner : ENMStartRole::Wrestler,
			bTag && MatchRules.IsNoTag() ? FName(TEXT("NoTag")) : NAME_None) : nullptr;
		const bool bProbeMoved = FString(FCommandLine::Get()).Contains(FString::Printf(TEXT("NMStart%d="), i + 1));
		if (Own && Own->Facing != ENMStartFacing::Opponent && !bProbeMoved)
		{
			StartFacing = StartData->FacingOf(*Own, Target + 1);
		}
		float FaceTurn = 0.f;   // -NMFace1=<deg>: start turned this far from facing the opponent (180 = his back to him)
		if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMFace%d="), i + 1), FaceTurn))
		{
			StartFacing = FRotator::NormalizeAxis(StartFacing + FaceTurn);
		}
		W->InitWrestler(WData, Config, Spots[i], StartFacing, i);
		W->TickMeshAfter(this);
		FString Out;   // -NMOut1=floor|apron (with -NMStart1=x,z on that area)
		if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMOut%d="), i + 1), Out))
		{
			FNMAISense::DevPlace(W, Out);
		}
		else if (StartVenue >= 10)
		{
			// func_80115E54
			FNMAISense::DevPlace(W, TEXT("floor"));
		}
		else if (bTag && Own && (Own->Area == ENMStartArea::Apron || Own->Area == ENMStartArea::Floor))
		{
			FNMAISense::DevPlace(W, Own->Area == ENMStartArea::Apron ? TEXT("apron") : TEXT("floor"));
		}
		Wrestlers.Add(W);
	}
	StartTagBodies();
	StartThreeWayBodies();
	if (!bTag && !bThree)
	{
		Wrestlers[0]->SetOpponent(Wrestlers[1]);
		Wrestlers[1]->SetOpponent(Wrestlers[0]);
		Wrestlers[0]->PreloadMoveAnims();
		Wrestlers[1]->PreloadMoveAnims();
	}
	StartRumbleBodies(Ctx);
	StartGuestRefereeBody(Ctx);
	StartRunIns(Ctx);
	PropManager = GetWorld()->SpawnActor<ANMPropManager>();
	{
		TArray<ANMWrestler*> PropBodies = { Wrestlers[0].Get(), Wrestlers[1].Get() };
		for (int32 I = 2; (bRumble || bSideBodies || bTag || bThree) && I < (bThree && bGuestRef ? 3 : Wrestlers.Num()); ++I)
		{
			PropBodies.Add(Wrestlers[I].Get());
		}
		PropManager->Setup(PropBodies, Rings);
	}
	for (const FNMRumbleEntrant& E : RumbleList)
	{
		if (E.Actor)
		{
			E.Actor->SetProps(PropManager);
		}
	}
	StartLadder();
	StartCage();
	for (ANMWrestler* W : Wrestlers)
	{
		W->SetProps(PropManager);
	}
	MatchFX = NewObject<UNMMatchFX>(this);
	{
		// the guest referee's anims carry their own sounds: he is heard like the wrestlers
		TArray<ANMWrestler*> Heard = { Wrestlers[0].Get(), Wrestlers[1].Get() };
		if (bGuestRef && !bThree && Wrestlers.IsValidIndex(2))
		{
			Heard.Add(Wrestlers[2].Get());
		}
		for (int32 I = 2; (bRumble || bSideBodies || bTag || bThree) && I < Wrestlers.Num(); ++I)
		{
			Heard.Add(Wrestlers[I].Get());
		}
		MatchFX->Setup(GetWorld(), Heard, Rings, Config);
		for (int32 I = 0; I < RumbleList.Num(); ++I)
		{
			if (!Wrestlers.Contains(RumbleList[I].Actor))
			{
				MatchFX->Hear(RumbleList[I].Actor);
			}
		}
	}
	BloodSweat = NewObject<UNMBloodSweat>(this);
	{
		TArray<ANMWrestler*> Bleeders = { Wrestlers[0].Get(), Wrestlers[1].Get() };
		for (int32 I = 2; (bRumble || bSideBodies || bTag || bThree) && I < (bThree && bGuestRef ? 3 : Wrestlers.Num()); ++I)
		{
			Bleeders.Add(Wrestlers[I].Get());
		}
		BloodSweat->Setup(GetWorld(), Bleeders, Rings);
	}
	if (PropManager)
	{
		PropManager->SetFx(MatchFX);
	}

	MatchCamera = GetWorld()->SpawnActor<ANMMatchCamera>();
	{
		FNMDebugSettings* Debug = GI ? &GI->Debug : nullptr;
		FNMDebugSettings Local;
		if (!Debug)
		{
			Debug = &Local;
		}
		if (!Debug->bSwitchesRead)
		{
			Debug->bSwitchesRead = true;
			FString CamSwitch;
			if (FParse::Value(FCommandLine::Get(), TEXT("NMCameraType="), CamSwitch))
			{
				const int32 Found = MatchCamera->FindCameraType(CamSwitch);
				Debug->CameraType = Found != INDEX_NONE ? Found : Debug->CameraType;
			}
			int32 AiSwitch = 1;
			if (FParse::Value(FCommandLine::Get(), TEXT("NMDebugAI="), AiSwitch))
			{
				Debug->bCpuAI = AiSwitch != 0;
			}
			int32 CutsSwitch = 0;
			if (FParse::Value(FCommandLine::Get(), TEXT("NMDefJamCuts="), CutsSwitch))
			{
				Debug->bDefJamCuts = CutsSwitch != 0;
			}
			int32 MusicSwitch = 1;
			if (FParse::Value(FCommandLine::Get(), TEXT("NMDebugMusic="), MusicSwitch))
			{
				Debug->bMatchMusic = MusicSwitch != 0;
			}
			FParse::Value(FCommandLine::Get(), TEXT("NMDebugBgm="), Debug->BgmVolume);
			FParse::Value(FCommandLine::Get(), TEXT("NMInstantFinisher="), Debug->InstantFinisher);   // -NMInstantFinisher=1|2|3: P1, P2 or both always in SPECIAL
		}
		Debug->bMenuOpen = false;
		bCpuAIOn = Debug->bCpuAI;
		SetInstantFinisher(Debug->InstantFinisher);
		SetDamageState(0, Debug->DamageState[0]);
		SetDamageState(1, Debug->DamageState[1]);
		for (int32 Slot = 0; Slot < 2; ++Slot)
		{
			if (Debug->BustOpen[Slot] != 0)
			{
				SetBustOpen(Slot, true);
			}
		}
		SetDefJamBloodState(0, Debug->DefJamBlood[0]);
		SetDefJamBloodState(1, Debug->DefJamBlood[1]);
		SetDefJamSweatSize(Debug->DefJamSweatSize);
		if (FParse::Param(FCommandLine::Get(), TEXT("NMDumpParams")))
		{
			for (const auto& W : Wrestlers)
			{
				const FNMAIProfile Prof = FNMAISense::Profile(W);
				FString Hex;
				for (int32 B = 0; B < 0x40; ++B) { Hex += FString::Printf(TEXT("%02x"), Prof.Params[B]); }
				UE_LOG(LogNMMatch, Log, TEXT("NMPARAMS %s %s"), *W->GetDisplayName(), *Hex);
			}
		}
		MatchCamera->SetDefJamCuts(Debug->bDefJamCuts);
		TArray<ANMWrestler*> Seen = { Wrestlers[0].Get(), Wrestlers[1].Get() };
		if ((bGuestRef || bRumble || bTag || bThree) && Wrestlers.IsValidIndex(2))
		{
			Seen.Add(Wrestlers[2].Get());
		}
		for (int32 I = 3; (bRumble || bTag || bThree) && I < Wrestlers.Num(); ++I)
		{
			if (Wrestlers[I]->GetSideRole() == 0)
			{
				Seen.Add(Wrestlers[I].Get());
			}
		}
		MatchCamera->Setup(Config, Seen, Debug->CameraType);
		MatchCamera->SetForceWide(bGuestRef || bTag);
		MatchCamera->SetRumble(bRumble);
		if (bThree)
		{
			const bool bTitle = MatchRules.HasBelt() || (bFromFrontEnd && GI->Setup.Belt >= 0);
			const bool bPad1Later = MenuPad[1] == 1 || MenuPad[2] == 1;
			MatchCamera->SetThreeWay(true, bTitle || bGuestRef, bTitle && bPad1Later);
		}
	}
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		PC->SetViewTarget(MatchCamera);
	}
	if (APlayerController* HudPC = UGameplayStatics::GetPlayerController(this, 0))
	{
		HudWidget = CreateWidget<UNMMatchWidget>(HudPC, UNMMatchWidget::StaticClass());
		if (HudWidget)
		{
			HudWidget->AddToViewport();
		}
	}
	// -NMCPU1 / -NMCPU2 force a CPU slot; -NMCPULevel=<0..4>; -NMAISeed=<n>
	{
		const TCHAR* Cmd = FCommandLine::Get();
		bool bWant[NM::MaxBodies] = { FParse::Param(Cmd, TEXT("NMCPU1")), FParse::Param(Cmd, TEXT("NMCPU2")) };
		if (bRumble)
		{
			for (int32 i = 0; i < RumbleSlots; ++i)
			{
				bWant[i] = MenuPad[i] == 0 && !FParse::Param(Cmd, TEXT("NMNoCPU"));
			}
		}
		if (bTag)
		{
			for (int32 i = 0; i < 4; ++i)
			{
				bWant[i] = !FParse::Param(Cmd, TEXT("NMNoCPU")) && (bTagCpu[i] || FParse::Param(Cmd, *FString::Printf(TEXT("NMCPU%d"), i + 1)));
			}
		}
		if (bThree)
		{
			for (int32 i = 0; i < 3; ++i)
			{
				bWant[i] = !FParse::Param(Cmd, TEXT("NMNoCPU")) && (bThreeCpu[i] || FParse::Param(Cmd, *FString::Printf(TEXT("NMCPU%d"), i + 1)));
			}
		}
		if (!bRumble && !bTag && !bThree && !bWant[1] && !bP2Human && Scripts[0].Num() == 0 && Scripts[1].Num() == 0 && !FParse::Param(Cmd, TEXT("NMNoCPU")))
		{
			bWant[1] = true;
		}
		if (bFromFrontEnd && !bRumble && !bTag && !bThree && !FParse::Param(Cmd, TEXT("NMNoCPU")))
		{
			// func_80135EE8
			for (int32 i = 0; i < 2; ++i)
			{
				bWant[i] = bWant[i] || SlotController[i] == 0;
			}
		}
		int32 Level = 2;
		if (const UNMGameInstance* LevelGI = UNMGameInstance::Get(this); LevelGI && LevelGI->Setup.bActive)
		{
			Level = LevelGI->Options.Difficulty;
		}
		Level = StoryCpuLevel(Level);
		FParse::Value(Cmd, TEXT("NMCPULevel="), Level);
		int32 Seed = int32(FPlatformTime::Cycles());
		FParse::Value(Cmd, TEXT("NMAISeed="), Seed);
		CpuLevel = Level;
		CpuSeed = Seed;
		for (int32 i = 0; i < (bRumble ? RumbleSlots : bTag ? 4 : bThree ? 3 : 2); ++i)
		{
			// a Royal Rumble or tag match makes every slot's CPU now: slots change hands mid-match and nothing loads after the bell
			const bool bSpare = (bRumble || bTag) && !FParse::Param(Cmd, TEXT("NMNoCPU"));
			if (!bWant[i] && !bSpare)
			{
				continue;
			}
			FActorSpawnParameters CP;
			CP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ANMAIController* AI = GetWorld()->SpawnActor<ANMAIController>(ANMAIController::StaticClass(), FTransform::Identity, CP);
			if (AI)
			{
				const int32 SlotLevel = bRumble ? GetEntrantCpuLevel(UNMRumble::StartIndex(i, RumbleTeams)) : Level;
				AI->SetupCpu(Wrestlers[i], (bRumble || bTag || bThree) ? Wrestlers[i]->GetOpponent() : Wrestlers[1 - i].Get(), SlotLevel, uint32(Seed + i * 7919));
				if (bRumble || bTag)
				{
					RumbleAI[i] = AI;
				}
				if (bWant[i])
				{
					CpuControllers[i] = AI;
				}
			}
		}
		// -NMCPU3 / -NMCPU4: the wrestler AI on the guest referee
		const int32 RefIdx = bThree ? 3 : 2;
		if (bGuestRef && Wrestlers.IsValidIndex(RefIdx) && FParse::Param(Cmd, bThree ? TEXT("NMCPU4") : TEXT("NMCPU3")))
		{
			FActorSpawnParameters CP;
			CP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (ANMAIController* AI = GetWorld()->SpawnActor<ANMAIController>(ANMAIController::StaticClass(), FTransform::Identity, CP))
			{
				AI->SetupCpu(Wrestlers[RefIdx], Wrestlers[0], Level, uint32(Seed + RefIdx * 7919));
				CpuControllers[RefIdx] = AI;
			}
		}
		for (int32 I = 2; bSideBodies && I < Wrestlers.Num(); ++I)
		{
			if (Wrestlers[I]->GetSideRole() == 0 || (I < NM::MaxBodies && bSideHuman[I]))
			{
				continue;
			}
			FActorSpawnParameters CP;
			CP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (ANMAIController* AI = GetWorld()->SpawnActor<ANMAIController>(ANMAIController::StaticClass(), FTransform::Identity, CP))
			{
				AI->SetupCpu(Wrestlers[I], Wrestlers[I]->GetOpponent(), Level, uint32(Seed + Wrestlers[I]->GetSlot() * 7919));
				CpuControllers[I] = AI;
			}
		}
	}
	// func_80114514
	{
		FActorSpawnParameters RP;
		RP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Referee = GetWorld()->SpawnActor<ANMReferee>(ANMReferee::StaticClass(), FTransform::Identity, RP);
		Referee->Setup(MatchRules, Wrestlers[0], Wrestlers[1], MatchFX, FParse::Param(FCommandLine::Get(), TEXT("NMNoIntro")));
		if (bThree)
		{
			Referee->AddWrestler(Wrestlers[2]);
		}
		if (bGuestRef && Wrestlers.IsValidIndex(bThree ? 3 : 2))
		{
			Referee->AddReplayBody(Wrestlers[bThree ? 3 : 2]);
		}
		for (int32 I = 2; bSideBodies && I < Wrestlers.Num(); ++I)
		{
			if (Wrestlers[I]->GetSideRole() != 0)
			{
				Referee->AddReplayBody(Wrestlers[I]);
			}
		}
		for (int32 I = 2; bTag && I < 4; ++I)
		{
			Referee->AddWrestler(Wrestlers[I]);
		}
		if (RunIns)
		{
			ANMWrestler* Men[2] = { Wrestlers[0].Get(), Wrestlers[1].Get() };
			ANMWrestler* Sides[2] = { RunIns->GetBody(0), RunIns->GetBody(1) };
			RunIns->Setup(this, Referee, Men, Sides);
			Referee->SetRunIns(RunIns);
			RunIns->SetGates(GetRunInGate(2), GetRunInGate(3));
		}
		StartRumbleReferee(Ctx);
		for (int32 i = 0; i < NM::MaxBodies; ++i)
		{
			Referee->SetCpuSlot(i, CpuControllers[i] != nullptr);
		}
		Victory = NewObject<UNMVictory>(this);
		Victory->Setup(this, Referee->GetVictoryType());
	}
	PauseMenu = NewObject<UNMPauseMenu>(this);
	PauseMenu->Setup(Referee, MatchFX ? MatchFX->GetCrowd() : nullptr, MatchCamera);
	StartBackstageVenue();
	Reel = NewObject<UNMHighlightReel>(this);
	{
		TArray<ANMWrestler*> ReelBodies;
		for (ANMWrestler* W : Wrestlers)
		{
			ReelBodies.Add(W);
		}
		Reel->Setup(this, Referee ? Referee->GetReplay() : nullptr, ReelBodies);
	}
	if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(this))
	{
		Music->Step(0, 2, 0);
		const UNMGameInstance* MusicGI = UNMGameInstance::Get(this);
		for (int32 I = 0; I < (bTag ? 4 : bThree ? 3 : 2); ++I)
		{
			MusicCostume[I] = MusicGI && MusicGI->Setup.bActive ? MusicGI->Setup.Costume[I] : 0;
			Music->Preload(Wrestlers[I]->GetRow(), MusicCostume[I]);
		}
		for (const FNMRumbleEntrant& E : RumbleList)
		{
			// nothing loads once the bell has rung
			if (E.Actor)
			{
				Music->Preload(E.Actor->GetRow(), E.Actor->GetCostume());
			}
		}
		if (UNMGameInstance* PickGI = UNMGameInstance::Get(this))
		{
			if (PickGI->MatchMusicId < 0)
			{
				PickGI->MatchMusicId = Music->PickMatchMusic();
			}
			MatchMusic = PickGI->MatchMusicId;
		}
		if (const UNMArenaData* MusicArena = ANMWorldSettings::ArenaOf(this))
		{
			MatchMusic = Music->ArenaMatchTrack(MusicArena->MatchMusic, MatchMusic, MusicArena->OwnMatchTrack);
		}
		if (MatchMusic > 0)
		{
			Music->LoadTrack(MatchMusic);
		}
		FString MusicTest;
		if (FParse::Value(FCommandLine::Get(), TEXT("NMMusicTest="), MusicTest, false))
		{
			TArray<FString> Ids;
			MusicTest.ParseIntoArray(Ids, TEXT(","));
			for (const FString& TestId : Ids)
			{
				Music->SelfTest(FCString::Atoi(*TestId));
			}
		}
		if (FParse::Param(FCommandLine::Get(), TEXT("NMMusicPicks")))
		{
			Music->PickTest();
		}
	}
	if (APlayerController* MenuPC = UGameplayStatics::GetPlayerController(this, 0))
	{
		PauseWidget = CreateWidget<UNMPauseWidget>(MenuPC, UNMPauseWidget::StaticClass());
		if (PauseWidget)
		{
			PauseWidget->AddToViewport(10);
		}
	}
	{
		const TCHAR* Cmd = FCommandLine::Get();
		bHoldForPreload = FParse::Param(Cmd, TEXT("NMPreloadWait"))
			|| (!FParse::Param(Cmd, TEXT("NMNoIntro")) && Scripts[0].Num() == 0 && Scripts[1].Num() == 0);
		// func_800E1980
		StartFade = bHoldForPreload && !FParse::Param(Cmd, TEXT("NMNoStartFade")) ? 255 : 0;
	}
	bReady = true;
	UE_LOG(LogNMMatch, Log, TEXT("Match: %s vs %s"), *Wrestlers[0]->GetDisplayName(), *Wrestlers[1]->GetDisplayName());
}

void ANMMatchGameMode::SetupRings()
{
	const TCHAR* Cmd = FCommandLine::Get();
	TArray<AActor*> OldRopes;
	for (TActorIterator<ANMRopes> It(GetWorld()); It; ++It)
	{
		if (ANMRingActor* R = Cast<ANMRingActor>(*It))
		{
			Rings.Add(R);
		}
		else
		{
			OldRopes.Add(*It);
		}
	}
	for (AActor* A : OldRopes)
	{
		A->Destroy();
	}
	if (FParse::Param(Cmd, TEXT("NMNoPlacedRing")))
	{
		for (ANMRingActor* R : Rings)
		{
			R->Destroy();
		}
		Rings.Reset();
	}
	UClass* RingClass = LoadClass<ANMRingActor>(nullptr, NMPaths::RingBlueprint, nullptr, LOAD_NoWarn);
	if (!RingClass)
	{
		RingClass = ANMRingActor::StaticClass();
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (Rings.Num() == 0)
	{
		Rings.Add(GetWorld()->SpawnActor<ANMRingActor>(RingClass, FTransform::Identity, Params));
		UE_LOG(LogNMMatch, Log, TEXT("NMRING no ring placed: one spawned at the origin"));
	}
	const int32 Primary = Rings.IndexOfByPredicate([](const ANMRingActor* R) { return R->bPrimaryRing; });
	if (Primary > 0)
	{
		Rings.Swap(0, Primary);
	}
	// -NMRingAt=x,y,z,yaw moves the first ring (with its steps and table); -NMRing2=x,y,z,yaw adds a second one
	auto ParseXform = [Cmd](const TCHAR* Key, FTransform& Out)
	{
		FString V;
		TArray<FString> Parts;
		if (!FParse::Value(Cmd, Key, V, false) || V.ParseIntoArray(Parts, TEXT(",")) != 4)
		{
			return false;
		}
		Out = FTransform(FRotator(0.f, FCString::Atof(*Parts[3]), 0.f), FVector(FCString::Atof(*Parts[0]), FCString::Atof(*Parts[1]), FCString::Atof(*Parts[2])));
		return true;
	};
	FTransform X;
	if (ParseXform(TEXT("NMRingAt="), X))
	{
		const FTransform OldFirst = Rings[0]->GetActorTransform();
		Rings[0]->SetActorTransform(X);
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (Cast<ANMRingActor>(*It) || Cast<ANMWrestler>(*It))
			{
				continue;
			}
			bool bCarry = It->IsA<ANMProp>();
			if (const AStaticMeshActor* SM = Cast<AStaticMeshActor>(*It))
			{
				const UStaticMesh* M = SM->GetStaticMeshComponent() ? SM->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
				bCarry = M && (M->GetName().StartsWith(TEXT("Steps_")) || M->GetName().StartsWith(TEXT("AnnounceTable_")));
			}
			if (bCarry)
			{
				if (USceneComponent* Root = It->GetRootComponent())
				{
					Root->SetMobility(EComponentMobility::Movable);
				}
				It->SetActorTransform(It->GetActorTransform() * OldFirst.Inverse() * X);
			}
		}
	}
	if (ParseXform(TEXT("NMRing2="), X))
	{
		Rings.Add(GetWorld()->SpawnActor<ANMRingActor>(RingClass, X, Params));
	}
	{
		FString Size, In, Out;   // -NMRingSize=interior,outer: the first ring's two master volumes
		if (FParse::Value(Cmd, TEXT("NMRingSize="), Size, false) && Size.Split(TEXT(","), &In, &Out))
		{
			Rings[0]->ResizeForProbe(FCString::Atof(*In), FCString::Atof(*Out));
		}
	}
	for (ANMRingActor* R : Rings)
	{
		R->RefreshRing();
		R->ApplyBarricade(Rings.Num());
		R->LogVolumes();
	}
	NM::SetBaseRing(Rings[0]);
	if (FParse::Param(Cmd, TEXT("NMHideArena")))
	{
		for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
		{
			const UStaticMesh* M = It->GetStaticMeshComponent() ? It->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
			if (M && M->GetPathName().Contains(TEXT("/Arenas/")))
			{
				It->SetActorHiddenInGame(true);
			}
		}
	}
	if (FParse::Param(Cmd, TEXT("NMRingDebug")))
	{
		NMRingDebug(1);
	}
}

void ANMMatchGameMode::NMRingDebug(int32 bOn)
{
	bRingDebug = bOn != 0;
	for (ANMRingActor* R : Rings)
	{
		R->SetDebugView(bRingDebug);
	}
}

void ANMMatchGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	NM::SetBaseRing(nullptr);
	Super::EndPlay(Reason);
}

FNMPadFrame ANMMatchGameMode::ReadController(int32 Slot)
{
	TArray<FNMPadScriptStep>& S = Scripts[Slot];
	FNMPadFrame F;
	if (ScriptStep[Slot] < S.Num())
	{
		const FNMPadScriptStep& Step = S[ScriptStep[Slot]];
		F.Held = Step.Held;
		F.Stick = Step.Stick;
		F.Analog = Step.Analog.IsZero() && (Step.Held & int32(ENMButton::Taunt)) ? Step.Stick : Step.Analog;
		F.Pressed = F.Held & ~ScriptPrevHeld[Slot];
		F.Released = ScriptPrevHeld[Slot] & ~F.Held;
		ScriptPrevHeld[Slot] = F.Held;
		if (++ScriptFrame[Slot] >= Step.Frames)
		{
			ScriptFrame[Slot] = 0;
			++ScriptStep[Slot];
		}
		return F;
	}
	if (BoundPad[Slot] >= 1 && BoundPad[Slot] <= 4)
	{
		if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(this, BoundPad[Slot] - 1)))
		{
			return PC->ConsumePad();
		}
	}
	F.Released = ScriptPrevHeld[Slot];
	ScriptPrevHeld[Slot] = 0;
	return F;
}

FNMPadFrame ANMMatchGameMode::ReadPadOf(int32 Controller)
{
	const int32 C = FMath::Clamp(Controller, 1, 4) - 1;
	TArray<FNMPadScriptStep>& S = Scripts[C];
	FNMPadFrame F;
	if (ScriptStep[C] < S.Num())
	{
		const FNMPadScriptStep& Step = S[ScriptStep[C]];
		F.Held = Step.Held;
		F.Stick = Step.Stick;
		F.Analog = Step.Analog.IsZero() && (Step.Held & int32(ENMButton::Taunt)) ? Step.Stick : Step.Analog;
		F.Pressed = F.Held & ~ScriptPrevHeld[C];
		F.Released = ScriptPrevHeld[C] & ~F.Held;
		ScriptPrevHeld[C] = F.Held;
		if (++ScriptFrame[C] >= Step.Frames)
		{
			ScriptFrame[C] = 0;
			++ScriptStep[C];
		}
		return F;
	}
	if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(this, C)))
	{
		return PC->ConsumePad();
	}
	F.Released = ScriptPrevHeld[C];
	ScriptPrevHeld[C] = 0;
	return F;
}

FNMPadFrame ANMMatchGameMode::NextPad(int32 Player)
{
	TArray<FNMPadScriptStep>& S = Scripts[Player];
	if ((bRumble || bTag || bThree) && CpuControllers[Player])
	{
		return bCpuAIOn ? CpuControllers[Player]->StepCpu(StepCamYaw) : FNMPadFrame();
	}
	if (ScriptStep[Player] < S.Num())
	{
		const FNMPadScriptStep& Step = S[ScriptStep[Player]];
		FNMPadFrame F;
		F.Held = Step.Held;
		F.Stick = Step.Stick;
		F.Analog = Step.Analog.IsZero() && (Step.Held & int32(ENMButton::Taunt)) ? Step.Stick : Step.Analog;
		F.Pressed = F.Held & ~ScriptPrevHeld[Player];
		F.Released = ScriptPrevHeld[Player] & ~F.Held;
		ScriptPrevHeld[Player] = F.Held;
		if (++ScriptFrame[Player] >= Step.Frames)
		{
			ScriptFrame[Player] = 0;
			++ScriptStep[Player];
		}
		return F;
	}
	if (CpuControllers[Player])
	{
		if (!bCpuAIOn)
		{
			return FNMPadFrame();
		}
		return CpuControllers[Player]->StepCpu(StepCamYaw);
	}
	if (SlotController[Player] > 0)
	{
		if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(this, SlotController[Player] - 1)))
		{
			return PC->ConsumePad();
		}
	}
	FNMPadFrame Idle;
	Idle.Released = ScriptPrevHeld[Player];
	ScriptPrevHeld[Player] = 0;
	return Idle;
}

float ANMMatchGameMode::GetAreaFade() const
{
	return Backstage ? Backstage->GetFade() : 0.f;
}

bool ANMMatchGameMode::IsMatchOver() const
{
	return Referee && Referee->IsMatchOver();
}

bool ANMMatchGameMode::IsReelOpen() const
{
	return (Reel && Reel->IsOpen()) || ReelPauseWait > 0;
}

void ANMMatchGameMode::OpenReel()
{
	if (!Reel || !Reel->CanOpen())
	{
		return;
	}
	SetWorldStopped(false);
	Reel->Open();
	if (HudWidget)
	{
		HudWidget->SetVisibility(ESlateVisibility::Hidden);
	}
}

void ANMMatchGameMode::CloseReel()
{
	Reel->Close();
	if (HudWidget)
	{
		HudWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		PC->SetViewTarget(MatchCamera);
	}
	for (int32 I = 0; I < 2; ++I)
	{
		if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(this, I)))
		{
			PC->ConsumePad();
		}
	}
	ReelPauseWait = 3;
}

bool ANMMatchGameMode::IsPausedByMenu() const
{
	return PauseMenu && PauseMenu->IsFrozen();
}

void ANMMatchGameMode::SetWorldStopped(bool bStop)
{
	UNMTimeSubsystem* Time = UNMTimeSubsystem::Get(this);
	if (!Time || bStop == (StopRequest != INDEX_NONE))
	{
		return;
	}
	if (bStop)
	{
		StopRequest = Time->PushWorldScale(bDebugFreeze && !IsPausedByMenu() ? TEXT("debug freeze") : TEXT("pause menu"), 0.f);
	}
	else
	{
		Time->Release(StopRequest);
	}
}

void ANMMatchGameMode::StepPause(bool bLogicRan)
{
	if (!PauseMenu)
	{
		return;
	}
	bool bHuman[2] = { false, false };
	bool bAnyHuman = false;
	for (int32 I = 0; I < 2; ++I)
	{
		bHuman[I] = !CpuControllers[I] && (SlotController[I] > 0 || Scripts[I].Num() > 0);
		bAnyHuman = bAnyHuman || bHuman[I];
	}
	FNMPadFrame Pads[2];
	for (int32 I = 0; I < 2 && !bRumble && !SlotPads(); ++I)
	{
		if (bLogicRan)
		{
			Pads[I] = LastPads[I];
		}
		else if (ScriptStep[I] < Scripts[I].Num() || !CpuControllers[I])
		{
			Pads[I] = NextPad(I);
		}
	}
	if (bRumble)
	{
		// func_800D9990: the pause belongs to the human slots' controllers, fixed at the start
		FNMPadFrame Raw[NM::MaxBodies];
		for (int32 I = 0; I < RumbleSlots; ++I)
		{
			Raw[I] = bLogicRan ? LastPads[I] : ReadController(I);
		}
		Pads[0] = Pads[1] = FNMPadFrame();
		bHuman[0] = bHuman[1] = false;
		for (int32 I = 0; I < RumbleSlots; ++I)
		{
			if (!bPauseRight[I])
			{
				continue;
			}
			if (!bHuman[0])
			{
				bHuman[0] = true;
				Pads[0] = Raw[I];
				continue;
			}
			bHuman[1] = true;
			Pads[1].Held |= Raw[I].Held;
			Pads[1].Pressed |= Raw[I].Pressed;
			Pads[1].Released |= Raw[I].Released;
			Pads[1].Stick = (Pads[1].Stick + Raw[I].Stick).GetClampedToMaxSize(1.f);
			Pads[1].Analog = (Pads[1].Analog + Raw[I].Analog).GetClampedToMaxSize(1.f);
		}
	}
	else if (SlotPads())
	{
		Pads[0] = Pads[1] = FNMPadFrame();
		bHuman[0] = bHuman[1] = false;
		bool bSeen[5] = { false, false, false, false, false };
		for (int32 I = 0; I < 4; ++I)
		{
			const int32 C = MenuPad[I] > 0 ? MenuPad[I] : (I + 1);
			if (!bPauseRight[I] || C < 1 || C > 4 || bSeen[C])
			{
				continue;
			}
			bSeen[C] = true;
			FNMPadFrame Raw;
			if (bLogicRan)
			{
				for (int32 J = 0; J < 4; ++J)
				{
					Raw = MenuPad[J] == C && !CpuControllers[J] ? LastPads[J] : Raw;
				}
				if (MenuPad[I] == 0 && C == 1 && bWatchPadRead)
				{
					Raw = WatchPad;
				}
			}
			else
			{
				Raw = ReadPadOf(C);
			}
			if (!bHuman[0])
			{
				bHuman[0] = true;
				Pads[0] = Raw;
				continue;
			}
			bHuman[1] = true;
			Pads[1].Held |= Raw.Held;
			Pads[1].Pressed |= Raw.Pressed;
			Pads[1].Released |= Raw.Released;
			Pads[1].Stick = (Pads[1].Stick + Raw.Stick).GetClampedToMaxSize(1.f);
			Pads[1].Analog = (Pads[1].Analog + Raw.Analog).GetClampedToMaxSize(1.f);
		}
	}
	else if (bGuestRef)
	{
		for (int32 I = 0; I < 2; ++I)
		{
			if (!bHuman[I])
			{
				bHuman[I] = true;
				Pads[I] = LastPads[2];
				break;
			}
		}
	}
	else if (!bAnyHuman)
	{
		bHuman[0] = true;
		int32 HumanSide = -1;
		for (int32 I = 2; I < Wrestlers.Num() && I < NM::MaxBodies; ++I)
		{
			HumanSide = bSideHuman[I] ? I : HumanSide;
		}
		if (bLogicRan && HumanSide >= 0)
		{
			Pads[0] = LastPads[HumanSide];
		}
		else if (bLogicRan && bWatchPadRead)
		{
			Pads[0] = WatchPad;
		}
		else if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(this, 0)))
		{
			Pads[0] = PC->ConsumePad();
		}
	}
	if (!bLogicRan && MatchFX && MatchFX->GetCrowd())
	{
		MatchFX->GetCrowd()->Step();
	}
	PauseMenu->SetFadingIn(StartFade > 0);
	const bool bWasFrozen = PauseMenu->IsFrozen();
	PauseMenu->SetReelAvailable(Reel && Reel->CanOpen());
	PauseMenu->Step(Pads, bHuman, MatchFrame);
	if (PauseMenu->TakeReelRequest())
	{
		OpenReel();
		return;
	}
	const bool bFrozen = PauseMenu->IsFrozen();
	if (bFrozen != bWasFrozen)
	{
		// the world's clock stops instead of the engine pause, which held TSR's history and pixelated the frozen picture
		MenuAccumulator = 0.0;
		SetWorldStopped(bFrozen || bDebugFreeze);
	}
	StepMusic();   // NM's order, so a YES! asks for id 0 in its own update
}

void ANMMatchGameMode::SetCrowdFrames(int32 Frame)
{
	// func_8001D21C
	if (!CrowdFrames)
	{
		CrowdFrames = LoadObject<UMaterialParameterCollection>(nullptr, NMPaths::CrowdParameters);
	}
	if (CrowdFrames)
	{
		auto F = [Frame](int32 Period) { return float((Frame / Period) & 1); };
		UKismetMaterialLibrary::SetVectorParameterValue(this, CrowdFrames, TEXT("Frames"), FLinearColor(F(8), F(10), F(12), F(15)));
		UKismetMaterialLibrary::SetVectorParameterValue(this, CrowdFrames, TEXT("Frames2"), FLinearColor(F(16), F(1), float(((Frame % 9) + 9) % 9), 0.f));
	}
}

void ANMMatchGameMode::StepEntranceCrowd(int32 Update)
{
	SetCrowdFrames(Update);
	if (MatchFX && MatchFX->GetCrowd())
	{
		MatchFX->GetCrowd()->Step();
		MatchFX->StepEntranceSound();
	}
	if (ANMCageActor* Cage = NMCage::Get())
	{
		const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		if (PC && PC->PlayerCameraManager)
		{
			Cage->StepScene(PC->PlayerCameraManager->GetCameraLocation());
		}
	}
}

void ANMMatchGameMode::PresentEntranceCrowd()
{
	if (MatchFX && MatchFX->GetCrowd())
	{
		MatchFX->GetCrowd()->UpdatePresentation();
	}
	if (ANMCageActor* Cage = NMCage::Get())
	{
		Cage->UpdatePresentation(1.f);
	}
}

void ANMMatchGameMode::StepMusic()
{
	// func_800D9990's music request
	UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(this);
	if (!Music || !Referee || bMusicExit)
	{
		return;
	}
	const int32 ExitTimer = PauseMenu ? PauseMenu->GetExitTimer() : 0;
	if (ExitTimer == 1)
	{
		MatchMusic = 0;
		MusicId = 0;
	}
	if (!bMusicLatched)
	{
		Music->TickFade();
		if (!Referee->IsIntroLocked())
		{
			bMusicLatched = true;
			MusicId = MatchMusic;
			UE_LOG(LogNMMatch, Log, TEXT("NMMUSIC FIGHT! at NMF %d (D_801594D4 clear): match music id %d is asked for from the next update"), MatchFrame, MatchMusic);
		}
		return;
	}
	if (!Referee->IsHudLocked())
	{
		RunInAsked = Rumble ? Rumble->GetThemeRequest() : -1;
		if (RunInAsked >= 0)
		{
			RunInHold = 300;
			RunInMusic = RunInAsked;
			MusicId = RunInAsked;
			MusicFade = 8;
		}
		else if (RunInHold < 0)
		{
			MusicId = MatchMusic;
			MusicFade = 30;
		}
		else
		{
			--RunInHold;
			MusicId = RunInMusic;
			MusicFade = 30;
		}
	}
	else
	{
		MusicFade = 8;
		if (ExitTimer != 0)
		{
			UE_CLOG(MusicId != 0, LogNMMatch, Log, TEXT("NMMUSIC quit / rematch: id %d -> 0 at NMF %d"), MusicId, MatchFrame);
			MusicId = 0;
		}
		else if (Victory && Victory->GetType() == ENMVictoryType::DefJam)
		{
		}
		else if (Victory && Victory->GetType() == ENMVictoryType::Revenge)
		{
			const int32 Id = Referee->IsReplayPlaying() ? UNMMusicSubsystem::RevengeReplayMusic : 0;
			UE_CLOG(Id != MusicId, LogNMMatch, Log, TEXT("NMMUSIC Revenge: id %d -> %d at NMF %d"), MusicId, Id, MatchFrame);
			MusicId = Id;
		}
		else if (MusicDelay < 1)
		{
			int32 Theme[4] = { UNMMusicSubsystem::MusicIdOf(Wrestlers[0]->GetRow(), MusicCostume[0]), UNMMusicSubsystem::MusicIdOf(Wrestlers[1]->GetRow(), MusicCostume[1]), 0, 0 };
			for (int32 I = 2; (bTag || bThree) && I < (bThree ? 3 : 4) && Wrestlers.IsValidIndex(I); ++I)
			{
				Theme[I] = UNMMusicSubsystem::MusicIdOf(Wrestlers[I]->GetRow(), MusicCostume[I]);
			}
			int32 Id = bRumble ? VictoryMusic() : UNMMusicSubsystem::VictoryMusicId(Referee->GetDecision(), Theme, bTag ? 4 : bThree ? 3 : 2);
			if (Victory && Victory->GetType() == ENMVictoryType::VPW2)
			{
				// func_800E8A08
				const int32 W = Referee->GetWinnerIndex();
				const FNMCardEntrant* WC = W >= 0 ? MatchCard.Wrestler(W) : nullptr;
				Id = UNMMusicSubsystem::VPW2VictoryMusicId(WC ? WC->Theme : 0);
			}
			UE_CLOG(Id != MusicId, LogNMMatch, Log, TEXT("NMMUSIC victory: decision 0x%X -> id %d at NMF %d"), Referee->GetDecision(), Id, MatchFrame);
			MusicId = Id;
		}
		else
		{
			--MusicDelay;
			UE_CLOG(MusicDelay == 89, LogNMMatch, Log, TEXT("NMMUSIC decision update NMF %d: the request comes in 90 updates"), MatchFrame);
		}
	}
	Music->Step(MusicId, MusicFade, 0x80);
}

bool ANMMatchGameMode::IsMatchMusicOn() const
{
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	return !GI || GI->Debug.bMatchMusic;
}

void ANMMatchGameMode::SetMatchMusicOn(bool bOn)
{
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(this);
	if (!GI || !Music || GI->Debug.bMatchMusic == bOn)
	{
		return;
	}
	GI->Debug.bMatchMusic = bOn;
	// NM reads the option at the match's setup; a debug row should act now
	GI->MatchMusicId = Music->PickMatchMusic();
	MatchMusic = GI->MatchMusicId;
	if (const UNMArenaData* MusicArena = ANMWorldSettings::ArenaOf(this))
	{
		MatchMusic = Music->ArenaMatchTrack(MusicArena->MatchMusic, MatchMusic, MusicArena->OwnMatchTrack);
	}
	UE_LOG(LogNMMatch, Log, TEXT("NMDEBUG match music %s (id %d) at NMF %d"), bOn ? TEXT("on") : TEXT("off"), MatchMusic, MatchFrame);
}

int32 ANMMatchGameMode::GetBgmVolume() const
{
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	return GI ? GI->Debug.BgmVolume : 1;
}

void ANMMatchGameMode::SetBgmVolume(int32 Level)
{
	if (UNMGameInstance* GI = UNMGameInstance::Get(this))
	{
		GI->Debug.BgmVolume = FMath::Clamp(Level, 0, 2);
		if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(this))
		{
			Music->ApplyOptionVolume();
		}
		UE_LOG(LogNMMatch, Log, TEXT("NMDEBUG bgm volume %d at NMF %d"), GI->Debug.BgmVolume, MatchFrame);
	}
}

void ANMMatchGameMode::StepMatch()
{
	if (StartFade > 0)
	{
		if (StartFadeDelay < 0)
		{
			StartFade = FMath::Max(0, StartFade - 8);
			UE_CLOG(StartFade == 0, LogNMMatch, Log, TEXT("NMMATCH start fade done at NMF %d"), MatchFrame);
		}
		else
		{
			--StartFadeDelay;
		}
	}
	const bool bAreaRebuilt = Backstage && Backstage->PreStep();
	const float CamYaw = MatchCamera ? MatchCamera->GetViewYaw() : 90.f;
	StepCamYaw = CamYaw;
	for (ANMWrestler* W : Wrestlers)
	{
		NM::FRingScope BeginScope(W->GetRing());
		W->BeginUpdate();
	}
	// NM's update order (func_80117F28): the pair leader runs first, otherwise the start slot rotates every update
	if (Referee)
	{
		FNMWrestlerScope OfficialScope(Wrestlers[0], Wrestlers);
		Referee->PreStep();
		if (Rumble)
		{
			Rumble->PreStep();
		}
		if (RunIns)
		{
			RunIns->PreStep();
		}
	}
	const bool bLocked = Referee && Referee->InputsLocked();
	const bool bBeforeBell = Referee && Referee->GetPhase() == ENMMatchPhase::Intro;
	int32 RawPressed = 0;
	if (bBeforeBell)
	{
		// the port's controllers gather presses until read: thrown away here, or an A pressed before FIGHT! grabs on the bell's update
		for (int32 Pc = 0; Pc < 4; ++Pc)
		{
			if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(this, Pc)))
			{
				PC->ConsumePad();
			}
		}
	}
	TArray<FNMPadFrame> Pads;
	FNMPadFrame TagCtrl[5];
	bool bTagRead[5] = { false, false, false, false, false };
	for (int32 i = 0; SlotPads() && !bBeforeBell && i < 4 && i < Wrestlers.Num(); ++i)
	{
		const int32 C = MenuPad[i];
		if (!CpuControllers[i] && C >= 1 && C <= 4 && !bTagRead[C])
		{
			TagCtrl[C] = ReadPadOf(C);
			bTagRead[C] = true;
			RawPressed |= TagCtrl[C].Pressed;
		}
	}
	for (int32 i = 0; i < Wrestlers.Num(); ++i)
	{
		FNMPadFrame Pad;
		if (SlotPads())
		{
			const int32 C = MenuPad[FMath::Min(i, NM::MaxBodies - 1)];
			if (!CpuControllers[i] && C >= 1 && C <= 4)
			{
				Pad = TagCtrl[C];
			}
			LastPads[i] = Pad;
		}
		else if (bRumble)
		{
			RumbleRaw[i] = bBeforeBell ? FNMPadFrame() : ReadController(i);
			RawPressed |= RumbleRaw[i].Pressed;
			if (!CpuControllers[i])
			{
				Pad = RumbleRaw[i];
			}
			LastPads[i] = RumbleRaw[i];
		}
		else
		{
		if (!bBeforeBell && !CpuControllers[i])
		{
			Pad = NextPad(i);
			RawPressed |= Pad.Pressed;
		}
		LastPads[i] = Pad;
		}
		Pads.Add(bLocked || RumbleHolds(i) ? FNMPadFrame() : Pad);
	}
	// the post-match exit takes any controller's press, not only a human slot's
	bWatchPadRead = false;
	if (!bRumble && !bGuestRef && !bBeforeBell)
	{
		bool bAnySlotHuman = false;
		for (int32 i = 0; i < Wrestlers.Num(); ++i)
		{
			bAnySlotHuman = bAnySlotHuman || !CpuControllers[i];
		}
		if (!bAnySlotHuman)
		{
			if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(this, 0)))
			{
				WatchPad = PC->ConsumePad();
				RawPressed |= WatchPad.Pressed;
				bWatchPadRead = true;
			}
		}
	}
	const bool bReplay = Referee && Referee->IsReplayPlaying();
	// func_80117F28
	if (!bReplay && !bAreaRebuilt)
	{
	ANMWrestler::RunUpdate(Wrestlers, MatchFrame,
		[&](int32 i)
		{
			Wrestlers[i]->UpdateRing(Rings);
			const ANMRingActor* CamRing = MatchCamera ? MatchCamera->GetCameraRing() : nullptr;
			const ANMRingActor* WRing = Wrestlers[i]->GetRing();
			const float WCamYaw = (CamRing && WRing && CamRing != WRing) ? CamYaw + CamRing->GetRingFrame().YawDeg - WRing->GetRingFrame().YawDeg : CamYaw;
			StepCamYaw = WCamYaw;
			if (Wrestlers[i]->IsOffStage())
			{
				return;
			}
			FNMWrestlerScope RingScope(Wrestlers[i], Wrestlers);
			if (bRumble)
			{
				RumbleToggle(i);
				if (!CpuControllers[i])
				{
					Pads[i] = bLocked || RumbleHolds(i) ? FNMPadFrame() : RumbleRaw[i];
				}
			}
			else if (SlotPads() && !CpuControllers[i] && i < 4)
			{
				// a tag earlier in this update may have handed this slot to the human
				const int32 C = MenuPad[i];
				Pads[i] = bLocked || C < 1 || C > 4 ? FNMPadFrame() : TagCtrl[C];
			}
			if (CpuControllers[i])
			{
				const FNMPadFrame Cpu = NextPad(i);
				Pads[i] = bLocked || RumbleHolds(i) ? FNMPadFrame() : Cpu;
			}
			Wrestlers[i]->StepLogic(Pads[i], WCamYaw, MatchFrame);
		},
		[&]()
		{
			if (PropManager)
			{
				PropManager->StepProps();
			}
			TArray<ANMMistFX*> DoneFX;
			for (TActorIterator<ANMMistFX> It(GetWorld()); It; ++It)
			{
				if (!It->bReplayCopy && !It->Step())
				{
					DoneFX.Add(*It);
				}
			}
			for (ANMMistFX* FX : DoneFX)
			{
				FX->Destroy();
			}
		});
	for (ANMWrestler* W : Wrestlers)
	{
		if (W->IsOffStage())
		{
			continue;
		}
		FNMWrestlerScope RingScope(W, Wrestlers);
		W->FinishUpdate();
	}
	ANMWrestler::UpdatePairLeader(Wrestlers);
	}
	if (Backstage)
	{
		Backstage->PostStep();
	}
	if (BloodSweat)
	{
		// before the official, whose instant replay records the sprays made in this update
		BloodSweat->Step();
	}
	if (Rumble)
	{
		FNMWrestlerScope RumbleScope(Wrestlers[0], Wrestlers);
		Rumble->PostStep();
	}
	if (Referee)
	{
		Referee->SetRawPressed(RawPressed);
		{
			FNMWrestlerScope OfficialScope(Wrestlers[0], Wrestlers);
			Referee->PostStep();
		}
		if (Victory)
		{
			Victory->StepMatchUpdate();
		}
		if ((Referee->GetPhase() == ENMMatchPhase::Exit || Referee->IsQuitFading()) && Referee->GetWhiteFade() >= 1.f && !bRestartQueued)
		{
			if (!(Referee->GetPhase() == ENMMatchPhase::Exit && Victory && Victory->StartMicAppeal()))
			{
				LeaveMatch();
			}
		}
	}
	if (!bReplay)
	{
		// func_8012C474
		for (int32 A = 0; A < Wrestlers.Num(); ++A)
		{
			for (int32 B = A + 1; B < Wrestlers.Num(); ++B)
			{
				const int32 StepA = Wrestlers[A]->GetEntryStep(), StepB = Wrestlers[B]->GetEntryStep();
				if ((StepA >= 8 && StepA < 0xF) || (StepB >= 8 && StepB < 0xF))
				{
					continue;
				}
				ANMWrestler::ResolveBodies(Wrestlers[A], Wrestlers[B], Config);
			}
		}
	}
	if (bGuestRef && !bRefSignalled && Referee && Referee->IsFighting() && GetGuestRefBody())
	{
		bRefSignalled = true;
		GetGuestRefBody()->StartRefSignal();
	}
	for (ANMRingActor* R : Rings)
	{
		NM::FRingScope RingScope(R);
		R->StepRopes();
	}
	if (MatchFX)
	{
		MatchFX->Step();
	}
	if (PropManager)
	{
		PropManager->StepVenue();
	}
	if (MatchCamera)
	{
		MatchCamera->StepCamera();
	}
	for (int32 i = 0; i < Wrestlers.Num(); ++i)
	{
		FString Spec, At, Len;   // -NMHunch<n>=<update>,<timer>: that wrestler hunched at that update
		if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMHunch%d="), i + 1), Spec, false) && Spec.Split(TEXT(","), &At, &Len)
			&& FCString::Atoi(*At) == MatchFrame && Wrestlers[i])
		{
			Wrestlers[i]->DevHunch(FCString::Atoi(*Len));
		}
		TArray<FString> CD;   // -NMCornerDaze<n>=<update>,<corner>,<back>: dazed in that corner
		if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMCornerDaze%d="), i + 1), Spec, false)
			&& Spec.ParseIntoArray(CD, TEXT(",")) == 3 && FCString::Atoi(*CD[0]) == MatchFrame && Wrestlers[i])
		{
			Wrestlers[i]->DevCornerDaze(FCString::Atoi(*CD[1]), FCString::Atoi(*CD[2]) != 0);
		}
		TArray<FString> WoeSpec;   // -NMWoe<n>=<update>,<corner>: hanging in the Tree of Woe in that corner, 900 updates
		if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMWoe%d="), i + 1), Spec, false)
			&& Spec.ParseIntoArray(WoeSpec, TEXT(",")) == 2 && FCString::Atoi(*WoeSpec[0]) == MatchFrame && Wrestlers[i])
		{
			Wrestlers[i]->DevWoe(FCString::Atoi(*WoeSpec[1]));
		}
		TArray<FString> FaceSpec;   // -NMFace<n>=<from update>,<to update>,<yaw>: held there every update of the range
		if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMFace%d="), i + 1), Spec, false)
			&& Spec.ParseIntoArray(FaceSpec, TEXT(",")) == 3 && MatchFrame >= FCString::Atoi(*FaceSpec[0]) && MatchFrame <= FCString::Atoi(*FaceSpec[1]) && Wrestlers[i])
		{
			Wrestlers[i]->DevFace(FCString::Atof(*FaceSpec[2]));
		}
		int32 HoldType = -1;   // -NMHold<n>=<type>: that wrestler holds an object of that type from update 2
		if (MatchFrame == 2 && Wrestlers[i] && !Wrestlers[i]->GetHeldObject()   // once: a second object would orphan the first
			&& FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMHold%d="), i + 1), HoldType) && HoldType >= 0)
		{
			Wrestlers[i]->DevHold(HoldType);
		}
	}
	if (MatchFrame == 2 && PropManager)
	{
		// -NMObj=<type>,<x>,<z>[,...]: resting objects (game coordinates)
		FString Spec;
		TArray<FString> V;
		if (FParse::Value(FCommandLine::Get(), TEXT("NMObj="), Spec, false) && Spec.ParseIntoArray(V, TEXT(",")) >= 3)
		{
			for (int32 k = 0; k + 2 < V.Num(); k += 3)
			{
				const float X = FCString::Atof(*V[k + 1]), Z = FCString::Atof(*V[k + 2]);
				const bool bRing = FMath::Abs(X) <= 230.f && FMath::Abs(Z) <= 230.f;
				if (ANMObject* O = PropManager->SpawnObject(FCString::Atoi(*V[k]), nullptr))
				{
					O->SetActorLocation(NM::GameToDrawn(FVector(X, Z, (bRing ? 90.f : 0.f) + 30.f)));
					O->Release(1, nullptr);
				}
			}
		}
	}
	++MatchFrame;
	while (ProbeCmds.Num() > 0 && ProbeCmds[0].Key <= MatchFrame)
	{
		if (APlayerController* ProbePC = UGameplayStatics::GetPlayerController(this, 0))
		{
			ProbePC->ConsoleCommand(ProbeCmds[0].Value);
		}
		UE_LOG(LogNMMatch, Log, TEXT("NMCMD %d: %s"), MatchFrame, *ProbeCmds[0].Value);
		ProbeCmds.RemoveAt(0);
	}
	SetCrowdFrames(MatchFrame);
	static const bool bLogExact = FParse::Param(FCommandLine::Get(), TEXT("NMLogExact"));
	if (bLogExact)
	{
		FString Line = FString::Printf(TEXT("NMX %d"), MatchFrame);
		for (ANMWrestler* W : Wrestlers)
		{
			if (W)
			{
				const FVector2D G = W->GetGroundPos();
				const FVector2D P = W->GetPelvisGround();
				const UAnimSequence* Src = W->GetCurAnim() ? NMMontages::Source(W->GetCurAnim()) : nullptr;
				Line += FString::Printf(TEXT(" | %s:%d c%d g %.5f %.5f f %.5f p %.5f %.5f"), *W->GetAnimName().ToString(), W->GetAnimFrame(),
					Src && Src->IsCompressedDataValid() ? 1 : 0, G.X, G.Y, W->GetFacing(), P.X, P.Y);
			}
		}
		UE_LOG(LogNMMatch, Log, TEXT("%s"), *Line);
	}
	if (bLogStates)
	{
		UE_LOG(LogNMMatch, Log, TEXT("NMF %d | %s %s %s:%d (%.0f,%.0f) %.0f t%d [%s] | %s %s %s:%d (%.0f,%.0f) %.0f [%s]"), MatchFrame,
			*Wrestlers[0]->GetDisplayName(), *UEnum::GetValueAsString(Wrestlers[0]->GetFighterState()), *Wrestlers[0]->GetAnimName().ToString(),
			Wrestlers[0]->GetAnimFrame(), Wrestlers[0]->GetGroundPos().X, Wrestlers[0]->GetGroundPos().Y, Wrestlers[0]->GetFacing(),
			Wrestlers[0]->GetHoldTimer(), *Wrestlers[0]->LastAction,
			*Wrestlers[1]->GetDisplayName(), *UEnum::GetValueAsString(Wrestlers[1]->GetFighterState()), *Wrestlers[1]->GetAnimName().ToString(),
			Wrestlers[1]->GetAnimFrame(), Wrestlers[1]->GetGroundPos().X, Wrestlers[1]->GetGroundPos().Y, Wrestlers[1]->GetFacing(),
			*Wrestlers[1]->LastAction);
		if (Wrestlers.IsValidIndex(2))
		{
			const ANMWrestler* R = Wrestlers[2];
			const auto Target = [](const ANMWrestler* W) { return W->GetOpponent() ? W->GetOpponent()->GetSlot() : -1; };
			UE_LOG(LogNMMatch, Log, TEXT("NMF3 %d | %s %s %s:%d (%.0f,%.0f) %.0f ref 0x%X [%s] | targets %d %d %d"), MatchFrame, *R->GetDisplayName(),
				*UEnum::GetValueAsString(R->GetFighterState()), *R->GetAnimName().ToString(), R->GetAnimFrame(), R->GetGroundPos().X, R->GetGroundPos().Y, R->GetFacing(),
				R->GetRefState(), *R->LastAction, Target(Wrestlers[0]), Target(Wrestlers[1]), Target(R));
		}
		if (Rumble)
		{
			LogRumble();
		}
		if (bTag)
		{
			LogTag();
		}
		if (bThree)
		{
			LogThreeWay();
		}
		if (Backstage && Backstage->HasAreas())
		{
			LogBackstage();
		}
		if (RunIns)
		{
			LogRunIns();
		}
		for (int32 i = 0; i < 2; ++i)
		{
			const ANMWrestler* W = Wrestlers[i];
			UE_LOG(LogNMMatch, Log, TEXT("NMSP %d w%d spirit %d shown %d flags %d timer %d flash %d/%d health %.0f max %.0f"), MatchFrame, i,
				FMath::RoundToInt(W->GetSpirit()), W->GetDisplayedSpirit(), (W->IsDanger() ? 1 : 0) | (W->IsSpiritFull() ? 2 : 0) | (W->IsSpecial() ? 4 : 0),
				W->GetSpiritTimer(), W->GetSpiritFlashDir(), W->GetSpiritFlashLeft(), W->GetCondition(), W->GetMaxHealth());
		}
		if (Referee)
		{
			UE_LOG(LogNMMatch, Log, TEXT("NMRF %d phase %d clock %d:%02d pinned %d count %d+%d co %d/%d left %d | w0 loss 0x%X pin %d esc %d bits 0x%X | w1 loss 0x%X pin %d esc %d bits 0x%X"),
				MatchFrame, int32(Referee->GetPhase()), Referee->GetClockMinutes(), Referee->GetClockSeconds(), Referee->GetPinnedIndex(),
				Referee->GetPinCount(FMath::Max(0, Referee->GetPinnedIndex())), Referee->GetPinTicks(FMath::Max(0, Referee->GetPinnedIndex())),
				Referee->IsCountOutOn() ? 1 : 0, Referee->GetCountOutShown(), Referee->GetCountOutRemaining(),
				Wrestlers[0]->GetLossFlags(), Wrestlers[0]->IsPinFlag() ? 1 : 0, Wrestlers[0]->GetEscapeTimer(), Wrestlers[0]->GetHoldBits(),
				Wrestlers[1]->GetLossFlags(), Wrestlers[1]->IsPinFlag() ? 1 : 0, Wrestlers[1]->GetEscapeTimer(), Wrestlers[1]->GetHoldBits());
		}
		for (int32 i = 0; i < Wrestlers.Num() && i < NM::MaxBodies; ++i)
		{
			if (CpuControllers[i])
			{
				UE_LOG(LogNMMatch, Log, TEXT("NMAI %d w%d %s"), MatchFrame, i, *CpuControllers[i]->DebugLine());
			}
		}
		if (MatchCamera)
		{
			const FVector E = MatchCamera->GetActorLocation();
			UE_LOG(LogNMMatch, Log, TEXT("NMCAM %d eye %.0f %.0f %.0f yaw %.1f pitch %.1f look %.1f %.1f"), MatchFrame, E.X, E.Y, E.Z,
				MatchCamera->GetActorRotation().Yaw, MatchCamera->GetActorRotation().Pitch, Wrestlers[0]->GetLookPitch(), Wrestlers[1]->GetLookPitch());
		}
	}
}

void ANMMatchGameMode::SetCpuAIOn(bool bOn)
{
	if (bOn == bCpuAIOn)
	{
		return;
	}
	bCpuAIOn = bOn;
	if (UNMGameInstance* GI = UNMGameInstance::Get(this))
	{
		GI->Debug.bCpuAI = bOn;
	}
	if (bOn)
	{
		for (ANMAIController* AI : CpuControllers)
		{
			if (AI)
			{
				AI->ResumeCpu();
			}
		}
	}
	UE_LOG(LogNMMatch, Log, TEXT("NMDEBUG cpu ai %s at NMF %d"), bOn ? TEXT("on") : TEXT("off"), MatchFrame);
}

int32 ANMMatchGameMode::GetCameraType() const
{
	return MatchCamera ? MatchCamera->GetCameraType() : 0;
}

void ANMMatchGameMode::SetCameraType(int32 Index)
{
	if (!MatchCamera || Index == MatchCamera->GetCameraType())
	{
		return;
	}
	MatchCamera->SetCameraType(Index);
	if (UNMGameInstance* GI = UNMGameInstance::Get(this))
	{
		GI->Debug.CameraType = MatchCamera->GetCameraType();
	}
	UE_LOG(LogNMMatch, Log, TEXT("NMDEBUG camera %s at NMF %d"), *MatchCamera->GetCameraTypeName(Index), MatchFrame);
}

int32 ANMMatchGameMode::GetInstantFinisher() const
{
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	return GI ? GI->Debug.InstantFinisher : 0;
}

void ANMMatchGameMode::SetInstantFinisher(int32 Who)
{
	if (UNMGameInstance* GI = UNMGameInstance::Get(this))
	{
		GI->Debug.InstantFinisher = Who;
	}
	for (int32 I = 0; I < Wrestlers.Num() && I < 2; ++I)
	{
		Wrestlers[I]->SetDebugInstantFinisher((Who & (1 << I)) != 0);
	}
}

int32 ANMMatchGameMode::GetDamageState(int32 Slot) const
{
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	return GI && Slot >= 0 && Slot < 2 ? GI->Debug.DamageState[Slot] : 0;
}

void ANMMatchGameMode::SetDamageState(int32 Slot, int32 Option)
{
	if (Slot < 0 || Slot >= 2)
	{
		return;
	}
	if (UNMGameInstance* GI = UNMGameInstance::Get(this))
	{
		GI->Debug.DamageState[Slot] = Option;
	}
	if (Wrestlers.IsValidIndex(Slot))
	{
		Wrestlers[Slot]->SetDebugDamage(Option);
	}
}

bool ANMMatchGameMode::IsBustOpen(int32 Slot) const
{
	return Wrestlers.IsValidIndex(Slot) && Wrestlers[Slot] && Wrestlers[Slot]->IsBleeding();
}

void ANMMatchGameMode::SetBustOpen(int32 Slot, bool bOn)
{
	if (Slot < 0 || Slot >= 2)
	{
		return;
	}
	if (UNMGameInstance* GI = UNMGameInstance::Get(this))
	{
		GI->Debug.BustOpen[Slot] = bOn ? 1 : 0;
	}
	if (Wrestlers.IsValidIndex(Slot) && Wrestlers[Slot])
	{
		Wrestlers[Slot]->SetDebugBleeding(bOn);
	}
}

int32 ANMMatchGameMode::GetDefJamBloodState(int32 Slot) const
{
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	return GI && Slot >= 0 && Slot < 2 ? GI->Debug.DefJamBlood[Slot] : 0;
}

void ANMMatchGameMode::SetDefJamBloodState(int32 Slot, int32 State)
{
	if (Slot < 0 || Slot >= 2)
	{
		return;
	}
	State = FMath::Clamp(State, 0, 3);
	if (UNMGameInstance* GI = UNMGameInstance::Get(this))
	{
		GI->Debug.DefJamBlood[Slot] = State;
	}
	if (BloodSweat)
	{
		BloodSweat->SetDebugState(Slot, State);
	}
}

const TArray<float>& ANMMatchGameMode::DefJamSweatSizes()
{
	static const TArray<float> Sizes = { 1.f, 1.5f, 2.f, 3.f };
	return Sizes;
}

int32 ANMMatchGameMode::GetDefJamSweatSize() const
{
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	return GI ? FMath::Clamp(GI->Debug.DefJamSweatSize, 0, DefJamSweatSizes().Num() - 1) : 0;
}

void ANMMatchGameMode::SetDefJamSweatSize(int32 Index)
{
	Index = FMath::Clamp(Index, 0, DefJamSweatSizes().Num() - 1);
	if (UNMGameInstance* GI = UNMGameInstance::Get(this))
	{
		GI->Debug.DefJamSweatSize = Index;
	}
	if (BloodSweat)
	{
		BloodSweat->SetSweatSize(DefJamSweatSizes()[Index]);
	}
}

bool ANMMatchGameMode::IsDefJamCutsOn() const
{
	return MatchCamera && MatchCamera->GetDefJamCuts();
}

void ANMMatchGameMode::SetDefJamCutsOn(bool bOn)
{
	if (MatchCamera)
	{
		MatchCamera->SetDefJamCuts(bOn);
	}
	if (UNMGameInstance* GI = UNMGameInstance::Get(this))
	{
		GI->Debug.bDefJamCuts = bOn;
	}
	UE_LOG(LogNMMatch, Log, TEXT("NMDEBUG def jam cuts %s at NMF %d"), bOn ? TEXT("on") : TEXT("off"), MatchFrame);
}

void ANMMatchGameMode::SetDebugFrozen(bool bOn)
{
	if (bOn == bDebugFreeze)
	{
		return;
	}
	bDebugFreeze = bOn;
	FreezeAccumulator = 0.0;
	SetWorldStopped(bOn || IsPausedByMenu());
	UE_LOG(LogNMMatch, Log, TEXT("NMDEBUG freeze %d at NMF %d"), bOn ? 1 : 0, MatchFrame);
}

void ANMMatchGameMode::ExitMusic()
{
	if (bMusicExit)
	{
		return;
	}
	// a winner's theme plays on through the load
	bMusicExit = true;
	UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(this);
	if (Music && (MusicId < 0x16 || (Victory && Victory->GetType() == ENMVictoryType::VPW2 && MusicId == UNMMusicSubsystem::VPW2VictoryMusic)
		|| (Victory && Victory->GetType() == ENMVictoryType::Revenge)))
	{
		Music->Step(0, 0, 0);
		UE_LOG(LogNMMatch, Log, TEXT("NMMUSIC exit: id %d stops"), MusicId);
	}
}

void ANMMatchGameMode::SetMatchHudShown(bool bShown)
{
	if (HudWidget)
	{
		HudWidget->SetVisibility(bShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
}

void ANMMatchGameMode::LeaveAfterVictory(bool bRematch, bool bScreenShown)
{
	if (bRestartQueued)
	{
		return;
	}
	ExitMusic();
	if (bRematch)
	{
		bRestartQueued = true;
		UE_LOG(LogNMMatch, Log, TEXT("NMMATCH restart (the Victory Type's rematch)"));
		if (UNMGameInstance* GI = UNMGameInstance::Get(this))
		{
			GI->bRematchNext = true;
		}
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			PC->ConsoleCommand(TEXT("RestartLevel"));
		}
		return;
	}
	bPostScreenShown = bScreenShown;
	LeaveMatch();
}

FString ANMMatchGameMode::WinnerSceneOptions() const
{
	// func_8010CD18
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	const int32 VenueArena = bFromFrontEnd && GI ? GI->Setup.Arena : NMArena::Raw;
	if ((uint32(MatchRules.MatchFlags) & (NMMatchType::RoyalRumble | NMMatchType::Cage)) != 0 || VenueArena < 0 || VenueArena >= 10 || !Referee)
	{
		return FString();
	}
	// as NM's, the 8 bit finds no human and plays nothing
	const int32 D = Referee->GetDecision();
	const int32 Slot = (D & 1) ? 0 : (D & 2) ? 1 : (D & 4) ? 2 : (D & 8) ? 4 : -1;
	if (Slot < 0 || Slot >= NM::MaxBodies || MenuPad[Slot] == 0 || !Wrestlers.IsValidIndex(Slot) || !Wrestlers[Slot])
	{
		return FString();
	}
	const UNMStoryDatabase* Db = UNMStoryDatabase::Get();
	const int32 Id = Wrestlers[Slot]->GetRosterIndex() & 0xFFF;
	const FNMWinnerScene* W = Db ? Db->FindWinnerScene(Id) : nullptr;
	if (!W || !W->Scene)
	{
		return FString();
	}
	return FString::Printf(TEXT("NMScene=%d?NMSceneArena=%d?NMScenePost=1?NMSceneWinner=%d?NMSceneWinnerType=%d"), W->Scene->Number, VenueArena, Id,
		Wrestlers[Slot]->GetCostume() & 3);
}

void ANMMatchGameMode::LeaveMatch()
{
	// func_800D9960
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	ExitMusic();
	const bool bProbe = Scripts[0].Num() > 0 || Scripts[1].Num() > 0 || FParse::Param(FCommandLine::Get(), TEXT("NMNoIntro"));
	// a quit leaves no match facts (the chapter plays again), a rematch neither
	if (GI && !(PauseMenu && (PauseMenu->WantsQuit() || PauseMenu->WantsRematch())))
	{
		WriteFacts(&GI->Setup, NMTally::IsDecided());
	}
	else if (GI && PauseMenu && PauseMenu->WantsQuit())
	{
		WriteFacts(&GI->Setup, false);
	}
	if (bStoryProbe && !(PauseMenu && PauseMenu->WantsQuit()) && !FParse::Param(FCommandLine::Get(), TEXT("NMNoRestart")))
	{
		bRestartQueued = true;
		UE_LOG(LogNMMatch, Log, TEXT("NMMATCH restart (the -NMStory probe)"));
		if (PC)
		{
			PC->ConsoleCommand(TEXT("RestartLevel"));
		}
		return;
	}
	if (PauseMenu && PauseMenu->WantsQuit())
	{
		bRestartQueued = true;
		UE_LOG(LogNMMatch, Log, TEXT("NMPAUSE quit: to Superstar Select"));
		if (GI)
		{
			GI->Entry = ENMFrontEndEntry::QuitMatch;
		}
		UGameplayStatics::OpenLevel(this, NMPaths::FrontEndMap);
	}
	else if (PauseMenu && PauseMenu->WantsRematch())
	{
		bRestartQueued = true;
		UE_LOG(LogNMMatch, Log, TEXT("NMMATCH restart"));
		if (PC)
		{
			if (UNMGameInstance* RematchGI = UNMGameInstance::Get(this)) { RematchGI->bRematchNext = true; }
				PC->ConsoleCommand(TEXT("RestartLevel"));
		}
	}
	else if (!FParse::Param(FCommandLine::Get(), TEXT("NMNoRestart")))
	{
		bRestartQueued = true;
		if (GI && (bFromFrontEnd || !bProbe))
		{
			if (!bFromFrontEnd)
			{
				// a direct boot in the editor: that screen needs the match's two wrestlers
				GI->Setup.bActive = true;
				for (int32 I = 0; I < 2; ++I)
				{
					GI->Setup.Row[I] = SpawnedRow[I];
					GI->Setup.WrestlerId[I] = Wrestlers[I]->GetRosterIndex();
					GI->Setup.Controller[I] = CpuControllers[I] ? 0 : I + 1;
				}
				for (int32 I = 0; bRumble && Rumble && I < RumbleSlots; ++I)
				{
					const FNMRumbleEntrant* First = Rumble->GetEntrant(UNMRumble::StartIndex(I, RumbleTeams));
					GI->Setup.Row[I] = First ? First->Row : SpawnedRow[I];
					GI->Setup.WrestlerId[I] = First && First->Actor ? First->Actor->GetRosterIndex() : 0;
					GI->Setup.Costume[I] = First ? First->Costume : 0;
					GI->Setup.Controller[I] = MenuPad[I];
					GI->Setup.TeamSize[I & 3] = RumbleTeams[I & 3];
					GI->Setup.MatchFlags = MatchRules.MatchFlags;
					GI->Setup.EntrantCount = Rumble->GetCount();
				}
				for (int32 I = 0; (bTag || bThree) && I < (bThree ? 3 : 4) && Wrestlers.IsValidIndex(I); ++I)
				{
					if (bThree && bGuestRef && I == 0)
					{
						GI->Setup.RefRow = SpawnedRow[3];
						GI->Setup.RefId = Wrestlers.IsValidIndex(3) ? Wrestlers[3]->GetRosterIndex() : 0;
						GI->Setup.RefCostume = Wrestlers.IsValidIndex(3) ? Wrestlers[3]->GetCostume() : 0;
					}
					GI->Setup.Row[I] = SpawnedRow[I];
					GI->Setup.WrestlerId[I] = Wrestlers[I]->GetRosterIndex();
					GI->Setup.Costume[I] = Wrestlers[I]->GetCostume();
					GI->Setup.Controller[I] = MenuPad[I];
					GI->Setup.MatchFlags = MatchRules.MatchFlags;
				}
			}
			GI->Setup.Winner = Referee ? Referee->GetWinnerIndex() : -1;
			GI->Setup.WinnerTeam = !(bTag || bHandicap) || !Referee ? -1 : (Referee->GetDecision() & 0x200) ? 0 : (Referee->GetDecision() & 0x100) ? 1 : -1;
			GI->Setup.bTitleKept = Referee && (Referee->GetDecision() & 0xA0000) != 0;
			NoteResultForMenus(GI->Setup);
			GI->Setup.bPostScreenShown = bPostScreenShown;
			GI->Entry = ENMFrontEndEntry::Played;
			const FString WinnerScene = WinnerSceneOptions();
			if (!WinnerScene.IsEmpty())
			{
				const int32 VenueArena = bFromFrontEnd ? GI->Setup.Arena : NMArena::Raw;
				UE_LOG(LogNMMatch, Log, TEXT("NMMATCH exit: the winner's scene first (%s)"), *WinnerScene);
				UGameplayStatics::OpenLevel(this, NMArena::MapOf(VenueArena), true, WinnerScene);
				return;
			}
			UE_LOG(LogNMMatch, Log, TEXT("NMMATCH exit: to the Quit / Rematch screen%s"), bPostScreenShown ? TEXT(" (shown already: Quit's way)") : TEXT(""));
			UGameplayStatics::OpenLevel(this, NMPaths::FrontEndMap);
		}
		else
		{
			UE_LOG(LogNMMatch, Log, TEXT("NMMATCH restart"));
			if (GI)
			{
				GI->MatchMusicId = -1;
			}
			if (PC)
			{
				if (UNMGameInstance* RematchGI = UNMGameInstance::Get(this)) { RematchGI->bRematchNext = true; }
				PC->ConsoleCommand(TEXT("RestartLevel"));
			}
		}
	}
}

void ANMMatchGameMode::NoteResultForMenus(FNMMatchSetup& Setup) const
{
	if (!Referee)
	{
		return;
	}
	if (!bRumble)
	{
		Setup.Decision = Referee->GetDecision();
	}
	Setup.ResultMinutes = Referee->GetClockMinutes();
	Setup.ResultSeconds = Referee->GetClockSeconds();
}

void ANMMatchGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (UNMGameInstance* LoadGI = UNMGameInstance::Get(this))
	{
		LoadGI->TickLoad(false);
		LoadGI->LogLoadTick(TEXT("match"), DeltaSeconds);
	}
	// -NMShots=5,10,20: screenshots at these seconds, for checking a cooked build
	static TArray<FString> ShotTimes;
	static const bool bShotsParsed = [] { FString S; if (FParse::Value(FCommandLine::Get(), TEXT("NMShots="), S, false)) S.ParseIntoArray(ShotTimes, TEXT(",")); return true; }();
	if (ShotTimes.Num() > 0 && GetWorld()->GetRealTimeSeconds() >= FCString::Atof(*ShotTimes[0]))
	{
		FScreenshotRequest::RequestScreenshot(false);
		ShotTimes.RemoveAt(0);
	}
	if (StoryScene)
	{
		StoryScene->Tick(DeltaSeconds);
		return;
	}
	if (!bReady)
	{
		return;
	}
	if (bHoldForPreload)
	{
		// the match-start streams finish before the first update: nothing loads synchronously mid-match
		const bool bPending = (Wrestlers.Num() > 0 && (Wrestlers[0]->IsPreloadPending() || Wrestlers.Last()->IsPreloadPending()))
			|| (MatchFX && MatchFX->GetCrowd() && MatchFX->GetCrowd()->IsPreloadPending());
		if (bPending)
		{
			return;
		}
		// and the shader pipelines the actors asked for (cooked only), or bodies appear one by one after the fade. Requests are counted a frame
		// or more after the actors exist, so zero must last a few frames; at most 10 s
		if (PipelineStateCache::IsPSOPrecachingEnabled())
		{
			const double Now = FPlatformTime::Seconds();
			if (ShaderHoldStart == 0.0)
			{
				ShaderHoldStart = ShaderQuietSince = Now;
			}
			const UNMGameInstance* ShaderGI = UNMGameInstance::Get(this);
			if (ShaderGI && ShaderGI->PipelinesRemaining() > 0)
			{
				ShaderQuietFrames = 0;
				ShaderQuietSince = Now;
			}
			else
			{
				++ShaderQuietFrames;
			}
			if (Now - ShaderHoldStart < 10.0 && (ShaderQuietFrames < 3 || Now - ShaderQuietSince < 0.25))
			{
				return;
			}
			UE_LOG(LogNMMatch, Log, TEXT("NMMATCH shader pipelines ready after %.2f s"), Now - ShaderHoldStart);
		}
		bHoldForPreload = false;
		UE_LOG(LogNMMatch, Log, TEXT("NMMATCH preloads resident: the match starts"));
	}
	if (!bEntranceChecked)
	{
		bEntranceChecked = true;
		const TCHAR* Cmd = FCommandLine::Get();
		const bool bProbe = Scripts[0].Num() > 0 || Scripts[1].Num() > 0 || FParse::Param(Cmd, TEXT("NMNoIntro"));
		UNMGameInstance* GI = UNMGameInstance::Get(this);
		const bool bRematch = GI && GI->bRematchNext;
		if (GI)
		{
			GI->bRematchNext = false;
		}
		{
			TArray<ANMWrestler*> CardBodies;
			for (ANMWrestler* W : Wrestlers)
			{
				if (W->GetSideRole() == 0)
				{
					CardBodies.Add(W);
				}
			}
			MatchCard = FNMMatchCard::Build(this, CardBodies);
		}
		const UNMArenaData* ArenaRules = ANMWorldSettings::ArenaOf(this);
		const bool bArenaEntrances = !ArenaRules || ArenaRules->bEntrances;
		const bool bDefJamIntro = ArenaRules && ArenaRules->EntranceStyle == ENMEntranceStyle::DefJam;
		const int32 StoryEntr = StoryEntrances();
		const bool bUsualEntrance = (FParse::Param(Cmd, TEXT("NMEntrance")) || !bProbe) && (!bRematch || bDefJamIntro);
		if ((StoryEntr >= 0 ? StoryEntr == 1 : bUsualEntrance) && !FParse::Param(Cmd, TEXT("NMNoEntrance")) && bArenaEntrances)
		{
			Entrance = NewObject<UNMEntrance>(this);
			if (HudWidget)
			{
				HudWidget->SetVisibility(ESlateVisibility::Hidden);
			}
			Entrance->SetRematch(bRematch);
			Entrance->Start(this, MatchCard);
		}
		else
		{
			for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			{
				if (It->ActorHasTag(TEXT("NMEntranceSet")))
				{
					It->SetActorHiddenInGame(true);
				}
			}
		}
	}
	if (Entrance && Entrance->IsActive())
	{
		Entrance->Tick(DeltaSeconds);
		if (!Entrance->IsActive())
		{
			if (HudWidget)
			{
				HudWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
			if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
			{
				PC->SetViewTarget(MatchCamera);
			}
		}
		return;
	}
	// while the world's clock is stopped, what runs takes real time
	const float RealDelta = UNMTimeSubsystem::RealDelta(this, DeltaSeconds);
	if (Victory)
	{
		Victory->Tick(RealDelta, DeltaSeconds);
		if (Victory->HoldsMatch())
		{
			return;
		}
	}
	if (bDebugFreeze)
	{
		FreezeAccumulator += RealDelta;
		while (FreezeAccumulator >= NM::FrameTime)
		{
			FreezeAccumulator -= NM::FrameTime;
			if (MatchCamera)
			{
				MatchCamera->StepCamera();
			}
			// a tap while frozen doesn't arrive when the match goes on
			for (int32 I = 0; I < 2; ++I)
			{
				if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(this, I)))
				{
					PC->ConsumePad();
				}
			}
		}
		if (MatchCamera)
		{
			MatchCamera->UpdateCamera(FMath::Min(1.f, float(FreezeAccumulator / NM::FrameTime)));
		}
		return;
	}
	if (Reel && Reel->IsOpen())
	{
		Reel->Tick(DeltaSeconds);
		if (Reel->WantsClose())
		{
			CloseReel();
		}
		return;
	}
	if (ReelPauseWait > 0)
	{
		if (--ReelPauseWait == 0)
		{
			SetWorldStopped(true);
		}
		return;
	}
	// Accumulator keeps its value, so the first frame after the menu interpolates on from where the last one stood
	if (PauseMenu && PauseMenu->IsFrozen())
	{
		MenuAccumulator += RealDelta;
		while (MenuAccumulator >= NM::FrameTime && PauseMenu->IsFrozen())
		{
			MenuAccumulator -= NM::FrameTime;
			// -NMPauseCmds="<update>:<console command>;..." at the pause menu's own updates
			++PauseFrame;
			while (PauseCmds.Num() > 0 && PauseCmds[0].Key <= PauseFrame)
			{
				if (APlayerController* ProbePC = UGameplayStatics::GetPlayerController(this, 0))
				{
					ProbePC->ConsoleCommand(PauseCmds[0].Value);
				}
				UE_LOG(LogNMMatch, Log, TEXT("NMCMD pause %d: %s"), PauseFrame, *PauseCmds[0].Value);
				PauseCmds.RemoveAt(0);
			}
			StepPause(false);
		}
		return;
	}
	Accumulator += FMath::Min(DeltaSeconds, 0.25f);
	while (Accumulator >= NM::FrameTime)
	{
		Accumulator -= NM::FrameTime;
		StepMatch();
		StepPause(true);
		if (PauseMenu && PauseMenu->IsFrozen())
		{
			break;
		}
		if (Victory && Victory->HoldsMatch())
		{
			break;
		}
	}
	if (Victory && Victory->HoldsMatch())
	{
		return;   // the scene poses its bodies from now on
	}
	const float Alpha = FMath::Min(1.f, float(Accumulator / NM::FrameTime));
	const bool bReplay = Referee && Referee->IsReplayPlaying();
	if (bReplay)
	{
		Referee->UpdateReplayPresentation(Alpha, DeltaSeconds);
	}
	for (ANMWrestler* W : Wrestlers)
	{
		W->UpdatePresentation(Alpha, DeltaSeconds);
	}
	for (ANMRingActor* R : Rings)
	{
		R->UpdatePresentation(Alpha);
		R->DrawDebugView();
	}
	if (bRingDebug)
	{
		for (ANMWrestler* W : Wrestlers)
		{
			NM::FRingScope RingScope(W->GetRing());
			const FVector2D P = W->GetPelvisGround();
			const FVector C = NM::GameToDrawn(FVector(P.X, P.Y, NM::Ring().MatZ * (W->GetLocationArea() == ENMLocation::Floor ? 0.f : 1.f) + 2.f));
			DrawDebugCircle(GetWorld(), C, 30.f, 32, FColor::Green, false, 0.05f, 1, 1.5f, FVector::YAxisVector, FVector::XAxisVector, false);
		}
	}
	if (MatchFX)
	{
		MatchFX->UpdatePresentation(Alpha);
	}
	if (BloodSweat)
	{
		BloodSweat->UpdatePresentation();
	}
	if (PropManager && !bReplay)
	{
		PropManager->UpdatePresentation(Alpha);
	}
	if (PropManager)
	{
		PropManager->PresentVenue(Alpha);
	}
	if (ANMCageActor* Cage = NMCage::Get())
	{
		Cage->UpdatePresentation(Alpha);
	}
	if (MatchCamera)
	{
		MatchCamera->UpdateCamera(Alpha);
	}
}
