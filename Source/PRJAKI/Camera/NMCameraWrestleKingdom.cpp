// Wrestle Kingdom's gameplay camera (CGameCam 821367B8, mode 0 not zoomed); Docs/PRJAKI_Cameras.md. It steps on a fixed 1/60 s grid off
// the 30 Hz logic. Frame "W" is the game's: x = -(ring-local UE X), y = height, z = -(ring-local UE Y).

#include "Camera/NMCameraType.h"
#include "Core/NMData.h"
#include "Wrestler/NMWrestler.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace NMCamWK
{
	constexpr float U_Rope = 270.f;
	constexpr float U_Mat = 114.f;
	constexpr float U_BipHeight = 88.71f;
	constexpr float BodyScale = 98.f / U_BipHeight;
	inline float RingScale() { return NM::Ring().RopePlane / U_Rope; }
	inline float Body(float U) { return U * BodyScale; }
	inline float Ring(float U) { return U * RingScale(); }
	/** The mat is the common height reference. */
	inline float Height(float U) { return (U - U_Mat) * BodyScale + NM::Ring().MatZ; }

	inline FVector3f ToW(const FVector& L) { return FVector3f(float(-L.X), float(L.Z), float(-L.Y)); }
	inline FVector FromW(const FVector3f& W) { return FVector(-W.X, -W.Z, W.Y); }

	inline float Rad(float D) { return FMath::DegreesToRadians(D); }
	inline float Deg(float R) { return FMath::RadiansToDegrees(R); }
	inline float Wrap(float A) { return FMath::UnwindRadians(A); }
	inline FVector3f RotX(float A, const FVector3f& V) { const float C = FMath::Cos(A), S = FMath::Sin(A); return FVector3f(V.X, V.Y * C - V.Z * S, V.Y * S + V.Z * C); }
	inline FVector3f RotY(float A, const FVector3f& V) { const float C = FMath::Cos(A), S = FMath::Sin(A); return FVector3f(V.X * C + V.Z * S, V.Y, -V.X * S + V.Z * C); }
	inline FVector3f RotZ(float A, const FVector3f& V) { const float C = FMath::Cos(A), S = FMath::Sin(A); return FVector3f(V.X * C - V.Y * S, V.X * S + V.Y * C, V.Z); }
	inline FVector3f CamR(float Yaw, float Pitch, float Roll, const FVector3f& V) { return RotY(Yaw, RotX(Pitch, RotZ(Roll, V))); }
	inline FVector3f CamV(float Yaw, float Pitch, float Roll, const FVector3f& V) { return RotZ(-Roll, RotX(-Pitch, RotY(-Yaw, V))); }

	constexpr float Fov0 = 20.f;
	constexpr float Pitch0 = -10.f;
	constexpr float Margin = 300.f;
	constexpr float MinDist = 600.f;
	constexpr float FocusDrop = -30.f;
	constexpr float Ease = 0.01f;
	constexpr float MemEase = 0.01f;
	constexpr float EyeEase = 0.1f, EyeEaseRadius = 30.f;
	constexpr float HalfAspect = 1.3333f;    // 4:3, as compiled.
	constexpr float OutsideFov = 35.f, OutsideFovSpread = 5.f;
	constexpr float OutsidePitch = 40.f, OutsidePitchSpread = 15.f;
	constexpr float SpreadFrom = 500.f, SpreadPer = 1000.f;
	constexpr float HighY = 350.f, HighPer = 100.f, HighPitch = -20.f;
	constexpr float AisleZ = 2000.f, AislePer = 1000.f, AislePitch = -20.f;
	constexpr float FarAisleZ = 2900.f, FarAislePer = 100.f, FarAislePitch = -5.f;
	constexpr float StartEyeZ = 1000.f;
	constexpr float ReplayJump = 12.f * 98.f / 10.56f;
}

class FNMCameraWrestleKingdom : public FNMCameraType
{
public:
	FNMCameraWrestleKingdom() { Reset(); }
	virtual const TCHAR* GetName() const override { return TEXT("Wrestle Kingdom"); }
	virtual const TCHAR* GetId() const override { return TEXT("wk"); }
	virtual void Reset() override;
	virtual void Step(const FNMCameraContext& C, bool bCut) override;
	virtual FNMCameraPose GetPose(float Alpha) const override;
	virtual void ExpressInFrame(const NM::FRingFrame& From, const NM::FRingFrame& To) override;
	virtual bool RunsOnRenderedFrames() const override { return true; }
	virtual void OnRenderedFrame(const FNMCameraContext& C, float DeltaSeconds) override;
	/** The game's shake is left out; true keeps Def Jam's shake off this type. */
	virtual bool OnCameraShakeNotify(float Damage) override { return true; }

private:
	struct FSample { FVector3f Neck = FVector3f::ZeroVector, Pelvis = FVector3f::ZeroVector; };

