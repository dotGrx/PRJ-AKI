
#include "Scenes/NMStoryCredits.h"

#include "Arena/NMRingActor.h"
#include "Audio/NMMusic.h"
#include "Audio/NMSfx.h"
#include "Backstage/NMBackstage.h"
#include "Backstage/NMBackstageMatch.h"
#include "Bindings/MovieSceneSpawnableBinding.h"
#include "Camera/CameraComponent.h"
#include "Core/NMData.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Match/NMMatchPlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "MovieScene.h"
#include "MovieSceneBindingReferences.h"
#include "MovieSceneTimeHelpers.h"
#include "Rendering/DrawElements.h"
#include "Scenes/NMStorySceneDirector.h"
#include "Scenes/NMStoryScenePlayer.h"
#include "Story/NMStoryEngine.h"
#include "Wrestler/NMAnimInstance.h"
#include "Wrestler/NMWrestler.h"
#include "Core/NMPaths.h"

namespace
{
	const TCHAR* CreditsPath = NMPaths::StoryCredits;
	constexpr int32 KA = int32(ENMButton::A), KStart = int32(ENMButton::Start);
}

ANMStoryCreditsState::ANMStoryCreditsState()
{
	PrimaryActorTick.bCanEverTick = false;
	SetActorHiddenInGame(true);
}

void UNMStoryCredits::Start(ANMMatchGameMode* InGM)
{
	GM = InGM;
	bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
	UWorld* World = GM->GetWorld();
	FString PadScript;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMCreditsPad1="), PadScript, false))   // Its own switch, since a run may also play a scene with -NMScenePad1.
	{
		Script = ANMMatchGameMode::ParseScript(PadScript);
	}
	FString CmdList;   // -NMSceneCmds="<update>:<console command>;..." ('~' a space)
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
	State = World->SpawnActor<ANMStoryCreditsState>(ANMStoryCreditsState::StaticClass(), FTransform::Identity, Params);
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(GM, 0))
	{
		PC->SetViewTarget(Camera);
		Widget = CreateWidget<UNMStoryCreditsWidget>(PC, UNMStoryCreditsWidget::StaticClass());
		if (Widget)
		{
			Widget->SetCredits(this);
			Widget->AddToViewport(50);
		}
	}
	SetVenue(-1);
	Sequence = LoadObject<ULevelSequence>(nullptr, CreditsPath, nullptr, LOAD_NoWarn);
	if (!Sequence)
	{
		UE_LOG(LogNMStoryScene, Error, TEXT("NMCREDITS no %s (PRJAKI_ONLY=titlewin: Scripts/prjaki_story_credits.py)"), CreditsPath);
		Finish();
		return;
	}
	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bDisableCameraCuts = true;
	Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceKeepState;
	ALevelSequenceActor* Actor = nullptr;
	Player = ULevelSequencePlayer::CreateLevelSequencePlayer(GM, Sequence, Settings, Actor);
	SeqActor = Actor;
	UMovieScene* MS = Sequence->GetMovieScene();
	const auto Bind = [this, MS](const FGuid& Guid, const FString& Name)
	{
		if (!SeqActor)
		{
			return;
		}
		if (Name == TEXT("Events"))
		{
			SeqActor->SetBinding(UE::MovieScene::FFixedObjectBindingID(Guid, MovieSceneSequenceID::Root), { Events.Get() });
		}
		else if (Name == TEXT("Credits"))
		{
			SeqActor->SetBinding(UE::MovieScene::FFixedObjectBindingID(Guid, MovieSceneSequenceID::Root), { State.Get() });
			const FMovieSceneSpawnable* Sp = MS->FindSpawnable(Guid);
			const ANMStoryCreditsState* Tmpl = Sp ? Cast<ANMStoryCreditsState>(Sp->GetObjectTemplate()) : nullptr;
			if (!Tmpl)
			{
				FMovieSceneBindingReferences* Refs = const_cast<FMovieSceneBindingReferences*>(Sequence->GetBindingReferences());
				UMovieSceneSpawnableBindingBase* Spawnable = Refs ? Cast<UMovieSceneSpawnableBindingBase>(Refs->GetCustomBinding(Guid, 0)) : nullptr;
				Tmpl = Spawnable ? Cast<ANMStoryCreditsState>(Spawnable->GetObjectTemplate()) : nullptr;
			}
			Data = Tmpl ? Tmpl->Data : nullptr;
		}
	};
	for (int32 I = 0; I < MS->GetSpawnableCount(); ++I)
	{
		Bind(MS->GetSpawnable(I).GetGuid(), MS->GetSpawnable(I).GetName());
	}
	for (int32 I = 0; I < MS->GetPossessableCount(); ++I)
	{
		Bind(MS->GetPossessable(I).GetGuid(), MS->GetPossessable(I).GetName());
	}
	UE_CLOG(!Data, LogNMStoryScene, Error, TEXT("NMCREDITS LS_StoryCredits: no DA_StoryCredits on its Credits binding (Scripts/prjaki_story_credits.py)"));
	const FFrameRate TickRate = MS->GetTickResolution(), Display = MS->GetDisplayRate();
	Length = FMath::RoundToInt(double(UE::MovieScene::DiscreteExclusiveUpper(MS->GetPlaybackRange()).Value) / (TickRate.AsDecimal() / Display.AsDecimal()));
	Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime::FromDecimal(-0.5), EUpdatePositionMethod::Jump));
	UE_LOG(LogNMStoryScene, Log, TEXT("NMCREDITS start: %d updates, %d rows"), Length, Data ? Data->Rows.Num() : 0);
}

