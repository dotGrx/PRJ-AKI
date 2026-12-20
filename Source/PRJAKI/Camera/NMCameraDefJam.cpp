// Def Jam Vendetta's match camera (FUN_001037a0); Docs/PRJAKI_Cameras.md has the conversion.
// Its eases are per 1/60 s, so it steps on a fixed 60 Hz grid of real time from each rendered frame's pelvis, off the 30 Hz logic.
// Frame "D" is the game's: x = ring-local UE X, y = height, z = -ring-local UE Y.

#include "Camera/NMCameraType.h"
#include "Core/NMData.h"
#include "Wrestler/NMWrestler.h"
#include "AI/NMAIController.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace NMCamDJV
{
	constexpr float Fov = 30.f;
	constexpr float TiltNormal = -12.f, TiltRopes = -35.f, TiltEase = 0.05f;
	constexpr float AimForward = 1.7f, AimEaseXZ = 0.5f, AimEaseY = 0.15f;
	constexpr float RangeEase = 0.2f, RangeDead = 0.25f;
	constexpr float CamEaseXZ = 0.75f, CamEaseY = 0.5f, DirSnap = 1e-5f;
	constexpr float Aspect = 16.f / 9.f;
	constexpr float U_RangeMin = 14.f, U_RangeStart = 31.f, U_RangeMax = 75.f, U_BoxPad = 10.f, U_RootLift = 10.f;
	constexpr float U_ZBack = -41.f, U_ZFront = 20.5f, U_WallX = 75.f, U_FloorZ = 100.f, U_MaxY = 140.f;
	constexpr float U_Rope = 35.f, U_Mat = 10.5f, U_EyeFloorRing = 12.5f, U_EyeFloorOut = 2.f, U_Corner = 77.f;
	/** cm per game unit for bodies: NM's pelvis height / the game's. */
	constexpr float BodyScale = 98.f / 10.56f;
	inline float RingScale() { return NM::Ring().RopePlane / U_Rope; }
	inline float BodyFromUnits(float U) { return U * BodyScale; }
	/** No body moves this far between frames: a replay pass starting. */
	constexpr float U_ReplayJump = 12.f;

	inline FVector3f ToD(const FVector& L) { return FVector3f(float(L.X), float(L.Z), float(-L.Y)); }
	inline FVector FromD(const FVector3f& D) { return FVector(D.X, -D.Z, D.Y); }
	inline float TanD(float Deg) { return FMath::Tan(FMath::DegreesToRadians(Deg)); }
	inline float Wrap(float Deg) { return FMath::UnwindDegrees(Deg); }
	inline float YawTo(const FVector3f& A, const FVector3f& B) { return FMath::RadiansToDegrees(FMath::Atan2(B.X - A.X, B.Z - A.Z)); }
	inline int32 Rnd(int32 N) { return FMath::RandRange(0, N - 1); }
	inline bool Roll(float P) { return P > 0.f && (P >= 1.f || FMath::FRand() <= P); }
	inline FVector3f Orbit(float Pitch, float Yaw, float R)
	{
		const float P = FMath::DegreesToRadians(Pitch), Y = FMath::DegreesToRadians(Yaw);
		return FVector3f(R * FMath::Cos(P) * FMath::Sin(Y), -R * FMath::Sin(P), R * FMath::Cos(P) * FMath::Cos(Y));
	}
}

class FNMCameraDefJam : public FNMCameraType
{
public:
	FNMCameraDefJam() { Reset(); }
	virtual const TCHAR* GetName() const override { return TEXT("Def Jam Vendetta"); }
	virtual const TCHAR* GetId() const override { return TEXT("djv"); }
	virtual void Reset() override;
	virtual void Step(const FNMCameraContext& C, bool bCut) override;
	virtual FNMCameraPose GetPose(float Alpha) const override;
	virtual void ExpressInFrame(const NM::FRingFrame& From, const NM::FRingFrame& To) override;
	virtual bool RunsOnRenderedFrames() const override { return true; }
	virtual void OnRenderedFrame(const FNMCameraContext& C, float DeltaSeconds) override;
	virtual bool OnCameraShakeNotify(float Damage) override;

private:
	struct FSample { FVector3f Hip = FVector3f::ZeroVector; float RootY = 0.f; };