	void Gather(const FNMCameraContext& C, TArray<FSample>& Out) const;
	void FixedStep(const FNMCameraContext& C, float W);
	void Keep();

	TArray<FSample> Now, Before;
	double Clock = 0.0, TimeNow = 0.0, TimeBefore = 0.0, StepTime = 0.0;
	bool bSamples = false, bSampledReplay = false;
	int32 StartFrames = 0;

	float Fov = 0.f, KeptFov = 0.f;
	float Pitch = 0.f;
	float Yaw = 0.f, Roll = 0.f;
	FVector3f Eye = FVector3f::ZeroVector;
	FVector3f Mem = FVector3f::ZeroVector;
	bool bSnap = true;

	FVector3f OutEye = FVector3f::ZeroVector, OutDir = FVector3f(0.f, 0.f, -1.f), PrevEye = FVector3f::ZeroVector, PrevDir = FVector3f(0.f, 0.f, -1.f);
	float OutFov = 20.f, PrevFov = 20.f;
	float ShowAlpha = 1.f;

	bool bLog = false;
	int32 StepCount = 0;
	bool bLogOutside = false;
	float LogSpan = 0.f, LogYMax = 0.f, LogCZ = 0.f;
	int32 LogParticipants = 0;
};

TSharedPtr<FNMCameraType> NMMakeCameraWrestleKingdom()
{
	return MakeShared<FNMCameraWrestleKingdom>();
}

void FNMCameraWrestleKingdom::Reset()
{
	using namespace NMCamWK;
	Now.Reset();
	Before.Reset();
	Clock = TimeNow = TimeBefore = StepTime = 0.0;
	bSamples = bSampledReplay = false;
	StartFrames = 3;
	Fov = KeptFov = Rad(Fov0);
	Pitch = Rad(Pitch0);
	Yaw = Roll = 0.f;
	Eye = FVector3f(0.f, Height(U_Mat + 150.f), Ring(StartEyeZ));
	Mem = FVector3f::ZeroVector;
	bSnap = true;
	ShowAlpha = 1.f;
	bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
	StepCount = 0;
}

void FNMCameraWrestleKingdom::ExpressInFrame(const NM::FRingFrame& From, const NM::FRingFrame& To)
{
	using namespace NMCamWK;
	const auto Move = [&](FVector3f& P) { P = ToW(To.WorldToLocal(From.LocalToWorld(FromW(P)))); };
	for (FVector3f* P : { &Eye, &OutEye, &PrevEye })
	{
		Move(*P);
	}
	// The camera never turns.
	Mem = FVector3f::ZeroVector;
	Now.Reset();
	Before.Reset();
	bSamples = false;
}

FNMCameraPose FNMCameraWrestleKingdom::GetPose(float) const
{
	using namespace NMCamWK;
	// The logic's Alpha means nothing here: the view is between this camera's own 1/60 s steps.
	const FVector3f E = FMath::Lerp(PrevEye, OutEye, ShowAlpha);
	const FVector3f D = FMath::Lerp(PrevDir, OutDir, ShowAlpha).GetSafeNormal();
	FNMCameraPose P;
	P.Eye = FromW(E);
	P.Target = FromW(E + D * 500.f);
	P.Roll = 0.f;
	P.VerticalFov = FMath::Lerp(PrevFov, OutFov, ShowAlpha);
	return P;
}

void FNMCameraWrestleKingdom::Gather(const FNMCameraContext& C, TArray<FSample>& Out) const
{
	using namespace NMCamWK;
	Out.SetNum(C.Wrestlers.Num());
	for (int32 I = 0; I < C.Wrestlers.Num(); ++I)
	{
		// Without a neck bone, 55 over the pelvis.
		const FVector Hip = C.Hips[I];
		const USkeletalMeshComponent* Mesh = C.Wrestlers[I]->GetBodyMesh();
		const bool bNeck = Mesh && Mesh->GetBoneIndex(TEXT("neck")) != INDEX_NONE;
		Out[I].Neck = ToW(bNeck ? NM::Frame().WorldToLocal(FVector(Mesh->GetBoneLocation(TEXT("neck")))) : Hip + FVector(0.f, 0.f, 55.f));
		Out[I].Pelvis = ToW(Hip);
	}
}

