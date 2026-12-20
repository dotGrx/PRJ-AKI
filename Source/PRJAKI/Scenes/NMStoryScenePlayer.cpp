
#include "Scenes/NMStoryScenePlayer.h"

#include "Arena/NMRingActor.h"
#include "Arena/NMArena.h"
#include "Arena/NMCrowd.h"
#include "Audio/NMMusic.h"
#include "Audio/NMSfx.h"
#include "Backstage/NMBackstage.h"
#include "Backstage/NMBackstageMatch.h"
#include "Camera/CameraComponent.h"
#include "Core/NMData.h"
#include "Core/NMGameInstance.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "Entrance/NMEntranceItems.h"
#include "EngineUtils.h"
#include "FrontEnd/NMFrontEnd.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Match/NMMatchCard.h"
#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchPlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "MovieScene.h"
#include "MovieSceneTimeHelpers.h"
#include "Scenes/NMStorySceneDirector.h"
#include "Scenes/NMStoryCredits.h"
#include "Story/NMStoryData.h"
#include "Story/NMStorySubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UI/NMStoryBox.h"
#include "Wrestler/NMAnimInstance.h"
#include "Wrestler/NMWrestler.h"
#include "Core/NMPaths.h"

DEFINE_LOG_CATEGORY(LogNMStoryScene);

namespace
{
	constexpr double Ticks = 800.0;   // An update in the sequences' tick resolution (24000 / 30).
	constexpr int32 KA = int32(ENMButton::A), KB = int32(ENMButton::B), KStart = int32(ENMButton::Start);
	constexpr int32 KUp = int32(ENMButton::DUp), KDown = int32(ENMButton::DDown);

	double SlotEnd(double Pos) { return FMath::FloorToDouble(Pos / Ticks) * Ticks + Ticks - 0.5; }

	/** func_8010F058: a 12-bit angle turned toward Want by at most Max, the shortest way. */
	int32 TurnToward(int32 Cur, int32 Want, int32 Max)
	{
		int32 D = (Want - Cur) & 0xFFF;
		if (D >= 0x800)
		{
			D -= 0x1000;
		}
		return (Cur + FMath::Clamp(D, -Max, Max)) & 0xFFF;
	}

	/** func_800DF040: the 12-bit heading of (dx, dz), 0 = +z, 0x400 = +x; -1 for none. */
	int32 HeadingOf(int32 Dx, int32 Dz)
	{
		if (Dx == 0 && Dz == 0)
		{
			return -1;
		}
		const double A = FMath::Atan2(double(Dx), double(Dz));
		return int32(FMath::RoundToInt(A * 4096.0 / (2.0 * PI))) & 0xFFF;
	}
}

ANMWrestler* UNMStoryScenePlayer::SpawnBody(int32 Slot)
{
	// His own body, rig and anim mapping; a wrestler with stats only (no body yet) is left out.
	UNMStorySubsystem* Story = UNMStorySubsystem::Get(GM);
	FNMStoryActor& A = Actors[Slot];
	const FNMStoryCast C = bWinner ? WinnerCast[Slot & 3] : Story ? Story->GetSceneCast(Slot) : FNMStoryCast();
	A.Row = C.Row;
	A.Costume = C.Costume & 3;
	A.BeltId = bWinner ? -1 : Story ? Story->GetSceneBelt(Slot) : -1;
	if (C.IsEmpty())
	{
		return nullptr;
	}
	const UNMRosterData* Table = GM->Roster.LoadSynchronous();
	const UNMWrestlerData* WData = Table && !C.Row.IsEmpty() ? Table->FindWrestler(C.Row) : nullptr;
	if (!WData || !WData->Moveset || !WData->Attributes.HasBody())
	{
		UE_LOG(LogNMStoryScene, Warning, TEXT("NMSCENE %d: cast slot %d is %s (id 0x%X type %d): %s - left out of the scene"), Scene, Slot, C.Row.IsEmpty() ? TEXT("-") : *C.Row,
			C.Id, C.Costume + 1, WData ? TEXT("stats but no body or moveset yet (Docs/PRJAKI_Championship.md 1, the roster)") : TEXT("not in the port's roster"));
		return nullptr;
	}
	const UNMEngineConfig* Config = GM->GetEngineConfigForScenes();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ANMWrestler* W = GM->GetWorld()->SpawnActor<ANMWrestler>(ANMWrestler::StaticClass(), FTransform::Identity, Params);
	if (!W)
	{
		return nullptr;
	}
	const TArray<TObjectPtr<ANMRingActor>>& Rings = GM->GetRingsForScenes();
	if (Rings.Num() > 0)
	{
		W->SetRing(Rings[0]);
	}
	W->SetCostumeOverride(A.Costume);
	NM::FRingScope SpawnScope(W->GetRing());
	W->InitWrestler(WData, Config, FVector2D::ZeroVector, 0.f, Slot);
	W->SetActorHiddenInGame(true);
	A.Belt = UNMEntrance::AttachBeltTo(W, A.BeltId == 0 && ANMFrontEndGameMode::IdOfRow(C.Row) == 2 ? 7 : A.BeltId, C.Row);
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d: cast slot %d = %s type %d%s"), Scene, Slot, *C.Row, A.Costume + 1, A.Belt ? *FString::Printf(TEXT(", belt %d"), A.BeltId) : TEXT(""));
	return W;
}

void UNMStoryScenePlayer::StartWinner(ANMMatchGameMode* InGM, int32 WinnerId, int32 WinnerType, int32 InArena)
{
	// The winner scene row gives the scene and its music, and casts either the row's three or the winner alone.
	const UNMStoryDatabase* Db = UNMStoryDatabase::Get();
	const FNMWinnerScene* W = Db ? Db->FindWinnerScene(WinnerId & 0xFFF) : nullptr;
	bWinner = true;
	if (!W || !W->Scene)
	{
		UE_LOG(LogNMStoryScene, Error, TEXT("NMSCENE no winner's scene for 0x%X in DA_Story's Winner Scenes (PRJAKI_ONLY=story)"), WinnerId);
		Start(InGM, 0, InArena, true);
		return;
	}
	if (W->Cast.Num() > 0)
	{
		for (int32 K = 0; K < W->Cast.Num() && K < 4; ++K)
		{
			WinnerCast[K] = NMStoryRoster::CastOf(W->Cast[K].Packed());
		}
	}
	else
	{
		WinnerCast[0] = NMStoryRoster::CastOf((WinnerId & 0xFFF) | (WinnerType & 3) << 12);
	}
	WinnerMusic = W->MusicId();
	Start(InGM, W->Scene->Number, InArena, true);
	MusicId = WinnerMusic;
	MusicCue = 0;
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d: the winner's scene for 0x%X (%s), music %d, cast %s"), Scene, WinnerId & 0xFFF, *W->Scene->Summary, WinnerMusic,
		*FString::Printf(TEXT("%s / %s / %s"), *WinnerCast[0].Row, *WinnerCast[1].Row, *WinnerCast[2].Row));
}

