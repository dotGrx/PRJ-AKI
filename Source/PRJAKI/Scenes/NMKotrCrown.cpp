
#include "Scenes/NMKotrCrown.h"

#include "Arena/NMArena.h"
#include "Arena/NMCrowd.h"
#include "Audio/NMSfx.h"
#include "Core/NMData.h"
#include "Entrance/NMEntrance.h"
#include "Entrance/NMEntranceItems.h"
#include "FrontEnd/NMFrontEnd.h"
#include "Core/NMGameInstance.h"
#include "Match/NMMatchPlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundBase.h"
#include "Core/NMPaths.h"
#include "Core/NMAssetIndex.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMKotrCrown, Log, All);

namespace
{
	// One held camera key, from NM's drawn space; vertical FOV 33.
	const FVector CamEye(0.f, -270.f, 248.f);
	constexpr float FovY = 33.f;
	const FVector ChampionAt(0.f, 150.f, 90.f);
	const FVector TeamChampionAt(45.f, 150.f, 90.f);
	const FVector TeamPartnerAt(-45.f, 150.f, 90.f);
	constexpr float BandTop = 48.f, BandBottom = 170.f;
	constexpr int32 BlackHold = 30;
	constexpr int32 TextRise = 36;
	constexpr int32 KA = int32(ENMButton::A), KB = int32(ENMButton::B), KStart = int32(ENMButton::Start);
}

ANMKotrCrownGameMode::ANMKotrCrownGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	PlayerControllerClass = ANMMatchPlayerController::StaticClass();
	DefaultPawnClass = nullptr;
	HUDClass = nullptr;
}

void ANMKotrCrownGameMode::StartPlay()
{
	Super::StartPlay();
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	FString Row = GI && GI->Setup.bActive ? GI->Setup.Row[0] : FString(TEXT("TheRock"));
	const int32 Costume = GI && GI->Setup.bActive ? GI->Setup.Costume[0] & 3 : 0;
	const int32 Id = ANMFrontEndGameMode::IdOfRow(Row);
	NameArt = FString::Printf(TEXT("txt_name_%d_%d"), Id, Costume);
	FString PadScript;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMCrownPad1="), PadScript, false))
	{
		Script = ANMMatchGameMode::ParseScript(PadScript);
	}
	// -NMCrownCmds="<update>:<console command>;..." ('~' a space), e.g. "NMShotUI~<path>".
	FString CmdList;
	if (FParse::Value(FCommandLine::Get(), TEXT("NMCrownCmds="), CmdList, false))
	{
		TArray<FString> Parts;
		CmdList.ParseIntoArray(Parts, TEXT(";"));
		for (const FString& Part : Parts)
		{
			FString At, What;
			if (Part.Split(TEXT(":"), &At, &What))
			{
				ProbeCmds.Add({ FCString::Atoi(*At), What.Replace(TEXT("~"), TEXT(" ")) });
			}
		}
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FString PartnerRow = GI && GI->Setup.bActive && (GI->Setup.MatchFlags & int32(NMMatchType::Tag)) ? GI->Setup.Row[1] : FString();
	const int32 PartnerCostume = GI ? GI->Setup.Costume[1] & 3 : 0;
	bTeam = !PartnerRow.IsEmpty();
	PartnerNameArt = bTeam ? FString::Printf(TEXT("txt_name_%d_%d"), ANMFrontEndGameMode::IdOfRow(PartnerRow), PartnerCostume) : FString();
	Champion = GetWorld()->SpawnActor<ANMFrontEndModel>(ANMFrontEndModel::StaticClass(), FTransform::Identity, Params);
	if (Champion)
	{
		Champion->SetWrestler(Row, Costume);
		Champion->SetActorLocationAndRotation(bTeam ? TeamChampionAt : ChampionAt, FRotator::ZeroRotator);   // Yaw 0 faces a camera looking along +Y.
		// Loops every 4.0 s, as the original's.
		Champion->Play(TEXT("A_31CA"), true);
		Belt = AttachBelt(Champion, Row, Costume);
		HoldItems(Champion, Row, Costume);
	}
	if (bTeam)
	{
		Partner = GetWorld()->SpawnActor<ANMFrontEndModel>(ANMFrontEndModel::StaticClass(), FTransform::Identity, Params);
		if (Partner)
		{
			Partner->SetWrestler(PartnerRow, PartnerCostume);
			Partner->SetActorLocationAndRotation(TeamPartnerAt, FRotator::ZeroRotator);
			Partner->Play(TEXT("A_31CB"), true);
			PartnerBelt = AttachBelt(Partner, PartnerRow, PartnerCostume);
			HoldItems(Partner, PartnerRow, PartnerCostume);
		}
	}
	{
		const UNMArenaData* Arena = ANMWorldSettings::ArenaOf(this);
		UClass* Class = Arena && Arena->CrowdSound ? Arena->CrowdSound.Get() : UNMCrowd::StaticClass();
		Crowd = NewObject<UNMCrowd>(this, Class);
		Crowd->Setup(GetWorld(), TArray<ANMWrestler*>(), LoadObject<UNMEngineConfig>(nullptr, NMPaths::EngineData, nullptr, LOAD_NoWarn));
		Crowd->OnCrowdCode(0);
	}
	Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform(FRotator(0.f, 90.f, 0.f), CamEye), Params);
	if (Camera)
	{
		UCameraComponent* C = Camera->GetCameraComponent();
		C->bConstrainAspectRatio = false;
		C->bOverrideAspectRatioAxisConstraint = true;
		C->AspectRatioAxisConstraint = EAspectRatioAxisConstraint::AspectRatio_MaintainYFOV;
		constexpr float Aspect = 16.f / 9.f;
		C->SetAspectRatio(Aspect);
		C->SetFieldOfView(FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(FovY * 0.5f)) * Aspect)));
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			PC->SetViewTarget(Camera);
		}
	}
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		Widget = CreateWidget<UNMKotrCrownWidget>(PC, UNMKotrCrownWidget::StaticClass());
		if (Widget)
		{
			Widget->AddToViewport();
		}
	}
	if (GetGameInstance() && GetGameInstance()->GetGameViewportClient())
	{
		GetGameInstance()->GetGameViewportClient()->SetForceDisableSplitscreen(true);
	}
	UE_LOG(LogNMKotrCrown, Log, TEXT("NMKOTR crowning: %s type %d%s%s, belt %d, arena %d"), *Row, Costume + 1, bTeam ? TEXT(" and partner ") : TEXT(""), *PartnerRow,
		GI ? GI->Setup.Belt : -1, GI ? GI->Setup.Arena : -1);
}

