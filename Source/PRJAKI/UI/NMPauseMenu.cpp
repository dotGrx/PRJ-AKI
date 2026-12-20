#include "UI/NMPauseMenu.h"
#include "FX/NMMatchFxData.h"
#include "Core/NMGameInstance.h"
#include "Audio/NMMusic.h"

#include "Arena/NMCrowd.h"
#include "Camera/NMMatchCamera.h"
#include "Match/NMMatchGameMode.h"
#include "Match/NMReferee.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "UI/NMPauseArtData.h"
#include "TextureResource.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMPause, Log, All);

namespace
{

	const UNMPauseLayoutData& Layout() { return UNMPauseLayoutData::Get(); }
	FIntPoint SpritePlace(int32 I) { const TArray<FIntPoint>& L = Layout().SpritePlaces; return L.IsValidIndex(I) ? L[I] : FIntPoint::ZeroValue; }
	int32 RowHint(int32 Row) { const TArray<ENMPausePrompt>& L = Layout().RowPrompts; return L.IsValidIndex(Row) && L[Row] == ENMPausePrompt::Change ? 0x4DE : 0x4DD; }
	int32 RowCursor(int32 Row) { const TArray<int32>& L = Layout().RowCursorSprites; return 0x4C5 + (L.IsValidIndex(Row) ? L[Row] : 0); }
	int32 PanelSize(int32 Step) { const TArray<int32>& L = Layout().PanelOpening; return L.IsValidIndex(Step) ? L[Step] : 0; }

	constexpr int32 SfxMove = 132;
	constexpr int32 SfxSelect = 131;
	constexpr int32 SfxPause = 138;
	constexpr float NavThreshold = 0.5f;
}

bool UNMPauseMenu::bAttitudeOn = true;
bool UNMPauseMenu::bReplayKnown = false;
bool UNMPauseMenu::bReplayOn = true;

void UNMPauseMenu::Setup(ANMReferee* InReferee, UNMCrowd* InCrowd, ANMMatchCamera* InCamera)
{
	Referee = InReferee;
	Crowd = InCrowd;
	Camera = InCamera;
	const UNMGameInstance* OptionsGI = UNMGameInstance::Get(this);
	bCameraOn = !OptionsGI || !OptionsGI->Setup.bActive || OptionsGI->Options.Camera == 0;
	// every kind but a plain single forces CAMERA OFF and greys CAMERA and REPLAY
	Disabled[4] = Disabled[5] = false;
	// a Championship match: REMATCH greyed; it is replayed only through the story's Retry
	Disabled[1] = Referee && (uint32(Referee->GetRules().MatchFlags) & NMMatchType::Story) != 0;
	if (Referee && (uint32(Referee->GetRules().MatchFlags) & 0x91000u) != 0x1000u)
	{
		bCameraOn = false;
		Disabled[4] = Disabled[5] = true;
	}
	if (NM::InArea())
	{
		bCameraOn = false;
		Disabled[4] = Disabled[5] = true;
	}
	if (Camera)
	{
		Camera->SetWideCamera(!bCameraOn);
	}
	// the replay option outlives a rematch
	if (Referee)
	{
		if (bReplayKnown)
		{
			Referee->SetReplayOption(bReplayOn);
		}
		else
		{
			bReplayOn = Referee->GetReplayOption();
			bReplayKnown = true;
		}
		// a cage match turns the in-match replay off for this match only
		if (uint32(Referee->GetRules().MatchFlags) & NMMatchType::Cage)
		{
			Referee->SetReplayOption(false);
		}
		if (NM::InArea())
		{
			Referee->SetReplayOption(false);
		}
		UE_LOG(LogNMPause, Log, TEXT("NMPAUSE setup: kind %X,%s camera %s%s, replay %s%s (the player's %s)"), Referee->GetRules().MatchFlags,
			Disabled[1] ? TEXT(" rematch (greyed),") : TEXT(""), bCameraOn ? TEXT("ON") : TEXT("OFF"),
			Disabled[4] ? TEXT(" (greyed)") : TEXT(""), Referee->GetReplayOption() ? TEXT("ON") : TEXT("OFF"), Disabled[5] ? TEXT(" (greyed)") : TEXT(""),
			bReplayOn ? TEXT("ON") : TEXT("OFF"));
	}
}

