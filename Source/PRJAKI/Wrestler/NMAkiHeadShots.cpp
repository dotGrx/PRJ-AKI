// Head shots of the assembled AKI bodies. In a hidden match:
//   NMAkiHeads spawn <NM | VPW2 | Revenge | WM2000> <Type 1..4, 0 all> [whole]
//   NMAkiHeads shoot <folder> [pixels] [width] [lift] [front]

#include "CoreMinimal.h"
#include "Animation/SkeletalMeshActor.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Core/NMData.h"
#include "Wrestler/NMAkiBodies.h"
#include "Wrestler/NMAkiLibrary.h"
#include "Wrestler/NMCharacterLight.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMAkiHeads, Log, All);

namespace
{
	struct FNMAkiHeadBody
	{
		FString Name;
		TWeakObjectPtr<ASkeletalMeshActor> Actor;
	};
	TArray<FNMAkiHeadBody> GHeadBodies;

	FString AkiHeadGameName(const UNMAkiLibrary* Lib)
	{
		return !Lib ? FString(TEXT("-")) : Lib->Tables.IsVPW2() ? FString(TEXT("VPW2")) : Lib->Tables.IsRevenge() ? FString(TEXT("Revenge"))
			: Lib->Tables.IsWm2k() ? FString(TEXT("WM2000")) : FString(TEXT("NM"));
	}

	ASkeletalMeshActor* AkiHeadSpawnBody(UWorld* World, USkeletalMesh* Mesh, const FVector& At)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASkeletalMeshActor* A = World->SpawnActor<ASkeletalMeshActor>(At, FRotator::ZeroRotator, P);
		if (A)
		{
			USkeletalMeshComponent* C = A->GetSkeletalMeshComponent();
			C->SetSkeletalMesh(Mesh);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetVisibility(true);
			C->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
		return A;
	}

	void AkiHeadSpawn(UWorld* World, const TArray<FString>& Args)
	{
		for (const FNMAkiHeadBody& B : GHeadBodies)
		{
			if (B.Actor.IsValid())
			{
				B.Actor->Destroy();
			}
		}
		GHeadBodies.Reset();
		const FString Game = Args.IsValidIndex(1) ? Args[1] : FString(TEXT("Revenge"));
		const int32 TypeArg = FMath::Clamp(Args.IsValidIndex(2) ? FCString::Atoi(*Args[2]) : 1, 0, 4);
		const bool bWhole = Args.Contains(TEXT("whole"));
		UNMRosterData* Roster = UNMRosterData::Get();
		UNMAkiBodies* Bodies = UNMAkiBodies::Get();
		if (!Roster || !Bodies)
		{
			UE_LOG(LogNMAkiHeads, Error, TEXT("NMAKIHEAD no roster or no body subsystem"));
			return;
		}
		const FVector At(0.f, 0.f, 0.f);
		for (const TSoftObjectPtr<UNMWrestlerData>& Soft : Roster->Wrestlers)
		for (int32 Type = TypeArg ? TypeArg - 1 : 0; Type < (TypeArg ? TypeArg : 4); ++Type)
		{
			UNMWrestlerData* W = Soft.LoadSynchronous();
			if (!W || !W->Attributes.Costumes.IsValidIndex(Type))
			{
				continue;
			}
			const FNMCostumeStats& C = W->Attributes.Costumes[Type];
			if (!C.Appearance.IsSet())
			{
				continue;
			}
			const UNMAkiLibrary* Lib = C.Appearance.Library.LoadSynchronous();
			if (AkiHeadGameName(Lib) != Game)
			{
				continue;
			}
			const TArray<uint8> Rec = Lib ? C.Appearance.ToRecord(*Lib) : TArray<uint8>();
			FString Hex;
			for (int32 I = 0; I < FMath::Min(Rec.Num(), 16); ++I)
			{
				Hex += FString::Printf(TEXT("%02x"), Rec[I]);
			}
			const FString Id = FString::Printf(TEXT("%s_t%d"), *W->CharacterId.ToString(), Type + 1);
			USkeletalMesh* Body = Bodies->Body(C.Appearance, true);
			UE_LOG(LogNMAkiHeads, Log, TEXT("NMAKIHEAD %s game %s type %d build %s record %s body %s"), *Id, *Game, Type + 1,
				C.BuildMethod == ENMBodyBuild::AkiModular ? TEXT("AkiModular") : TEXT("WholeMesh"), *Hex, Body ? *Body->GetName() : TEXT("NONE"));
			if (Body)
			{
				GHeadBodies.Add({Id, AkiHeadSpawnBody(World, Body, At)});
			}
			if (bWhole)
			{
				if (USkeletalMesh* Whole = W->Attributes.MeshForCostume(Type).LoadSynchronous())
				{
					UE_LOG(LogNMAkiHeads, Log, TEXT("NMAKIHEAD %s_whole mesh %s"), *Id, *Whole->GetPathName());
					GHeadBodies.Add({Id + TEXT("_whole"), AkiHeadSpawnBody(World, Whole, At)});
				}
			}
		}
		UE_LOG(LogNMAkiHeads, Log, TEXT("NMAKIHEAD spawned %d bodies (%s, Type %d%s)"), GHeadBodies.Num(), *Game, TypeArg, bWhole ? TEXT(", whole meshes too") : TEXT(""));
	}