UStaticMeshComponent* ANMKotrCrownGameMode::AttachBelt(ANMFrontEndModel* Model, const FString& Row, int32 Costume)
{
	// The title changes hands after the scene, so the holder is the one the save still names.
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (!GI || !Model || GI->Setup.Belt < 0 || GI->Setup.Belt >= UNMSaveGame::NumTitles)
	{
		return nullptr;
	}
	const int32 Title = GI->Setup.Belt;
	const FNMChampion& C = GI->Champion(Title);
	const bool bHolder = (!C.Row.IsEmpty() && C.Row == Row && (C.Costume & 3) == Costume)
		|| (Title == 1 && !C.PartnerRow.IsEmpty() && C.PartnerRow == Row && (C.PartnerCostume & 3) == Costume);
	if (!bHolder)
	{
		return nullptr;
	}
	const int32 Id = ANMFrontEndGameMode::IdOfRow(Row);
	const int32 Tex = Title == 0 && Id == 2 ? 7 : Title;   // The World title's skull belt for wrestler id 2.
	static const int32 TitleTex[9] = { 0x27, 0x29, 0x2B, 0x2D, 0x2F, 0x35, 0x31, 0x33, 0x37 };
	UStaticMesh* BeltMesh = UNMEntrance::BeltModel(Id, Costume);
	const FString MatName = FString::Printf(TEXT("nm_tex_%04X"), TitleTex[FMath::Clamp(Tex, 0, 8)]);
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *NMPaths::Object(NMPaths::BeltMaterials, *MatName), nullptr, LOAD_NoWarn);
	USkeletalMeshComponent* Body = Model->FindComponentByClass<USkeletalMeshComponent>();
	if (!BeltMesh || !Mat || !Body || Body->GetBoneIndex(TEXT("chest")) == INDEX_NONE)
	{
		UE_LOG(LogNMKotrCrown, Error, TEXT("NMKOTR %s's belt %d can't be drawn (model, material or chest bone missing)"), *Row, Title);
		return nullptr;
	}
	UStaticMeshComponent* Worn = NewObject<UStaticMeshComponent>(Model, TEXT("CrownBelt"));
	Worn->SetStaticMesh(BeltMesh);
	Worn->SetMaterial(0, Mat);
	Worn->SetMobility(EComponentMobility::Movable);
	Worn->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const USkeletalMesh* Asset = Body->GetSkeletalMeshAsset();
	const bool bSocket = Asset && Asset->FindSocket(UNMEntrance::BeltSocket);
	Worn->SetupAttachment(Body, bSocket ? UNMEntrance::BeltSocket : FName(TEXT("chest")));
	Worn->RegisterComponent();
	Worn->SetRelativeTransform(bSocket ? FTransform::Identity : UNMEntrance::BeltDefault(Asset));
	UE_LOG(LogNMKotrCrown, Log, TEXT("NMKOTR %s wears belt %d"), *Row, Title);
	return Worn;
}

