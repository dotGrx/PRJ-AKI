#include "FrontEnd/NMFrontEnd.h"
#include "FrontEnd/NMMenuScreensData.h"
#include "Core/NMTableAsset.h"
#include "FrontEnd/NMMatchupLayout.h"

#include "Wrestler/NMAnimInstance.h"
#include "Wrestler/NMAnimNotifies.h"
#include "Arena/NMAmbientOcclusion.h"
#include "Arena/NMArena.h"
#include "Core/NMData.h"
#include "Core/NMGameInstance.h"
#include "Wrestler/NMHandParts.h"
#include "Wrestler/NMHandSet.h"
#include "Camera/NMMatchCamera.h"
#include "Match/NMMatchPlayerController.h"
#include "FrontEnd/NMMovie.h"
#include "Audio/NMMusic.h"
#include "Audio/NMSfx.h"
#include "Story/NMStorySubsystem.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/DataTable.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/InputDeviceLibrary.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "Sound/SoundWave.h"
#include "Core/NMPaths.h"
#include "Core/NMAssetIndex.h"
#include "FrontEnd/NMSelectScreenData.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMFE, Log, All);

namespace
{
	struct FNMFEPage { int32 Count = 0; int32 Ids[9] = {}; FString Banner; };
	struct FNMFEWrestler { int32 Id = 0; TSoftObjectPtr<UTexture2D> Portrait[4]; FString Row; FName Clip; };
	struct FSelectTables
	{
		TArray<FNMFEPage> Pages;
		TArray<FNMFEWrestler> Wrestlers;
		int32 First[4] = { 0, 0, 0, 0 };
		int32 Count[4] = { 0, 0, 0, 0 };
		TSoftObjectPtr<UTexture2D> Unknown;
	};
	FString RowOfPick(const TSoftObjectPtr<UNMWrestlerData>& Pick)
	{
		FString Name = Pick.GetAssetName();
		return Name.RemoveFromStart(TEXT("CH_")) ? Name : FString();
	}
	const FSelectTables& ST()
	{
		static TNMTableCache<FSelectTables> Cache;
		return Cache.Get([](FSelectTables& T)
		{
			const UNMSelectScreenData* D = UNMSelectScreenData::Get();
			if (!D)
			{
				return;
			}
			bool bSeen[4] = { false, false, false, false };
			for (const FNMSelectPage& P : D->Pages)
			{
				FNMFEPage& Out = T.Pages.AddDefaulted_GetRef();
				Out.Count = FMath::Min(P.WrestlerIds.Num(), 9);
				for (int32 I = 0; I < Out.Count; ++I)
				{
					Out.Ids[I] = P.WrestlerIds[I];
				}
				Out.Banner = P.Banner.IsNull() ? FString() : P.Banner.GetAssetName();
				const int32 L = FMath::Clamp(int32(P.Layout), 0, 3);
				if (!bSeen[L])
				{
					bSeen[L] = true;
					T.First[L] = T.Pages.Num() - 1;
				}
				++T.Count[L];
			}
			for (const FNMSelectWrestler& W : D->Wrestlers)
			{
				FNMFEWrestler& Out = T.Wrestlers.AddDefaulted_GetRef();
				Out.Id = W.WrestlerId;
				for (int32 C = 0; C < 4; ++C)
				{
					Out.Portrait[C] = W.Portraits.IsValidIndex(C) ? W.Portraits[C] : TSoftObjectPtr<UTexture2D>();
				}
				Out.Row = RowOfPick(W.Wrestler);
				Out.Clip = W.SelectPose.IsNull() ? NAME_None : FName(*W.SelectPose.GetAssetName());
			}
			T.Unknown = D->UnknownPortrait;
		});
	}
	int32 NumPages() { return ST().Pages.Num(); }
	const FNMFEPage& PageAt(int32 P)
	{
		static const FNMFEPage Empty;
		const FSelectTables& T = ST();
		return T.Pages.Num() > 0 ? T.Pages[FMath::Clamp(P, 0, T.Pages.Num() - 1)] : Empty;
	}

	// screen 0x1A's item projection in the 480 x 240 framebuffer
	inline float ItemX(float X) { return 240.f + 1.612f * X; }
	inline float ItemY(float Y) { return 120.f + 1.0714f * (Y - 17.75f); }
	struct FFrontTTables
	{
		int16 TileX[9] = {};
		int16 TileY[9] = {};
		FVector MatchupPos[2];
		float MatchupRot[2] = {};
		FVector RefMatchupPos[3];
		float RefMatchupRot[3] = {};
		FVector RumbleMatchupPos[NM::MaxBodies];
		float RumbleMatchupRot[NM::MaxBodies] = {};
		int32 VpwBreathe[16] = {};
		int32 BackRect2[3][4] = {}, PortraitRect2[3][4] = {}, LabelRect2[3][4] = {}, EmptyLabel2[3][4] = {};
		int32 BackRect5[4][4] = {}, PortraitRect5[4][4] = {}, LabelRect5[4][4] = {}, EmptyLabel5[4][4] = {};
		int32 BackRectT[4][4] = {}, PortraitRectT[4][4] = {}, LabelRectT[4][4] = {}, EmptyLabelT[4][4] = {};
		int32 BackRectH[4][4] = {}, PortraitRectH[4][4] = {}, LabelRectH[4][4] = {}, EmptyLabelH[4][4] = {};
		int32 BackRect6[4][4] = {}, PortraitRect6[4][4] = {}, LabelRect6[4][4] = {}, EmptyLabel6[4][4] = {};
		int32 BackRect7[4][4] = {}, PortraitRect7[4][4] = {}, LabelRect7[4][4] = {}, EmptyLabel7[4][4] = {};
		int32 VsRect[8][4] = {};
		int32 Sign[3][4] = {};
		int16 LogoX[7][10] = {};
	};
	const FFrontTTables& FrontT()
	{
		static TNMTableCache<FFrontTTables> Cache;
		return Cache.Get([](FFrontTTables& T)
		{
			const UNMMenuScreensData& D = UNMMenuScreensData::Get();
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Files = [](const TArray<TSoftObjectPtr<UTexture2D>>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = UNMMenuScreensData::FileOf(L[I]); } };
			const auto Rect = [](const FNMMenuRect& R, int32* Out) { Out[0] = R.Left; Out[1] = R.Top; Out[2] = R.Right; Out[3] = R.Bottom; };
			(void)Ints; (void)Floats; (void)Files; (void)Rect;
			for (int32 I = 0; I < 9 && I < D.SelectTiles.Num(); ++I) { T.TileX[I] = int16(D.SelectTiles[I].X); T.TileY[I] = int16(D.SelectTiles[I].Y); }
			const auto Models = [](const TArray<FNMMenuModel>& L, FVector* P, float* R, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { P[I] = L[I].Place; R[I] = L[I].Turn; } };
			Models(D.SingleModels, T.MatchupPos, T.MatchupRot, 2);
			Models(D.RefereeModels, T.RefMatchupPos, T.RefMatchupRot, 3);
			Models(D.RumbleModels, T.RumbleMatchupPos, T.RumbleMatchupRot, NM::MaxBodies);
			Ints(D.Vpw2CursorBreath, T.VpwBreathe, 16);
			int32 (*Back[6])[4] = { T.BackRect2, T.BackRect5, T.BackRectT, T.BackRectH, T.BackRect6, T.BackRect7 };
			int32 (*Port[6])[4] = { T.PortraitRect2, T.PortraitRect5, T.PortraitRectT, T.PortraitRectH, T.PortraitRect6, T.PortraitRect7 };
			int32 (*Lab[6])[4] = { T.LabelRect2, T.LabelRect5, T.LabelRectT, T.LabelRectH, T.LabelRect6, T.LabelRect7 };
			int32 (*Wait[6])[4] = { T.EmptyLabel2, T.EmptyLabel5, T.EmptyLabelT, T.EmptyLabelH, T.EmptyLabel6, T.EmptyLabel7 };
			for (int32 P = 0; P < 6 && P < D.Panels.Num(); ++P)
			{
				const FNMMatchupPanel& Pa = D.Panels[P];
				const int32 N = P == 0 ? 3 : 4;
				for (int32 I = 0; I < N; ++I)
				{
					if (Pa.Backs.IsValidIndex(I)) { Rect(Pa.Backs[I], Back[P][I]); }
					if (Pa.Portraits.IsValidIndex(I)) { Rect(Pa.Portraits[I], Port[P][I]); }
					if (Pa.Labels.IsValidIndex(I)) { Rect(Pa.Labels[I], Lab[P][I]); }
					if (Pa.WaitLabels.IsValidIndex(I)) { Rect(Pa.WaitLabels[I], Wait[P][I]); }
				}
			}
			for (int32 I = 0; I < 8 && I < D.VsByLayout.Num(); ++I) { Rect(D.VsByLayout[I], T.VsRect[I]); }
			for (int32 I = 0; I < 3 && I < D.RefereeSigns.Num(); ++I) { Rect(D.RefereeSigns[I], T.Sign[I]); }
			for (int32 R = 0; R < 7 && R < D.TitleLogoX.Num(); ++R) { for (int32 A = 0; A < 10 && A < D.TitleLogoX[R].Values.Num(); ++A) { T.LogoX[R][A] = int16(D.TitleLogoX[R].Values[A]); } }
		});
	}


	// the select model and the singles matchup: x, y, z, rotation
	const FVector SelectModelPos(30.f, 100.f, -750.f);
	const float SelectModelRot = float(0x900);

	// The menu cameras: NM's eye looks down -z; y and vertical FOV per screen
	const float SelectEyeY = 180.f, SelectFov = 25.06f;
	const float MatchupEyeY = 197.f, MatchupFov = 6.9f;
	// The wrestler material's one light is a point at (0, 0, 400)
	const float ModelWorldY = 200.f;

	// N64 colours are display-space; a UMG tint is linear
	inline FLinearColor Srgb(uint8 R, uint8 G, uint8 B, float A = 1.f)
	{
		FLinearColor L(FColor(R, G, B));
		L.A = A;
		return L;
	}

	constexpr int32 KUp = 0x800, KDown = 0x400, KLeft = 0x200, KRight = 0x100;
	constexpr int32 KConfirm = int32(ENMButton::A) | int32(ENMButton::Start);
	constexpr int32 KBack = int32(ENMButton::CDown) | int32(ENMButton::B);
	constexpr float StickDeflect = 0.5f;

	const FNMFEWrestler* FindWrestler(int32 Id)
	{
		for (const FNMFEWrestler& W : ST().Wrestlers)
		{
			if (W.Id == Id)
			{
				return &W;
			}
		}
		return nullptr;
	}
	/** A Revenge wrestler's select pose clip (his Select Pose), none for anyone else */
	FName RevengeSelectClip(int32 Id)
	{
		const FNMFEWrestler* W = FindWrestler(Id);
		return W ? W->Clip : NAME_None;
	}
	const TCHAR* const MusicIntro = NMPaths::MenuMusicIntro;
	const TCHAR* const MusicLoop = NMPaths::MenuMusicLoop;
	const TCHAR* const MusicMenu = NMPaths::MenuMusic;

	// VPW2's select layout: the model's place by the stick zoom v (128 at the start)
	inline FVector VpwModelPos(int32 V) { return FVector(float(108 - 63 * V / 128), float(96 - 32 * V / 128), float(-708 - 343 * V / 128)); }
	const float VpwModelZ = -1051.f;
	const float VpwEyeY = 197.f, VpwFov = 6.9f;
	// WWF WrestleMania 2000's menu camera, as Revenge's
	const float WmFov = 33.f, WmEyeY = 200.f, WmEyeZ = -1280.f;
	// VPW2's item space in the 480 x 240 framebuffer
	inline float VpwX(float U) { return 241.f + 1.6f * U; }
	inline float VpwY(float V) { return 104.f + 1.0714f * V; }
	const float VpwListU = -66.f;
	const float VpwHeaderV = -44.f;
	const float VpwRowV = -12.f;
	// func_800E76D0: how far a selected shape's edges breathe, each edge on its own phase
	inline int32 Breathe(int32 N) { return FrontT().VpwBreathe[N & 15]; }

	const FVector RvEye(0.f, ModelWorldY + 742.f - 1280.f, 200.f + 192.f);
	const float RvFov = 33.f;
	// Revenge's own select pacing is slow (the model 10 of its updates after a move, a 15-update slide), so by default the model comes back as No Mercy's (6 menu updates) and the slide runs two steps a menu update
	bool RvOwnPacing()
	{
		static const bool bOwn = FParse::Param(FCommandLine::Get(), TEXT("NMRvOwnPacing"));
		return bOwn;
	}
	int32 RvModelDelay() { return RvOwnPacing() ? 10 : 4; }
	int32 RvSlideModelWait() { return RvOwnPacing() ? 7 : 4; }
}

UNMGameInstance* UNMGameInstance::Get(const UObject* WorldContext)
{
	return Cast<UNMGameInstance>(UGameplayStatics::GetGameInstance(WorldContext));
}

ANMFrontEndModel::ANMFrontEndModel()
{
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Mesh->SetCastShadow(false);
	Mesh->SetVisibility(false);
	// a wrestler's body for the custom stencil's readers, as in a match
	Mesh->SetRenderCustomDepth(true);
	Mesh->SetCustomDepthStencilValue(NMStencil::Wrestler);
	HandParts = CreateDefaultSubobject<UNMHandParts>(TEXT("HandParts"));
}

void ANMFrontEndModel::SetWrestler(const FString& RosterRow, int32 Costume)
{
	if (Row == RosterRow && ShownCostume == Costume)
	{
		return;
	}
	Row = RosterRow;
	ShownCostume = Costume;
	Seq = nullptr;
	Anims.Reset();
	RowData.Reset();
	const UNMRosterData* Roster = UNMRosterData::Get();
	const UNMWrestlerData* W = Roster ? Roster->FindWrestler(Row) : nullptr;
	if (!W)
	{
		UE_LOG(LogNMFE, Error, TEXT("NMFE no wrestler %s in the roster"), *Row);
		Row.Reset();
		return;
	}
	WrestlerData = W;
	RowData = W->Attributes;
	const FNMWrestlerRow* R = &W->Attributes;
	// the ring build with no entrance item
	Mesh->SetSkeletalMesh(R->IsModular(Costume) ? R->BodyForCostume(Costume, false) : R->MeshForCostume(Costume).LoadSynchronous());
	Mesh->SetRelativeScale3D(FVector(R->BodyScaleFor(Costume)));
	Mesh->SetAnimInstanceClass(UNMAnimInstance::StaticClass());
	Inst = Cast<UNMAnimInstance>(Mesh->GetAnimInstance());
	if (Inst)
	{
		Inst->SetDefJamFace(R->GameplayStyle == ENMGameplayStyle::DefJam);
	}
	Mesh->SetVisibility(false);
	HandParts->Setup(Mesh, R->HandBodyFor(Costume), UNMHandSet::For(R->HandSet), R->GameplayStyle == ENMGameplayStyle::DefJam);
}

bool ANMFrontEndModel::IsShownThisFrame() const
{
	return Mesh && (Mesh->IsVisible() || ShowWait == 1);
}

void ANMFrontEndModel::ClearWrestler()
{
	Row.Reset();
	ShowWait = 0;
	Mesh->SetVisibility(false);
	HandParts->SyncVisibility();
}

void ANMFrontEndModel::FireHandEvents()
{
	for (const TPair<ENMEvent, int32>& E : NMNotifies::Query(Seq, FMath::FloorToInt(Frame)).Events)
	{
		if (E.Key == ENMEvent::Effect)
		{
			HandParts->HandleEvent(E.Value);
		}
	}
}

UAnimMontage* ANMFrontEndModel::FindAnim(FName Anim)
{
	if (TObjectPtr<UAnimMontage>* Found = Anims.Find(Anim))
	{
		return *Found;
	}
	UAnimMontage* S = nullptr;
	if (RowData.IsSet())
	{
		S = NMMontages::Load(Anim);
		if (!S)
		{
			UE_LOG(LogNMFE, Error, TEXT("NMFE missing anim %s"), *Anim.ToString());
		}
	}
	Anims.Add(Anim, S);
	return S;
}

void ANMFrontEndModel::Play(FName Anim, bool bLoop)
{
	UAnimMontage* S = FindAnim(Anim);
	if (!S || !Inst)
	{
		return;
	}
	const bool bWasHidden = !Mesh->IsVisible();
	if (S != Seq)
	{
		HandParts->SetState(0);
	}
	Seq = S;
	Frame = 0.f;
	StepFrames = 1.f;
	bHoldPose = false;
	bLoopAnim = bLoop;
	NumFrames = FMath::Max(1, FMath::RoundToInt(S->GetPlayLength() * NM::FrameRate));
	Inst->PlayMontage(S, 0.f, bWasHidden ? 0.f : 5.f / NM::FrameRate, true);
	// a mesh just swapped in still has its reference pose
	ShowWait = bWasHidden ? 3 : 0;
	FireHandEvents();
}

void ANMFrontEndModel::Place(const FVector& NMPos, float Rot12, float ScreenZ, bool bNMDepth)
{
	// menu space -> world: right = -X, up = +Z. Rotation 2048 faces the camera
	static const bool bOldStage = FParse::Param(FCommandLine::Get(), TEXT("NMFEOldStage"));
	if (bOldStage)
	{
		SetActorLocationAndRotation(FVector(NMPos.X, -ModelWorldY - (bNMDepth ? -1.f : 1.f) * (NMPos.Z - ScreenZ), NMPos.Y), FRotator(0.f, 180.f + (Rot12 - 2048.f) * 360.f / 4096.f, 0.f));
		return;
	}
	const FVector W(-NMPos.X, ModelWorldY + (bNMDepth ? 1.f : -1.f) * (NMPos.Z - ScreenZ), NMPos.Y);
	const float Yaw = (Rot12 - 2048.f) * 360.f / 4096.f;
	SetActorLocationAndRotation(W, FRotator(0.f, Yaw, 0.f));
}

bool ANMFrontEndModel::Step()
{
	if (!Seq)
	{
		return false;
	}
	HandParts->Commit();
	const int32 Was = FMath::FloorToInt(Frame);
	Frame += StepFrames;
	const bool bEnded = Frame >= float(NumFrames) - KINDA_SMALL_NUMBER;
	if (bEnded)
	{
		Frame = bLoopAnim ? FMath::Max(0.f, Frame - float(NumFrames)) : float(NumFrames - 1);
	}
	if (!bHoldPose && !(bEnded && !bLoopAnim) && (bEnded || FMath::FloorToInt(Frame) != Was))
	{
		FireHandEvents();
	}
	return bEnded;
}

void ANMFrontEndModel::Present(float Alpha, float DeltaSeconds)
{
	if (!Inst || !Seq)
	{
		return;
	}
	const float T = bHoldPose ? Frame : FMath::Min(Frame + Alpha * StepFrames, float(NumFrames - 1));
	Inst->SetTime(T / NM::FrameRate);
	Inst->TickBlend(DeltaSeconds);
	if (ShowWait > 0 && --ShowWait == 0)
	{
		Mesh->SetVisibility(true);
		HandParts->SyncVisibility();
	}
	static const bool bLogModel = FParse::Param(FCommandLine::Get(), TEXT("NMFELogModel"));
	if (bLogModel)
	{
		const FVector P = Mesh->GetBoneLocation(TEXT("pelvis")), H = Mesh->GetBoneLocation(TEXT("head"));
		// and the body's reach: its lowest and highest bone, the skinned bounds' bottom and top
		float Lo = TNumericLimits<float>::Max(), Hi = -TNumericLimits<float>::Max();
		FName LoBone, HiBone;
		for (int32 B = 0; B < Mesh->GetNumBones(); ++B)
		{
			const float Z = Mesh->GetBoneTransform(B).GetLocation().Z;
			if (Z < Lo) { Lo = Z; LoBone = Mesh->GetBoneName(B); }
			if (Z > Hi) { Hi = Z; HiBone = Mesh->GetBoneName(B); }
		}
		const FBoxSphereBounds Bn = Mesh->Bounds;
		UE_LOG(LogNMFE, Log, TEXT("NMFEM %s vis %d t %.1f pelvis %.1f %.1f %.1f head %.1f %.1f %.1f actor %.1f %.1f %.1f bones %s %.1f .. %s %.1f bounds z %.1f .. %.1f"), *Row,
			Mesh->IsVisible() ? 1 : 0, T, P.X, P.Y, P.Z, H.X, H.Y, H.Z, GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z, *LoBone.ToString(), Lo,
			*HiBone.ToString(), Hi, Bn.Origin.Z - Bn.BoxExtent.Z, Bn.Origin.Z + Bn.BoxExtent.Z);
	}
}

ANMFrontEndGameMode::ANMFrontEndGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	PlayerControllerClass = ANMMatchPlayerController::StaticClass();
	DefaultPawnClass = nullptr;
	FMemory::Memzero(RepeatCount);
}

