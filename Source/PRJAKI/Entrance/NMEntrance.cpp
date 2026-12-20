#include "Entrance/NMEntrance.h"
#include "Entrance/NMStageFxData.h"
#include "Arena/NMCrowd.h"
#include "Backstage/NMBackstageMatch.h"
#include "CrowdVATLibrary.h"
#include "FX/NMMatchFX.h"
#include "Scenes/NMStoryScenePlayer.h"
#include "Match/Types/Cage/NMCage.h"
#include "Arena/NMRingActor.h"
#include "Wrestler/NMCharacterLight.h"
#include "Match/NMMatchCard.h"
#include "Match/RunIns/NMRunIns.h"

#include "Wrestler/NMAnimInstance.h"
#include "Arena/NMArena.h"
#include "FrontEnd/NMFrontEnd.h"
#include "Camera/NMMatchCamera.h"
#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchPlayerController.h"
#include "FrontEnd/NMMovie.h"
#include "Audio/NMMusic.h"
#include "Audio/NMSfx.h"
#include "Entrance/NMRingFx.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Wrestler/NMWrestler.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Animation/PreviewAssetAttachComponent.h"
#include "Core/NMData.h"
#include "Materials/MaterialInterface.h"
#include "Core/NMGameInstance.h"
#include "Wrestler/NMAkiLibrary.h"
#include "Match/Types/RoyalRumble/NMRumble.h"
#include "Arena/NMRingActor.h"
#include "Entrance/NMEntranceItems.h"
#include "Sound/SoundBase.h"
#include "Animation/AnimMontage.h"
#include "Components/AudioComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraComponent.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "MovieScene.h"
#include "MovieSceneTimeHelpers.h"
#include "Sections/MovieSceneSkeletalAnimationSection.h"
#include "MovieSceneBindingReferences.h"
#include "Bindings/MovieSceneSpawnableBinding.h"
#include "Sound/SoundWave.h"
#include "Tracks/MovieSceneSkeletalAnimationTrack.h"
#include "Core/NMPaths.h"
#include "Core/NMAssetIndex.h"
#include "Wrestler/NMHandParts.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMEntrance, Log, All);

namespace
{
	constexpr float FovY = 33.f, Aspect = 16.f / 9.f;
	// what waits on each wrestler's own name's clip, so can't be on a timeline
	constexpr int32 HallPoseAt = 100, HallBannerAt = 60, HallAfterPose = 30;
	const int32 HallCornerClip[2] = { 0x7D, 0x7E };
	constexpr int32 HallNoNameClip = 0xAC, HallNoNameTimer = 40;
	constexpr int32 HallRefereeUpdates = 81;   // LS_End: where the fade starts, after the referee's clip and its sound. Skips join there

	/** His Name Call (Character Data), or the corner's call with no name. NM has no announcer, so No Mercy's wrestlers have none. */
	int32 NameClipOf(const FNMWrestlerRow& Row, int32 Slot)
	{
		FString Name = Row.HallNameCall.GetAssetName();
		return Name.RemoveFromStart(TEXT("VOX_")) && !Name.IsEmpty() ? FParse::HexNumber(*Name) : HallNoNameClip + Slot;
	}

	const int32 ShowAll = 100;

	/**
	 * VPW2's hall has two corners: its sided shots (_S0 / _S1), corner calls and "no name" clips are by corner, by the side each
	 * wrestler starts on.
	 */
	int32 HallCorner(const ANMMatchGameMode* GM, int32 Slot)
	{
		return GM && (GM->MatchRules.IsTag() || GM->MatchRules.IsThreeWay()) ? (Slot >= 2 ? 1 : 0) : FMath::Clamp(Slot, 0, 1);
	}

	float AnimFrames(const UAnimMontage* Anim)
	{
		return Anim ? FMath::Max(1.f, FMath::RoundToFloat(Anim->GetPlayLength() * 30.f) + 1.f) : 1.f;
	}
}

bool UNMEntranceWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
		WidgetTree->RootWidget = Root;
		Banner = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		Root->AddChildToCanvas(Banner);
		Banner->SetVisibility(ESlateVisibility::Collapsed);
		for (TObjectPtr<UImage>& P : PlatePart)
		{
			P = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Root->AddChildToCanvas(P);
			P->SetVisibility(ESlateVisibility::Collapsed);
		}
		for (TObjectPtr<UImage>& B : Bars)
		{
			B = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Root->AddChildToCanvas(B);
			B->SetColorAndOpacity(FLinearColor::Black);
			B->SetVisibility(ESlateVisibility::Collapsed);
		}
		for (TObjectPtr<UImage>& T : SceneText)
		{
			T = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Root->AddChildToCanvas(T);
			T->SetVisibility(ESlateVisibility::Collapsed);
		}
		CardUnder = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		if (UCanvasPanelSlot* US = Root->AddChildToCanvas(CardUnder))
		{
			US->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
			US->SetOffsets(FMargin(0.f));
		}
		CardUnder->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.f));
		CardUnder->SetVisibility(ESlateVisibility::Collapsed);
		for (TObjectPtr<UImage>& C : CardSprite)
		{
			C = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Root->AddChildToCanvas(C);
			C->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
			C->SetVisibility(ESlateVisibility::Collapsed);
		}
		Fade = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		UCanvasPanelSlot* S = Root->AddChildToCanvas(Fade);
		S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		S->SetOffsets(FMargin(0.f));
		Fade->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.f));
	}
	return true;
}

void UNMEntranceWidget::SetFade(const FLinearColor& Color)
{
	if (Fade)
	{
		Fade->SetColorAndOpacity(Color);
	}
}

float UNMEntranceWidget::GetFadeAlpha() const
{
	return Fade ? Fade->GetColorAndOpacity().A : 0.f;
}

void UNMEntranceWidget::SetBanner(UTexture2D* Name, int32 Alpha)
{
	if (!Banner)
	{
		return;
	}
	if (!Name || Alpha <= 0)
	{
		Banner->SetVisibility(ESlateVisibility::Collapsed);
		BannerName = nullptr;
		return;
	}
	if (BannerName != Name)
	{
		BannerName = Name;
		Banner->SetBrushFromTexture(Name, false);
		FVector2D View(16.f, 9.f);
		if (GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->GetViewportSize(View);
		}
		const float ViewAspect = View.Y > 0.f ? float(View.X / View.Y) : Aspect;
		constexpr float CenterY = 180.f / 240.f, H = 15.f;
		const float W = float(Name->GetSizeX()) * 22.f / FMath::Max(1.f, float(Name->GetSizeY()));
		const float HalfX = W / 480.f * (4.f / 3.f) / ViewAspect * 0.5f, HalfY = H / 240.f * 0.5f;
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Banner->Slot))
		{
			S->SetAnchors(FAnchors(0.5f - HalfX, CenterY - HalfY, 0.5f + HalfX, CenterY + HalfY));
			S->SetOffsets(FMargin(0.f));
		}
	}
	Banner->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, Alpha / 255.f));
	Banner->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UNMEntranceWidget::PlaceRect(UImage* Image, float X0, float Y0, float X1, float Y1)
{
	FVector2D View(16.f, 9.f);
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(View);
	}
	const float Squeeze = (4.f / 3.f) / (View.Y > 0.f ? float(View.X / View.Y) : Aspect);
	const auto AtX = [Squeeze](float X) { return 0.5f + (X / 480.f - 0.5f) * Squeeze; };
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Image->Slot))
	{
		S->SetAnchors(FAnchors(AtX(X0), Y0 / 240.f, AtX(X1), Y1 / 240.f));
		S->SetOffsets(FMargin(0.f));
	}
}

void UNMEntranceWidget::SetPlate(UTexture2D* Frame, UTexture2D* Logo, UTexture2D* Name, UTexture2D* Alias, bool bReferee, bool bChampionLine, UTexture2D* With)
{
	const auto Panel = [this](int32 I, UTexture2D* Tex, float S0, float S1, float X0, float Y0, float X1, float Y1)
	{
		UImage* Img = PlatePart[I];
		FSlateBrush Brush;
		Img->SetBrush(Brush);   // no art, no panel: SetPlateAlpha goes by the brush
		if (Tex)
		{
			Brush.SetResourceObject(Tex);
			Brush.SetUVRegion(FBox2f(FVector2f(S0 / 64.f, 0.f), FVector2f(S1 / 64.f, 1.f)));
			Img->SetBrush(Brush);
			PlaceRect(Img, X0, Y0, X1, Y1);
		}
	};
	Panel(0, Frame, 0.f, 32.f, 37.5f, 165.f, 90.f, 215.f);
	Panel(1, Frame, 24.f, 34.f, 90.f, 165.f, 397.5f, 215.f);
	Panel(2, Frame, 32.f, 64.f, 397.5f, 165.f, 450.f, 215.f);
	Panel(3, Logo, 0.f, 64.f, 75.f, 170.f, 150.f, 210.f);
	const auto Text = [&Panel](int32 I, UTexture2D* Tex, float CenterY, float H, float MaxW)
	{
		const float W = Tex ? FMath::Min(MaxW * 1.5f, float(Tex->GetSizeX()) * 1.5f) : 0.f;
		Panel(I, Tex, 0.f, 64.f, 270.f - W * 0.5f, CenterY - H * 0.5f, 270.f + W * 0.5f, CenterY + H * 0.5f);
	};
	if (bReferee)
	{
		Text(4, Name, 200.f, 16.f, 160.f);
		Text(5, Alias, 180.f, 10.f, 140.f);
		Text(6, nullptr, 0.f, 0.f, 0.f);
		return;
	}
	Text(4, Name, With ? 187.f : 195.f, 16.f, 160.f);
	Text(5, Alias, bChampionLine ? 174.f : 176.f, 11.f, 160.f);
	Text(6, With, 202.f, 11.f, 160.f);
}

void UNMEntranceWidget::SetLetterbox(int32 Top, int32 Bottom)
{
	const bool bOn = Top > 0 || (Bottom > 0 && Bottom < 240);
	for (int32 I = 0; I < 2; ++I)
	{
		UImage* B = Bars[I];
		if (!B)
		{
			continue;
		}
		B->SetVisibility(bOn ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(B->Slot))
		{
			S->SetAnchors(I == 0 ? FAnchors(0.f, 0.f, 1.f, float(Top + 1) / 240.f) : FAnchors(0.f, float(Bottom) / 240.f, 1.f, 1.f));
			S->SetOffsets(FMargin(0.f));
		}
	}
}

void UNMEntranceWidget::SetSceneText(int32 Index, UTexture2D* Text, float X, float Top, float Width, float Height, float Alpha)
{
	if (Index < 0 || Index >= UE_ARRAY_COUNT(SceneText) || !SceneText[Index])
	{
		return;
	}
	UImage* Img = SceneText[Index];
	if (!Text || Alpha <= 0.f || Height <= 0.f)
	{
		Img->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	if (Img->GetBrush().GetResourceObject() != Text)
	{
		Img->SetBrushFromTexture(Text, false);
	}
	PlaceRect(Img, X - Width * 0.5f, Top, X + Width * 0.5f, Top + Height);
	Img->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, FMath::Clamp(Alpha, 0.f, 1.f)));
	Img->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UNMEntranceWidget::SetCardUnder(float Alpha)
{
	if (CardUnder)
	{
		CardUnder->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, FMath::Clamp(Alpha, 0.f, 1.f)));
		CardUnder->SetVisibility(Alpha > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UNMEntranceWidget::SetCardSprite(int32 Index, UTexture2D* Text, float X, float Y, float Width, float Height, float Angle)
{
	if (Index < 0 || Index >= NumCardSprites || !CardSprite[Index])
	{
		return;
	}
	UImage* Img = CardSprite[Index];
	if (!Text || Width <= 0.f || Height <= 0.f)
	{
		Img->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	if (Img->GetBrush().GetResourceObject() != Text)
	{
		Img->SetBrushFromTexture(Text, false);
	}
	// func_800DB2A4: turned in a square-pixel view (a 480 x 240 frame's pixel is 1.5 times as tall as wide on a 4:3 screen)
	PlaceRect(Img, X - Width * 0.5f, Y - Height * 0.5f, X + Width * 0.5f, Y + Height * 0.5f);
	Img->SetRenderTransformAngle(-Angle);
	Img->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UNMEntranceWidget::SetPlateAlpha(int32 Alpha)
{
	for (UImage* P : PlatePart)
	{
		if (P)
		{
			P->SetVisibility(Alpha > 0 && P->GetBrush().GetResourceObject() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
			P->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, Alpha / 255.f));
		}
	}
}

ANMEntranceCamera::ANMEntranceCamera(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	UCameraComponent* C = GetCameraComponent();
	C->bConstrainAspectRatio = false;
	C->bOverrideAspectRatioAxisConstraint = true;
	C->AspectRatioAxisConstraint = EAspectRatioAxisConstraint::AspectRatio_MaintainYFOV;
	C->SetAspectRatio(Aspect);
	C->SetFieldOfView(FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(FovY * 0.5f)) * Aspect)));
}

ANMEntrancePerformer::ANMEntrancePerformer()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(GetRootComponent());
	Mesh->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ANMEntranceEvents::StartTheme() { if (Entrance.IsValid()) { Entrance->EventStartTheme(); } }
void ANMEntranceEvents::StopTheme(int32 Updates) { if (Entrance.IsValid()) { Entrance->EventStopTheme(Updates); } }
void ANMEntranceEvents::PlayClip(int32 Clip) { if (Entrance.IsValid()) { Entrance->EventPlayClip(Clip); } }
void ANMEntranceEvents::CallWrestler() { if (Entrance.IsValid()) { Entrance->EventCallWrestler(); } }
void ANMEntranceEvents::PlaySfx(int32 Id)
{
	if (Entrance.IsValid()) { Entrance->EventPlaySfx(Id); }
	else if (INMSequenceHost* H = Cast<INMSequenceHost>(Host.Get())) { H->SequenceSfx(Id); }
}
void ANMEntranceEvents::ShowTron() { if (Entrance.IsValid()) { Entrance->EventShowTron(); } }
void ANMEntranceEvents::HideTron() { if (Entrance.IsValid()) { Entrance->EventHideTron(); } }
void ANMEntranceEvents::FadeIn(int32 Updates)
{
	if (Entrance.IsValid()) { Entrance->EventFadeIn(Updates); }
	else if (INMSequenceHost* H = Cast<INMSequenceHost>(Host.Get())) { H->SequenceFade(FLinearColor::Black, true, Updates); }
}
void ANMEntranceEvents::FadeToBlack(int32 Updates)
{
	if (Entrance.IsValid()) { Entrance->EventFade(FLinearColor::Black, 0.f, 1.f, Updates); }
	else if (INMSequenceHost* H = Cast<INMSequenceHost>(Host.Get())) { H->SequenceFade(FLinearColor::Black, false, Updates); }
}
void ANMEntranceEvents::FadeToWhite(int32 Updates)
{
	if (Entrance.IsValid()) { Entrance->EventFade(FLinearColor::White, 0.f, 1.f, Updates); }
	else if (INMSequenceHost* H = Cast<INMSequenceHost>(Host.Get())) { H->SequenceFade(FLinearColor::White, false, Updates); }
}
void ANMEntranceEvents::PlayMusic(int32 Id) { if (INMSequenceHost* H = Cast<INMSequenceHost>(Host.Get())) { H->SequenceMusic(Id); } }

namespace
{
	/** The crowd sound engine a sequence's crowd events go to: an entrance's (the scene's for a hand-off, else the match's), else the host's. */
	UNMCrowd* EventsCrowd(const ANMEntranceEvents* E)
	{
		if (E->Entrance.IsValid())
		{
			return E->Entrance->EventCrowd();
		}
		INMSequenceHost* H = Cast<INMSequenceHost>(E->Host.Get());
		return H ? H->SequenceCrowdSound() : nullptr;
	}
}

UNMCrowd* UNMEntrance::EventCrowd() const
{
	if (!GM)
	{
		return nullptr;
	}
	if (UNMStoryScenePlayer* Scene = GM->GetStorySceneForEvents())
	{
		return Scene->SequenceCrowdSound();
	}
	return GM->GetMatchFX() ? GM->GetMatchFX()->GetCrowd() : nullptr;
}

void ANMEntranceEvents::StartCrowd()
{
	if (INMSequenceHost* H = !Entrance.IsValid() ? Cast<INMSequenceHost>(Host.Get()) : nullptr)
	{
		H->SequenceCrowd();
	}
	if (UNMCrowd* C = EventsCrowd(this))
	{
		C->HoldSilent(false);
		C->OnCrowdCode(0);
	}
}
void ANMEntranceEvents::StopCrowd()
{
	if (UNMCrowd* C = EventsCrowd(this))
	{
		C->HoldSilent(true);
		C->StopAll();
	}
}
void ANMEntranceEvents::CrowdReaction(int32 Code)
{
	if (UNMCrowd* C = EventsCrowd(this))
	{
		C->OnCrowdCode(Code);
	}
}
void ANMEntranceEvents::CrowdSound(int32 Sfx)
{
	if (UNMCrowd* C = EventsCrowd(this))
	{
		C->PlayVoice(Sfx, float(C->CrowdLevel()) / 128.f, true, true);
	}
}
void ANMEntranceEvents::CrowdLevel(int32 Level)
{
	if (UNMCrowd* C = EventsCrowd(this))
	{
		C->SetLevelOverride(Level);
	}
}
void ANMEntranceEvents::CrowdMood(int32 Mood)
{
	UCrowdVATLibrary::SetCrowdMood(this, Mood);
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT crowd mood %d (every 3D crowd)"), Mood);
}
void ANMEntranceEvents::RingFxList(int32 List) { if (Entrance.IsValid()) { Entrance->EventRingFxList(List); } }
void ANMEntranceEvents::RingFx(int32 Set) { if (Entrance.IsValid()) { Entrance->EventRingFx(Set); } }
void ANMEntranceEvents::SceneTint(int32 R, int32 G, int32 B, int32 Step) { if (Entrance.IsValid()) { Entrance->EventSceneTint(R, G, B, Step); } }
void ANMEntranceEvents::SceneTintSnap(int32 R, int32 G, int32 B) { if (Entrance.IsValid()) { Entrance->EventSceneTintSnap(R, G, B); } }

