// WCW/nWo Revenge's entrance stage effects (overlay A's rules).

#include "Entrance/NMRevengeStage.h"
#include "Entrance/NMStageFxData.h"

#include "Components/SceneComponent.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

UNiagaraComponent* NMRevengeSprites::Make(UObject* Outer, UNiagaraSystem* Sys, UMaterialInterface* Look)
{
	UNiagaraComponent* C = NewObject<UNiagaraComponent>(Outer);
	C->SetAsset(Sys);
	C->SetAutoActivate(false);
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetTickBehavior(ENiagaraTickBehavior::ForceTickLast);   // after the code that places it
	C->RegisterComponent();
	if (Look)
	{
		C->SetVariableMaterial(TEXT("User.Look"), Look);
	}
	C->Activate(true);
	return C;
}

void NMRevengeSprites::Present(UObject* Outer, UNiagaraSystem* Sys, const TArray<FNMRevengeQuad>& Quads, TArray<TObjectPtr<UNiagaraComponent>>& Pool,
	TArray<TWeakObjectPtr<UMaterialInterface>>& Looks, TFunctionRef<FVector(const FVector&)> ToWorld, float SizeScale, const FVector& Normal, const FVector& Up,
	const TArray<FNMRevengeQuad>* Prev, float Blend)
{
	Looks.SetNum(Pool.Num());
	TMap<int32, const FNMRevengeQuad*> Before;
	if (Prev && Blend < 1.f)
	{
		Before.Reserve(Prev->Num());
		for (const FNMRevengeQuad& P : *Prev)
		{
			if (P.Key >= 0)
			{
				Before.Add(P.Key, &P);
			}
		}
	}
	const float B = FMath::Clamp(Blend, 0.f, 1.f);
	// -NMRvSpriteLog
	static const bool bLog = FParse::Param(FCommandLine::Get(), TEXT("NMRvSpriteLog"));
	bool bLogged = !bLog;
	TArray<UMaterialInterface*, TInlineAllocator<16>> Order;
	TArray<int32, TInlineAllocator<16>> Cursor;
	TBitArray<> Used(false, Pool.Num());
	const int32 Count = Sys ? Quads.Num() : 0;
	for (int32 QI = 0; QI < Count; ++QI)
	{
		FNMRevengeQuad Q = Quads[QI];
		if (!Q.Look)
		{
			continue;
		}
		if (const FNMRevengeQuad* const* Was = Q.Key >= 0 ? Before.Find(Q.Key) : nullptr)
		{
			const FNMRevengeQuad& P = **Was;
			if (P.Look == Q.Look)
			{
				Q.Centre = FMath::Lerp(P.Centre, Q.Centre, B);
				Q.Size = FMath::Lerp(P.Size, Q.Size, B);
				Q.Roll = P.Roll + FMath::FindDeltaAngleDegrees(P.Roll, Q.Roll) * B;
				Q.Env = FMath::Lerp(P.Env, Q.Env, B);
				Q.Prim = FMath::Lerp(P.Prim, Q.Prim, B);
				Q.Alpha = FMath::Lerp(P.Alpha, Q.Alpha, B);
			}
		}
		if (!bLogged && Q.Key >= 0x100000)
		{
			bLogged = true;
			UE_LOG(LogTemp, Log, TEXT("NMRVSPR key %X blend %.3f centre %.2f %.2f %.2f size %.2f roll %.2f alpha %.3f"), Q.Key, B, Q.Centre.X, Q.Centre.Y, Q.Centre.Z,
				Q.Size.X, Q.Roll, Q.Alpha);
		}
		const int32 Rank = Order.AddUnique(Q.Look);
		if (Rank == Cursor.Num())
		{
			Cursor.Add(0);
		}
		int32 Found = INDEX_NONE;
		for (int32& I = Cursor[Rank]; I < Pool.Num(); ++I)
		{
			if (Looks[I] == Q.Look && Pool[I])
			{
				Found = I++;
				break;
			}
		}
		if (Found == INDEX_NONE)
		{
			Found = Pool.Add(Make(Outer, Sys, Q.Look));
			Looks.Add(Q.Look);
			Used.Add(false);
			Cursor[Rank] = Pool.Num();
		}
		Used[Found] = true;
		UNiagaraComponent* C = Pool[Found];
		if (C->TranslucencySortPriority != 1 + Rank)
		{
			C->SetTranslucentSortPriority(1 + Rank);
		}
		C->SetWorldLocation(ToWorld(Q.Centre));
		C->SetVariableVec2(TEXT("User.Size"), Q.Size * SizeScale);
		C->SetVariableFloat(TEXT("User.Roll"), Q.Roll);
		C->SetVariableFloat(TEXT("User.Frame"), Q.Frame);
		C->SetVariableLinearColor(TEXT("User.Env"), FLinearColor(Q.Env.R, Q.Env.G, Q.Env.B, Q.Alpha));
		C->SetVariableLinearColor(TEXT("User.Prim"), Q.Prim);
		C->SetVariableVec3(TEXT("User.Normal"), Q.Normal.IsZero() ? Normal : Q.Normal);
		C->SetVariableVec3(TEXT("User.Up"), Q.Up.IsZero() ? Up : Q.Up);
		if (!C->IsVisible())
		{
			C->SetVisibility(true);
		}
	}
	for (int32 I = 0; I < Pool.Num(); ++I)
	{
		if (!Used[I] && Pool[I] && Pool[I]->IsVisible())
		{
			Pool[I]->SetVisibility(false);
		}
	}
}