void UNMStoryScenePlayer::Start(ANMMatchGameMode* InGM, int32 InScene, int32 InArena, bool bInPostMatch)
{
	GM = InGM;
	Scene = InScene;
	Arena = InArena;
	bPostMatch = bInPostMatch;
	bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
	int32 RandSeed = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMRandSeed="), RandSeed))
	{
		Random.Seed(uint32(RandSeed));
	}
	UWorld* World = GM->GetWorld();
	if (UNMStorySubsystem* Story = UNMStorySubsystem::Get(GM))
	{
		Chapter = Story->GetBlackboard().Record.Chapter;
		Stage = Story->GetBlackboard().Stage;
	}
	FString PadScript;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMScenePad1="), PadScript, false))
	{
		Script = ANMMatchGameMode::ParseScript(PadScript);
	}
	FString CmdList;   // -NMSceneCmds="<update>:<console command>;..." ('~' a space), e.g. "120:NMShotUI~C:/Temp/x.png"
	TArray<FString> CmdParts;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMSceneCmds="), CmdList, false) && CmdList.ParseIntoArray(CmdParts, TEXT(";")) > 0)
	{
		for (const FString& C : CmdParts)
		{
			FString At, Cmd;
			if (C.Split(TEXT(":"), &At, &Cmd))
			{
				ProbeCmds.Emplace(FCString::Atoi(*At), Cmd.Replace(TEXT("~"), TEXT(" ")));
			}
		}
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Camera = World->SpawnActor<ANMEntranceCamera>(ANMEntranceCamera::StaticClass(), FTransform::Identity, Params);
	Events = World->SpawnActor<ANMEntranceEvents>(ANMEntranceEvents::StaticClass(), FTransform::Identity, Params);
	Events->Host = this;
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(GM, 0))
	{
		PC->SetViewTarget(Camera);
		Widget = CreateWidget<UNMStoryBoxWidget>(PC, UNMStoryBoxWidget::StaticClass());
		if (Widget)
		{
			Widget->SetPlayer(this);
			Widget->AddToViewport(50);
		}
	}
	for (int32 S = 0; S < 4; ++S)
	{
		Actors[S].Body = SpawnBody(S);
	}
	SetVenue(-1, false);
	Fade = 0xFF;
	FadeTarget = 0;
	FadeSpeed = 0x10;
	MusicId = 0;
	// The crowd ambience starts at update 0 and plays on to the END; nothing in a scene re-volumes it.
	const UNMStoryDatabase* SceneDb = UNMStoryDatabase::Get();
	const UNMStoryScene* SceneData = SceneDb ? SceneDb->FindScene(Scene) : nullptr;
	Sequence = SceneData ? SceneData->Sequence.LoadSynchronous() : nullptr;
	if (!Sequence)
	{
		UE_LOG(LogNMStoryScene, Error, TEXT("NMSCENE scene %d: no Story Scene asset or no sequence on it (PRJAKI_ONLY=story)"), Scene);
		bEnding = true;
		return;
	}
	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bDisableCameraCuts = true;
	Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceKeepState;
	ALevelSequenceActor* Actor = nullptr;
	Player = ULevelSequencePlayer::CreateLevelSequencePlayer(GM, Sequence, Settings, Actor);
	SeqActor = Actor;
	UMovieScene* MS = Sequence->GetMovieScene();
	for (int32 I = 0; I < MS->GetSpawnableCount(); ++I)
	{
		if (MS->GetSpawnable(I).GetName() == TEXT("Events") && SeqActor)
		{
			SeqActor->SetBinding(UE::MovieScene::FFixedObjectBindingID(MS->GetSpawnable(I).GetGuid(), MovieSceneSequenceID::Root), { Events.Get() });
		}
	}
	for (int32 I = 0; I < MS->GetPossessableCount(); ++I)
	{
		if (MS->GetPossessable(I).GetName() == TEXT("Events") && SeqActor)
		{
			SeqActor->SetBinding(UE::MovieScene::FFixedObjectBindingID(MS->GetPossessable(I).GetGuid(), MovieSceneSequenceID::Root), { Events.Get() });
		}
	}
	for (const FMovieSceneMarkedFrame& M : MS->GetMarkedFrames())
	{
		const int32 T = M.FrameNumber.Value;
		if (M.Label == TEXT("H") || M.Label == TEXT("C") || M.Label == TEXT("E"))
		{
			ControlTicks.Add(T);
		}
		else
		{
			Labels.Add(FName(*M.Label), T);
		}
	}
	ControlTicks.Sort();
	EndTicks = double(UE::MovieScene::DiscreteExclusiveUpper(MS->GetPlaybackRange()).Value);
	Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime::FromDecimal(0.0), EUpdatePositionMethod::Jump));
	if (bPostMatch)
	{
		// A post-match scene has no card: update 0's keys run first, then the card's updates are jumped over.
		EvaluateTo(Ticks - 0.5);
		if (const int32* At = Labels.Find(TEXT("Script")))
		{
			JumpTo(double(*At) - 0.5);
		}
	}
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d start: %s, chapter %d stage %d arena %d%s, %d control marks, %d bodies"), Scene, *GetNameSafe(Sequence), Chapter, Stage, Arena,
		bPostMatch ? TEXT(" (post-match: no card)") : TEXT(""), ControlTicks.Num(),
		int32(Actors[0].Body != nullptr) + int32(Actors[1].Body != nullptr) + int32(Actors[2].Body != nullptr) + int32(Actors[3].Body != nullptr));
}

int32 UNMStoryScenePlayer::ReadPress(int32& OutHeld)
{
	int32 Held = 0;
	if (ScriptStep < Script.Num())
	{
		Held = Script[ScriptStep].Held;
		if (Script[ScriptStep].Stick.Y > 0.5f) { Held |= KUp; }
		if (Script[ScriptStep].Stick.Y < -0.5f) { Held |= KDown; }
		if (++ScriptFrame >= Script[ScriptStep].Frames)
		{
			ScriptFrame = 0;
			++ScriptStep;
		}
	}
	else if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(GM, 0)))
	{
		const FNMPadFrame P = PC->ConsumePad();
		Held = P.Held;
		if (P.Stick.Y > 0.5f) { Held |= KUp; }
		if (P.Stick.Y < -0.5f) { Held |= KDown; }
	}
	const int32 Pressed = Held & ~PrevHeld;
	PrevHeld = Held;
	OutHeld = Held;
	return Pressed;
}

void UNMStoryScenePlayer::StartCredits(ANMMatchGameMode* InGM)
{
	GM = InGM;
	Credits = NewObject<UNMStoryCredits>(this);
	Credits->Start(InGM);
}

void UNMStoryScenePlayer::Tick(float DeltaSeconds)
{
	if (Credits)
	{
		Credits->Tick(DeltaSeconds);
		bFinished = Credits->IsFinished();
		return;
	}
	if (bFinished || !GM)
	{
		return;
	}
	if (Crowd)
	{
		Crowd->UpdatePresentation();
	}
	if (HandOff)
	{
		HandOff->Tick(DeltaSeconds);
		if (!HandOff->IsActive())
		{
			EndEntrance();
		}
		return;
	}
	Accumulator += FMath::Min(DeltaSeconds, 0.25f);
	while (Accumulator >= NM::FrameTime && !bFinished && !HandOff)
	{
		Accumulator -= NM::FrameTime;
		Step();
	}
	if (!bFinished && !HandOff)
	{
		const float Alpha = FMath::Min(1.f, float(Accumulator / NM::FrameTime));
		PresentActors(Alpha, DeltaSeconds);
		PresentCamera();
		GM->PresentEntranceCrowd();
	}
}