int32 ANMFrontEndGameMode::PageCount() { return NumPages(); }
int32 ANMFrontEndGameMode::VpwPage() { return ST().First[int32(ENMSelectLayout::VPW2)]; }
int32 ANMFrontEndGameMode::VpwPageCount() { return ST().Count[int32(ENMSelectLayout::VPW2)]; }
int32 ANMFrontEndGameMode::RevengePage() { return ST().First[int32(ENMSelectLayout::Revenge)]; }
int32 ANMFrontEndGameMode::RevengePageCount() { return ST().Count[int32(ENMSelectLayout::Revenge)]; }
FString ANMFrontEndGameMode::RevengeBanner(int32 P) { return IsRevengePage(P) ? PageAt(P).Banner : FString(); }
int32 ANMFrontEndGameMode::Wm2kPage() { return ST().First[int32(ENMSelectLayout::WM2000)]; }
int32 ANMFrontEndGameMode::Wm2kPageCount() { return ST().Count[int32(ENMSelectLayout::WM2000)]; }
FString ANMFrontEndGameMode::Wm2kBanner(int32 P) { return IsWm2kPage(P) ? PageAt(P).Banner : FString(); }

TConstArrayView<ANMFrontEndGameMode::FSelectLayout> ANMFrontEndGameMode::SelectLayouts()
{
	// from DA_FE_SelectScreen each time: an edit in the editor moves the pages
	static FSelectLayout Layouts[3];
	Layouts[0] = { ENMGame::VPW2, VpwPage(), VpwPageCount() };
	Layouts[1] = { ENMGame::Revenge, RevengePage(), RevengePageCount() };
	Layouts[2] = { ENMGame::WM2000, Wm2kPage(), Wm2kPageCount() };
	return TConstArrayView<FSelectLayout>(Layouts);
}

ENMGame ANMFrontEndGameMode::GameOfPage(int32 P)
{
	for (const FSelectLayout& L : SelectLayouts())
	{
		if (L.Count > 0 && P >= L.First && P < L.First + L.Count)
		{
			return L.Game;
		}
	}
	return ENMGame::NoMercy;
}

int32 ANMFrontEndGameMode::GroupEntries()
{
	int32 N = VpwPageCount() + 1;
	for (const FSelectLayout& L : SelectLayouts())
	{
		N += L.Game != ENMGame::VPW2 && L.Count > 0 ? 1 : 0;
	}
	return N;
}

int32 ANMFrontEndGameMode::GroupEntryPage(int32 Entry)
{
	if (Entry < VpwPageCount())
	{
		return VpwPage() + Entry;
	}
	int32 E = VpwPageCount();
	for (const FSelectLayout& L : SelectLayouts())
	{
		if (L.Game != ENMGame::VPW2 && L.Count > 0 && E++ == Entry)
		{
			return L.First;
		}
	}
	return 0;
}

int32 ANMFrontEndGameMode::GroupEntryOf(int32 P)
{
	if (IsVpwPage(P))
	{
		return P - VpwPage();
	}
	const ENMGame G = GameOfPage(P);
	int32 E = VpwPageCount();
	for (const FSelectLayout& L : SelectLayouts())
	{
		if (L.Game != ENMGame::VPW2 && L.Count > 0)
		{
			if (L.Game == G)
			{
				return E;
			}
			++E;
		}
	}
	return GroupEntries() - 1;
}

ENMGame ANMFrontEndGameMode::GroupEntryGame(int32 Entry)
{
	return Entry < VpwPageCount() ? ENMGame::VPW2 : GameOfPage(GroupEntryPage(Entry));
}
int32 ANMFrontEndGameMode::PageSize(int32 P) { return PageAt(P).Count; }
int32 ANMFrontEndGameMode::PageWrestler(int32 P, int32 I) { return PageAt(P).Ids[FMath::Clamp(I, 0, 8)]; }

UTexture2D* ANMFrontEndGameMode::Portrait(int32 Id, int32 C)
{
	const FNMFEWrestler* W = FindWrestler(Id);
	return (W ? W->Portrait[C & 3] : ST().Unknown).LoadSynchronous();
}

int32 ANMFrontEndGameMode::IdOfRow(const FString& Row)
{
	for (int32 P = 0; P < NumPages(); ++P)
	{
		for (int32 I = 0; I < PageSize(P); ++I)
		{
			const int32 Id = PageWrestler(P, I);
			if (RowOf(Id) == Row)
			{
				return Id;
			}
		}
	}
	return 0;
}

FString ANMFrontEndGameMode::RowOf(int32 Id)
{
	const FNMFEWrestler* W = FindWrestler(Id);
	return W ? FString(W->Row) : FString();
}

bool ANMFrontEndGameMode::CanPick(int32 Id) const
{
	// the holder of the title at stake sits in the last slot
	return !RowOf(Id).IsEmpty() && FreeCostume(Id) >= 0 && Id != SeatedChampion && Id != SeatedPartner;
}

int32 ANMFrontEndGameMode::FocusedId() const
{
	return Tile >= 0 && Tile < PageSize(Page) ? PageWrestler(Page, Tile) : 0;
}

bool ANMFrontEndGameMode::CostumeTaken(int32 Id, int32 C) const
{
	// func_8010A89C: the same wrestler in the same Type is refused
	if (KindMode() == 1 && AllTypesTaken())
	{
		return false;
	}
	for (int32 I = 0; I < MaxSlots && I < CurSlot; ++I)
	{
		if (SlotId[I] == Id && SlotCostume[I] == C)
		{
			return true;
		}
	}
	return false;
}

int32 ANMFrontEndGameMode::FreeCostume(int32 Id) const
{
	for (int32 C = 0; C < 4; ++C)
	{
		if (!CostumeTaken(Id, C))
		{
			return C;
		}
	}
	return -1;
}

bool ANMFrontEndGameMode::TileBlocked(int32 I) const
{
	return I < 0 || I >= PageSize(Page) || !CanPick(PageWrestler(Page, I));
}

int32 ANMFrontEndGameMode::NearestTile(int32 I) const
{
	// func_8013765C: the tile itself, else the nearest free one (up first), -1 when the page has none
	if (!TileBlocked(I))
	{
		return I;
	}
	for (int32 D = 1; D < 9; ++D)
	{
		if (I - D >= 0 && !TileBlocked(I - D))
		{
			return I - D;
		}
		if (I + D < 9 && !TileBlocked(I + D))
		{
			return I + D;
		}
	}
	return -1;
}

int32 ANMFrontEndGameMode::Navigate(int32 Dirs)
{
	// func_8010BF54: the 3 x 3 tiles, skipping the blocked ones
	const int32 C = Tile;
	const auto FirstFree = [this](int32 From, int32 To) -> int32
	{
		for (int32 T = From; From <= To ? T <= To : T >= To; From <= To ? ++T : --T)
		{
			if (!TileBlocked(T))
			{
				return T;
			}
		}
		return -1;
	};
	if (C < 0)
	{
		return (Dirs & KLeft) ? 10 : (Dirs & KRight) ? 11 : C;
	}
	if (Dirs & KUp)
	{
		int32 T = -1;
		if (C < 3)
		{
			if (!TileBlocked(C + 6)) { return C + 6; }
			if (!TileBlocked(C + 3)) { return C + 3; }
			T = FirstFree(8, 3);
		}
		else
		{
			if (!TileBlocked(C - 3)) { return C - 3; }
			if (C >= 6 && !TileBlocked(C - 6)) { return C - 6; }
			if (C < 6)
			{
				T = FirstFree(0, 2);
				if (T < 0) { T = FirstFree(6, 8); }
			}
			else
			{
				T = FirstFree(3, 5);
				if (T < 0) { T = FirstFree(0, 2); }
			}
		}
		return T >= 0 ? T : C;
	}
	if (Dirs & KDown)
	{
		if (C < 6)
		{
			for (int32 T = C + 3; T >= C && C / 3 < T / 3; --T)
			{
				if (!TileBlocked(T)) { return T; }
			}
			if (C < 3)
			{
				if (!TileBlocked(C + 6)) { return C + 6; }
				const int32 T = FirstFree(6, 8);
				return T >= 0 ? T : C;
			}
			if (!TileBlocked(C - 3)) { return C - 3; }
			const int32 T = FirstFree(0, 2);
			return T >= 0 ? T : C;
		}
		if (!TileBlocked(C % 3)) { return C % 3; }
		int32 T = FirstFree(0, 2);
		if (T < 0) { T = FirstFree(3, 5); }
		return T >= 0 ? T : C;
	}
	if (Dirs & KLeft)
	{
		if (C % 3 == 0)
		{
			TileMemory = C + 2;
			return 10;
		}
		for (int32 T = C - 1; T >= C - C % 3; --T)
		{
			if (!TileBlocked(T)) { return T; }
		}
		TileMemory = C - C % 3 + 2;
		return 10;
	}
	if (Dirs & KRight)
	{
		for (int32 T = C + 1; T <= C - C % 3 + 2; ++T)
		{
			if (!TileBlocked(T)) { return T; }
		}
		TileMemory = C - C % 3;
		return 11;
	}
	return C;
}

void ANMFrontEndGameMode::EnterPage(int32 TileWanted)
{
	Tile = NearestTile(TileWanted);
	const int32 Id = FocusedId();
	Costume = Id != 0 ? FMath::Max(0, FreeCostume(Id)) : 0;
	FocusTimer = 0;
}

void ANMFrontEndGameMode::TurnPage(int32 Dir, bool bSlide)
{
	// func_8010958C. NM skips a page with nobody to pick
	OldPage = Page;
	const int32 WasLayout = LayoutOfPage(Page);
	Page = (Page + Dir + FMath::Max(1, NumPages())) % FMath::Max(1, NumPages());
	// the layouts share no pieces to slide between them
	if (bSlide && WasLayout == LayoutOfPage(Page))
	{
		if (WasLayout == int32(ENMGame::Revenge))
		{
			// Revenge's stable change: its own slide on its own clock, the input waiting for it
			RvSlide = 1;
			RvSlideTicks = 0;
			RvSlideDir = Dir;
		}
		else
		{
			Slide = Dir * 96;
			SlideVel = 0;
		}
	}
	Sfx(0x407);
	EnterPage(TileMemory);
	UE_LOG(LogNMFE, Log, TEXT("NMFE page %d tile %d"), Page, Tile);
}

void ANMFrontEndGameMode::Confirm()
{
	// nothing on a blocked tile (no sound either)
	const int32 Id = FocusedId();
	if (Id == 0 || TileBlocked(Tile) || CostumeTaken(Id, Costume))
	{
		UE_LOG(LogNMFE, Log, TEXT("NMFE confirm refused"));
		return;
	}
	SlotId[CurSlot] = Id;
	SlotCostume[CurSlot] = Costume;
	UE_LOG(LogNMFE, Log, TEXT("NMFE slot %d = %s type %d"), CurSlot, *RowOf(Id), Costume + 1);
	const int32 TeamWas = TeamOfSlot(CurSlot);
	++CurSlot;
	const int32 Slots = NumSlots();
	if (KindMode() != 1 && GetMenuMode() != 3 && SeatedChampion != 0 && CurSlot == ChampionSlot())
	{
		CurSlot = IsTagKind() && SeatedPartner == 0 ? ChampionSlot() + 1 : Slots;
	}
	Sfx(0x402);
	FocusTimer = 0;
	if (CurSlot >= Slots)
	{
		if (GetMenuMode() == 8)
		{
			StoryAfterLastPick();
			return;
		}
		if (GetMenuMode() == 3)
		{
			KotrAfterLastPick();
			return;
		}
		if (GetMenuMode() == 2)
		{
			PpvAfterLastPick();
			return;
		}
		if (GetMenuMode() == 1)
		{
			AfterLastPick();
			return;
		}
		BeginToScreen(ENMFEScreen::Matchup);
		return;
	}
	// the next slot's pick: the same page
	Costume = FMath::Max(0, FreeCostume(Id));
	if (TileBlocked(Tile))
	{
		EnterPage(Tile);
	}
	if (((KindMode() == 1 && IsTeamBattle()) || (IsTagKind() && GetMenuMode() != 3)) && TeamOfSlot(CurSlot) != TeamWas && !IsVpwLayout() && !IsRevengeLayout()
		&& !IsWm2kLayout())
	{
		OldPage = Page;
		Slide = 96;
		SlideVel = 0;
	}
}

void ANMFrontEndGameMode::BackOut()
{
	const bool bRumble = KindMode() == 1 || GetMenuMode() == 3;
	if (CurSlot <= (bRumble && SeatedChampion != 0 ? (SeatedPartner != 0 ? 2 : 1) : 0))
	{
		Sfx(0x403);
		if (SelectFrom == ENMFEScreen::Teams)
		{
			EnterTeams(false);
		}
		else
		{
			ArmEnter(SelectFrom);
		}
		BeginToScreen(SelectFrom);
		return;
	}
	// back from the matchup of a title match
	const auto Seated = [&](int32 S)
	{
		return !bRumble && ((SeatedChampion != 0 && S == ChampionSlot()) || (SeatedPartner != 0 && S == ChampionSlot() + 1));
	};
	int32 Slot = FMath::Min(CurSlot, NumSlots()) - 1;
	while (Slot > 0 && Seated(Slot))
	{
		--Slot;
	}
	const int32 TeamWas = TeamOfSlot(CurSlot < NumSlots() ? CurSlot : Slot);
	CurSlot = Slot;
	const int32 Id = SlotId[Slot];
	const int32 C = SlotCostume[Slot];
	SlotId[Slot] = 0;
	for (int32 P = 0; P < NumPages(); ++P)
	{
		for (int32 I = 0; I < PageAt(P).Count; ++I)
		{
			if (PageAt(P).Ids[I] == Id)
			{
				Page = P;
				Tile = I;
			}
		}
	}
	Costume = C;
	OldPage = Page;
	Slide = SlideVel = 0;
	FocusTimer = 0;
	if (IsTagKind() && GetMenuMode() != 3 && Screen == ENMFEScreen::Select && TeamOfSlot(CurSlot) != TeamWas && !IsVpwLayout() && !IsRevengeLayout()
		&& !IsWm2kLayout())
	{
		// B on team B's first pick goes back to team A's screen, the slide the other way
		Slide = -96;
	}
	UE_LOG(LogNMFE, Log, TEXT("NMFE back to slot %d (%s)"), CurSlot, *RowOf(Id));
}

void ANMFrontEndGameMode::RandomPick()
{
	// func_8010A9E8: a random selectable wrestler; it only moves the cursor, A still confirms
	TArray<TPair<int32, int32>> Candidates;
	for (int32 P = 0; P < NumPages(); ++P)
	{
		for (int32 I = 0; I < PageAt(P).Count; ++I)
		{
			if (CanPick(PageAt(P).Ids[I]))
			{
				Candidates.Add({ P, I });
			}
		}
	}
	if (Candidates.Num() == 0)
	{
		return;
	}
	const TPair<int32, int32> Pick = Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
	OldPage = Page = Pick.Key;
	Slide = SlideVel = 0;
	Tile = Pick.Value;
	TileMemory = Tile;
	Costume = FMath::Max(0, FreeCostume(FocusedId()));
	FocusTimer = 0;
	Sfx(0x40A);
	UE_LOG(LogNMFE, Log, TEXT("NMFE random: page %d tile %d"), Page, Tile);
}

void ANMFrontEndGameMode::StepSelect(const FMenuPad& P)
{
	// func_801094B8: the page slide, input waits for it
	if (Slide != 0)
	{
		if (Slide < 0)
		{
			SlideVel += 6;
			Slide += SlideVel;
			if (Slide >= 0) { Slide = 0; SlideVel = 0; }
		}
		else
		{
			SlideVel -= 6;
			Slide += SlideVel;
			if (Slide <= 0) { Slide = 0; SlideVel = 0; }
		}
		return;
	}
	if (RvSlide > 0)
	{
		// Revenge's stable slide: no input until it is done; two of its steps to a menu update unless -NMRvOwnPacing (see RvOwnPacing)
		++RvSlideTicks;
		RvSlide = 1 + (RvOwnPacing() ? RvTicks(RvSlideTicks) : 2 * RvSlideTicks);
		if (RvSlide > RvSlideUpdates)
		{
			RvSlide = 0;
			FocusTimer = (3 * (RvModelDelay() - RvSlideModelWait()) + 1) / 2;
		}
		return;
	}
	if (bGroupList)
	{
		StepGroupList(P);
		return;
	}
	const bool bVpw = IsVpwLayout();
	// Revenge's and WrestleMania 2000's rows are a column as VPW2's
	const bool bColumn = bVpw || IsRevengeLayout() || IsWm2kLayout();
	if (bVpw && (P.Pressed & int32(ENMButton::Start)))
	{
		// VPW2's Start: the group list, with this page under the cursor
		bGroupList = true;
		GroupCursor = GroupEntryOf(Page);
		GroupOpen = 0;
		TileMemory = FMath::Max(Tile, 0);
		FocusTimer = 0;
		Sfx(0x401);
		UE_LOG(LogNMFE, Log, TEXT("NMFE group list open"));
		return;
	}
	if (P.Pressed & (bColumn ? int32(ENMButton::A) : KConfirm))
	{
		Confirm();
		return;
	}
	if (P.Pressed & KBack)
	{
		const int32 Was = CurSlot;
		BackOut();
		if (CurSlot != Was)
		{
			Sfx(0x403);
		}
		return;
	}
	if (P.Pressed & int32(ENMButton::CUp))
	{
		RandomPick();
		return;
	}
	const int32 Id = FocusedId();
	if (Id != 0 && (P.Pressed & (int32(ENMButton::CLeft) | int32(ENMButton::CRight))))
	{
		// func_8010A960: the next free Type
		const int32 Step = (P.Pressed & int32(ENMButton::CRight)) ? 1 : -1;
		int32 C = Costume;
		for (int32 N = 0; N < 4; ++N)
		{
			C = (C + Step + 4) & 3;
			if (!CostumeTaken(Id, C))
			{
				break;
			}
		}
		if (C != Costume)
		{
			Costume = C;
			FocusTimer = 0;
			Sfx(0x401);
			UE_LOG(LogNMFE, Log, TEXT("NMFE type %d"), Costume + 1);
		}
	}
	if (P.Repeat & int32(ENMButton::L))
	{
		TileMemory = FMath::Max(Tile, 0);
		TurnPage(-1, true);
		return;
	}
	if (P.Repeat & int32(ENMButton::R))
	{
		TileMemory = FMath::Max(Tile, 0);
		TurnPage(1, true);
		return;
	}
	const int32 Dirs = P.Repeat & (KUp | KDown | KLeft | KRight);
	if (Dirs)
	{
		const int32 To = bColumn ? NavigateVpw(Dirs) : Navigate(Dirs);
		if (To >= 10)
		{
			TurnPage(To == 10 ? -1 : 1, true);
		}
		else if (To != Tile)
		{
			Tile = To;
			TileMemory = To;
			Costume = FMath::Max(0, FreeCostume(FocusedId()));
			FocusTimer = 0;
			Sfx(0x406);
			UE_LOG(LogNMFE, Log, TEXT("NMFE tile %d (%s)"), Tile, *RowOf(FocusedId()));
		}
	}
	++FocusTimer;
}

int32 ANMFrontEndGameMode::NavigateVpw(int32 Dirs) const
{
	// a column of rows; left / right change the group and keep the row
	if (Dirs & KLeft) { return 10; }
	if (Dirs & KRight) { return 11; }
	const int32 N = PageSize(Page);
	if (Tile < 0 || N <= 0 || !(Dirs & (KUp | KDown)))
	{
		return Tile;
	}
	const int32 Step = (Dirs & KUp) ? -1 : 1;
	for (int32 D = 1; D <= N; ++D)
	{
		const int32 T = (Tile + Step * D + N * D) % N;
		if (!TileBlocked(T))
		{
			return T;
		}
	}
	return Tile;
}

void ANMFrontEndGameMode::StepGroupList(const FMenuPad& P)
{
	// func2_8014DC70
	if (GroupOpen < GroupOpenFrames)
	{
		++GroupOpen;
		return;
	}
	// the entries: VPW2's pages, then No Mercy's as one
	const int32 N = GroupEntries(), Left = N - N / 2;
	const int32 Dirs = P.Repeat & (KUp | KDown | KLeft | KRight);
	if (P.Pressed & (KConfirm | KBack))
	{
		bGroupList = false;
		if (P.Pressed & KConfirm)
		{
			OldPage = Page = GroupEntryPage(GroupCursor);
			Sfx(0x402);
		}
		else
		{
			Sfx(0x403);
		}
		Slide = SlideVel = 0;
		EnterPage(TileMemory);
		UE_LOG(LogNMFE, Log, TEXT("NMFE group list closed: page %d tile %d"), Page, Tile);
		return;
	}
	int32 To = GroupCursor;
	if (Dirs & KUp) { To = (To + N - 1) % N; }
	else if (Dirs & KDown) { To = (To + 1) % N; }
	else if (Dirs & (KLeft | KRight)) { To = To < Left ? FMath::Min(To + Left, N - 1) : To - Left; }
	if (To != GroupCursor)
	{
		GroupCursor = To;
		Sfx(0x406);
	}
}