ANMRevengeStage::ANMRevengeStage()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Origin"));
	Tags.Add(TEXT("NMEntranceOrigin"));
}

namespace
{
	struct FRvQuad { float X, Y, W, H; };
	FRvQuad Quad(const FNMStageQuad& Q) { return { float(Q.Centre.X), float(Q.Centre.Y), float(Q.Size.X), float(Q.Size.Y) }; }
	FRvQuad QuadAt(const TArray<FNMStageQuad>& L, int32 I) { return L.IsValidIndex(I) ? Quad(L[I]) : FRvQuad{ 0.f, 0.f, 0.f, 0.f }; }
	FIntVector LightColour(int32 I)
	{
		const TArray<FColor>& L = UNMRevengeStageFxData::Get().LightColours;
		return L.IsValidIndex(I) ? FIntVector(L[I].R, L[I].G, L[I].B) : FIntVector(0, 0, 0);
	}
	constexpr int32 BurstFrames = 28, FireballFrames = 28;

	FLinearColor Display(const FIntVector& C) { return FLinearColor(C.X / 255.f, C.Y / 255.f, C.Z / 255.f, 1.f); }

	// C's signed division toward zero
	int32 Div16(int32 V) { return V < 0 ? -((-V) / 16) : V / 16; }

	float S(int32 X) { return FMath::Sin(float(X & 0x3FF) * 2.f * PI / 512.f); }

	/** func_800940D8 */
	void Motion(const FNMRevengeLightMove& M, int32 N, float& Scale, float& Roll)
	{
		Scale = 1.f;
		Roll = 0.f;
		const int32 Low = M.Setting & 0xFF;
		switch (M.Motion)
		{
		case ENMRevengeLightMotion::Pulse:
			Scale = 1.f + 0.25f * S(N * 16);
			break;
		case ENMRevengeLightMotion::Blink:
			Scale = ((N + Low) & 0x2E) ? 0.5f : 1.5f;
			break;
		case ENMRevengeLightMotion::SlowBlink:
			Scale = ((N + Low) & 0x3E) ? 0.5f : 1.5f;
			break;
		case ENMRevengeLightMotion::Spin:
		{
			int32 A = FMath::TruncToInt(float(N & 0x7F) * 2.8125f);
			A = (Low & 0x80) ? -A : A;
			Roll = float(A);
			Scale = 1.f - 0.5f * FMath::Cos(FMath::DegreesToRadians(float(A)));
			break;
		}
		case ENMRevengeLightMotion::Sweep:
		{
			const int32 K = 1 << (Low & 0xF);
			int32 A = FMath::TruncToInt(180.f * float(K) * S((2 * N) / K));
			A = (Low & 0x80) ? -A : A;
			Roll = float(A);
			Scale = 1.f - 0.5f * FMath::Cos(FMath::DegreesToRadians(float(A)));
			break;
		}
		case ENMRevengeLightMotion::Chase:
			if (Low & 0x10)
			{
				Scale = ((N + (Low & 7) * 8) & 0x38) == 0 ? 1.f : 0.5f;
			}
			else
			{
				const int32 V = N + (Low & 0xF) * 8;
				Scale = (V & 0x78) == 0 || ((V + 8) & 0x78) == 0 ? 1.f : 0.5f;
			}
			break;
		case ENMRevengeLightMotion::Dim:
			Scale = 0.5f;
			break;
		case ENMRevengeLightMotion::Swing:
			Roll = 10.f * S((N + (Low & 0xF0)) * 4) + 45.f * float(Low & 0xF);
			break;
		default:
			break;
		}
	}