void UNMStoryScenePlayer::Step()
{
	++Update;
	while (ProbeCmds.Num() > 0 && ProbeCmds[0].Key <= Update)
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(GM, 0))
		{
			PC->ConsoleCommand(ProbeCmds[0].Value);
		}
		ProbeCmds.RemoveAt(0);
	}
	int32 Held = 0;
	const int32 Pressed = ReadPress(Held);
	GM->StepEntranceCrowd(Update);
	if (Crowd)
	{
		Crowd->StepScene();
	}
	StepActors();
	StepCamera();
	StepEffects();
	if (Flash > 0)
	{
		for (int32 N = bOpeningFlash ? 2 : 1; N > 0 && Flash > 0; --N)
		{
			// The value falls by 1, 3, 5, ...; the opening applies it twice an update from 61.
			Flash = FMath::Max(0, Flash - FlashStep);
			FlashStep += 2;
		}
		DissolveAlpha *= float(Flash) / 255.f;
	}
	if (CoverUpdates > 0 && --CoverUpdates == 0 && Venue != -1)
	{
		bCover = false;
	}
	if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(GM))
	{
		if (MusicId > 0)
		{
			Music->Step(MusicId, 0x20, 1, MusicCue);
		}
		else if (MusicId == 0)
		{
			Music->Step(0, 0, 0);
		}
	}
	if (bSkipAsked && !bEnding)
	{
		Fade = FMath::Min(0xFF, Fade + 0x20);
		if (Fade >= 0xFF)
		{
			bEnding = true;
		}
		return;
	}
	if (bEnding)
	{
		// The scene goes on under a fade to white; on the update after it is white, the sounds stop and the story goes on.
		if (Fade >= 0xFF)
		{
			Finish();
			return;
		}
		Fade = FMath::Min(0xFF, Fade + 0x10);
		return;
	}
	if (bBoxPending && !bBoxShown && Fade == 0 && Flash == 0)
	{
		bBoxShown = true;
	}
	bool bReleased = false;
	if (bHolding)
	{
		if (bEndStep)
		{
			if (Fade == FadeTarget)
			{
				bReleased = true;
			}
			else
			{
				Fade = FadeTarget > Fade ? FMath::Min(FadeTarget, Fade + 0x20) : FMath::Max(FadeTarget, Fade - 0x20);
			}
		}
		else
		{
			++Counter;
			Special(-1);
			if (Wait == ENMStoryWait::Choice)
			{
				// The choice dims the picture: toward 0 at the step's speed, then toward -0x80 by 10 (it settles at -10).
				Fade = Fade > 0 ? FMath::Max(0, Fade - FadeSpeed) : FMath::Min(0, Fade + FadeSpeed);
				Fade = FMath::Max(-0x80, Fade - 10);
			}
			else
			{
				Fade = Fade > FadeTarget ? FMath::Max(FadeTarget, Fade - FadeSpeed) : FMath::Min(FadeTarget, Fade + FadeSpeed);
			}
			bReleased = CheckHold(Pressed, Held);
		}
		if (bReleased && bWinner && !bEndStep && (Pressed & (KA | KB | KStart)))
		{
			bSkipAsked = true;
			bHolding = false;
			Wait = ENMStoryWait::None;
			UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d u%d: skipped"), Scene, Update);
			return;
		}
		if (bReleased)
		{
			bHolding = false;
			bEndStep = false;
			if (bLog)
			{
				UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d u%d wait %s done"), Scene, Update, *UEnum::GetValueAsString(Wait));
			}
			Wait = ENMStoryWait::None;
			EvaluateTo(SlotEnd(Pos));
		}
	}
	else if (Wait == ENMStoryWait::Count || Wait == ENMStoryWait::CountFixed)
	{
		++Counter;
		Special(-1);
		Fade = Fade > FadeTarget ? FMath::Max(FadeTarget, Fade - FadeSpeed) : FMath::Min(FadeTarget, Fade + FadeSpeed);
		if (bWinner && Wait == ENMStoryWait::Count && (Pressed & (KA | KB | KStart)) && Counter < WaitUpdates)
		{
			bSkipAsked = true;
			Wait = ENMStoryWait::None;
			UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d u%d: skipped"), Scene, Update);
		}
		else if (Wait == ENMStoryWait::Count && (Pressed & (KA | KB | KStart)) && Counter < WaitUpdates)
		{
			Wait = ENMStoryWait::None;
			JumpTo(double(WaitEndTick) - 0.5);
			EvaluateTo(SlotEnd(Pos + 1.0));
		}
		else
		{
			Advance();
		}
	}
	else if (!bHolding)
	{
		Fade = Fade > FadeTarget ? FMath::Max(FadeTarget, Fade - FadeSpeed) : FMath::Min(FadeTarget, Fade + FadeSpeed);
		Advance();
	}
	if (bBoxShown)
	{
		if (BoxCounter < 0x400)
		{
			BoxCounter += 2;
			const int32 Bytes = UNMStoryBoxWidget::TypedBytes(BoxText);
			if (BoxCounter >= Bytes + 8)
			{
				BoxCounter = 0x400;
			}
		}
		else if (BoxCounter >= 0x800)
		{
			BoxCounter += 2;
			if (BoxCounter >= 0x808)
			{
				bBoxShown = bBoxPending = false;
			}
		}
	}
	if (bCardOn)
	{
		CardAlpha = FMath::Min(0xFF, CardAlpha + 0x20);
	}
	MoneyAlpha = bMoneyShown ? FMath::Min(0xFF, MoneyAlpha + 0x20) : 0;
}

void UNMStoryScenePlayer::Advance()
{
	if (!bHolding && !bEnding)
	{
		EvaluateTo(SlotEnd(Pos + 1.0));
	}
}

bool UNMStoryScenePlayer::EvaluateTo(double Upto)
{
	if (!Player)
	{
		return false;
	}
	while (Pos < Upto && !bFinished)
	{
		double Stop = Upto;
		for (const int32 T : ControlTicks)
		{
			if (double(T) > Pos && double(T) <= Upto)
			{
				Stop = double(T) + 0.5;
				break;
			}
		}
		Stop = FMath::Min(Stop, EndTicks - 0.25);
		if (Stop <= Pos)
		{
			return false;
		}
		Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime::FromDecimal(Stop / Ticks), EUpdatePositionMethod::Play));
		Pos = Stop;
		RunOps();
		if (bHolding || bEnding || HandOff)
		{
			return false;
		}
		if (bJumped)
		{
			bJumped = false;
			Upto = SlotEnd(Pos + 0.5);
		}
	}
	return true;
}

void UNMStoryScenePlayer::JumpTo(double Tick)
{
	if (Player)
	{
		Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime::FromDecimal(Tick / Ticks), EUpdatePositionMethod::Jump));
	}
	Pos = Tick;
	bJumped = true;
}

void UNMStoryScenePlayer::SequenceStory(const FNMStoryOp& Op)
{
	Queue.Add(Op);   // Run after the evaluation: a jump or a hold can't be done from inside it.
}

void UNMStoryScenePlayer::RunOps()
{
	TArray<FNMStoryOp> Ops = MoveTemp(Queue);
	Queue.Reset();
	for (const FNMStoryOp& Op : Ops)
	{
		RunOp(Op);
	}
}

