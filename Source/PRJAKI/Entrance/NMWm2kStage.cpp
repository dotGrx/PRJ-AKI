// WWF WrestleMania 2000's stage effects (overlay A's rules).

#include "Entrance/NMWm2kStage.h"
#include "Entrance/NMStageFxData.h"
#include "Entrance/NMRevengeStage.h"

#include "Materials/MaterialInterface.h"

namespace
{
	constexpr int32 PoolSize = 64;
	constexpr float PuffSide = 203.646f;
	constexpr int32 FlameSfx = 32, FountainSfx = 33, LaunchSfx = 34;

	int32 GroupByte(const FNMWm2kLight& L)
	{
		return (L.Group & 0x7F) | (L.bNotRelit ? 0x80 : 0);
	}

	FVector Swizzle(const FVector& D)
	{
		return FVector(D.X, D.Z, D.Y);   // drawn (x, y, z) is UE's (X, Z, Y)
	}
}

void FNMWm2kStageFx::Load(const TArray<FNMWm2kLight>& InLights, const FNMWm2kEmitter& InEmitter, const UNMWm2kWalkData* InLooks, const FVector& RowX,
	const FVector& RowY, const FVector& RowZ, const FQuat& InFrame, int32 InMode)
{
	Looks = InLooks;
	Emitter = InEmitter;
	Rx = RowX;
	Ry = RowY;
	Rz = RowZ;
	Frame = InFrame;
	Mode = InMode;
	bIdle = false;
	SetScale = 0.f;
	// func_800E9230
	Lights.Reset();
	for (const FNMWm2kLight& L : InLights)
	{
		FLightState& S = Lights.AddDefaulted_GetRef();
		S.L = L;
		S.State = L.bCommanded ? -1 : 0;
	}
	// warmed up: 300 x (spawn, update), nothing drawn
	Pool.Init(FPuff(), PoolSize);
	if (Mode != 0)
	{
		for (int32 T = 0; T < 300; ++T)
		{
			Emit(T);
			UpdatePool();
		}
	}
	Timer = 300;
}

void FNMWm2kStageFx::Command(int32 C)
{
	if (C == 0)
	{
		bIdle = true;
		return;
	}
	if (C > 0)
	{
		bIdle = false;
	}
	for (FLightState& S : Lights)
	{
		if (!S.L.bCommanded)
		{
			continue;
		}
		const ENMWm2kLightKind K = S.L.Kind;
		const int32 G = GroupByte(S.L);
		switch (C)
		{
		case -1: S.State = -1; break;
		case 1: if (K == ENMWm2kLightKind::FlameColumn) { S.State = 0; } break;
		case 2: if (K == ENMWm2kLightKind::Rocket) { S.State = 0; } break;
		case 3: if (K == ENMWm2kLightKind::FloorFlame) { S.State = 0; } break;
		case 4: if (K == ENMWm2kLightKind::FloorFlame && S.State >= 0) { S.State = 256; } break;
		case 5: if (K == ENMWm2kLightKind::FloorFlame && S.State < 0 && !S.L.bNotRelit) { S.State = 2 * (G & 0xF) + 8; } break;
		case 6: if (K == ENMWm2kLightKind::SparkFountain) { S.State = 0; } break;
		case 7: case 8: case 9: if (K == ENMWm2kLightKind::Flare && G == C - 7) { S.State = 0; } break;
		case 10: if (K == ENMWm2kLightKind::BarBurst) { S.State = 0; } break;
		case 11: if (K == ENMWm2kLightKind::BarBurst && S.State < 0) { S.State = 16; } break;
		case 12: if (K == ENMWm2kLightKind::Fireball) { S.State = 0; } break;
		default: if (C >= 13 && C <= 17 && G == C - 13) { S.State = 0; } break;
		}
	}
}

void FNMWm2kStageFx::Flash(int32 (&Scene)[3], int32 R, int32 G, int32 B)
{
	// func_800EAC5C
	const int32 Add[3] = { R, G, B };
	for (int32 I = 0; I < 3; ++I)
	{
		Scene[I] = FMath::Clamp(Scene[I] + Add[I], 0, 255);
	}
}

void FNMWm2kStageFx::Spawn(const FPuff& P)
{
	for (FPuff& Slot : Pool)
	{
		if (Slot.Age < 0)
		{
			Slot = P;
			return;
		}
	}
}