bool UNMPauseMenu::StepPanel(bool bOpen)
{
	DrawStep = PanelStep;
	if (bOpen)
	{
		if (PanelStep + 1 < 7)
		{
			++PanelStep;
			return false;
		}
		PanelStep = 6;
	}
	else
	{
		if (PanelStep - 1 >= 0)
		{
			--PanelStep;
			return false;
		}
		PanelStep = 0;
	}
	return true;
}

void UNMPauseMenu::MoveSound() const
{
	if (Crowd)
	{
		Crowd->PlayVoice(SfxMove, 1.f, false, true);
	}
	UE_LOG(LogNMPause, Log, TEXT("NMPAUSE sfx %d"), SfxMove);
}

void UNMPauseMenu::SelectSound() const
{
	if (Crowd)
	{
		Crowd->PlayVoice(SfxSelect, 1.f, false, true);
	}
	UE_LOG(LogNMPause, Log, TEXT("NMPAUSE sfx %d"), SfxSelect);
}

int32 UNMPauseMenu::RunMenu()
{
	int32 Out = 0;
	bool bClosed = false;
	bText = false;
	if (Owner == 0)
	{
		bClosed = StepPanel(false);
	}
	else if (!StepPanel(true))
	{
		Player = Owner - 1;
		Confirm = 0;
		Cursor = 0;
	}
	else
	{
		Player = Owner - 1;
		const bool bPressA = (OwnerPressed & int32(ENMButton::A)) != 0;
		if (Confirm == 0)
		{
			if (bUp)
			{
				do
				{
					if (--Cursor < 0)
					{
						Cursor = 6;
					}
				} while (Disabled[Cursor]);
				MoveSound();
			}
			if (bDown)
			{
				do
				{
					if (++Cursor > 6)
					{
						Cursor = 0;
					}
				} while (Disabled[Cursor]);
				MoveSound();
			}
			UE_CLOG(bUp || bDown, LogNMPause, Log, TEXT("NMPAUSE cursor %d"), Cursor);
			if (bPressA)
			{
				switch (Cursor)
				{
				case 0:
					Out = 2;
					break;
				case 1:
				case 2:
					Confirm = 2;
					break;
				case 3:
					bAttitudeOn = !bAttitudeOn;
					break;
				case 4:
					bCameraOn = !bCameraOn;
					if (Camera)
					{
						Camera->SetWideCamera(!bCameraOn);
					}
					break;
				case 6:
					bReelRequest = true;
					break;
				default:
					bReplayOn = !bReplayOn;
					if (Referee)
					{
						Referee->SetReplayOption(bReplayOn);
					}
					break;
				}
				UE_LOG(LogNMPause, Log, TEXT("NMPAUSE select %d: attitude %d camera %d replay %d confirm %d"), Cursor, bAttitudeOn ? 1 : 0,
					bCameraOn ? 1 : 0, bReplayOn ? 1 : 0, Confirm);
				SelectSound();
			}
		}
		else
		{
			if (bUp || bDown)
			{
				Confirm = ((Confirm - 1) ^ 1) + 1;
				MoveSound();
				UE_LOG(LogNMPause, Log, TEXT("NMPAUSE confirm %d"), Confirm);
			}
			if (bPressA)
			{
				if (Confirm == 1)
				{
					Out = Cursor + 2;
					if (Referee)
					{
						Referee->QuitMatch();
					}
					if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(Referee))
					{
						Music->SetVolume(Music->OptionVolume());
					}
					bQuit = Cursor == 2;
					bRematch = Cursor == 1;
					UE_LOG(LogNMPause, Log, TEXT("NMPAUSE %s: YES"), Cursor == 1 ? TEXT("rematch") : TEXT("quit"));
				}
				else
				{
					Confirm = 0;
					UE_LOG(LogNMPause, Log, TEXT("NMPAUSE confirm NO"));
				}
				SelectSound();
			}
		}
		bText = true;
	}
	if (!bClosed)
	{
		if (SoundCounter >= 0)
		{
			if (Crowd)
			{
				Crowd->StopAll();
			}
			if (--SoundCounter < 0)
			{
				if (Crowd)
				{
					Crowd->PlayVoice(SfxPause, 1.f, false, true);
				}
				UE_LOG(LogNMPause, Log, TEXT("NMPAUSE sfx %d"), SfxPause);
			}
		}
		else if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(Referee))
		{
			Music->SetVolume(0);
		}
		bOverlayShown = true;
		if (Out == 0)
		{
			Out = 1;
		}
	}
	else
	{
		if (bOverlayShown)
		{
			SoundCounter = 3;
			if (UNMMusicSubsystem* Music = UNMMusicSubsystem::Get(Referee))
			{
				Music->SetVolume(Music->OptionVolume());
			}
		}
		bOverlayShown = false;
	}
	return Out;
}