void ANMFrontEndGameMode::UpdateBackdrop()
{
	// Revenge's screens: the arena's entrance set, live, in front of black
	const int32 RvRow = RevengeStageRow();
	ShowRevengeStage(RvRow);
	UTexture2D* Want = Screen == ENMFEScreen::Title ? BgTitle : Screen == ENMFEScreen::Bracket ? BgKotr : IsArenaVpw() ? BgVpw : Screen == ENMFEScreen::Select ? (IsVpwLayout() ? BgVpw : BgSelect)
		: IsPpvBackdrop() ? BgPpv : IsVpwCard() ? BgVpwCard : BgVs;
	// WrestleMania 2000's screens: its arena select's picture
	if (IsArenaWm2k() && BgWmArena)
	{
		Want = BgWmArena;
	}
	else if (IsWm2kLayout() && BgWmMenu)
	{
		// dev switch -NMFEPortraitBg: VPW2's portraits' grey behind the wrestler, for portrait shots; never the player's
		UTexture2D* Grey = PortraitBackdrop();
		Want = Grey && Models[0] && Models[0]->IsShownThisFrame() ? Grey : BgWmMenu.Get();
	}
	else if (IsWm2kCard())
	{
		const int32 Row = Wm2kArenaRow();
		UTexture2D* Card = Row >= 0 && Row < NMArena::WM2000Rows ? BgWmCard[Row].Get() : nullptr;
		UE_CLOG(!Card, LogNMFE, Error, TEXT("NMFE no WrestleMania 2000 pre-match background bg_wm_vs_%d (nmr_import_step.ps1 -Only frontendfiles)"), Row);
		Want = Card ? Card : BgBlack.Get();
	}
	if (RvRow >= 0 && BgBlack)
	{
		Want = BgBlack;
	}
	UpdateRoom();
	if (BackdropMat && Want != BgShown)
	{
		BgShown = Want;
		BackdropMat->SetTextureParameterValue(TEXT("Tex"), Want);
	}
}

void ANMFrontEndGameMode::BeginToScreen(ENMFEScreen To)
{
	NextScreen = To;
	FadeState = ENMFEFade::ToScreen;
	FadeTimer = -1;
	UE_LOG(LogNMFE, Log, TEXT("NMFE fade to screen %d"), int32(To));
}

void ANMFrontEndGameMode::CutToScreen(ENMFEScreen To)
{
	// the main menu's own changes: the screen number changes on the input's update
	NextScreen = To;
	UE_LOG(LogNMFE, Log, TEXT("NMFE cut to screen %d"), int32(To));
	ApplyScreen();
}

void ANMFrontEndGameMode::ApplyScreen()
{
	Screen = NextScreen;
	RvSlide = 0;
	WmFly = 0;
	ScreenAt = UpdateCount;
	if (bBackOnEnter)
	{
		bBackOnEnter = false;
		BackOut();
	}
	if (bClearOnEnter)
	{
		bClearOnEnter = false;
		CurSlot = 0;
		FMemory::Memzero(SlotId);
		SeatedChampion = 0;
		if (Screen == ENMFEScreen::Select)
		{
			SeatChampion();
		}
		EnterPage(TileMemory);
	}
	UpdateBackdrop();
	for (ANMFrontEndModel* M : Models)
	{
		M->ClearWrestler();
		M->SetActorScale3D(FVector::OneVector);
	}
	const UNMMatchupLayout* Layout = UNMMatchupLayout::ForMenu(this);
	if (Screen == ENMFEScreen::Matchup && KindMode() == 1)
	{
		const int32 N = StarterCount();
		for (int32 I = 0; I < N; ++I)
		{
			const int32 S = StarterSlot(I);
			const FNMMatchupModel M = Layout->GetModel(I, N);
			Models[I]->SetWrestler(RowOf(SlotId[S]), SlotCostume[S]);
			Models[I]->Play(TEXT("A_3089"), true);
			Models[I]->HoldPose();
			Models[I]->Place(M.Pos, M.Rot, FrontT().MatchupPos[0].Z);
			Models[I]->SetActorScale3D(FVector(M.Scale));
		}
	}
	else if (IsWm2kCard())
	{
		for (int32 I = 0; I < NumSlots(); ++I)
		{
			FVector Pos;
			float Rot = 2048.f;
			FName Clip;
			if (!Wm2kCardModel(I, NumSlots(), Pos, Rot, Clip))
			{
				continue;
			}
			const int32 S = SelectSlotOfMatch(I);
			Models[I]->SetWrestler(RowOf(SlotId[S]), SlotCostume[S]);
			// WM2000's own clip, until it is baked: No Mercy's twin
			Models[I]->Play(Models[I]->FindAnim(Clip) ? Clip : FName(TEXT("A_43AA")), true);
			Models[I]->HoldPose();
			Models[I]->Place(Pos, Rot, 0.f);
		}
	}
	else if ((Screen == ENMFEScreen::Matchup || Screen == ENMFEScreen::PostMatch) && !IsVpwCard() && !IsRevengeCard())
	{
		// func_800E9D48: a model per match slot
		for (int32 I = 0; I < NumSlots(); ++I)
		{
			const int32 S = SelectSlotOfMatch(I);
			const FNMMatchupModel M = Layout->GetModel(I, NumSlots());
			Models[I]->SetWrestler(RowOf(SlotId[S]), SlotCostume[S]);
			Models[I]->Play(TEXT("A_3089"), true);
			Models[I]->HoldPose();
			Models[I]->Place(M.Pos, M.Rot, FrontT().MatchupPos[0].Z);
			Models[I]->SetActorScale3D(FVector(M.Scale));
		}
	}
	if (Screen == ENMFEScreen::Main || Screen == ENMFEScreen::Options || IsTab(Screen) || Screen == ENMFEScreen::Teams || Screen == ENMFEScreen::StoryList
		|| Screen == ENMFEScreen::Story)
	{
		const int32 PageView = IsTab(Screen) || Screen == ENMFEScreen::Teams || Screen == ENMFEScreen::StoryList || Screen == ENMFEScreen::Story ? 0
			: Screen == ENMFEScreen::Options ? 2 : MainPage;
		if (Screen == ENMFEScreen::Main && bFromTitle)
		{
			StartRoomMove(3, PageView);
		}
		else if (RoomMove < 0)
		{
			RoomView = PageView;
		}
		bFromTitle = false;
	}
	bFromTitle = Screen == ENMFEScreen::Title;
	UpdateCamera();
	FocusTimer = 0;
	PanelAlpha = 0;
	UE_LOG(LogNMFE, Log, TEXT("NMFE screen %d"), int32(Screen));
}

void ANMFrontEndGameMode::StepMatchup(const FMenuPad& P)
{
	if (GetMenuMode() == 2 && bPpvRows && !bMatchConfirmed)
	{
		StepPpvRows(P);
		return;
	}
	if (!bMatchConfirmed && (P.Pressed & KConfirm))
	{
		Sfx(0x402);
		bMatchConfirmed = true;
		if (GetMenuMode() != 8)
		{
			RememberMatchStart();
		}
	}
	if (bMatchConfirmed)
	{
		// the card waits for the stream PreloadMatch started at boot
		const UNMGameInstance* GI = UNMGameInstance::Get(this);
		if (!GI || GI->IsMatchPreloaded())
		{
			bMatchConfirmed = false;
			FadeState = ENMFEFade::ToMatch;
			UE_LOG(LogNMFE, Log, TEXT("NMFE matchup confirmed: fade to black"));
		}
	}
	else if (P.Pressed & KBack)
	{
		Sfx(0x403);
		if (GetMenuMode() == 8)
		{
			// a chapter's match: the history's pop back to the RULES view
			bStoryRules = true;
			RuleRow = 0;
			ArmEnter(ENMFEScreen::Rules);
			BeginToScreen(ENMFEScreen::Rules);
		}
		else if (GetMenuMode() == 3)
		{
			Belt = -1;
			BeginToScreen(ENMFEScreen::Bracket);
		}
		else if (GetMenuMode() == 2)
		{
			PpvRowsUp();
		}
		else if (KindMode() == 1 && IsTeamBattle())
		{
			EnterTeams(true);
			BeginToScreen(ENMFEScreen::Teams);
		}
		else
		{
			bBackOnEnter = true;
			BeginToScreen(ENMFEScreen::Select);
		}
	}
}

void ANMFrontEndGameMode::StepPost(const FMenuPad& P)
{
	if (bAutoPostQuit)
	{
		// the arena's Victory Type showed its own post-match screen
		bAutoPostQuit = false;
		FMenuPad Q = P;
		Q.Pressed = KConfirm;
		Q.Repeat = 0;
		PostCursor = 0;
		UE_LOG(LogNMFE, Log, TEXT("NMFE post-match: the Victory Type's screen was shown: Quit"));
		StepPost(Q);
		return;
	}
	if (GetMenuMode() == 2)
	{
		// a card's match: Quit or B writes the result into the card and saves
		if (P.Repeat & (KUp | KDown))
		{
			PostCursor ^= 1;
			Sfx(0x401);
		}
		if ((P.Pressed & KConfirm) && PostCursor == 1)
		{
			Sfx(0x402);
			PpvSetupMatch(Ppv.Playing);
			PpvRowsUp();
			bRematch = true;
			BeginToScreen(ENMFEScreen::Matchup);
		}
		else if ((P.Pressed & KConfirm) || (P.Pressed & KBack))
		{
			Sfx(0x403);
			PpvPostQuit();
		}
		return;
	}
	if (GetMenuMode() == 8)
	{
		// a chapter's match: Next only
		if (P.Pressed & KConfirm)
		{
			Sfx(0x403);
			StoryPostNext();
		}
		return;
	}
	if (GetMenuMode() == 3)
	{
		// King of the Ring: Next only
		if (P.Pressed & KConfirm)
		{
			Sfx(0x403);
			const int32 D = KrLastDecision;
			// a tag kind: 0x200 team A, 0x100 team B
			Kr.Pending = (Kr.Kind & 2) ? GetPostTagResult() : D == 0 ? (PostWinner == 0 ? 1 : PostWinner == 1 ? 2 : 3) : (D & 1) ? 1 : (D & 2) ? 2 : 3;
			Belt = PostBelt = -1;
			KotrRebuild();
			ArmEnter(ENMFEScreen::Bracket);
			BeginToScreen(ENMFEScreen::Bracket);
		}
		return;
	}
	if (P.Repeat & (KUp | KDown))
	{
		PostCursor ^= 1;
		Sfx(0x401);
	}
	if (P.Pressed & KConfirm)
	{
		Sfx(PostCursor == 0 ? 0x403 : 0x402);
		if (PostCursor == 0)
		{
			// Quit: NM's main menu
			WriteChampion();
			bClearOnEnter = true;
			BeginToScreen(ENMFEScreen::Main);
		}
		else
		{
			bRematch = true;
			BeginToScreen(ENMFEScreen::Matchup);
		}
	}
}

void ANMFrontEndGameMode::StepFade()
{
	switch (FadeState)
	{
	case ENMFEFade::ToScreen:
		if (FadeTimer < 0)
		{
			Fade -= 0x40;
			if (Fade < -0xFF + 1)
			{
				Fade = -0xFF;
				FadeTimer = 0;
			}
			return;
		}
		// update 2 changes the screen, the black lifts by 0x40 per update from the 6th
		++FadeTimer;
		if (FadeTimer == 2)
		{
			ApplyScreen();
		}
		else if (FadeTimer > 5)
		{
			Fade += 0x40;
			if (Fade > 0)
			{
				Fade = 0;
				FadeTimer = 0;
				// first entry to the matchup or post-match: the models fade in
				FadeState = Screen == ENMFEScreen::Matchup || Screen == ENMFEScreen::PostMatch ? ENMFEFade::EnterModels : ENMFEFade::None;
				if (FadeState == ENMFEFade::None)
				{
					UE_LOG(LogNMFE, Log, TEXT("NMFE input on"));
				}
			}
		}
		return;
	case ENMFEFade::EnterModels:
		if (++FadeTimer >= 8)
		{
			FadeState = ENMFEFade::None;
			FadeTimer = 0;
			UE_LOG(LogNMFE, Log, TEXT("NMFE input on"));
		}
		return;
	case ENMFEFade::ToMatch:
		Fade = FMath::Max(Fade - 0x10, -0xFF);
		if (Fade == -0xFF)
		{
			LeaveToMatch();
		}
		return;
	case ENMFEFade::ToScreenQuick:
		// -0x40 an update; below -0xFE the screen is built at once, then back up
		Fade = FMath::Max(Fade - 0x40, -0xFF);
		if (Fade <= -0xFF + 1)
		{
			Fade = -0xFF;
			if (NextScreen == ENMFEScreen::Card && Screen == ENMFEScreen::Main)
			{
				PpvOpen();
			}
			ApplyScreen();
			FadeState = ENMFEFade::FromBlackQuick;
		}
		return;
	case ENMFEFade::FromBlackQuick:
		// +0x40 an update back from black
		Fade = FMath::Min(Fade + 0x40, 0);
		if (Fade >= 0)
		{
			Fade = 0;
			FadeState = ENMFEFade::None;
			UE_LOG(LogNMFE, Log, TEXT("NMFE input on"));
		}
		return;
	default:
		// with no transition the fade drains (white by 0x20, black by 0x10 per update)
		if (KotrEndTimer >= 0 || PpvEndTimer >= 0 || St.MenuState != 0)
		{
			return;
		}
		if (Fade > 0) { Fade = FMath::Max(0, Fade - 0x20); }
		else if (Fade < 0) { Fade = FMath::Min(0, Fade + 0x10); }
		return;
	}
}

void ANMFrontEndGameMode::LeaveToMatch()
{
	if (bTravelling)
	{
		return;
	}
	bTravelling = true;
	UNMGameInstance* StoryGI = UNMGameInstance::Get(this);
	if (StoryGI && GetMenuMode() == 8)
	{
		// a chapter's match: FNMMatchSetup is the story's
		FNMMatchSetup& S = StoryGI->Setup;
		S.bActive = true;
		S.Decision = 0;
		S.Winner = -1;
		S.WinnerTeam = -1;
		UE_LOG(LogNMFE, Log, TEXT("NMFE to match: Championship chapter %d, flags %X, %s vs %s, arena %d, venue %d, belt %d"), S.StoryChapter, S.MatchFlags, *S.Row[0], *S.Row[1],
			S.Arena, S.StartVenue, S.Belt);
	}
	else if (UNMGameInstance* GI = StoryGI)
	{
		FNMMatchSetup& S = GI->Setup;
		S.bActive = true;
		const int32 Shift = IsRefKind() ? 1 : 0;
		// a tag kind: match slots 0..3 = Select slots 0..3 and their pads
		const bool bTag = IsTagKind() && KindMode() != 1;
		// a triple threat or handicap: match slots 0..2, slot 3 empty
		const int32 Wrestlers = KindMode() == 1 ? 2 : MatchWrestlers();
		for (int32 I = 0; I < Wrestlers; ++I)
		{
			S.Row[I] = RowOf(SlotId[I + Shift]);
			S.WrestlerId[I] = SlotId[I + Shift];
			S.Costume[I] = SlotCostume[I + Shift];
			S.Controller[I] = Controller[I + Shift];
		}
		S.RefRow = Shift ? RowOf(SlotId[0]) : FString();
		S.RefId = Shift ? SlotId[0] : 0;
		S.RefCostume = Shift ? SlotCostume[0] : 0;
		S.Arena = GI->LastArena;
		// func_80135EE8
		if (!bRulesLoaded)
		{
			FillSkippedTabs();
		}
		S.MatchFlags = MenuMatchFlags | (Belt >= 0 ? 0x1000000 : 0);
		S.Belt = Belt;
		S.bRules = true;
		FMemory::Memcpy(S.Rules, RuleRecord, sizeof(S.Rules));
		S.EntrantRows.Reset();
		S.EntrantCostumes.Reset();
		if (!bTag)
		{
			for (int32 I = Wrestlers; I < 4; ++I)
			{
				S.Controller[I] = 0;
				S.Row[I].Reset();
				S.WrestlerId[I] = 0;
				S.Costume[I] = 0;
			}
		}
		S.EntrantCount = 4;
		S.RumbleOrder = 0;
		S.bRumbleResult = false;
		for (int32& Size : S.TeamSize)
		{
			Size = 0;
		}
		if (KindMode() == 1)
		{
			if (EntrantIds.Num() < RumbleCount)
			{
				BuildEntrants();
			}
			for (int32 M = 0; M < StarterCount(); ++M)
			{
				const int32 Slot = StarterSlot(M);
				S.Row[M] = RowOf(SlotId[Slot]);
				S.WrestlerId[M] = SlotId[Slot];
				S.Costume[M] = SlotCostume[Slot];
				S.Controller[M] = M < 4 ? Controller[M] : 0;
				S.TeamSize[M & 3] = TeamSize[M & 3];
			}
			S.RumbleSlots = StarterCount();
			for (int32 I = 0; I < EntrantIds.Num(); ++I)
			{
				S.EntrantRows.Add(RowOf(EntrantIds[I]));
				S.EntrantCostumes.Add(EntrantTypes[I]);
			}
			S.EntrantCount = EntrantIds.Num();
			S.RumbleOrder = GetRumbleOrder();
			S.MatchFlags = 0x4000 | (TeamSize[0] != 0 ? 0x4000000 : 0) | (Belt >= 0 ? 0x1000000 : 0) | (MenuMatchFlags & int32(NMMatchType::PayPerView));
			UE_LOG(LogNMFE, Log, TEXT("NMFE to match: Royal Rumble, order %d, %d entrants, pads %d %d %d %d, teams %d %d %d %d"), S.RumbleOrder, S.EntrantCount,
				S.Controller[0], S.Controller[1], S.Controller[2], S.Controller[3], S.TeamSize[0], S.TeamSize[1], S.TeamSize[2], S.TeamSize[3]);
		}
		S.Winner = -1;
		S.WinnerTeam = -1;
		S.KotrMatch = GetMenuMode() == 3 ? Kr.Current : -1;
		S.PpvMatch = GetMenuMode() == 2 ? Ppv.Playing : -1;
		PpvNoteRules();
		S.Decision = 0;
		GI->LastPage = Page;
		GI->LastTile = TileMemory;
		UE_LOG(LogNMFE, Log, TEXT("NMFE to match: P1 %s (ctrl %d), P2 %s (ctrl %d), flags %X, belt %d, rules %s"), *S.Row[0], S.Controller[0], *S.Row[1], S.Controller[1],
			S.MatchFlags, S.Belt, *FNMMatchRules::FromRecord(S.Rules, S.MatchFlags, FNMMatchRules::RecordBytes).Describe());
		if (bTag)
		{
			UE_LOG(LogNMFE, Log, TEXT("NMFE to match: tag, %s type %d (ctrl %d) & %s type %d (ctrl %d) vs %s type %d (ctrl %d) & %s type %d (ctrl %d), Tag Help Time %d"),
				*S.Row[0], S.Costume[0] + 1, S.Controller[0], *S.Row[1], S.Costume[1] + 1, S.Controller[1], *S.Row[2], S.Costume[2] + 1, S.Controller[2],
				*S.Row[3], S.Costume[3] + 1, S.Controller[3], S.Rules[10]);
		}
		if (IsThreeWayKind())
		{
			UE_LOG(LogNMFE, Log, TEXT("NMFE to match: %s, %s type %d (ctrl %d) %s %s type %d (ctrl %d) vs %s type %d (ctrl %d)%s%s, rule set %d"),
				IsTripleKind() ? TEXT("triple threat") : TEXT("handicap"), *S.Row[0], S.Costume[0] + 1, S.Controller[0], IsTripleKind() ? TEXT("vs") : TEXT("&"), *S.Row[1],
				S.Costume[1] + 1, S.Controller[1], *S.Row[2], S.Costume[2] + 1, S.Controller[2], S.RefRow.IsEmpty() ? TEXT("") : TEXT(", referee "), *S.RefRow, RuleSetSlot());
		}
	}
	if (Music)
	{
		Music->Stop();
	}
	if (TvMovie)
	{
		TvMovie->Close();
	}
	if (UNMMusicSubsystem* MusicSys = UNMMusicSubsystem::Get(this))
	{
		if (bMenuMusicStarted)
		{
			MusicSys->NoteMenuStemsPlaying();
		}
		if (UNMGameInstance* MusicGI = UNMGameInstance::Get(this))
		{
			MusicGI->MatchMusicId = MusicSys->PickMatchMusic();
		}
	}
	// each arena is its own map (a chapter's: the chapter's arena)
	const UNMGameInstance* MapGI = UNMGameInstance::Get(this);
	UGameplayStatics::OpenLevel(this, NMArena::MapOf(MapGI ? (GetMenuMode() == 8 ? MapGI->Setup.Arena : MapGI->LastArena) : NMArena::Raw));
}