void UNMStoryCredits::Tick(float DeltaSeconds)
{
	if (bFinished || !GM)
	{
		return;
	}
	Accumulator += FMath::Min(DeltaSeconds, 0.25f);
	while (Accumulator >= NM::FrameTime && !bFinished)
	{
		Accumulator -= NM::FrameTime;
		Step();
	}
	if (!bFinished)
	{
		Present(FMath::Min(1.f, float(Accumulator / NM::FrameTime)), DeltaSeconds);
	}
}

void UNMStoryCredits::Step()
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
	if (ScriptStep < Script.Num())
	{
		Held = Script[ScriptStep].Held;
		if (++ScriptFrame >= Script[ScriptStep].Frames)
		{
			ScriptFrame = 0;
			++ScriptStep;
		}
	}
	else if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(GM, 0)))
	{
		Held = PC->ConsumePad().Held;
	}
	const int32 Pressed = Held & ~PrevHeld;
	PrevHeld = Held;
	// After the program's update: the step that placed him this update has its own place.
	if (bActorShown)
	{
		PrevX = ActorX;
		PrevZ = ActorZ;
		const double R = double(ActorFacing) * 2.0 * PI / 4096.0;
		ActorX += ActorMove * FMath::Sin(R);
		ActorZ += ActorMove * FMath::Cos(R);
		ActorFrame += 1.f;
		if (ActorFrame >= float(ActorFrames))
		{
			ActorFrame = ActorMove != 0 ? ActorFrame - float(ActorFrames) : float(ActorFrames - 1);
		}
	}
	if (Player)
	{
		Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime::FromDecimal(double(Update)), EUpdatePositionMethod::Play));
	}
	TArray<FNMStoryOp> Ops = MoveTemp(Queue);
	Queue.Reset();
	for (const FNMStoryOp& Op : Ops)
	{
		switch (Op.Op)
		{
		case ENMStoryOp::Set: SetVenue(Op.Args[0]); break;
		case ENMStoryOp::Camera: StartCamera(Op.Args[0]); break;
		case ENMStoryOp::CreditsMusic: MusicId = Op.Args[0]; MusicFade = Op.Args[1]; break;
		case ENMStoryOp::CreditsCast: CastActor(Op.Args[0], Op.Args[1]); break;
		case ENMStoryOp::CreditsStep: StepActor(Op.Args[0], Op); break;
		case ENMStoryOp::End:
			UE_LOG(LogNMStoryScene, Log, TEXT("NMCREDITS the last record's end at update %d"), Update);
			Finish();
			return;
		default:
			break;
		}
		if (bLog)
		{
			UE_LOG(LogNMStoryScene, Log, TEXT("NMCREDITS u%d op %d (%d %d %d %d %d %d %d)"), Update, int32(Op.Op), Op.Args[0], Op.Args[1], Op.Args[2], Op.Args[3],
				Op.Args[4], Op.Args[5], Op.Args[6]);
		}
	}
	if (CamPlayer && !bFirstCamUpdate)
	{
		CamTime = FMath::Min(CamTime + 1.0, double(CamLength - 1));
	}
	bFirstCamUpdate = false;
	if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(GM))
	{
		Music->Step(MusicId, FMath::Max(2, MusicFade), 1);
	}
	// A or Start skips once allowed; B does nothing.
	const int32 Keyed = State ? FMath::RoundToInt(State->Fade) : 0;
	if (!bSkipping && State && State->Skippable >= 0.5f && (Pressed & (KA | KStart)))
	{
		bSkipping = true;
		SkipFade = Keyed;
		UE_LOG(LogNMStoryScene, Log, TEXT("NMCREDITS skipped at update %d (fade %d)"), Update, SkipFade);
	}
	else if (bSkipping)
	{
		if (FMath::Abs(SkipFade) >= 0xFF)
		{
			if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(GM))
			{
				Music->Step(0, 2, 1);
			}
			UE_LOG(LogNMStoryScene, Log, TEXT("NMCREDITS out after the skip at update %d"), Update);
			Finish();
			return;
		}
		SkipFade = SkipFade >= 0 ? FMath::Min(0xFF, SkipFade + 0x10) : FMath::Max(-0xFF, SkipFade - 0x10);
	}
	if (bLog && Update % 30 == 0 && State)
	{
		const FVector Eye = Camera ? Camera->GetCameraComponent()->GetComponentLocation() : FVector::ZeroVector;
		const APlayerController* ViewPC = UGameplayStatics::GetPlayerController(GM, 0);
		UE_LOG(LogNMStoryScene, Log, TEXT("NMCREDITSF %d fade %d panel %.0f roll %.0f line %.0f cover %.0f skip %.0f set %d cam 0x%X %.0f eye (%.0f %.0f %.0f) view %s actor %d (%.0f %.0f %.0f)"), Update,
			GetFade(), State->Panel, State->Roll, State->LineX, State->Cover, State->Skippable, Venue, CamId, CamTime, Eye.X, Eye.Y, Eye.Z,
			ViewPC ? *GetNameSafe(ViewPC->GetViewTarget()) : TEXT("-"), bActorShown ? 1 : 0, ActorX, ActorY, ActorZ);
	}
}