void FNMWm2kStageFx::Spark(int32 X, int32 Y, int32 Z, bool bFlare, int32 Factor)
{
	FPuff P;
	P.Age = 0;
	P.Step = 48;
	P.Life = 800;
	P.X = X;
	P.Z = Z;
	P.C = Y * 6;
	P.Vy = bFlare ? -16 : 32;
	P.Size = bFlare ? 0 : 48;
	P.Heading = bFlare ? 1 : 0;
	P.Factor = bFlare ? Factor : 128;
	Spawn(P);
}

void FNMWm2kStageFx::Emit(int32 T)
{
	// func_800E9F6C
	if (Mode == 0 || Emitter.Period <= 0)
	{
		return;
	}
	const int32 P = Mode == 2 ? Emitter.Period / 3 : Emitter.Period;
	if (P <= 0 || T % P != 0)
	{
		return;
	}
	const int32 R = Emitter.Radius;
	FPuff N;
	N.Age = 0;
	N.Life = 800;
	int32 X = 0, Z = 0;
	if (Mode == 2)
	{
		const int32 S = FMath::Rand() % 511 - 256;
		X = R * S * 3 / 256;
		N.Heading = 1024 - S;
		N.C = (Emitter.Height - 256) * 6;
		N.Vy = 0;
		N.Step = 10;
		N.Size = 96;
		N.Factor = 224;
	}
	else
	{
		const int32 S = FMath::Rand() % 1023 + 512;
		const float A = float((S >> 3) & 255) * 2.f * UE_PI / 256.f;
		if (Mode == 3)
		{
			X = FMath::TruncToInt(float(R) * FMath::Cos(A) / 2.f);
			Z = FMath::TruncToInt(float(R) * FMath::Sin(A));
		}
		else
		{
			X = FMath::TruncToInt(float(R) * FMath::Sin(A));
			Z = FMath::TruncToInt(2.f / 3.f * float(R) * FMath::Cos(A));
		}
		N.Heading = S;
		N.C = Emitter.Height * 6;
		N.Vy = 80;
		N.Step = 5;
		N.Size = 48;
		N.Factor = 256;
	}
	X += Emitter.bAlternate && ((T / P) & 1) == 0 ? -Emitter.SideOffset : Emitter.SideOffset;
	N.X = X;
	N.Z = Z + Emitter.DepthOffset;
	Spawn(N);
}

void FNMWm2kStageFx::UpdatePool()
{
	// func_800E64E8
	++Counter;
	for (FPuff& P : Pool)
	{
		if (P.Age < 0)
		{
			continue;
		}
		P.Age += P.Step;
		if (P.Age >= P.Life)
		{
			P.Age = -1;
			P.Phase = 0.f;
			continue;
		}
		P.Phase = 1.5f * float(P.Age) / float(P.Life) + 0.5f;
		P.Vy -= 1;
		P.C += P.Vy / 2;
		if ((P.Heading & 1) == 0)
		{
			P.C = FMath::Max(P.C, FMath::TruncToInt(float(P.Size) * P.Phase));
		}
	}
}

void FNMWm2kStageFx::LightQuad(TArray<FNMRevengeQuad>& Out, int32 Index, int32 Effect, int32 SheetFrame, const FVector& At) const
{
	if (!Looks || !Looks->LightLooks.IsValidIndex(Effect) || !Looks->LightLooks[Effect])
	{
		return;
	}
	const TArray<FNMWm2kEffectQuad>& Effects = UNMWm2kStageFxData::Get().Effects;
	if (!Effects.IsValidIndex(Effect))
	{
		return;
	}
	const FNMWm2kEffectQuad& Ef = Effects[Effect];
	const struct { float X0, X1, Y0, Y1; bool bAlongMinusX; } E = { float(Ef.Across.X), float(Ef.Across.Y), float(Ef.Up.X), float(Ef.Up.Y), Ef.bTextureAlongMinusX };
	const FVector Mid(At.X + 0.5f * (E.X0 + E.X1), At.Y + 0.5f * (E.Y0 + E.Y1), At.Z);
	FNMRevengeQuad Q;
	Q.Look = Looks->LightLooks[Effect];
	Q.Centre = Rx * Mid.X + Ry * Mid.Y + Rz * Mid.Z;
	Q.Size = FVector2D((E.X1 - E.X0) * Rx.Size(), (E.Y1 - E.Y0) * Ry.Size());
	Q.Frame = float(SheetFrame);
	Q.Key = Index;
	const FVector Across = Frame.RotateVector(Swizzle(E.bAlongMinusX ? -Rx : Rx)).GetSafeNormal();
	const FVector Up = Frame.RotateVector(Swizzle(Ry)).GetSafeNormal();
	Q.Normal = FVector::CrossProduct(Across, -Up).GetSafeNormal();
	Q.Up = Up;
	Out.Add(Q);
}

