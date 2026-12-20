// WCW/nWo Revenge's menu stage: the arena's entrance set drawn live behind its menus, with the entrance's effects. Docs/PRJAKI_Revenge.md

#include "FrontEnd/NMFrontEnd.h"

#include "Arena/NMArena.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Core/NMPaths.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMFERvStage, Log, All);

namespace
{
	// Revenge's (x, y, z) stands in the port at (x, 942 + z, y + 192)
	constexpr float RvPortY = 942.f, RvPortZ = 192.f;

	FVector RvDirToPort(const FVector& V)
	{
		return FVector(V.X, V.Z, V.Y);
	}

	FVector RvToPort(const FVector& P)
	{
		return FVector(P.X, RvPortY + P.Z, P.Y + RvPortZ);
	}

	/** libultra's guPositionF (row vectors, degrees): turns about x (R), y (P), z (H), a uniform scale, then the place. */
	FMatrix GuPosition(float R, float P, float H, float S, const FVector& T)
	{
		const float r = FMath::DegreesToRadians(R), p = FMath::DegreesToRadians(P), h = FMath::DegreesToRadians(H);
		const float sr = FMath::Sin(r), cr = FMath::Cos(r), sp = FMath::Sin(p), cp = FMath::Cos(p), sh = FMath::Sin(h), ch = FMath::Cos(h);
		FMatrix M = FMatrix::Identity;
		M.M[0][0] = cp * ch * S;                    M.M[0][1] = cp * sh * S;                    M.M[0][2] = -sp * S;
		M.M[1][0] = (sr * sp * ch - cr * sh) * S;   M.M[1][1] = (sr * sp * sh + cr * ch) * S;   M.M[1][2] = sr * cp * S;
		M.M[2][0] = (cr * sp * ch + sr * sh) * S;   M.M[2][1] = (cr * sp * sh - sr * ch) * S;   M.M[2][2] = cr * cp * S;
		M.M[3][0] = T.X;                            M.M[3][1] = T.Y;                            M.M[3][2] = T.Z;
		return M;
	}

	/** The menus' stage root. A point of the set p goes to p x this. */
	FMatrix MenuSetRoot()
	{
		return GuPosition(0.f, -34.f, 0.f, 1.f, FVector(-868.f, -565.f, 3081.f)) * GuPosition(1.f, 0.f, 0.f, 0.3f, FVector::ZeroVector);
	}

	FString VenueOfRow(int32 Row)
	{
		static const TCHAR* const Maps[NMArena::RevengeRows] = { NMPaths::NitroMap, NMPaths::SouledOutMap, NMPaths::SuperBrawlMap, NMPaths::BashAtTheBeachMap,
			NMPaths::HalloweenHavocMap, NMPaths::StarrcadeMap };
		return FPaths::GetBaseFilename(Maps[FMath::Clamp(Row, 0, NMArena::RevengeRows - 1)]).RightChop(3);
	}
}

FVector ANMFrontEndGameMode::RevengeToPort(const FVector& P)
{
	return RvToPort(P);
}

void ANMFrontEndGameMode::SetupRevengeStages()
{
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	const FMatrix Root = MenuSetRoot();
	// a set mesh's axes are the set's (x, z, y)
	const auto SetToPort = [&Root](const FVector& U)
	{
		const FVector S(U.X, U.Z, U.Y);
		return RvToPort(Root.TransformPosition(S));
	};
	const FVector O = SetToPort(FVector::ZeroVector);
	FMatrix Place = FMatrix::Identity;
	Place.SetAxis(0, SetToPort(FVector(1.f, 0.f, 0.f)) - O);
	Place.SetAxis(1, SetToPort(FVector(0.f, 1.f, 0.f)) - O);
	Place.SetAxis(2, SetToPort(FVector(0.f, 0.f, 1.f)) - O);
	Place.SetOrigin(O);
	const FTransform SetPlace(Place);
	int32 Parts = 0;
	for (int32 Row = 0; Row < NMArena::RevengeRows; ++Row)
	{
		const FString Venue = VenueOfRow(Row);
		UNMRevengeStageData* Copy = nullptr;
		if (const UNMRevengeStageData* Src = LoadObject<UNMRevengeStageData>(nullptr, *FString::Printf(TEXT("%s/DA_RV_Stage_%s.DA_RV_Stage_%s"), NMPaths::RevengeStageFx, *Venue, *Venue)))
		{
			Copy = DuplicateObject<UNMRevengeStageData>(Src, this);
			Copy->RowX = FVector(Root.M[0][0], Root.M[0][1], Root.M[0][2]);
			Copy->RowY = FVector(Root.M[1][0], Root.M[1][1], Root.M[1][2]);
			Copy->RowZ = FVector(Root.M[2][0], Root.M[2][1], Root.M[2][2]);
			Copy->Offset = FVector(Root.M[3][0], Root.M[3][1], Root.M[3][2]);
			for (FNMRevengeStageLight& L : Copy->Lights)
			{
				L.ScriptMoves.Reset();
			}
		}
		else
		{
			UE_LOG(LogNMFERvStage, Error, TEXT("NMFE RV no DA_RV_Stage_%s in %s (Scripts/prjaki_revenge_stage_fx.py)"), *Venue, NMPaths::RevengeStageFx);
		}
		RvStageData.Add(Copy);
		TArray<FAssetData> Assets;
		Registry.GetAssetsByPath(FName(*FString::Printf(TEXT("%s/%s"), NMPaths::RevengeEntrances, *Venue)), Assets, true);
		int32 N = 0;
		for (const FAssetData& A : Assets)
		{
			// (objects no placement record draws are not drawn by Revenge's menus)
			if (A.AssetClassPath != UStaticMesh::StaticClass()->GetClassPathName() || A.AssetName.ToString().StartsWith(TEXT("NotPlaced")))
			{
				continue;
			}
			UStaticMesh* Mesh = Cast<UStaticMesh>(A.GetAsset());
			if (!Mesh)
			{
				continue;
			}
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Stage);
			C->SetStaticMesh(Mesh);
			C->SetUsingAbsoluteLocation(true);
			C->SetUsingAbsoluteRotation(true);
			C->SetUsingAbsoluteScale(true);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetVisibility(false);
			C->RegisterComponent();
			C->SetWorldTransform(SetPlace);
			RvSetParts.Add(C);
			RvSetRow.Add(Row);
			++N;
		}
		UE_CLOG(N == 0, LogNMFERvStage, Error, TEXT("NMFE RV no set meshes in %s/%s (PRJAKI_ONLY=revengestages)"), NMPaths::RevengeEntrances, *Venue);
		Parts += N;
	}
	UE_LOG(LogNMFERvStage, Log, TEXT("NMFE RV menu stages: %d set parts, set root at (%.1f %.1f %.1f) scale %.3f"), Parts, O.X, O.Y, O.Z, SetPlace.GetScale3D().X);
}

