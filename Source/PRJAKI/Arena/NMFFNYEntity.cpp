#include "Arena/NMFFNYEntity.h"

#include "Wrestler/NMWrestler.h"
#include "Arena/NMCrowd.h"
#include "Core/NMTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

namespace
{
	constexpr float HotspotAlongMargin = 30.f;
	constexpr float HotspotBehind = 60.f;
	constexpr int32 ReplayMaxAge = 60;
	constexpr int32 EntityFaceId = 0x70;
	const FName StateBase(TEXT("base"));

	int32 StateOrder(const FName& S)
	{
		const FString N = S.ToString();
		if (N == TEXT("base")) return 0;
		if (N == TEXT("break")) return 1;
		return N.StartsWith(TEXT("break")) ? 1 + FCString::Atoi(*N.Mid(5)) : 100;
	}
}

UNMFFNYHotspotComponent::UNMFFNYHotspotComponent()
{
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	ShapeColor = FColor(255, 60, 60);
	SetHiddenInGame(true);
	InitBoxExtent(FVector(50.f, 60.f, 100.f));
}

void UNMFFNYHotspotComponent::GetWallWorld(FVector& A, FVector& B, FVector& N) const
{
	const FTransform& T = GetComponentTransform();
	const FVector E = GetUnscaledBoxExtent();
	A = T.TransformPosition(FVector(-E.X, -E.Y, 0.f));
	B = T.TransformPosition(FVector(-E.X, E.Y, 0.f));
	N = T.TransformVectorNoScale(FVector::ForwardVector);
}

const FNMFFNYPhase* UNMFFNYHotspotComponent::CurrentSticky() const
{
	return Sticky.IsValidIndex(StickyPhase) ? &Sticky[StickyPhase] : nullptr;
}

void ANMFFNYEntity::Build()
{
	PropType = 0x50;
	bIntact = true;
	LinkParts(TEXT("Mesh_"));
	PartList.Reset();
	for (UStaticMeshComponent* C : Parts)
	{
		FString Part, State;
		if (!C->GetName().Mid(5).Split(TEXT("__"), &Part, &State))
		{
			Part = C->GetName().Mid(5);
			State = TEXT("base");
		}
		FPart* P = PartList.FindByPredicate([&Part](const FPart& X) { return X.Name == FName(*Part); });
		if (!P)
		{
			P = &PartList.AddDefaulted_GetRef();
			P->Name = FName(*Part);
		}
		P->States.Add(FName(*State));
		P->Meshes.Add(C);
	}
	for (FPart& P : PartList)
	{
		// the stages in the game's order whatever the components' name order
		TArray<int32> Order;
		for (int32 I = 0; I < P.States.Num(); ++I) { Order.Add(I); }
		Order.Sort([&P](int32 A, int32 B) { return StateOrder(P.States[A]) < StateOrder(P.States[B]); });
		TArray<FName> S;
		TArray<TWeakObjectPtr<UStaticMeshComponent>> M;
		for (int32 I : Order) { S.Add(P.States[I]); M.Add(P.Meshes[I]); }
		P.States = MoveTemp(S);
		P.Meshes = MoveTemp(M);
	}
	Live.Init(0, PartList.Num());
	ShowStates(Live);
	// the prop casts from the ring's key lights
	for (UStaticMeshComponent* C : Parts)
	{
		C->SetCastShadow(true);
		C->bCastDynamicShadow = true;
		C->SetLightingChannels(true, true, true);
	}
	Hotspots.Reset();
	TInlineComponentArray<UNMFFNYHotspotComponent*> All(this);
	All.Sort([](const UNMFFNYHotspotComponent& A, const UNMFFNYHotspotComponent& B) { return A.GetName() < B.GetName(); });
	for (UNMFFNYHotspotComponent* H : All)
	{
		H->StickyPhase = H->StickyUse = 0;
		H->HotPhase = H->HotUse = 0;
		Hotspots.Add(H);
	}
	UseSerial = ShownSerial = 0;
	LastStageRef = -1;
	LastUseAge = 100000;
	UE_LOG(LogTemp, Log, TEXT("NMFFNY entity %s (%s): %d parts, %d interaction volumes at (%.0f, %.0f) yaw %.0f"), *GetName(), *GameKey, PartList.Num(), Hotspots.Num(),
		GetActorLocation().X, GetActorLocation().Y, GetActorRotation().Yaw);
}