void ANMFrontEndGameMode::Sfx(int32 Code)
{
	const int32 Id = Code - 0x400 + 126;
	UE_LOG(LogNMFE, Log, TEXT("NMFE sfx %d (0x%X) at update %d"), Id, Code, UpdateCount);
	// func_800173C0: volume 0x80, no reverb base; No Mercy's reverb runs in the menus too
	NMSfx::Play2D(this, Id, 1.f, 0);
}

void ANMFrontEndGameMode::StartMusic(int32 Id)
{
	// func_8010F3FC. Exhibition is 16, with an intro; the default is 14
	if (Music)
	{
		Music->Stop();
	}
	Music = nullptr;
	bMusicIntro = false;
	MusicPlaying = Id;
	if (Id == 0)
	{
		return;
	}
	// Championship's ids: 8 a loop, 10 Game Over (it ends), 0xF an intro then the loop
	const bool bStoryId = Id == 8 || Id == 10 || Id == 15;
	const FString StoryWave = FString::Printf(TEXT("%s/mus_%03d"), NMPaths::StoryUI, Id);
	USoundWave* StoryIntro = Id == 15 ? LoadObject<USoundWave>(nullptr, *(StoryWave + TEXT("_intro")), nullptr, LOAD_NoWarn) : nullptr;
	USoundWave* First = bStoryId ? (StoryIntro ? StoryIntro : LoadObject<USoundWave>(nullptr, *StoryWave, nullptr, LOAD_NoWarn))
		: LoadObject<USoundWave>(nullptr, Id == 16 ? MusicIntro : MusicMenu, nullptr, LOAD_NoWarn);
	UE_LOG(LogNMFE, Log, TEXT("NMFE music %d (%s)"), Id, First ? TEXT("ok") : TEXT("not imported"));
	bMenuMusicStarted = true;
	if (!First)
	{
		return;
	}
	StoryLoop = StoryIntro ? StoryWave : FString();
	if (Id != 16 && !StoryIntro)
	{
		First->bLooping = Id != 10;
	}
	Music = UGameplayStatics::CreateSound2D(this, First, 1.f, 1.f, 0.f, nullptr, true, false);
	if (Music)
	{
		// 96 / 128 / 144 for Min., Normal, Max
		const UNMGameInstance* GI = UNMGameInstance::Get(this);
		static const float Volume[3] = { 96.f / 128.f, 1.f, 144.f / 128.f };
		Music->SetVolumeMultiplier(Volume[GI ? FMath::Clamp(GI->Options.Bgm, 0, 2) : 1]);
		Music->bIsUISound = true;
		Music->Play();
		bMusicIntro = Id == 16 || !StoryLoop.IsEmpty();
	}
}

void ANMFrontEndGameMode::SetupStage()
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Stage = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	USceneComponent* Root = NewObject<USceneComponent>(Stage, TEXT("Root"));
	Stage->SetRootComponent(Root);
	Root->RegisterComponent();
	Camera = NewObject<UCameraComponent>(Stage, TEXT("Camera"));
	Camera->SetupAttachment(Root);
	Camera->RegisterComponent();
	Camera->bConstrainAspectRatio = false;
	Camera->bOverrideAspectRatioAxisConstraint = true;
	Camera->AspectRatioAxisConstraint = EAspectRatioAxisConstraint::AspectRatio_MaintainYFOV;
	NMNeutralPostProcess(Camera->PostProcessSettings);
	Camera->PostProcessBlendWeight = 1.f;

	Backdrop = NewObject<UProceduralMeshComponent>(Stage, TEXT("Backdrop"));
	Backdrop->SetupAttachment(Camera);
	Backdrop->RegisterComponent();
	Backdrop->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Backdrop->SetCastShadow(false);
	BgSelect = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, TEXT("bg_select"));
	BgVs = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, TEXT("bg_vs"));
	BgVpw = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, TEXT("bg_vpw2_select"));
	BgVpwCard = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, TEXT("bg_vpw2_card"));
	BgWmMenu = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, TEXT("bg_wm_menu"));
	BgWmArena = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, TEXT("bg_wm_arena"));
	for (int32 Row = 0; Row < NMArena::WM2000Rows && Row < UE_ARRAY_COUNT(BgWmCard); ++Row)
	{
		BgWmCard[Row] = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, *FString::Printf(TEXT("bg_wm_vs_%d"), Row));
	}
	BgTitle = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, TEXT("tex_458A"));
	BgKotr = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, TEXT("bg_kotr"));
	BgPpv = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, TEXT("bg_ppv"));
	// Revenge's front end clears to black behind its stage (the set itself is 3D)
	BgBlack = UTexture2D::CreateTransient(1, 1, PF_B8G8R8A8);
	if (BgBlack)
	{
		if (FColor* Px = static_cast<FColor*>(BgBlack->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE)))
		{
			*Px = FColor::Black;
		}
		BgBlack->GetPlatformData()->Mips[0].BulkData.Unlock();
		BgBlack->UpdateResource();
	}
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, NMPaths::FrontEndBackdropMaterial))
	{
		BackdropMat = UMaterialInstanceDynamic::Create(M, this);
		Backdrop->SetMaterial(0, BackdropMat);
		BackdropMat->SetTextureParameterValue(TEXT("Tex"), BgSelect);
		BgShown = BgSelect;
	}
	else
	{
		UE_LOG(LogNMFE, Error, TEXT("NMFE no backdrop material - run PRJAKI_ONLY=frontend"));
	}
	for (int32 I = 0; I < NM::MaxBodies; ++I)
	{
		Models[I] = GetWorld()->SpawnActor<ANMFrontEndModel>(ANMFrontEndModel::StaticClass(), FTransform::Identity, Params);
	}
	SetupRevengeStages();
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		PC->SetViewTarget(Stage);
	}
	UpdateCamera();
}

void ANMFrontEndGameMode::UpdateCamera()
{
	const bool bSelect = Screen == ENMFEScreen::Select;
	const bool bVpw = IsVpwLayout();
	UpdateBackdrop();
	// Revenge's screens: its menu camera, which its stage stills were made through
	const bool bRvView = !bRoomShown && BuildingShownRow < 0 && (IsRevengeLayout() || IsArenaRevenge() || IsRevengeCard());
	// WrestleMania 2000's select and card: its own menu camera
	const bool bWmView = !bRoomShown && BuildingShownRow < 0 && IsWm2kView();
	const float Fov = bRoomShown || BuildingShownRow >= 0 ? 33.f : bRvView ? RvFov : bWmView ? WmFov : bVpw ? VpwFov : bSelect ? SelectFov : MatchupFov;
	const float EyeY = bWmView ? WmEyeY : bVpw ? VpwEyeY : bSelect ? SelectEyeY : MatchupEyeY;
	const float Z = bWmView ? WmEyeZ : bVpw ? VpwModelZ : bSelect ? SelectModelPos.Z : FrontT().MatchupPos[0].Z;
	FVector2D VS(16.f, 9.f);
	if (const UWorld* World = GetWorld(); World && World->GetGameViewport())
	{
		World->GetGameViewport()->GetViewportSize(VS);
	}
	const float RealAspect = VS.Y > 0.f ? float(VS.X / VS.Y) : 16.f / 9.f;
	Camera->SetAspectRatio(RealAspect);
	// a camera FOV is horizontal; NM's are vertical over the 4:3 picture
	const float HalfV = FMath::DegreesToRadians(Fov * 0.5f);
	Camera->SetFieldOfView(FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(HalfV) * RealAspect)));
	if (bRoomShown)
	{
		RoomAlpha = FMath::Min(1.f, float(Accumulator / NM::FrameTime));
		Camera->SetWorldLocationAndRotation(RoomEyeNow(), FRotator(0.f, 90.f, 0.f));
		return;
	}
	if (BuildingShownRow >= 0)
	{
		Camera->SetWorldLocationAndRotation(FVector(0.f, -1280.f, 200.f), FRotator(0.f, 90.f, 0.f));
	}
	else if (bRvView)
	{
		Camera->SetWorldLocationAndRotation(RvEye, FRotator(0.f, 90.f, 0.f));
	}
	else
	{
		static const bool bOldStage = FParse::Param(FCommandLine::Get(), TEXT("NMFEOldStage"));
		if (bOldStage)
		{
			Camera->SetWorldLocationAndRotation(FVector(0.f, -ModelWorldY - Z, EyeY), FRotator(0.f, -90.f, 0.f));
		}
		else
		{
			Camera->SetWorldLocationAndRotation(FVector(0.f, ModelWorldY + Z, EyeY), FRotator(0.f, 90.f, 0.f));
		}
	}
	// the backdrop quad fills the viewport behind the models, in the camera's frame
	const float Dist = bRvView ? 20000.f : -Z + 2500.f;
	const float HalfH = Dist * FMath::Tan(HalfV), HalfW = HalfH * RealAspect;
	if (!FMath::IsNearlyEqual(BackdropKey, HalfW * 1000.f + HalfH))
	{
		BackdropKey = HalfW * 1000.f + HalfH;
		const TArray<FVector> V = { FVector(Dist, -HalfW, HalfH), FVector(Dist, HalfW, HalfH), FVector(Dist, -HalfW, -HalfH), FVector(Dist, HalfW, -HalfH) };
		const TArray<int32> Tri = { 0, 1, 2, 2, 1, 3 };
		const TArray<FVector2D> UV = { FVector2D(0, 0), FVector2D(1, 0), FVector2D(0, 1), FVector2D(1, 1) };
		Backdrop->CreateMeshSection_LinearColor(0, V, Tri, {}, UV, {}, {}, false);
		if (BackdropMat)
		{
			Backdrop->SetMaterial(0, BackdropMat);
		}
	}
}