void ANMFrontEndGameMode::ShowRevengeStage(int32 Row)
{
	// -NMFENoRvStage: no set behind the Revenge screens (black)
	static const bool bNoStage = FParse::Param(FCommandLine::Get(), TEXT("NMFENoRvStage"));
	Row = bNoStage ? -1 : Row;
	if (Row == RvStageShown)
	{
		return;
	}
	RvStageShown = Row;
	for (int32 I = 0; I < RvSetParts.Num(); ++I)
	{
		RvSetParts[I]->SetVisibility(RvSetRow[I] == Row);
	}
	UNMRevengeStageData* D = RvStageData.IsValidIndex(Row) ? RvStageData[Row].Get() : nullptr;
	if (D)
	{
		RvFx.Load(D);
		RvFxClock = 0.0;
		RvScreenCounter = 0;
		RvQuads.Reset();
		RvPrevQuads.Reset();
	}
	else
	{
		RvQuads.Reset();
		RvPrevQuads.Reset();
		RvCaptures = 0;
	}
	if (D && D->Screens.Num() > 0 && !RvCapture && Camera)
	{
		for (int32 I = 0; I < 3; ++I)
		{
			RvLive.Add(UKismetRenderingLibrary::CreateRenderTarget2D(this, 480, 240, RTF_RGBA8));
		}
		RvCapture = NewObject<USceneCaptureComponent2D>(Stage);
		RvCapture->bCaptureEveryFrame = false;
		RvCapture->bCaptureOnMovement = false;
		RvCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		RvCapture->FOVAngle = FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(33.f * 0.5f)) * (4.f / 3.f)));
		RvCapture->SetUsingAbsoluteLocation(true);
		RvCapture->SetUsingAbsoluteRotation(true);
		RvCapture->RegisterComponent();
	}
	if (D)
	{
		// the new stage's first update now, so its lights and smoke stand with its set from the first frame (else it flickers on
		// changing arenas)
		++RvFxSteps;
		StepRevengeStage();
		RvPrevQuads.Reset();
	}
	UE_LOG(LogNMFERvStage, Log, TEXT("NMFE RV menu stage %d (%s)"), Row, Row >= 0 ? *VenueOfRow(Row) : TEXT("none"));
}

void ANMFrontEndGameMode::StepRevengeStage()
{
	if (RvStageShown < 0 || !RvFx.IsLoaded())
	{
		return;
	}
	int32 Sound = -1;
	Swap(RvPrevQuads, RvQuads);
	RvFx.Step(RvQuads, Sound);
	const UNMRevengeStageData* D = RvFx.GetData();
	if (RvCapture && RvLive.Num() == 3 && Camera && D && D->Screens.Num() > 0)
	{
		// Revenge's frame buffers always hold its last frames, so a new stage's live panels show at once: the three captures are taken now
		const int32 Shots = RvCaptures < 3 || RvFxSteps - RvCaptureStep > 1 ? 3 : 1;
		RvCaptureStep = RvFxSteps;
		RvCapture->SetWorldLocationAndRotation(Camera->GetComponentLocation(), Camera->GetComponentQuat());
		for (int32 S = 0; S < Shots; ++S, ++RvCaptures)
		{
			RvCapture->TextureTarget = RvLive[RvCaptures % 3];
			RvCapture->CaptureScene();
			if (Widget)
			{
				UCanvas* Canvas = nullptr;
				FVector2D Size;
				FDrawToRenderTargetContext Context;
				UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, RvCapture->TextureTarget, Canvas, Size, Context);
				Widget->DrawLiveFrame(Canvas, Size);
				UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, Context);
			}
		}
	}
	++RvScreenCounter;
}

