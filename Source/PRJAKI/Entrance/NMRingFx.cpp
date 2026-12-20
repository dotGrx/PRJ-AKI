// No Mercy's ring effects' runner.

#include "Entrance/NMRingFx.h"

#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

FColor FNMRingFxRunner::SlotColours[32] = {};

UNMRingFxPresets* UNMRingFxPresets::Get()
{
	return LoadObject<UNMRingFxPresets>(nullptr, Path, nullptr, LOAD_NoWarn);
}

void FNMRingFxRunner::Load(const FNMRingFxList* InList, const TArray<FVector>* InEmitters, const FTransform& InPlace)
{
	Stop();
	List = InList;
	Emitters = InEmitters;
	Place = InPlace;
}

int32 FNMRingFxRunner::Fire(UWorld* World, int32 Set)
{
	if (Set < 0)
	{
		Stop();
		return 0;
	}
	if (!World || !List || !Emitters)
	{
		return 0;
	}
	int32 Fired = 0;
	for (const FNMRingFxRecord& R : List->Records)
	{
		if (R.Set != Set || !R.Type || !Emitters->IsValidIndex(R.Emitter))
		{
			continue;
		}
		FLive* L = Live.FindByPredicate([&R](const FLive& X) { return X.Record == &R; });
		if (!L)
		{
			L = &Live.AddDefaulted_GetRef();
			L->Record = &R;
		}
		if (UNiagaraComponent* Old = L->Fx.Get())
		{
			Old->DestroyComponent();
		}
		L->Counter = 0;
		const FVector P = (*Emitters)[R.Emitter];
		UNiagaraComponent* Fx = R.Type->System ? UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, R.Type->System, Place.TransformPosition(FVector(P.X, P.Z, P.Y)),
			Place.Rotator(), FVector::OneVector, true, false, ENCPoolMethod::None) : nullptr;
		if (Fx)
		{
			if (R.Type->bSlotColour)
			{
				const FColor C = R.Emitter >= 0 && R.Emitter < 32 ? SlotColours[R.Emitter] : FColor(0, 0, 0, 0);
				Fx->SetVariableLinearColor(TEXT("User.Colour"), FLinearColor(C.R / 255.f, C.G / 255.f, C.B / 255.f, C.A / 255.f));
			}
			Fx->Activate(true);
		}
		L->Fx = Fx;
		++Fired;
	}
	return Fired;
}

void FNMRingFxRunner::Stop()
{
	for (const FLive& L : Live)
	{
		if (UNiagaraComponent* Fx = L.Fx.Get())
		{
			Fx->DestroyComponent();
		}
	}
	Live.Reset();
}

int32 FNMRingFxRunner::Step(int32 Tint[3])
{
	int32 Sound = -1;
	for (int32 I = Live.Num() - 1; I >= 0; --I)
	{
		FLive& L = Live[I];
		const UNMRingFxType* Type = L.Record ? L.Record->Type.Get() : nullptr;
		if (!Type || (L.Counter < 0 && !L.Fx.IsValid()))
		{
			Live.RemoveAt(I);
			continue;
		}
		if (L.Counter < 0)
		{
			continue;
		}
		for (const FNMRingFxCue& Cue : Type->Cues)
		{
			if (Cue.Counter != L.Counter)
			{
				continue;
			}
			Tint[0] = FMath::Clamp(Tint[0] + Cue.Flash.X, 0, 255);   // func_8011E33C
			Tint[1] = FMath::Clamp(Tint[1] + Cue.Flash.Y, 0, 255);
			Tint[2] = FMath::Clamp(Tint[2] + Cue.Flash.Z, 0, 255);
			Sound = Cue.Sfx >= 0 ? Cue.Sfx : Sound;
		}
		if (++L.Counter >= Type->EndsAt)
		{
			L.Counter = -1;
		}
	}
	for (const FLive& L : Live)
	{
		if (UNiagaraComponent* Fx = L.Fx.Get())
		{
			Fx->SetVariableVec3(TEXT("User.SceneTint"), FVector(Tint[0], Tint[1], Tint[2]));
		}
	}
	return Sound;
}

int32 FNMRingFxRunner::RunningCount() const
{
	int32 N = 0;
	for (const FLive& L : Live)
	{
		N += L.Counter >= 0 ? 1 : 0;
	}
	return N;
}