	bool IsPyro(ENMRevengeStageEffect E)
	{
		return E == ENMRevengeStageEffect::FireballPyro || E == ENMRevengeStageEffect::RocketPyro || E == ENMRevengeStageEffect::FlamePyro || E == ENMRevengeStageEffect::ColumnPyro;
	}

	/** func_80092B20 */
	int32 RoutineOf(int32 Style, ENMRevengeStageEffect E, int32& Period)
	{
		if (Style == 7)
		{
			Style = E == ENMRevengeStageEffect::FireballPyro ? 6 : E == ENMRevengeStageEffect::FlamePyro ? 2 : 4;
		}
		Period = Style == 4 ? 48 : Style == 6 ? 28 : 0;
		switch (Style)
		{
		case 1: return 1;
		case 2: return 2;
		case 3: case 4: return 3;
		case 5: case 6: return 5;
		case 8: return 8;
		default: return 0;
		}
	}
}

void FNMRevengeStageFx::Load(const UNMRevengeStageData* InData)
{
	Data = InData;
	const int32 N = Data ? Data->Lights.Num() : 0;
	Counter.Init(0, N);
	ColourIndex.SetNum(N);
	Rgb.SetNum(N);
	for (int32 I = 0; I < N; ++I)
	{
		ColourIndex[I] = FMath::RandRange(0, 6);
		Rgb[I] = LightColour(ColourIndex[I]);
	}
	Pool.Init(FPuff(), 48);
	Frame = 0;
	Spin = 0;
	Style = 0;
	Script = 0;
	Fl[0] = Fl[1] = Fl[2] = Fl[3] = 0;
	Ambient = 128;
	OverlayColour = FLinearColor::Transparent;
	for (int32 I = 0; I < 300; ++I)
	{
		StepPool(false, nullptr);
	}
}

void FNMRevengeStageFx::StartPart(int32 InScript)
{
	Script = FMath::Clamp(InScript, 0, 4);
	Style = 0;
}

void FNMRevengeStageFx::Fire(int32 InStyle)
{
	Style = FMath::Clamp(InStyle, 0, 8);
}

void FNMRevengeStageFx::Flash(int32 R, int32 G, int32 B)
{
	// func_800952CC
	const int32 Add[3] = { R, G, B };
	for (int32 C = 0; C < 3; ++C)
	{
		Fl[C] = FMath::Min(255, Fl[C] + Add[C]);
		Fl[3] = FMath::Max(Fl[3], Fl[C]);
	}
}

void FNMRevengeStageFx::Spawn(const FPuff& P)
{
	for (FPuff& Slot : Pool)
	{
		if (Slot.T < 0)
		{
			Slot = P;
			return;
		}
	}
}