int32 UNMStoryCredits::GetFade() const
{
	return bSkipping ? SkipFade : State ? FMath::Clamp(FMath::RoundToInt(State->Fade), -0xFF, 0xFF) : 0;
}

void UNMStoryCredits::SequenceStory(const FNMStoryOp& Op)
{
	Queue.Add(Op);
}

void UNMStoryCredits::SequenceSfx(int32 Id)
{
	// The menus' sound table: 0x400 + n is sfx 126 + n.
	NMSfx::Play2D(GM, Id >= 0x400 ? Id - 0x400 + 126 : Id);
	UE_LOG(LogNMStoryScene, Log, TEXT("NMCREDITS sound 0x%X at update %d"), Id, Update);
}

FTransform UNMStoryCredits::FrameOfVenue(int32 InVenue) const
{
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

void UNMStoryCredits::SetVenue(int32 InVenue)
{
	Venue = InVenue;
	SetFrame = FrameOfVenue(InVenue);
	if (CamActor)
	{
		if (UDefaultLevelSequenceInstanceData* D = Cast<UDefaultLevelSequenceInstanceData>(CamActor->DefaultInstanceData))
		{
			D->TransformOrigin = SetFrame;
		}
	}
	if (Events && InVenue >= 20)
	{
		Events->ShowArea(InVenue);
	}
	if (Body)
	{
		Body->SetActorHiddenInGame(InVenue < 0 || !bActorShown);
	}
	UE_LOG(LogNMStoryScene, Log, TEXT("NMCREDITS set %d at update %d"), InVenue, Update);
}

void UNMStoryCredits::StartCamera(int32 Id)
{
	CamId = Id;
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
	const FString Name = FString::Printf(TEXT("LS_StoryCam_%02X"), Id);
	ULevelSequence* Seq = LoadObject<ULevelSequence>(nullptr, *NMPaths::Object(NMPaths::StorySceneCameras, *Name), nullptr, LOAD_NoWarn);
	if (!Seq)
	{
		UE_LOG(LogNMStoryScene, Error, TEXT("NMCREDITS no camera %s (Scripts/prjaki_story_credits.py)"), *Name);
		return;
	}
	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bDisableCameraCuts = true;
	Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceKeepState;
	ALevelSequenceActor* Actor = nullptr;
	CamPlayer = ULevelSequencePlayer::CreateLevelSequencePlayer(GM, Seq, Settings, Actor);
	CamActor = Actor;
	if (!CamPlayer || !CamActor)
	{
		return;
	}
	CamActor->bOverrideInstanceData = true;
	if (UDefaultLevelSequenceInstanceData* D = Cast<UDefaultLevelSequenceInstanceData>(CamActor->DefaultInstanceData))
	{
		D->TransformOrigin = SetFrame;
	}
	UMovieScene* MS = Seq->GetMovieScene();
	for (int32 I = 0; I < MS->GetSpawnableCount(); ++I)
	{
		if (MS->GetSpawnable(I).GetName() == TEXT("Camera"))
		{
			CamActor->SetBinding(UE::MovieScene::FFixedObjectBindingID(MS->GetSpawnable(I).GetGuid(), MovieSceneSequenceID::Root), { Camera.Get() });
		}
	}
	for (int32 I = 0; I < MS->GetPossessableCount(); ++I)
	{
		// A custom binding is listed with the possessables.
		if (MS->GetPossessable(I).GetName() == TEXT("Camera"))
		{
			CamActor->SetBinding(UE::MovieScene::FFixedObjectBindingID(MS->GetPossessable(I).GetGuid(), MovieSceneSequenceID::Root), { Camera.Get() });
		}
	}
	const double TicksPerFrame = MS->GetTickResolution().AsDecimal() / MS->GetDisplayRate().AsDecimal();
	CamLength = FMath::Max(1, FMath::RoundToInt(double(UE::MovieScene::DiscreteExclusiveUpper(MS->GetPlaybackRange()).Value) / TicksPerFrame));
	CamTime = FMath::Min(1.0, double(CamLength - 1));   // The shot's rows are 2 ticks apart from time 0: its time 2 is row 1.
	bFirstCamUpdate = true;
	CamPlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime::FromDecimal(CamTime), EUpdatePositionMethod::Jump));
	UE_LOG(LogNMStoryScene, Log, TEXT("NMCREDITS camera (0, 0x%X): %d rows at update %d, the set's frame at (%.0f, %.0f, %.0f) yaw %.0f"), Id, CamLength, Update,
		SetFrame.GetLocation().X, SetFrame.GetLocation().Y, SetFrame.GetLocation().Z, SetFrame.Rotator().Yaw);
}