void ANMFrontEndGameMode::StartPlay()
{
	Super::StartPlay();
	const TCHAR* Cmd = FCommandLine::Get();
	FString Dummy;
	UNMGameInstance* GI = UNMGameInstance::Get(this);
	// -NMSkipFrontEnd on a front-end boot: straight to the match
	if ((!GI || GI->Entry == ENMFrontEndEntry::Boot) && (FParse::Param(Cmd, TEXT("NMSkipFrontEnd")) || FParse::Value(Cmd, TEXT("NMP1="), Dummy) || FParse::Value(Cmd, TEXT("NMP2="), Dummy)
		|| FParse::Value(Cmd, TEXT("NMPad1="), Dummy, false) || FParse::Value(Cmd, TEXT("NMPad2="), Dummy, false)))
	{
		bTravelling = true;
		UGameplayStatics::OpenLevel(this, NMPaths::MatchMap);
		return;
	}
	bLog = FParse::Param(Cmd, TEXT("NMFELog"));
	if (GI)
	{
		GI->PreloadMatch();
	}
	if (GetGameInstance() && GetGameInstance()->GetGameViewportClient())
	{
		GetGameInstance()->GetGameViewportClient()->SetForceDisableSplitscreen(true);
	}
	// dev pads: -NMFEPad1/2 on the first entry, -NMFEAfter1/2 when coming back from a match; when a script ends the real pad reads again
	FString Script;
	const bool bFirst = !GI || GI->Entry == ENMFrontEndEntry::Boot;
	if (FParse::Value(Cmd, bFirst ? TEXT("NMFEPad1=") : TEXT("NMFEAfter1="), Script, false)) { Scripts[0] = ANMMatchGameMode::ParseScript(Script); }
	if (FParse::Value(Cmd, bFirst ? TEXT("NMFEPad2=") : TEXT("NMFEAfter2="), Script, false)) { Scripts[1] = ANMMatchGameMode::ParseScript(Script); }
	if (FParse::Value(Cmd, bFirst ? TEXT("NMFEPad3=") : TEXT("NMFEAfter3="), Script, false)) { Scripts[2] = ANMMatchGameMode::ParseScript(Script); }
	if (FParse::Value(Cmd, bFirst ? TEXT("NMFEPad4=") : TEXT("NMFEAfter4="), Script, false)) { Scripts[3] = ANMMatchGameMode::ParseScript(Script); }
	FString CmdList;
	if (FParse::Value(Cmd, bFirst ? TEXT("NMFECmds=") : TEXT("NMFECmdsAfter="), CmdList, false))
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
		ProbeCmds.Sort([](const TPair<int32, FString>& A, const TPair<int32, FString>& B) { return A.Key < B.Key; });
	}
	// a scripted pad counts as plugged in, and so do the ones below it; -NMPads=<n> says how many are
	ForcePads = FParse::Value(Cmd, TEXT("NMFEPad4="), Script, false) ? 4 : FParse::Value(Cmd, TEXT("NMFEPad3="), Script, false) ? 3
		: FParse::Value(Cmd, TEXT("NMFEPad2="), Script, false) ? 2 : 0;
	int32 PadsAsked = 0;
	if (FParse::Value(Cmd, TEXT("NMPads="), PadsAsked))
	{
		ForcePads = FMath::Clamp(PadsAsked, 1, 4);
	}

	SetupStage();
	SetupRoom();
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		Widget = CreateWidget<UNMFrontEndWidget>(PC, UNMFrontEndWidget::StaticClass());
		if (Widget)
		{
			Widget->AddToViewport();
		}
	}
	if (GI)
	{
		Page = OldPage = FMath::Clamp(GI->LastPage, 0, FMath::Max(0, NumPages() - 1));
		TileMemory = FMath::Clamp(GI->LastTile, 0, 8);
	}
	bAutoPostQuit = GI && GI->Entry == ENMFrontEndEntry::Played && GI->Setup.bPostScreenShown;
	if (GI)
	{
		GI->Setup.bPostScreenShown = false;
	}
	UNMStorySubsystem* StartStory = UNMStorySubsystem::Get(this);
	if (StartStory)
	{
		StoryEventHandle = StartStory->OnStoryEventNative.AddUObject(this, &ANMFrontEndGameMode::OnStoryEvent);
	}
	const int32 StoryPending = StartStory ? StartStory->TakePendingScreen() : 0;
	if (GI && StoryPending != 0)
	{
		GI->LoadSave();
		MenuMatchFlags = int32(NMMatchType::Championship);
		MainPage = 1;
		UE_LOG(LogNMFE, Log, TEXT("NMFE start: Championship, pending screen 0x%X"), StoryPending);
		StoryGo(StoryPending, true);
		if (NextScreen != Screen)
		{
			ApplyScreen();
		}
	}
	else if (GI && GI->Setup.bActive && (GI->Setup.MatchFlags & int32(NMMatchType::Championship)) && (GI->Entry == ENMFrontEndEntry::Played || GI->Entry == ENMFrontEndEntry::QuitMatch))
	{
		GI->LoadSave();
		StoryFromMatch(GI->Setup, GI->Entry == ENMFrontEndEntry::Played);
	}
	else if (GI && GI->Setup.bActive && (GI->Setup.MatchFlags & int32(NMMatchType::PayPerView)) && (GI->Entry == ENMFrontEndEntry::Played || GI->Entry == ENMFrontEndEntry::QuitMatch))
	{
		GI->LoadSave();
		PpvFromMatch(GI->Setup, GI->Entry == ENMFrontEndEntry::Played);
	}
	else if (GI && GI->Entry == ENMFrontEndEntry::PpvSceneDone)
	{
		// a Pay Per View scene has ended
		GI->LoadSave();
		PpvFromScene(GI->Setup);
	}
	else if (GI && GI->Setup.bActive && (GI->Setup.MatchFlags & int32(NMMatchType::KingOfTheRing)) && (GI->Entry == ENMFrontEndEntry::Played || GI->Entry == ENMFrontEndEntry::QuitMatch))
	{
		GI->LoadSave();
		KotrFromMatch(GI->Setup, GI->Entry == ENMFrontEndEntry::Played);
	}
	else if (GI && GI->Entry == ENMFrontEndEntry::KotrCrowned)
	{
		// the crowning scene has ended: the block cleared, the title written
		GI->LoadSave();
		KotrEndOfCrowning();
		NextScreen = ENMFEScreen::Main;
		ApplyScreen();
	}
	else if (GI && GI->Entry == ENMFrontEndEntry::Played && GI->Setup.bActive && (GI->Setup.MatchFlags & 0x4000))
	{
		// func_8010A458: a decided Royal Rumble reopens the menus on the result table, under the usual white
		GI->LoadSave();
		RestoreRumble(GI->Setup);
		EnterResult();
		NextScreen = ENMFEScreen::Result;
		ApplyScreen();
	}
	else if (GI && GI->Entry == ENMFrontEndEntry::Played && GI->Setup.bActive)
	{
		// func_8014000C: the match was decided: the matchup scene with Quit / Rematch
		MenuMatchFlags = GI->Setup.MatchFlags & ~0x1000000;
		const int32 Shift = IsRefKind() ? 1 : 0;
		CurSlot = NumSlots();
		// a tag kind: the four slots and their pads; a triple threat or handicap: three
		for (int32 I = 0; I < MatchWrestlers(); ++I)
		{
			SlotId[I + Shift] = GI->Setup.WrestlerId[I];
			SlotCostume[I + Shift] = GI->Setup.Costume[I];
			Controller[I + Shift] = GI->Setup.Controller[I];
		}
		PostWinnerTeam = GI->Setup.WinnerTeam;
		if (Shift)
		{
			SlotId[0] = GI->Setup.RefId;
			SlotCostume[0] = GI->Setup.RefCostume;
			Controller[0] = 1;
		}
		bPostTitleKept = GI->Setup.bTitleKept;
		PostDecision = GI->Setup.Decision;
		PostMinutes = GI->Setup.ResultMinutes;
		PostSeconds = GI->Setup.ResultSeconds;
		bPlayerWritten = true;
		MenuMatchFlags = GI->Setup.MatchFlags & ~0x1000000;
		Belt = PostBelt = GI->Setup.Belt;
		PostWinner = GI->Setup.Winner;
		if (GI->Setup.bRules)
		{
			FMemory::Memcpy(RuleRecord, GI->Setup.Rules, sizeof(RuleRecord));
			FMemory::Memcpy(RuleEdit, RuleRecord, sizeof(RuleEdit));
			bRulesLoaded = true;
		}
		bRematch = true;
		GI->LoadSave();
		if (IsTagKind() && Belt == 1)
		{
			// a Tag Team title match's champions, seated in slots 2 and 3
			const FNMChampion& Champ = GI->Champion(1);
			SeatedChampion = !Champ.Row.IsEmpty() && IdOfRow(Champ.Row) == SlotId[2] ? SlotId[2] : 0;
			SeatedPartner = SeatedChampion != 0 && !Champ.PartnerRow.IsEmpty() && IdOfRow(Champ.PartnerRow) == SlotId[3] ? SlotId[3] : 0;
		}
		else if (IsThreeWayKind() && Belt >= 0)
		{
			// a triple threat's or handicap's title match
			const FNMChampion& Champ = GI->Champion(Belt);
			SeatedChampion = !Champ.Row.IsEmpty() && IdOfRow(Champ.Row) == SlotId[ChampionSlot()] ? SlotId[ChampionSlot()] : 0;
		}
		NextScreen = ENMFEScreen::PostMatch;
		ApplyScreen();
		FadeState = ENMFEFade::EnterModels;
		UE_LOG(LogNMFE, Log, TEXT("NMFE post-match: flags %X, decision %X, winner %d, team %d, kept %d, code %X, belt %d"), MenuMatchFlags, PostDecision, PostWinner, PostWinnerTeam,
			bPostTitleKept ? 1 : 0, GetPostResultCode(), PostBelt);
	}
	else
	{
		// QUIT MATCH goes to the main menu, a boot to the title
		EnterPage(TileMemory);
		ENMFEScreen First = GI && GI->Entry == ENMFrontEndEntry::QuitMatch ? ENMFEScreen::Main : ENMFEScreen::Title;
		FString Start;
		if (FParse::Value(Cmd, TEXT("NMFEStart="), Start))
		{
			First = Start == TEXT("select") ? ENMFEScreen::Select : Start == TEXT("main") ? ENMFEScreen::Main : Start == TEXT("arena") ? ENMFEScreen::Arena
				: Start == TEXT("options") ? ENMFEScreen::Options : Start == TEXT("match") ? ENMFEScreen::Match : Start == TEXT("player") ? ENMFEScreen::Player
				: Start == TEXT("rules") ? ENMFEScreen::Rules : Start == TEXT("belt") ? ENMFEScreen::Belt : Start == TEXT("number") ? ENMFEScreen::Number
				: Start == TEXT("teams") ? ENMFEScreen::Teams : Start == TEXT("result") ? ENMFEScreen::Result : Start == TEXT("bracket") ? ENMFEScreen::Bracket
				: Start == TEXT("ppv") ? ENMFEScreen::Card : ENMFEScreen::Title;
		}
		// dev switch -NMFEShow=<row>,<row>[,<row>]: boots on the matchup with these roster rows (three: Select's order, the referee first)
		FString Show;
		TArray<FString> ShowRows;
		if (FParse::Value(Cmd, TEXT("NMFEShow="), Show, false))
		{
			Show.ParseIntoArray(ShowRows, TEXT(","));
			First = ENMFEScreen::Matchup;
		}
		if (GI && First != ENMFEScreen::Title)
		{
			GI->LoadSave();
		}
		// dev switches for a tag kind: -NMFETag=1 (with -NMFEShow's four rows, or on a tab / Select start), -NMFEMode=0 Tag, 5 Ladder: Tag, 6 Ironman: Tag; -NMFETagRow=<0..7> its PLAYER row; -NMFEShowBelt=<title> a title at stake on the shown matchup
		int32 ProbeTag = 0, ProbeMode = 0, ProbeBelt = -1, ProbeTagRow = 5;
		FParse::Value(Cmd, TEXT("NMFETag="), ProbeTag);
		FParse::Value(Cmd, TEXT("NMFEMode="), ProbeMode);
		FParse::Value(Cmd, TEXT("NMFEShowBelt="), ProbeBelt);
		FParse::Value(Cmd, TEXT("NMFETagRow="), ProbeTagRow);
		const int32 ModeTag = ProbeMode == 6 ? 0x8002000 : ProbeMode == 5 ? 0x102000 : 0x2000;
		// dev switches for a triple threat or handicap: -NMFEThree=1 triple, 2 handicap; -NMFEMode=0 Exhibition, 4 Guest Referee, 5 Ladder Match, 6 Ironman Match; -NMFEThreeRow=<n> its PLAYER row; -NMFEPostDecision=<word> the post-match screen as after that decision
		int32 ProbeThree = 0, ProbeThreeRow = -1;
		FParse::Value(Cmd, TEXT("NMFEThree="), ProbeThree);
		FParse::Value(Cmd, TEXT("NMFEThreeRow="), ProbeThreeRow);
		const int32 ThreeBase = ProbeThree == 2 ? int32(NMMatchType::Handicap) : int32(NMMatchType::TripleThreat);
		const int32 ModeThree = ProbeMode == 4 ? (ProbeThree == 2 ? 0xA0800 : 0x88800) : ProbeMode == 5 ? int32(NMMatchType::Ladder) | ThreeBase
			: ProbeMode == 6 ? int32(NMMatchType::IronMan) | ThreeBase : ThreeBase;
		const int32 ThreeRow = ProbeMode == 4 ? (ProbeThree == 2 ? 2 : 1) : (ProbeThree == 2 ? 3 : 2);
		// dev switch -NMFECage=1: Exhibition's Cage row as if committed on MATCH, on a tab / Select start, or with -NMFEShow's two rows its matchup; with -NMFEPostDecision=<word> the post-match screen as after that decision
		int32 ProbeCage = 0;
		FParse::Value(Cmd, TEXT("NMFECage="), ProbeCage);
		if (ShowRows.Num() >= 2)
		{
			// four rows: a Royal Rumble's matchup (Random, four entrants, the rows as ring positions 0..3); with -NMFETag=1 a tag kind's
			MenuMatchFlags = ShowRows.Num() >= 4 ? (ProbeTag ? ModeTag : 0x4000) : ShowRows.Num() >= 3 ? 0x81400 : ProbeCage ? int32(NMMatchType::Single | NMMatchType::Cage) : 0x1000;
			if (ProbeCage && ShowRows.Num() == 2)
			{
				SessMatch = MatchRow = 4;
			}
			if (ProbeThree && ShowRows.Num() >= 3)
			{
				MenuMatchFlags = ModeThree;
				SessMatch = MatchRow = ThreeRow;
				bPlayerWritten = true;
			}
			else if (ShowRows.Num() >= 4)
			{
				SessMatch = ProbeTag ? 1 : 0;
				RumbleCount = RumbleSlots = 4;
				bPlayerWritten = true;
			}
			CurSlot = NumSlots();
			for (int32 I = 0; I < NumSlots() && I < ShowRows.Num(); ++I)
			{
				// "<row>/<Type>" picks the Type (1..4)
				FString Row = ShowRows[I], TypeStr;
				int32 Type = 1;
				if (ShowRows[I].Split(TEXT("/"), &Row, &TypeStr))
				{
					Type = FMath::Clamp(FCString::Atoi(*TypeStr), 1, 4);
				}
				SlotId[I] = IdOfRow(Row);
				SlotCostume[I] = Type - 1;
				Controller[I] = I == 0 ? 1 : 0;
			}
			if (ProbeTag && ShowRows.Num() >= 4)
			{
				WritePlayerRow(FMath::Clamp(ProbeTagRow, 0, 7));
				Belt = SessBelt = ProbeBelt == 1 ? 1 : -1;
				// -NMFEPost=<0 | 1 | -1>: the post-match screen as after a decided tag match (team A, team B, a draw; -NMFEPostKept=1 a count-out)
				int32 PostTeam = -2;
				if (FParse::Value(Cmd, TEXT("NMFEPost="), PostTeam) && GI)
				{
					int32 Kept = 0;
					FParse::Value(Cmd, TEXT("NMFEPostKept="), Kept);
					FillSkippedTabs();
					Belt = SessBelt = ProbeBelt == 1 ? 1 : -1;
					PostBelt = Belt;
					PostWinnerTeam = FMath::Clamp(PostTeam, -1, 1);
					PostWinner = PostWinnerTeam < 0 ? -1 : PostWinnerTeam * 2;
					// the team bit alone, or with a count-out's bit
					PostDecision = (PostWinnerTeam == 0 ? 0x200 : PostWinnerTeam == 1 ? 0x100 : 0) | (Kept ? 0x20000 : 0);
					bPostTitleKept = Kept != 0;
					PostMinutes = 3;
					PostSeconds = 27;
					bRematch = true;
					First = ENMFEScreen::PostMatch;
					UE_LOG(LogNMFE, Log, TEXT("NMFE probe: post-match of a tag match, team %d, belt %d, decision %X"), PostWinnerTeam, PostBelt, PostDecision);
				}
			}
			if (ProbeThree && ShowRows.Num() >= 3)
			{
				const int32 Rows = PlayerRowCount();
				WritePlayerRow(ProbeThreeRow >= 0 ? FMath::Clamp(ProbeThreeRow, 0, Rows - 1) : IsRefKind() ? Rows - 1 : 3);
				Belt = SessBelt = ProbeBelt >= 0 && ProbeBelt != 1 ? ProbeBelt : -1;
				SeatedChampion = Belt >= 0 && ChampionId(Belt) == SlotId[ChampionSlot()] ? SlotId[ChampionSlot()] : 0;
				FString PostWord;
				if (FParse::Value(Cmd, TEXT("NMFEPostDecision="), PostWord) && GI)
				{
					// the decision as the match writes it back
					FillSkippedTabs();
					Belt = SessBelt = ProbeBelt >= 0 && ProbeBelt != 1 ? ProbeBelt : -1;
					PostBelt = Belt;
					PostDecision = int32(FCString::Strtoi(*PostWord, nullptr, 0));
					PostWinner = (PostDecision & 1) ? 0 : (PostDecision & 2) ? 1 : (PostDecision & 4) ? 2 : -1;
					PostWinnerTeam = !IsHandicapKind() ? -1 : (PostDecision & 0x200) ? 0 : (PostDecision & 0x100) ? 1 : -1;
					bPostTitleKept = (PostDecision & 0xA0000) != 0;
					PostMinutes = 2;
					PostSeconds = 52;
					bRematch = true;
					First = ENMFEScreen::PostMatch;
					UE_LOG(LogNMFE, Log, TEXT("NMFE probe: post-match of a %s, decision %X, winner %d, team %d, code %X, belt %d"), IsTripleKind() ? TEXT("triple threat") : TEXT("handicap"),
						PostDecision, PostWinner, PostWinnerTeam, GetPostResultCode(), PostBelt);
				}
			}
			if (ProbeCage && ShowRows.Num() == 2)
			{
				// the tabs filled in as on a way into Select, then the PLAYER row (default 1P vs CPU)
				FillSkippedTabs();
				WritePlayerRow(ProbeThreeRow >= 0 ? FMath::Clamp(ProbeThreeRow, 0, PlayerRowCount() - 1) : 1);
				Belt = SessBelt = ProbeBelt >= 0 && ProbeBelt != 1 ? ProbeBelt : -1;
				SeatedChampion = Belt >= 0 && ChampionId(Belt) == SlotId[ChampionSlot()] ? SlotId[ChampionSlot()] : 0;
				FString PostWord;
				if (FParse::Value(Cmd, TEXT("NMFEPostDecision="), PostWord) && GI)
				{
					// the decision as the match writes it back
					FillSkippedTabs();
					Belt = SessBelt = ProbeBelt >= 0 && ProbeBelt != 1 ? ProbeBelt : -1;
					PostBelt = Belt;
					PostDecision = int32(FCString::Strtoi(*PostWord, nullptr, 0));
					PostWinner = (PostDecision & 1) ? 0 : (PostDecision & 2) ? 1 : -1;
					PostWinnerTeam = -1;
					bPostTitleKept = (PostDecision & 0xA0000) != 0;
					PostMinutes = 4;
					PostSeconds = 17;
					bRematch = true;
					First = ENMFEScreen::PostMatch;
					UE_LOG(LogNMFE, Log, TEXT("NMFE probe: post-match of a cage match, decision %X, winner %d, code %X, method %X, belt %d"), PostDecision, PostWinner,
						GetPostResultCode(), ResultMethod(PostDecision, true), PostBelt);
				}
			}
		}
		if (First == ENMFEScreen::Result)
		{
			ProbeResult();
		}
		else if (First == ENMFEScreen::Bracket)
		{
			KotrProbe();
		}
		else if (First == ENMFEScreen::Card)
		{
			PpvProbe();
		}
		else if (IsTab(First) || First == ENMFEScreen::Select || First == ENMFEScreen::Teams)
		{
			// -NMFEMode=1 (Royal Rumble) with -NMFEOrder=0|1|2 (the ORDER row as if committed) and -NMFECount=<entrants>
			int32 Mode = First == ENMFEScreen::Number || First == ENMFEScreen::Teams ? 1 : 0;
			FParse::Value(Cmd, TEXT("NMFEMode="), Mode);
			MenuMatchFlags = Mode == 6 ? 0x8001000 : Mode == 5 ? 0x101000 : Mode == 4 ? 0x81400 : Mode == 1 ? 0x4000 : 0x1000;
			if (ProbeTag && (Mode == 0 || Mode == 5 || Mode == 6))
			{
				MenuMatchFlags = ModeTag;
				SessMatch = MatchRow = 1;
			}
			if (ProbeThree && (Mode == 0 || Mode == 4 || Mode == 5 || Mode == 6))
			{
				MenuMatchFlags = ModeThree;
				SessMatch = MatchRow = ThreeRow;
				if (ProbeThreeRow >= 0)
				{
					WritePlayerRow(FMath::Clamp(ProbeThreeRow, 0, PlayerRowCount() - 1));
				}
			}
			if (ProbeCage && Mode == 0)
			{
				MenuMatchFlags = int32(NMMatchType::Single | NMMatchType::Cage);
				SessMatch = MatchRow = 4;
			}
			if (Mode == 1)
			{
				int32 Order = First == ENMFEScreen::Teams ? 2 : -1, Count = -1;
				FParse::Value(Cmd, TEXT("NMFEOrder="), Order);
				FParse::Value(Cmd, TEXT("NMFECount="), Count);
				SessMatch = FMath::Clamp(Order, -1, 2);
				SessCount = Count >= 4 ? FMath::Clamp(Count / 4 * 4, 4, MaxSlots) : First == ENMFEScreen::Teams ? 12 : -1;
			}
			BuildMatchTab();
			BuildPlayerTab();
			BuildRulesTab();
			BuildBeltTab();
			if (Mode == 1)
			{
				BuildNumberTab();
			}
			if (First == ENMFEScreen::Select || First == ENMFEScreen::Teams)
			{
				FillSkippedTabs();
				SeatChampion();
				EnterPage(TileMemory);
			}
			if (First == ENMFEScreen::Teams)
			{
				SelectFrom = ENMFEScreen::Match;
				EnterTeams(false);
			}
		}
		NextScreen = First;
		ApplyScreen();
	}
	if (GI)
	{
		MainPage = FMath::Clamp(GI->MainPage, 0, 2);
		ArenaCategory = NMArena::CategoryOf(GI->LastArena);
		ArenaRow = ArenaCategory == 0 ? 0 : FMath::Max(NMArena::RowIn(ArenaCategory, GI->LastArena), 0);
	}
	if (GI)
	{
		GI->Entry = ENMFrontEndEntry::Boot;
		GI->Setup.bActive = false;
	}
	bMusicPending = true;
	UE_LOG(LogNMFE, Log, TEXT("NMFE start: screen %d"), int32(Screen));
}

void ANMFrontEndGameMode::ReadPads()
{
	int32 Plugged = 1;
	if (!FParse::Param(FCommandLine::Get(), TEXT("NMNoP2Pad")))
	{
		for (int32 User = 1; User < 4; ++User)
		{
			bool bConnected = false;
			TArray<FInputDeviceId> Devices;
			IPlatformInputDeviceMapper::Get().GetAllInputDevicesForUser(FPlatformMisc::GetPlatformUserForUserIndex(User), Devices);
			for (const FInputDeviceId& D : Devices)
			{
				bConnected = bConnected || IPlatformInputDeviceMapper::Get().GetInputDeviceConnectionState(D) == EInputDeviceConnectionState::Connected;
			}
			if (!bConnected)
			{
				break;
			}
			Plugged = User + 1;
		}
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("NMP2Pad")))
	{
		Plugged = FMath::Max(Plugged, 2);
	}
	Plugged = FMath::Max(Plugged, ForcePads);
	if (Plugged != PadsConnected)
	{
		PadsConnected = Plugged;
		bP2Connected = Plugged >= 2;
		UE_LOG(LogNMFE, Log, TEXT("NMFE second controller %s (%d plugged in)"), bP2Connected ? TEXT("connected") : TEXT("absent"), Plugged);
		for (int32 User = 1; User < Plugged; ++User)
		{
			if (!UGameplayStatics::GetPlayerController(this, User))
			{
				UGameplayStatics::CreatePlayer(this, User, true);
			}
		}
	}
	for (int32 I = 0; I < 4; ++I)
	{
		FNMPadFrame F;
		const UNMGameInstance* ScriptGI = UNMGameInstance::Get(this);
		const bool bScriptWaits = ScriptStep[I] < Scripts[I].Num() && Screen == ENMFEScreen::Title && ScriptGI && !ScriptGI->IsEverythingLoaded();
		if (bScriptWaits)
		{
		}
		else if (ScriptStep[I] < Scripts[I].Num())
		{
			const FNMPadScriptStep& Step = Scripts[I][ScriptStep[I]];
			F.Held = Step.Held;
			F.Stick = Step.Stick;
			F.Analog = Step.Analog;
			if (++ScriptFrame[I] >= Step.Frames)
			{
				ScriptFrame[I] = 0;
				++ScriptStep[I];
			}
		}
		else
		{
			if (ANMMatchPlayerController* PC = Cast<ANMMatchPlayerController>(UGameplayStatics::GetPlayerController(this, I)))
			{
				F = PC->ConsumePad();
				if (I == 0 && PC->IsInputKeyDown(EKeys::Escape))
				{
					F.Held = (F.Held & ~int32(ENMButton::Start)) | int32(ENMButton::CDown);
				}
			}
		}
		int32 Held = F.Held;
		if (F.Stick.Y >= StickDeflect) { Held |= KUp; }
		if (F.Stick.Y <= -StickDeflect) { Held |= KDown; }
		if (F.Stick.X >= StickDeflect) { Held |= KRight; }
		if (F.Stick.X <= -StickDeflect) { Held |= KLeft; }
		FMenuPad& M = Pads[I];
		M.Held = Held;
		M.Pressed = Held & ~PrevHeld[I];
		M.Analog = F.Analog;
		M.Repeat = 0;
		for (int32 B = 0; B < 16; ++B)
		{
			const int32 Bit = 1 << B;
			if (M.Pressed & Bit)
			{
				M.Repeat |= Bit;
				RepeatCount[I][B] = 4;
			}
			else if ((Held & Bit) && RepeatCount[I][B]-- == 0)
			{
				M.Repeat |= Bit;
				RepeatCount[I][B] = 1;
			}
		}
		PrevHeld[I] = Held;
	}
}

ANMFrontEndGameMode::FMenuPad ANMFrontEndGameMode::PadForSlot(int32 Slot)
{
	// func_8010F194: a slot is driven by its controller; a CPU slot by controller 1
	if (Screen == ENMFEScreen::Select && GetMenuMode() == 2)
	{
		return Pads[0];
	}
	if (Screen == ENMFEScreen::Select && GetMenuMode() == 3)
	{
		FMenuPad M;
		for (int32 I = 0; I < FMath::Clamp(PadCount(), 1, 4); ++I)
		{
			M.Held |= Pads[I].Held;
			M.Pressed |= Pads[I].Pressed;
			M.Repeat |= Pads[I].Repeat;
			if (M.Analog.IsNearlyZero())
			{
				M.Analog = Pads[I].Analog;
			}
		}
		return M;
	}
	if (Screen == ENMFEScreen::Select)
	{
		int32 C = 0;
		if (KindMode() == 1)
		{
			const int32 T = TeamOfSlot(Slot);
			C = T >= 0 ? Controller[T] : 0;
		}
		else if (Slot >= 0 && Slot < FMath::Min(NumSlots(), 4))
		{
			// a tag kind's "1P & CPU" lets 1P pick his own partner, and a handicap's too
			C = Controller[Slot];
		}
		if (C >= 2 && C <= 4)
		{
			return Pads[C - 1];
		}
	}
	return Pads[0];
}