// func_8010D29C

void UNMStoryScenePlayer::RunOp(const FNMStoryOp& Op)
{
	const int32* A = Op.Args;
	UNMStorySubsystem* Story = UNMStorySubsystem::Get(GM);
	if (bLog)
	{
		UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d u%d op %d (%d %d %d %d %d %d) %s %s"), Scene, Update, int32(Op.Op), A[0], A[1], A[2], A[3], A[4], A[5],
			*Op.Text.Replace(TEXT("\n"), TEXT("|")), *Op.Mark.ToString());
	}
	switch (Op.Op)
	{
	case ENMStoryOp::Card:
		bCardOn = A[0] != 0;
		if (!bCardOn)
		{
			bOpeningFlash = true;
			CardAlpha = 0;
		}
		break;
	case ENMStoryOp::Flash:
		Flash = 0xFF;
		FlashStep = 1;
		DissolveAlpha = 1.f;
		break;
	case ENMStoryOp::Step:
		bBoxPending = bBoxShown = false;
		bChoiceShown = false;
		ChoicePickT = -1;
		bMoneyShown = false;
		FadeTarget = 0;
		FadeSpeed = 0x10;
		LightValue = 4;
		LastSpecial = -1;
		SpecialCounter = 0;
		Counter = 0;
		Closing = 0;
		bCardOn = false;
		CardAlpha = 0;
		bOpeningFlash = false;
		Wait = ENMStoryWait::None;
		break;
	case ENMStoryOp::Set:
	{
		for (FNMStoryActor& Ac : Actors)
		{
			Ac.bShown = false;
			if (Ac.Body)
			{
				Ac.Body->SetActorHiddenInGame(true);
			}
		}
		SetVenue(A[0], A[1] != 0);
		switch (A[2])
		{
		case 0: FadeSpeed = 0x40; Fade = -0xFF; break;
		case 1: Fade = 0xFF; break;
		case 2: Fade = -0xFF; break;
		case 3: Flash = 0xFF; FlashStep = 1; DissolveAlpha = 1.f; break;
		default: break;
		}
		break;
	}
	case ENMStoryOp::Actor:
	{
		const int32 S = A[0] & 3;
		FNMStoryActor& Ac = Actors[S];
		Ac.bShown = true;
		Ac.X = A[1];
		Ac.Y = A[2];
		Ac.Z = A[3];
		Ac.Facing = A[4] & 0xFFF;
		Ac.WalkState = 0;
		Ac.Points.Reset();
		Ac.Speed = 0;
		Ac.LookHeight = A[7];
		Ac.bLookMatch = A[8] != 0;
		Ac.Frame = 0.f;
		Ac.AnimCode = A[5];
		WaitSlot = S;
		if (Ac.Body)
		{
			// An A_ code as it is (every body is on the shared skeleton); the stance idle is No Mercy's own, or his own game's for another game's wrestler.
			UAnimMontage* M = nullptr;
			if (Ac.AnimCode == -5)
			{
				if (NMStanceSource(Ac.Body->GetRow().Stance).Game == ENMStanceGame::NoMercy)
				{
					M = NMMontages::Load(Ac.Body->IsWomanByStyle() ? FName(TEXT("A_2DDF")) : FName(TEXT("A_2DDE")));
				}
				else
				{
					UAnimMontage* Walk = nullptr, * Pose = nullptr, * Taunt = nullptr;
					float Speed = 0.f;
					int32 Tron = 0, Music = 0;
					bool bVPW2 = false;
					Ac.Body->GetEntranceData(Walk, M, Pose, Taunt, Speed, Tron, Music, bVPW2);
				}
			}
			else
			{
				M = NMMontages::Load(*FString::Printf(TEXT("A_%04X"), Ac.AnimCode & 0xFFFF));
			}
			UE_CLOG(!M, LogNMStoryScene, Error, TEXT("NMSCENE %d: no montage for anim 0x%X (%s): run the scene anims' import (Docs/PRJAKI_Championship.md 8)"), Scene, Ac.AnimCode, *Ac.Row);
			Ac.Anim = M;
			Ac.Frames = M ? FMath::Max(1, FMath::RoundToInt(M->GetPlayLength() * NM::FrameRate) + 1) : 1;
			Ac.Body->PlayEntranceAnim(M, false, 0);
			Ac.Body->SetActorHiddenInGame(false);
			if (Ac.ItemType != A[6])
			{
				if (Ac.Item)
				{
					NMEntranceItems::Release(Ac.Item);
					Ac.Item = nullptr;
				}
				Ac.ItemType = A[6];
				if (Ac.ItemType >= 0)
				{
					FNMEntranceItem Item;
					Item.Weapon.DataTable = LoadObject<UDataTable>(nullptr, NMPaths::WeaponsTable, nullptr, LOAD_NoWarn);
					Item.Weapon.RowName = *FString::Printf(TEXT("W_%02d"), Ac.ItemType);
					Ac.Item = NMEntranceItems::Hold(Ac.Body, Ac.Body->GetBodyMesh(), Item);
				}
			}
		}
		PlaceActor(S);
		break;
	}
	case ENMStoryOp::Walk:
	{
		FNMStoryActor& Ac = Actors[A[0] & 3];
		Ac.Speed = A[1];
		Ac.Points.Reset();
		TArray<FString> Pts;
		Op.Text.ParseIntoArray(Pts, TEXT(";"));
		for (const FString& P : Pts)
		{
			TArray<FString> V;
			P.ParseIntoArray(V, TEXT(","));
			if (V.Num() == 4)
			{
				Ac.Points.Add(FIntVector4(FCString::Atoi(*V[0]), FCString::Atoi(*V[1]), FCString::Atoi(*V[2]), FCString::Atoi(*V[3])));
			}
		}
		Ac.Segment = 1;
		break;
	}
	case ENMStoryOp::Entrance:
		Actors[A[0] & 3].bShown = true;
		StartEntrance(A[0] & 3, A[1] != 0);
		break;
	case ENMStoryOp::Camera:
		StartCamera(A[0], A[1]);
		break;
	case ENMStoryOp::Dialog:
		BoxMode = A[0];
		BoxText = Op.Text;
		BoxCounter = 0;
		bBoxPending = true;
		bBoxShown = false;
		break;
	case ENMStoryOp::Choice:
		ChoiceOptions = FMath::Max(1, A[0]);
		ChoiceText = Op.Text;
		ChoiceCursor = 0;
		ChoicePickT = -1;
		bChoiceShown = true;
		break;
	case ENMStoryOp::Special:
		Special(A[0]);
		break;
	case ENMStoryOp::SkipIf:
		if (!SkipTest(A[0], A[1]))
		{
			if (const int32* At = Labels.Find(Op.Mark))
			{
				JumpTo(double(*At) - 0.5);
			}
			else
			{
				UE_LOG(LogNMStoryScene, Error, TEXT("NMSCENE %d: no mark %s to skip to"), Scene, *Op.Mark.ToString());
			}
		}
		break;
	case ENMStoryOp::Rival:
		if (Story) { Story->SceneSetRival(A[0]); }
		break;
	case ENMStoryOp::Participant:
		if (Story) { Story->SceneSetParticipant(A[0], A[1]); }
		break;
	case ENMStoryOp::Money:
		if (Story) { Story->SceneMoney(A[0]); }
		bMoneyShown = true;
		break;
	case ENMStoryOp::Wait:
		Wait = ENMStoryWait(FMath::Clamp(A[0], 0, int32(ENMStoryWait::None)));
		Counter = 0;
		if (Wait == ENMStoryWait::Count || Wait == ENMStoryWait::CountFixed)
		{
			WaitUpdates = A[1];
			WaitEndTick = A[2];
		}
		else
		{
			StartHold(Wait);
		}
		break;
	case ENMStoryOp::EndStep:
		FadeTarget = A[0];
		FadeSpeed = 0x20;
		if (Fade != FadeTarget)
		{
			Fade = FadeTarget > Fade ? FMath::Min(FadeTarget, Fade + 0x20) : FMath::Max(FadeTarget, Fade - 0x20);
			bHolding = true;
			bEndStep = true;
		}
		break;
	case ENMStoryOp::End:
		bEnding = true;
		bBoxPending = bBoxShown = false;
		UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d END at update %d"), Scene, Update);
		break;
	default:
		break;
	}
}

