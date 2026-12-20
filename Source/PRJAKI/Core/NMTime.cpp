#include "Core/NMTime.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "NiagaraComponent.h"
#include "Arena/NMArena.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMTime, Log, All);

namespace
{
	FAutoConsoleCommandWithWorldAndArgs GTimeScaleCommand(
		TEXT("nm.TimeScale"),
		TEXT("nm.TimeScale <x>: the world's clock at x times real time (0 stops it, 1 releases this request). Docs/PRJAKI_Time.md"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UNMTimeSubsystem* Time = UNMTimeSubsystem::Get(World))
			{
				Time->SetConsoleScale(Args.Num() > 0 ? FCString::Atof(*Args[0]) : 1.f);
			}
		}));
}

UNMTimeSubsystem* UNMTimeSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<UNMTimeSubsystem>() : nullptr;
}

bool UNMTimeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld();
}

void UNMTimeSubsystem::Deinitialize()
{
	Requests.Reset();
	Apply();
	Super::Deinitialize();
}

int32 UNMTimeSubsystem::PushWorldScale(FName Reason, float Scale)
{
	FRequest& R = Requests.AddDefaulted_GetRef();
	R.Handle = NextHandle++;
	R.Reason = Reason;
	R.Scale = FMath::Max(Scale, 0.f);
	Apply();
	UE_LOG(LogNMTime, Log, TEXT("NMTIME world x %.3f (%s, request %d): the world's clock now x %.3f"), R.Scale, *Reason.ToString(), R.Handle, WorldScale);
	return R.Handle;
}

int32 UNMTimeSubsystem::PushActorScale(FName Reason, const TArray<AActor*>& Actors, float Scale)
{
	FRequest& R = Requests.AddDefaulted_GetRef();
	R.Handle = NextHandle++;
	R.Reason = Reason;
	R.Scale = FMath::Max(Scale, 0.f);
	for (AActor* A : Actors)
	{
		if (A)
		{
			R.Actors.Add(A);
		}
	}
	const int32 Count = R.Actors.Num(), Handle = R.Handle;
	const float Scaled = R.Scale;
	Apply();
	UE_LOG(LogNMTime, Log, TEXT("NMTIME %d actor(s) x %.3f (%s, request %d)"), Count, Scaled, *Reason.ToString(), Handle);
	return Handle;
}

void UNMTimeSubsystem::SetScale(int32 Handle, float Scale)
{
	for (FRequest& R : Requests)
	{
		if (R.Handle == Handle)
		{
			R.Scale = FMath::Max(Scale, 0.f);
			Apply();
			return;
		}
	}
}

void UNMTimeSubsystem::Release(int32& Handle)
{
	if (Handle == INDEX_NONE)
	{
		return;
	}
	const int32 Index = Requests.IndexOfByPredicate([Handle](const FRequest& R) { return R.Handle == Handle; });
	if (Index != INDEX_NONE)
	{
		const FName Reason = Requests[Index].Reason;
		const bool bWorld = Requests[Index].Actors.Num() == 0;
		Requests.RemoveAt(Index);
		Apply();
		UE_LOG(LogNMTime, Log, TEXT("NMTIME released %s (request %d)%s"), *Reason.ToString(), Handle,
			bWorld ? *FString::Printf(TEXT(": the world's clock now x %.3f"), WorldScale) : TEXT(""));
	}
	Handle = INDEX_NONE;
}

float UNMTimeSubsystem::GetRealDeltaSeconds() const
{
	const UWorld* World = GetWorld();
	return World ? FMath::Clamp(float(World->DeltaRealTimeSeconds), 0.f, 0.25f) : 0.f;
}

float UNMTimeSubsystem::RealDelta(const UObject* WorldContext, float Fallback)
{
	const UNMTimeSubsystem* Time = Get(WorldContext);
	return Time ? Time->GetRealDeltaSeconds() : Fallback;
}

void UNMTimeSubsystem::SetConsoleScale(float Scale)
{
	if (ConsoleHandle != INDEX_NONE)
	{
		Release(ConsoleHandle);
	}
	if (!FMath::IsNearlyEqual(Scale, 1.f))
	{
		ConsoleHandle = PushWorldScale(TEXT("console nm.TimeScale"), Scale);
	}
}

void UNMTimeSubsystem::Apply()
{
	float World = 1.f;
	TMap<TWeakObjectPtr<AActor>, float> PerActor;
	for (const FRequest& R : Requests)
	{
		if (R.Actors.Num() == 0)
		{
			World *= R.Scale;
			continue;
		}
		for (const TWeakObjectPtr<AActor>& A : R.Actors)
		{
			if (A.IsValid())
			{
				PerActor.FindOrAdd(A, 1.f) *= R.Scale;
			}
		}
	}
	WorldScale = World;
	if (UWorld* W = GetWorld())
	{
		if (ANMWorldSettings* Settings = Cast<ANMWorldSettings>(W->GetWorldSettings()))
		{
			Settings->SetNMTimeScale(WorldScale);
		}
		else if (AWorldSettings* Plain = W->GetWorldSettings())
		{
			// allowed down to 0
			Plain->MinGlobalTimeDilation = 0.f;
			Plain->SetTimeDilation(WorldScale);
		}
	}
	for (auto It = Bases.CreateIterator(); It; ++It)
	{
		if (!PerActor.Contains(It->Key))
		{
			if (AActor* A = It->Key.Get())
			{
				A->CustomTimeDilation = It->Value.Actor;
				for (const TPair<TWeakObjectPtr<UNiagaraComponent>, float>& Fx : It->Value.Fx)
				{
					if (UNiagaraComponent* C = Fx.Key.Get())
					{
						C->SetCustomTimeDilation(Fx.Value);
					}
				}
			}
			It.RemoveCurrent();
		}
	}
	for (const TPair<TWeakObjectPtr<AActor>, float>& P : PerActor)
	{
		ApplyActor(P.Key.Get(), P.Value);
	}
}

void UNMTimeSubsystem::ApplyActor(AActor* Actor, float Scale)
{
	if (!Actor)
	{
		return;
	}
	FActorBase* Base = Bases.Find(Actor);
	if (!Base)
	{
		Base = &Bases.Add(Actor);
		Base->Actor = Actor->CustomTimeDilation;
	}
	Actor->CustomTimeDilation = Base->Actor * Scale;
	// a Niagara component ticks on its own dilation, not its actor's
	TArray<UNiagaraComponent*> Fx;
	Actor->GetComponents<UNiagaraComponent>(Fx);
	for (UNiagaraComponent* C : Fx)
	{
		const float* Had = Base->Fx.Find(C);
		const float From = Had ? *Had : Base->Fx.Add(C, C->GetCustomTimeDilation());
		C->SetCustomTimeDilation(From * Scale);
	}
}