void ANMFFNYEntity::GatherFaces(TArray<FNMFace>& Out) const
{
	GatherHullFaces(ENMHullRole::Walls, Out, true);
}

void ANMFFNYEntity::GetHullZ(float& OutLo, float& OutHi) const
{
	OutLo = 0.f;
	OutHi = 100.f;
	TInlineComponentArray<UNMHullBoxComponent*> Boxes(this);
	for (const UNMHullBoxComponent* H : Boxes)
	{
		if (H->Role == ENMHullRole::Walls)
		{
			H->GetWorldZ(OutLo, OutHi);
			OutLo -= NM::Frame().Origin.Z;
			OutHi -= NM::Frame().Origin.Z;
			return;
		}
	}
}

UNMFFNYHotspotComponent* ANMFFNYEntity::StickyHotspotAt(const FVector2D& P, const FVector2D& FaceN, FNMFace& OutFace, float MaxOut) const
{
	UNMFFNYHotspotComponent* Best = nullptr;
	float BestOut = TNumericLimits<float>::Max();
	for (int32 I = 0; I < Hotspots.Num(); ++I)
	{
		UNMFFNYHotspotComponent* H = Hotspots[I];
		if (!H || H->StickyMask() == 0)
		{
			continue;
		}
		FVector WA, WB, WN;
		H->GetWallWorld(WA, WB, WN);
		const FVector2D A(NM::DrawnToGame(WA)), B(NM::DrawnToGame(WB));
		const FVector2D N = (FVector2D(NM::DrawnToGame(WA + WN * 100.f)) - A).GetSafeNormal();
		const FVector2D AB = B - A;
		const float Len = FMath::Max(1.f, float(AB.Size()));
		const float Along = float(FVector2D::DotProduct(P - A, AB)) / Len;
		const float Out = float(FVector2D::DotProduct(P - A, N));
		const float Reach = MaxOut > 0.f ? MaxOut : 2.f * float(H->GetUnscaledBoxExtent().X);
		if (Along < -HotspotAlongMargin || Along > Len + HotspotAlongMargin || Out < -HotspotBehind || Out > Reach
			|| (!FaceN.IsNearlyZero() && FVector2D::DotProduct(N, FaceN) < 0.5f) || FMath::Abs(Out) >= BestOut)
		{
			continue;
		}
		Best = H;
		BestOut = FMath::Abs(Out);
		const FVector2D Mid = (A + B) * 0.5f;
		OutFace = FNMFace();
		OutFace.A = H->bLineUpOnCentre ? Mid : A;
		OutFace.B = H->bLineUpOnCentre ? Mid : B;
		OutFace.N = N;
		OutFace.Id = EntityFaceId + I;
		OutFace.Flags = NMFace::WhipInto | 1;
		OutFace.Axis = (FMath::Abs(N.X) > 0.05f ? (N.X < 0.f ? 0x100 : 0x200) : 0) | (FMath::Abs(N.Y) > 0.05f ? (N.Y < 0.f ? 0x400 : 0x800) : 0);
		OutFace.Owner = const_cast<ANMFFNYEntity*>(this);
	}
	return Best;
}

void ANMFFNYEntity::SetPartState(const FName& Part, const FName& State)
{
	const int32 P = PartList.IndexOfByPredicate([&Part](const FPart& X) { return X.Name == Part; });
	if (P == INDEX_NONE)
	{
		UE_LOG(LogTemp, Warning, TEXT("NMFFNY entity %s: no part %s"), *GetName(), *Part.ToString());
		return;
	}
	const int32 S = PartList[P].States.IndexOfByKey(State);
	Live[P] = S == INDEX_NONE ? 255 : uint8(S);
}

void ANMFFNYEntity::ShowStates(const TArray<uint8>& States)
{
	for (int32 P = 0; P < PartList.Num(); ++P)
	{
		const int32 Shown = States.IsValidIndex(P) ? States[P] : 0;
		for (int32 S = 0; S < PartList[P].Meshes.Num(); ++S)
		{
			if (UStaticMeshComponent* C = PartList[P].Meshes[S].Get())
			{
				C->SetHiddenInGame(S != Shown);
				C->SetVisibility(S == Shown);
			}
		}
	}
}