void FNMWm2kStageFx::Step(TArray<FNMRevengeQuad>& Out, int32 (&Scene)[3], int32& Sound)
{
	Out.Reset();
	Sound = -1;
	if (!Looks)
	{
		return;
	}
	SetScale = FMath::Min(1.f, SetScale + 0.2f);
	// func_800E9A2C
	for (int32 I = 0; I < Lights.Num(); ++I)
	{
		FLightState& S = Lights[I];
		if (S.State < 0)
		{
			continue;
		}
		const FNMWm2kLight& L = S.L;
		const int32 Px = FMath::RoundToInt(L.Place.X), Py = FMath::RoundToInt(L.Place.Y), Pz = FMath::RoundToInt(L.Place.Z);
		const FVector At(Px, Py, Pz);
		bool bOff = false;
		switch (L.Kind)
		{
		case ENMWm2kLightKind::Glow:
			LightQuad(Out, I, 0, 0, At);
			break;
		case ENMWm2kLightKind::LargeGlow:
			LightQuad(Out, I, 1, 0, At);
			break;
		case ENMWm2kLightKind::FireLoop:
			LightQuad(Out, I, 2, S.State % 11, At);
			break;
		case ENMWm2kLightKind::FlameColumn:
		case ENMWm2kLightKind::SparkFountain:
		case ENMWm2kLightKind::Fireball:
		{
			// func_800E7FD4
			const bool bFire = L.Kind == ENMWm2kLightKind::Fireball;
			const int32 Effect = L.Kind == ENMWm2kLightKind::FlameColumn ? 3 : bFire ? 9 : 6;
			const int32 End = L.Kind == ENMWm2kLightKind::FlameColumn ? 28 : bFire ? 44 : 36;
			if (S.State >= End)
			{
				bOff = true;
				break;
			}
			if (S.State == 0)
			{
				break;
			}
			if (S.State <= 27)
			{
				LightQuad(Out, I, Effect, S.State, At);
			}
			if (bFire)
			{
				if (S.State == 1)
				{
					Flash(Scene, 64, 64, 64);
				}
				break;
			}
			if (S.State < 20 && (S.State & 1) == 0)
			{
				Flash(Scene, 8, -2, -2);
				if ((S.State & 3) == 0)
				{
					Spark(Px, Py, Pz, false, 128);
				}
			}
			if (S.State == 1)
			{
				Sound = L.Kind == ENMWm2kLightKind::FlameColumn ? FlameSfx : FountainSfx;
			}
			break;
		}
		case ENMWm2kLightKind::Rocket:
		case ENMWm2kLightKind::BarBurst:
		{
			const int32 G = GroupByte(L);
			const int32 Sv = S.State - 4 * G;
			if (L.Kind == ENMWm2kLightKind::Rocket && Sv >= 47)
			{
				bOff = true;
				break;
			}
			if (L.Kind == ENMWm2kLightKind::BarBurst && Sv >= 40)
			{
				if (bIdle)
				{
					bOff = true;
				}
				else
				{
					S.State = 4 * G;
				}
				break;
			}
			if (Sv < 1 || Sv > 46)
			{
				break;
			}
			if (Sv <= 18)
			{
				LightQuad(Out, I, 4, Sv, At);
				if ((Sv & 3) == 0)
				{
					Spark(Px, Py + 400 * Sv / 19, Pz, false, 128);
				}
			}
			else
			{
				LightQuad(Out, I, 8, Sv - 19, At);
			}
			if (S.State == 1)
			{
				Sound = LaunchSfx;
				Flash(Scene, 32, 32, 32);
			}
			if (Sv == 19)
			{
				Flash(Scene, 16, 16, 16);
				Sound = FlameSfx;
			}
			break;
		}
		case ENMWm2kLightKind::FloorFlame:
		{
			const int32 D = GroupByte(L) & 0xF;
			const int32 Sv = S.State >= 256 ? S.State - 236 : S.State - 2 * D;
			if (Sv >= 28)
			{
				bOff = true;
				break;
			}
			if (Sv < 1)
			{
				break;
			}
			if (S.State == 1)
			{
				Sound = FlameSfx;
			}
			int32 F = Sv;
			if (Sv == 20 && S.State < 256)
			{
				F = 8;
				S.State = 2 * D + 8;
			}
			LightQuad(Out, I, 5, F, At);
			break;
		}
		case ENMWm2kLightKind::Flare:
		{
			const int32 St = S.State;
			if (St >= 10)
			{
				bOff = true;
				break;
			}
			if (St == 0)
			{
				break;
			}
			const int32 Dx = L.bFalls ? 320 * St : 256 * St;
			const int32 Y = L.bFalls ? Py - 320 * St : Py + 512 * St / 3;
			const int32 Back = L.bFalls ? 160 : 128;
			const int32 Y2 = L.bFalls ? Y - 160 : Y + 85;
			const int32 X = L.bTowardMinusX ? Px - Dx : Px + Dx;
			const int32 X2 = L.bTowardMinusX ? X - Back : X + Back;
			LightQuad(Out, I, 7, 0, FVector(X, Y, Pz));
			Spark(X, Y, Pz, true, 160 - 8 * St);
			Spark(X2, Y2, Pz, true, 156 - 8 * St);
			if (St == 1)
			{
				Flash(Scene, 32, 32, 32);
				Sound = LaunchSfx;
			}
			break;
		}
		default:
			break;
		}
		if (bOff)
		{
			S.State = -1;
			continue;
		}
		++S.State;
		if (L.Kind == ENMWm2kLightKind::FireLoop && S.State >= 11)
		{
			S.State = 0;
		}
	}
	Emit(Timer);
	++Timer;
	UpdatePool();
	// func_800E68F8
	if (!Looks->PuffLook)
	{
		return;
	}
	const float Spin = float(((Counter & 0x3FF) * 360) / 512);
	FLinearColor Prim;
	Prim.R = float(FMath::Min(255, Scene[0] + 128)) / 255.f;
	Prim.G = float(FMath::Min(255, Scene[1] + 128)) / 255.f;
	Prim.B = float(FMath::Min(255, Scene[2] + 128)) / 255.f;
	Prim.A = 1.f;
	for (int32 I = 0; I < Pool.Num(); ++I)
	{
		const FPuff& P = Pool[I];
		if (P.Age <= 0)
		{
			continue;
		}
		const int32 Out4 = P.Size * P.Age / P.Life;
		const int32 Deg = (P.Heading * 360) >> 11;
		const float H = FMath::DegreesToRadians(float(Deg));
		const float Scale = P.Phase * 0.5f * float(P.Factor) / 256.f * SetScale;
		const int32 Al = P.Phase < 1.f ? FMath::TruncToInt(2.f * (P.Phase - 0.5f) * 196.f) : P.Phase > 1.5f ? FMath::TruncToInt(2.f * (2.f - P.Phase) * 196.f) : 196;
		FNMRevengeQuad Q;
		Q.Look = Looks->PuffLook;
		Q.Centre = FVector(float(P.X) + 4.f * float(Out4) * FMath::Sin(H), float(P.C / 6), float(P.Z) + 4.f * float(Out4) * FMath::Cos(H));
		Q.Size = FVector2D(PuffSide * Scale, PuffSide * Scale);
		Q.Roll = 45.f + ((I & 2) ? -Spin : Spin);
		Q.Env = Prim;
		Q.Prim = Prim;
		Q.Alpha = float(FMath::Clamp(Al, 0, 255)) / 255.f;
		Q.Key = 0x100000 + I;
		Q.bFaceCamera = true;
		Out.Add(Q);
	}
}

int32 FNMWm2kStageFx::LitCount() const
{
	int32 N = 0;
	for (const FLightState& S : Lights)
	{
		N += S.State >= 0 ? 1 : 0;
	}
	return N;
}

int32 FNMWm2kStageFx::PuffCount() const
{
	int32 N = 0;
	for (const FPuff& P : Pool)
	{
		N += P.Age >= 0 ? 1 : 0;
	}
	return N;
}
