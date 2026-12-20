
#include "Scenes/NMPpvScene.h"

#include "Arena/NMArena.h"
#include "Arena/NMCrowd.h"
#include "Core/NMData.h"
#include "FrontEnd/NMFrontEnd.h"
#include "Core/NMGameInstance.h"
#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchPlayerController.h"
#include "Audio/NMMusic.h"
#include "Audio/NMSfx.h"
#include "Arena/NMRingActor.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraComponent.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "MovieScene.h"
#include "MovieSceneTimeHelpers.h"
#include "Sound/SoundBase.h"
#include "Core/NMPaths.h"
#include "Core/NMAssetIndex.h"

#include "FrontEnd/NMFrontEndTables.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMPpvScene, Log, All);

namespace
{
	constexpr int32 KA = int32(ENMButton::A), KB = int32(ENMButton::B), KStart = int32(ENMButton::Start);
	// The button ends the scene only after its 16-update fade-in.
	constexpr int32 FadeInUpdates = 16;
	FString BigGlyph(TCHAR C) { return FString::Printf(TEXT("txt_ch_b_%02X"), int32(C) & 0xFF); }
}

ANMPpvSceneGameMode::ANMPpvSceneGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	PlayerControllerClass = ANMMatchPlayerController::StaticClass();
	DefaultPawnClass = nullptr;
	HUDClass = nullptr;
}

void ANMPpvSceneGameMode::StartPlay()
{
	Super::StartPlay();
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	Scene = GI && GI->Setup.PpvScene == 4 ? 4 : 3;
	FString PadScript;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMPpvScenePad1="), PadScript, false))
	{
		Script = ANMMatchGameMode::ParseScript(PadScript);
	}
	for (TActorIterator<ANMRingActor> It(GetWorld()); It; ++It)
	{
		RingPlace = It->GetRingFrame().Transform();
		break;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Camera = GetWorld()->SpawnActor<ANMEntranceCamera>(ANMEntranceCamera::StaticClass(), FTransform::Identity, Params);
	Events = GetWorld()->SpawnActor<ANMEntranceEvents>(ANMEntranceEvents::StaticClass(), FTransform::Identity, Params);
	if (Events)
	{
		Events->Host = this;
	}
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		if (Camera)
		{
			PC->SetViewTarget(Camera);
		}
		Widget = CreateWidget<UNMPpvSceneWidget>(PC, UNMPpvSceneWidget::StaticClass());
		if (Widget)
		{
			Widget->AddToViewport();
		}
	}
	if (GetGameInstance() && GetGameInstance()->GetGameViewportClient())
	{
		GetGameInstance()->GetGameViewportClient()->SetForceDisableSplitscreen(true);
	}
	const FString Name = Scene == 4 ? TEXT("LS_PPV_Scene4") : TEXT("LS_PPV_Scene3");
	Sequence = LoadObject<ULevelSequence>(nullptr, *NMPaths::Object(NMPaths::PayPerViewScenes, *Name), nullptr, LOAD_NoWarn);
	if (!Sequence)
	{
		UE_LOG(LogNMPpvScene, Error, TEXT("NMPPV no sequence %s (Scripts/prjaki_entrances.py, PRJAKI_ENTR_ONLY=PPV)"), *Name);
	}
	BindSequence();
	UE_LOG(LogNMPpvScene, Log, TEXT("NMPPV scene %d: %s, %d updates, arena %d, %d texts"), Scene, *Name, Length, GI ? GI->Setup.Arena : -1, Texts.Num());
}