void UNMStoryCredits::CastActor(int32 Slot, int32 Word)
{
	// A wrestler with stats only is left out.
	if (Body)
	{
		return;
	}
	const FNMStoryCast C = NMStoryRoster::CastOf(Word);
	ActorRow = C.Row;
	const UNMRosterData* Table = GM->Roster.LoadSynchronous();
	const UNMWrestlerData* WData = Table && !C.Row.IsEmpty() ? Table->FindWrestler(C.Row) : nullptr;
	if (!WData || !WData->Moveset || !WData->Attributes.HasBody())
	{
		UE_LOG(LogNMStoryScene, Warning, TEXT("NMCREDITS actor %d is %s (id 0x%X type %d): %s - left out"), Slot, C.Row.IsEmpty() ? TEXT("-") : *C.Row, Word & 0xFFF,
			((Word >> 12) & 3) + 1, WData ? TEXT("stats but no body or moveset yet (Docs/PRJAKI_Championship.md 1, the roster)") : TEXT("not in the port's roster"));
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Body = GM->GetWorld()->SpawnActor<ANMWrestler>(ANMWrestler::StaticClass(), FTransform::Identity, Params);
	if (!Body)
	{
		return;
	}
	const TArray<TObjectPtr<ANMRingActor>>& Rings = GM->GetRingsForScenes();
	if (Rings.Num() > 0)
	{
		Body->SetRing(Rings[0]);
	}
	Body->SetCostumeOverride((Word >> 12) & 3);
	NM::FRingScope SpawnScope(Body->GetRing());
	Body->InitWrestler(WData, GM->GetEngineConfigForScenes(), FVector2D::ZeroVector, 0.f, Slot);
	Body->SetActorHiddenInGame(true);
	UE_LOG(LogNMStoryScene, Log, TEXT("NMCREDITS actor %d = %s type %d"), Slot, *C.Row, ((Word >> 12) & 3) + 1);
}

void UNMStoryCredits::StepActor(int32 Slot, const FNMStoryOp& Op)
{
	ActorX = PrevX = Op.Args[1];
	ActorY = Op.Args[2];
	ActorZ = PrevZ = Op.Args[3];
	ActorFacing = Op.Args[4] & 0xFFF;
	ActorMove = Op.Args[6];
	ActorFrame = 0.f;
	bActorShown = true;
	if (!Body)
	{
		UE_LOG(LogNMStoryScene, Log, TEXT("NMCREDITS u%d step of actor %d (%s, nobody to show): (%d, %d, %d) anim 0x%X move %d"), Update, Slot, *ActorRow, Op.Args[1], Op.Args[2],
			Op.Args[3], Op.Args[5], Op.Args[6]);
		return;
	}
	Anim = NMMontages::Load(*FString::Printf(TEXT("A_%04X"), Op.Args[5] & 0xFFFF));
	UE_CLOG(!Anim, LogNMStoryScene, Error, TEXT("NMCREDITS no montage for anim 0x%X: run the scene anims' import (Docs/PRJAKI_Championship.md 8.8)"), Op.Args[5]);
	ActorFrames = Anim ? FMath::Max(1, FMath::RoundToInt(Anim->GetPlayLength() * NM::FrameRate) + 1) : 1;
	Body->PlayEntranceAnim(Anim, false, 0);
	Body->SetActorHiddenInGame(Venue < 0);
}

void UNMStoryCredits::Present(float Alpha, float DeltaSeconds)
{
	if (Body && bActorShown)
	{
		const double X = FMath::Lerp(PrevX, ActorX, double(Alpha)), Z = FMath::Lerp(PrevZ, ActorZ, double(Alpha));
		Body->SetActorLocationAndRotation(SetFrame.TransformPosition(FVector(-X, Z, ActorY)),
			FRotator(0.f, SetFrame.Rotator().Yaw + 90.f + float(ActorFacing) * 360.f / 4096.f, 0.f));
		Body->PresentEntranceAnim(FMath::Min(ActorFrame + (ActorMove != 0 ? Alpha : 0.f), float(ActorFrames - 1)) / NM::FrameRate, 0.f, DeltaSeconds);
	}
	if (!Camera)
	{
		return;
	}
	if (CamPlayer)
	{
		CamPlayer->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime::FromDecimal(FMath::Min(CamTime + Alpha, double(CamLength) - 0.001)),
			EUpdatePositionMethod::Jump));
	}
	UCameraComponent* C = Camera->GetCameraComponent();
	C->SetWorldLocation(Camera->GetActorLocation());
	C->SetWorldRotation(Camera->GetActorQuat());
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