void UNMEntrance::EventRingFxList(int32 List)
{
	RingFxListIndex = Arena && Arena->RingFxLists.IsValidIndex(List) ? List : -1;
	UE_CLOG(RingFxListIndex < 0, LogNMEntrance, Error, TEXT("NMENT no ring fx list %d on %s (Scripts/prjaki_ring_fx.py)"), List, *GetNameSafe(Arena));
	if (RingFxListIndex >= 0)
	{
		RingFx.Load(&Arena->RingFxLists[RingFxListIndex], &Arena->RingFxEmitters, RingPlace);
	}
	else
	{
		RingFx.Stop();
	}
}

void UNMEntrance::EventRingFx(int32 Set)
{
	if (!GM)
	{
		return;
	}
	const int32 Fired = RingFx.Fire(GM->GetWorld(), Set);
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT ring fx: list %d set %d fires %d effects at update %d"), RingFxListIndex, Set, Fired, Updates);
}

void UNMEntrance::EventSceneTint(int32 R, int32 G, int32 B, int32 Step)
{
	bSceneTint = true;
	SceneTintTarget[0] = R;
	SceneTintTarget[1] = G;
	SceneTintTarget[2] = B;
	SceneTintStep = Step;
	if (TintMat && Camera)
	{
		Camera->GetCameraComponent()->PostProcessSettings.AddBlendable(TintMat, 1.f);
	}
}

void UNMEntrance::EventSceneTintSnap(int32 R, int32 G, int32 B)
{
	Tint[0] = R;
	Tint[1] = G;
	Tint[2] = B;
	if (TintMat && Camera)
	{
		Camera->GetCameraComponent()->PostProcessSettings.AddBlendable(TintMat, 1.f);
		TintMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Tint[0] / 255.f, Tint[1] / 255.f, Tint[2] / 255.f, 1.f));
	}
}

void UNMEntrance::StepRingFx()
{
	if (!bSceneTint && !RingFx.IsLoaded())
	{
		return;
	}
	if (bSceneTint)
	{
		for (int32 I = 0; I < 3; ++I)
		{
			const int32 Target = SceneTintTarget[I] - 1;
			Tint[I] = Tint[I] < Target ? FMath::Min(Tint[I] + SceneTintStep, Target) : FMath::Max(Tint[I] - SceneTintStep, Target);
		}
	}
	const int32 Sound = RingFx.Step(Tint);
	if (Sound >= 0)
	{
		NMSfx::Play2D(GM, Sound, 1.f, 0);
	}
	if (TintMat && bSceneTint)
	{
		TintMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Tint[0] / 255.f, Tint[1] / 255.f, Tint[2] / 255.f, 1.f));
	}
}

void UNMEntrance::StopRingFx()
{
	RingFx.Stop();
}

ANMSequenceText::ANMSequenceText()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}
void ANMEntranceEvents::CutToShot(FName Shot) { if (Entrance.IsValid()) { Entrance->EventCutToShot(Shot); } }
void ANMEntranceEvents::PlayPose() { if (Entrance.IsValid()) { Entrance->EventPlayPose(); } }
void ANMEntranceEvents::ShowNameplate() { if (Entrance.IsValid()) { Entrance->EventShowNameplate(); } }
void ANMEntranceEvents::StageFlash() { if (Entrance.IsValid()) { Entrance->EventStageFlash(); } }

void ANMEntranceEvents::StandCage(bool bStand)
{
	if (ANMCageActor* Cage = NMCage::Get())
	{
		Cage->SetStanding(bStand);
		return;
	}
	if (!bStand || !GetWorld())
	{
		return;
	}
	ANMRingActor* First = nullptr;
	for (TActorIterator<ANMRingActor> It(GetWorld()); It; ++It)
	{
		if (!First || It->bPrimaryRing)
		{
			First = *It;
		}
	}
	NMCage::SetupMatch(GetWorld(), First, true);
}
void ANMEntranceEvents::ShowArea(int32 Venue)
{
	const ANMMatchGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
	if (UNMBackstageMatch* B = GM ? GM->GetBackstage() : nullptr)
	{
		B->ShowArea(Venue);
	}
}
void ANMEntranceEvents::PlayTaunt() { if (Entrance.IsValid()) { Entrance->EventPlayTaunt(); } }
void ANMEntranceEvents::PlayLine(USoundBase* Line) { if (Entrance.IsValid()) { Entrance->EventPlayLine(Line); } }
void ANMEntranceEvents::HoldItem(int32 Item) { if (Entrance.IsValid()) { Entrance->EventHoldItem(Item); } }
void ANMEntranceEvents::ReleaseItem(int32 Item) { if (Entrance.IsValid()) { Entrance->EventReleaseItem(Item); } }
void ANMEntranceEvents::PlayItemParticle(int32 Item) { if (Entrance.IsValid()) { Entrance->EventPlayItemParticle(Item); } }
void ANMEntranceEvents::HideOthers() { if (Entrance.IsValid()) { Entrance->EventHideOthers(); } }
void ANMEntranceEvents::EndMatchAudio()
{
	if (Entrance.IsValid()) { Entrance->EventEndMatchAudio(); }
	else if (INMSequenceHost* H = Cast<INMSequenceHost>(Host.Get())) { H->SequenceEndMatchAudio(); }
}
void ANMEntranceEvents::ShowLine(int32 Line, int32 Sfx)
{
	if (Entrance.IsValid()) { Entrance->EventShowLine(Line, Sfx); }
	else if (INMSequenceHost* H = Cast<INMSequenceHost>(Host.Get())) { H->SequenceLine(Line, Sfx); }
}
void ANMEntranceEvents::Letterbox(int32 Top, int32 Bottom) { if (Entrance.IsValid()) { Entrance->EventLetterbox(Top, Bottom); } }
void ANMEntranceEvents::PlaySlot(int32 Slot) { if (Entrance.IsValid()) { Entrance->EventPlaySlot(Slot); } }

void ANMEntranceEvents::Story(ENMStoryOp Op, std::initializer_list<int32> Args, const FString& Text, FName Mark)
{
	INMSequenceHost* H = Cast<INMSequenceHost>(Host.Get());
	if (!H)
	{
		return;
	}
	FNMStoryOp O;
	O.Op = Op;
	int32 I = 0;
	for (const int32 A : Args)
	{
		if (I < UE_ARRAY_COUNT(O.Args))
		{
			O.Args[I++] = A;
		}
	}
	FString In = Text;
	if (In.Len() >= 2 && In[0] == TEXT('"') && In[In.Len() - 1] == TEXT('"'))
	{
		In = In.Mid(1, In.Len() - 2);
	}
	O.Text.Reserve(In.Len());
	for (int32 C = 0; C < In.Len(); ++C)
	{
		if (In[C] == TEXT('%') && C + 2 < In.Len() && FChar::IsHexDigit(In[C + 1]) && FChar::IsHexDigit(In[C + 2]))
		{
			O.Text.AppendChar(TCHAR(FParse::HexDigit(In[C + 1]) * 16 + FParse::HexDigit(In[C + 2])));
			C += 2;
		}
		else
		{
			O.Text.AppendChar(In[C]);
		}
	}
	O.Mark = Mark;
	H->SequenceStory(O);
}
void ANMEntranceEvents::StoryCard(int32 On) { Story(ENMStoryOp::Card, { On }); }
void ANMEntranceEvents::StoryFlash() { Story(ENMStoryOp::Flash, {}); }
void ANMEntranceEvents::StoryStep(int32 Index) { Story(ENMStoryOp::Step, { Index }); }
void ANMEntranceEvents::StorySet(ENMStorySceneSet Set, bool bCage, ENMStorySceneTransition Transition)
{
	static const int32 Venues[8] = { -1, -2, -3, 20, 21, 22, 23, 24 };
	Story(ENMStoryOp::Set, { Venues[FMath::Clamp(int32(Set), 0, 7)], bCage ? 1 : 0, int32(Transition) });
}
void ANMEntranceEvents::StoryActor(int32 Slot, int32 X, int32 Y, int32 Z, int32 Facing, int32 Anim, int32 Item, int32 LookHeight, int32 LookMatch)
{
	Story(ENMStoryOp::Actor, { Slot, X, Y, Z, Facing, Anim, Item, LookHeight, LookMatch });
}
void ANMEntranceEvents::StoryWalk(int32 Slot, int32 Speed, const FString& Points) { Story(ENMStoryOp::Walk, { Slot, Speed }, Points); }
void ANMEntranceEvents::StoryEntrance(int32 Slot, int32 Pair, int32 Ring) { Story(ENMStoryOp::Entrance, { Slot, Pair, Ring }); }
void ANMEntranceEvents::StoryCamera(int32 Camera, int32 LookMask) { Story(ENMStoryOp::Camera, { Camera, LookMask }); }
void ANMEntranceEvents::StoryDialog(int32 Mode, const FString& Text) { Story(ENMStoryOp::Dialog, { Mode }, Text); }
void ANMEntranceEvents::StoryChoice(int32 Options, const FString& Text) { Story(ENMStoryOp::Choice, { Options }, Text); }
void ANMEntranceEvents::StorySpecial(ENMStorySceneSpecial Special) { Story(ENMStoryOp::Special, { int32(Special) }); }
void ANMEntranceEvents::StorySkipIfWrestler(ENMStorySceneWho Who, UNMWrestlerData* Wrestler, bool bJumpWhenNot, FName Target)
{
	FNMWrestlerRef R;
	R.Wrestler = Wrestler;
	const int32 Operand = (int32(Who) << 12) | (R.NMId() & 0xFFF);
	Story(ENMStoryOp::SkipIf, { bJumpWhenNot ? 1 : 0, Operand }, FString(), Target);
}
void ANMEntranceEvents::StorySkipIfChoice(int32 Choice, bool bJumpWhenNot, FName Target)
{
	Story(ENMStoryOp::SkipIf, { 8 | (bJumpWhenNot ? 1 : 0), FMath::Clamp(Choice, 1, 4) - 1 }, FString(), Target);
}
void ANMEntranceEvents::StoryRival(int32 CastSlot, int32 PartnerCastSlot)
{
	const int32 Operand = CastSlot <= 0 ? 0xFF : ((CastSlot - 1) & 7) | ((FMath::Max(PartnerCastSlot, 1) - 1) & 7) << 4;
	Story(ENMStoryOp::Rival, { Operand });
}
void ANMEntranceEvents::StoryParticipant(ENMStoryParticipant Participant, int32 CastSlot) { Story(ENMStoryOp::Participant, { int32(Participant), FMath::Max(CastSlot, 1) - 1 }); }
void ANMEntranceEvents::StoryMoney(int32 Change) { Story(ENMStoryOp::Money, { Change & 0xFFFF }); }
void ANMEntranceEvents::StoryWait(int32 Kind, int32 Updates, int32 EndTick) { Story(ENMStoryOp::Wait, { Kind, Updates, EndTick }); }
void ANMEntranceEvents::StoryEndStep(int32 Target) { Story(ENMStoryOp::EndStep, { Target }); }
void ANMEntranceEvents::StoryEnd() { Story(ENMStoryOp::End, {}); }
void ANMEntranceEvents::CreditsCast(int32 Slot, UNMWrestlerData* Wrestler, int32 Costume)
{
	FNMWrestlerRef R;
	R.Wrestler = Wrestler;
	R.Costume = Costume;
	Story(ENMStoryOp::CreditsCast, { Slot, R.Packed() });
}
void ANMEntranceEvents::CreditsStep(int32 Slot, int32 X, int32 Y, int32 Z, int32 Facing, int32 Anim, int32 Move)
{
	Story(ENMStoryOp::CreditsStep, { Slot, X, Y, Z, Facing, Anim, Move });
}
void ANMEntranceEvents::CreditsMusic(int32 Id, int32 Fade) { Story(ENMStoryOp::CreditsMusic, { Id, Fade }); }

FVector ANMEntranceCamera::StoryLookPoint(const FVector& Eye, const FVector& Forward, const FVector& Target, int32 K)
{
	const FVector Keyed = Eye + Forward.GetSafeNormal() * 500.0;
	if (K <= 0)
	{
		return Keyed;
	}
	const FVector D = Target - Eye;
	const double Pitch = -FMath::RadiansToDegrees(FMath::Atan2(D.Y, FMath::Sqrt(D.X * D.X + D.Z * D.Z)));
	const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.X, D.Z));
	const auto Held = [](double State, double Exact)
	{
		double Diff = State - Exact;
		if (Diff > 180.0) { Diff -= 360.0; }
		else if (Diff < -180.0) { Diff += 360.0; }
		return Exact + FMath::Clamp(Diff, -3.0, 3.0);
	};
	const double P = FMath::DegreesToRadians(Held(Eye.X, Pitch)), Y = FMath::DegreesToRadians(Held(Eye.Y, Yaw));
	const FVector LookDir(FMath::Sin(Y) * FMath::Cos(P), -FMath::Sin(P), FMath::Cos(Y) * FMath::Cos(P));
	const FVector Look = Eye + LookDir * 500.0;
	return Keyed + (Look - Keyed) * (double(FMath::Min(K, 256)) / 256.0);
}