void UNMStoryScenePlayer::StartHold(ENMStoryWait Kind)
{
	bHolding = true;
	bEndStep = false;
	Closing = 0;
	if (Kind == ENMStoryWait::Walk)
	{
		FNMStoryActor& Ac = Actors[WaitSlot & 3];
		Ac.Segment = FMath::Max(1, Ac.Segment);
	}
}

bool UNMStoryScenePlayer::CheckHold(int32 Pressed, int32 Held)
{
	// Championship can't be skipped: A, B or Start is a press.
	const bool bPress = (Pressed & (KA | KB | KStart)) != 0;
	switch (Wait)
	{
	case ENMStoryWait::Dialog:
		if (Closing < 0)
		{
			--Closing;
			return Closing < -8;
		}
		if (bPress)
		{
			if (BoxCounter >= 0x400 && BoxCounter < 0x800)
			{
				BoxCounter = 0x800;
				Closing = -1;
			}
			else if (BoxCounter < 0x800)
			{
				BoxCounter = 0x400;
				bBoxShown = bBoxPending;
			}
		}
		return false;
	case ENMStoryWait::Choice:
		if (ChoicePickT >= 0)
		{
			--Closing;
			ChoicePickT = FMath::Min(0xC0, ChoicePickT + 0x20);
			if (Closing < -9)
			{
				bChoiceShown = false;
			}
			return Closing <= -13;
		}
		if (Pressed & KUp)
		{
			ChoiceCursor = (ChoiceCursor + ChoiceOptions - 1) % ChoiceOptions;
			NMSfx::Play2D(GM, 0x401 - 0x400 + 126);
		}
		else if (Pressed & KDown)
		{
			ChoiceCursor = (ChoiceCursor + 1) % ChoiceOptions;
			NMSfx::Play2D(GM, 0x401 - 0x400 + 126);
		}
		else if (Pressed & KA)
		{
			if (UNMStorySubsystem* Story = UNMStorySubsystem::Get(GM))
			{
				Story->SetChoice(ChoiceCursor);
			}
			NMSfx::Play2D(GM, 0x402 - 0x400 + 126);
			ChoicePickT = 0;
			Closing = -1;
			UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d: choice %d at update %d"), Scene, ChoiceCursor, Update);
		}
		return false;
	case ENMStoryWait::Anim:
	{
		const FNMStoryActor& Ac = Actors[WaitSlot & 3];
		return bPress || !Ac.Body || Ac.Frame >= float(Ac.Frames);
	}
	case ENMStoryWait::Walk:
	{
		FNMStoryActor& Ac = Actors[WaitSlot & 3];
		if (bPress || Ac.Points.Num() == 0)
		{
			return true;
		}
		if (Ac.WalkState < 2)
		{
			return false;
		}
		++Ac.Segment;
		if (Ac.Segment > Ac.Points.Num())
		{
			return true;
		}
		Ac.WalkState = 1;
		return false;
	}
	case ENMStoryWait::Camera:
		return bPress || (!bCamPending && CamTime >= double(CamLength - 1));
	case ENMStoryWait::Press:
		return bPress;
	case ENMStoryWait::Money:
	{
		UNMStorySubsystem* Story = UNMStorySubsystem::Get(GM);
		return !Story || Story->StepSceneMoney((Pressed & (KA | KB | KStart)) != 0);
	}
	case ENMStoryWait::Entrance:
		return !HandOff;
	default:
		return true;
	}
}

bool UNMStoryScenePlayer::SkipTest(int32 Sub, int32 Operand) const
{
	// SKIP_IF: bit 0 inverts the test; the records are skipped when it holds. Returns true when the next records run.
	const UNMStorySubsystem* Story = UNMStorySubsystem::Get(GM);
	if (!Story)
	{
		return true;
	}
	const FNMStoryBlackboard& BB = Story->GetBlackboard();
	bool bTest = false;
	if (Sub & 8)
	{
		bTest = BB.Choice == (Operand & 0xFFFF);
	}
	else
	{
		const int32 Who = Operand & 0xF000, Id = Operand & 0xFFF;
		if (Who == 0)
		{
			bTest = (BB.Cast(0).Packed() & 0xFFF) == Id;
		}
		else if (Who == 0x1000)
		{
			bTest = (BB.Cast(2).Packed() & 0xFFF) == Id;
		}
		else
		{
			bTest = BB.SceneCast[((Who - 0x2000) >> 12) & 7].Packed() == Id;
		}
	}
	const bool bSkip = (Sub & 1) ? !bTest : bTest;
	if (bLog)
	{
		UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d: skip_if 0x%X 0x%X: test %d -> %s"), Scene, Sub, Operand, bTest, bSkip ? TEXT("skip") : TEXT("run"));
	}
	return !bSkip;
}

void UNMStoryScenePlayer::Special(int32 Sub)
{
	if (Sub < 0)
	{
		switch (LastSpecial)
		{
		case 3:
			if (UNMCrowd* C = CrowdOf())
			{
				C->OnCrowdCode(0x4F);
			}
			break;
		case 5:
			if (++SpecialCounter == 230)
			{
				const int32 Fired = RingFx.Fire(GM->GetWorld(), 0);
				LastSpecial = -1;
				UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d u%d: preset set 0 fires %d effects"), Scene, Update, Fired);
			}
			return;
		case 6:
			if ((++SpecialCounter & 3) == 0 && (Random.Next() & 3) == 0)
			{
				const int32 A = int32(Random.Next() % 32), B = int32(Random.Next() % 32);
				RingFx.Fire(GM->GetWorld(), A);
				RingFx.Fire(GM->GetWorld(), B);
				if (bLog)
				{
					UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d u%d: flashes %d and %d"), Scene, Update, A, B);
				}
			}
			return;
		case 9:
			if (++SpecialCounter == 40)
			{
				MusicId = 0x3E;
				MusicCue = 0;
			}
			return;
		default:
			break;
		}
		++SpecialCounter;
		return;
	}
	LastSpecial = Sub;
	SpecialCounter = 0;
	switch (Sub)
	{
	case 0: Fade = 0xFF; FadeSpeed = 0x30; NMSfx::Play2D(GM, 0x15); break;
	case 1: NMSfx::Play2D(GM, 0x4A); break;
	case 2: NMSfx::Play2D(GM, 0x49); break;
	case 5: LoadPreset(3); break;
	case 6: LoadPreset(0); LightValue = 8; break;
	case 7: MusicId = 7; MusicCue = 0; break;
	case 8: case 9: MusicId = 0; break;
	case 10: LoadPreset(5); break;
	default: break;
	}
}