void UNMStoryCredits::Finish()
{
	if (bFinished)
	{
		return;
	}
	bFinished = true;
	UE_LOG(LogNMStoryScene, Log, TEXT("NMCREDITS over at update %d%s"), Update, bSkipping ? TEXT(" (skipped)") : TEXT(""));
	if (UNMStorySceneDirector* Director = UNMStorySceneDirector::Get(GM))
	{
		Director->CreditsFinished();
	}
}

void UNMStoryCreditsWidget::Rect(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, UTexture2D* T, float X0, float Y0, float W, float H,
	const FLinearColor& C, bool bFull, float V1) const
{
	if (C.A <= 0.f || W <= 0.f || H <= 0.f)
	{
		return;
	}
	FSlateBrush B;
	B.DrawAs = ESlateBrushDrawType::Image;
	if (T)
	{
		B.SetResourceObject(T);
		B.ImageSize = FVector2D(T->GetSizeX(), T->GetSizeY());
		B.SetUVRegion(FBox2f(FVector2f(0.f, 0.f), FVector2f(1.f, FMath::Clamp(V1, 0.f, 1.f))));
	}
	const FVector2f Pos = bFull ? FVector2f(0.f, Y0 * ScaleY) : FVector2f(OffsetX + X0 * ScaleX, Y0 * ScaleY);
	const FVector2f Size = bFull ? FVector2f(ViewW, H * ScaleY) : FVector2f(W * ScaleX, H * ScaleY);
	FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), &B, ESlateDrawEffect::None, C);
}