void UNMPauseMenu::Step(const FNMPadFrame Pads[2], const bool bHuman[2], int32 MatchFrame)
{
	// the port's stick / D-pad share one axis, so the button edges are taken here (NM has no repeat)
	for (int32 I = 0; I < 2; ++I)
	{
		const float Y = FMath::Abs(Pads[I].Stick.Y) >= FMath::Abs(Pads[I].Analog.Y) ? float(Pads[I].Stick.Y) : float(Pads[I].Analog.Y);
		const bool bNowUp = Y >= NavThreshold, bNowDown = Y <= -NavThreshold;
		if (I == Owner - 1)
		{
			bUp = bNowUp && !PrevUp[I];
			bDown = bNowDown && !PrevDown[I];
			OwnerPressed = Pads[I].Pressed;
		}
		PrevUp[I] = bNowUp;
		PrevDown[I] = bNowDown;
	}
	if (Owner == 0)
	{
		bUp = bDown = false;
		OwnerPressed = 0;
	}

	const int32 Previous = Result;
	Result = RunMenu();
	if (Result > 1)
	{
		if (Result != 2)
		{
			ExitTimer = 60;
		}
		Owner = 0;
	}
	if (ExitTimer == 0)
	{
		if (Owner == 0)
		{
			const bool bAllowed = (!Referee || (Referee->CanPause() && !Referee->IsAreaTransit())) && !bFadingIn;
			for (int32 I = 0; I < 2; ++I)
			{
				if (bHuman[I] && (Pads[I].Pressed & int32(ENMButton::Start)))
				{
					if (bAllowed)
					{
						Owner = I + 1;
						UE_LOG(LogNMPause, Log, TEXT("NMPAUSE open by controller %d at NMF %d"), Owner, MatchFrame);
					}
					else
					{
						UE_LOG(LogNMPause, Log, TEXT("NMPAUSE refused at NMF %d"), MatchFrame);
					}
				}
			}
		}
		else if (Pads[Owner - 1].Pressed & (int32(ENMButton::B) | int32(ENMButton::Start) | int32(ENMButton::CDown)))
		{
			// B / Start close the whole menu from anywhere, the confirm screen too; Xbox B is the port's C-down
			Owner = 0;
			UE_LOG(LogNMPause, Log, TEXT("NMPAUSE close at NMF %d"), MatchFrame);
		}
	}
	else if (ExitTimer < 2)
	{
		if (Referee)
		{
			Referee->BeginQuitFade();
		}
		if (Crowd)
		{
			Crowd->FadeAllOut(60);
		}
	}
	else
	{
		--ExitTimer;
	}
	if (Crowd)
	{
		Crowd->SetPaused(Result != 0 || (Referee && Referee->IsHudLocked()));
	}
	UE_CLOG((Previous != 0) != (Result != 0), LogNMPause, Log, TEXT("NMPAUSE %s at NMF %d"), Result != 0 ? TEXT("frozen") : TEXT("running"), MatchFrame);
}

bool UNMPauseWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return true;
	}
	Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("NMPause"));
	WidgetTree->RootWidget = Root;
	for (int32 I = 0; I < 3; ++I)
	{
		UImage* R = AddImage();
		R->SetColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 128.f / 255.f));
		Rects.Add(R);
	}
	for (int32 I = 0; I < 16; ++I)
	{
		Sprites.Add(AddImage());
	}
	return true;
}