void ANMFrontEndGameMode::StepModels()
{
	if (Screen == ENMFEScreen::Select)
	{
		// func_8010B254: no model for the first 6 updates at a tile
		const int32 Id = FocusedId();
		// WrestleMania 2000's: VPW2's select in every way, its model by VPW2's formula
		const bool bWm = IsWm2kLayout();
		const bool bVpw = IsVpwLayout() || bWm;
		// Revenge's layout: 0.2 s after the cursor moves, or its own pacing
		const bool bRv = IsRevengeLayout();
		const bool bShow = Id != 0 && (bRv ? RvTicks(FocusTimer) >= RvModelDelay() : FocusTimer > 5) && FadeState == ENMFEFade::None && Slide == 0
			&& RvSlide == 0 && !bGroupList;
		ANMFrontEndModel* M = Models[0];
		if (bShow)
		{
			const FString Row = RowOf(Id);
			if (!M->HasWrestler() || M->GetRow() != Row)
			{
				M->SetWrestler(Row, Costume);
				const FName RvClip = bRv ? RevengeSelectClip(Id) : NAME_None;
				if (bWm)
				{
					// WrestleMania 2000's select: his stand clip, its count of ends from 0
					WmSelectCount = 0;
					WmSelectPlaying = Wm2kPlayableSelectClip(M, Id, 0);
					M->Play(WmSelectPlaying, true);
				}
				else if (!RvClip.IsNone())
				{
					// Revenge's select: his walker clip, looped
					M->Play(RvClip, true);
					// Revenge's clock is 20 frames a second against the menus' 30 updates
					M->SetStepFrames(2.f / 3.f);
				}
				else if (const FNMWrestlerRow* R = M->GetRowData())
				{
					UE_CLOG(bRv, LogNMFE, Error, TEXT("NMFE no Revenge select clip for %s (Data/revenge_pages.json, nm_frontend_export.py --inl)"), *Row);
					M->Play(R->StyledAnim(TEXT("Idle")), true);
				}
				IdleLoops = 0;
				bTaunt = false;
				if (bVpw)
				{
					// func2_8012BD88: yaw 0x900, zoom 128
					VpwZoom = 128;
					ModelYawInput = 0.f;
				}
				else if (bRv)
				{
					ModelYawInput = 0.f;
				}
			}
			else if (bRv)
			{
				M->Step();
			}
			else if (bWm)
			{
				// WrestleMania 2000's select: each end of a clip counts, 9 wrapping to 0
				if (M->Step())
				{
					WmSelectCount = WmSelectCount + 1 >= 9 ? 0 : WmSelectCount + 1;
					const FName Next = Wm2kPlayableSelectClip(M, Id, WmSelectCount == 2 ? 1 : WmSelectCount == 8 ? 2 : 0);
					if (Next != WmSelectPlaying)
					{
						WmSelectPlaying = Next;
						M->Play(Next, true);
					}
				}
			}
			else if (M->Step())
			{
				const FNMWrestlerRow* R = M->GetRowData();
				if (bTaunt)
				{
					bTaunt = false;
					IdleLoops = 0;
					M->Play(R->StyledAnim(TEXT("Idle")), true);
				}
				else if (++IdleLoops >= 8)
				{
					static const int32 Slots[3] = { 0xE3, 0xE4, 0xE5 };
					const int32 TauntSlot = Slots[FMath::RandRange(0, 2)];
					const UNMWrestlerData* WD = M->GetWrestlerData();
					if (const UNMMoveDefinition* T = WD && WD->Moveset ? WD->Moveset->FindMove(TauntSlot) : nullptr)
					{
						if (T->Move.AttackerMontage)
						{
							UE_LOG(LogNMFE, Log, TEXT("NMFE taunt 0x%X %s"), TauntSlot, *GetNameSafe(T->Move.AttackerMontage));
							M->Play(T->Move.AttackerMontage->GetFName(), false);
							bTaunt = true;
						}
					}
					IdleLoops = 0;
				}
			}
			// func_8011B47C: the analog stick turns (x) and zooms (y) the model
			const FMenuPad& P = PadForSlot(CurSlot);
			if (FMath::Abs(P.Analog.Y) >= 0.06f)
			{
				ModelZoom = FMath::Clamp(int32(ModelZoom - P.Analog.Y * 80.f * 0.2f), 0, 0x80);
			}
			if (FMath::Abs(P.Analog.X) >= 0.06f)
			{
				ModelYawInput += float(P.Analog.X * 80.f);
			}
			if (bVpw)
			{
				if (FMath::Abs(P.Analog.Y) >= 0.06f)
				{
					VpwZoom = FMath::Clamp(int32(VpwZoom - P.Analog.Y * 80.f * 0.2f), 0, 128);
				}
				if (bWm)
				{
					// WrestleMania 2000's place in its own world, through its own menu camera
					M->Place(VpwModelPos(VpwZoom), SelectModelRot - ModelYawInput, 0.f);
				}
				else
				{
					M->Place(VpwModelPos(VpwZoom), SelectModelRot - ModelYawInput, VpwModelZ, false);
				}
			}
			else if (bRv)
			{
				const FNMWrestlerRow* Body = M->GetRowData();
				const float Scale = Body ? Body->BodyScaleFor(M->GetShownCostume()) : 1.f;
				M->Place(FVector::ZeroVector, 2048.f - ModelYawInput, 0.f);
				M->SetActorScale3D(FVector(Scale));
				M->SetActorLocation(RevengeToPort(FVector(-108.f, 64.f, -708.f)));
			}
			else
			{
				const FVector Pos(float(30 + (ModelZoom * -10) / 128), float(100 + (ModelZoom * -15) / 128), float(-750 + (ModelZoom * -0xB4) / 128));
				M->Place(Pos, SelectModelRot - ModelYawInput, SelectModelPos.Z);
			}
			PanelAlpha = FMath::Min(255, PanelAlpha + 0x40);
			Sweep = FMath::Min(16, Sweep + 1);
		}
		else
		{
			M->ClearWrestler();
			PanelAlpha = FMath::Max(0, PanelAlpha - 0x40);
			Sweep = 0;
		}
	}
	else
	{
		// func_8011B9E8 -7: frame 0 held, a still pose
	}
}

UTexture2D* ANMFrontEndGameMode::PortraitBackdrop()
{
	static const bool bOn = FParse::Param(FCommandLine::Get(), TEXT("NMFEPortraitBg"));
	if (!bOn)
	{
		return nullptr;
	}
	if (!BgPortrait)
	{
		BgPortrait = UTexture2D::CreateTransient(1, 1, PF_B8G8R8A8);
		if (FColor* Px = static_cast<FColor*>(BgPortrait->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE)))
		{
			*Px = FColor(143, 145, 149);
		}
		BgPortrait->GetPlatformData()->Mips[0].BulkData.Unlock();
		BgPortrait->UpdateResource();
	}
	return BgPortrait;
}

void ANMFrontEndGameMode::StepMenu()
{
	++UpdateCount;
	// dev switch -NMFECmds="<update>:<console command>;..." (-NMFECmdsAfter= when coming back from a match): console commands at exact menu updates, e.g. "NMShotUI C:\Temp\x.png" or "quit" ('~' stands for a space in a command)
	while (ProbeCmds.Num() > 0 && ProbeCmds[0].Key <= UpdateCount)
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			UE_LOG(LogNMFE, Log, TEXT("NMFE probe command at update %d: %s"), UpdateCount, *ProbeCmds[0].Value);
			PC->ConsoleCommand(ProbeCmds[0].Value);
		}
		ProbeCmds.RemoveAt(0);
	}
	ReadPads();
	// the panels' pulse, -10 .. 10
	if (bPulseUp)
	{
		if (++Pulse > 10) { bPulseUp = false; }
	}
	else
	{
		if (--Pulse < -10) { bPulseUp = true; }
	}
	StepFade();
	if (bTravelling)
	{
		return;
	}
	StepRoom();
	bPromptAsked = false;
	bMessageAsked = false;
	if (Screen == ENMFEScreen::Main)
	{
		const UNMStorySubsystem* Story = UNMStorySubsystem::Get(this);
		bChampionshipLocked = Story && Story->IsRowLocked();
	}
	if (St.MenuState != 0)
	{
		StepStoryMenuState();
	}
	else if (FadeState == ENMFEFade::None && !IsRoomMoving())
	{
		const FMenuPad P = PadForSlot(CurSlot);
		switch (Screen)
		{
		case ENMFEScreen::StoryList: StepStoryList(P); break;
		case ENMFEScreen::Story: StepStory(P); break;
		case ENMFEScreen::Select: StepSelect(P); break;
		case ENMFEScreen::Matchup: StepMatchup(P); break;
		case ENMFEScreen::Title: StepTitle(P); break;
		case ENMFEScreen::Main: StepMain(P); break;
		case ENMFEScreen::Arena: if (!StepDialog(P)) { StepArena(P); } break;
		case ENMFEScreen::Options: if (bKotrOptions) { StepKotrOptions(P); } else if (bPpvOptions) { StepPpvOptions(P); } else { StepOptions(P); } break;
		case ENMFEScreen::Bracket: StepBracket(P); break;
		case ENMFEScreen::Card: StepCard(P); break;
		case ENMFEScreen::Keyboard: StepKeyboard(P); break;
		case ENMFEScreen::Match: if (!StepDialog(P)) { StepMatchTab(P); } break;
		case ENMFEScreen::Player: if (!StepDialog(P)) { StepPlayerTab(P); } break;
		case ENMFEScreen::Rules: if (!StepDialog(P)) { StepRulesTab(P); } break;
		case ENMFEScreen::Belt: if (!StepDialog(P)) { StepBeltTab(P); } break;
		case ENMFEScreen::Number: if (!StepDialog(P)) { StepNumberTab(P); } break;
		case ENMFEScreen::Teams: StepTeams(P); break;
		case ENMFEScreen::Result: StepResult(P); break;
		default: StepPost(P); break;
		}
	}
	StepMenuAnim();
	StepStoryOverlay();
	StepNumberTurn();
	StepModels();
	if (bMusicPending)
	{
		// func_8010F3FC every update
		UNMMusicSubsystem* MusicSys = UNMMusicSubsystem::Get(this);
		if (!MusicSys || MusicSys->StepMenuRequest(0x20))
		{
			bMusicPending = false;
			UE_LOG(LogNMFE, Log, TEXT("NMFE menu music starts at update %d"), UpdateCount);
			bMenuMusicStarted = true;
		}
	}
	else
	{
		UpdateMusic();
	}
	if (!bPlayerWritten)
	{
		// no PLAYER row has set the slots yet (a dev run started on Select)
		Controller[0] = 1;
		Controller[1] = bP2Connected ? 2 : 0;
	}
	if (Screen == ENMFEScreen::PostMatch || Screen == ENMFEScreen::Matchup)
	{
		// the matchup's models keep the controllers of the pick
	}
	{
		// the post-match screen's result banner: +0x40 / -0x20 an update
		const bool bAsk = Screen == ENMFEScreen::PostMatch && FadeState == ENMFEFade::None && !bTravelling;
		PostBannerAlpha = bAsk ? FMath::Min(0xFF, PostBannerStored + 0x40) : PostBannerStored;
		PostBannerStored = FMath::Max(0, PostBannerAlpha - 0x20);
	}
	if (bLog)
	{
		UE_LOG(LogNMFE, Log, TEXT("NMFE %d screen %d fade %d state %d slot %d page %d tile %d type %d slide %d focus %d panel %d"), UpdateCount, int32(Screen), Fade,
			int32(FadeState), CurSlot, Page, Tile, Costume + 1, Slide, FocusTimer, PanelAlpha);
		if (IsTab(Screen))
		{
			UE_LOG(LogNMFE, Log, TEXT("NMFET %d rows main %d match %d player %d arena %d rules %d belt %d open %d cursors %d %d %d %d prompt %d glow %d dialog %X dim %d choice %d message %d pads %d"),
				UpdateCount, MainFade.Shown(), MatchFade.Shown(), PlayerFade.Shown(), ArenaFade.Shown(), RulesFade.Shown(), BeltFade.Shown(), bInputOpen ? 1 : 0, MatchRow, PlayerRow,
				RuleRow, BeltRow, PromptAlpha, GlowPulse, DialogState, DialogDim, DialogChoice, MessageAlpha, PadCount());
		}
		if (Screen == ENMFEScreen::Card || Screen == ENMFEScreen::Keyboard)
		{
			UE_LOG(LogNMFE, Log, TEXT("NMPPVF %d alpha %d open %d state %d cursor %d buttons %X shown %d playing %d count %d dialog %X kb %d,%d caret %d [%s] end %d"),
				UpdateCount, FadeOf(Screen).Shown(), bInputOpen ? 1 : 0, Ppv.State, Ppv.Cursor, Ppv.Buttons, Ppv.Shown, Ppv.Playing, Ppv.Count, DialogState, Kb.Col, Kb.Row,
				Kb.Caret, *Kb.Buffer, PpvEndTimer);
		}
		if (Screen == ENMFEScreen::Bracket)
		{
			UE_LOG(LogNMFE, Log, TEXT("NMKOTRF %d alpha %d open %d phase %d current %d cursor %d hi %d %d page %d scroll %d pending %d move %d mover %d lift %d %d swap %d buttons %X banner %d end %d"),
				UpdateCount, BracketFade.Shown(), bInputOpen ? 1 : 0, Kr.Phase, Kr.Current, Kr.Cursor, Kr.HiA, Kr.HiB, Kr.Page, Kr.Scroll, Kr.Pending, Kr.Move, Kr.MoverEntrant,
				Kr.Lift, Kr.Lift2, Kr.SwapCount, Kr.Buttons, Kr.BannerAlpha, KotrEndTimer);
		}
		if (Screen == ENMFEScreen::Title || Screen == ENMFEScreen::Main || Screen == ENMFEScreen::Arena || Screen == ENMFEScreen::Options)
		{
			int32 Live = 0;
			for (const FLineBurst& B : Bursts) { Live += B.T > 0 ? 1 : 0; }
			UE_LOG(LogNMFE, Log, TEXT("NMFEA %d rows title %d main %d arena %d options %d open %d moving %d page %d cursor %d title state %X dim %d press %d message %d prompt %d glow %d bursts %d"),
				UpdateCount, TitleFade.Shown(), MainFade.Shown(), ArenaFade.Shown(), OptionsFade.Shown(), bInputOpen ? 1 : 0, IsRoomMoving() ? (bRoomEntrance ? 2 : 1) : 0, MainPage,
				MainCursor[MainPage], TitleState, TitleDim, GetPressStartAlpha(), MessageAlpha, PromptAlpha, GlowPulse, Live);
		}
	}
}

void ANMFrontEndGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	{
		// a long frame in the menus by the wall clock, with where the menus stood
		static double LastTick = 0.0;
		const double Now = FPlatformTime::Seconds();
		UE_CLOG(LastTick > 0.0 && Now - LastTick > 0.05 && !bTravelling, LogNMFE, Log, TEXT("NMFE hitch: %.0f ms before update %d (screen %d, page %d, tile %d)"),
			(Now - LastTick) * 1000.0, UpdateCount + 1, int32(Screen), Page, Tile);
		LastTick = Now;
	}
	if (UNMGameInstance* LoadGI = UNMGameInstance::Get(this))
	{
		// the title is the loading screen: it gives the load most of the frame
		LoadGI->TickLoad(Screen == ENMFEScreen::Title || bMatchConfirmed);
		LoadGI->LogLoadTick(TEXT("menus"), DeltaSeconds);
	}
	if (bTravelling || !Camera)
	{
		return;
	}
	Accumulator += FMath::Min(DeltaSeconds, 0.25f);
	while (Accumulator >= NM::FrameTime && !bTravelling)
	{
		Accumulator -= NM::FrameTime;
		StepMenu();
	}
	if (bTravelling)
	{
		return;
	}
	UpdateCamera();
	// Revenge's stage behind its screens
	constexpr double RvStep = 1.0 / 20.0;
	if (RvStageShown >= 0)
	{
		RvFxClock += FMath::Min(DeltaSeconds, 0.25f);
		while (RvFxClock >= RvStep)
		{
			RvFxClock -= RvStep;
			++RvFxSteps;
			StepRevengeStage();
		}
	}
	PresentRevengeStage();
	const float Alpha = FMath::Min(1.f, float(Accumulator / NM::FrameTime));
	for (ANMFrontEndModel* M : Models)
	{
		M->Present(Alpha, DeltaSeconds);
	}
	{
		// dev switch -NMFEFrameShots="<dir>|<first>-<last>,...": a shot with the menus' UI of every rendered frame while the menu update is in one of the ranges, <dir>\f_<update>_<n>.png
		static TArray<FIntPoint> ShotRanges;
		static FString ShotDir;
		static bool bShotParsed = false;
		static int32 ShotUpdate = -1, ShotSub = 0;
		if (!bShotParsed)
		{
			bShotParsed = true;
			FString V, Ranges;
			if (FParse::Value(FCommandLine::Get(), TEXT("NMFEFrameShots="), V, false) && V.Split(TEXT("|"), &ShotDir, &Ranges))
			{
				TArray<FString> Parts;
				Ranges.ParseIntoArray(Parts, TEXT(","));
				for (const FString& Part : Parts)
				{
					FString A, B;
					if (Part.Split(TEXT("-"), &A, &B))
					{
						ShotRanges.Add(FIntPoint(FCString::Atoi(*A), FCString::Atoi(*B)));
					}
				}
			}
		}
		for (const FIntPoint& R : ShotRanges)
		{
			if (UpdateCount >= R.X && UpdateCount <= R.Y)
			{
				ShotSub = UpdateCount == ShotUpdate ? ShotSub + 1 : 0;
				ShotUpdate = UpdateCount;
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s/f_%04d_%d.png"), *ShotDir, UpdateCount, ShotSub), true, false);
				break;
			}
		}
	}
	if (Music && bMusicIntro && !Music->IsPlaying())
	{
		// the intro has ended: the seamless loop body
		bMusicIntro = false;
		if (USoundWave* Loop = LoadObject<USoundWave>(nullptr, StoryLoop.IsEmpty() ? MusicLoop : *StoryLoop, nullptr, LOAD_NoWarn))
		{
			Loop->bLooping = true;
			Music->SetSound(Loop);
			Music->Play();
			UE_LOG(LogNMFE, Log, TEXT("NMFE music loop"));
		}
	}
}

bool UNMFrontEndWidget::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return true;
	}
	Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("NMFE"));
	WidgetTree->RootWidget = Root;
	const auto Add = [this]()
	{
		UImage* Img = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(Img);
		CanvasSlot->SetAutoSize(false);
		Img->SetVisibility(ESlateVisibility::Hidden);
		return Img;
	};
	// King of the Ring's tree lines first, under everything else
	KotrLines = WidgetTree->ConstructWidget<UNMKotrLines>(UNMKotrLines::StaticClass());
	if (UCanvasPanelSlot* LinesSlot = Root->AddChildToCanvas(KotrLines))
	{
		LinesSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		LinesSlot->SetOffsets(FMargin(0.f));
	}
	for (int32 I = 0; I < 640; ++I)
	{
		Pool.Add(Add());
	}
	PoolState.SetNumZeroed(Pool.Num());
	FadeImage = Add();
	return true;
}

UTexture2D* UNMFrontEndWidget::Tex(const FString& Name)
{
	if (TObjectPtr<UTexture2D>* Found = Cache.Find(Name))
	{
		return *Found;
	}
	UTexture2D* T = NMAssetIndex::Load<UTexture2D>(NMAssetIndex::EKind::UI, Name);
	if (!T)
	{
		UE_LOG(LogNMFE, Error, TEXT("NMFE no texture %s"), *Name);
	}
	Cache.Add(Name, T);
	return T;
}

UTexture2D* UNMFrontEndWidget::File(int32 FileId)
{
	return Tex(FString::Printf(TEXT("tex_%04X"), FileId));
}

void UNMFrontEndWidget::Put(UTexture2D* T, float X0, float Y0, float X1, float Y1, const FLinearColor& Color, bool bFullWidth)
{
	if (!Pool.IsValidIndex(Used))
	{
		return;
	}
	UImage* Img = Pool[Used++];
	if (uint8& State = PoolState[Used - 1])
	{
		// the image was last drawn by PutUV or PutTurned
		if (State & 1)
		{
			FSlateBrush Whole = Img->GetBrush();
			Whole.SetUVRegion(FBox2f(FVector2f(0.f, 0.f), FVector2f(1.f, 1.f)));
			Img->SetBrush(Whole);
		}
		if (State & 2)
		{
			Img->SetRenderTransformAngle(0.f);
		}
		if (State & 4)
		{
			Img->SetRenderTransform(FWidgetTransform());
		}
		State = 0;
	}
	if (T)
	{
		if (Img->GetBrush().GetResourceObject() != T)
		{
			Img->SetBrushFromTexture(T, false);
		}
	}
	else if (Img->GetBrush().GetResourceObject() != nullptr)
	{
		Img->SetBrushFromTexture(nullptr, false);
	}
	FLinearColor Shown = Color;
	Shown.A *= AlphaScale;
	Img->SetColorAndOpacity(Shown);
	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Img->Slot))
	{
		const float L = bFullWidth ? 0.f : OffsetX + X0 * ScaleX;
		const float R = bFullWidth ? ViewW : OffsetX + X1 * ScaleX;
		CanvasSlot->SetPosition(FVector2D(L, Y0 * ScaleY));
		CanvasSlot->SetSize(FVector2D(R - L, (Y1 - Y0) * ScaleY));
	}
	Img->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UNMFrontEndWidget::PutFlat(float X0, float Y0, float X1, float Y1, const FLinearColor& Color, bool bFullWidth)
{
	Put(nullptr, X0, Y0, X1, Y1, Color, bFullWidth);
}

void UNMFrontEndWidget::DrawLiveFrame(UCanvas* Canvas, const FVector2D& Size) const
{
	if (!Canvas || ScaleX <= 0.f || ScaleY <= 0.f)
	{
		return;
	}
	const float SX = float(Size.X) / 480.f / ScaleX, SY = float(Size.Y) / 240.f / ScaleY;
	const auto One = [&](const UImage* Img)
	{
		const UCanvasPanelSlot* CanvasSlot = Img ? Cast<UCanvasPanelSlot>(Img->Slot) : nullptr;
		if (!CanvasSlot || !Img->IsVisible())
		{
			return;
		}
		const FSlateBrush& Brush = Img->GetBrush();
		const FBox2f Region = Brush.GetUVRegion();
		const FBox2f UV = Region.bIsValid ? Region : FBox2f(FVector2f(0.f, 0.f), FVector2f(1.f, 1.f));
		const FVector2D At = CanvasSlot->GetPosition(), Extent = CanvasSlot->GetSize();
		Canvas->K2_DrawTexture(Cast<UTexture>(Brush.GetResourceObject()), FVector2D((At.X - OffsetX) * SX, At.Y * SY), FVector2D(Extent.X * SX, Extent.Y * SY),
			FVector2D(UV.Min), FVector2D(UV.Max - UV.Min), Img->GetColorAndOpacity(), BLEND_Translucent, Img->GetRenderTransformAngle(), FVector2D(0.5f, 0.5f));
	};
	for (const TObjectPtr<UImage>& Img : Pool)
	{
		One(Img);
	}
	One(FadeImage);
}

void UNMFrontEndWidget::PutOverlayText(const FString& Name, float X, float Top, int32 Alpha, bool bRight)
{
	if (Alpha <= 0)
	{
		return;
	}
	UTexture2D* T = Tex(Name);
	if (!T)
	{
		return;
	}
	// func_800DC6F0: the string is drawn height x (0x200 - alpha) / 0xFF tall from its top
	const float W = float(T->GetSizeX());
	const float H = float(T->GetSizeY()) * float(0x200 - Alpha) / 255.f;
	const float X0 = bRight ? X - W : X - W * 0.5f;
	Put(T, X0, Top, X0 + W, Top + H, FLinearColor(1.f, 1.f, 1.f, float(Alpha) / 255.f));
}