UNMFFNYHotspotComponent* ANMFFNYEntity::HotspotWallAlong(const FVector2D& P, const FVector2D& Dir, float Reach, FNMFace& OutFace, float& OutDist) const
{
	UNMFFNYHotspotComponent* Best = nullptr;
	OutDist = TNumericLimits<float>::Max();
	for (int32 I = 0; I < Hotspots.Num(); ++I)
	{
		UNMFFNYHotspotComponent* H = Hotspots[I];
		if (!H || H->HotspotMask() == 0)
		{
			continue;
		}
		FVector WA, WB, WN;
		H->GetWallWorld(WA, WB, WN);
		const FVector2D A(NM::DrawnToGame(WA)), B(NM::DrawnToGame(WB));
		const FVector2D N = (FVector2D(NM::DrawnToGame(WA + WN * 100.f)) - A).GetSafeNormal();
		const float Toward = float(FVector2D::DotProduct(Dir, N)), Out = float(FVector2D::DotProduct(P - A, N));
		if (Toward > -0.05f || Out <= 0.f)
		{
			continue;
		}
		const float T = Out / -Toward;
		const FVector2D AB = B - A;
		const float Len = FMath::Max(1.f, float(AB.Size()));
		const float Along = float(FVector2D::DotProduct(P + Dir * T - A, AB)) / Len;
		if (T > Reach || T >= OutDist || Along < -HotspotAlongMargin || Along > Len + HotspotAlongMargin)
		{
			continue;
		}
		Best = H;
		OutDist = T;
		OutFace = FNMFace();
		OutFace.A = A;
		OutFace.B = B;
		OutFace.N = N;
		OutFace.Id = EntityFaceId + I;
		OutFace.Flags = NMFace::WhipInto | 1;
		OutFace.Axis = (FMath::Abs(N.X) > 0.05f ? (N.X < 0.f ? 0x100 : 0x200) : 0) | (FMath::Abs(N.Y) > 0.05f ? (N.Y < 0.f ? 0x400 : 0x800) : 0);
		OutFace.Owner = const_cast<ANMFFNYEntity*>(this);
	}
	return Best;
}

void ANMFFNYEntity::Use(UNMFFNYHotspotComponent* H, bool bHotspot, const ANMWrestler* Victim)
{
	const int32 Index = Hotspots.IndexOfByKey(H);
	const FNMFFNYPhase* Phase = !H ? nullptr : bHotspot ? H->CurrentHotspot() : H->CurrentSticky();
	if (Index == INDEX_NONE || !Phase)
	{
		return;
	}
	int32& PhaseNow = bHotspot ? H->HotPhase : H->StickyPhase;
	int32& UseNow = bHotspot ? H->HotUse : H->StickyUse;
	const int32 StageIndex = Phase->Stages.Num() > 0 ? FMath::Min(UseNow, Phase->Stages.Num() - 1) : INDEX_NONE;
	const int32 PhaseIndex = PhaseNow;
	const int32 Record = Phase->GameRecord;
	const TCHAR* Column = bHotspot ? TEXT("hotspot attack") : TEXT("wall move");
	if (StageIndex != INDEX_NONE)
	{
		const FNMFFNYStage& S = Phase->Stages[StageIndex];
		for (const FNMFFNYPartState& PS : S.Parts)
		{
			SetPartState(PS.Part, PS.State);
		}
		ShowStates(Live);
		PlayStage(S, 1.f, true, 0, Victim);
		LastStageRef = (bHotspot ? 1 << 24 : 0) | (Index << 16) | (PhaseIndex << 8) | StageIndex;
		LastUseAge = 0;
		++UseSerial;
		ShownSerial = UseSerial;
		UE_LOG(LogTemp, Log, TEXT("NMFFNY entity %s: %s %s use %d of phase %d: attack %s, %d part(s) changed, %d effect(s), %s%s"), *GetName(), *H->GetName(), Column, UseNow + 1, PhaseIndex,
			*S.Attack.ToString(), S.Parts.Num(), S.Effects.Num(), S.bBreaks ? TEXT("break") : TEXT("hit"), S.NotPlayed.IsEmpty() ? TEXT("") : *(TEXT("; not played: ") + S.NotPlayed));
	}
	// once a record's uses are spent the next phase takes over
	auto Advance = [](const TArray<FNMFFNYPhase>& Col, int32& P, int32& U)
	{
		if (!Col.IsValidIndex(P))
		{
			return false;
		}
		++U;
		if (!Col[P].bUnlimited && U >= FMath::Max(1, Col[P].Stages.Num()))
		{
			++P;
			U = 0;
			return true;
		}
		return false;
	};
	const TArray<FNMFFNYPhase>& Other = bHotspot ? H->Sticky : H->Hotspot;
	int32& OtherPhase = bHotspot ? H->StickyPhase : H->HotPhase;
	int32& OtherUse = bHotspot ? H->StickyUse : H->HotUse;
	const bool bShared = Record >= 0 && Other.IsValidIndex(OtherPhase) && Other[OtherPhase].GameRecord == Record;
	const bool bSpent = Advance(bHotspot ? H->Hotspot : H->Sticky, PhaseNow, UseNow);
	if (bShared)
	{
		Advance(Other, OtherPhase, OtherUse);
	}
	if (bSpent)
	{
		UE_LOG(LogTemp, Log, TEXT("NMFFNY entity %s: %s is spent for its %ss%s: now wall moves 0x%X, hotspot attacks 0x%X"), *GetName(), *H->GetName(), Column,
			bShared ? TEXT(" (one record with the other column)") : TEXT(""), H->StickyMask(), H->HotspotMask());
	}
}