void UNMStoryScenePlayer::LoadPreset(int32 Preset)
{
	if (!Presets)
	{
		Presets = UNMRingFxPresets::Get();
	}
	if (!Presets || !Presets->Presets.IsValidIndex(Preset) || Venue != -3)
	{
		UE_LOG(LogNMStoryScene, Error, TEXT("NMSCENE %d: no particle preset %d (DA_RingFxPresets: Scripts/prjaki_ring_fx.py) or not on the ring's set (%d)"), Scene,
			Preset, Venue);
		return;
	}
	const FNMRingFxPreset& P = Presets->Presets[Preset];
	RingFx.Load(&P.List, &P.Emitters, SetFrame);
	if (!TintMat && Camera)
	{
		if (UMaterialInterface* TintParent = LoadObject<UMaterialInterface>(nullptr, NMPaths::StageTintMaterial, nullptr, LOAD_NoWarn))
		{
			TintMat = UMaterialInstanceDynamic::Create(TintParent, this);
			Camera->GetCameraComponent()->PostProcessSettings.AddBlendable(TintMat, 1.f);
		}
	}
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d u%d: particle preset %d (%d emitters)"), Scene, Update, Preset, P.Emitters.Num());
}

void UNMStoryScenePlayer::StepEffects()
{
	for (int32 I = 0; I < 3; ++I)
	{
		Tint[I] = Tint[I] < 0x7F ? FMath::Min(Tint[I] + LightValue, 0x7F) : FMath::Max(Tint[I] - LightValue, 0x7F);
	}
	if (RingFx.IsLoaded())
	{
		const int32 Sound = RingFx.Step(Tint);
		if (Sound >= 0)
		{
			NMSfx::Play2D(GM, Sound, 1.f, 0);
		}
	}
	if (TintMat)
	{
		TintMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Tint[0] / 255.f, Tint[1] / 255.f, Tint[2] / 255.f, 1.f));
	}
}

UNMCrowd* UNMStoryScenePlayer::CrowdOf()
{
	if (!Crowd)
	{
		const UNMArenaData* ArenaData = ANMWorldSettings::ArenaOf(GM);
		UClass* Class = ArenaData && ArenaData->CrowdSound ? ArenaData->CrowdSound.Get() : UNMCrowd::StaticClass();
		Crowd = NewObject<UNMCrowd>(this, Class);
		Crowd->Setup(GM->GetWorld(), TArray<ANMWrestler*>(), GM->GetEngineConfigForScenes());
	}
	return Crowd;
}

FTransform UNMStoryScenePlayer::FrameOfVenue(int32 InVenue) const
{
	if (InVenue == -2)
	{
		for (TActorIterator<AActor> It(GM->GetWorld()); It; ++It)
		{
			if (It->ActorHasTag(TEXT("NMEntranceOrigin")))
			{
				return FTransform(It->GetActorLocation());
			}
		}
	}
	if (InVenue >= 10)
	{
		if (const UNMBackstageMatch* B = GM->GetBackstage())
		{
			if (const ANMBackstageArea* Area = B->GetArea(InVenue))
			{
				return Area->GetFrame().Transform();
			}
		}
	}
	const TArray<TObjectPtr<ANMRingActor>>& Rings = GM->GetRingsForScenes();
	return Rings.Num() > 0 && Rings[0] ? Rings[0]->GetRingFrame().Transform() : FTransform::Identity;
}

void UNMStoryScenePlayer::SetVenue(int32 InVenue, bool bInCage)
{
	const bool bChanged = InVenue != Venue || bInCage != bCage;
	Venue = InVenue;
	bCage = bInCage;
	SetFrame = FrameOfVenue(InVenue);
	if (CamActor)
	{
		if (UDefaultLevelSequenceInstanceData* Data = Cast<UDefaultLevelSequenceInstanceData>(CamActor->DefaultInstanceData))
		{
			Data->TransformOrigin = SetFrame;   // NM's eye is in the set's units: a camera running on through a SET sees the new set from there.
		}
	}
	for (TActorIterator<AActor> It(GM->GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("NMEntranceSet")))
		{
			It->SetActorHiddenInGame(InVenue != -2);
		}
	}
	if (Events)
	{
		Events->ShowArea(InVenue >= 20 ? InVenue : Arena);
		Events->StandCage(InVenue == -3 && bInCage);
	}
	if (Crowd && InVenue != -1)
	{
		// The crowd's location, which a reaction's level reads; the ambience isn't re-volumed in a scene.
		Crowd->Location = InVenue >= 10 ? InVenue : InVenue == -2 ? Arena + 10 : Arena;
	}
	bCover = true;
	CoverUpdates = InVenue == -1 ? 0 : (bChanged ? 1 : 0);
	if (!bChanged && InVenue != -1)
	{
		bCover = false;
	}
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d: set %d%s at update %d"), Scene, InVenue, bInCage ? TEXT(" (cage)") : TEXT(""), Update);
}

void UNMStoryScenePlayer::PlaceActor(int32 Slot)
{
	FNMStoryActor& Ac = Actors[Slot];
	if (!Ac.Body)
	{
		return;
	}
	// NM's place and facing in the set's frame: drawn x = -x, drawn y = z, yaw = 90 + the facing.
	const FVector Local(-Ac.X, Ac.Z, Ac.Y);
	const FVector World = SetFrame.TransformPosition(Local);
	const float Yaw = SetFrame.Rotator().Yaw + 90.f + float(Ac.Facing) * 360.f / 4096.f;
	Ac.Body->SetActorLocationAndRotation(World, FRotator(0.f, Yaw, 0.f));
	Ac.Body->SetActorHiddenInGame(!Ac.bShown);
}

void UNMStoryScenePlayer::StepWalk(FNMStoryActor& A)
{
	// The facing turns 0x40 an update toward the target; the move is along the average of the heading and the new facing,
	// at most Speed. There, the facing turns 0x80 an update to the point's own.
	if (A.WalkState != 1 || A.Speed <= 0 || !A.Points.IsValidIndex(A.Segment - 1))
	{
		return;
	}
	const FIntVector4& T = A.Points[A.Segment - 1];
	const int32 Dx = int32(T.X) - int32(A.X), Dz = int32(T.Z) - int32(A.Z);
	const int32 Heading = HeadingOf(Dx, Dz);
	A.Facing = TurnToward(A.Facing, Heading < 0 ? A.Facing : Heading, 0x40);
	const int32 Dist = int32(FMath::Sqrt(double(Dx) * Dx + double(Dz) * Dz));
	const bool bThere = Dist < A.Speed;
	const int32 StepLen = FMath::Min(Dist, A.Speed);
	const int32 Move = (Heading + A.Facing) / 2;
	const double R = double(Move) * 2.0 * PI / 4096.0;
	A.X += StepLen * FMath::Sin(R);
	A.Z += StepLen * FMath::Cos(R);
	A.Y = T.Y;
	if (bThere)
	{
		A.Facing = TurnToward(A.Facing, T.W & 0xFFF, 0x80);
		if (A.Facing == (T.W & 0xFFF))
		{
			A.WalkState = 2;
		}
	}
}