void UNMFrontEndWidget::PutText(const FString& Name, float X, float Y, int32 Alpha, float MaxW, float MaxH)
{
	UTexture2D* T = Tex(Name);
	if (!T)
	{
		return;
	}
	const float W = FMath::Min(float(T->GetSizeX()) * Alpha / 255.f, MaxW);
	const float H = FMath::Min(float(T->GetSizeY()) * Alpha / 255.f, MaxH);
	Put(T, X - W * 0.5f, Y - H * 0.5f, X + W * 0.5f, Y + H * 0.5f);
}

void UNMFrontEndWidget::DrawPage(const ANMFrontEndGameMode* GM, int32 PageIndex, float DX, float Opacity, bool bCurrent)
{
	// func_8011DCC4: the unfocused tile's portrait dimmed in a small frame
	const int32 N = ANMFrontEndGameMode::PageSize(PageIndex);
	const int32 Focus = bCurrent ? GM->GetTile() : -1;
	for (int32 I = 0; I < N; ++I)
	{
		const int32 Id = ANMFrontEndGameMode::PageWrestler(PageIndex, I);
		const int32 C = I == Focus ? GM->GetCostume() : 0;
		const float CX = ItemX(float(FrontT().TileX[I]) + DX), CY = ItemY(float(FrontT().TileY[I]));
		const float Disabled = (GM->CanPick(Id) || !GM->GetSlotId(0)) && GM->CanPick(Id) ? 1.f : 0.5f;
		const auto Quad = [&](UTexture2D* T, float H, const FLinearColor& Col)
		{
			Put(T, CX - 1.612f * H, CY - 1.0714f * H, CX + 1.612f * H, CY + 1.0714f * H, FLinearColor(Col.R, Col.G, Col.B, Col.A * Opacity * Disabled));
		};
		if (I == Focus)
		{
			Quad(ANMFrontEndGameMode::Portrait(Id, C), 17.f, FLinearColor::White);
			Quad(File(0x459D), 21.f, Srgb(0x91, 0xFF, 0x20, 0xA0 / 255.f));
			Quad(File(0x459C), 21.f, FLinearColor::White);
		}
		else
		{
			Quad(ANMFrontEndGameMode::Portrait(Id, C), 12.f, Srgb(0xBF, 0xBF, 0xBF));
			Quad(File(0x4599), 14.f, FLinearColor::White);
		}
	}
}

void UNMFrontEndWidget::DrawRightPanel(const ANMFrontEndGameMode* GM)
{
	// func_80114FBC: the panels per layout
	const int32 Slots = FMath::Min(GM->NumSlots(), 4);
	const bool bRef = GM->IsRefKind();
	const int32 Layout = bRef ? (GM->IsTripleKind() ? 6 : GM->IsHandicapKind() ? 7 : 5) : GM->IsTripleKind() ? 2 : GM->IsHandicapKind() ? 3 : 0;
	const int32 (*BackRect)[4] = Layout == 5 ? FrontT().BackRect5 : Layout == 6 ? FrontT().BackRect6 : Layout == 7 ? FrontT().BackRect7 : Layout == 2 ? FrontT().BackRectT : Layout == 3 ? FrontT().BackRectH : FrontT().BackRect2;
	const int32 (*PortraitRect)[4] = Layout == 5 ? FrontT().PortraitRect5 : Layout == 6 ? FrontT().PortraitRect6 : Layout == 7 ? FrontT().PortraitRect7 : Layout == 2 ? FrontT().PortraitRectT : Layout == 3 ? FrontT().PortraitRectH : FrontT().PortraitRect2;
	const int32 (*LabelRect)[4] = Layout == 5 ? FrontT().LabelRect5 : Layout == 6 ? FrontT().LabelRect6 : Layout == 7 ? FrontT().LabelRect7 : Layout == 2 ? FrontT().LabelRectT : Layout == 3 ? FrontT().LabelRectH : FrontT().LabelRect2;
	const int32 (*EmptyLabel)[4] = Layout == 5 ? FrontT().EmptyLabel5 : Layout == 6 ? FrontT().EmptyLabel6 : Layout == 7 ? FrontT().EmptyLabel7 : Layout == 2 ? FrontT().EmptyLabelT : Layout == 3 ? FrontT().EmptyLabelH : FrontT().EmptyLabel2;
	const FLinearColor Glow = Srgb(0x91, 0xFF, 0x20, FMath::Clamp((GM->GetPulse() * 5 + 128) / 255.f, 0.f, 1.f));
	for (int32 I = 0; I < Slots; ++I)
	{
		// the referee's back is tinted; the others' grey
		Put(File(0x459A), BackRect[I][0], BackRect[I][1], BackRect[I][2], BackRect[I][3], bRef && I == 0 ? Srgb(0x29, 0xFF, 0xF9, 0.5f) : Srgb(6, 6, 6, 0.5f));
	}
	for (int32 I = 0; I < Slots; ++I)
	{
		const int32* PR = PortraitRect[I];
		const int32* LR = LabelRect[I];
		const int32 Id = GM->GetSlotId(I);
		const int32 Ctrl = FMath::Clamp(GM->SlotLabelPad(I), 0, 4);
		const int32 LabelFile = Ctrl == 0 ? 0x45AA : 0x45A0 + Ctrl * 2;
		if (Id > 0 && I != GM->GetCurSlot())
		{
			Put(ANMFrontEndGameMode::Portrait(Id, GM->GetSlotCostume(I)), PR[0], PR[1], PR[2], PR[3]);
			if (Id == GM->GetSeatedChampion() && I == Slots - 1)
			{
				// the champion's laurel over the portrait's rectangle moved down 9
				Put(File(0x45B1), PR[0], PR[1] + 9, PR[2], PR[3] + 9);
			}
			const FString Name = FString::Printf(TEXT("txt_short_%d_%d"), Id, GM->GetSlotCostume(I));
			PutText(Name, (LR[0] + LR[2]) * 0.5f, (LR[1] + LR[3]) * 0.5f, 255, float(PR[2] - PR[0]), 12.f);
		}
		else if (I == GM->GetCurSlot())
		{
			if (GM->FocusedId() != 0)
			{
				Put(ANMFrontEndGameMode::Portrait(GM->FocusedId(), GM->GetCostume()), PR[0], PR[1], PR[2], PR[3]);
			}
			Put(File(0x459D), PR[0] - 9, PR[1] - 6, PR[2] + 9, PR[3] + 6, Glow);
			Put(File(0x459C), PR[0] - 9, PR[1] - 6, PR[2] + 9, PR[3] + 6);
			Put(File(LabelFile + 1), LR[0], LR[1], LR[2], LR[3], Glow);
			Put(File(LabelFile), LR[0], LR[1], LR[2], LR[3]);
		}
		else
		{
			const int32* ER = EmptyLabel[I];
			if (ER[2] > 0)
			{
				Put(File(LabelFile), ER[0], ER[1], ER[2], ER[3]);
			}
			Put(File(0x459C), PR[0], PR[1], PR[2], PR[3]);
		}
	}
	const int32* VR = FrontT().VsRect[Layout];
	Put(File(0x459E), VR[0], VR[1], VR[2], VR[3]);
	if (Layout == 3 || Layout == 7)
	{
		Put(File(0x45AE), 372, 70, 398, 80);
	}
	if (bRef)
	{
		const int32* SR = FrontT().Sign[Layout - 5];
		Put(File(0x45AF), SR[0], SR[1], SR[2], SR[3]);
		Put(File(0x45B0), SR[0], SR[1], SR[2], SR[3], Srgb(0x29, 0xFF, 0xF9, 0.5f));
	}
}

void UNMFrontEndWidget::DrawNamePanel(const ANMFrontEndGameMode* GM)
{
	// the costume overlay, all scaled by its alpha
	const int32 A = GM->GetPanelAlpha();
	const int32 Id = GM->FocusedId();
	if (A <= 0 || Id == 0)
	{
		return;
	}
	const int32 C = GM->GetCostume();
	const float PW = (A * 0xB6) / 255, PH = (A * 0x1C) / 255;
	Put(File(0x459B), 0xC0 - PW, 0xC6 - PH, 0xC0 + PW, 0xC6 + PH, Srgb(0x91, 0xFF, 0x20, 0.5625f));
	const int32 S = GM->GetSweep();
	if (S >= 1 && S < 16)
	{
		const float Alpha = S > 9 ? (15 - S) * 0x33 / 255.f : 1.f;
		const float W = (FMath::Min(S, 10) * 0x4C) >> 1;
		const float H = int32(48.f - S * 1.5f) / 2;
		Put(File(0x459F), 0x91 - W, 0xC4 - H, 0x91 + W, 0xC4 + H, Srgb(0x08, 0xCE, 0x15, Alpha));
	}
	PutText(FString::Printf(TEXT("txt_name_%d_%d"), Id, C), 0x7D, 0xC6, A, 0xA5, 0x12);
	PutText(FString::Printf(TEXT("txt_height_%d_%d"), Id, C), 0xF0, 0xBC, A, 0x46, 0x12);
	PutText(FString::Printf(TEXT("txt_weight_%d_%d"), Id, C), 0x131, 0xBC, A, 0x32, 0x12);
	PutText(TEXT("txt_type"), 0x104, 0xCD, A, 0x5A, 0x12);
	PutText(FString::Printf(TEXT("txt_digit_%d"), C + 1), 0x140, 0xCD, A, 0x1E, 0x12);
	const float BW = (A * 0xD) / 255, BH = (A * 0xB) / 255;
	Put(File(0x4598), 0x140 - BW, 0xCD - BH, 0x140 + BW, 0xCD + BH);
}

void UNMFrontEndWidget::PutPlain(UTexture2D* T, float X, float Y, float MaxW, float MaxH, const FLinearColor& Color)
{
	if (T)
	{
		const float W = FMath::Min(float(T->GetSizeX()), MaxW), H = FMath::Min(float(T->GetSizeY()), MaxH);
		Put(T, X - W * 0.5f, Y - H * 0.5f, X + W * 0.5f, Y + H * 0.5f, Color);
	}
}

void UNMFrontEndWidget::DrawVpwList(const ANMFrontEndGameMode* GM, int32 PageIndex, float DX, float Opacity, bool bCurrent)
{
	// func2_8012D93C: the bar, dimmed unless selected, and the name up to the bar's width
	UTexture2D* Bar = Tex(TEXT("vp_bar"));
	const int32 N = ANMFrontEndGameMode::PageSize(PageIndex);
	const int32 Focus = bCurrent ? GM->GetTile() : -1;
	const int32 Phase = GM->GetUpdateCount();
	const float V0 = N > 8 ? VpwRowV - 16.f : VpwRowV;
	const float U = VpwListU + DX;
	const auto Name = [&](int32 I)
	{
		const int32 C = I == Focus ? GM->GetCostume() : 0;
		if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_name_%d_%d"), ANMFrontEndGameMode::PageWrestler(PageIndex, I), C)))
		{
			const float W = FMath::Min(float(T->GetSizeX()), 192.f) * 104.f / 192.f;
			const float V = V0 + 16.f * I;
			Put(T, VpwX(U - W * 0.5f), VpwY(V - 7.f), VpwX(U + W * 0.5f), VpwY(V + 8.f), FLinearColor(1.f, 1.f, 1.f, Opacity));
		}
	};
	for (int32 I = 0; I < N; ++I)
	{
		if (I != Focus)
		{
			const float V = V0 + 16.f * I;
			const float Blocked = GM->CanPick(ANMFrontEndGameMode::PageWrestler(PageIndex, I)) ? 1.f : 0.5f;
			Put(Bar, VpwX(U - 57.f), VpwY(V - 7.f), VpwX(U + 56.f), VpwY(V + 8.f), Srgb(0x80, 0x80, 0x80, Opacity * Blocked));
			Name(I);
		}
	}
	if (Focus >= 0 && Focus < N)
	{
		// the selected one over its neighbours: the cursor plate, the bar in full colour
		const float V = V0 + 16.f * Focus;
		const float L = Breathe(Phase), R = Breathe(Phase - 3), Top = Breathe(Phase - 4), B = Breathe(Phase - 7);
		Put(Tex(TEXT("vp_cursor")), VpwX(U - 61.f - L), VpwY(V - 10.f - Top), VpwX(U + 60.f + R), VpwY(V + 11.f + B), FLinearColor(1.f, 1.f, 1.f, Opacity));
		Put(Bar, VpwX(U - 57.f - L), VpwY(V - 7.f - Top), VpwX(U + 56.f + R), VpwY(V + 8.f + B), FLinearColor(1.f, 1.f, 1.f, Opacity));
		Name(Focus);
	}
}

void UNMFrontEndWidget::DrawVpwGroups(const ANMFrontEndGameMode* GM)
{
	// func2_8012F51C: the header unfolds into two columns; the cursor once it is open
	UTexture2D* Head = Tex(TEXT("vp_head"));
	const int32 N = ANMFrontEndGameMode::GroupEntries(), Left = N - N / 2;
	const float S = float(GM->GetGroupOpen()) / float(ANMFrontEndGameMode::GroupOpenFrames);
	const int32 Focus = GM->GetGroupCursor();
	const int32 Phase = GM->GetUpdateCount();
	const auto Draw = [&](int32 I, bool bFocus)
	{
		const int32 Col = I < Left ? 0 : 1, Row = I < Left ? I : I - Left;
		const float U = VpwListU + Col * 131.6f * S, V = VpwHeaderV + Row * 16.f * S;
		if (bFocus && GM->GetGroupOpen() >= ANMFrontEndGameMode::GroupOpenFrames)
		{
			const float L = Breathe(Phase), R = Breathe(Phase - 3), Top = Breathe(Phase - 4), B = Breathe(Phase - 7);
			Put(Tex(TEXT("vp_cursor")), VpwX(U - 62.f - L), VpwY(V - 11.f - Top), VpwX(U + 62.f + R), VpwY(V + 11.f + B));
		}
		Put(Head, VpwX(U - 58.f), VpwY(V - 7.f), VpwX(U + 58.f), VpwY(V + 7.f), bFocus ? FLinearColor::White : Srgb(0x80, 0x80, 0x80));
		const ENMGame EntryGame = ANMFrontEndGameMode::GroupEntryGame(I);
		const FString Label = I < ANMFrontEndGameMode::VpwPageCount() ? FString::Printf(TEXT("txt_vp_group_%d"), ANMFrontEndGameMode::GroupEntryPage(I))
			: EntryGame == ENMGame::Revenge ? FString(TEXT("txt_vp_group_rv")) : EntryGame == ENMGame::WM2000 ? FString(TEXT("txt_vp_group_wm"))
			: FString(TEXT("txt_vp_group_nm"));
		if (UTexture2D* T = Tex(Label))
		{
			const float W = FMath::Min(float(T->GetSizeX()), 192.f) * 104.f / 192.f;
			Put(T, VpwX(U - W * 0.5f), VpwY(V - 7.f), VpwX(U + W * 0.5f), VpwY(V + 8.f));
		}
	};
	for (int32 I = 0; I < N; ++I)
	{
		if (I != Focus)
		{
			Draw(I, false);
		}
	}
	Draw(Focus, true);
}

void UNMFrontEndWidget::DrawSelectVpw(const ANMFrontEndGameMode* GM)
{
	// The breadcrumbs: the plates of the menus VPW2 came through
	static const float CrumbX[3][2] = { { 36.f, 113.f }, { 119.f, 196.f }, { 202.f, 279.f } };
	static const float CrumbShade[3] = { 0.25f, 0.6f, 0.7f };
	// the mode, the match kind (a Royal Rumble: its ORDER row) and the arena
	const int32 Mode = GM->GetMenuMode();
	const UNMGameInstance* CrumbGI = UNMGameInstance::Get(GM);
	const int32 Arena = CrumbGI ? CrumbGI->LastArena : 0;
	static const TCHAR* const OrderCrumb[3] = { TEXT("txt_vp_crumb_k_random"), TEXT("txt_vp_crumb_k_select"), TEXT("txt_vp_crumb_k_teambattle") };
	const int32 KMode = GM->KindMode();
	const FString Crumb[2] = { Mode == 1 ? TEXT("txt_vp_crumb_m1") : Mode == 2 ? TEXT("txt_vp_crumb_m2") : Mode == 3 ? TEXT("txt_vp_crumb_m3") : Mode == 5 ? TEXT("txt_vp_crumb_m5") : TEXT("txt_vp_crumb_m0"),
		KMode == 1 ? OrderCrumb[FMath::Clamp(GM->GetRumbleOrder(), 0, 2)] : KMode == 4 ? TEXT("txt_vp_crumb_k_referee")
		: (Mode == 3 && (GM->GetKotr().Kind & 0x40)) || (Mode == 2 && KMode == 5) ? TEXT("txt_vp_crumb_k_ladder") : GM->IsCageKind() ? TEXT("txt_vp_crumb_k_cage")
		: GM->IsTagKind() ? TEXT("txt_vp_crumb_k_tag") : GM->IsTripleKind() ? TEXT("txt_vp_crumb_k_triple") : GM->IsHandicapKind() ? TEXT("txt_vp_crumb_k_handicap")
		: TEXT("txt_vp_crumb_k_single") };
	for (int32 I = 0; I < 3; ++I)
	{
		const float S = CrumbShade[I];
		Put(Tex(FString::Printf(TEXT("vp_crumb_%d"), I)), CrumbX[I][0], 18.f, CrumbX[I][1], 32.f, FLinearColor(S, S, S));
		const float CX = (CrumbX[I][0] + CrumbX[I][1]) * 0.5f, CW = CrumbX[I][1] - CrumbX[I][0] - 4.f;
		if (I < 2)
		{
			PutPlain(Tex(Crumb[I]), CX, 25.f, CW, 13.f);
		}
		else if (Arena >= 0 && Arena <= 9)
		{
			Put(File(0x462B + Arena), CX - CW * 0.5f, 18.5f, CX + CW * 0.5f, 31.5f);
		}
		else if (NMArena::IsWM2000Venue(Arena))
		{
			// one of WrestleMania 2000's seven: its arena select's logo, kept in shape
			const float H = 13.f, W = H * 2.f * 78.2f / 52.1f;
			const int32 Row = NMArena::WM2000RowOf(Arena);
			Put(Tex(FString::Printf(TEXT("txt_wma_%d_l"), Row)), CX - W * 0.5f, 25.f - H * 0.5f, CX, 25.f + H * 0.5f);
			Put(Tex(FString::Printf(TEXT("txt_wma_%d_r"), Row)), CX, 25.f - H * 0.5f, CX + W * 0.5f, 25.f + H * 0.5f);
		}
		else if (NMArena::IsRevengeVenue(Arena))
		{
			// one of Revenge's six: its own arena select's name art, kept in shape
			if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_rva_%d"), NMArena::RevengeRowOf(Arena))))
			{
				const float Fit = FMath::Min(CW / float(T->GetSizeX()), 13.f / float(T->GetSizeY()));
				Put(T, CX - T->GetSizeX() * Fit * 0.5f, 25.f - T->GetSizeY() * Fit * 0.5f, CX + T->GetSizeX() * Fit * 0.5f, 25.f + T->GetSizeY() * Fit * 0.5f);
			}
		}
		else
		{
			// the port's further arenas, as VPW2's arena select names them
			PutPlain(Tex(FString::Printf(TEXT("txt_vpa_%d"), FMath::Max(NMArena::VpwRowOf(Arena), 0))), CX, 25.f, CW, 13.f);
		}
	}
	// The banner: 1P or CPU on its plate, the short name once that slot has picked
	Put(Tex(TEXT("vp_banner")), 290.f, 29.f, 442.f, 42.f);
	static const float BannerX[2] = { 323.f, 407.f };
	const bool bCounter = GM->KindMode() == 1 || GM->GetMenuMode() == 3 || GM->IsTagKind() || GM->IsThreeWayKind();
	if (bCounter)
	{
		DrawRumblePanel(GM);
	}
	for (int32 I = 0; I < 2 && !bCounter; ++I)
	{
		const int32 Id = GM->GetSlotId(I);
		if (Id > 0 && I < GM->GetCurSlot())
		{
			PutPlain(Tex(FString::Printf(TEXT("txt_short_%d_%d"), Id, GM->GetSlotCostume(I))), BannerX[I], 35.5f, 60.f, 11.f, Srgb(0x18, 0x18, 0x18));
		}
		else
		{
			const int32 Ctrl = GM->GetSlotController(I);
			UTexture2D* T = Tex(Ctrl == 0 ? TEXT("vp_label_cpu") : Ctrl == 1 ? TEXT("vp_label_1p") : TEXT("vp_label_2p"));
			if (T)
			{
				const float W = T->GetSizeX() * 152.f / 128.f;
				Put(T, BannerX[I] - W * 0.5f, 29.5f, BannerX[I] + W * 0.5f, 41.5f);
			}
		}
	}
	if (GM->IsGroupList())
	{
		DrawVpwGroups(GM);
		return;
	}
	// The group header: the arrows breathing outward
	const int32 Slide = GM->GetSlide();
	const float HU = VpwListU + float(Slide);
	const float HOp = 1.f - FMath::Abs(Slide) / 96.f * 0.99f;
	const FLinearColor HC(1.f, 1.f, 1.f, HOp);
	const float VH = VpwHeaderV;
	Put(Tex(TEXT("vp_head")), VpwX(HU - 58.f), VpwY(VH - 7.f), VpwX(HU + 58.f), VpwY(VH + 7.f), HC);
	const float AL = Breathe(GM->GetUpdateCount()), AR = Breathe(GM->GetUpdateCount() - 8);
	Put(Tex(TEXT("vp_arrow_l")), VpwX(HU - 65.f - AL), VpwY(VH - 7.f), VpwX(HU - 58.f - AL), VpwY(VH + 7.f), HC);
	Put(Tex(TEXT("vp_arrow_r")), VpwX(HU + 58.f + AR), VpwY(VH - 7.f), VpwX(HU + 65.f + AR), VpwY(VH + 7.f), HC);
	if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_vp_group_%d"), GM->GetPage())))
	{
		const float W = FMath::Min(float(T->GetSizeX()), 192.f) * 104.f / 192.f;
		Put(T, VpwX(HU - W * 0.5f), VpwY(VH - 7.f), VpwX(HU + W * 0.5f), VpwY(VH + 8.f), HC);
	}
	DrawVpwList(GM, GM->GetPage(), float(Slide), HOp, true);
	// The costume panel: its colour by Type, and the text over it
	const int32 A = GM->GetPanelAlpha();
	const int32 Id = GM->FocusedId();
	if (A > 0 && Id != 0)
	{
		const FLinearColor C(1.f, 1.f, 1.f, A / 255.f);
		Put(Tex(FString::Printf(TEXT("vp_panel_%d"), GM->GetCostume() & 3)), 242.f, 155.f, 434.f, 205.f, C);
		PutPlain(Tex(FString::Printf(TEXT("txt_short_%d_%d"), Id, GM->GetCostume())), 338.f, 167.f, 180.f, 14.f, C);
		PutPlain(Tex(FString::Printf(TEXT("txt_vp_stats_%d"), Id)), 338.f, 181.f, 180.f, 14.f, C);
		PutPlain(Tex(FString::Printf(TEXT("txt_vp_class_%d"), Id)), 338.f, 195.f, 186.f, 14.f, C);
	}
	if (UTexture2D* T = Tex(TEXT("txt_vp_prompt")))
	{
		const float W = FMath::Min(float(T->GetSizeX()), 153.f), H = FMath::Min(float(T->GetSizeY()), 15.f);
		Put(T, 438.f - W, 215.f - H * 0.5f, 438.f, 215.f + H * 0.5f);
	}
}