	void Gather(const FNMCameraContext& C, TArray<FSample>& Out) const;
	void FixedStep(const FNMCameraContext& C, float W);
	void FightCamera(const FNMCameraContext& C, float W);          // FUN_001039e0
	/** Leaving the cuts mid-shot goes back to the fight camera. */
	void DropSpecials();
	int32 MoveTypeOf(const ANMWrestler* W) const;
	bool Dispatch(const FNMCameraContext& C);                      // FUN_00104388 + FUN_001044b0
	int32 RollType(const ANMWrestler* W, int32 Type) const;        // FUN_00104608
	void StartSpecial(const FNMCameraContext& C, int32 Who, int32 Type);
	void RunSpecial(const FNMCameraContext& C);                    // FUN_001047d0
	void InitShot(const FNMCameraContext& C);
	void FocusAndEye(const FNMCameraContext& C, FVector3f& OutFocus, FVector3f& OutEye) const;   // FUN_00105e80 / FUN_00106398
	void YawLimits(const FVector3f& P, float& OutLo, float& OutHi) const;                        // FUN_00105c60
	void ClampYawToLimits(const FVector3f& P);                     // FUN_00105d40
	float PickYawExcluding(float Lo, float Hi, float ArcLo, float ArcHi) const;                  // FUN_00105ae8
	float PickYaw(const FNMCameraContext& C);                      // FUN_00105828
	float PickPitch();                                             // FUN_00105460
	float PickRange(const FNMCameraContext& C) const;              // FUN_00105690
	void DriftRange(const FNMCameraContext& C);                    // FUN_00105d98
	FVector3f BoneD(const ANMWrestler* W, const TCHAR* Bone) const;
	float HealthShare(const ANMWrestler* W) const;
	float FacingD(const ANMWrestler* W) const;
	void StepShake();                                              // FUN_001065d8

	float BodyFromU(float U) const { return U * NMCamDJV::BodyScale; }

	float Range = 0.f, Tilt = 0.f;
	FVector3f Aim = FVector3f::ZeroVector, EasedPos = FVector3f::ZeroVector, EasedDir = FVector3f::ZeroVector;
	bool bCutNext = true;
	FVector3f Cam = FVector3f::ZeroVector, Dir = FVector3f(0.f, 0.f, -1.f);
	FVector3f PrevCam = FVector3f::ZeroVector, PrevDir = FVector3f(0.f, 0.f, -1.f);
	bool bHardCut = true;

	TArray<FSample> Now, Before;
	double Clock = 0.0, TimeNow = 0.0, TimeBefore = 0.0, StepTime = 0.0;
	float ShowAlpha = 1.f;
	bool bSamples = false;
	bool bSampledReplay = false;
	int32 StartFrames = 0;                // The first frames are cuts while the pose settles in.

	int32 SpecialWho = -1;
	int32 SpecialType = 0;
	int32 ShotMode = 0;
	int32 ShotTarget = 0;
	uint32 ShotFlags = 0;
	float ShotPitch = 0.f, ShotYaw = 0.f;
	float LastYawMode2 = 180.f;
	float PitchDrift = 0.f, YawDrift = 0.f;
	float EyeHeight = 0.f;
	float ShotRange = 0.f, ShotRange0 = 0.f;
	float LastYaw = 0.f;
	FVector3f ShotEye = FVector3f::ZeroVector, ShotDir = FVector3f(0.f, 0.f, -1.f);
	const UObject* OppClip = nullptr;
	const UObject* OwnClip = nullptr;
	bool RollFailed[2] = { false, false };
	int32 ForcedWord = 0;
	bool bResetShot = false;
	int32 HoldLoops = 0, LastHoldFrame = 0;

	bool bShake = false;
	float ShakeOff = 0.f, ShakeRate = 0.f, ShakeLimit = 0.f;
	float ShakeShown = 0.f, PrevShakeShown = 0.f;

	bool bLog = false;
	int32 LoggedMode = -2;
};

TSharedPtr<FNMCameraType> NMMakeCameraDefJam()
{
	return MakeShared<FNMCameraDefJam>();
}

void FNMCameraDefJam::Reset()
{
	using namespace NMCamDJV;
	Range = BodyFromU(U_RangeStart);
	Tilt = TiltNormal;
	Aim = FVector3f::ZeroVector;
	EasedPos = Cam = PrevCam = FVector3f(0.f, BodyFromU(77.f - U_Mat) + NM::Ring().MatZ, BodyFromU(156.f));
	EasedDir = Dir = PrevDir = FVector3f(0.f, FMath::Sin(FMath::DegreesToRadians(Tilt)), -FMath::Cos(FMath::DegreesToRadians(Tilt)));
	bCutNext = true;
	bHardCut = true;
	Now.Reset();
	Before.Reset();
	Clock = TimeNow = TimeBefore = StepTime = 0.0;
	ShowAlpha = 1.f;
	bSamples = false;
	bSampledReplay = false;
	StartFrames = 3;
	SpecialWho = -1;
	SpecialType = ShotMode = ShotTarget = 0;
	ShotFlags = 0;
	ForcedWord = 0;
	OppClip = OwnClip = nullptr;
	RollFailed[0] = RollFailed[1] = false;
	bResetShot = false;
	bShake = false;
	ShakeOff = ShakeRate = ShakeLimit = ShakeShown = PrevShakeShown = 0.f;
	LoggedMode = -2;
	bLog = FParse::Param(FCommandLine::Get(), TEXT("NMLog"));
}