void FNMRevengeStageFx::StepPool(bool bDraw, TArray<FNMRevengeQuad>* Out)
{
	// func_800948BC (single precision, as the code)
	const FNMRevengeStageSmoke& Sm = Data ? Data->Smoke : FNMRevengeStageSmoke();
	if (Sm.Period > 0 && Frame % Sm.Period == 0)
	{
		const int32 A = (23 * Frame) & 0x3FF;
		const int32 Deg = (360 * A) / 512;
		const float R = float(double(float(Deg)) * 0.01745327777777778);
		float X = Sm.Radius * FMath::Sin(R);
		const float Z = Sm.Radius * FMath::Cos(R) * 2.f * 0.33333334f;
		X = ((Frame / Sm.Period) & 1) ? X + Sm.SideSwing : X - Sm.SideSwing;
		FPuff P;
		P.T = 0; P.Dt = 5; P.Vy = 0x50; P.Y12 = 0x480; P.X = FMath::TruncToInt(X); P.Z = FMath::TruncToInt(Z + Sm.DepthOffset); P.Yaw = Deg;
		P.Life = 800; P.Drift = 0x30; P.Size = 0x100;
		Spawn(P);   // a slot freed earlier: not blended
	}
	++Frame;
	if (bDraw)
	{
		++Spin;
	}
	// func_80090384
	for (int32 I = 0; I < Pool.Num(); ++I)
	{
		FPuff& P = Pool[I];
		if (P.T < 0)
		{
			continue;
		}
		P.T += P.Dt;
		if (P.T >= P.Life)
		{
			P.T = -1;
			continue;
		}
		P.Phase = float(P.T) * 1.5f / float(P.Life) + 0.5f;
		P.Vy = (P.Vy - 1) & 0xFFFF;
		int32 Y = (P.Y12 + P.Vy) & 0xFFFF;
		Y = (Y & 0x8000) ? Y - 0x10000 : Y;
		if (!(P.Yaw & 1) && Y < float(P.Drift) * P.Phase)
		{
			Y = FMath::TruncToInt(float(P.Drift) * P.Phase);
		}
		P.Y12 = Y;
		if (!bDraw || !Out || !Data)
		{
			continue;
		}
		// func_80090738
		const float Ph = P.Phase;
		const int32 Al = Ph < 1.f ? FMath::TruncToInt((Ph - 0.5f) * 392.f) : Ph > 1.5f ? FMath::TruncToInt((2.f - Ph) * 392.f) : 0xC4;
		const int32 DriftOut = P.Drift * P.T >= 0 ? (P.Drift * P.T) / P.Life : -((-P.Drift * P.T) / P.Life);
		const int32 YawDeg = P.Yaw >= 0 ? (P.Yaw * 360) / 4096 : -((-P.Yaw * 360) / 4096);
		const int32 Height = P.Y12 >= 0 ? P.Y12 / 12 : -((-P.Y12) / 12);
		const float Yr = FMath::DegreesToRadians(float(YawDeg));
		const FVector SetPos(float(P.X) + 4.f * DriftOut * FMath::Sin(Yr), float(Height), float(P.Z) + 4.f * DriftOut * FMath::Cos(Yr));
		const float Turn = float(Spin & 0x3FF) * 360.f * 0.001953125f;
		const float Scale = Ph * 0.5f * 0.00390625f * float(P.Size);
		FNMRevengeQuad Q;
		Q.Look = Data->SmokeLook;
		Q.Centre = Data->SetToScene(SetPos);
		Q.Size = FVector2D(288.f * Scale, 288.f * Scale);
		Q.Roll = (I & 1) ? Turn : -Turn;
		Q.Alpha = FMath::Clamp(Al, 0, 255) / 255.f;
		Q.Key = 0x100000 + I;
		Out->Add(Q);
	}
}