void UNMEntrance::Start(ANMMatchGameMode* InGM, const FNMMatchCard& Card)
{
	GM = InGM;
	UWorld* World = GM->GetWorld();
	APlayerController* PC = UGameplayStatics::GetPlayerController(GM, 0);
	TArray<const FNMCardEntrant*> CardWrestlers;
	for (const FNMCardEntrant& C : Card.Entrants)
	{
		if (C.Role == ENMCardRole::Wrestler && C.Body.IsValid())
		{
			CardWrestlers.Add(&C);
		}
	}
	if (!PC || CardWrestlers.Num() < (bStory ? 1 : 2))
	{
		return;
	}
	Arena = ANMWorldSettings::ArenaOf(GM);
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->ActorHasTag(TEXT("NMEntranceOrigin")))
		{
			Origin = It->GetActorLocation();
			bHasSet = true;
		}
		else if (It->ActorHasTag(TEXT("NMEntranceLocker")))
		{
			Origin = It->GetActorLocation();
			bHasLocker = true;
		}
		else if (It->ActorHasTag(TEXT("NMEntranceSet")))
		{
			SetActors.Add(*It);
		}
	}
	if (Arena)
	{
		bHasSet = Arena->EntranceStyle == ENMEntranceStyle::NoMercy;
	}
	bRevenge = Arena && Arena->EntranceStyle == ENMEntranceStyle::Revenge;
	if (FParse::Param(FCommandLine::Get(), TEXT("NMRevengeEntrances")) && !bRevenge)
	{
		// -NMRevengeEntrances: Revenge's entrances in an arena whose data says another style (its own Before / After parts left out)
		bRevenge = bRvProbe = true;
		bHasSet = false;
	}
	if (bRevenge)
	{
		for (TActorIterator<ANMRevengeStage> It(World); It; ++It)
		{
			RvStage = *It;
		}
		RvWalks = LoadObject<UNMRevengeWalkData>(nullptr, NMPaths::RevengeWalks, nullptr, LOAD_NoWarn);
		UE_CLOG(!RvStage, LogNMEntrance, Error, TEXT("NMENT no Revenge stage in this map (PRJAKI_ONLY=revengestages)"));
		UE_CLOG(!RvWalks, LogNMEntrance, Error, TEXT("NMENT no DA_RV_Walks (Scripts/prjaki_entrances.py, PRJAKI_ENTR_ONLY=Revenge)"));
		StepSeconds = 1.0 / 20.0;
		RvShotMask = RvLightMask = 0;
	}
	bWm2k = !bRevenge && Arena && Arena->EntranceStyle == ENMEntranceStyle::WM2000;
	if (bWm2k)
	{
		for (TActorIterator<ANMWm2kStage> It(World); It; ++It)
		{
			WmStage = *It;
		}
		WmWalks = LoadObject<UNMWm2kWalkData>(nullptr, NMPaths::Wm2kWalks, nullptr, LOAD_NoWarn);
		UE_CLOG(!WmStage, LogNMEntrance, Error, TEXT("NMENT no WrestleMania 2000 stage in this map (PRJAKI_ONLY=wm2000stages)"));
		UE_CLOG(!WmWalks, LogNMEntrance, Error, TEXT("NMENT no DA_WM_Walks (Scripts/prjaki_entrances.py, PRJAKI_ENTR_ONLY=WM2000)"));
		StepSeconds = 1.0 / 30.0;
		WmCamMask = 0;
	}
	if (const ANMRingActor* Ring = CardWrestlers[0]->Body->GetRing())
	{
		RingPlace = Ring->GetRingFrame().Transform();
	}
	const UDataTable* Assign = LoadObject<UDataTable>(nullptr, NMPaths::EntranceAssign, nullptr, LOAD_NoWarn);
	UE_CLOG(!Assign, LogNMEntrance, Error, TEXT("NMENT no DT_NM_EntranceAssign (Scripts/prjaki_entrances.py)"));
	// func_80109F88: who walks, in the card's order (FNMMatchCard::Build)
	const int32 NumEntrants = FMath::Min(CardWrestlers.Num(), NM::MaxBodies);
	Entrants.SetNum(NumEntrants);
	GuestRefereeLine = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, TEXT("txt_guest_referee"));
	StageShotsUsed = 0;
	for (int32 I = 0; I < NumEntrants; ++I)
	{
		const FNMCardEntrant& C = *CardWrestlers[I];
		ANMWrestler* W = C.Body.Get();
		Wrestlers.Add(W);
		W->SaveReelPresentation();
		W->SetActorHiddenInGame(true);
		FEntrant& E = Entrants[I];
		UAnimMontage* Walk = nullptr, * Pose = nullptr, * Taunt = nullptr;
		float Speed = 0.f;
		int32 BodyTron = 0, BodyTheme = 0;
		W->GetEntranceData(Walk, E.Idle, Pose, Taunt, Speed, BodyTron, BodyTheme, E.bVPW2);
		E.Tron = C.Tron;
		E.Music = C.Theme;
		E.ThemeCue = C.ThemeCue;
		E.bVPW2 = C.bVPW2;
		E.Taunt = Taunt;
		EntrantAnims.Add(Taunt);
		if (!bHasSet && !E.bVPW2 && (!Arena || Arena->EntranceStyle == ENMEntranceStyle::VPW2))
		{
			if (UAnimMontage* RingStand = NMMontages::Load(TEXT("A_4233")))
			{
				E.Idle = RingStand;
			}
		}
		const FString& Row = C.Row;
		// the third body walks No Mercy's stage as anyone does. VPW2's hall has two corners and two calls: there he has no walk and
		// stands in the ring when the ring is shown. A tag match: four solo entrances in match slot order
		E.Entrance = I < 2 || bHasSet || bRevenge || bWm2k || GM->MatchRules.IsTag() || (GM->MatchRules.IsThreeWay() && I < 3) ? LoadEntrance(I, Row, Assign) : nullptr;
		Entrances.Add(E.Entrance);
		if (E.Entrance)
		{
			const TArray<FNMCostumeStats>& Cs = W->GetRow().Costumes;
			E.Style = E.Entrance->StageStyle >= 0 ? E.Entrance->StageStyle : (Cs.IsValidIndex(W->GetCostume()) ? Cs[W->GetCostume()].EntranceStyle : 0);
		}
		if (E.Entrance && E.Entrance->bWearEntranceGear)
		{
			W->SetEntranceBody(true);
		}
		AttachBelt(E, W, Row);
		E.NameClip = NameClipOf(W->GetRow(), HallCorner(GM, I));
		const FString NameTex = FString::Printf(TEXT("txt_vsname_%d_%d"), ANMFrontEndGameMode::IdOfRow(Row), W->GetCostume());
		E.Name = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, NameTex);
		EntrantNames.Add(E.Name);
		UE_CLOG(!E.Name, LogNMEntrance, Error, TEXT("NMENT no name texture %s"), *NameTex);
		const FString AliasTex = FString::Printf(TEXT("txt_alias_%d_%d"), ANMFrontEndGameMode::IdOfRow(Row), W->GetCostume());
		E.Alias = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, AliasTex);
		{
			int32 Probe = -1;
			const UNMGameInstance* TitleGI = UNMGameInstance::Get(GM);
			const bool bTitleMatch = (TitleGI && TitleGI->Setup.bActive && TitleGI->Setup.Belt >= 0) || FParse::Value(FCommandLine::Get(), TEXT("NMWearBelt="), Probe);
			if (bTitleMatch)
			{
				const int32 Held = BeltFor(W, Row);
				const FString LineTex = FString::Printf(TEXT("txt_champline_%d"), Held >= 7 ? 0 : Held);
				E.Alias = Held >= 0 ? NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, LineTex) : nullptr;
				E.bChampionLine = Held >= 0;
			}
		}
		EntrantNames.Add(E.Alias);
		EntrantAnims.Add(E.Idle);
		UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(GM);
		if (Music && E.Music)
		{
			Music->LoadTrack(E.Music);
		}
		UE_LOG(LogNMEntrance, Log, TEXT("NMENT %s: entrance %s idle %s tron %d music %d cue %d"), *W->GetDisplayName(), *GetNameSafe(E.Entrance), *GetNameSafe(E.Idle), E.Tron, E.Music, E.ThemeCue);
	}
	// a single's second walks with her man on No Mercy's stage, on the walk's Second binding, and is hidden everywhere else
	for (const FNMCardEntrant& C : Card.Entrants)
	{
		{
			const int32 Side = C.Slot;
			ANMWrestler* S = C.Body.Get();
			if (C.Role != ENMCardRole::Second || !S || Side < 0 || Side >= NumEntrants || Entrants.Num() >= NM::MaxBodies)
			{
				continue;
			}
			const int32 K = Entrants.AddDefaulted();
			Wrestlers.Add(S);
			S->SaveReelPresentation();
			S->SetActorHiddenInGame(true);
			FEntrant& E = Entrants[K];
			UAnimMontage* Walk = nullptr, * Pose = nullptr, * Taunt = nullptr;
			float Speed = 0.f;
			int32 OwnTron = 0, OwnMusic = 0;
			bool bOwnVPW2 = false;
			S->GetEntranceData(Walk, E.Idle, Pose, Taunt, Speed, OwnTron, OwnMusic, bOwnVPW2);
			E.OwnWalk = Walk ? Walk->GetFName() : NAME_None;
			UAnimMontage* StagePose = S->GetSlotMontage(0xE0);
			E.OwnPose = StagePose ? StagePose->GetFName() : NAME_None;
			EntrantAnims.Add(StagePose);
			E.SecondOf = Side;
			Entrants[Side].Second = K;
			EntrantAnims.Add(E.Idle);
			EntrantAnims.Add(Walk);
			const FString Row = C.Row;
			const UNMEntranceAsset* Own = bHasSet || bRevenge || bWm2k ? LoadEntrance(S->GetSlot(), Row, Assign) : nullptr;
			E.RvOwn = bRevenge || bWm2k ? Own : nullptr;
			if (Own)
			{
				Entrances.Add(Own);
			}
			if (Own && Own->bWearEntranceGear)
			{
				S->SetEntranceBody(true);
			}
			const FString WithTex = FString::Printf(TEXT("txt_with_%d_%d"), ANMFrontEndGameMode::IdOfRow(Row), S->GetCostume());
			Entrants[Side].With = bStory || bRevenge || bWm2k ? nullptr : NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, WithTex);
			EntrantNames.Add(Entrants[Side].With);
			UE_CLOG(!Entrants[Side].With && !bStory && !bRevenge && !bWm2k, LogNMEntrance, Error, TEXT("NMENT no WITH line %s (nm_frontend_export.py --withlines)"), *WithTex);
			UE_LOG(LogNMEntrance, Log, TEXT("NMENT %s walks with %s: walk %s idle %s"), *S->GetDisplayName(), *Wrestlers[Side]->GetDisplayName(), *E.OwnWalk.ToString(),
				*GetNameSafe(E.Idle));
		}
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Nobody = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	Camera = World->SpawnActor<ANMEntranceCamera>(ANMEntranceCamera::StaticClass(), FTransform::Identity, Params);
	UCameraComponent* C = Camera->GetCameraComponent();
	NMNeutralPostProcess(C->PostProcessSettings);
	C->PostProcessBlendWeight = 1.f;
	PC->SetViewTarget(Camera);
	if (bHasSet || bWm2k)
	{
		if (UMaterialInterface* TintParent = LoadObject<UMaterialInterface>(nullptr, NMPaths::StageTintMaterial, nullptr, LOAD_NoWarn))
		{
			TintMat = UMaterialInstanceDynamic::Create(TintParent, this);
			C->PostProcessSettings.AddBlendable(TintMat, 0.f);
		}
		UE_CLOG(!TintMat, LogNMEntrance, Error, TEXT("NMENT no M_NM_StageTint (Scripts/prjaki_arenas.py)"));
	}
	Events = World->SpawnActor<ANMEntranceEvents>(ANMEntranceEvents::StaticClass(), FTransform::Identity, Params);
	Events->Entrance = this;
	Widget = CreateWidget<UNMEntranceWidget>(PC, UNMEntranceWidget::StaticClass());
	if (Widget)
	{
		Widget->AddToViewport(40);
	}
	bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
	bLogPelvis = FParse::Param(FCommandLine::Get(), TEXT("NMEntPelvis"));
	{
		FString Frames;
		TArray<FString> F;
		if (FParse::Value(FCommandLine::Get(), TEXT("NMEntFrames="), Frames, false) && Frames.ParseIntoArray(F, TEXT(",")) > 0)
		{
			FrameShotDir = F[0];
			FrameShotFirst = F.IsValidIndex(1) ? FCString::Atoi(*F[1]) : 0;
			FrameShotLast = F.IsValidIndex(2) ? FCString::Atoi(*F[2]) : MAX_int32;
			FrameShotCount = 0;
		}
	}
	FString CmdList;
	TArray<FString> Parts;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMEntCmds="), CmdList, false) && CmdList.ParseIntoArray(Parts, TEXT(";")) > 0)
	{
		for (const FString& CmdPart : Parts)
		{
			FString At, Cmd;
			if (CmdPart.Split(TEXT(":"), &At, &Cmd))
			{
				ProbeCmds.Emplace(FCString::Atoi(*At), Cmd.Replace(TEXT("~"), TEXT(" ")));
			}
		}
	}
	// the title card plays before the first ring orbit; not in a scene's hand-off, nor on a rematch.
	// -NMTitleCard=<t> / -NMWearBelt=<t> give a direct boot a title; -NMNoTitleCard leaves it out
	CardTitle = -1;
	if (!bStory && !bRematch && !FParse::Param(FCommandLine::Get(), TEXT("NMNoTitleCard")))
	{
		int32 ProbeTitle = -1;
		CardTitle = Card.Belt;
		if (CardTitle < 0 && !FParse::Value(FCommandLine::Get(), TEXT("NMTitleCard="), ProbeTitle))
		{
			FParse::Value(FCommandLine::Get(), TEXT("NMWearBelt="), ProbeTitle);
		}
		CardTitle = CardTitle >= 0 ? CardTitle : ProbeTitle;
		if (CardTitle > 6)
		{
			UE_LOG(LogNMEntrance, Warning, TEXT("NMENT title %d at stake has no title card (D_80103148 holds titles 0..6)"), CardTitle);
			CardTitle = -1;
		}
	}
	bActive = true;
	MusicFade = bHasSet || bWm2k ? 0 : bRevenge ? 8 : 32;
	BuildSteps();
	BeginStep(0);
}

void UNMEntrance::SpawnPlayers(APlayerController* PC)
{
	UWorld* World = GM->GetWorld();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Nobody = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	Camera = World->SpawnActor<ANMEntranceCamera>(ANMEntranceCamera::StaticClass(), FTransform::Identity, Params);
	UCameraComponent* C = Camera->GetCameraComponent();
	NMNeutralPostProcess(C->PostProcessSettings);
	C->PostProcessBlendWeight = 1.f;
	PC->SetViewTarget(Camera);
	Events = World->SpawnActor<ANMEntranceEvents>(ANMEntranceEvents::StaticClass(), FTransform::Identity, Params);
	Events->Entrance = this;
	Widget = CreateWidget<UNMEntranceWidget>(PC, UNMEntranceWidget::StaticClass());
	if (Widget)
	{
		Widget->AddToViewport(40);
	}
}

void UNMEntrance::StartAfterMatch(ANMMatchGameMode* InGM, const FNMEntrancePart& InPart, ANMWrestler* Winner, UObject* Host, const FLinearColor& Cover)
{
	// the same player as the entrances', for one part played after the decision. Every body of the match is an entrant (by slot),
	// the winner is Who; the match's music, crowd and HUD stay the match's
	GM = InGM;
	APlayerController* PC = UGameplayStatics::GetPlayerController(GM, 0);
	if (!PC || !Winner || InPart.Sequences.Num() == 0)
	{
		UE_LOG(LogNMEntrance, Error, TEXT("NMENT after match: nothing to play (%s, %d sequences)"), *GetNameSafe(Winner), InPart.Sequences.Num());
		return;
	}
	Arena = ANMWorldSettings::ArenaOf(GM);
	bHasSet = false;
	bAfterMatch = true;
	AfterPart = InPart;
	AfterHost = Host;
	if (const ANMRingActor* Ring = Winner->GetRing())
	{
		RingPlace = Ring->GetRingFrame().Transform();
	}
	for (int32 I = 0; I < NM::MaxBodies; ++I)
	{
		ANMWrestler* W = GM->GetWrestler(I);
		if (!W)
		{
			break;
		}
		Wrestlers.Add(W);
		FEntrant& E = Entrants.AddDefaulted_GetRef();
		if (W == Winner)
		{
			Who = I;
			UAnimMontage* Walk = nullptr, * Pose = nullptr, * Taunt = nullptr;
			float Speed = 0.f;
			int32 Tron = 0, Music = 0;
			bool bVPW2 = false;
			W->GetEntranceData(Walk, E.Idle, Pose, Taunt, Speed, Tron, Music, bVPW2);
			E.Taunt = Taunt;
			EntrantAnims.Add(E.Idle);
			EntrantAnims.Add(Taunt);
		}
		E.bShown = !W->IsHidden();
	}
	bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
	bLogPelvis = FParse::Param(FCommandLine::Get(), TEXT("NMEntPelvis"));
	SpawnPlayers(PC);
	FadeColor = Cover;
	FadeFrom = FadeTo = Cover.A;
	FadeLength = 1;
	FadeUpdates = 1;
	bActive = true;
	Steps.Add({ &AfterPart, Who, true });
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT after match: %s, %d sequences, the winner %s (slot %d)%s%s"), *UEnum::GetValueAsString(AfterPart.Kind),
		AfterPart.Sequences.Num(), *Winner->GetDisplayName(), Who, AfterPart.bOnlyEntrant ? TEXT(", only him on show") : TEXT(""), AfterPart.bNoSkip ? TEXT(", no skip") : TEXT(""));
	BeginStep(0);
}

void UNMEntrance::SetSceneTextBitmap(const FString& What, UTexture2D* Bitmap, float Height)
{
	FSceneBitmap& B = SceneBitmaps.FindOrAdd(What);
	B.Bitmap = Bitmap;
	B.Height = Height;
	if (Bitmap)
	{
		SceneBitmapRefs.AddUnique(Bitmap);
	}
}

void UNMEntrance::PresentSceneTexts()
{
	int32 Slot = 0;
	for (const FSceneText& T : SceneTexts)
	{
		const ANMSequenceText* A = T.Actor.Get();
		if (!A || !SceneBitmaps.Contains(T.What) || Slot >= 2)
		{
			continue;
		}
		const FSceneBitmap* B = SceneBitmaps.Find(T.What);
		UTexture2D* Tex = B ? B->Bitmap.Get() : nullptr;
		if (Widget)
		{
			const float H0 = Tex ? (B->Height > 0.f ? B->Height : float(Tex->GetSizeY())) : 0.f;
			const float W = Tex ? H0 * float(Tex->GetSizeX()) / FMath::Max(1.f, float(Tex->GetSizeY())) * A->Scale : 0.f;
			const float H = H0 * A->Scale * A->Stretch;
			Widget->SetSceneText(Slot, Tex, A->X, A->FromTop > 0.5f ? A->Y : A->Y - H * 0.5f, W, H, A->Alpha / 255.f);
		}
		++Slot;
	}
}

void UNMEntrance::EventHideOthers()
{
	ShowOnly(Who);
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT only the entrant on show (slot %d) at update %d"), Who, Updates);
}

void UNMEntrance::EventEndMatchAudio()
{
	if (INMSequenceHost* H = Cast<INMSequenceHost>(AfterHost.Get()))
	{
		H->SequenceEndMatchAudio();
	}
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT end-of-match audio at update %d"), Updates);
}

void UNMEntrance::EventShowLine(int32 Line, int32 Sfx)
{
	if (INMSequenceHost* H = Cast<INMSequenceHost>(AfterHost.Get()))
	{
		H->SequenceLine(Line, Sfx);
	}
}

void UNMEntrance::EventPlaySlot(int32 Slot)
{
	FEntrant& E = Entrants[Who];
	UAnimMontage* Anim = Wrestlers[Who]->GetSlotMontage(Slot);
	if (!Anim)
	{
		UE_LOG(LogNMEntrance, Warning, TEXT("NMENT %s has nothing in slot 0x%X: the part ends"), *Wrestlers[Who]->GetDisplayName(), Slot);
		bPendingNext = true;
		return;
	}
	EntrantAnims.AddUnique(Anim);
	E.bTaunting = true;
	E.Section = nullptr;
	Play(E, Anim, false, 0);
	E.Rate = 1.f;
	E.bSounds = true;
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT %s plays slot 0x%X: %s, at update %d"), *Wrestlers[Who]->GetDisplayName(), Slot, *Anim->GetName(), Updates);
}