void UNMStoryScenePlayer::StepActors()
{
	for (int32 S = 0; S < 4; ++S)
	{
		FNMStoryActor& A = Actors[S];
		A.PrevX = A.X;
		A.PrevZ = A.Z;
		A.PrevFacing = A.Facing;
		if (A.WalkState == 0 && A.bShown)
		{
			A.WalkState = A.Points.Num() > 0 ? 1 : 3;
		}
		else
		{
			StepWalk(A);
		}
		A.Frame += 1.f;
		if (A.Frame > float(A.Frames))
		{
			A.Frame = 0.f;
		}
		if (A.Body && A.bShown)
		{
			const int32 Upto = FMath::FloorToInt(A.Frame);
			A.Body->StepEntranceEvents(A.Anim, Upto - 1, Upto, false);
		}
	}
}

void UNMStoryScenePlayer::PresentActors(float Alpha, float DeltaSeconds)
{
	for (int32 S = 0; S < 4; ++S)
	{
		FNMStoryActor& A = Actors[S];
		if (!A.Body || !A.bShown)
		{
			continue;
		}
		const double X = FMath::Lerp(A.PrevX, A.X, double(Alpha)), Z = FMath::Lerp(A.PrevZ, A.Z, double(Alpha));
		int32 DF = (A.Facing - A.PrevFacing) & 0xFFF;
		DF = DF >= 0x800 ? DF - 0x1000 : DF;
		const float Facing = float(A.PrevFacing) + float(DF) * Alpha;
		const FVector World = SetFrame.TransformPosition(FVector(-X, Z, A.Y));
		A.Body->SetActorLocationAndRotation(World, FRotator(0.f, SetFrame.Rotator().Yaw + 90.f + Facing * 360.f / 4096.f, 0.f));
		const float Last = float(A.Frames) - 1.f;
		const float Shown = FMath::Min(A.Frame + Alpha, Last);
		A.Body->PresentEntranceAnim(Shown / NM::FrameRate, 0.f, DeltaSeconds);
	}
}

void UNMStoryScenePlayer::StartCamera(int32 InCamera, int32 LookMask)
{
	// A CAMERA command stops the curve; the next update starts the new one and advances it twice, so the first frame shown is its time 2.
	CamId = InCamera;
	CamLook = LookMask;
	CamK = 0;
	bCamPending = true;
	if (Camera)
	{
		Camera->LookMask = LookMask;
	}
}

void UNMStoryScenePlayer::StepCamera()
{
	if (bCamPending)
	{
		bCamPending = false;
		if (CamPlayer)
		{
			CamPlayer->Stop();
		}
		if (CamActor)
		{
			CamActor->Destroy();
		}
		CamPlayer = nullptr;
		CamActor = nullptr;
		const FString Name = FString::Printf(TEXT("LS_StoryCam_%02X"), CamId);
		CamSequence = LoadObject<ULevelSequence>(nullptr, *NMPaths::Object(NMPaths::StorySceneCameras, *Name), nullptr, LOAD_NoWarn);
		if (!CamSequence)
		{
			UE_LOG(LogNMStoryScene, Error, TEXT("NMSCENE %d: no camera %s (Scripts/prjaki_story_scenes.py)"), Scene, *Name);
			return;
		}
		FMovieSceneSequencePlaybackSettings Settings;
		Settings.bDisableCameraCuts = true;
		Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceKeepState;
		ALevelSequenceActor* Actor = nullptr;
		CamPlayer = ULevelSequencePlayer::CreateLevelSequencePlayer(GM, CamSequence, Settings, Actor);
		CamActor = Actor;
		if (!CamPlayer || !CamActor)
		{
			return;
		}
		CamActor->bOverrideInstanceData = true;
		if (UDefaultLevelSequenceInstanceData* Data = Cast<UDefaultLevelSequenceInstanceData>(CamActor->DefaultInstanceData))
		{
			Data->TransformOrigin = SetFrame;
		}
		UMovieScene* MS = CamSequence->GetMovieScene();
		for (int32 I = 0; I < MS->GetSpawnableCount(); ++I)
		{
			if (MS->GetSpawnable(I).GetName() == TEXT("Camera"))
			{
				CamActor->SetBinding(UE::MovieScene::FFixedObjectBindingID(MS->GetSpawnable(I).GetGuid(), MovieSceneSequenceID::Root), { Camera.Get() });
			}
		}
		for (int32 I = 0; I < MS->GetPossessableCount(); ++I)
		{
			if (MS->GetPossessable(I).GetName() == TEXT("Camera"))
			{
				CamActor->SetBinding(UE::MovieScene::FFixedObjectBindingID(MS->GetPossessable(I).GetGuid(), MovieSceneSequenceID::Root), { Camera.Get() });
			}
		}
		const double TicksPerFrame = MS->GetTickResolution().AsDecimal() / MS->GetDisplayRate().AsDecimal();
		CamLength = FMath::Max(1, FMath::RoundToInt(double(UE::MovieScene::DiscreteExclusiveUpper(MS->GetPlaybackRange()).Value) / TicksPerFrame));
		CamTime = FMath::Min(2.0, double(CamLength - 1));
		CamPlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime::FromDecimal(CamTime), EUpdatePositionMethod::Jump));
		if (bLog)
		{
			UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d u%d camera 0x%02X (%d updates) look 0x%X"), Scene, Update, CamId, CamLength, CamLook);
		}
	}
	else if (CamPlayer)
	{
		CamTime = FMath::Min(CamTime + 1.0, double(CamLength - 1));
	}
	if (CamLook != 0)
	{
		CamK = FMath::Min(256, CamK + 1);
	}
}

void UNMStoryScenePlayer::PresentCamera()
{
	if (!Camera)
	{
		return;
	}
	if (CamPlayer)
	{
		CamPlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime::FromDecimal(FMath::Min(CamTime, double(CamLength) - 0.001)), EUpdatePositionMethod::Jump));
	}
	UCameraComponent* C = Camera->GetCameraComponent();
	const FVector EyeW = Camera->GetActorLocation();
	const FQuat Keyed = Camera->GetActorQuat();
	FQuat Rot = Keyed;
	if (CamLook != 0 && CamK > 0)
	{
		FVector Sum = FVector::ZeroVector;
		int32 N = 0;
		for (int32 S = 0; S < 4; ++S)
		{
			if (CamLook & (1 << S))
			{
				const FNMStoryActor& A = Actors[S];
				Sum += FVector(-A.X, A.Y + (A.bLookMatch ? 50.0 : 140.0) + A.LookHeight, A.Z);
				++N;
			}
		}
		if (N > 0)
		{
			FVector TargetD = Sum / double(N);
			TargetD.Y = FMath::Max(0.0, TargetD.Y);
			const FVector EyeL = SetFrame.InverseTransformPosition(EyeW);
			const FVector FwdL = SetFrame.InverseTransformVectorNoScale(Keyed.GetForwardVector());
			const FVector EyeD(EyeL.X, EyeL.Z, EyeL.Y), FwdD(FwdL.X, FwdL.Z, FwdL.Y);
			const FVector LookD = ANMEntranceCamera::StoryLookPoint(EyeD, FwdD, TargetD, CamK);
			const FVector LookW = SetFrame.TransformPosition(FVector(LookD.X, LookD.Z, LookD.Y));
			Rot = FRotationMatrix::MakeFromXZ(LookW - EyeW, Keyed.GetUpVector()).ToQuat();
		}
	}
	C->SetWorldLocation(EyeW);
	C->SetWorldRotation(Rot);
	const float Fov = Camera->VerticalFov > 0.f ? Camera->VerticalFov : 33.f;
	float Aspect = 16.f / 9.f;
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size;
		GEngine->GameViewport->GetViewportSize(Size);
		Aspect = Size.Y > 0.f ? float(Size.X / Size.Y) : Aspect;
	}
	C->SetFieldOfView(FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f)) * Aspect)));
}