void UNMFrontEndWidget::DrawSelect(const ANMFrontEndGameMode* GM)
{
	if (GM->IsVpwLayout())
	{
		DrawSelectVpw(GM);
		return;
	}
	if (GM->IsRevengeLayout())
	{
		DrawSelectRevenge(GM);
		return;
	}
	if (GM->IsWm2kLayout())
	{
		DrawSelectWm2k(GM);
		return;
	}
	// func_80114798: the title and its pulsing glow
	Put(File(0x45A0), 10, 15, 260, 65, Srgb(255 - 0x27, 255, 255 - 0x55));
	Put(File(0x45A1), 10, 15, 260, 65, Srgb(0xD0, 0xA3, 0x20, FMath::Clamp((GM->GetPulse() * 2 + 128) / 255.f, 0.f, 1.f)));
	if (GM->KindMode() == 1 || GM->GetMenuMode() == 3 || GM->IsTagKind())
	{
		DrawRumblePanel(GM);
	}
	else
	{
		DrawRightPanel(GM);
	}
	// the pages slide in the item space
	const int32 Slide = GM->GetSlide();
	if (Slide != 0)
	{
		const float T = FMath::Abs(Slide) / 96.f;
		DrawPage(GM, GM->GetOldPage(), float(Slide > 0 ? Slide - 96 : Slide + 96), T, false);
	}
	DrawPage(GM, GM->GetPage(), float(Slide), 1.f - FMath::Abs(Slide) / 96.f * 0.99f, true);
	// func_8011F60C: L, the page's name, R
	const float GY = -29.f;
	const auto Icon = [&](int32 FileId, float X0, float X1)
	{
		Put(File(FileId), ItemX(-66.f + X0), ItemY(GY - 9.f), ItemX(-66.f + X1), ItemY(GY + 9.f));
	};
	Icon(0x45AD, -63.f, -48.f);
	Icon(0x45AC, 45.f, 63.f);
	if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_group_%d"), GM->GetPage())))
	{
		const float W = FMath::Min(float(T->GetSizeX()) * 14.f / float(T->GetSizeY()), 80.f * 1.612f);
		const float CX = ItemX(-66.f);
		Put(T, CX - W * 0.5f, ItemY(GY - 7.f), CX + W * 0.5f, ItemY(GY + 7.f));
	}
	DrawNamePanel(GM);
	if (UTexture2D* T = Tex(TEXT("txt_random")))
	{
		const float W = T->GetSizeX(), H = T->GetSizeY();
		Put(T, 0x1B8 - W, 0xD0 - H * 0.5f, 0x1B8, 0xD0 + H * 0.5f);
	}
}

void UNMFrontEndWidget::DrawMatchup(const ANMFrontEndGameMode* GM)
{
	if (GM->IsWm2kCard())
	{
		DrawMatchupWm2k(GM);
		if (GM->ArePpvRowsUp())
		{
			DrawPpvMatchupRows(GM);
		}
		return;
	}
	if (GM->IsRevengeCard())
	{
		DrawMatchupRevenge(GM);
		if (GM->ArePpvRowsUp())
		{
			DrawPpvMatchupRows(GM);
		}
		return;
	}
	if (GM->IsVpwCard())
	{
		DrawMatchupVpw(GM);
		if (GM->ArePpvRowsUp())
		{
			DrawPpvMatchupRows(GM);
		}
		return;
	}
	const UNMMatchupLayout* Layout = UNMMatchupLayout::ForMenu(GM);
	const int32 Count = GM->KindMode() == 1 ? GM->StarterCount() : GM->NumSlots();
	Put(nullptr, 0, 160, 480, Layout->GetBandBottom(Count), FLinearColor(0.f, 0.f, 0.f, 0.5f), true);
	if (Layout->ShowsPlate(Count))
	{
		Put(File(0x4672), 40, 208, 440, 228);
		Put(File(0x4671), 34, 165, 110, 215);
	}
	// func_80115C28: the kind, or with a title at stake its name in the kind's place
	const int32 Title = GM->GetBelt();
	// a Royal Rumble's line is rasterised in the arena's font as the names are
	int32 KotrLogoX = -1;
	const FString Kind = GM->GetMenuMode() == 3 ? GM->KotrMatchupLine(KotrLogoX) : Title >= 0 ? FString::Printf(TEXT("txt_title_%d"), Title) : GM->KindMode() == 1 ? FString(TEXT("txt_royal_rumble_a0"))
		: GM->KindMode() == 5 ? FString(TEXT("txt_ladder_match")) : GM->IsCageKind() ? FString(TEXT("txt_cage_match")) : GM->IsTagKind() ? FString(TEXT("txt_tag_match"))
		: GM->IsTripleKind() ? FString(TEXT("txt_triple_threat"))
		: GM->IsHandicapKind() ? FString(TEXT("txt_handicap_match")) : FString(TEXT("txt_single_match"));
	if (UTexture2D* T = Tex(Kind))
	{
		// 15 high, 22 / bitmap height wide
		const float W = FMath::Min(float(T->GetSizeX()) * 22.f / float(T->GetSizeY()), float(0x158));
		Put(T, 240.f - W * 0.5f, 170.f - 7.5f, 240.f + W * 0.5f, 170.f + 7.5f);
		if (KotrLogoX >= 0)
		{
			// a title final's logo
			const float LW = 24.f * 1.5f, LH = 24.f;
			Put(File(0x458E), float(KotrLogoX) - LW * 0.5f, 170.f - LH * 0.5f, float(KotrLogoX) + LW * 0.5f, 170.f + LH * 0.5f);
		}
		if (Title >= 0 && GM->GetMenuMode() != 3)
		{
			// func_8011649C: the logo left of the text, whose width depends on the arena's font
			const UNMGameInstance* LogoGI = UNMGameInstance::Get(GM);
			const int32 Arena = LogoGI && LogoGI->LastArena >= 0 && LogoGI->LastArena <= 9 ? LogoGI->LastArena : 0;
			const float LW = 24.f * 1.5f, LH = 24.f;
			const float LX = float(FrontT().LogoX[FMath::Clamp(Title, 0, 6)][Arena]);
			Put(File(0x458E), LX - LW * 0.5f, 170.f - LH * 0.5f, LX + LW * 0.5f, 170.f + LH * 0.5f);
		}
	}
	if (GM->ArePpvRowsUp())
	{
		DrawPpvMatchupRows(GM);
	}
	if (GM->KindMode() == 1)
	{
		DrawMatchupRumble(GM);
		return;
	}
	if (GM->IsTagKind())
	{
		// func_80115E0C for a tag kind: the four full names, two a side, one "vs"
		for (int32 I = 0; I < 4; ++I)
		{
			if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_vsname_%d_%d"), GM->GetSlotId(I), GM->GetSlotCostume(I))))
			{
				const FNMMatchupName L = Layout->GetName(I, 4);
				const float W = FMath::Min(float(T->GetSizeX()) * (L.Height * 22.f / 15.f) / float(T->GetSizeY()), L.MaxWidth);
				const float X = L.bRightAlign ? L.X - W : L.X;
				Put(T, X, L.Y - L.Height * 0.5f, X + W, L.Y + L.Height * 0.5f);
			}
		}
		const float TW = 25.f * 1.5f, TH = 25.f;
		Put(File(0x4589), 240.f - TW * 0.5f, 195.f - TH * 0.5f, 240.f + TW * 0.5f, 195.f + TH * 0.5f);
		return;
	}
	if (GM->IsThreeWayKind())
	{
		// func_80115E0C for a triple threat or handicap
		for (int32 I = 0; I < 3; ++I)
		{
			const int32 S = GM->SelectSlotOfMatch(I);
			if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_vsname_%d_%d"), GM->GetSlotId(S), GM->GetSlotCostume(S))))
			{
				const FNMMatchupName L = Layout->GetName(I, Count);
				const float W = FMath::Min(float(T->GetSizeX()) * (L.Height * 22.f / 15.f) / float(T->GetSizeY()), L.MaxWidth);
				const float X = L.bCentre ? L.X - W * 0.5f : L.bRightAlign ? L.X - W : L.X;
				Put(T, X, L.Y - L.Height * 0.5f, X + W, L.Y + L.Height * 0.5f);
			}
		}
		if (GM->IsRefKind())
		{
			if (UTexture2D* T = Tex(TEXT("txt_guest_referee")))
			{
				const float W = float(T->GetSizeX()) * 22.f / float(T->GetSizeY());
				Put(T, 237.f - W, 184.f - 7.5f, 237.f, 184.f + 7.5f);
			}
			if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_vsname_%d_%d"), GM->GetSlotId(0), GM->GetSlotCostume(0))))
			{
				const float W = FMath::Min(float(T->GetSizeX()) * 22.f / float(T->GetSizeY()), 150.f);
				Put(T, 243.f, 184.f - 7.5f, 243.f + W, 184.f + 7.5f);
			}
		}
		const float VW3 = 25.f * 1.5f, VH3 = 25.f;
		const float VsY3 = 160.f + float(GM->IsRefKind() ? (GM->IsTripleKind() ? 0x39 : 0x30) : GM->IsTripleKind() ? 0x2B : 0x23);
		Put(File(0x4589), 240.f - VW3 * 0.5f, VsY3 - VH3 * 0.5f, 240.f + VW3 * 0.5f, VsY3 + VH3 * 0.5f);
		return;
	}
	const bool bRef = GM->IsRefKind();
	for (int32 I = 0; I < 2; ++I)
	{
		const int32 S = bRef ? I + 1 : I;
		if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_vsname_%d_%d"), GM->GetSlotId(S), GM->GetSlotCostume(S))))
		{
			// the names either side; the referee single's a line lower
			const FNMMatchupName L = Layout->GetName(I, Count);
			const float W = FMath::Min(float(T->GetSizeX()) * (L.Height * 22.f / 15.f) / float(T->GetSizeY()), L.MaxWidth);
			const float X = L.bRightAlign ? L.X - W : L.X;
			Put(T, X, L.Y - L.Height * 0.5f, X + W, L.Y + L.Height * 0.5f);
		}
	}
	if (bRef)
	{
		if (UTexture2D* T = Tex(TEXT("txt_guest_referee")))
		{
			const float W = float(T->GetSizeX()) * 22.f / float(T->GetSizeY());
			Put(T, 237.f - W, 184.f - 7.5f, 237.f, 184.f + 7.5f);
		}
		if (UTexture2D* T = Tex(FString::Printf(TEXT("txt_vsname_%d_%d"), GM->GetSlotId(0), GM->GetSlotCostume(0))))
		{
			const float W = FMath::Min(float(T->GetSizeX()) * 22.f / float(T->GetSizeY()), 150.f);
			Put(T, 243.f, 184.f - 7.5f, 243.f + W, 184.f + 7.5f);
		}
	}
	const float VW = 25.f * 1.5f, VH = 25.f;
	const float VsY = bRef ? 208.f : 195.f;
	Put(File(0x4589), 240.f - VW * 0.5f, VsY - VH * 0.5f, 240.f + VW * 0.5f, VsY + VH * 0.5f);
}

void UNMFrontEndWidget::DrawPost(const ANMFrontEndGameMode* GM)
{
	// the post-match screen's two items over the models: Quit and Rematch
	if (GM->IsAutoPostQuit())
	{
		return;
	}
	const bool bKotr = GM->GetMenuMode() == 3 || GM->GetMenuMode() == 8;
	{
		// the result banner along the bottom
		const int32 D = GM->GetPostDecision();
		const int32 Shift = GM->IsRefKind() ? 1 : 0;
		if (GM->IsThreeWayKind())
		{
			// a triple threat or handicap: slots 0 and 1 stacked on the left
			const auto IdOf = [GM](int32 M) { return M < GM->MatchWrestlers() || GM->IsRefKind() ? GM->GetSlotId(GM->SelectSlotOfMatch(M)) : 0; };
			const auto CostOf = [GM](int32 M) { return GM->GetSlotCostume(GM->SelectSlotOfMatch(M)) & 3; };
			const bool bTriple = GM->IsTripleKind();
			DrawResultBanner(200.f, GM->GetPostBannerAlpha(), IdOf(0), CostOf(0), IdOf(2), CostOf(2), GM->GetPostResultCode(), 0, 0, GM->GetPostMinutes(), GM->GetPostSeconds(),
				ANMFrontEndGameMode::ResultMethod(D, false), IdOf(1), CostOf(1), bTriple ? 0 : IdOf(3), bTriple ? 0 : CostOf(3), bTriple ? 1 : 3, bTriple);
		}
		else if (GM->IsTagKind() && GM->KindMode() != 1)
		{
			// a tag kind: slots 0 and 1 stacked on the left, 2 and 3 on the right
			DrawResultBanner(200.f, GM->GetPostBannerAlpha(), GM->GetSlotId(0), GM->GetSlotCostume(0) & 3, GM->GetSlotId(2), GM->GetSlotCostume(2) & 3, GM->GetPostTagResult(), 0, 0,
				GM->GetPostMinutes(), GM->GetPostSeconds(), ANMFrontEndGameMode::ResultMethod(D, false), GM->GetSlotId(1), GM->GetSlotCostume(1) & 3, GM->GetSlotId(3),
				GM->GetSlotCostume(3) & 3);
		}
		else
		{
			const int32 Result = (D & 1) ? 1 : (D & 2) ? 2 : 3;
			DrawResultBanner(200.f, GM->GetPostBannerAlpha(), GM->GetSlotId(Shift), GM->GetSlotCostume(Shift) & 3, GM->GetSlotId(Shift + 1), GM->GetSlotCostume(Shift + 1) & 3,
				Result, 0, 0, GM->GetPostMinutes(), GM->GetPostSeconds(), ANMFrontEndGameMode::ResultMethod(D, true));
		}
	}
	static const TCHAR* const Labels[2] = { TEXT("txt_quit"), TEXT("txt_rematch") };
	for (int32 I = 0; I < (bKotr ? 1 : 2); ++I)
	{
		if (UTexture2D* T = Tex(bKotr ? TEXT("txt_next") : Labels[I]))
		{
			const float Y = ItemY(float(28 + 28 * I));
			const float W = T->GetSizeX(), H = T->GetSizeY();
			const bool bFocus = GM->GetPostCursor() == I;
			if (bFocus)
			{
				// func_80122FBC: the focused item's capsule
				Put(File(0x4583), 240.f - 62.f, Y - 12.f, 240.f + 62.f, Y + 12.f, Srgb(0x91, 0xFF, 0x20, 0.75f));
			}
			Put(T, 240.f - W * 0.5f, Y - H * 0.5f, 240.f + W * 0.5f, Y + H * 0.5f, bFocus ? FLinearColor::White : Srgb(0x80, 0x80, 0x80));
		}
	}
}

void UNMFrontEndWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const ANMFrontEndGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMFrontEndGameMode>() : nullptr;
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
	AlphaScale = 1.f;
	KotrLineVerts.Reset();
	if (!LoadFont)
	{
		const UNMGameInstance* LoadGI = UNMGameInstance::Get(GM);
		if (LoadGI && !LoadGI->IsEverythingLoaded())
		{
			LoadFont = LoadObject<UTexture2D>(nullptr, NMPaths::NameFont, nullptr, LOAD_NoWarn);
		}
	}
	switch (GM->GetScreen())
	{
	case ENMFEScreen::Select: DrawSelect(GM); break;
	case ENMFEScreen::Matchup: DrawMatchup(GM); break;
	case ENMFEScreen::Title: DrawTitle(GM); break;
	case ENMFEScreen::Main: DrawMain(GM); break;
	case ENMFEScreen::Arena:
	case ENMFEScreen::Match:
	case ENMFEScreen::Player:
	case ENMFEScreen::Rules:
	case ENMFEScreen::Number:
	case ENMFEScreen::Belt: DrawTab(GM); break;
	case ENMFEScreen::Teams: DrawTeams(GM); break;
	case ENMFEScreen::Result: DrawResult(GM); break;
	case ENMFEScreen::Bracket: DrawBracket(GM); break;
	case ENMFEScreen::Card: DrawCard(GM); break;
	case ENMFEScreen::Keyboard: DrawKeyboard(GM); break;
	case ENMFEScreen::Options: DrawOptions(GM); break;
	case ENMFEScreen::StoryList: DrawStoryList(GM); break;
	case ENMFEScreen::Story: DrawStory(GM); break;
	default: DrawPost(GM); break;
	}
	const bool bStoryOverlay = GM->IsStoryOverlayUp() || GM->GetStoryBlack() != 0;
	if (bStoryOverlay)
	{
		DrawStoryOverlay(GM);
	}
	for (int32 I = Used; I < Pool.Num(); ++I)
	{
		Pool[I]->SetVisibility(ESlateVisibility::Hidden);
	}
	if (KotrLines)
	{
		// the bracket's lines, from the 480 x 240 framebuffer to the widget's space
		TArray<FVector2f> Points;
		TArray<FColor> Colors;
		{
			for (const FKotrVert& V : KotrLineVerts)
			{
				Points.Add(FVector2f(OffsetX + V.Pos.X * ScaleX, V.Pos.Y * ScaleY));
				Colors.Add(V.Color);
			}
		}
		KotrLines->SetQuads(MoveTemp(Points), MoveTemp(Colors));
	}
	// func_800DE14C: fade < 0 black, > 0 white
	const int32 F = bStoryOverlay ? 0 : GM->GetFade();
	FadeImage->SetVisibility(F != 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	if (F != 0)
	{
		const float C = F > 0 ? 1.f : 0.f;
		// func_80117A84: the black once; the white twice, so it covers 1 - (1 - v / 255)^2
		const float V = FMath::Abs(F) / 255.f;
		FadeImage->SetColorAndOpacity(FLinearColor(C, C, C, F > 0 ? 1.f - FMath::Square(1.f - V) : V));
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(FadeImage->Slot))
		{
			CanvasSlot->SetPosition(FVector2D::ZeroVector);
			CanvasSlot->SetSize(Size);
		}
	}
}