void UNMEntrance::EventLetterbox(int32 Top, int32 Bottom)
{
	if (Widget)
	{
		Widget->SetLetterbox(Top, Bottom);
	}
}

void UNMEntrance::StepAfterMatchSkip(int32 Pressed)
{
	// a Victory part's own skip rule: nothing (Can't Skip), or from Skip From on A, B or Start jumps it to Skip To; the events
	// between are not played
	if (AfterPart.bNoSkip || AfterPart.SkipTo <= 0 || !PartSeq || !PartSeq->Active())
	{
		return;
	}
	const bool bButton = (Pressed & (int32(ENMButton::A) | int32(ENMButton::B) | int32(ENMButton::Start))) != 0;
	if (!bButton || PartSeq->Time < double(AfterPart.SkipFrom) || PartSeq->Time >= double(AfterPart.SkipTo))
	{
		return;
	}
	PartSeq->Time = double(AfterPart.SkipTo);
	PartSeq->Evaluated = PartSeq->Time;
	PartSeq->Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime::FromDecimal(PartSeq->Time), EUpdatePositionMethod::Jump));
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT skip: the part jumps to update %d at update %d"), AfterPart.SkipTo, Updates);
}

void UNMEntrance::StepCard(bool bStart, bool bSkip)
{
	if (!PartSeq || !PartSeq->Active() || !Steps.IsValidIndex(StepIndex))
	{
		return;
	}
	const FNMEntrancePart& P = *Steps[StepIndex].Source;
	const int32 U = FMath::FloorToInt(PartSeq->Time + 0.5) + 1;
	if (CardEndAt < 0 && P.SkipTo > 0)
	{
		const bool bPress = (bStart || bSkip) && U >= P.SkipFrom && U < P.SkipTo;
		if (bPress || U >= P.SkipTo - 1)
		{
			const int32 WhiteUpdates = FMath::Max(1, PartSeq->Length - 1 - P.SkipTo);
			CardFadeAt = U + 1;
			CardEndAt = CardFadeAt + WhiteUpdates + 1;
			bCardStart = bPress && bStart && P.bStartEndsEntrances;
			UE_LOG(LogNMEntrance, Log, TEXT("NMENT title card: %s at its update %d (update %d): the white from %d, the next part at %d"),
				bPress ? (bStart ? TEXT("Start") : TEXT("A / B")) : TEXT("the timer"), U, Updates, CardFadeAt, CardEndAt);
		}
	}
	if (U == CardFadeAt)
	{
		EventFade(FLinearColor::White, 0.f, 1.f, FMath::Max(1, CardEndAt - CardFadeAt - 1));
	}
	if (CardEndAt >= 0 && U >= CardEndAt)
	{
		UE_LOG(LogNMEntrance, Log, TEXT("NMENT title card done at its update %d (update %d)%s"), U, Updates, bCardStart ? TEXT(": Start, no entrances") : TEXT(""));
		if (bCardStart)
		{
			Finish();
		}
		else
		{
			bPendingNext = true;
		}
	}
}

void UNMEntrance::PresentCard()
{
	for (int32 I = 0; I < UNMEntranceWidget::NumCardSprites; ++I)
	{
		const ANMSequenceText* A = CardSprites.IsValidIndex(I) ? CardSprites[I].Actor.Get() : nullptr;
		UTexture2D* Tex = nullptr;
		if (A && A->Alpha > 0.f && A->Frames.Num() > 0)
		{
			Tex = A->Frames[FMath::Clamp(FMath::FloorToInt(A->Frame + 0.5f), 0, A->Frames.Num() - 1)];
		}
		if (Widget)
		{
			Widget->SetCardSprite(I, Tex, A ? A->X : 0.f, A ? A->Y : 0.f, A ? A->Width : 0.f, A ? A->Height : 0.f, A ? A->Angle : 0.f);
		}
	}
	UE_CLOG(bLog && CardSprites.Num() > UNMEntranceWidget::NumCardSprites, LogNMEntrance, Warning, TEXT("NMENT title card: %d sprites, %d drawn"), CardSprites.Num(),
		UNMEntranceWidget::NumCardSprites);
}

void UNMEntrance::EndCard()
{
	for (int32 I = 0; Widget && I < UNMEntranceWidget::NumCardSprites; ++I)
	{
		Widget->SetCardSprite(I, nullptr, 0.f, 0.f, 0.f, 0.f, 0.f);
	}
	if (Widget)
	{
		Widget->SetCardUnder(0.f);
	}
	for (ANMSequenceText* T : CardSpriteActors)
	{
		if (T)
		{
			T->Destroy();
		}
	}
	CardSpriteActors.Reset();
	CardSprites.Reset();
}

const UNMEntranceAsset* UNMEntrance::LoadEntrance(int32 Slot, const FString& Row, const UDataTable* Assign) const
{
	const ENMEntranceStyle Style = bRvProbe ? ENMEntranceStyle::Revenge : Arena ? Arena->EntranceStyle : bHasSet ? ENMEntranceStyle::NoMercy : ENMEntranceStyle::VPW2;
	const TCHAR* Folder = NMEntranceStyleFolder(Style);
	FString Over;   // -NMEntr1=<entrance>
	if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("NMEntr%d="), Slot + 1), Over))
	{
		return NMAssetIndex::Load<UNMEntranceAsset>(NMAssetIndex::EKind::Entrances, NMAssetIndex::EntranceKey(Folder, TEXT("DA_Entrance_") + Over));
	}
	const FNMEntranceAssign* Rec = Assign ? Assign->FindRow<FNMEntranceAssign>(*Row, TEXT("NMEntrance"), false) : nullptr;
	const UNMEntranceAsset* Asset = Rec ? Rec->For(Style).LoadSynchronous() : nullptr;
	if (!Asset)
	{
		// no entrance of this style: in VPW2's hall its Standard one, in RAW is WAR Kobashi's walk, in a Def Jam arena his taunt, in a
		// Revenge arena Revenge's Standard walk
		const TCHAR* Fallback = Style == ENMEntranceStyle::DefJam ? TEXT("Taunt") : Style == ENMEntranceStyle::NoMercy ? TEXT("Kobashi") : TEXT("Standard");
		UE_LOG(LogNMEntrance, Warning, TEXT("NMENT %s has no entrance of this style in DT_NM_EntranceAssign: DA_Entrance_%s"), *Row, Fallback);
		Asset = NMAssetIndex::Load<UNMEntranceAsset>(NMAssetIndex::EKind::Entrances, NMAssetIndex::EntranceKey(Folder, FString(TEXT("DA_Entrance_")) + Fallback));
	}
	UE_CLOG(Asset && Asset->Style != Style, LogNMEntrance, Error, TEXT("NMENT %s is the wrong style for this arena"), *Asset->GetName());
	return Asset && Asset->Style == Style ? Asset : nullptr;
}

void UNMEntrance::StartStory(ANMMatchGameMode* InGM, const FNMMatchCard& Card, bool bPair, const TArray<int32>& Belts)
{
	bStory = true;
	bStoryPair = bPair;
	int32 I = 0;
	for (const FNMCardEntrant& C : Card.Entrants)
	{
		if (C.Body.IsValid())
		{
			StoryBelts.Add(C.Body.Get(), Belts.IsValidIndex(I) ? Belts[I] : -1);
		}
		++I;
	}
	Start(InGM, Card);
	if (!bActive)
	{
		return;
	}
	if (bStoryPair && Entrants.IsValidIndex(1) && Wrestlers.IsValidIndex(1))
	{
		Entrants[0].With = nullptr;
		AttachBelt(Entrants[1], Wrestlers[1], Card.Entrants.IsValidIndex(1) ? Card.Entrants[1].Row : FString());
	}
	EventStartTheme();
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT scene hand-off: %s%s, %d parts"), Wrestlers.Num() ? *Wrestlers[0]->GetDisplayName() : TEXT("-"),
		bStoryPair && Wrestlers.Num() > 1 ? *(TEXT(" and ") + Wrestlers[1]->GetDisplayName()) : TEXT(""), Steps.Num());
}

void UNMEntrance::PlaceStoryPair()
{
	// the same path at x +50 and -50, so the second stands 100 to the first's drawn +x in the stage's frame
	if (!bStory || !bStoryPair || !Wrestlers.IsValidIndex(1) || !Entrants.IsValidIndex(1) || !Entrants[1].bShown)
	{
		return;
	}
	const FTransform T = Wrestlers[0]->GetActorTransform();
	Wrestlers[1]->SetActorLocationAndRotation(T.GetLocation() + FVector(100.f, 0.f, 0.f), T.GetRotation());
}

void UNMEntrance::BuildSteps()
{
	if (bStory)
	{
		if (Entrants.Num() > 0 && Entrants[0].Entrance)
		{
			for (const FNMEntrancePart& P : Entrants[0].Entrance->Parts)   // the asset outlives the hand-off: Entrances holds it
			{
				if ((P.Kind == ENMEntrancePartKind::Stage || P.Kind == ENMEntrancePartKind::Pose || P.Kind == ENMEntrancePartKind::Ramp) && P.Sequences.Num() > 0)
				{
					Steps.Add({ &P, 0, false });
				}
			}
		}
		UE_LOG(LogNMEntrance, Log, TEXT("NMENT %d parts to play (a scene's hand-off)"), Steps.Num());
		return;
	}
	if (CardTitle >= 0)
	{
		const FString Name = FString::Printf(TEXT("DA_TitleCard_%d"), CardTitle);
		TitleCardAsset = LoadObject<UNMEntranceAsset>(nullptr, *NMPaths::Object(NMPaths::TitleCards, *Name), nullptr, LOAD_NoWarn);
		UE_CLOG(!TitleCardAsset, LogNMEntrance, Error, TEXT("NMENT no %s (PRJAKI_ONLY=titlecard: Scripts/prjaki_title_cards.py)"), *Name);
		if (TitleCardAsset)
		{
			for (const FNMEntrancePart& P : TitleCardAsset->Parts)
			{
				if (P.Sequences.Num() > 0)
				{
					Steps.Add({ &P, -1, false });
				}
			}
		}
		UE_LOG(LogNMEntrance, Log, TEXT("NMENT title card %d (%s)"), CardTitle, *GetNameSafe(TitleCardAsset));
	}
	if (Arena && !bRvProbe)
	{
		for (const FNMEntrancePart& P : Arena->BeforeEntrances)
		{
			if (P.Sequences.Num() > 0)
			{
				Steps.Add({ &P, -1, false });
			}
		}
	}
	// slot 0 picks first on the select screen, so he comes out first
	for (int32 I = 0; I < Entrants.Num(); ++I)
	{
		if (!Entrants[I].Entrance || (bRevenge && GM && GM->MatchRules.IsTag() && (I & 1) && Entrants[I - 1].Entrance))
		{
			continue;
		}
		if (bWm2k && (I & 1) && WmCompanionOf(I - 1) == I)
		{
			continue;
		}
		for (const FNMEntrancePart& P : Entrants[I].Entrance->Parts)
		{
			const bool bLeftOut = (P.Kind == ENMEntrancePartKind::Tron && Entrants[I].Tron == 0) || (P.Kind == ENMEntrancePartKind::Backstage && !bHasLocker);
			const FNMEntrancePart* Use = P.Kind == ENMEntrancePartKind::Intro && Arena && Arena->OwnIntro.Sequences.Num() > 0 ? &Arena->OwnIntro : &P;
			const int32* ByTron = Arena ? Arena->RingOrbitTronVariants.Find(Entrants[I].Tron) : nullptr;
			const int32 Orbit = (ByTron ? *ByTron : Entrants[I].Style) & 0x70;
			const FNMEntrancePart* Variant = P.Kind == ENMEntrancePartKind::Intro && Arena && Orbit ? Arena->RingOrbitVariants.Find(Orbit) : nullptr;
			if (Variant && Variant->Sequences.Num() > 0)
			{
				Use = Variant;
			}
			if (!bLeftOut && Use->Sequences.Num() > 0)
			{
				Steps.Add({ Use, I, false });
			}
		}
	}
	if (Arena && !bRvProbe)
	{
		for (const FNMEntrancePart& P : Arena->AfterEntrances)
		{
			if (P.Sequences.Num() > 0)
			{
				Steps.Add({ &P, P.bEachWrestler ? 0 : -1, true });
				const int32 Each = GM && (GM->GetRumble() || GM->MatchRules.IsTag()) ? Entrants.Num() : GM && GM->MatchRules.IsThreeWay() ? FMath::Min(3, Entrants.Num()) : 2;
				for (int32 I = 1; P.bEachWrestler && I < Each; ++I)
				{
					Steps.Add({ &P, I, true });
				}
			}
		}
	}
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT %d parts to play"), Steps.Num());
}

void UNMEntrance::ShowSet(bool bShow)
{
	for (const TWeakObjectPtr<AActor>& A : SetActors)
	{
		if (A.IsValid())
		{
			A->SetActorHiddenInGame(!bShow);
		}
	}
}

int32 UNMEntrance::BeltFor(const ANMWrestler* W, const FString& Row) const
{
	if (bStory)
	{
		const int32* B = StoryBelts.Find(TWeakObjectPtr<const ANMWrestler>(W));
		const int32 Story = B ? *B : -1;
		return Story < 0 || Story >= UNMSaveGame::NumTitles ? -1 : Story == 0 && ANMFrontEndGameMode::IdOfRow(Row) == 2 ? 7 : Story;
	}
	UNMGameInstance* GI = UNMGameInstance::Get(GM);
	int32 Probe = -1;   // -NMWearBelt=<title 0..6> makes the first entrant that title's holder
	if (W && W->GetSlot() == 0 && FParse::Value(FCommandLine::Get(), TEXT("NMWearBelt="), Probe) && Probe >= 0 && Probe < UNMSaveGame::NumTitles)
	{
		return Probe == 0 && ANMFrontEndGameMode::IdOfRow(Row) == 2 ? 7 : Probe;
	}
	// a Championship chapter: the story's belts, whoever the saved champion is (-NMBeltCarried<slot>=)
	int32 Story = -1;
	if (W && GM && GM->GetStoryBelt(W->GetSlot(), Story))
	{
		return Story < 0 || Story >= UNMSaveGame::NumTitles ? -1 : Story == 0 && ANMFrontEndGameMode::IdOfRow(Row) == 2 ? 7 : Story;
	}
	if (!W || !GI || !GI->Setup.bActive || GI->Setup.Belt < 0 || GI->Setup.Belt >= UNMSaveGame::NumTitles || !GI->GetSave())
	{
		return -1;
	}
	const int32 Belt = GI->Setup.Belt;
	const FNMChampion& C = GI->Champion(Belt);
	const bool bHolder = (!C.Row.IsEmpty() && C.Row == Row && C.Costume == W->GetCostume())
		|| (Belt == 1 && !C.PartnerRow.IsEmpty() && C.PartnerRow == Row && C.PartnerCostume == W->GetCostume());
	if (!bHolder)
	{
		return -1;
	}
	// the World title: 7 (the skull belt) for wrestler id 2; NM's 8 is an edit wrestler's and never comes up in the port
	return Belt == 0 && ANMFrontEndGameMode::IdOfRow(Row) == 2 ? 7 : Belt;
}

void UNMEntrance::AttachBelt(FEntrant& E, ANMWrestler* W, const FString& Row)
{
	E.Belt = AttachBeltTo(W, BeltFor(W, Row), Row);
}

UStaticMeshComponent* UNMEntrance::AttachBeltTo(ANMWrestler* W, int32 Belt, const FString& Row)
{
	USkeletalMeshComponent* Body = W ? W->GetBodyMesh() : nullptr;
	if (Belt < 0 || !Body)
	{
		return nullptr;
	}
	static const int32 TitleTex[9] = { 0x27, 0x29, 0x2B, 0x2D, 0x2F, 0x35, 0x31, 0x33, 0x37 };
	UStaticMesh* Model = BeltModel(ANMFrontEndGameMode::IdOfRow(Row), W->GetCostume());
	const FString MeshName = Model ? Model->GetName() : FString(TEXT("the belt model"));
	const FString MatName = FString::Printf(TEXT("nm_tex_%04X"), TitleTex[FMath::Clamp(Belt, 0, 8)]);
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *NMPaths::Object(NMPaths::BeltMaterials, *MatName), nullptr, LOAD_NoWarn);
	const FName Bone(TEXT("chest"));
	if (!Model || !Mat || Body->GetBoneIndex(Bone) == INDEX_NONE)
	{
		UE_LOG(LogNMEntrance, Error, TEXT("NMENT %s holds belt %d but %s / %s / the chest bone is missing (Scripts/prjaki_import.py belts)"), *W->GetDisplayName(), Belt, *MeshName, *MatName);
		return nullptr;
	}
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(W, MakeUniqueObjectName(W, UStaticMeshComponent::StaticClass(), TEXT("EntranceBelt")));
	Comp->SetStaticMesh(Model);
	Comp->SetMaterial(0, Mat);
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetRenderCustomDepth(true);
	Comp->SetCustomDepthStencilValue(1);
	// his mesh's own socket when it has one (moved per character in the Skeletal Mesh editor), else NM's place on the chest
	const USkeletalMesh* Asset = Body->GetSkeletalMeshAsset();
	const bool bSocket = Asset && Asset->FindSocket(BeltSocket);
	Comp->SetupAttachment(Body, bSocket ? BeltSocket : Bone);
	Comp->RegisterComponent();
	Comp->SetRelativeTransform(bSocket ? FTransform::Identity : BeltDefault(Asset));
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT %s walks out with belt %d (%s, %s)"), *W->GetDisplayName(), Belt, *MeshName,
		bSocket ? TEXT("his mesh's NM_Belt socket") : TEXT("NM's chest place: his mesh has no NM_Belt socket"));
	return Comp;
}