int32 UNMStoryCreditsWidget::NativePaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& MyCullingRect, FSlateWindowElementList& Out, int32 LayerId,
	const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const UNMStoryCredits* Cr = Credits.Get();
	const ANMStoryCreditsState* S = Cr ? Cr->GetState() : nullptr;
	const UNMStoryCreditsData* D = Cr ? Cr->GetData() : nullptr;
	if (!S)
	{
		return LayerId;
	}
	const FVector2f Size = FVector2f(G.GetLocalSize());
	ViewW = Size.X;
	ViewH = Size.Y;
	const float Width43 = Size.Y * 4.f / 3.f;
	OffsetX = (Size.X - Width43) * 0.5f;
	ScaleX = Width43 / 480.f;
	ScaleY = Size.Y / 240.f;
	int32 L = LayerId + 1;
	const int32 Fade = Cr->GetFade();
	if (Cr->IsNoSet() || S->Cover >= 0.5f)
	{
		Rect(Out, L, G, nullptr, 0.f, 0.f, 480.f, 240.f, FLinearColor::Black, true);
	}
	if (Fade < 0)
	{
		Rect(Out, ++L, G, nullptr, 0.f, 0.f, 480.f, 240.f, FLinearColor(0.f, 0.f, 0.f, FMath::Min(255, -Fade) / 255.f), true);
	}
	if (D)
	{
		Rect(Out, ++L, G, nullptr, 0.f, 0.f, 480.f, float(D->LetterboxTop + 1), FLinearColor::Black, true);
		Rect(Out, L, G, nullptr, 0.f, float(D->LetterboxBottom), 480.f, float(240 - D->LetterboxBottom), FLinearColor::Black, true);
	}
	++L;
	const auto Text = [&](UTexture2D* T, float X, float Y, int32 Align)
	{
		if (!T)
		{
			return;
		}
		const float W = float(T->GetSizeX()), H = float(T->GetSizeY());
		const float X0 = Align == 0 ? X - W * 0.5f : Align < 0 ? X - W : X;
		Rect(Out, L, G, T, X0, Y, W, H, FLinearColor::White);
	};
	if (D && S->LineX > -9999.f)
	{
		Text(D->Line, S->LineX, 120.f, 0);
	}
	if (D && S->Roll >= 0.f)
	{
		for (const FNMCreditRow& R : D->Rows)
		{
			const float Y = 120.f + float(R.Offset) - FMath::FloorToFloat(S->Roll);
			if (Y < -24.f || Y >= 240.f || R.LeftId == 0xFFFF)
			{
				continue;
			}
			if (R.bCentred)
			{
				Text(R.Left, 240.f, Y, 0);
				Text(R.Right, 240.f, Y, 0);
			}
			else
			{
				Text(R.Left, 236.f, Y, -1);
				Text(R.Right, 244.f, Y, 1);
			}
		}
	}
	if (Fade > 0)
	{
		Rect(Out, ++L, G, nullptr, 0.f, 0.f, 480.f, 240.f, FLinearColor(1.f, 1.f, 1.f, FMath::Min(255, Fade) / 255.f), true);
	}
	if (S->Panel > 0.f)
	{
		const int32 V = FMath::FloorToInt(S->Panel) * 255 / 10;
		const float X0 = FMath::Max(0.f, 480.f - float(V * 480 / 256));
		++L;
		if (X0 <= 0.f)
		{
			Rect(Out, L, G, nullptr, 0.f, 0.f, 480.f, 240.f, FLinearColor::Black, true);
		}
		else
		{
			Rect(Out, L, G, nullptr, X0, 0.f, 480.f - X0 + 1000.f, 240.f, FLinearColor::Black);
			if (D && D->PanelEdge)
			{
				for (float Y = 0.f; Y < 240.f; Y += 64.f)
				{
					const float H = FMath::Min(64.f, 240.f - Y);
					Rect(Out, L, G, D->PanelEdge, X0 - 127.f, Y, 127.f, H, FLinearColor::White, false, H / 64.f);
				}
			}
		}
	}
	return L;
}