void FNMCameraWrestleKingdom::OnRenderedFrame(const FNMCameraContext& C, float DeltaSeconds)
{
	using namespace NMCamWK;
	constexpr double H = 1.0 / 60.0;
	Clock += FMath::Min(DeltaSeconds, 0.25f);
	TArray<FSample> S;
	Gather(C, S);
	const bool bRestart = !bSamples || S.Num() != Now.Num();
	bool bCutNow = false;
	if (C.bReplay != bSampledReplay)
	{
		bCutNow = true;
	}
	else if (C.bReplay && !bRestart)
	{
		for (int32 I = 0; I < S.Num(); ++I)
		{
			bCutNow = bCutNow || FVector3f::DistSquared(S[I].Pelvis, Now[I].Pelvis) > ReplayJump * ReplayJump;
		}
	}
	bSampledReplay = C.bReplay;
	if (StartFrames > 0)
	{
		--StartFrames;
		bCutNow = true;
	}
	if (bRestart || bCutNow)
	{
		Before = S;
		TimeBefore = Clock;
	}
	else if (Clock > TimeNow)
	{
		Before = MoveTemp(Now);
		TimeBefore = TimeNow;
	}
	Now = MoveTemp(S);
	TimeNow = Clock;
	bSamples = true;
	if (bCutNow)
	{
		bSnap = true;
		StepTime = TimeNow;
		FixedStep(C, 1.f);
		Keep();
		ShowAlpha = 1.f;
		return;
	}
	while (StepTime + H <= TimeNow + 1e-6)
	{
		StepTime += H;
		Keep();
		const double Span = TimeNow - TimeBefore;
		FixedStep(C, Span > 1e-9 ? float(FMath::Clamp((StepTime - TimeBefore) / Span, 0.0, 1.0)) : 1.f);
	}
	ShowAlpha = FMath::Clamp(float((TimeNow - StepTime) / H), 0.f, 1.f);
}

void FNMCameraWrestleKingdom::Keep()
{
	PrevEye = OutEye;
	PrevDir = OutDir;
	PrevFov = OutFov;
}

void FNMCameraWrestleKingdom::Step(const FNMCameraContext& C, bool bCut)
{
	if (bCut)
	{
		Gather(C, Now);
		Before = Now;
		TimeBefore = TimeNow = StepTime = Clock;
		bSamples = true;
		bSampledReplay = C.bReplay;
		bSnap = true;
		FixedStep(C, 1.f);
		Keep();
		ShowAlpha = 1.f;
	}
}

// 82138FA8 / 821367B8