void UNMStoryScenePlayer::StartEntrance(int32 Slot, bool bPair)
{
	// func_8010CFA8: the scene goes on at its next step when the entrance is over.
	ANMWrestler* W0 = Actors[Slot].Body;
	ANMWrestler* W1 = bPair ? Actors[(Slot + 1) & 3].Body.Get() : nullptr;
	if (!W0 || (bPair && !W1))
	{
		UE_LOG(LogNMStoryScene, Warning, TEXT("NMSCENE %d: the entrance of cast slot %d%s has no body: left out"), Scene, Slot, bPair ? TEXT(" and the next") : TEXT(""));
		return;
	}
	FNMMatchCard Card = FNMMatchCard::Build(GM, { W0 });
	if (Card.Entrants.Num() > 0)
	{
		Card.Entrants[0].Row = Actors[Slot].Row;   // The scene's bodies are not the match's, so the card can't find their rows by itself.
		Card.Entrants[0].Costume = Actors[Slot].Costume;
	}
	TArray<int32> Belts = { Actors[Slot].BeltId };
	if (W1)
	{
		FNMCardEntrant Second;
		Second.Role = ENMCardRole::Second;
		Second.Body = W1;
		Second.Row = Actors[(Slot + 1) & 3].Row;
		Second.Costume = Actors[(Slot + 1) & 3].Costume;
		Second.Slot = 0;
		Card.Entrants.Add(Second);
		Belts.Add(Actors[(Slot + 1) & 3].BeltId);
	}
	for (int32 S = 0; S < 4; ++S)
	{
		if (Actors[S].Belt)
		{
			Actors[S].Belt->SetVisibility(false);
		}
	}
	HandOff = NewObject<UNMEntrance>(GM);
	HandOff->StartStory(GM, Card, bPair, Belts);
	if (!HandOff->IsActive())
	{
		UE_LOG(LogNMStoryScene, Error, TEXT("NMSCENE %d: the entrance hand-off did not start"), Scene);
		HandOff = nullptr;
		return;
	}
	if (Widget)
	{
		Widget->SetVisibility(ESlateVisibility::Hidden);
	}
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d: entrance of slot %d%s at update %d"), Scene, Slot, bPair ? TEXT(" (pair)") : TEXT(""), Update);
}

void UNMStoryScenePlayer::EndEntrance()
{
	MusicId = HandOff ? HandOff->GetPlayedTheme() : MusicId;
	MusicCue = HandOff ? HandOff->GetPlayedCue() : MusicCue;
	HandOff = nullptr;
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(GM, 0))
	{
		PC->SetViewTarget(Camera);
	}
	if (Widget)
	{
		Widget->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	Fade = 0xFF;
	for (int32 S = 0; S < 4; ++S)
	{
		if (Actors[S].Belt)
		{
			Actors[S].Belt->SetVisibility(true);
		}
		PlaceActor(S);
	}
	SetVenue(Venue, bCage);
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d: entrance over at update %d"), Scene, Update);
	bHolding = false;
	Wait = ENMStoryWait::None;
	EvaluateTo(SlotEnd(Pos));
}

int32 UNMStoryScenePlayer::GetMoney() const
{
	const UNMStorySubsystem* Story = UNMStorySubsystem::Get(GM);
	return Story ? Story->GetBlackboard().Record.Earnings : 0;
}

bool UNMStoryScenePlayer::CastOf(int32 Slot, int32& OutId, int32& OutCostume) const
{
	const UNMStorySubsystem* Story = UNMStorySubsystem::Get(GM);
	const FNMStoryCast C = bWinner ? ((Slot & 7) < 4 ? WinnerCast[Slot & 3] : FNMStoryCast()) : Story ? Story->GetSceneCast(Slot & 7) : FNMStoryCast();
	OutId = C.Id & 0xFFF;
	OutCostume = C.Costume & 3;
	return !C.IsEmpty();
}

bool UNMStoryScenePlayer::MatchWrestlerOf(int32 N, int32& OutId, int32& OutCostume) const
{
	const UNMStorySubsystem* Story = UNMStorySubsystem::Get(GM);
	if (!Story)
	{
		return false;
	}
	const FNMStoryMatchSlot& S = Story->GetBlackboard().Slots[N & 3];
	OutId = S.Id & 0xFFF;
	OutCostume = S.Type & 3;
	return S.Id > 0;
}

FString UNMStoryScenePlayer::ShortNameOf(int32 Id, int32 Costume) const
{
	const FString Row = NMStoryRoster::RowOfId(Id);
	const UNMRosterData* Table = GM ? GM->Roster.LoadSynchronous() : nullptr;
	const UNMWrestlerData* W = Table && !Row.IsEmpty() ? Table->FindWrestler(Row) : nullptr;
	if (!W)
	{
		return FString();
	}
	const TArray<FNMCostumeStats>& Cs = W->Attributes.Costumes;
	if (Cs.IsValidIndex(Costume) && !Cs[Costume].ShortName.IsEmpty())
	{
		return Cs[Costume].ShortName;
	}
	return W->Attributes.ShortName;
}

UTexture2D* UNMStoryScenePlayer::ShortNamePlateOf(int32 Id, int32 Costume, int32 Plate) const
{
	const FString Row = NMStoryRoster::RowOfId(Id);
	const UNMRosterData* Table = GM ? GM->Roster.LoadSynchronous() : nullptr;
	const UNMWrestlerData* W = Table && !Row.IsEmpty() ? Table->FindWrestler(Row) : nullptr;
	const TArray<FNMCostumeStats>* Cs = W ? &W->Attributes.Costumes : nullptr;
	if (!Cs || !Cs->IsValidIndex(Costume))
	{
		return nullptr;
	}
	const FNMCostumeStats& Co = (*Cs)[Costume];
	return (Plate == 1 ? Co.StoryBubbleNamePlate : Plate == 2 ? Co.StoryBigNamePlate : Co.StoryShortNamePlate).LoadSynchronous();
}

void UNMStoryScenePlayer::Finish()
{
	bFinished = true;
	if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(GM))
	{
		Music->Step(0, 0, 0);
	}
	if (Crowd)
	{
		Crowd->StopAll();
	}
	RingFx.Stop();
	UE_LOG(LogNMStoryScene, Log, TEXT("NMSCENE %d over at update %d"), Scene, Update);
	if (UNMStorySceneDirector* Director = UNMStorySceneDirector::Get(GM))
	{
		if (bWinner)
		{
			Director->WinnerSceneFinished(Scene);
		}
		else
		{
			Director->SceneFinished(Scene);
		}
	}
}