void FNMCameraDefJam::ExpressInFrame(const NM::FRingFrame& From, const NM::FRingFrame& To)
{
	using namespace NMCamDJV;
	const auto Move = [&](FVector3f& P) { P = ToD(To.WorldToLocal(From.LocalToWorld(FromD(P)))); };
	const auto Turn = [&](FVector3f& V) { V = ToD(To.UnrotateDir(From.RotateDir(FromD(V)))); };
	for (FVector3f* P : { &Aim, &EasedPos, &Cam, &PrevCam, &ShotEye })
	{
		Move(*P);
	}
	for (FVector3f* V : { &EasedDir, &Dir, &PrevDir, &ShotDir })
	{
		Turn(*V);
	}
	Now.Reset();
	Before.Reset();
	bSamples = false;
}

FNMCameraPose FNMCameraDefJam::GetPose(float) const
{
	using namespace NMCamDJV;
	// The logic's Alpha means nothing here: the view is between this camera's own 1/60 s steps.
	const FVector3f E = FMath::Lerp(PrevCam, Cam, ShowAlpha);
	const FVector3f D = FMath::Lerp(PrevDir, Dir, ShowAlpha).GetSafeNormal();
	const float Lift = FMath::Lerp(PrevShakeShown, ShakeShown, ShowAlpha);
	FNMCameraPose P;
	P.Eye = FromD(E) + FVector(0.f, 0.f, Lift);
	P.Target = P.Eye + FromD(D) * 500.0;
	P.Roll = 0.f;
	P.VerticalFov = Fov;
	return P;
}

void FNMCameraDefJam::Gather(const FNMCameraContext& C, TArray<FSample>& Out) const
{
	using namespace NMCamDJV;
	Out.SetNum(C.Wrestlers.Num());
	for (int32 I = 0; I < C.Wrestlers.Num(); ++I)
	{
		// Only the height is used: NM's base jumps at anim switches while the body stays put.
		Out[I].Hip = ToD(C.Hips[I]);
		Out[I].RootY = float(NM::Frame().WorldToLocal(C.Wrestlers[I]->GetActorLocation()).Z);
	}
}