void ANMFFNYEntity::PlayStage(const FNMFFNYStage& S, float TimeScale, bool bSound, int32 AgeUpdates, const ANMWrestler* At)
{
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector Camera = Cam ? Cam->GetCameraLocation() : FVector(0.f, 0.f, 1000000.f);
	const FTransform& T = GetActorTransform();
	for (const FNMFFNYEffect& E : S.Effects)
	{
		UNiagaraComponent* Fx = E.System ? UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), E.System, T.TransformPosition(E.Location),
			T.TransformRotation(E.Rotation.Quaternion()).Rotator(), FVector::OneVector, true, false, ENCPoolMethod::None, true) : nullptr;
		if (Fx)
		{
			Fx->SetVariableVec3(TEXT("CameraPosition"), Camera);
			Fx->SetVariableFloat(TEXT("SizeScale"), 1.f);
			if (TimeScale > 0.f && TimeScale != 1.f)
			{
				Fx->SetCustomTimeDilation(TimeScale);
			}
			Fx->Activate(true);
			if (AgeUpdates > 0)
			{
				Fx->AdvanceSimulation(AgeUpdates, 1.f / NM::FrameRate);
			}
		}
	}
	if (bSound && S.Sound)
	{
		const FVector2D Where = At ? At->GetPelvisGround() : FVector2D(NM::DrawnToGame(GetActorLocation()));
		UGameplayStatics::PlaySound2D(this, S.Sound, UNMCrowd::DistanceVolume(GetWorld(), Where));
		UE_LOG(LogTemp, Log, TEXT("NMOBJSND entity %s %s"), *GetName(), *S.Sound->GetName());
	}
}

const FNMFFNYStage* ANMFFNYEntity::StageByRef(int32 Ref) const
{
	if (Ref < 0)
	{
		return nullptr;
	}
	const int32 H = (Ref >> 16) & 0xFF, P = (Ref >> 8) & 0xFF, S = Ref & 0xFF;
	if (!Hotspots.IsValidIndex(H) || !Hotspots[H])
	{
		return nullptr;
	}
	const TArray<FNMFFNYPhase>& Col = (Ref >> 24) & 1 ? Hotspots[H]->Hotspot : Hotspots[H]->Sticky;
	return (Col.IsValidIndex(P) && Col[P].Stages.IsValidIndex(S)) ? &Col[P].Stages[S] : nullptr;
}

void ANMFFNYEntity::CaptureReplay(FNMReplayEntity& Out) const
{
	Out.States = Live;
	Out.Serial = UseSerial;
	Out.StageRef = LastStageRef;
	Out.Age = LastUseAge;
}

void ANMFFNYEntity::ShowReplayStates(const FNMReplayEntity& In)
{
	ShowStates(In.States);
}