void ANMKotrCrownGameMode::HoldItems(ANMFrontEndModel* Model, const FString& Row, int32 Costume)
{
	// Held whether or not a title is at stake.
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	if (!GI || !GI->Setup.bActive || !Model)
	{
		return;
	}
	const TArray<FNMEntranceItem>* Items = NMEntranceItems::ForCostume(Row, Costume & 3);
	USkeletalMeshComponent* Body = Model->FindComponentByClass<USkeletalMeshComponent>();
	for (int32 I = 0; Items && Body && I < Items->Num(); ++I)
	{
		NMEntranceItems::Hold(Model, Body, (*Items)[I]);
	}
}

int32 ANMKotrCrownGameMode::ReadPress()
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
	const int32 Pressed = Held & ~PrevHeld[0];
	PrevHeld[0] = Held;
	return Pressed;
}

void ANMKotrCrownGameMode::Step()
{
	++Update;
	for (int32 I = ProbeCmds.Num() - 1; I >= 0; --I)
	{
		if (ProbeCmds[I].Key == Update)
		{
			if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
			{
				PC->ConsoleCommand(ProbeCmds[I].Value);
			}
			ProbeCmds.RemoveAt(I);
		}
	}
	const int32 Pressed = ReadPress();
	if (Crowd)
	{
		Crowd->StepScene();
	}
	if (Champion)
	{
		Champion->Step();
	}
	if (Partner)
	{
		Partner->Step();
	}
	if (Update == 120)
	{
		NMSfx::Play2D(this, 125, 1.f, 0);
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
			if (UNMGameInstance* GI = UNMGameInstance::Get(this))
			{
				GI->Entry = ENMFrontEndEntry::KotrCrowned;
			}
			UE_LOG(LogNMKotrCrown, Log, TEXT("NMKOTR crowning over at update %d"), Update);
			UGameplayStatics::OpenLevel(this, NMPaths::FrontEndMap);
		}
		return;
	}
	if (Update <= BlackHold)
	{
		return;
	}
	Black = FMath::Max(0, Black - 0x10);
	TextAlpha = FMath::Min(255, (Update - BlackHold) * 255 / TextRise);
	// Ends at once, even while fading in.
	if (Pressed & (KA | KB | KStart))
	{
		bLeaving = true;
		UE_LOG(LogNMKotrCrown, Log, TEXT("NMKOTR crowning: a button at update %d"), Update);
	}
}

void ANMKotrCrownGameMode::Tick(float DeltaSeconds)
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
	if (Champion && !bTravelling)
	{
		Champion->Present(FMath::Min(1.f, float(Accumulator / NM::FrameTime)), DeltaSeconds);
	}
	if (Partner && !bTravelling)
	{
		Partner->Present(FMath::Min(1.f, float(Accumulator / NM::FrameTime)), DeltaSeconds);
	}
	if (Crowd && !bTravelling)
	{
		Crowd->UpdatePresentation();
	}
}