void ANMPpvSceneGameMode::BindSequence()
{
	// Bindings by name: Camera, Events, Text_<what>.
	if (!Sequence)
	{
		return;
	}
	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bDisableCameraCuts = true;   // The view stays on our camera, which the sequence moves.
	Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceKeepState;
	ALevelSequenceActor* Actor = nullptr;
	Player = ULevelSequencePlayer::CreateLevelSequencePlayer(this, Sequence, Settings, Actor);
	SeqActor = Actor;
	if (!Player || !SeqActor)
	{
		UE_LOG(LogNMPpvScene, Error, TEXT("NMPPV can't play %s"), *Sequence->GetName());
		return;
	}
	SeqActor->bOverrideInstanceData = true;
	if (UDefaultLevelSequenceInstanceData* Data = Cast<UDefaultLevelSequenceInstanceData>(SeqActor->DefaultInstanceData))
	{
		Data->TransformOrigin = RingPlace;
	}
	const UNMGameInstance* GI = UNMGameInstance::Get(this);
	const FNMPpvSave* Card = GI ? &const_cast<UNMGameInstance*>(GI)->GetSave()->Ppv : nullptr;
	const int32 Arena = GI ? GI->Setup.Arena : 0;
	UMovieScene* MS = Sequence->GetMovieScene();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const auto Bind = [&](const FGuid& Guid, const FString& BindingName)
	{
		AActor* To = nullptr;
		if (BindingName == TEXT("Camera"))
		{
			To = Camera;
		}
		else if (BindingName == TEXT("Events"))
		{
			To = Events;
		}
		else if (BindingName.StartsWith(TEXT("Text_")))
		{
			ANMSequenceText* T = GetWorld()->SpawnActor<ANMSequenceText>(ANMSequenceText::StaticClass(), FTransform::Identity, Params);
			TextActors.Add(T);
			FText Line;
			Line.Actor = T;
			const FString What = BindingName.Mid(5);
			if (What == TEXT("Event") && Card) { Line.Typed = Card->Event; }
			else if (What == TEXT("Place") && Card) { Line.Typed = Card->Place; }
			else if (What == TEXT("Arena")) { Line.Texture = FString::Printf(TEXT("txt_ppv_arena_b_%d"), Arena); }
			else if (What == TEXT("SeeYou")) { Line.Texture = TEXT("txt_ppv_seeyou"); }
			Texts.Add(Line);
			To = T;
		}
		if (To)
		{
			SeqActor->SetBinding(UE::MovieScene::FFixedObjectBindingID(Guid, MovieSceneSequenceID::Root), { To });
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
	const FFrameRate Tick = MS->GetTickResolution(), Display = MS->GetDisplayRate();
	const float TicksPerUpdate = float(Tick.AsDecimal() / Display.AsDecimal());
	Length = FMath::RoundToInt(UE::MovieScene::DiscreteExclusiveUpper(MS->GetPlaybackRange()).Value / TicksPerUpdate);
	Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime::FromDecimal(0.0), EUpdatePositionMethod::Jump));
}

void ANMPpvSceneGameMode::SequenceFade(const FLinearColor& Color, bool bIn, int32 Updates)
{
	FadeColor = Color;
	const float Now = GetFade().A;
	FadeFrom = bIn ? Now : Now;
	FadeTo = bIn ? 0.f : 1.f;
	FadeLength = FMath::Max(1, Updates);
	FadeUpdates = 0;
}

FLinearColor ANMPpvSceneGameMode::GetFade() const
{
	if (White > 0)
	{
		// The white is drawn twice: 1 - (1 - v / 255)^2.
		const float V = float(White) / 255.f;
		return FLinearColor(1.f, 1.f, 1.f, 1.f - FMath::Square(1.f - V));
	}
	const float T = FadeLength > 0 ? FMath::Clamp(float(FadeUpdates) / float(FadeLength), 0.f, 1.f) : 1.f;
	FLinearColor C = FadeColor;
	C.A = FMath::Lerp(FadeFrom, FadeTo, T);
	return C;
}

void ANMPpvSceneGameMode::SequenceMusic(int32 Id)
{
	MusicId = Id;
	UE_LOG(LogNMPpvScene, Log, TEXT("NMPPV scene %d: music %d at update %d"), Scene, Id, Update);
}

void ANMPpvSceneGameMode::SequenceCrowd()
{
	if (Crowd)
	{
		return;
	}
	const UNMArenaData* Arena = ANMWorldSettings::ArenaOf(this);
	UClass* Class = Arena && Arena->CrowdSound ? Arena->CrowdSound.Get() : UNMCrowd::StaticClass();
	Crowd = NewObject<UNMCrowd>(this, Class);
	const UNMEngineConfig* Config = LoadObject<UNMEngineConfig>(nullptr, NMPaths::EngineData, nullptr, LOAD_NoWarn);
	Crowd->Setup(GetWorld(), TArray<ANMWrestler*>(), Config);
	bCrowd = true;
}