void FNMRevengeStageFx::Routine(int32 L, int32 N, TArray<FNMRevengeQuad>& Out, int32& Sound)
{
	const FNMRevengeStageLight& Li = Data->Lights[L];
	const FVector At = Data->SetToScene(Li.Place);
	const FLinearColor Env = Display(Rgb[L]);
	int32 Period = 0;
	const int32 R = RoutineOf(Style, Li.Effect, Period);
	int32 Sub = 0;
	auto Add = [&](UMaterialInterface* Look, const FRvQuad& V, int32 Fr, const FLinearColor& E, const FLinearColor& P)
	{
		FNMRevengeQuad Q;
		Q.Look = Look;
		Q.Centre = At + FVector(V.X, V.Y, 0.f);
		Q.Size = FVector2D(V.W, V.H);
		Q.Frame = float(Fr);
		Q.Env = E;
		Q.Prim = P;
		Q.Key = 0x1000 + 64 * L + (Sub++ & 63);
		Out.Add(Q);
	};
	auto Flames1 = [&](int32 M0)
	{
		for (int32 Q = 0; Q < 4; ++Q)
		{
			int32 M = M0 - 8 * Q;
			M = M >= 10 ? M % 10 + 10 : M;
			if (M < 0)
			{
				continue;
			}
			Add(Data->FlameLook, QuadAt(UNMRevengeStageFxData::Get().Flames, Q), M, Env, FLinearColor::White);
			if ((M & 3) == 0)
			{
				Flash(7, 7, 7);
			}
		}
	};
	auto Flames2 = [&](int32 M0)
	{
		for (int32 Q = 0; Q < 3; ++Q)
		{
			const int32 M = M0 - 7 * Q;
			if (M < 0)
			{
				continue;
			}
			int32 K = M % 22;
			K = K >= 8 ? K + 14 : K;
			Add(Data->FlameLook, QuadAt(UNMRevengeStageFxData::Get().Flames, Q), K, Env, FLinearColor::White);
			if (K == 0)
			{
				Flash(31, 31, 31);
				if (Q == 0)
				{
					Sound = 0x421;
				}
			}
		}
	};
	auto Rocket = [&](int32 M0)
	{
		if (M0 >= 20)
		{
			for (int32 Q = 0; Q < 4; ++Q)
			{
				const int32 M = M0 - 20 - 2 * Q;
				if (M >= 0 && M < BurstFrames)
				{
					Add(Data->BurstLook, QuadAt(UNMRevengeStageFxData::Get().Bursts, Q), M, Env, FLinearColor::White);
					if (Q == 0 && M == 0)
					{
						Flash(255, 255, 255);
						Sound = 0x420;
					}
				}
			}
		}
		else if (M0 >= 0)
		{
			Add(Data->ColumnLook, Quad(UNMRevengeStageFxData::Get().Column), M0, Env, FLinearColor::White);
			if (M0 == 0)
			{
				Sound = 0x422;
			}
			if (M0 < 8 && M0 % 2 == 0)
			{
				Flash(15, 15, 15);
				FPuff P;
				P.T = 0; P.Dt = 0x40; P.Vy = 0x40; P.Y12 = 768 * M0; P.X = FMath::TruncToInt(Li.Place.X); P.Z = FMath::TruncToInt(Li.Place.Z);
				P.Yaw = 0x800; P.Life = 800; P.Drift = 3; P.Size = 0x100;
				Spawn(P);
			}
		}
	};
	switch (R)
	{
	case 1: Flames1(N); break;
	case 2: Flames2(N); break;
	case 3: Rocket(N); break;
	case 5:
		if (N >= 0 && N < FireballFrames)
		{
			Add(Data->FireballLook, Quad(UNMRevengeStageFxData::Get().Fireball), N, FLinearColor(1.f, 0.f, 0.f, 1.f), FLinearColor(1.f, 1.f, 0.f, 1.f));
			if (N < 20 && N % 2 == 1)
			{
				Flash(15, 0, 0);
			}
			if (N == 0)
			{
				Sound = 0x421;
			}
		}
		break;
	case 8:
		if (N < 48)
		{
			Rocket(N);
		}
		else
		{
			Flames2(N - 48);
		}
		break;
	default:
		break;
	}
}