void FNMCameraDefJam::OnRenderedFrame(const FNMCameraContext& C, float DeltaSeconds)
{
	using namespace NMCamDJV;
	constexpr double H = 1.0 / 60.0;
	Clock += FMath::Min(DeltaSeconds, 0.25f);
	TArray<FSample> S;
	Gather(C, S);
	bool bRestart = !bSamples || S.Num() != Now.Num();
	bool bCutNow = false;
	// A replay's start and end are other places: cut there.
	if (C.bReplay != bSampledReplay)
	{
		bCutNow = true;
	}
	else if (C.bReplay && !bRestart)
	{
		const float Teleport = BodyFromUnits(U_ReplayJump);
		for (int32 I = 0; I < S.Num(); ++I)
		{
			bCutNow = bCutNow || FVector3f::DistSquared(S[I].Hip, Now[I].Hip) > Teleport * Teleport;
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
		bCutNext = true;
		StepTime = TimeNow;
		FixedStep(C, 1.f);
		ShowAlpha = 1.f;
		return;
	}
	while (StepTime + H <= TimeNow + 1e-6)
	{
		StepTime += H;
		PrevCam = Cam;
		PrevDir = Dir;
		PrevShakeShown = ShakeShown;
		const double Span = TimeNow - TimeBefore;
		FixedStep(C, Span > 1e-9 ? float(FMath::Clamp((StepTime - TimeBefore) / Span, 0.0, 1.0)) : 1.f);
	}
	ShowAlpha = FMath::Clamp(float((TimeNow - StepTime) / H), 0.f, 1.f);
}

void FNMCameraDefJam::Step(const FNMCameraContext& C, bool bCut)
{
	bCutNext = bCutNext || bCut;
	if (bCut)
	{
		Gather(C, Now);
		Before = Now;
		TimeBefore = TimeNow = StepTime = Clock;
		bSamples = true;
		bSampledReplay = C.bReplay;
		FixedStep(C, 1.f);
		ShowAlpha = 1.f;
	}
	if (!C.bDefJamCuts)
	{
		DropSpecials();
	}
	else
	{
		if (C.CameraWord != 0)
		{
			const int32 Focus = ((C.CameraWord >> 8) & 7) - 1, Mode = C.CameraWord & 0x3F;
			const int32 Forced = Mode >= 32 ? 5 : 1;
			const int32 Who = FMath::Clamp(Focus, 0, C.Wrestlers.Num() - 1);
			if (ForcedWord == 0 || SpecialWho != Who || SpecialType != Forced || (C.CameraWord & 0x40))
			{
				StartSpecial(C, Who, Forced);
			}
			ForcedWord = C.CameraWord;
		}
		else if (ForcedWord != 0)
		{
			ForcedWord = 0;
			SpecialWho = -1;
			bCutNext = true;
		}
	}
	if (bLog)
	{
		UE_LOG(LogNMCamera, Log, TEXT("NMCAMDJV special %d type %d who %d tilt %.2f range %.1f aim %.1f %.1f %.1f cam %.1f %.1f %.1f shake %.1f hip %.1f"),
			SpecialWho >= 0 ? ShotMode : -1, SpecialType, SpecialWho, Tilt, Range, Aim.X, Aim.Y, Aim.Z, Cam.X, Cam.Y, Cam.Z, ShakeShown, Now.Num() > 0 ? Now[0].Hip.Y - Now[0].RootY : 0.f);
	}
	const int32 LogMode = SpecialWho >= 0 ? ShotMode : -1;
	if (LogMode != LoggedMode)
	{
		LoggedMode = LogMode;
		UE_LOG(LogNMCamera, Log, TEXT("NMCAMDJV shot %d type %d who %d pitch %.1f yaw %.1f range %.1f"), LogMode, SpecialType, SpecialWho, ShotPitch, ShotYaw, ShotRange);
	}
}

void FNMCameraDefJam::DropSpecials()
{
	if (SpecialWho >= 0)
	{
		bCutNext = true;
	}
	SpecialWho = -1;
	ForcedWord = 0;
	RollFailed[0] = RollFailed[1] = false;
}

void FNMCameraDefJam::FixedStep(const FNMCameraContext& C, float W)
{
	if (C.bDefJamCuts && Dispatch(C))
	{
		RunSpecial(C);
	}
	else
	{
		FightCamera(C, W);
	}
	StepShake();
	if (bHardCut)
	{
		PrevCam = Cam;
		PrevDir = Dir;
		PrevShakeShown = ShakeShown;
		bHardCut = false;
	}
}

void FNMCameraDefJam::FightCamera(const FNMCameraContext& C, float W)
{
	using namespace NMCamDJV;
	const bool bEased = !bCutNext;
	const float Ring = RingScale();
	// The fighters' box: across, always the hips, since NM's base doesn't stay under them.
	FVector3f Lo(1e6f, 1e6f, 1e6f), Hi(-1e6f, -1e6f, -1e6f);
	bool bNearRopes = false;
	for (int32 I = 0; I < Now.Num() && I < C.Wrestlers.Num(); ++I)
	{
		const ANMWrestler* Fighter = C.Wrestlers[I];
		const FVector3f Hip = FMath::Lerp(Before[I].Hip, Now[I].Hip, W);
		const float RootY = FMath::Lerp(Before[I].RootY, Now[I].RootY, W);
		const ENMLocation Area = Fighter->GetLocationArea();
		if ((Area == ENMLocation::Floor || Area == ENMLocation::Table) && (Hip.Z < U_ZBack * Ring || Hip.Z > U_ZFront * Ring))
		{
			bNearRopes = true;
		}
		const ENMState S = Fighter->GetFighterState();
		FVector3f P = Hip;
		if (!C.bReplay && (S == ENMState::Idle || S == ENMState::Walk || S == ENMState::Run))
		{
			P.Y = RootY + BodyFromU(U_RootLift);
		}
		const float Pad = BodyFromU(U_BoxPad);
		Lo = FVector3f(FMath::Min(Lo.X, P.X), FMath::Min(Lo.Y, P.Y - Pad), FMath::Min(Lo.Z, P.Z));
		Hi = FVector3f(FMath::Max(Hi.X, P.X), FMath::Max(Hi.Y, P.Y + Pad), FMath::Max(Hi.Z, P.Z));
	}
	float NewTilt = bNearRopes ? TiltRopes : TiltNormal;
	if (bEased)
	{
		NewTilt = Tilt + (NewTilt - Tilt) * TiltEase;
	}
	Tilt = NewTilt;
	const float TiltAbs = FMath::Abs(Tilt);
	FVector3f NewAim((Lo.X + Hi.X) * 0.5f, (Lo.Y + Hi.Y) * 0.5f, Hi.Z - (Hi.Z - Lo.Z) * 0.5f * (TiltAbs / 90.f) * AimForward);
	if (bEased)
	{
		NewAim = FVector3f(Aim.X + (NewAim.X - Aim.X) * AimEaseXZ, Aim.Y + (NewAim.Y - Aim.Y) * AimEaseY, Aim.Z + (NewAim.Z - Aim.Z) * AimEaseXZ);
	}
	const float Reach = FMath::Min((Hi - NewAim).Size(), (Lo - NewAim).Size());
	const float RangeGoal = FMath::Max(FMath::Min(Reach, U_RangeMax * Ring), BodyFromU(U_RangeMin));
	if (FMath::Abs(RangeGoal - Range) >= BodyFromU(RangeDead))
	{
		Range += (RangeGoal - Range) * RangeEase;
	}
	const float HalfFov = Fov * 0.5f;
	const float Distance = Range / TanD(HalfFov);
	const float TiltRad = FMath::DegreesToRadians(Tilt);
	FVector3f Pos(NewAim.X, NewAim.Y - Distance * FMath::Sin(TiltRad), NewAim.Z + Distance * FMath::Cos(TiltRad));
	float FloorZ = Pos.Z - (Pos.Y - Lo.Y) / TanD(TiltAbs + HalfFov);
	const float FloorLimit = U_FloorZ * Ring, Wall = U_WallX * Ring;
	if (FloorZ > FloorLimit)
	{
		const float Shift = FloorZ - FloorLimit;
		NewAim.Z -= Shift;
		Pos.Z -= Shift;
		FloorZ = FloorLimit;
	}
	const float HalfWidth = (Pos.Z - FloorZ) * TanD(HalfFov) * Aspect;
	if (Pos.X + HalfWidth > Wall)
	{
		const float Shift = Wall - (Pos.X + HalfWidth);
		NewAim.X += Shift;
		Pos.X += Shift;
	}
	if (Pos.X - HalfWidth < -Wall)
	{
		const float Shift = -Wall - (Pos.X - HalfWidth);
		NewAim.X += Shift;
		Pos.X += Shift;
	}
	Aim = NewAim;
	Pos.Y = FMath::Min(Pos.Y, BodyFromU(U_MaxY - U_Mat) + NM::Ring().MatZ);
	FVector3f NewCam = Pos;
	bool bSlide = true;
	if (bEased)
	{
		const FVector3f D = (Aim - Pos).GetSafeNormal();
		if (FMath::Abs(EasedDir.Y - D.Y) >= DirSnap)
		{
			bSlide = false;
			NewCam =FVector3f(EasedPos.X + (Pos.X - EasedPos.X) * CamEaseXZ, EasedPos.Y + (Pos.Y - EasedPos.Y) * CamEaseY, EasedPos.Z + (Pos.Z - EasedPos.Z) * CamEaseXZ);
		}
	}
	EasedPos = NewCam;
	EasedDir = (Aim - NewCam).GetSafeNormal();
	Cam = NewCam;
	Dir = EasedDir;
	if (bCutNext)
	{
		bHardCut = true;
	}
	static const bool bLogSteps = FParse::Param(FCommandLine::Get(), TEXT("NMLogCam"));
	if (bLogSteps)
	{
		UE_LOG(LogNMCamera, Log, TEXT("NMCAMS %.4f cut %d near %d slide %d tilt %.4f range %.3f aim %.3f %.3f %.3f pos %.3f %.3f %.3f cam %.3f %.3f %.3f lo %.3f %.3f %.3f hi %.3f %.3f %.3f"),
			StepTime, bCutNext ? 1 : 0, bNearRopes ? 1 : 0, bSlide ? 1 : 0, Tilt, Range, Aim.X, Aim.Y, Aim.Z, Pos.X, Pos.Y, Pos.Z, Cam.X, Cam.Y, Cam.Z, Lo.X, Lo.Y, Lo.Z, Hi.X, Hi.Y, Hi.Z);
	}
	bCutNext = false;
}

int32 FNMCameraDefJam::MoveTypeOf(const ANMWrestler* W) const
{
	// Nothing writes type 3, so a plain taunt keeps the fight camera.
	switch (W->GetFighterState())
	{
	case ENMState::MoveAttacker:
	case ENMState::Dive:
		return 1;
	case ENMState::HoldAttacker:
		return 2;
	case ENMState::Taunt:
		return W->IsSpiritFull() || W->IsSpecial() ? 4 : 0;
	default:
		return 0;
	}
}

float FNMCameraDefJam::HealthShare(const ANMWrestler* W) const
{
	const ANMWrestler* O = W->GetOpponent();
	const float A = W->GetMaxHealth() > 0.f ? W->GetCondition() / W->GetMaxHealth() : 1.f;
	const float B = O && O->GetMaxHealth() > 0.f ? O->GetCondition() / O->GetMaxHealth() : 1.f;
	return FMath::Clamp(FMath::Min(A, B), 0.f, 1.f);
}

int32 FNMCameraDefJam::RollType(const ANMWrestler* W, int32 Type) const
{
	if (W->GetLocationArea() == ENMLocation::Floor || W->GetLocationArea() == ENMLocation::Table)
	{
		return 0;
	}
	const float Share = HealthShare(W);
	float P = 0.f;
	if (Type == 1)
	{
		P = (1.f - Share) * 0.35f + (FNMAISense::CameraMoveDamage(W) - 8.f) / 47.f * 0.7f;
	}
	else
	{
		P = (1.f - Share) * 0.25f + (35.f - (Share * 50.f - 15.f)) / 35.f * 0.8f;
	}
	return NMCamDJV::Roll(P) ? Type : 0;
}

void FNMCameraDefJam::StartSpecial(const FNMCameraContext& C, int32 Who, int32 Type)
{
	SpecialWho = Who;
	SpecialType = Type;
	ShotFlags = 0;
	LastYawMode2 = 180.f;
	YawDrift = 0.f;
	HoldLoops = LastHoldFrame = 0;
	const ANMWrestler* W = C.Wrestlers[Who];
	OwnClip = W->GetCurAnim().Get();
	const ANMWrestler* O = W->GetOpponent();
	OppClip = O ? O->GetCurAnim().Get() : nullptr;
}

bool FNMCameraDefJam::Dispatch(const FNMCameraContext& C)
{
	const bool bMoveShots = C.bMoveCams && !C.bWideCamera && !C.bHudLocked && !C.bReplay;
	if (ForcedWord != 0)
	{
		return SpecialWho >= 0;
	}
	if (SpecialWho < 0 || !C.Wrestlers.IsValidIndex(SpecialWho))
	{
		SpecialWho = -1;
		if (!bMoveShots)
		{
			return false;
		}
		for (int32 I = 0; I < C.Wrestlers.Num() && I < 2; ++I)
		{
			const ANMWrestler* W = C.Wrestlers[I];
			const int32 Type = MoveTypeOf(W);
			if (Type == 0)
			{
				RollFailed[I] = false;
				continue;
			}
			int32 Got = 0;
			if (Type >= 3)
			{
				Got = Type;
			}
			else if (!RollFailed[I])
			{
				Got = RollType(W, Type);
				RollFailed[I] = Got == 0;
			}
			if (Got != 0)
			{
				StartSpecial(C, I, Got);
				return true;
			}
		}
		return false;
	}
	const ANMWrestler* W = C.Wrestlers[SpecialWho];
	const ANMWrestler* O = W->GetOpponent();
	const int32 Type = bMoveShots ? MoveTypeOf(W) : 0;
	if (Type == 0)
	{
		if (bMoveShots && !(ShotFlags & 0x10) && O && OppClip == O->GetCurAnim().Get())
		{
			return true;
		}
		SpecialWho = -1;
		bCutNext = true;
		bHardCut = true;
		return false;
	}
	if (Type != SpecialType)
	{
		SpecialType = Type;
		ShotFlags = 0;
		return true;
	}
	const UObject* Clip = W->GetCurAnim().Get();
	if (Clip != OwnClip)
	{
		OwnClip = Clip;
		OppClip = O ? O->GetCurAnim().Get() : nullptr;
	}
	if (Type == 2)
	{
		const int32 F = W->GetShownFrame();
		if (F < LastHoldFrame && (++HoldLoops & 1) == 0)
		{
			bResetShot = true;
		}
		LastHoldFrame = F;
	}
	return true;
}

FVector3f FNMCameraDefJam::BoneD(const ANMWrestler* W, const TCHAR* Bone) const
{
	const USkeletalMeshComponent* Mesh = W->GetBodyMesh();
	return NMCamDJV::ToD(NM::Frame().WorldToLocal(Mesh && Mesh->GetBoneIndex(Bone) != INDEX_NONE ? FVector(Mesh->GetBoneLocation(Bone)) : W->GetFocusPoint()));
}

float FNMCameraDefJam::FacingD(const ANMWrestler* W) const
{
	// UE yaw y in D is (cos y, -sin y): atan2(x, z) = y + 90.
	return NMCamDJV::Wrap(W->GetPresentedYaw() - NM::Frame().YawDeg + 90.f);
}

void FNMCameraDefJam::YawLimits(const FVector3f& P, float& OutLo, float& OutHi) const
{
	using namespace NMCamDJV;
	const float Corner = U_Corner * RingScale();
	const float Margin = Fov * 0.5f + 10.f;
	const float A = FMath::RadiansToDegrees(FMath::Atan2(-Corner - P.X, Corner - P.Z));
	const float B = FMath::RadiansToDegrees(FMath::Atan2(Corner - P.X, Corner - P.Z));
	OutHi = Wrap(A - Margin + 180.f);
	OutLo = Wrap(B + Margin + 180.f);
}

void FNMCameraDefJam::ClampYawToLimits(const FVector3f& P)
{
	float Lo, Hi;
	YawLimits(P, Lo, Hi);
	ShotYaw = FMath::Max(Lo, ShotYaw);
	ShotYaw = FMath::Min(Hi, ShotYaw);
}

float FNMCameraDefJam::PickYawExcluding(float Lo, float Hi, float ArcLo, float ArcHi) const
{
	float A = Lo, B = Hi;
	float F2 = ArcHi, F3 = ArcLo, F4 = ArcHi;
	if (F2 < F3)
	{
		if (A < F2)
		{
			A = F2;
			F3 = ArcLo;
			F4 = ArcHi;
		}
	}
	F2 = F3;
	if (F4 < F3)
	{
		if (F3 < B)
		{
			B = F3;
			F4 = ArcHi;
			F2 = ArcLo;
		}
	}
	if (B <= F4 || F4 <= A)
	{
		if (F2 < B && A < F2)
		{
			B = F2;
		}
	}
	else if (F2 <= A || B <= F2)
	{
		if (A < F4 && F4 < B)
		{
			A = F4;
		}
	}
	else if (NMCamDJV::Roll(0.5f))
	{
		B = ArcLo;
	}
	else
	{
		A = ArcHi;
	}
	return (B - A) * FMath::FRand() + A;
}

float FNMCameraDefJam::PickYaw(const FNMCameraContext& C)
{
	using namespace NMCamDJV;
	const ANMWrestler* T = C.Wrestlers[ShotTarget];
	const FVector3f Root = BoneD(T, TEXT("pelvis"));
	float Lo, Hi;
	YawLimits(Root, Lo, Hi);
	switch (ShotMode)
	{
	case 1:
	{
		const float F = FacingD(T);
		LastYaw = PickYawExcluding(Lo, Hi, Wrap(F - 30.f), Wrap(F + 30.f));
		return LastYaw;
	}
	case 2:
	{
		float Y = 0.f;
		for (int32 Try = 0; Try < 32; ++Try)
		{
			Y = (Hi - Lo) * FMath::FRand() + Lo;
			if (FMath::Abs(Wrap(LastYawMode2 - Y)) >= 30.f)
			{
				break;
			}
		}
		LastYawMode2 = Y;
		const float Drift = float(Rnd(80) - 40) / 1000.f;
		YawDrift = Drift + (Drift >= 0.f ? 0.03f : -0.03f);
		return Y;
	}
	case 4:
	case 5:
	{
		const float F = FacingD(T);
		if (F < Lo || Hi < F)
		{
			return F < 0.f ? Lo + 10.f : Hi - 10.f;
		}
		const float A = FMath::Max(Lo, F - 45.f), B = FMath::Min(Hi, F + 45.f);
		return (B - A) * FMath::FRand() + A;
	}
	case 6:
		return (Hi - Lo) * FMath::FRand() + Lo;
	default:
		LastYaw = PickYawExcluding(Lo, Hi, Wrap(LastYaw - 45.f), Wrap(LastYaw + 45.f));
		return LastYaw;
	}
}

float FNMCameraDefJam::PickPitch()
{
	switch (ShotMode)
	{
	case 0:
	case 1:
		return FMath::Sin(FMath::DegreesToRadians(float(NMCamDJV::Rnd(90) + 90))) * 25.f - 5.f;
	case 2:
	{
		const float Drift = float(NMCamDJV::Rnd(80) - 40) / 1000.f;
		PitchDrift = Drift + (Drift >= 0.f ? 0.03f : -0.03f);
		return float(-(NMCamDJV::Rnd(20) + 10));
	}
	default:
		return float(NMCamDJV::Rnd(30) - 15);
	}
}

float FNMCameraDefJam::PickRange(const FNMCameraContext& C) const
{
	using namespace NMCamDJV;
	const ANMWrestler* W = C.Wrestlers[SpecialWho];
	const float Share = HealthShare(W);
	switch (ShotMode)
	{
	case 2:
		return BodyFromU(Share * 5.f + 30.f + float(Rnd(2000) - 1000) / 1000.f);
	case 4:
	case 5:
		return BodyFromU(20.f + float(Rnd(2000) - 1000) / 1000.f);
	case 6:
		return BodyFromU(45.f + float(Rnd(10000) - 5000) / 1000.f);
	default:
		return BodyFromU(Share * 15.f + 35.f + float(Rnd(4000) - 2000) / 1000.f);
	}
}

void FNMCameraDefJam::FocusAndEye(const FNMCameraContext& C, FVector3f& OutFocus, FVector3f& OutEye) const
{
	using namespace NMCamDJV;
	const ANMWrestler* T = C.Wrestlers[ShotTarget];
	const ANMWrestler* O = T->GetOpponent() ? T->GetOpponent() : T;
	const float Base = NM::Ring().MatZ - BodyFromU(U_Mat);
	const bool bFloor = T->GetLocationArea() == ENMLocation::Floor || T->GetLocationArea() == ENMLocation::Table;
	if (ShotMode == 2)
	{
		OutFocus = BoneD(T, TEXT("neck"));
	}
	else if (ShotMode == 4 || ShotMode == 5)
	{
		OutFocus = BoneD(T, TEXT("head"));
		OutFocus.Y -= BodyFromU(2.f);
	}
	else if (ShotMode == 6)
	{
		OutFocus = FMath::Lerp(BoneD(T, TEXT("pelvis")), BoneD(O, TEXT("pelvis")), 0.3f);
	}
	else
	{
		OutFocus = FMath::Lerp(BoneD(T, TEXT("head")), BoneD(O, TEXT("pelvis")), 0.5f);
	}
	OutEye = OutFocus + Orbit(ShotMode == 6 ? 0.f : ShotPitch, ShotYaw, ShotRange);
	if (ShotMode == 6)
	{
		OutEye.Y = EyeHeight;
		return;
	}
	const float MinY = (ShotMode >= 4 && bFloor ? BodyFromU(U_EyeFloorOut) : BodyFromU(U_EyeFloorRing)) + Base;
	OutEye.Y = FMath::Max(OutEye.Y, MinY);
}

void FNMCameraDefJam::DriftRange(const FNMCameraContext& C)
{
	using namespace NMCamDJV;
	const ANMWrestler* T = C.Wrestlers[ShotTarget];
	const ANMWrestler* O = T->GetOpponent() ? T->GetOpponent() : T;
	const float A = YawTo(ShotEye, BoneD(T, TEXT("head"))), B = YawTo(ShotEye, BoneD(O, TEXT("pelvis")));
	const float Spread = FMath::Abs(Wrap(A - B)) - Fov;
	if (Spread > 0.f)
	{
		ShotRange += BodyFromU(Spread / 5.f * 0.2f);
	}
	else if (ShotRange > ShotRange0)
	{
		ShotRange += BodyFromU(Spread / 20.f);
	}
}

void FNMCameraDefJam::InitShot(const FNMCameraContext& C)
{
	using namespace NMCamDJV;
	switch (SpecialType)
	{
	case 2: ShotMode = 2; break;
	case 3: ShotMode = 4; break;
	case 4: ShotMode = 5; ShotFlags |= 0x10; break;
	case 5: ShotMode = 6; ShotFlags |= 0x10; break;
	default: ShotMode = Roll(bResetShot ? 0.f : 0.9f) ? 1 : 0; break;
	}
	ShotTarget = SpecialWho;
	ShotPitch = PickPitch();
	ShotRange = ShotRange0 = PickRange(C);
	ShotYaw = PickYaw(C);
	if (ShotMode == 6)
	{
		EyeHeight = BodyFromU((1.f - FMath::Sin(FMath::DegreesToRadians(float(Rnd(90))))) * 20.f + U_EyeFloorRing - U_Mat) + NM::Ring().MatZ;
	}
	FVector3f Focus;
	FocusAndEye(C, Focus, ShotEye);
	if (ShotMode != 4 && ShotMode != 5)
	{
		ClampYawToLimits(ShotEye);
		FocusAndEye(C, Focus, ShotEye);
	}
	ShotDir = (Focus - ShotEye).GetSafeNormal();
	ShotFlags |= 1;
	bResetShot = false;
	bHardCut = true;
}

void FNMCameraDefJam::RunSpecial(const FNMCameraContext& C)
{
	using namespace NMCamDJV;
	if (!(ShotFlags & 1) || bResetShot)
	{
		InitShot(C);
	}
	else
	{
		FVector3f Focus, Want;
		FocusAndEye(C, Focus, Want);
		switch (ShotMode)
		{
		case 2:
			ShotEye = FMath::Lerp(ShotEye, Want, 0.05f);
			ShotDir = FMath::Lerp(ShotDir, (Focus - ShotEye).GetSafeNormal(), 0.1f).GetSafeNormal();
			ClampYawToLimits(Want);
			ShotPitch += PitchDrift;
			ShotYaw = Wrap(ShotYaw + YawDrift);
			break;
		case 4:
		case 5:
			ShotDir = FMath::Lerp(ShotDir, (Focus - ShotEye).GetSafeNormal(), 0.1f).GetSafeNormal();
			break;
		case 6:
			ShotEye = FMath::Lerp(ShotEye, Want, 0.04f);
			ShotDir = FMath::Lerp(ShotDir, (Focus - ShotEye).GetSafeNormal(), 0.25f).GetSafeNormal();
			ClampYawToLimits(Want);
			break;
		default:
			ShotEye = FMath::Lerp(ShotEye, Want, 0.04f);
			ShotDir = FMath::Lerp(ShotDir, (Focus - ShotEye).GetSafeNormal(), 0.25f).GetSafeNormal();
			ClampYawToLimits(Want);
			DriftRange(C);
			break;
		}
	}
	Cam = ShotEye;
	Dir = ShotDir;
	bCutNext = true;
}

bool FNMCameraDefJam::OnCameraShakeNotify(float Damage)
{
	// The game fires this on a victim clip's impact frame; here an anim's CameraShake notify does.
	ShakeOff = Damage / 60.f * -4.f - 1.f;
	ShakeLimit = -(ShakeOff * 0.7f);
	ShakeRate = -(ShakeOff * 0.5f);
	bShake = true;
	UE_LOG(LogNMCamera, Log, TEXT("NMCAMDJV shake notify damage %.1f"), Damage);
	return true;
}

void FNMCameraDefJam::StepShake()
{
	if (!bShake)
	{
		ShakeShown = 0.f;
		return;
	}
	ShakeOff += ShakeRate;
	if (FMath::Abs(ShakeLimit) <= FMath::Abs(ShakeOff))
	{
		ShakeOff = ShakeLimit * 0.7f;
		ShakeRate = -(ShakeRate * 0.7f);
		ShakeLimit = -ShakeOff;
	}
	ShakeShown = BodyFromU(ShakeOff);
	if (FMath::Abs(ShakeLimit) < 0.1f)
	{
		bShake = false;
		ShakeOff = 0.f;
	}
}