const FName UNMEntrance::BeltSocket(TEXT("NM_Belt"));

FTransform UNMEntrance::BeltDefault(const USkeletalMesh* Mesh)
{
	// the belt is a child of his chest part with an identity transform: on the rig, the chest's reference pose with NM's chest pivot
	// taken off, as the held props' grip (ANMObject::GripRelative)
	FTransform RefComp = FTransform::Identity;
	if (Mesh && Mesh->GetSkeleton())
	{
		const FReferenceSkeleton& Ref = Mesh->GetSkeleton()->GetReferenceSkeleton();
		for (int32 B = Ref.FindBoneIndex(TEXT("chest")); B != INDEX_NONE; B = Ref.GetParentIndex(B))
		{
			RefComp = RefComp * Ref.GetRefBonePose()[B];
		}
	}
	const FVector FromPivot(0.f, 0.f, -35.f);
	return FTransform(FQuat::Identity, RefComp.GetLocation() + FromPivot) * RefComp.Inverse();
}

UStaticMesh* UNMEntrance::BeltModel(int32 WrestlerId, int32 Costume)
{
	const UNMAkiLibrary* Lib = nullptr;
	int32 BodyType = -1;
	if (const UNMRosterData* Roster = UNMRosterData::Get())
	{
		for (const TSoftObjectPtr<UNMWrestlerData>& Soft : Roster->Wrestlers)
		{
			const UNMWrestlerData* W = Soft.LoadSynchronous();
			if (W && W->Attributes.WrestlerId == WrestlerId)
			{
				BodyType = W->Attributes.AkiBodyType(Costume, &Lib);
				break;
			}
		}
	}
	if (!Lib)
	{
		static const TSoftObjectPtr<UNMAkiLibrary> NM{ FSoftObjectPath(NMPaths::AkiLibrary) };
		Lib = NM.LoadSynchronous();
		BodyType = 1;
	}
	if (!Lib || !Lib->Tables.BodyTypes.IsValidIndex(BodyType))
	{
		return nullptr;
	}
	const FString Name = FString::Printf(TEXT("Belt_Model_%04X_mesh"), Lib->Tables.BodyTypes[BodyType].BeltModel);
	return LoadObject<UStaticMesh>(nullptr, *NMPaths::Object(NMPaths::BeltMeshes, *Name), nullptr, LOAD_NoWarn);
}

TArray<USkeletalMesh*> UNMEntrance::AddBeltSockets()
{
	TArray<USkeletalMesh*> Changed;
#if WITH_EDITOR
	const UNMRosterData* Roster = UNMRosterData::Get();
	if (!Roster)
	{
		return Changed;
	}
	auto Add = [&Changed](const TSoftObjectPtr<USkeletalMesh>& Soft, UStaticMesh* Preview)
	{
		USkeletalMesh* M = Soft.IsNull() ? nullptr : Soft.LoadSynchronous();
		if (!M || M->FindSocket(BeltSocket) || !M->GetSkeleton() || M->GetSkeleton()->GetReferenceSkeleton().FindBoneIndex(TEXT("chest")) == INDEX_NONE)
		{
			return;
		}
		const FTransform At = BeltDefault(M);
		USkeletalMeshSocket* S = NewObject<USkeletalMeshSocket>(M);
		S->SocketName = BeltSocket;
		S->BoneName = TEXT("chest");
		S->RelativeLocation = At.GetLocation();
		S->RelativeRotation = At.Rotator();
		S->RelativeScale = FVector::OneVector;
		M->Modify();
		M->AddSocket(S, false);
		if (Preview)
		{
			M->GetPreviewAttachedAssetContainer().AddAttachedObject(Preview, BeltSocket);
		}
		M->MarkPackageDirty();
		Changed.AddUnique(M);
	};
	for (const TSoftObjectPtr<UNMWrestlerData>& Soft : Roster->Wrestlers)
	{
		const UNMWrestlerData* W = Soft.LoadSynchronous();
		if (!W)
		{
			continue;
		}
		const FNMWrestlerRow& R = W->Attributes;
		const int32 Id = ANMFrontEndGameMode::IdOfRow(Soft.GetAssetName().RightChop(3));
		Add(R.Mesh, BeltModel(Id, 0));
		for (int32 C = 0; C < R.Costumes.Num(); ++C)
		{
			Add(R.Costumes[C].Mesh, BeltModel(Id, C));
			Add(R.Costumes[C].EntranceMesh, BeltModel(Id, C));
		}
	}
#endif
	return Changed;
}

ULevelSequence* UNMEntrance::SidedSequence(ULevelSequence* Seq, int32 Slot, bool& bTwin) const
{
	bTwin = false;
	if (!Seq || Slot < 0 || MirrorFor(Slot).GetRotation().IsIdentity() || !Seq->GetName().EndsWith(TEXT("_S0")))
	{
		return Seq;
	}
	const FString Path = Seq->GetPathName();
	const FString Package = FPackageName::ObjectPathToPackageName(Path);
	const FString Twin = Package.LeftChop(1) + TEXT("1");
	if (!FPackageName::DoesPackageExist(Twin))
	{
		return Seq;
	}
	ULevelSequence* Far = LoadObject<ULevelSequence>(nullptr, *(Twin + TEXT(".") + FPackageName::GetShortName(Twin)), nullptr, LOAD_NoWarn);
	bTwin = Far != nullptr;
	return Far ? Far : Seq;
}

FTransform UNMEntrance::MirrorFor(int32 Slot) const
{
	// the corners are a half turn apart: whoever starts on the +x side (a single's slot 1, team B, a triple threat's slot 2, a
	// Rumble's slots 2 and 3) takes the far one
	const FNMStartSpot* StartSpot = GM && GM->GetRumble() && GM->GetStartData() ? GM->GetStartData()->Find(Slot + 1) : nullptr;
	const bool bFar = StartSpot ? StartSpot->Position.X > 0.f : GM && GM->MatchRules.IsTag() ? Slot >= 2 : GM && GM->MatchRules.IsThreeWay() ? Slot == 2 : Slot == 1;
	return bFar ? FTransform(FRotator(0.f, 180.f, 0.f)) : FTransform::Identity;
}

bool UNMEntrance::StartSeq(FNMEntranceSeq& S, ULevelSequence* Seq, const FTransform& TransformOrigin, double StartTime)
{
	StopSeq(S);
	if (!Seq)
	{
		UE_LOG(LogNMEntrance, Error, TEXT("NMENT no sequence (Scripts/prjaki_entrances.py)"));
		return false;
	}
	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bDisableCameraCuts = true;
	Settings.FinishCompletionStateOverride = EMovieSceneCompletionModeOverride::ForceKeepState;
	ALevelSequenceActor* SeqActor = nullptr;
	S.Player = ULevelSequencePlayer::CreateLevelSequencePlayer(GM, Seq, Settings, SeqActor);
	S.Seq = Seq;
	S.Actor = SeqActor;
	if (!S.Player || !SeqActor)
	{
		UE_LOG(LogNMEntrance, Error, TEXT("NMENT can't play %s"), *Seq->GetName());
		return false;
	}
	SeqActor->bOverrideInstanceData = true;
	if (UDefaultLevelSequenceInstanceData* Data = Cast<UDefaultLevelSequenceInstanceData>(SeqActor->DefaultInstanceData))
	{
		Data->TransformOrigin = TransformOrigin;
	}
	UMovieScene* Scene = Seq->GetMovieScene();
	for (auto& Track : S.AnimTrack)
	{
		Track = nullptr;
	}
	const auto Bind = [&](const FGuid& Guid, const FString& BindingName)
	{
		AActor* To = nullptr;
		int32 Slot = -1;
		if (BindingName == TEXT("Camera")) { To = Camera; }
		else if (BindingName == TEXT("Events")) { To = Events; }
		else if (BindingName == TEXT("Entrant")) { Slot = Who; }
		else if (BindingName == TEXT("Slot0")) { Slot = 0; }
		else if (BindingName == TEXT("Slot1")) { Slot = GM && (GM->MatchRules.IsTag() || GM->MatchRules.IsThreeWay()) ? 2 : 1; }
		else if (BindingName == TEXT("Second"))
		{
			Slot = Entrants.IsValidIndex(Who) ? Entrants[Who].Second : -1;
			To = Slot < 0 ? Nobody.Get() : nullptr;
			if (Slot >= 0)
			{
				Entrants[Slot].bShown = true;
				Wrestlers[Slot]->SetActorHiddenInGame(false);
			}
		}
		else if (BindingName.StartsWith(TEXT("Text_")))
		{
			const FMovieSceneSpawnable* Sp = Scene->FindSpawnable(Guid);
			const ANMSequenceText* Tmpl = Sp ? Cast<ANMSequenceText>(Sp->GetObjectTemplate()) : nullptr;
			FActorSpawnParameters TextParams;
			TextParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ANMSequenceText* T = GM->GetWorld()->SpawnActor<ANMSequenceText>(ANMSequenceText::StaticClass(), FTransform::Identity, TextParams);
			const ANMSequenceText* Custom = nullptr;
			if (!Tmpl)
			{
				FMovieSceneBindingReferences* Refs = const_cast<FMovieSceneBindingReferences*>(Seq->GetBindingReferences());
				UMovieSceneSpawnableBindingBase* Spawnable = Refs ? Cast<UMovieSceneSpawnableBindingBase>(Refs->GetCustomBinding(Guid, 0)) : nullptr;
				Custom = Spawnable ? Cast<ANMSequenceText>(Spawnable->GetObjectTemplate()) : nullptr;
				Custom = Custom && Custom->Style == ENMSequenceTextStyle::Sprite ? Custom : nullptr;
			}
			if (Custom)
			{
				Tmpl = Custom;
			}
			if (T)
			{
				T->Style = Tmpl ? Tmpl->Style : ENMSequenceTextStyle::Plain;
				if (T->Style == ENMSequenceTextStyle::Sprite)
				{
					T->Frames = Tmpl ? Tmpl->Frames : TArray<TObjectPtr<UTexture2D>>();
					CardSpriteActors.Add(T);
					CardSprites.Add({ BindingName.Mid(5), T });
				}
				else
				{
					SceneTextActors.Add(T);
					SceneTexts.Add({ BindingName.Mid(5), T });
				}
				To = T;
				UE_LOG(LogNMEntrance, Log, TEXT("NMENT text %s: style %s%s"), *BindingName, *UEnum::GetValueAsString(T->Style), Tmpl ? TEXT("") : TEXT(" (no template)"));
			}
		}
		if (Slot >= 0 && Wrestlers.IsValidIndex(Slot))
		{
			To = Wrestlers[Slot];
			S.AnimTrack[Slot] = Scene->FindTrack<UMovieSceneSkeletalAnimationTrack>(Guid);
		}
		if (To)
		{
			SeqActor->SetBinding(UE::MovieScene::FFixedObjectBindingID(Guid, MovieSceneSequenceID::Root), { To });
		}
	};
	for (int32 I = 0; I < Scene->GetSpawnableCount(); ++I)
	{
		Bind(Scene->GetSpawnable(I).GetGuid(), Scene->GetSpawnable(I).GetName());
	}
	for (int32 I = 0; I < Scene->GetPossessableCount(); ++I)
	{
		Bind(Scene->GetPossessable(I).GetGuid(), Scene->GetPossessable(I).GetName());
	}
	const FFrameRate Tick = Scene->GetTickResolution(), Display = Scene->GetDisplayRate();
	S.TicksPerUpdate = float(Tick.AsDecimal() / Display.AsDecimal());
	S.Length = FMath::RoundToInt(UE::MovieScene::DiscreteExclusiveUpper(Scene->GetPlaybackRange()).Value / S.TicksPerUpdate);
	S.Time = StartTime;
	S.Evaluated = -1.0;
	S.Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime::FromDecimal(StartTime), EUpdatePositionMethod::Jump));
	Advance(S, StartTime);
	if (bLog)
	{
		UE_LOG(LogNMEntrance, Log, TEXT("NMENT seq %s, %d updates from %.0f, who %d, at update %d"), *Seq->GetName(), S.Length, StartTime, Who, Updates);
	}
	return true;
}

void UNMEntrance::StopSeq(FNMEntranceSeq& S)
{
	if (S.Player)
	{
		S.Player->Stop();
	}
	if (S.Actor)
	{
		S.Actor->Destroy();
	}
	S = FNMEntranceSeq();
}

void UNMEntrance::Advance(FNMEntranceSeq& S, double Time)
{
	if (!S.Active())
	{
		return;
	}
	Time = FMath::Min(Time, double(S.Length) - 0.001);
	if (Time != S.Evaluated)
	{
		S.Evaluated = Time;
		S.Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(FFrameTime::FromDecimal(Time), EUpdatePositionMethod::Play));
	}
}

void UNMEntrance::ShowOnly(int32 Shown)
{
	for (int32 I = 0; I < Entrants.Num(); ++I)
	{
		Entrants[I].bShown = Entrants[I].SecondOf < 0 && (I == Shown || Shown == ShowAll);
		Wrestlers[I]->SetActorHiddenInGame(!Entrants[I].bShown);
	}
}