	void AkiHeadShoot(UWorld* World, const TArray<FString>& Args)
	{
		const FString Dir = Args.IsValidIndex(1) ? Args[1] : FString(TEXT("C:/Temp/nmr_probe/aki_heads"));
		const int32 Px = Args.IsValidIndex(2) ? FCString::Atoi(*Args[2]) : 256;
		const float Width = Args.IsValidIndex(3) ? FCString::Atof(*Args[3]) : 48.f;
		const float Lift = Args.IsValidIndex(4) ? FCString::Atof(*Args[4]) : 8.f;
		const bool bFrontLight = Args.Contains(TEXT("front"));
		IFileManager::Get().MakeDirectory(*Dir, true);
		UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>();
		RT->RenderTargetFormat = RTF_RGBA16f;
		RT->ClearColor = FLinearColor(0.f, 0.f, 0.f, 1.f);
		RT->bAutoGenerateMips = false;
		RT->InitAutoFormat(Px, Px);
		RT->UpdateResourceImmediate(true);
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASceneCapture2D* Cam = World->SpawnActor<ASceneCapture2D>(FVector::ZeroVector, FRotator::ZeroRotator, P);
		USceneCaptureComponent2D* Cap = Cam->GetCaptureComponent2D();
		Cap->ProjectionType = ECameraProjectionMode::Orthographic;
		Cap->OrthoWidth = Width;
		Cap->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;
		Cap->TextureTarget = RT;
		Cap->bCaptureEveryFrame = false;
		Cap->bCaptureOnMovement = false;
		Cap->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		Cap->PostProcessSettings.bOverride_AutoExposureMethod = true;
		Cap->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
		Cap->PostProcessSettings.bOverride_AutoExposureBias = true;
		Cap->PostProcessSettings.AutoExposureBias = 0.f;
		Cap->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		Cap->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
		Cap->ShowFlags.SetFog(false);
		Cap->ShowFlags.SetAtmosphere(false);
		int32 Written = 0;
		for (const FNMAkiHeadBody& B : GHeadBodies)
		{
			ASkeletalMeshActor* A = B.Actor.Get();
			if (!A)
			{
				continue;
			}
			USkeletalMeshComponent* SK = A->GetSkeletalMeshComponent();
			SK->RefreshBoneTransforms();
			const FVector Head = SK->GetBoneLocation(TEXT("head")) + FVector(0.f, 0.f, Lift);
			Cap->ShowOnlyActors.Reset();
			Cap->ShowOnlyActors.Add(A);
			for (int32 V = 0; V < 4; ++V)
			{
				const float Yaw = 90.f * V;
				const FVector Dir3 = FRotator(0.f, Yaw, 0.f).Vector();
				Cam->SetActorLocationAndRotation(Head - Dir3 * 300.f, FRotator(0.f, Yaw, 0.f));
				if (bFrontLight)
				{
					NMCharacterLight::Set(World, Head - Dir3 * 300.f + FVector(0.f, 0.f, 100.f), NMCharacterLight::MatchAmbient);
				}
				Cap->CaptureScene();
				TArray<FFloat16Color> Raw;
				FTextureRenderTargetResource* R = RT->GameThread_GetRenderTargetResource();
				if (!R || !R->ReadFloat16Pixels(Raw) || Raw.Num() != Px * Px)
				{
					continue;
				}
				TArray<FColor> Out;
				Out.SetNumUninitialized(Raw.Num());
				for (int32 I = 0; I < Raw.Num(); ++I)
				{
					const FLinearColor L(Raw[I].R.GetFloat(), Raw[I].G.GetFloat(), Raw[I].B.GetFloat(), FMath::Clamp(Raw[I].A.GetFloat(), 0.f, 1.f));
					Out[I] = L.ToFColor(true);
					Out[I].A = uint8(FMath::RoundToInt(L.A * 255.f));
				}
				const FString File = FString::Printf(TEXT("%s/%s_v%d.png"), *Dir, *B.Name, V);
				if (FImageUtils::SaveImageByExtension(*File, FImageView(Out.GetData(), Px, Px)))
				{
					++Written;
				}
			}
		}
		Cam->Destroy();
		NMCharacterLight::Reset(World);
		UE_LOG(LogNMAkiHeads, Log, TEXT("NMAKIHEAD shot %d images of %d bodies into %s"), Written, GHeadBodies.Num(), *Dir);
	}

	FAutoConsoleCommandWithWorldAndArgs GNMAkiHeadsCmd(TEXT("NMAkiHeads"),
		TEXT("Probe: NMAkiHeads spawn <NM|VPW2|Revenge|WM2000> <Type 1..4> [whole] | shoot <folder> [pixels] [width] [lift]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.Num() == 0)
			{
				return;
			}
			if (Args[0] == TEXT("spawn"))
			{
				AkiHeadSpawn(World, Args);
			}
			else if (Args[0] == TEXT("shoot"))
			{
				AkiHeadShoot(World, Args);
			}
		}));
}