void ANMFrontEndGameMode::PresentRevengeStage()
{
	const UNMRevengeStageData* D = RvStageShown >= 0 ? RvFx.GetData() : nullptr;
	UNiagaraSystem* Sys = D ? D->Sprite.Get() : nullptr;
	const FVector Normal = RvDirToPort(FVector(0.f, 0.f, -1.f)), Up = RvDirToPort(FVector(0.f, 1.f, 0.f));
	static const TArray<FNMRevengeQuad> NoQuads;
	NMRevengeSprites::Present(Stage, Sys, D ? RvQuads : NoQuads, RvSprites, RvSpriteLooks, [](const FVector& P) { return RvToPort(P); }, 1.f, Normal, Up,
		&RvPrevQuads, float(RvFxClock * 20.0));
	int32 K = 0;
	if (D && D->Screens.Num() > 0 && D->ScreenLook && Sys)
	{
		const int32 Cn = FMath::Max(0, RvScreenCounter - 1);
		UTextureRenderTarget2D* Live = RvLive.Num() == 3 && RvCaptures >= 3 ? RvLive[(RvCaptures - 3) % 3].Get() : nullptr;
		for (const FNMRevengeScreen& S : D->Screens)
		{
			for (int32 P = 0; P < S.Panels.Num(); ++P, ++K)
			{
				const FNMRevengeScreenPanel& Pn = S.Panels[P];
				int32 Set = 0;
				bool bLive = false;
				switch (D->ScreenProgram)
				{
				case ENMRevengeScreenProgram::Strips: bLive = ((Cn - P) & 0x100) != 0; break;
				case ENMRevengeScreenProgram::Quarters:
				{
					const int32 M = (Cn - 16 * P) & 0x180;
					bLive = M == 0x80 || M == 0x180;
					Set = M == 0x100 ? 1 : 0;
					break;
				}
				case ENMRevengeScreenProgram::Whole:
				case ENMRevengeScreenProgram::Quadrant: bLive = ((Cn + 64 * S.Delay) & 0x100) != 0; break;
				default: break;
				}
				UTexture* Picture = bLive ? static_cast<UTexture*>(Live) : Pn.Stills.IsValidIndex(Set) ? static_cast<UTexture*>(Pn.Stills[Set].Get()) : nullptr;
				const TArray<FVector>& Cs = bLive ? Pn.LiveCorners : Pn.Corners;
				while (RvScreenSprites.Num() <= K)
				{
					UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(D->ScreenLook, this);
					RvScreenSprites.Add(NMRevengeSprites::Make(Stage, Sys, Mat));
					RvScreenMats.Add(Mat);
				}
				UNiagaraComponent* C = RvScreenSprites[K];
				if (!Picture || Cs.Num() < 4)
				{
					C->SetVisibility(false);
					continue;
				}
				FVector W[4];
				for (int32 I = 0; I < 4; ++I)
				{
					W[I] = RvToPort(D->SetToScene(Cs[I]));
				}
				const FVector Across = W[1] - W[0], Down = W[2] - W[0];
				UMaterialInstanceDynamic* M = RvScreenMats[K];
				M->SetTextureParameterValue(TEXT("Picture"), Picture);
				const FVector4 R = bLive ? Pn.LiveRect : FVector4(0.f, 0.f, 1.f, 1.f);
				M->SetVectorParameterValue(TEXT("Part"), FLinearColor(R.X, R.Y, R.Z, R.W));
				C->SetWorldLocation((W[0] + W[1] + W[2] + W[3]) * 0.25f);
				C->SetVariableVec2(TEXT("User.Size"), FVector2D(Across.Size(), Down.Size()));
				C->SetVariableFloat(TEXT("User.Roll"), 0.f);
				C->SetVariableFloat(TEXT("User.Frame"), 0.f);
				C->SetVariableLinearColor(TEXT("User.Env"), FLinearColor::White);
				C->SetVariableLinearColor(TEXT("User.Prim"), FLinearColor::White);
				C->SetVariableVec3(TEXT("User.Normal"), FVector::CrossProduct(Across, Down).GetSafeNormal());
				C->SetVariableVec3(TEXT("User.Up"), (-Down).GetSafeNormal());
				C->SetVisibility(true);
			}
		}
	}
	for (int32 I = K; I < RvScreenSprites.Num(); ++I)
	{
		RvScreenSprites[I]->SetVisibility(false);
	}
}