void UNMEntrance::BeginStep(int32 Index)
{
	if (!Steps.IsValidIndex(Index) && bAfterMatch)
	{
		// after the match the last part holds its last frame (the post-match screens draw over it) until the match leaves
		if (!bHolding)
		{
			bHolding = true;
			StopLine();
			UE_LOG(LogNMEntrance, Log, TEXT("NMENT after match: the part has played out, holding its last frame at update %d"), Updates);
		}
		return;
	}
	if (!Steps.IsValidIndex(Index))
	{
		Finish();
		return;
	}
	StepIndex = Index;
	const FStep Step = Steps[Index];
	const FNMEntrancePart& P = *Step.Source;
	if (Part == ENMEntrancePartKind::TitleCard)
	{
		EndCard();
	}
	const bool bKeepPlate = Part == ENMEntrancePartKind::Pose && P.Kind == ENMEntrancePartKind::Ramp && Who == (Step.Who >= 0 ? Step.Who : 0);
	Part = P.Kind;
	StopRingFx();
	RingFxListIndex = -1;
	bSceneTint = false;
	Who = Step.Who >= 0 ? Step.Who : 0;
	ULevelSequence* const WmHeldSeq = bWm2k ? ShotSeq.Seq.Get() : nullptr;
	const double WmHeldTime = ShotSeq.Time;
	StopSeq(ShotSeq);
	StopSeq(MotionSeq);
	StopLine();
	for (FEntrant& E : Entrants)
	{
		E.bTaunting = false;
	}
	if (Camera)
	{
		Camera->VerticalFov = 0.f;   // a sequence that keys it sets it again
	}
	PartSeq = nullptr;
	if (!bKeepPlate)
	{
		PlateT = -1;
		if (Widget)
		{
			Widget->SetPlateAlpha(0);
		}
	}
	if (Part != ENMEntrancePartKind::Tron)
	{
		EventHideTron();
	}
	FTransform Place = bHasSet ? FTransform::Identity : RingPlace;
	double From = 0.0;
	switch (Part)
	{
	case ENMEntrancePartKind::Intro:
	case ENMEntrancePartKind::Tron:
		ShowOnly(-1);
		ShowSet(false);
		StopStageFx();
		// every entrant's theme has its own cue (FNMMatchCard), so a second wrestler with the same theme hears it from the top
		break;
	case ENMEntrancePartKind::Backstage:
		ShowOnly(Who);
		ShowSet(true);
		Place = FTransform(Origin);
		break;
	case ENMEntrancePartKind::Stage:
	case ENMEntrancePartKind::Pose:
	case ENMEntrancePartKind::Ramp:
	case ENMEntrancePartKind::Apron:
		ShowOnly(Who);
		ShowSet(true);
		Place = bHasSet ? FTransform(Origin) : MirrorFor(Who) * RingPlace;
		if (bStory && bStoryPair && bHasSet)
		{
			Place = FTransform(Origin + FVector(-50.f, 0.f, 0.f));
		}
		if (bHasSet && !bStageFx)
		{
			StartStageFx();
		}
		break;
	case ENMEntrancePartKind::Ring:
		ShowOnly(ShowAll);
		ShowSet(false);
		break;
	case ENMEntrancePartKind::Call:
		AnnouncePhase = -1;
		Place = MirrorFor(Who) * (bHasSet ? FTransform::Identity : RingPlace);
		break;
	case ENMEntrancePartKind::End:
		StepBanner(Entrants[Who], false);
		// a skip joins it past the referee's clip; a clip it cuts short runs on under the fade
		From = bSkipToFade && !bHasSet ? double(HallRefereeUpdates) : 0.0;
		bSkipToFade = false;
		break;
	case ENMEntrancePartKind::Victory:
		if (P.bOnlyEntrant)
		{
			ShowOnly(Who);
		}
		Place = RingPlace;
		break;
	case ENMEntrancePartKind::TitleCard:
		ShowOnly(-1);
		ShowSet(false);
		StopStageFx();
		PlayMusic = 0;
		PlayCue = 0;
		FadeColor = FLinearColor::Black;
		FadeFrom = FadeTo = 1.f;
		FadeLength = FadeUpdates = 1;
		CardFadeAt = CardEndAt = -1;
		bCardStart = false;
		break;
	default:
		break;
	}
	// VPW2's entrance lights its wrestlers with the cutscene default light, not the match's
	if (bAfterMatch ? (Arena && Arena->VictoryType == ENMVictoryType::VPW2) : (Arena ? Arena->EntranceStyle == ENMEntranceStyle::VPW2 : !bHasSet))
	{
		const bool bRoom = Part == ENMEntrancePartKind::Backstage;
		const FVector SceneOrigin = bRoom ? Origin : RingPlace.GetLocation();
		const FQuat SceneTurn = bRoom ? FQuat::Identity : RingPlace.GetRotation();
		NMCharacterLight::Set(GM, SceneOrigin + SceneTurn.RotateVector(FVector(250.f, -1000.f, 1000.f)), 128.f / 255.f);
	}
	if (bRevenge && (Part == ENMEntrancePartKind::Stage || Part == ENMEntrancePartKind::Ramp))
	{
		bRvWalk = Part == ENMEntrancePartKind::Ramp;
		RvWalkers.Reset();
		RvFollow = ENMRevengeFollow::Off;
		bRvAngles = false;
		RvCamNode = -1;
		RvSkipLeft = 0;
		ShowOnly(-1);
		ShowSet(!bRvWalk);
		if (bRvWalk)
		{
			StopRevengeStageFx();
		}
		Place = RvFrame();
		FadeColor = FLinearColor::Black;
		FadeFrom = FadeTo = 1.f;
		FadeLength = FadeUpdates = 1;
	}
	if (bWm2k && Step.Who >= 0 && (Part == ENMEntrancePartKind::Intro || Part == ENMEntrancePartKind::Tron || Part == ENMEntrancePartKind::Stage || Part == ENMEntrancePartKind::Ramp))
	{
		WmPart = Part == ENMEntrancePartKind::Intro ? 0 : Part == ENMEntrancePartKind::Tron ? 1 : Part == ENMEntrancePartKind::Stage ? 2 : 3;
		WmSkipLeft = WmEndLeft = 0;
		bWmAngles = false;
		ShowOnly(-1);
		ShowSet(WmPart == 1 || WmPart == 2);
		StopStageFx();
		if (TintMat && Camera)
		{
			Camera->GetCameraComponent()->PostProcessSettings.AddBlendable(TintMat, 1.f);
		}
		Place = WmFrame();
		bWmShotHeld = false;
		if (WmPart == 1 && WmHeldSeq)
		{
			// the same view, now in the stage's scene: where the part change stopped the curve, not where the intro's sequence ends 2
			// updates later
			StartSeq(ShotSeq, WmHeldSeq, WmFrame(), FMath::Min(WmHeldTime, double(0xC0 + 1)));
			bWmShotHeld = true;
		}
		if (WmPart != 1)
		{
			FadeColor = FLinearColor::Black;
			FadeFrom = FadeTo = 1.f;
			FadeLength = FadeUpdates = 1;
		}
	}
	else if (bWm2k)
	{
		WmPart = -1;
		WmWalkers.Reset();
		WmStopTron();
		WmStopFx();
		bWmShotHeld = false;
	}
	bool bTwin = false;
	ULevelSequence* Seq = SidedSequence(P.Sequences[P.Sequences.Num() > 1 ? FMath::RandRange(0, P.Sequences.Num() - 1) : 0], Step.Who, bTwin);
	if (bTwin)
	{
		Place = bHasSet ? FTransform(Origin) : RingPlace;
	}
	// a sequence with the camera in it sits in the shot's place, and one without has a shot cut in under it
	bool bHasCamera = false;
	if (UMovieScene* Scene = Seq ? Seq->GetMovieScene() : nullptr)
	{
		for (int32 I = 0; I < Scene->GetSpawnableCount(); ++I)
		{
			bHasCamera |= Scene->GetSpawnable(I).GetName() == TEXT("Camera");
		}
		for (int32 I = 0; I < Scene->GetPossessableCount(); ++I)
		{
			bHasCamera |= Scene->GetPossessable(I).GetName() == TEXT("Camera");
		}
	}
	PartSeq = bHasCamera ? &ShotSeq : &MotionSeq;
	StartSeq(*PartSeq, Seq, Place, From);
	PlaceStoryPair();
	bShotCut = true;
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT step %d who %d at update %d: %s%s"), int32(Part), Step.Who, Updates, *GetNameSafe(Seq), bTwin ? TEXT(" (the far corner's twin)") : TEXT(""));
}

namespace
{
	// func_80109418
	void StageLightTarget(int32 Style, int32 T, int32& R, int32& G, int32& B, int32& Step)
	{
		const TArray<FNMLightProgram>& L = UNMEntranceLightsData::Get().StageStyles;
		const int32 S = (Style & 0xF00) >> 8;
		const FNMLightStep* P = L.IsValidIndex(S) ? L[S].At(T) : nullptr;
		R = P ? P->Colour.R : 0x80; G = P ? P->Colour.G : 0x80; B = P ? P->Colour.B : 0x80; Step = P ? P->Ease : 0x10;
	}

	/** The stage glows' eight colours (DA_NM_EntranceLights' Glow Colours); white for one it hasn't. */
	FColor GlowColour(int32 Pick)
	{
		const TArray<FColor>& L = UNMEntranceLightsData::Get().GlowColours;
		return L.IsValidIndex(Pick) ? L[Pick] : FColor::White;
	}
}

void UNMEntrance::StartStageFx()
{
	// the scene comes up out of black under the flash. The glows aren't tinted, so they're there from the first frame
	bStageFx = true;
	Tint[0] = Tint[1] = Tint[2] = 0;
	StageT = 0;
	GlowN = 0;
	if (TintMat)
	{
		TintMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.f, 0.f, 0.f, 1.f));
		Camera->GetCameraComponent()->PostProcessSettings.AddBlendable(TintMat, 1.f);
	}
	if (!Arena || !Arena->StageGlowMaterial || Arena->StageGlows.Num() == 0)
	{
		return;
	}
	UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, NMPaths::StageGlowSystem, nullptr, LOAD_NoWarn);
	UE_CLOG(!System, LogNMEntrance, Error, TEXT("NMENT no NS_NM_StageGlow (Scripts/prjaki_stage_glow_particles.py, the NMNiagara commandlet)"));
	if (GlowFx.Num() == 0 && System)
	{
		for (const FNMStageGlow& G : Arena->StageGlows)
		{
			UNiagaraComponent* Glow = NewObject<UNiagaraComponent>(Camera);
			Glow->SetAutoActivate(false);
			Glow->SetAsset(System);
			Glow->SetCastShadow(false);
			Glow->RegisterComponent();
			Glow->SetWorldLocation(Origin + FVector(G.Position.X, G.Position.Z, G.Position.Y));
			Glow->SetVariableMaterial(TEXT("User.GlowMaterial"), Arena->StageGlowMaterial);
			GlowFx.Add(Glow);
		}
		GlowColor.SetNum(GlowFx.Num());
		if (GlowFx.Num() > 0)
		{
			// the look reaches the renderer only through the system's material user parameter: say if it isn't there
			const FNiagaraVariable Look(FNiagaraTypeDefinition(UMaterialInterface::StaticClass()), TEXT("User.GlowMaterial"));
			const bool bBound = GlowFx[0]->GetOverrideParameters().IndexOf(Look) != INDEX_NONE && GlowFx[0]->GetOverrideParameters().GetUObject(Look) == Arena->StageGlowMaterial;
			UE_LOG(LogNMEntrance, Log, TEXT("NMENT stage glows: %d Niagara sprites, look %s %s"), GlowFx.Num(), *GetNameSafe(Arena->StageGlowMaterial),
				bBound ? TEXT("bound") : TEXT("NOT BOUND (NS_NM_StageGlow has no User.GlowMaterial)"));
		}
	}
	for (int32 I = 0; I < GlowFx.Num(); ++I)
	{
		GlowColor[I] = FMath::RandRange(0, 7);
		GlowFx[I]->SetVisibility(true);
		GlowFx[I]->Activate(true);
	}
	PresentStageGlows();
}

void UNMEntrance::StopStageFx()
{
	bStageFx = false;
	if (TintMat && Camera)
	{
		Camera->GetCameraComponent()->PostProcessSettings.AddBlendable(TintMat, 0.f);
	}
	for (UNiagaraComponent* Glow : GlowFx)
	{
		Glow->SetVisibility(false);
	}
}

void UNMEntrance::StepStageFx()
{
	const int32 Style = Entrants[Who].Style;
	++StageT;
	++GlowN;
	if ((Style & 0xF00) == 0x400 && FMath::RandRange(0, 9) == 0)
	{
		for (int32& V : Tint)
		{
			V = FMath::Clamp(V + 0x20, 0, 255);   // func_8011E33C
		}
	}
	int32 Want[3], Step = 2;
	StageLightTarget(Style, StageT, Want[0], Want[1], Want[2], Step);
	for (int32 I = 0; I < 3; ++I)
	{
		const int32 Target = Want[I] - 1;
		Tint[I] = Tint[I] < Target ? FMath::Min(Tint[I] + Step, Target) : FMath::Max(Tint[I] - Step, Target);
	}
	if (TintMat)
	{
		TintMat->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Tint[0] / 255.f, Tint[1] / 255.f, Tint[2] / 255.f, 1.f));
	}
	if (bLog && StageT % 15 == 0)
	{
		UE_LOG(LogNMEntrance, Log, TEXT("NMENT stage t %d tint %d %d %d"), StageT, Tint[0], Tint[1], Tint[2]);
	}
}

void UNMEntrance::PresentStageGlows()
{
	if (!bStageFx || GlowFx.Num() == 0)
	{
		return;
	}
	const int32 Style = Entrants[Who].Style & 0xF;
	const bool bBlink = Style == 2 || Style == 9;
	for (int32 I = 0; I < GlowFx.Num(); ++I)
	{
		const FNMStageGlow& G = Arena->StageGlows[I];
		float Scale = 1.f, Spin = 0.f;
		const int32 Cycle = GlowN % 64;
		switch (G.Pulse)
		{
		case ENMStageGlowPulse::Spin:
			if (bBlink)
			{
				Scale = (Cycle == 0 || Cycle == 1 || Cycle == 16 || Cycle == 17) ? 1.5f : 0.5f;
			}
			else
			{
				Spin = FMath::TruncToFloat(float(GlowN & 0x7F) * 2.8125f);
				Scale = 0.75f - 0.25f * FMath::Cos(FMath::DegreesToRadians(Spin));
			}
			break;
		case ENMStageGlowPulse::Breathe:
			Scale = 1.f + 0.25f * FMath::Sin(2.f * PI * float(GlowN) / 32.f);
			break;
		case ENMStageGlowPulse::Flash:
			Scale = Cycle < 2 ? 1.5f : 0.5f;
			break;
		}
		UNiagaraComponent* Glow = GlowFx[I];
		Glow->SetVariableFloat(TEXT("User.Size"), G.HalfSize * Scale * 2.f);
		Glow->SetVariableFloat(TEXT("User.Spin"), Spin);
		int32 Pick = GlowColor[I];
		switch (Style)
		{
		case 1: Pick = 3; break;
		case 2: Pick = FMath::RandRange(0, 7); break;
		case 3: { static const int32 RBG[3] = { 1, 6, 2 }; Pick = RBG[(GlowN / 4) % 3]; break; }
		case 4: Pick = 1; break;
		case 5: Pick = 4; break;
		case 6: Pick = 2; break;
		case 7: Pick = 5; break;
		case 8: Pick = (GlowN & 4) ? 6 : 0; break;
		case 9: Pick = (GlowN & 1) ? 6 : 7; break;
		default: break;
		}
		const FColor C = GlowColour(Pick);
		Glow->SetVariableLinearColor(TEXT("User.Colour"), FLinearColor(C.R / 255.f, C.G / 255.f, C.B / 255.f, 1.f));   // display bytes: the material's lerp and pow
		if (I < 32)
		{
			// the glows load first, so glow I is pool slot I; its colour stays in the pool's memory for whatever loads there next (type 8)
			FNMRingFxRunner::SlotColours[I] = FColor(C.R, C.G, C.B, 0xFF);
		}
	}
}

void UNMEntrance::SkipToNextWrestler()
{
	const int32 Current = Steps.IsValidIndex(StepIndex) ? Steps[StepIndex].Who : Who;
	for (int32 I = StepIndex + 1; I < Steps.Num(); ++I)
	{
		if (Steps[I].bAfter || Steps[I].Who != Current)
		{
			BeginStep(I);
			return;
		}
	}
	Finish();
}

void UNMEntrance::SkipToAfter()
{
	for (int32 I = StepIndex + 1; I < Steps.Num(); ++I)
	{
		if (Steps[I].bAfter)
		{
			BeginStep(I);
			return;
		}
	}
	Finish();
}

void UNMEntrance::SkipToEnd()
{
	for (int32 I = StepIndex + 1; I < Steps.Num(); ++I)
	{
		if (Steps[I].Source->Kind == ENMEntrancePartKind::End)
		{
			BeginStep(I);
			return;
		}
	}
	Finish();
}

void UNMEntrance::EventStartTheme()
{
	PlayMusic = Entrants[Who].Music;
	PlayCue = Entrants[Who].ThemeCue;
}

void UNMEntrance::EventStopTheme(int32 InUpdates)
{
	PlayMusic = 0;
	PlayCue = 0;
	MusicFade = InUpdates;
}

void UNMEntrance::EventPlayClip(int32 Clip)
{
	PlayVoice(Clip);
}

void UNMEntrance::EventCallWrestler()
{
	bPosePending = true;
	AnnouncePhase = 0;
	PlayVoice(HallCornerClip[HallCorner(GM, Who)]);
}

void UNMEntrance::EventPlaySfx(int32 Id)
{
	const FString Name = FString::Printf(TEXT("SFX_%02X"), Id);
	if (USoundWave* Wave = LoadObject<USoundWave>(nullptr, *NMPaths::Object(NMPaths::VPW2Voice, *Name), nullptr, LOAD_NoWarn))
	{
		UGameplayStatics::SpawnSound2D(GM, Wave);
	}
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT sound %s at update %d"), *Name, Updates);
}

void UNMEntrance::EventFade(const FLinearColor& Color, float From, float To, int32 InUpdates)
{
	FadeColor = Color;
	FadeFrom = From;
	FadeTo = To;
	FadeLength = FMath::Max(1, InUpdates);
	FadeUpdates = 0;
}

void UNMEntrance::EventFadeIn(int32 InUpdates)
{
	EventFade(FadeColor, 1.f, 0.f, InUpdates);
}

void UNMEntrance::EventShowNameplate()
{
	// func_80108038
	if (Widget && Arena && Entrants.IsValidIndex(Who))
	{
		const bool bRefPlate = GM && GM->IsGuestRefMatch() && Who == (GM->MatchRules.IsThreeWay() ? 3 : 2);
		Widget->SetPlate(Arena->NameplateFrame, Arena->NameplateLogo, Entrants[Who].Name, bRefPlate ? GuestRefereeLine.Get() : Entrants[Who].Alias, bRefPlate, Entrants[Who].bChampionLine,
			bRefPlate ? nullptr : Entrants[Who].With);
		Widget->SetPlateAlpha(0);
		PlateT = 0;
	}
}

void UNMEntrance::EventStageFlash()
{
	Flash = 255.f;
	FlashStep = 1;
}

void UNMEntrance::EventCutToShot(FName InShot)
{
	PendingShot = InShot;
}

void UNMEntrance::EventPlayPose()
{
	bPendingPose = true;
}

void UNMEntrance::EventPlayTaunt()
{
	FEntrant& E = Entrants[Who];
	if (!E.Taunt)
	{
		UE_LOG(LogNMEntrance, Warning, TEXT("NMENT %s has no taunt (slot 0xE5): the part ends"), *Wrestlers[Who]->GetDisplayName());
		bPendingNext = true;
		return;
	}
	E.bTaunting = true;
	E.Section = nullptr;
	Play(E, E.Taunt, false);
	E.Rate = 1.f;
	E.bSounds = true;
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT %s taunts: %s, at update %d"), *Wrestlers[Who]->GetDisplayName(), *E.Taunt->GetName(), Updates);
}

void UNMEntrance::EventPlayLine(USoundBase* Line)
{
	StopLine();
	if (!Line)
	{
		UE_LOG(LogNMEntrance, Error, TEXT("NMENT PlayLine with no sound"));
		return;
	}
	LineAudio = UGameplayStatics::SpawnSound2D(GM, Line);
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT line %s at update %d"), *Line->GetName(), Updates);
}