bool UNMKotrCrownWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return true;
	}
	Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("NMKotrCrown"));
	WidgetTree->RootWidget = Root;
	Shade = Add();
	BarTop = Add();
	BarBottom = Add();
	Congrats = Add();
	Name = Add();
	Name2 = Add();
	WhiteOut = Add();
	return true;
}

UImage* UNMKotrCrownWidget::Add()
{
	UImage* Img = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	if (UCanvasPanelSlot* S = Root->AddChildToCanvas(Img))
	{
		S->SetAutoSize(false);
	}
	Img->SetVisibility(ESlateVisibility::Hidden);
	return Img;
}

UTexture2D* UNMKotrCrownWidget::Tex(const FString& N)
{
	if (TObjectPtr<UTexture2D>* Found = Cache.Find(N))
	{
		return *Found;
	}
	UTexture2D* T = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, N);
	if (!T)
	{
		UE_LOG(LogNMKotrCrown, Error, TEXT("NMKOTR no texture %s"), *N);
	}
	Cache.Add(N, T);
	return T;
}

void UNMKotrCrownWidget::Place(UImage* Img, float X0, float Y0, float X1, float Y1, const FLinearColor& Color, bool bFullWidth)
{
	if (!Img)
	{
		return;
	}
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Img->Slot))
	{
		const float L = bFullWidth ? 0.f : OffsetX + X0 * ScaleX;
		const float R = bFullWidth ? ViewW : OffsetX + X1 * ScaleX;
		S->SetPosition(FVector2D(L, Y0 * ScaleY));
		S->SetSize(FVector2D(R - L, (Y1 - Y0) * ScaleY));
	}
	Img->SetColorAndOpacity(Color);
	Img->SetVisibility(Color.A > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
}

void UNMKotrCrownWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const ANMKotrCrownGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMKotrCrownGameMode>() : nullptr;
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
	Place(BarTop, 0.f, 0.f, 480.f, BandTop, FLinearColor::Black, true);
	Place(BarBottom, 0.f, BandBottom, 480.f, 240.f, FLinearColor::Black, true);
	Place(Shade, 0.f, BandTop, 480.f, BandBottom, FLinearColor(0.f, 0.f, 0.f, float(GM->GetBlack()) / 255.f), true);
	const float TA = float(GM->GetTextAlpha()) / 255.f;
	if (UTexture2D* T = Tex(TEXT("txt_kr_congrats")))
	{
		Congrats->SetBrushFromTexture(T, false);
		const float W = float(T->GetSizeX()), H = float(T->GetSizeY());
		Place(Congrats, 240.f - W * 0.5f, 20.f, 240.f + W * 0.5f, 20.f + H, FLinearColor(1.f, 1.f, 1.f, TA));
	}
	const bool bTeam = !GM->GetPartnerNameArt().IsEmpty();
	if (UTexture2D* T = Tex(GM->GetNameArt()))
	{
		Name->SetBrushFromTexture(T, false);
		const float W = float(T->GetSizeX()), H = float(T->GetSizeY());
		const float Top = bTeam ? 170.f : 182.f;
		Place(Name, 240.f - W * 0.5f, Top, 240.f + W * 0.5f, Top + H, FLinearColor(1.f, 1.f, 1.f, TA));
	}
	if (UTexture2D* T = bTeam ? Tex(GM->GetPartnerNameArt()) : nullptr)
	{
		Name2->SetBrushFromTexture(T, false);
		const float W = float(T->GetSizeX()), H = float(T->GetSizeY());
		Place(Name2, 240.f - W * 0.5f, 194.f, 240.f + W * 0.5f, 194.f + H, FLinearColor(1.f, 1.f, 1.f, TA));
	}
	else
	{
		Place(Name2, 0.f, 0.f, 0.f, 0.f, FLinearColor(1.f, 1.f, 1.f, 0.f));
	}
	// The white is drawn twice, so it covers 1 - (1 - v / 255)^2.
	const float V = float(GM->GetWhite()) / 255.f;
	Place(WhiteOut, 0.f, 0.f, 480.f, 240.f, FLinearColor(1.f, 1.f, 1.f, 1.f - FMath::Square(1.f - V)), true);
}