UImage* UNMPauseWidget::AddImage()
{
	UImage* Img = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(Img);
	CanvasSlot->SetAutoSize(false);
	Img->SetVisibility(ESlateVisibility::Hidden);
	return Img;
}

UTexture2D* UNMPauseWidget::TextureFor(int32 Image, int32 Palette)
{
	const int32 Key = (Image << 16) | Palette;
	if (TObjectPtr<UTexture2D>* Found = TextureCache.Find(Key))
	{
		return *Found;
	}
	const UNMPauseArtData* Art = UNMPauseArtData::Get();
	UTexture2D* T = nullptr;
	if (Art)
	{
		const auto Word = [Palette](const FNMPauseWord& W) -> UTexture2D* { return Palette == 0x4C5 ? W.Normal.Get() : Palette == 0x4C6 ? W.Greyed.Get() : nullptr; };
		const int32 Player = Palette - 0x4C7;
		switch (Image)
		{
		case 0x4CB: T = Art->PauseTitle.IsValidIndex(Player) ? Art->PauseTitle[Player].Get() : nullptr; break;
		case 0x4CC: case 0x4CD: case 0x4CE: case 0x4CF:
			T = Player == Image - 0x4CC && Art->ControllerNumber.IsValidIndex(Player) ? Art->ControllerNumber[Player].Get() : nullptr; break;
		case 0x4D0: T = Word(Art->Cursor); break;
		case 0x4D1: T = Word(Art->ContinueMatch); break;
		case 0x4D2: T = Word(Art->QuitMatch); break;
		case 0x4D4: T = Word(Art->Rematch); break;
		case 0x4D5: T = Word(Art->CameraOff); break;
		case 0x4D6: T = Word(Art->CameraOn); break;
		case 0x4D7: T = Word(Art->AttitudeOff); break;
		case 0x4D8: T = Word(Art->AttitudeOn); break;
		case 0x4D9: T = Word(Art->ReplayOff); break;
		case 0x4DA: T = Word(Art->ReplayOn); break;
		case 0x4DB: T = Word(Art->Cancel); break;
		case 0x4DC: T = Word(Art->Select); break;
		case 0x4DD: T = Word(Art->Set); break;
		case 0x4DE: T = Word(Art->Change); break;
		case 0x4E0: T = Word(Art->RestartMatchQuestion); break;
		case 0x4E1: T = Word(Art->QuitMatchQuestion); break;
		case 0x4E2: T = Word(Art->Yes); break;
		case 0x4E3: T = Word(Art->No); break;
		case 0x4E5: T = Palette == 0x4E4 ? Art->ButtonA.Get() : nullptr; break;
		case 0x4E7: T = Palette == 0x4E6 ? Art->ButtonsStartB.Get() : nullptr; break;
		case 0x4E9: T = Palette == 0x4E8 ? Art->Arrows.Get() : nullptr; break;
		case 0x4F0: T = Word(Art->HighlightReel); break;
		default: break;
		}
	}
	if (!T)
	{
		UE_LOG(LogNMPause, Error, TEXT("NMPAUSE no art for image 0x%X palette 0x%X (DA_PauseMenuArt, PRJAKI_ONLY=pauseart)"), Image, Palette);
		return nullptr;
	}
	TextureCache.Add(Key, T);
	return T;
}

void UNMPauseWidget::PlaceRect(UImage* Img, float X0, float Y0, float X1, float Y1) const
{
	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Img->Slot))
	{
		CanvasSlot->SetPosition(FVector2D(OffsetX + X0 * ScaleX, Y0 * ScaleY));
		CanvasSlot->SetSize(FVector2D((X1 - X0) * ScaleX, (Y1 - Y0) * ScaleY));
	}
}