void ANMPpvSceneGameMode::SequenceSfx(int32 Id)
{
	NMSfx::Play2D(this, Id, 1.f, 0);
}

int32 ANMPpvSceneGameMode::ReadPress()
{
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
	else if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(this, 0)))
	{
		Held = PC->ConsumePad().Held;
	}
	const int32 Pressed = Held & ~PrevHeld;
	PrevHeld = Held;
	return Pressed;
}

void ANMPpvSceneGameMode::Step()
{
	const int32 Pressed = ReadPress();
	// The scene has no end of its own: it holds on its last update.
	if (Player && Length > 0)
	{
		const double Time = FMath::Min(double(Update), double(Length) - 0.001);
		Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime::FromDecimal(Time), EUpdatePositionMethod::Play));
	}
	++Update;
	++FadeUpdates;
	if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(this))
	{
		Music->Step(MusicId, 30, MusicId != 0 ? 1 : 0);
	}
	if (bCrowd && Crowd)
	{
		Crowd->Step();
	}
	if (!CrowdFrames)
	{
		CrowdFrames = LoadObject<UMaterialParameterCollection>(nullptr, NMPaths::CrowdParameters);
	}
	if (CrowdFrames)
	{
		const auto F = [this](int32 Period) { return float((Update / Period) & 1); };
		UKismetMaterialLibrary::SetVectorParameterValue(this, CrowdFrames, TEXT("Frames"), FLinearColor(F(8), F(10), F(12), F(15)));
		UKismetMaterialLibrary::SetVectorParameterValue(this, CrowdFrames, TEXT("Frames2"), FLinearColor(F(16), 0.f, 0.f, 0.f));
	}
	if (bLeaving)
	{
		White = FMath::Min(255, White + 8);
		if (White >= 255 && !bTravelling)
		{
			bTravelling = true;
			if (Crowd)
			{
				Crowd->StopAll();
			}
			if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(this))
			{
				if (MusicId < 0x16)
				{
					Music->Step(0, 0, 0);   // As at the match's exit: a theme plays on until the menus fade it.
				}
			}
			if (UNMGameInstance* GI = UNMGameInstance::Get(this))
			{
				GI->Entry = ENMFrontEndEntry::PpvSceneDone;
				GI->Setup.PpvScene = Scene;
			}
			UE_LOG(LogNMPpvScene, Log, TEXT("NMPPV scene %d over at update %d"), Scene, Update);
			UGameplayStatics::OpenLevel(this, NMPaths::FrontEndMap);
		}
		return;
	}
	if (Update > FadeInUpdates && (Pressed & (KA | KB | KStart)))
	{
		bLeaving = true;
		UE_LOG(LogNMPpvScene, Log, TEXT("NMPPV scene %d: a button at update %d"), Scene, Update);
	}
}

void ANMPpvSceneGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (UNMGameInstance* GI = UNMGameInstance::Get(this))
	{
		GI->TickLoad(false);
	}
	if (bTravelling)
	{
		return;
	}
	Accumulator += FMath::Min(DeltaSeconds, 0.25f);
	while (Accumulator >= NM::FrameTime && !bTravelling)
	{
		Accumulator -= NM::FrameTime;
		Step();
	}
	if (Crowd && !bTravelling)
	{
		Crowd->UpdatePresentation();
	}
}

bool UNMPpvSceneWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return true;
	}
	Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("NMPpvScene"));
	WidgetTree->RootWidget = Root;
	const auto Add = [this]()
	{
		UImage* Img = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Img))
		{
			S->SetAutoSize(false);
		}
		Img->SetVisibility(ESlateVisibility::Hidden);
		return Img;
	};
	for (int32 I = 0; I < 96; ++I)
	{
		Pool.Add(Add());
	}
	FadeImage = Add();
	return true;
}

UTexture2D* UNMPpvSceneWidget::Tex(const FString& N)
{
	if (TObjectPtr<UTexture2D>* Found = Cache.Find(N))
	{
		return *Found;
	}
	UTexture2D* T = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, N);
	if (!T)
	{
		UE_LOG(LogNMPpvScene, Error, TEXT("NMPPV no texture %s"), *N);
	}
	Cache.Add(N, T);
	return T;
}