void FNMCameraWrestleKingdom::FixedStep(const FNMCameraContext& C, float W)
{
	using namespace NMCamWK;
	++StepCount;
	const bool bWasSnap = bSnap;
	Fov = KeptFov;
	TArray<FVector3f, TInlineAllocator<8>> P;
	TArray<bool, TInlineAllocator<8>> Team;
	bool bOutside = false;
	FVector3f Lo(1e9f), Hi(-1e9f);
	for (int32 I = 0; I < C.Wrestlers.Num() && I < Now.Num(); ++I)
	{
		const ANMWrestler* Wr = C.Wrestlers[I];
		if ((C.Lost.IsValidIndex(I) && C.Lost[I]) || Wr->IsOffStage() || Wr->GetSideRole() != 0 || Wr->IsGuestRef())
		{
			continue;
		}
		const FSample& S1 = Now[I];
		const FSample& S0 = Before.IsValidIndex(I) ? Before[I] : S1;
		const FVector3f Neck = FMath::Lerp(S0.Neck, S1.Neck, W);
		const ENMLocation L = Wr->GetLocationArea();
		const bool bWaiting = !Wr->IsLegal() && Wr->GetTagPartner() && L == ENMLocation::Apron;
		bOutside = bOutside || (L != ENMLocation::Ring && !bWaiting);
		P.Add(Neck);
		Team.Add(Wr->GetTagPartner() != nullptr);
		Lo = FVector3f(FMath::Min(Lo.X, Neck.X), FMath::Min(Lo.Y, Neck.Y), FMath::Min(Lo.Z, Neck.Z));
		Hi = FVector3f(FMath::Max(Hi.X, Neck.X), FMath::Max(Hi.Y, Neck.Y), FMath::Max(Hi.Z, Neck.Z));
	}
	LogParticipants = P.Num();
	if (P.Num() > 0)
	{
		const FVector3f Centre = (Lo + Hi) * 0.5f;
		const float ZSpan = Hi.Z - Lo.Z;
		bLogOutside = bOutside;
		LogSpan = ZSpan;
		LogYMax = Hi.Y;
		LogCZ = Centre.Z;
		if (!bOutside)
		{
			Fov += Wrap(Rad(Fov0) - Fov) * Ease;
			Pitch += Wrap(Rad(Pitch0) - Pitch) * Ease;
		}
		else
		{
			const float T = FMath::Clamp((ZSpan - Ring(SpreadFrom)) / Ring(SpreadPer), 0.f, 1.f);
			const float FovT = Rad(OutsideFov + OutsideFovSpread * T);
			float PitchT = -Rad(OutsidePitch - OutsidePitchSpread * T);
			if (Hi.Y > Height(HighY))
			{
				PitchT += (Rad(HighPitch) - PitchT) * FMath::Clamp((Hi.Y - Height(HighY)) / Body(HighPer), 0.f, 1.f);
			}
			if (Centre.Z < -Ring(AisleZ))
			{
				PitchT += (Rad(AislePitch) - PitchT) * FMath::Clamp((-Centre.Z - Ring(AisleZ)) / Ring(AislePer), 0.f, 1.f);
			}
			if (Centre.Z < -Ring(FarAisleZ))
			{
				PitchT += (Rad(FarAislePitch) - PitchT) * FMath::Clamp((-Centre.Z - Ring(FarAisleZ)) / Ring(FarAislePer), 0.f, 1.f);
			}
			if (bSnap)
			{
				Fov = FovT;
				Pitch = PitchT;
			}
			else
			{
				Fov += Wrap(FovT - Fov) * Ease;
				Pitch += Wrap(PitchT - Pitch) * Ease;
			}
		}
		const float HV = Fov * 0.5f, HH = HalfAspect * HV;
		const float CH = FMath::Cos(HH), SH = FMath::Sin(HH), CV = FMath::Cos(HV), SV = FMath::Sin(HV);
		float TeamZ = 0.f;
		bool bTeams = false;
		for (int32 I = 0; I < P.Num(); ++I)
		{
			if (Team[I])
			{
				bTeams = true;
				TeamZ = FMath::Min(TeamZ, P[I].Z);
			}
		}
		float A1 = 1e30f, A2 = 1e30f, B1 = 1e30f, B2 = 1e30f, SumD = 0.f;
		for (int32 I = 0; I < P.Num(); ++I)
		{
			const FVector3f Q = CamV(Yaw, Pitch, Roll, P[I] + FVector3f(0.f, Body(FocusDrop), 0.f));
			const float D = (bTeams && !bOutside && Team[I]) ? FMath::Min(0.f, TeamZ) : Q.Z;
			A1 = FMath::Min(A1, -D * SH - Q.X * CH);
			A2 = FMath::Min(A2, Q.X * CH - D * SH);
			B1 = FMath::Min(B1, -D * SV - Q.Y * CV);
			B2 = FMath::Min(B2, Q.Y * CV - D * SV);
			SumD += D;
		}
		const float MeanD = SumD / float(P.Num());
		const float ZH = -(A2 + A1) * CH / (2.f * SH * CH);
		const float ZV = -(B2 + B1) * CV / (2.f * SV * CV);
		FVector3f Fit(-(ZH * SH + A1) / CH, -(ZV * SV + B1) / CV, 0.f);
		const float Off = FMath::Max(FMath::Max(ZH, ZV) + Body(Margin) - MeanD, Body(MinDist));
		Fit.Z = MeanD + Off;
		if (!bSnap)
		{
			Fit += (Mem - Fit) * MemEase;
		}
		Mem = Fit;
		const FVector3f Want = CamR(Yaw, Pitch, Roll, Fit);
		const FVector3f Dlt = Want - Eye;
		float K = 1.f;
		if (!bSnap)
		{
			K = EyeEase;
			const float R = Dlt.Size() / Body(EyeEaseRadius);
			if (R < 1.f)
			{
				K = R * R * EyeEase;
			}
		}
		Eye += Dlt * K;
	}
	OutEye = Eye;
	OutDir = CamR(Yaw, Pitch, Roll, FVector3f(0.f, 0.f, -1.f));
	OutFov = Deg(Fov);
	bSnap = false;
	KeptFov = Fov;
	if (bWasSnap)
	{
		Keep();
	}
	if (bLog)
	{
		const FVector E = FromW(OutEye), Tg = FromW(OutEye + OutDir * 500.f);
		UE_LOG(LogNMCamera, Log, TEXT("NMWK %d t %.4f snap %d out %d n %d span %.1f ymax %.1f cz %.1f fov %.3f pitch %.3f eye %.2f %.2f %.2f tgt %.2f %.2f %.2f"),
			StepCount, StepTime, bWasSnap ? 1 : 0, bLogOutside ? 1 : 0, LogParticipants, LogSpan, LogYMax, LogCZ, OutFov, Deg(Pitch), E.X, E.Y, E.Z, Tg.X, Tg.Y, Tg.Z);
	}
}