void UNMPauseWidget::DrawAt(int32& Used, int32 Image, int32 Palette, float X, float Y)
{
	UTexture2D* T = TextureFor(Image, Palette);
	if (!T || !Sprites.IsValidIndex(Used))
	{
		return;
	}
	UImage* Img = Sprites[Used++];
	if (Img->GetBrush().GetResourceObject() != T)
	{
		Img->SetBrushFromTexture(T, false);
	}
	PlaceRect(Img, X, Y, X + T->GetSizeX(), Y + T->GetSizeY());
	Img->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UNMPauseWidget::Draw(int32& Used, int32 Image, int32 Palette)
{
	const int32 I = Image - 0x4C5;
	DrawAt(Used, Image, Palette, SpritePlace(I).X, SpritePlace(I).Y);
}

void UNMPauseWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const ANMMatchGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
	const UNMPauseMenu* Menu = GM ? GM->GetPauseMenu() : nullptr;
	if (!Menu || !Root)
	{
		return;
	}
	Root->SetVisibility(GM->IsReelOpen() ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
	const FVector2D Size = MyGeometry.GetLocalSize();
	const float Width43 = Size.Y * 4.f / 3.f;
	OffsetX = (Size.X - Width43) * 0.5f;
	ScaleX = Width43 / 480.f;
	ScaleY = Size.Y / 240.f;

	const int32 D = PanelSize(FMath::Clamp(Menu->GetPanelStep(), 0, 6));
	const bool bPanel = D > 0;
	for (UImage* R : Rects)
	{
		R->SetVisibility(bPanel ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (bPanel)
	{
		PlaceRect(Rects[0], 155.f, 115.f - D, 325.f, 133.f + D);
		PlaceRect(Rects[1], 240.f - 3 * D, 183.f, 240.f + 3 * D, 200.f);
		PlaceRect(Rects[2], 240.f - 2 * D, 41.f, 240.f + 2 * D, 58.f);
	}
	int32 Used = 0;
	if (Menu->IsTextShown())
	{
		const int32 Normal = 0x4C5, Grey = 0x4C6;
		const int32 Row = Menu->GetCursor();
		const auto PutCursor = [&](int32 Beside)
		{
			const int32 I = Beside - 0x4C5;
			DrawAt(Used, 0x4D0, Normal, SpritePlace(I).X - 16.f, SpritePlace(I).Y);
		};
		if (Menu->GetConfirm() == 0)
		{
			Draw(Used, 0x4D1, Normal);
			Draw(Used, 0x4D4, Menu->IsItemDisabled(1) ? Grey : Normal);
			Draw(Used, 0x4D2, Menu->IsItemDisabled(2) ? Grey : Normal);
			Draw(Used, UNMPauseMenu::IsAttitudeOn() ? 0x4D8 : 0x4D7, Normal);
			Draw(Used, Menu->IsCameraOn() ? 0x4D6 : 0x4D5, Menu->IsItemDisabled(4) ? Grey : Normal);
			const ANMReferee* Ref = GM->GetReferee();
			Draw(Used, (!Ref || Ref->GetReplayOption()) ? 0x4DA : 0x4D9, Menu->IsItemDisabled(5) ? Grey : Normal);
			DrawAt(Used, 0x4F0, Menu->IsItemDisabled(6) ? Grey : Normal, 0xB0, 0xA6);
			Draw(Used, RowHint(Row), Normal);
			if (Row == 6)
			{
				DrawAt(Used, 0x4D0, Normal, 0xB0 - 16.f, 0xA6);
			}
			else
			{
				PutCursor(RowCursor(Row));
			}
		}
		else
		{
			Draw(Used, 0x4E2, Normal);
			Draw(Used, 0x4E3, Normal);
			Draw(Used, Row == 1 ? 0x4E0 : 0x4E1, Normal);
			PutCursor(Menu->GetConfirm() == 1 ? 0x4E2 : 0x4E3);
			Draw(Used, 0x4DD, Normal);
		}
		Draw(Used, 0x4E7, 0x4E6);
		Draw(Used, 0x4E9, 0x4E8);
		Draw(Used, 0x4E5, 0x4E4);
		Draw(Used, 0x4DB, Normal);
		Draw(Used, 0x4DC, Normal);
		const int32 PlayerPal = 0x4C7 + Menu->GetPlayer();
		Draw(Used, 0x4CB, PlayerPal);
		Draw(Used, 0x4CC + Menu->GetPlayer(), PlayerPal);
	}
	for (int32 I = Used; I < Sprites.Num(); ++I)
	{
		Sprites[I]->SetVisibility(ESlateVisibility::Hidden);
	}
}