void UNMPpvSceneWidget::Put(UTexture2D* T, float X0, float Y0, float X1, float Y1, const FLinearColor& Color, bool bFullWidth)
{
	if (!Pool.IsValidIndex(Used))
	{
		return;
	}
	UImage* Img = Pool[Used++];
	if (Img->GetBrush().GetResourceObject() != T)
	{
		Img->SetBrushFromTexture(T, false);
	}
	Img->SetColorAndOpacity(Color);
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Img->Slot))
	{
		const float L = bFullWidth ? 0.f : OffsetX + X0 * ScaleX;
		const float R = bFullWidth ? ViewW : OffsetX + X1 * ScaleX;
		S->SetPosition(FVector2D(L, Y0 * ScaleY));
		S->SetSize(FVector2D(R - L, (Y1 - Y0) * ScaleY));
	}
	Img->SetVisibility(Color.A > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
}

void UNMPpvSceneWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const ANMPpvSceneGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMPpvSceneGameMode>() : nullptr;
	if (!GM || !Root)
	{
		return;
	}
	const FVector2D Size = MyGeometry.GetLocalSize();
	const float Width43 = Size.Y * 4.f / 3.f;
	OffsetX = (Size.X - Width43) * 0.5f;
	ScaleX = Width43 / 480.f;
	ScaleY = Size.Y / 240.f;
	ViewW = Size.X;
	Used = 0;
	for (const ANMPpvSceneGameMode::FText& L : GM->GetTexts())
	{
		const ANMSequenceText* T = L.Actor.Get();
		if (!T || T->Alpha <= 0.f)
		{
			continue;
		}
		const FLinearColor C(1.f, 1.f, 1.f, FMath::Clamp(T->Alpha / 255.f, 0.f, 1.f));
		const bool bTop = T->FromTop > 0.5f;
		if (!L.Texture.IsEmpty())
		{
			if (UTexture2D* Tx = Tex(L.Texture))
			{
				const float W = float(Tx->GetSizeX()) * T->Scale, H = float(Tx->GetSizeY()) * T->Scale * T->Stretch;
				const float Y0 = bTop ? T->Y : T->Y - H * 0.5f;
				Put(Tx, T->X - W * 0.5f, Y0, T->X + W * 0.5f, Y0 + H, C);
			}
			continue;
		}
		// NM's rasteriser layout: each glyph at the last x + width - 3.
		float W = 0.f, H = 27.f;
		bool bAny = false;
		for (const TCHAR Ch : L.Typed)
		{
			if (Ch == TEXT(' '))
			{
				W += float(NMPpvTables().SpaceAdvance[1]);
				continue;
			}
			if (UTexture2D* G = Tex(BigGlyph(Ch)))
			{
				W += float(G->GetSizeX()) - 3.f;
				H = float(G->GetSizeY());
				bAny = true;
			}
		}
		W += bAny ? 3.f : 0.f;
		const float S = T->Scale, SH = H * S * T->Stretch;
		float At = T->X - W * S * 0.5f;
		const float Y0 = bTop ? T->Y : T->Y - SH * 0.5f;
		for (const TCHAR Ch : L.Typed)
		{
			if (Ch == TEXT(' '))
			{
				At += float(NMPpvTables().SpaceAdvance[1]) * S;
				continue;
			}
			if (UTexture2D* G = Tex(BigGlyph(Ch)))
			{
				Put(G, At, Y0, At + float(G->GetSizeX()) * S, Y0 + SH, C);
				At += (float(G->GetSizeX()) - 3.f) * S;
			}
		}
	}
	for (int32 I = Used; I < Pool.Num(); ++I)
	{
		Pool[I]->SetVisibility(ESlateVisibility::Hidden);
	}
	const FLinearColor F = GM->GetFade();
	FadeImage->SetVisibility(F.A > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	FadeImage->SetColorAndOpacity(F);
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(FadeImage->Slot))
	{
		S->SetPosition(FVector2D::ZeroVector);
		S->SetSize(Size);
	}
}