void UNMEntrance::EventHoldItem(int32 Item)
{
	HoldItemFor(Who, Item);
	if (Entrants.IsValidIndex(Who) && Entrants[Who].Second >= 0)
	{
		HoldItemFor(Entrants[Who].Second, Item);
	}
}

void UNMEntrance::EventReleaseItem(int32 Item)
{
	ReleaseItemFor(Who, Item);
	if (Entrants.IsValidIndex(Who) && Entrants[Who].Second >= 0)
	{
		ReleaseItemFor(Entrants[Who].Second, Item);
	}
}

void UNMEntrance::HoldItemFor(int32 Index, int32 Item)
{
	if (!Entrants.IsValidIndex(Index))
	{
		return;
	}
	FEntrant& E = Entrants[Index];
	ANMWrestler* W = Wrestlers[Index];
	const TArray<FNMEntranceItem>* Items = NMEntranceItems::ForCostume(GM->RowOf(W), W->GetCostume());
	if (!Items || !Items->IsValidIndex(Item) || E.Items.Contains(Item))
	{
		return;   // he has no such item (or holds it already): any wrestler can walk any entrance
	}
	// on the ring body's hand: an entrance's gear body follows its pose, and hiding the ring body doesn't hide what's attached
	if (USceneComponent* Root = NMEntranceItems::Hold(W, W->GetBodyMesh(), (*Items)[Item]))
	{
		E.Items.Add(Item, Root);
		const FNMEntranceItem& It = (*Items)[Item];
		if (!It.WalkAnim.IsNone() || !It.PoseAnim.IsNone())
		{
			E.ItemWalk = It.WalkAnim;
			E.ItemPose = It.PoseAnim;
			E.ItemAnimsFrom = Item;
			E.Section = nullptr;
		}
	}
}

void UNMEntrance::ReleaseItemFor(int32 Index, int32 Item)
{
	if (!Entrants.IsValidIndex(Index))
	{
		return;
	}
	FEntrant& E = Entrants[Index];
	for (auto It = E.Items.CreateIterator(); It; ++It)
	{
		if (Item < 0 || It->Key == Item)
		{
			NMEntranceItems::Release(It->Value);
			if (It->Key == E.ItemAnimsFrom)
			{
				E.ItemWalk = E.ItemPose = NAME_None;
				E.ItemAnimsFrom = -1;
				E.Section = nullptr;
			}
			It.RemoveCurrent();
		}
	}
}

void UNMEntrance::EventPlayItemParticle(int32 Item)
{
	FEntrant& E = Entrants[Who];
	const TArray<FNMEntranceItem>* Items = NMEntranceItems::ForCostume(GM->GetSpawnedRow(Who), Wrestlers[Who]->GetCostume());
	USceneComponent** Root = E.Items.Find(Item);
	if (Items && Items->IsValidIndex(Item) && Root)
	{
		NMEntranceItems::PlayParticle(*Root, (*Items)[Item]);
	}
}

void UNMEntrance::StopLine()
{
	if (LineAudio)
	{
		LineAudio->Stop();
		LineAudio = nullptr;
	}
}

void UNMEntrance::FlushPending()
{
	if (!PendingShot.IsNone())
	{
		FString Shot = PendingShot.ToString();
		PendingShot = NAME_None;
		if (bHasSet && Shot == TEXT("Stage1"))
		{
			// func_80108D8C: a shot not used yet by any walk of these entrances
			int32 Pick = FMath::RandRange(4, 8);
			for (int32 Try = 0; Try < 5 && (StageShotsUsed & (1u << Pick)); ++Try)
			{
				Pick = Pick == 8 ? 4 : Pick + 1;
			}
			StageShotsUsed |= 1u << Pick;
			Shot = FString::Printf(TEXT("Stage1_%d"), Pick);
		}
		const TCHAR* Folder = bRevenge ? TEXT("Revenge") : bWm2k ? TEXT("WM2000") : bHasSet ? TEXT("Raw") : TEXT("Hall");
		const FString Sided = bRevenge || bWm2k ? Shot : FString::Printf(TEXT("%s_S%d"), *Shot, bHasSet ? Who : HallCorner(GM, Who));
		const FString ShotFolder = NMPaths::EntranceStyleFolder(Folder);
		const FString SidedPath = FString::Printf(TEXT("%s/LS_Shot_%s"), *ShotFolder, *Sided);
		const FString Name = FPackageName::DoesPackageExist(SidedPath) ? Sided : Shot;
		ULevelSequence* Seq = LoadObject<ULevelSequence>(nullptr, *NMPaths::Object(ShotFolder, TEXT("LS_Shot_") + Name), nullptr, LOAD_NoWarn);
		StartSeq(ShotSeq, Seq, bRevenge ? RvFrame() : bWm2k ? WmFrame() : bHasSet ? FTransform(Origin) : RingPlace);
		bShotCut = true;
		bWmShotHeld = false;
		if (bWm2k && WmPart >= 0 && Camera)
		{
			// the look of the new shot at once, or the frames before the next update would swing from the stale look. The follow's own
			// angles stay as they were
			const float Pitch = WmPitch, Yaw = WmYaw;
			const bool bAngles = bWmAngles;
			StepWm2kAim();
			WmPitch = Pitch;
			WmYaw = Yaw;
			bWmAngles = bAngles;
			bShotCut = true;
		}
		if (bRevenge)
		{
			RvCamNode = FCString::Atoi(*Shot.RightChop(Shot.Find(TEXT("_"), ESearchCase::CaseSensitive, ESearchDir::FromEnd) + 1));
		}
	}
	if (bPendingPose)
	{
		bPendingPose = false;
		bPosePending = false;
		if (Entrants[Who].Entrance && Entrants[Who].Entrance->Pose)
		{
			StartSeq(MotionSeq, Entrants[Who].Entrance->Pose, MirrorFor(Who) * (bHasSet ? FTransform::Identity : RingPlace));
		}
	}
	if (bPendingNext)
	{
		bPendingNext = false;
		BeginStep(StepIndex + 1);
	}
}

void UNMEntrance::Play(FEntrant& E, UAnimMontage* Anim, bool bLoop, int32 BlendUpdates)
{
	E.Anim = Anim;
	E.Frame = 0.f;
	E.EventFrame = -1;
	E.bLoop = bLoop;
	const int32 I = int32(&E - Entrants.GetData());
	if (Wrestlers.IsValidIndex(I) && Anim)
	{
		Wrestlers[I]->PlayEntranceAnim(Anim, false, BlendUpdates);
	}
}

void UNMEntrance::SyncAnims(const FTransform (&Before)[NM::MaxBodies])
{
	// the anim sections say what he plays; the 30 Hz logic owns the frame, as in the match, so hands, sounds and the loop's glide
	// work as they do there. With no section he stands
	for (int32 I = 0; I < Entrants.Num(); ++I)
	{
		FEntrant& E = Entrants[I];
		if (E.bTaunting)
		{
			continue;
		}
		const FNMEntranceSeq* S = MotionSeq.AnimTrack[I] ? &MotionSeq : ShotSeq.AnimTrack[I] ? &ShotSeq : nullptr;
		const UMovieSceneSkeletalAnimationSection* Now = nullptr;
		if (S)
		{
			const FFrameNumber At(FMath::FloorToInt(float(S->Time) * S->TicksPerUpdate));
			for (UMovieSceneSection* Sec : S->AnimTrack[I]->GetAllSections())
			{
				if (Sec->GetRange().Contains(At))
				{
					Now = Cast<UMovieSceneSkeletalAnimationSection>(Sec);
					break;
				}
			}
		}
		if (Now == E.Section && (Now || E.Anim == E.Idle))
		{
			continue;
		}
		const bool bFromSection = E.Section != nullptr;
		E.Section = Now;
		if (!Now)
		{
			Play(E, E.Idle, true, bFromSection ? 15 : 5);
			E.Rate = 1.f;
			E.bSounds = false;
			continue;
		}
		const UAnimSequenceBase* Source = Now->Params.Animation;
		UAnimMontage* Montage = Source ? NMMontages::Load(Source->GetFName()) : nullptr;
		const bool bSecondPose = Part == ENMEntrancePartKind::Pose && E.SecondOf >= 0;
		const FName Swap = (Part == ENMEntrancePartKind::Stage || Part == ENMEntrancePartKind::Ramp) ? (!E.ItemWalk.IsNone() ? E.ItemWalk : E.OwnWalk)
			: Part == ENMEntrancePartKind::Pose ? (bSecondPose ? E.OwnPose : E.ItemPose)
			: (Part == ENMEntrancePartKind::Call && S == &MotionSeq) ? E.ItemPose : NAME_None;
		if (!Swap.IsNone())
		{
			UAnimMontage* ItemAnim = NMMontages::Load(Swap);
			UE_CLOG(!ItemAnim, LogNMEntrance, Error, TEXT("NMENT no montage %s for his entrance item's anim"), *Swap.ToString());
			Montage = ItemAnim ? ItemAnim : Montage;
		}
		UE_CLOG(!Montage, LogNMEntrance, Error, TEXT("NMENT no montage for section's %s"), *GetNameSafe(Source));
		const FMovieSceneTimeWarpVariant& Warp = Now->Params.PlayRate;
		E.Rate = Warp.GetType() == EMovieSceneTimeWarpType::FixedPlayRate ? Warp.AsFixedPlayRateFloat() : 1.f;
		if (Montage == E.Anim && bFromSection)
		{
			continue;   // the next part goes on with the same anim: the walk doesn't restart where one piece meets the next
		}
		const float SectionUpdates = float(UE::MovieScene::DiscreteSize(Now->GetRange())) / S->TicksPerUpdate;
		const bool bLoop = !bSecondPose && SectionUpdates * E.Rate > AnimFrames(Montage) + 1.f;
		EntrantAnims.AddUnique(Montage);
		// a victory scene starts its clip with no blend, a hard cut in the pose as in the camera
		Play(E, Montage, bLoop, Part == ENMEntrancePartKind::Victory && !bFromSection ? 0 : 5);
		// a pose fires its sounds, and a part that says so. The walks are silent, as they have no floor to land on here
		E.bSounds = (S == &MotionSeq && Part == ENMEntrancePartKind::Call) || (Steps.IsValidIndex(StepIndex) && Steps[StepIndex].Source->bAnimSounds);
		if (bFromSection)
		{
			Wrestlers[I]->CarryEntrancePose(Before[I]);
		}
	}
}

void UNMEntrance::PlayVoice(int32 Clip)
{
	StopVoice();
	const FString Name = FString::Printf(TEXT("VOX_%02X"), Clip);
	USoundWave* Wave = LoadObject<USoundWave>(nullptr, *NMPaths::Object(NMPaths::VPW2Voice, *Name), nullptr, LOAD_NoWarn);
	if (!Wave)
	{
		UE_LOG(LogNMEntrance, Error, TEXT("NMENT no clip %s (PRJAKI_ONLY=voice)"), *Name);
		return;
	}
	Voice = UGameplayStatics::SpawnSound2D(GM, Wave);
	VoiceLeft = FMath::CeilToInt(Wave->GetDuration() * 30.f);
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT voice %s, %d updates, at update %d"), *Name, VoiceLeft, Updates);
}

void UNMEntrance::StopVoice()
{
	if (Voice)
	{
		Voice->Stop();
		Voice = nullptr;
	}
	VoiceLeft = 0;
}

void UNMEntrance::StepHallAnnounce(FEntrant& E)
{
	// func_801211A0: it waits on his own name's clip, so it runs here rather than on a timeline
	switch (AnnouncePhase)
	{
	case 0:
		if (VoiceLeft <= 0)
		{
			AnnouncePhase = 1;
			AnnounceTimer = E.NameClip >= HallNoNameClip ? HallNoNameTimer : 0;
			PlayVoice(E.NameClip);
		}
		break;
	case 1:
		if (++AnnounceTimer >= HallPoseAt)
		{
			AnnouncePhase = 2;
			EventPlayPose();
		}
		break;
	case 2:
		if (!bPosePending && !bPendingPose && !MotionSeq.Active() && VoiceLeft <= 0)
		{
			AnnouncePhase = 3;
			AnnounceTimer = 0;
		}
		break;
	case 3:
		if (++AnnounceTimer >= HallAfterPose)
		{
			bPendingNext = true;
		}
		break;
	default:
		break;
	}
	StepBanner(E, Part == ENMEntrancePartKind::Call && ((AnnouncePhase == 1 && AnnounceTimer >= HallBannerAt) || AnnouncePhase == 2));
}

void UNMEntrance::StepBanner(const FEntrant& E, bool bShow)
{
	BannerAlpha = bShow ? FMath::Min(255, BannerAlpha + 64) : 0;
	if (Widget)
	{
		Widget->SetBanner(bShow ? E.Name : nullptr, BannerAlpha);
	}
}

void UNMEntrance::StepAim()
{
	// the keyed look, blended by AimWeight towards him (at most 3 degrees an update)
	const int32 Slot = FMath::Clamp(Who, 0, FMath::Min(Entrants.Num(), Wrestlers.Num()) - 1);
	const FEntrant& E = Entrants[Slot];
	const bool bCarried = !bShotCut && (!E.bLoop || (Part == ENMEntrancePartKind::Call && AnnouncePhase >= 2));
	ANMWrestler* W = Wrestlers[Slot];
	const FVector Focus = bCarried ? W->GetEntrancePelvis() + FVector(0.f, 0.f, 50.f) : W->GetActorLocation() + FVector(0.f, 0.f, 145.f);
	FocusPoint = bShotCut ? Focus : FMath::Lerp(FocusPoint, Focus, 0.25f);
	const FVector Eye = Camera->GetActorLocation();
	const FRotator Want = (FocusPoint - Eye).Rotation();
	if (bShotCut)
	{
		AimRot = Want;
	}
	else
	{
		AimRot.Yaw += FMath::Clamp(FMath::FindDeltaAngleDegrees(AimRot.Yaw, Want.Yaw), -3.f, 3.f);
		AimRot.Pitch += FMath::Clamp(FMath::FindDeltaAngleDegrees(AimRot.Pitch, Want.Pitch), -3.f, 3.f);
	}
	const FVector Look = FMath::Lerp(Camera->GetActorForwardVector(), AimRot.Vector(), FMath::Clamp(Camera->AimWeight, 0.f, 1.f)).GetSafeNormal();
	const FQuat Rot = FRotationMatrix::MakeFromX(Look).ToQuat();
	PrevCamRot = bShotCut ? Rot : CamRot;
	CamRot = Rot;
	bShotCut = false;
}