void FNMRevengeStageFx::Step(TArray<FNMRevengeQuad>& Out, int32& Sound)
{
	Out.Reset();
	Sound = -1;
	if (!Data)
	{
		return;
	}
	Ambient = Fl[3] > 0 ? (0xFF - Fl[3]) / 4 + 0x40 : 0x80;
	if (Style > 0)
	{
		Flash(1, 1, 1);
	}
	for (int32 L = 0; L < Data->Lights.Num(); ++L)
	{
		const FNMRevengeStageLight& Li = Data->Lights[L];
		if (Li.Effect == ENMRevengeStageEffect::VideoScreen)
		{
			++Counter[L];
			continue;
		}
		// func_80092DE0
		const int32 Lo = Counter[L] & 0x3F;
		if (Lo == 0)
		{
			ColourIndex[L] = ColourIndex[L] + 1 < 7 ? ColourIndex[L] + 1 : 0;
		}
		if (Lo >= 0x30)
		{
			const int32 K = Lo & 0xF;
			const int32 Next = ColourIndex[L] + 1 < 7 ? ColourIndex[L] + 1 : 0;
			const FIntVector A = LightColour(ColourIndex[L]);
			const FIntVector B = LightColour(Next);
			Rgb[L] = FIntVector(A.X + Div16((B.X - A.X) * K), A.Y + Div16((B.Y - A.Y) * K), A.Z + Div16((B.Z - A.Z) * K));
		}
		if (IsPyro(Li.Effect))
		{
			int32 Period = 0;
			if (RoutineOf(Style, Li.Effect, Period) == 0)
			{
				Counter[L] = -Li.PyroDelay;
				continue;
			}
			int32 C = Counter[L];
			if (Period && C >= Period)
			{
				C = 0;
			}
			if (C >= 0)
			{
				Routine(L, C, Out, Sound);
			}
			Counter[L] = C + 1;
			continue;
		}
		const int32 Drawn = Counter[L];
		++Counter[L];
		const bool bScripted = Li.Effect != ENMRevengeStageEffect::Searchlight;
		const FNMRevengeLightMove Move = bScripted && Li.ScriptMoves.IsValidIndex(Script) ? Li.ScriptMoves[Script] : Li.OwnMove;
		float Scale = 1.f, Roll = 0.f;
		Motion(Move, Counter[L], Scale, Roll);
		const int32 Look = int32(Li.Effect);
		FNMRevengeQuad Q;
		Q.Look = Data->LightLooks.IsValidIndex(Look) ? Data->LightLooks[Look].Get() : nullptr;
		Q.Env = Display(Rgb[L]);
		Q.Roll = Roll;
		const FVector At = Data->SetToScene(Li.Place);
		if (Li.Effect == ENMRevengeStageEffect::Searchlight)
		{
			const float R = FMath::DegreesToRadians(Roll);
			Q.Centre = At + FVector(-750.f * Scale * FMath::Sin(R), 750.f * Scale * FMath::Cos(R), 0.f);
			Q.Size = FVector2D(1000.f * Scale, 1500.f * Scale);
		}
		else
		{
			const float Side = Li.Effect == ENMRevengeStageEffect::AnimatedFlare ? 80.f : 150.f;
			Q.Centre = At;
			Q.Size = FVector2D(Side * Scale, Side * Scale);
			Q.Frame = Li.Effect == ENMRevengeStageEffect::AnimatedFlare ? float(((Drawn % 6) + 6) % 6) : 0.f;
		}
		Q.Key = L;
		Out.Add(Q);
	}
	StepPool(true, &Out);
	auto Quant = [](int32 V) { return V < 0x20 ? 0 : V < 0x60 ? 0x3F : V < 0xA0 ? 0x7F : V < 0xE0 ? 0xBF : 0xFF; };
	OverlayColour = Fl[3] > 0 ? FLinearColor(Quant(Fl[0]) / 255.f, Quant(Fl[1]) / 255.f, Quant(Fl[2]) / 255.f, float((2 * Fl[3]) / 3) / 255.f) : FLinearColor::Transparent;
	if (Fl[3] > 0)
	{
		Fl[3] = 0;
		for (int32 C = 0; C < 3; ++C)
		{
			Fl[C] = FMath::Max(0, Fl[C] - 0x18);
			Fl[3] = FMath::Max(Fl[3], Fl[C]);
		}
	}
}