void ANMFFNYEntity::ShowReplay(const FNMReplayEntity& In, float TimeScale, bool bSound)
{
	ShowStates(In.States);
	if (In.Serial < ShownSerial)
	{
		ShownSerial = (In.Serial > 0 && In.Age <= ReplayMaxAge) ? In.Serial - 1 : In.Serial;
	}
	if (In.Serial > ShownSerial)
	{
		ShownSerial = In.Serial;
		if (const FNMFFNYStage* S = In.Age <= ReplayMaxAge ? StageByRef(In.StageRef) : nullptr)
		{
			PlayStage(*S, TimeScale, bSound && In.Age == 0, In.Age, nullptr);
			UE_LOG(LogTemp, Log, TEXT("NMREPLAY entity %s: attack %s again (%d update(s) old, time x %.2f)"), *GetName(), *S->Attack.ToString(), In.Age, TimeScale);
		}
	}
}

void ANMFFNYEntity::RestoreLive()
{
	ShowStates(Live);
	ShownSerial = UseSerial;
}

namespace
{
	TArray<ANMFFNYEntity*> EntitiesOf(UWorld* World)
	{
		TArray<ANMFFNYEntity*> Out;
		for (TActorIterator<ANMFFNYEntity> It(World); It; ++It)
		{
			Out.Add(*It);
		}
		Out.Sort([](const ANMFFNYEntity& A, const ANMFFNYEntity& B) { return A.GetName() < B.GetName(); });
		return Out;
	}

	FAutoConsoleCommandWithWorldAndArgs GFFNYUseCmd(TEXT("NMFFNYUse"),
		TEXT("NMFFNYUse [prop] [volume] [times] [hot]: dev. Plays the next use of a Fight for NY prop's interaction volume, as a wall move's damage frame would (its parts' next stage, particles, sound); hot: as a hotspot attack's. prop: its place in name order or a part of its name; no arguments lists the props and what each volume would play next."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const TArray<ANMFFNYEntity*> All = EntitiesOf(World);
			if (Args.Num() == 0)
			{
				for (int32 I = 0; I < All.Num(); ++I)
				{
					for (int32 H = 0; H < All[I]->NumHotspots(); ++H)
					{
						const UNMFFNYHotspotComponent* C = All[I]->GetHotspot(H);
						const FNMFFNYPhase* P = C->CurrentSticky();
						UE_LOG(LogTemp, Log, TEXT("NMFFNY dev: prop %d %s (%s) volume %d %s: hotspot attacks 0x%X; wall moves: %s"), I, *All[I]->GetName(), *All[I]->GameKey, H, *C->GetName(), C->HotspotMask(),
							P ? *FString::Printf(TEXT("phase %d use %d of %d, moves 0x%X, next attack %s"), C->StickyPhase, C->StickyUse + 1, P->Stages.Num(), P->WallMoves,
								P->Stages.Num() ? *P->Stages[FMath::Min(C->StickyUse, P->Stages.Num() - 1)].Attack.ToString() : TEXT("-")) : TEXT("spent: a plain wall"));
					}
				}
				return;
			}
			ANMFFNYEntity* E = nullptr;
			if (Args[0].IsNumeric())
			{
				E = All.IsValidIndex(FCString::Atoi(*Args[0])) ? All[FCString::Atoi(*Args[0])] : nullptr;
			}
			else
			{
				for (ANMFFNYEntity* X : All)
				{
					if (X->GetName().Contains(Args[0]) || X->GameKey.Contains(Args[0]))
					{
						E = X;
						break;
					}
				}
			}
			UNMFFNYHotspotComponent* H = E ? E->GetHotspot(Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0) : nullptr;
			if (!H)
			{
				UE_LOG(LogTemp, Warning, TEXT("NMFFNY dev: no such prop or volume (NMFFNYUse alone lists them)"));
				return;
			}
			const bool bHot = Args.Num() > 3 && Args[3].StartsWith(TEXT("hot"));
			for (int32 N = FMath::Max(1, Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 1); N > 0; --N)
			{
				if (!(bHot ? H->CurrentHotspot() : H->CurrentSticky()))
				{
					UE_LOG(LogTemp, Log, TEXT("NMFFNY dev: %s of %s is spent"), *H->GetName(), *E->GetName());
					break;
				}
				E->Use(H, bHot, nullptr);
			}
		}));

	FAutoConsoleCommandWithWorld GFFNYResetCmd(TEXT("NMFFNYReset"), TEXT("NMFFNYReset: dev. Every Fight for NY prop back to intact, every interaction volume unused."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			for (ANMFFNYEntity* E : EntitiesOf(World))
			{
				E->Build();
			}
		}));
}