void UNMEntrance::StepUpdate()
{
	while (ProbeCmds.Num() > 0 && ProbeCmds[0].Key <= Updates)
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(GM, 0))
		{
			PC->ConsoleCommand(ProbeCmds[0].Value);
		}
		ProbeCmds.RemoveAt(0);
	}
	++Updates;
	FNMPadFrame Pads[2];
	int32 Pressed = 0;
	for (int32 I = 0; I < 2; ++I)
	{
		if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(GM, I)))
		{
			Pads[I] = PC->ConsumePad();
			Pressed |= int32(Pads[I].Pressed);
		}
	}
	const bool bStart = (Pressed & int32(ENMButton::Start)) != 0;
	const bool bSkip = (Pressed & (int32(ENMButton::A) | int32(ENMButton::B))) != 0;
	const bool bEntrance = Steps.IsValidIndex(StepIndex) && !Steps[StepIndex].bAfter;
	if (Part == ENMEntrancePartKind::TitleCard)
	{
		StepCard(bStart, bSkip);
		if (!bActive)
		{
			return;
		}
	}
	else if (bAfterMatch)
	{
		StepAfterMatchSkip(Pressed);
	}
	else if (bRevenge && bEntrance)
	{
		if (StepRevengeSkip(bStart, (Pressed & int32(ENMButton::B)) != 0, (Pressed & int32(ENMButton::A)) != 0))
		{
			return;
		}
	}
	else if (bWm2k && bEntrance)
	{
		if (StepWm2kSkip(bStart, bSkip))
		{
			return;
		}
	}
	else if (bHasSet)
	{
		// func_8010B778
		if ((bStart || bSkip) && SkipLeft == 0 && Part != ENMEntrancePartKind::Tron)
		{
			bSkipIsStart = bStart;
			SkipLeft = 16;
			EventFade(FLinearColor::White, 0.f, 1.f, 16);
		}
	}
	else if (bStart)
	{
		if (bEntrance)
		{
			SkipToAfter();
		}
		else if (Part != ENMEntrancePartKind::End)
		{
			bSkipToFade = true;
			SkipToEnd();
		}
		return;
	}
	else if (bSkip && bEntrance)
	{
		SkipToNextWrestler();
		return;
	}
	else if (bSkip && (Part == ENMEntrancePartKind::Ring || Part == ENMEntrancePartKind::Call))
	{
		bSkipToFade = true;
		SkipToEnd();
		return;
	}
	VoiceLeft = FMath::Max(0, VoiceLeft - 1);
	UNMMusicSubsystem* Music = bAfterMatch ? nullptr : UNMMusicSubsystem::Get(GM);
	if (Music)
	{
		Music->Step(PlayMusic, MusicFade, 1, PlayCue);
	}
	GM->StepEntranceCrowd(Updates);
	FadeUpdates = FMath::Min(FadeUpdates + 1, FadeLength);
	if (Flash > 0.f)
	{
		Flash = FMath::Max(0.f, Flash - float(FlashStep));
		FlashStep += 2;
	}
	if (bStageFx)
	{
		StepStageFx();
	}
	StepRevengeStageFx();
	StepRingFx();
	if (PlateT >= 0 && Widget)
	{
		// the plate: in over 32 updates, held, out over 16. The count waits while he poses, so after a long pose it reaches the fade-out on the walk
		PlateT = FMath::Min(PlateT + 1, Part == ENMEntrancePartKind::Pose ? 0x50 : 0xFF);
		const int32 B = PlateT & 0xFF;
		Widget->SetPlateAlpha(B < 0x20 ? B * 8 : B <= 0x80 ? 0xFF : B <= 0x90 ? (0x90 - B) * 16 : 0);
	}
	if (SkipLeft > 0 && --SkipLeft == 0)
	{
		if (bSkipIsStart)
		{
			Finish();
		}
		else
		{
			SkipToNextWrestler();
		}
		return;
	}

	FTransform Before[NM::MaxBodies];
	for (int32 I = 0; I < Wrestlers.Num() && I < NM::MaxBodies; ++I)
	{
		Before[I] = Wrestlers[I]->GetActorTransform();
	}
	if (!(bWm2k && bWmShotHeld))
	{
		ShotSeq.Time += 1.0;
	}
	if (bRevenge && RvHoldProgress >= 0)
	{
		if (RvProgress() >= RvHoldProgress)
		{
			MotionSeq.Time = double(RvHoldResume);
			RvHoldProgress = -1;
		}
	}
	else if (bRevenge && bRvPosing && RvPoseHoldAt >= 0)
	{
		MotionSeq.Time = FMath::Min(MotionSeq.Time + 1.0, double(RvPoseHoldAt));
	}
	else
	{
		MotionSeq.Time += 1.0;
	}
	Advance(ShotSeq, ShotSeq.Time);
	Advance(MotionSeq, MotionSeq.Time);
	if (PartSeq && PartSeq->Active() && PartSeq->Time >= PartSeq->Length)
	{
		bPendingNext = true;
	}
	else if (MotionSeq.Active() && MotionSeq.Time >= MotionSeq.Length)
	{
		StopSeq(MotionSeq);
	}
	if (bRevenge && (Part == ENMEntrancePartKind::Stage || Part == ENMEntrancePartKind::Ramp))
	{
		StepRevengeWalkers();
	}
	else if (bWm2k && bEntrance && WmPart >= 0)
	{
		StepWm2k();
	}
	else
	{
		SyncAnims(Before);
	}
	PlaceStoryPair();
	for (FEntrant& E : Entrants)
	{
		if (E.Anim)
		{
			const float Len = AnimFrames(E.Anim);
			E.Frame += E.Rate;
			if (E.bLoop)
			{
				if (E.Frame >= Len)
				{
					E.Frame -= Len;
				}
			}
			else if (E.Frame > Len - 1.f)
			{
				E.Frame = Len - 1.f;
				if (Part == ENMEntrancePartKind::Pose && E.SecondOf >= 0 && E.Anim != E.Idle && E.Idle)
				{
					Play(E, E.Idle, true, 5);
				}
			}
		}
	}
	for (int32 I = 0; I < Entrants.Num(); ++I)
	{
		FEntrant& En = Entrants[I];
		const int32 Upto = FMath::FloorToInt(En.Frame);
		En.EventFrame = Upto < En.EventFrame ? -1 : En.EventFrame;
		Wrestlers[I]->StepEntranceEvents(En.Anim, En.EventFrame, Upto, En.bShown && En.bSounds);
		En.EventFrame = Upto;
	}
	if (Part == ENMEntrancePartKind::Call && !bHasSet && AnnouncePhase >= 0)
	{
		StepHallAnnounce(Entrants[Who]);
	}
	for (const FEntrant& E : Entrants)
	{
		if (E.bTaunting && E.Frame >= AnimFrames(E.Anim) - 1.f)
		{
			bPendingNext = true;
		}
	}
	FlushPending();
}

void UNMEntrance::EventShowTron()
{
	// a BK2 through UE's Bink system, as every movie here: on a quad filling the view, in front of the set
	Movie = UNMMovie::Open(this, FString::Printf(TEXT("NM_Tron_%d"), Entrants[Who].Tron), true);
	if (!Screen)
	{
		Screen = NewObject<UStaticMeshComponent>(Camera);
		Screen->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
		Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Screen->SetCastShadow(false);
		Screen->AttachToComponent(Camera->GetCameraComponent(), FAttachmentTransformRules::KeepRelativeTransform);
		Screen->RegisterComponent();
		constexpr float Dist = 40.f;
		const float H = 2.f * Dist * FMath::Tan(FMath::DegreesToRadians(FovY * 0.5f)) * 1.02f;
		Screen->SetRelativeLocation(FVector(Dist, 0.f, 0.f));
		Screen->SetRelativeRotation((FRotator(90.f, 0.f, 0.f).Quaternion() * FQuat(FVector::UpVector, FMath::DegreesToRadians(90.f))).Rotator());
		Screen->SetRelativeScale3D(FVector(H * Aspect / 100.f, H / 100.f, 1.f));
	}
	UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, NMPaths::ArenaMaterial);
	if (Movie && Parent)
	{
		UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(Parent, this);
		Mat->SetTextureParameterValue(TEXT("BaseColorTexture"), Movie->GetTexture());
		Screen->SetMaterial(0, Mat);
	}
	Screen->SetVisibility(true);
}

void UNMEntrance::EventHideTron()
{
	if (Screen)
	{
		Screen->SetVisibility(false);
	}
	if (Movie)
	{
		Movie->Close();
		Movie = nullptr;
	}
}

void UNMEntrance::PresentAll(float Alpha, float DeltaSeconds)
{
	GM->PresentEntranceCrowd();
	Advance(ShotSeq, ShotSeq.Time + (bWm2k && bWmShotHeld ? 0.f : Alpha));
	Advance(MotionSeq, MotionSeq.Time + Alpha);
	PlaceStoryPair();
	UCameraComponent* C = Camera->GetCameraComponent();
	C->SetWorldLocation(Camera->GetActorLocation());
	C->SetWorldRotation(bRevenge || (bWm2k && WmPart >= 0) ? FQuat::Slerp(PrevCamRot, CamRot, Alpha) : bHasSet || Camera->AimWeight <= 0.f ? Camera->GetActorQuat() : FQuat::Slerp(PrevCamRot, CamRot, Alpha));
	if (bRevenge)
	{
		PresentRevengeWalkers(Alpha);
		PresentRevengeStageFx(Alpha);
	}
	else if (bWm2k && WmPart >= 0)
	{
		PresentWm2k(Alpha);
	}
	const float Fov = Camera->VerticalFov > 0.f ? Camera->VerticalFov : FovY;
	C->SetFieldOfView(FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f)) * Aspect)));
	PresentStageGlows();
	if (bLog && Updates % 30 == 0 && Alpha < 0.2f && Wrestlers.Num() > 1)
	{
		const FVector Eye = C->GetComponentLocation(), P0 = Wrestlers[0]->GetActorLocation(), P1 = Wrestlers[1]->GetActorLocation();
		const FRotator Rot = C->GetComponentRotation();
		UE_LOG(LogNMEntrance, Log, TEXT("NMENT u%d eye %.0f %.0f %.0f rot %.0f %.0f aim %.2f | %.0f %.0f %.0f yaw %.0f | %.0f %.0f %.0f yaw %.0f"), Updates, Eye.X, Eye.Y, Eye.Z, Rot.Pitch, Rot.Yaw, Camera->AimWeight, P0.X, P0.Y, P0.Z, Wrestlers[0]->GetActorRotation().Yaw, P1.X, P1.Y, P1.Z, Wrestlers[1]->GetActorRotation().Yaw);
	}
	for (int32 I = 0; I < Entrants.Num(); ++I)
	{
		const FEntrant& E = Entrants[I];
		if (E.bShown && E.Anim)
		{
			const float Last = AnimFrames(E.Anim) - 1.f;
			const float Shown = E.Frame + E.Rate * Alpha;
			const float Wrap = E.bLoop && Shown > Last ? FMath::Clamp(Shown - Last, 0.f, 1.f) : 0.f;
			Wrestlers[I]->PresentEntranceAnim(FMath::Min(Shown, Last) / 30.f, Wrap, DeltaSeconds);
			if (bLogPelvis)
			{
				const FVector P = Wrestlers[I]->GetEntrancePelvis();
				UE_LOG(LogNMEntrance, Log, TEXT("NMENTP %d %d %s %.2f %.2f %.2f"), I, Updates, *GetNameSafe(E.Anim), P.X, P.Y, P.Z);
			}
		}
	}
	if (Widget)
	{
		FLinearColor Col = FadeColor;
		Col.A = FadeLength > 0 ? FMath::Lerp(FadeFrom, FadeTo, FMath::Clamp((float(FadeUpdates) + Alpha) / FadeLength, 0.f, 1.f)) : 0.f;
		if (Flash > Col.A * 255.f)
		{
			Col = FLinearColor(1.f, 1.f, 1.f, Flash / 255.f);
		}
		if (bRevenge && bRvStageFx && RvFx.Overlay().A > Col.A)
		{
			Col = RvFx.Overlay();   // Revenge's style flash, drawn before the fade: the fade wins where it is stronger
		}
		if (Part == ENMEntrancePartKind::TitleCard && Col.R <= 0.f)
		{
			Widget->SetCardUnder(Col.A);
			Col.A = 0.f;
		}
		else if (Part == ENMEntrancePartKind::TitleCard)
		{
			Widget->SetCardUnder(0.f);
		}
		Widget->SetFade(Col);
	}
	if (Part == ENMEntrancePartKind::TitleCard)
	{
		PresentCard();
	}
	if (bAfterMatch)
	{
		PresentSceneTexts();
	}
}

void UNMEntrance::Tick(float DeltaSeconds)
{
	if (!bActive)
	{
		return;
	}
	Accumulator += FMath::Min(DeltaSeconds, 0.25f);
	if (bHolding)
	{
		Accumulator = 0.0;
	}
	while (bActive && Accumulator >= StepSeconds)
	{
		Accumulator -= StepSeconds;
		StepUpdate();
		if (bActive && bRevenge && Camera)
		{
			StepRevengeAim();
		}
		else if (bActive && bWm2k && WmPart >= 0 && Camera)
		{
			StepWm2kAim();
		}
		else if (bActive && !bHasSet)
		{
			StepAim();
		}
	}
	if (bActive)
	{
		PresentAll(FMath::Min(1.f, float(Accumulator / StepSeconds)), DeltaSeconds);
		FlushPending();
		PlaceStoryPair();
		if (!FrameShotDir.IsEmpty())
		{
			ProbeFrame(FMath::Min(1.f, float(Accumulator / StepSeconds)));
		}
	}
}

void UNMEntrance::ProbeFrame(float Alpha)
{
	if (Updates < FrameShotFirst || Updates > FrameShotLast || !Camera)
	{
		return;
	}
	const int32 Frame = FrameShotCount++;
	FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s/f%05d_u%04d.png"), *FrameShotDir, Frame, Updates), true, false);
	const UCameraComponent* C = Camera->GetCameraComponent();
	const FVector Eye = C->GetComponentLocation();
	const FRotator Rot = C->GetComponentRotation();
	FString Line = FString::Printf(TEXT("NMENTF %d u%d a%.2f part %d wm %d fade %.2f | cam %.1f %.1f %.1f r %.2f %.2f %.2f fov %.2f"), Frame, Updates, Alpha, int32(Part), bWm2k ? WmPart : -9,
		Widget ? Widget->GetFadeAlpha() : -1.f, Eye.X, Eye.Y, Eye.Z, Rot.Pitch, Rot.Yaw, Rot.Roll, C->FieldOfView);
	if (bWm2k && WmPart >= 0)
	{
		const FTransform PartFrame = WmFrame();
		const FVector L = PartFrame.InverseTransformPosition(Eye), D = PartFrame.InverseTransformVector(Rot.Vector());
		Line += FString::Printf(TEXT(" | wmcam %.2f %.2f %.2f dir %.3f %.3f %.3f"), L.X, L.Y, L.Z, D.X, D.Y, D.Z);
	}
	for (int32 I = 0; I < Entrants.Num() && I < Wrestlers.Num(); ++I)
	{
		const ANMWrestler* W = Wrestlers[I];
		const USkeletalMeshComponent* Skel = W ? W->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
		if (!W || !Skel || W->IsHidden())
		{
			Line += FString::Printf(TEXT(" | %d hidden"), I);
			continue;
		}
		const auto Bone = [Skel](const TCHAR* A, const TCHAR* B) { return Skel->GetBoneIndex(A) != INDEX_NONE ? Skel->GetBoneLocation(A) : Skel->GetBoneLocation(B); };
		const FVector P = W->GetEntrancePelvis(), Fl = Bone(TEXT("foot.L"), TEXT("foot_L")), Fr = Bone(TEXT("foot.R"), TEXT("foot_R"));
		const FVector Hl = Bone(TEXT("hand.L"), TEXT("hand_L")), Hr = Bone(TEXT("hand.R"), TEXT("hand_R"));
		const UNMHandParts* H = W->FindComponentByClass<UNMHandParts>();
		const FEntrant& E = Entrants[I];
		Line += FString::Printf(TEXT(" | %d %s f%.2f act %.1f %.1f %.1f y%.1f pel %.1f %.1f %.1f feet %.1f %.1f hands %.1f %.1f %.1f / %.1f %.1f %.1f hs %d"), I, *GetNameSafe(E.Anim), E.Frame + E.Rate * Alpha,
			W->GetActorLocation().X, W->GetActorLocation().Y, W->GetActorLocation().Z, W->GetActorRotation().Yaw, P.X, P.Y, P.Z, Fl.Z, Fr.Z, Hl.X, Hl.Y, Hl.Z, Hr.X, Hr.Y, Hr.Z, H ? H->GetState() : -1);
	}
	UE_LOG(LogNMEntrance, Log, TEXT("%s"), *Line);
}

void UNMEntrance::Finish()
{
	bActive = false;
	StopRingFx();
	EndCard();
	NMCharacterLight::Reset(GM);
	StopStageFx();
	StopRevengeStageFx();
	for (UNiagaraComponent* S : RvSprites)
	{
		if (S)
		{
			S->DestroyComponent();
		}
	}
	RvSprites.Reset();
	RvSpriteLooks.Reset();
	for (UNiagaraComponent* S : RvScreenSprites)
	{
		if (S)
		{
			S->DestroyComponent();
		}
	}
	RvScreenSprites.Reset();
	if (RvCapture)
	{
		RvCapture->DestroyComponent();
		RvCapture = nullptr;
	}
	RvWalkers.Reset();
	if (bWm2k)
	{
		WmStopTron();
		WmStopFx();
		WmWalkers.Reset();
		WmPart = -1;
		for (const TWeakObjectPtr<AActor>& A : SetActors)
		{
			if (const AStaticMeshActor* Mesh = Cast<AStaticMeshActor>(A.Get()))
			{
				const UStaticMesh* SM = Mesh->GetStaticMeshComponent() ? Mesh->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
				if (const FTransform* Rest = SM ? WmGateRest.Find(SM->GetFName()) : nullptr)
				{
					A->SetActorTransform(*Rest);
				}
			}
		}
		WmGateRest.Reset();
		if (TintMat && Camera)
		{
			Camera->GetCameraComponent()->PostProcessSettings.AddBlendable(TintMat, 0.f);
		}
	}
	EventHideTron();
	StopVoice();
	StopLine();
	PartSeq = nullptr;
	if (bHasSet && !bStory)   // a scene's hand-off leaves the theme playing: the scene goes on with it
	{
		if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(GM))
		{
			Music->Step(0, 0, 1);
		}
	}
	if (!bStory)
	{
		if (UNMCrowd* C = EventCrowd())
		{
			C->HoldSilent(false);   // a StopCrowd event of the entrances: the match has its crowd back
		}
	}
	StopSeq(ShotSeq);
	StopSeq(MotionSeq);
	ShowSet(false);
	for (FEntrant& E : Entrants)
	{
		if (E.Belt)
		{
			E.Belt->DestroyComponent();   // the match builds the body anew: no belt from FIGHT! on
			E.Belt = nullptr;
		}
		for (const TPair<int32, USceneComponent*>& I : E.Items)
		{
			NMEntranceItems::Release(I.Value);
		}
		E.Items.Reset();
		E.ItemWalk = E.ItemPose = NAME_None;
		E.ItemAnimsFrom = -1;
	}
	for (ANMWrestler* W : Wrestlers)
	{
		W->SetEntranceBody(false);   // the match's body: NM loads it fresh, so nothing comes off on screen
		W->SetActorHiddenInGame(false);
		W->EndEntranceHands();
		W->RestoreReelPresentation();
	}
	if (Widget)
	{
		Widget->RemoveFromParent();
	}
	if (Camera)
	{
		Camera->Destroy();
	}
	if (Events)
	{
		Events->Destroy();
	}
	if (Nobody)
	{
		Nobody->Destroy();
	}
	UE_LOG(LogNMEntrance, Log, TEXT("NMENT done at update %d"), Updates);
}
