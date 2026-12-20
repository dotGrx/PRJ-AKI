// WWF No Mercy's match camera (func_800E38A4) and its move cameras (Docs/PRJAKI_Cameras.md). It never yaws: it sits on the hard-camera
// side, slides with the wrestlers' midpoint and zooms with their separation.

#include "Camera/NMCameraType.h"
#include "FX/NMMatchFxData.h"
#include "Backstage/NMAreaCamera.h"
#include "Core/NMData.h"
#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMAnimNotifies.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"

namespace
{
	const UNMMoveCamerasData& Cams() { return UNMMoveCamerasData::Get(); }
	float AtF(const TArray<float>& L, int32 I) { return L.IsValidIndex(I) ? L[I] : 0.f; }

	// The UE world is NM's drawn space (UE X = -game x); logic space is NM's (x, height, z), yaw 0 = +z, 90 = +x.
	FVector ToLogic(const FVector& Ue) { return FVector(-Ue.X, Ue.Z, Ue.Y); }
	FVector FromLogic(const FVector& L) { return FVector(-L.X, L.Z, L.Y); }
	/** Internal-space yaw of the eye from the target; logic psi = this + 180. */
	float CYawOf(const FVector& UeEye, const FVector& UeTarget)
	{
		float Y = FMath::RadiansToDegrees(FMath::Atan2(UeEye.X - UeTarget.X, -(UeEye.Y - UeTarget.Y)));
		return Y < 0.f ? Y + 360.f : Y;
	}
	bool InsideRing(const FVector& L) { return FMath::Abs(L.X) < NM::Ring().SkirtPlane && FMath::Abs(L.Z) < NM::Ring().SkirtPlane; }
	float SignNM(float V) { return V > 0.f ? 1.f : -1.f; }
	float SinD(float Deg) { return FMath::Sin(FMath::DegreesToRadians(Deg)); }
	float CosD(float Deg) { return FMath::Cos(FMath::DegreesToRadians(Deg)); }
	/** Uses the rendered body, so the replayed one during an instant replay. */
	float LogicFacing(const ANMWrestler* W) { return W->GetPresentedYaw() - NM::Frame().YawDeg - 90.f; }
}

class FNMCameraNoMercy : public FNMCameraType
{
public:
	FNMCameraNoMercy() { Reset(); }
	virtual const TCHAR* GetName() const override { return TEXT("WWF No Mercy"); }
	virtual const TCHAR* GetId() const override { return TEXT("nm"); }
	virtual void Reset() override;
	virtual bool ResetForAreaChange() override;
	virtual void Step(const FNMCameraContext& C, bool bCut) override;
	virtual FNMCameraPose GetPose(float Alpha) const override;
	virtual void ExpressInFrame(const NM::FRingFrame& From, const NM::FRingFrame& To) override;

private:
	static int32 CameraRequest(const ANMWrestler* W);
	void UpdateRunStrikeFlags(const TArray<ANMWrestler*>& Ws);
	/** S2 = OR of the wrestlers' requests. */
	void StepNormal(const FNMCameraContext& C, int32 S2, bool bCut, FVector& OutEye, FVector& OutTarget, bool& bOutDeadZone);
	/** func_800E28C0 */
	void StepWide(const TArray<FVector>& Hips, const FNMAreaCamera* Area = nullptr);
	/** func_800E30D8 */
	void StepArea(const TArray<FVector>& Hips, const FNMAreaCamera& Area);
	/** func_800E4B60 */
	void StepCinematic(const TArray<FVector>& Hips, int32 Mode, int32 Focus, float FocusFacing, bool bEnter, bool bCut,
		FVector& OutEye, FVector& OutTarget);

	float VerticalFov = 33.f;
	float Zoom = 2.f;
	FVector Eye = FVector::ZeroVector, Target = FVector::ZeroVector;
	FVector GoalEye = FVector::ZeroVector, GoalTarget = FVector::ZeroVector;
	FVector PrevEye = FVector::ZeroVector, PrevTarget = FVector::ZeroVector;
	bool bHasState = false;

	float WideZoom = 16.f;
	bool bWasCinematic = false;
	int32 CineMode = 0;
	int32 Shot = 0;
	int32 Cycle = 0;
	bool bLowOrbit = false;
	float ShotYaw = 0.f;
	float RollTarget = 0.f, Roll = 0.f;
	float PrevRoll = 0.f;
	int32 AngleMode = 0;                   // 0 / 19 = plain framing.
	int32 AnglePick = 0;
	bool bAngleLatch = false;
	int32 AngleTimer = 0;
	float AngleYaw = 0.f;
	TArray<ENMState> LastState;
	float CineBaseY = 0.f;
	TArray<bool> RunStrikeFlag;
	int32 LoggedMode = -1, LoggedShot = -1, LoggedAngle = -1;
	bool bHudLockedNow = false;
	bool bReplayNow = false;
	bool bAreaGoals = false;
};

TSharedPtr<FNMCameraType> NMMakeCameraNoMercy()
{
	return MakeShared<FNMCameraNoMercy>();
}

void FNMCameraNoMercy::Reset()
{
	Zoom = 2.f;
	Eye = Target = GoalEye = GoalTarget = PrevEye = PrevTarget = FVector::ZeroVector;
	bHasState = false;
	WideZoom = 16.f;
	bWasCinematic = false;
	CineMode = Shot = Cycle = 0;
	bLowOrbit = false;
	ShotYaw = 0.f;
	RollTarget = Roll = PrevRoll = 0.f;
	AngleMode = AnglePick = AngleTimer = 0;
	AngleYaw = 0.f;
	bAngleLatch = false;
	LastState.Reset();
	RunStrikeFlag.Reset();
	LoggedMode = LoggedShot = LoggedAngle = -1;
	bAreaGoals = false;
}

bool FNMCameraNoMercy::ResetForAreaChange()
{
	// NM's reset at an area rebuild; the new area's camera eases from there.
	Reset();
	Eye = GoalEye = PrevEye = FVector(0.f, 400.f, 400.f);
	Target = GoalTarget = PrevTarget = FVector::ZeroVector;
	bHasState = true;
	return true;
}

void FNMCameraNoMercy::ExpressInFrame(const NM::FRingFrame& From, const NM::FRingFrame& To)
{
	for (FVector* V : { &Eye, &Target, &GoalEye, &GoalTarget, &PrevEye, &PrevTarget })
	{
		*V = To.WorldToLocal(From.LocalToWorld(*V));
	}
}

FNMCameraPose FNMCameraNoMercy::GetPose(float Alpha) const
{
	FNMCameraPose P;
	P.Eye = FMath::Lerp(PrevEye, Eye, Alpha);
	P.Target = FMath::Lerp(PrevTarget, Target, Alpha);
	P.Roll = FMath::Lerp(PrevRoll, Roll, Alpha);
	P.VerticalFov = VerticalFov;
	return P;
}

int32 FNMCameraNoMercy::CameraRequest(const ANMWrestler* W)
{
	return NMNotifies::EventValueAt(W->GetCurAnim().Get(), ENMEvent::Camera, W->GetShownFrame());
}

void FNMCameraNoMercy::UpdateRunStrikeFlags(const TArray<ANMWrestler*>& Ws)
{
	LastState.SetNumZeroed(Ws.Num());
	RunStrikeFlag.SetNumZeroed(Ws.Num());
	for (int32 i = 0; i < Ws.Num(); ++i)
	{
		const ANMWrestler* W = Ws[i];
		const ENMState S = W->GetFighterState();
		if (S != ENMState::Strike)
		{
			RunStrikeFlag[i] = false;
		}
		else if (LastState[i] == ENMState::Run)
		{
			bool bFlag = !RunStrikeFlag.Contains(true);
			const ANMWrestler* O = W->GetOpponent();
			bFlag &= O != nullptr && O->GetRing() == W->GetRing();
			if (bFlag)
			{
				const ENMLocation A = W->GetLocationArea(), B = O->GetLocationArea();
				bFlag = (A == ENMLocation::Ring && (B == ENMLocation::Ring || B == ENMLocation::Apron))
					|| (A == ENMLocation::Floor && B == ENMLocation::Floor);
			}
			if (bFlag)
			{
				int32 DownFrom = 255;
				bFlag = !(NMNotifies::FindEvent(O->GetCurAnim().Get(), ENMEvent::DownFrame, DownFrom) && FMath::Max(O->GetShownFrame(), 1) >= DownFrom);
			}
			if (bFlag)
			{
				const FVector2D D = O->GetPelvisGround() - W->GetPelvisGround();
				const float ToOpponent = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
				bFlag = D.Size() <= 200.f && FMath::Abs(FMath::FindDeltaAngleDegrees(W->GetFacing(), ToOpponent)) < NM::AngleToDeg(0x72);
			}
			RunStrikeFlag[i] = bFlag;
		}
		LastState[i] = S;
	}
}

void FNMCameraNoMercy::Step(const FNMCameraContext& C, bool bCut)
{
	VerticalFov = C.Config->CameraVerticalFOV;
	const TArray<ANMWrestler*>& Ws = C.Wrestlers;
	const TArray<FVector>& Hips = C.Hips;
	UpdateRunStrikeFlags(Ws);

	// func_800E2344: the first wrestler whose request is not 0 or 8..11 gets the cinematic camera; a match-loop camera word overrides requests.
	const int32 Word = C.CameraWord;
	bHudLockedNow = C.bHudLocked;
	bReplayNow = C.bReplay;
	int32 Mode = 0, Focus = -1, S2 = 0;
	int32 Req[2] = { 0, 0 };
	// A cage never takes move cameras or the winner camera.
	if (Word != 0 && !(C.bCage && !C.bReplay))
	{
		Mode = Word & 0x3F;
		Focus = ((Word >> 8) & 7) - 1;
		if (C.Slots.Num() == Ws.Num() && Ws.Num() > 2)
		{
			Focus = C.Slots.IndexOfByKey(Focus);
		}
	}
	for (int32 i = 0; i < Ws.Num(); ++i)
	{
		const int32 V = (C.bMoveCams && !C.bCage) ? CameraRequest(Ws[i]) : 0;
		if (i < 2)
		{
			Req[i] = V;
		}
		S2 |= V;
		// With more than two bodies only a legal body against a legal target brings a cinematic.
		const bool bLegalPair = Ws.Num() <= 2 || (Ws[i] && Ws[i]->IsLegal() && Ws[i]->GetOpponent() && Ws[i]->GetOpponent()->IsLegal());
		if (Word == 0 && Mode == 0 && V != 0 && (V < 8 || V > 11) && bLegalPair)
		{
			Mode = V + 19;
			Focus = i;
		}
	}
	const bool bWordNewShot = (Word & 0x40) != 0, bWordCut = (Word & 0x80) != 0;
	FVector NewEye, NewTarget;
	bool bDeadZone = false;
	TArray<FVector> InHips;
	if (C.bRumble)
	{
		for (int32 i = 0; i < Hips.Num(); ++i)
		{
			if (!C.Lost.IsValidIndex(i) || !C.Lost[i] || C.bCountAll)
			{
				InHips.Add(Hips[i]);
			}
		}
	}
	if ((C.bThreeWay ? InHips.Num() : Hips.Num()) >= 3 && Mode < 32)
	{
		Mode = 0;
	}
	const bool bRumbleWide = C.bRumble && InHips.Num() >= 3;
	if (C.AreaCam && !(bReplayNow && Mode >= 20))
	{
		if (C.AreaCam->Form == ENMAreaCameraForm::RingWide)
		{
			StepWide(Hips, C.AreaCam);
		}
		else
		{
			StepArea(Hips, *C.AreaCam);
		}
		NewEye = GoalEye;
		NewTarget = GoalTarget;
		RollTarget = 0.f;
		bWasCinematic = false;
		Mode = 0;
	}
	else if (!C.bCage && (((C.bForceWide || bRumbleWide) && !bReplayNow && Mode < 32) || (C.bWideCamera && !bReplayNow && Mode < 32)))
	{
		StepWide((bRumbleWide || C.bThreeWay) && !C.bFrameAll && InHips.Num() > 0 ? InHips : Hips);
		NewEye = GoalEye;
		NewTarget = GoalTarget;
		RollTarget = 0.f;
		bWasCinematic = false;
		Mode = 0;
	}
	else if (Mode >= 20 && Focus >= 0 && Focus < Ws.Num())
	{
		bCut = bCut || bWordCut;
		CineBaseY = Ws[Focus]->GetEntryHeight();
		StepCinematic(Hips, Mode, Focus, LogicFacing(Ws[Focus]), !bWasCinematic || bWordNewShot, bCut, NewEye, NewTarget);
		bWasCinematic = true;
	}
	else if (C.bRumble && InHips.Num() == 2 && Hips.Num() > 2)
	{
		FNMCameraContext Two = C;
		Two.Wrestlers.Reset();
		Two.Hips.Reset();
		for (int32 i = 0; i < Hips.Num(); ++i)
		{
			if (!C.Lost[i])
			{
				Two.Wrestlers.Add(Ws[i]);
				Two.Hips.Add(Hips[i]);
			}
		}
		StepNormal(Two, S2, bCut, NewEye, NewTarget, bDeadZone);
		RollTarget = 0.f;
		bWasCinematic = false;
	}
	else
	{
		StepNormal(C, S2, bCut, NewEye, NewTarget, bDeadZone);
		RollTarget = 0.f;
		bWasCinematic = false;
	}
	PrevRoll = Roll;
	Roll += (RollTarget - Roll) * 0.1f;
	if (FMath::Abs(Roll) < 0.1f)
	{
		Roll = 0.f;
	}

	PrevEye = Eye;
	PrevTarget = Target;
	if (bCut || !bHasState)
	{
		Eye = GoalEye = PrevEye = NewEye;
		Target = GoalTarget = PrevTarget = NewTarget;
		bHasState = true;
	}
	else
	{
		// Dead zone: in angle modes 0..3 goals move only for changes of 80+.
		if (!bDeadZone || FVector::Dist(NewEye, GoalEye) >= C.Config->CameraDeadZone || FVector::Dist(NewTarget, GoalTarget) >= C.Config->CameraDeadZone)
		{
			GoalEye = NewEye;
			GoalTarget = NewTarget;
		}
		const float EaseK = C.Config->CameraEase;
		auto Ease = [EaseK](FVector& V, const FVector& Goal)
		{
			for (int32 i = 0; i < 3; ++i)
			{
				const float Step = (Goal[i] - V[i]) * EaseK;
				V[i] = FMath::Abs(Step) < 0.1f ? Goal[i] : V[i] + Step;
			}
		};
		Ease(Eye, GoalEye);
		Ease(Target, GoalTarget);
	}

	const int32 LogShot = Mode >= 20 ? Shot : 0;
	if (Mode != LoggedMode || LogShot != LoggedShot || AngleMode != LoggedAngle)
	{
		LoggedMode = Mode;
		LoggedShot = LogShot;
		LoggedAngle = AngleMode;
		UE_LOG(LogNMCamera, Log, TEXT("NMCAM mode %d shot %d angle %d focus %d req %d %d cycle %d roll %.0f low %d"),
			Mode, LogShot, AngleMode, Focus, Req[0], Req[1], Cycle, RollTarget, bLowOrbit ? 1 : 0);
	}
}

void FNMCameraNoMercy::StepWide(const TArray<FVector>& Hips, const FNMAreaCamera* Area)
{
	float MinX = 0.f, MaxX = 0.f, MinZ = 0.f, MaxZ = 0.f, AvgY = 0.f;
	bool bFirst = true;
	for (const FVector& H : Hips)
	{
		const float X = float(H.X), Z = float(H.Y);
		MinX = bFirst ? X : FMath::Min(MinX, X);
		MaxX = bFirst ? X : FMath::Max(MaxX, X);
		MinZ = bFirst ? Z : FMath::Min(MinZ, Z);
		MaxZ = bFirst ? Z : FMath::Max(MaxZ, Z);
		AvgY += float(H.Z);
		bFirst = false;
	}
	AvgY /= float(FMath::Max(1, Hips.Num()));
	float CX = (MaxX + MinX) * 0.5f;
	float CZ = -(MaxZ + MinZ) * 0.5f;
	float ZoomGoal = FMath::Max(FMath::Abs(MaxX - MinX) * 1.4f, FMath::Abs(MaxZ - MinZ)) * 0.01f;
	const float Reset = Area ? Area->WideZoomReset : 9.f;
	if (ZoomGoal >= Reset && CZ >= (Area ? -280.f : -NM::Ring().SkirtPlane))
	{
		AvgY = 150.f;
		ZoomGoal = 14.f;
		CX = 0.f;
		CZ = 0.f;
	}
	WideZoom -= (WideZoom - ZoomGoal) * 0.1f;
	float EyeZ = CZ + 400.f + WideZoom * (Area ? Area->WideEyeBackPerZoom : 100.f);
	float EyeY = WideZoom * 40.f + 300.f;
	if (Area)
	{
		if (Area->bClampX)
		{
			CX = FMath::Clamp(CX, Area->ClampXMin, Area->ClampXMax);
		}
		if (EyeZ < Area->WideEyeBackMin)
		{
			EyeZ = Area->WideEyeBackFloor;
		}
		EyeY = WideZoom * Area->WideEyeHeightPerZoom + Area->WideEyeHeight;
	}
	const FVector2D EyeNow(Eye.X, -Eye.Y), TargetNow(Target.X, -Target.Y);
	if (FVector2D::Distance(EyeNow, FVector2D(CX, EyeZ)) >= 80.0 || FVector2D::Distance(TargetNow, FVector2D(CX, CZ)) >= 40.0)
	{
		GoalEye = FVector(CX, -EyeZ, EyeY);
		GoalTarget.X = CX;
		GoalTarget.Y = -CZ;
	}
	const float TargetY = AvgY + WideZoom * (Area ? Area->WideTargetPerZoom : -10.f);
	if (FMath::Abs(float(Target.Z) - TargetY) >= 40.f)
	{
		GoalTarget.Z = TargetY;
	}
}

void FNMCameraNoMercy::StepArea(const TArray<FVector>& Hips, const FNMAreaCamera& A)
{
	float MinX = 0.f, MaxX = 0.f, MinZ = 0.f, MaxZ = 0.f, AvgY = 0.f;
	bool bFirst = true;
	for (const FVector& H : Hips)
	{
		const float X = float(H.X), Z = float(H.Y);
		MinX = bFirst ? X : FMath::Min(MinX, X);
		MaxX = bFirst ? X : FMath::Max(MaxX, X);
		MinZ = bFirst ? Z : FMath::Min(MinZ, Z);
		MaxZ = bFirst ? Z : FMath::Max(MaxZ, Z);
		AvgY += float(H.Z);
		bFirst = false;
	}
	AvgY /= float(FMath::Max(1, Hips.Num()));
	float CX = (MaxX + MinX) * 0.5f;
	const float TZ = -(MaxZ + MinZ) * 0.5f;
	const float DX = FMath::Abs(MaxX - MinX), DZ = FMath::Abs(MaxZ - MinZ), M = FMath::Max(DX, DZ);
	float EyeY = 0.f, EyeZ = 0.f, TgtY = AvgY;
	switch (A.Form)
	{
	case ENMAreaCameraForm::StageArea:
		if (DX < DZ)
		{
			EyeY = AvgY + A.EyeHeight + M * A.EyeHeightPerSpreadNear;
			EyeZ = (A.EyeBack - MinZ) + DZ * A.EyeBackPerDzNear;
		}
		else
		{
			EyeY = AvgY + A.EyeHeight + M * A.EyeHeightPerSpreadWide;
			EyeZ = (A.EyeBack - MinZ) + DX * A.EyeBackPerDx;
		}
		break;
	case ENMAreaCameraForm::Hallway:
		EyeY = AvgY + A.EyeHeight + DZ * A.EyeHeightPerDz;
		TgtY = AvgY + A.TargetHeight + DZ * A.TargetHeightPerDz;
		EyeZ = (DZ * A.EyeBackPerDz + A.EyeBack) - MinZ;
		break;
	default:
		EyeZ = (A.EyeBack - MinZ) + DX * A.EyeBackPerDx;
		EyeY = AvgY + A.EyeHeight + DZ * A.EyeHeightPerDz;
		TgtY = AvgY + A.TargetHeight;
		break;
	}
	if (A.bClampX)
	{
		CX = FMath::Clamp(CX, A.ClampXMin, A.ClampXMax);
	}
	// The target z's test uses the farthest hip, not the middle, as NM does.
	FVector GE(GoalEye.X, GoalEye.Z, -GoalEye.Y), GT(GoalTarget.X, GoalTarget.Z, -GoalTarget.Y);
	if (!bAreaGoals || FMath::Abs(GT.X - CX) > A.GoalStepXY)
	{
		GE.X = CX;
		GT.X = CX;
	}
	if (!bAreaGoals || FMath::Abs(GT.Y - TgtY) > A.GoalStepXY)
	{
		GT.Y = TgtY;
	}
	if (!bAreaGoals || FMath::Abs(GT.Z + MaxZ) > A.GoalStepZ)
	{
		GT.Z = TZ;
	}
	if (!bAreaGoals || FMath::Abs(GE.Y - EyeY) > A.GoalStepXY)
	{
		GE.Y = EyeY;
	}
	if (!bAreaGoals || FMath::Abs(GE.Z - EyeZ) > A.GoalStepZ)
	{
		GE.Z = EyeZ;
	}
	bAreaGoals = true;
	GoalEye = FVector(GE.X, -GE.Z, GE.Y);
	GoalTarget = FVector(GT.X, -GT.Z, GT.Y);
}

void FNMCameraNoMercy::StepNormal(const FNMCameraContext& C, int32 S2, bool bCut, FVector& OutEye, FVector& OutTarget, bool& bOutDeadZone)
{
	const TArray<FVector>& Hips = C.Hips;
	const FVector L0 = ToLogic(Hips[0]), L1 = ToLogic(Hips.Num() > 1 ? Hips[1] : Hips[0]);

	if (S2 == 0)
	{
		bAngleLatch = false;
		AngleMode = 0;
	}
	else if (bAngleLatch)
	{
		++AngleTimer;
	}
	else
	{
		bAngleLatch = true;
		if (S2 >= 9)
		{
			AngleMode = S2 == 9 ? 15 + FMath::RandRange(0, 3) : 0;
		}
		else
		{
			do
			{
				AngleMode = 7 + FMath::RandRange(0, 4);
			} while (AngleMode == AnglePick);
			AnglePick = AngleMode;
			if (S2 == 8)
			{
				const int32 F = RunStrikeFlag.IsValidIndex(0) && RunStrikeFlag[0] ? 0 : (RunStrikeFlag.IsValidIndex(1) && RunStrikeFlag[1] ? 1 : -1);
				if (F < 0)
				{
					bAngleLatch = false;
					AngleMode = 0;
				}
				else
				{
					if (AngleMode == 10)
					{
						AngleMode = 13;
					}
					const FVector& Lf = F == 0 ? L0 : L1;
					const FVector& Lo = F == 0 ? L1 : L0;
					AngleYaw = FMath::RadiansToDegrees(FMath::Atan2(Lf.X - Lo.X, -FMath::Abs(Lf.Z - Lo.Z)));
				}
			}
			else if (FVector2D(L0.X - L1.X, L0.Z - L1.Z).Size() > 180.f)
			{
				AngleMode = 0;
			}
		}
		AngleTimer = 0;
	}

	FVector Min = Hips[0], Max = Hips[0], Sum = FVector::ZeroVector;
	for (const FVector& H : Hips)
	{
		Min = Min.ComponentMin(H);
		Max = Max.ComponentMax(H);
		Sum += H;
	}
	const FVector Mid = Sum / Hips.Num();
	float Mx = Mid.X, My = Mid.Z, Mz = -Mid.Y;

	const float Dx = (Max.X - Min.X) * 1.1f, Dz = Max.Y - Min.Y, Dy = Max.Z - Min.Z;
	float Zt = 0.02f * FMath::Max3(Dx, Dz, Dy);
	if (Zt < 5.f)
	{
		Zt = Dy >= 150.f ? 4.f : 2.f;
	}
	else if (Mz >= -NM::Ring().SkirtPlane)
	{
		if (Zt < 12.f) { Zt = 8.f; }
		else if (Zt < 19.f) { Zt = 16.f; Mx *= 0.5f; Mz *= 0.5f; }
		else { Zt = 21.f; Mx = 0.f; Mz = 0.f; }
	}
	else
	{
		Zt *= 0.8f;
	}
	Zoom = bCut ? Zt : Zoom + (Zt - Zoom) * C.Config->CameraEase;

	FVector E, T;
	const bool bAngleView = (AngleMode >= 7 && AngleMode <= 11) || AngleMode == 13 || (AngleMode >= 15 && AngleMode <= 18);
	if (bAngleView)
	{
		const bool bOut = !InsideRing(L0) || !InsideRing(L1);
		const float Lx = -Mx, Ly = My, Lz = -Mz;
		FVector LE;
		switch (AngleMode)
		{
		case 7:  LE = FVector(Lx - 100.f, Ly + 300.f, Lz - 200.f); break;
		case 8:  LE = FVector(Lx - 400.f, bOut ? 300.f : 200.f, Lz); break;
		case 9:  LE = FVector(Lx + 400.f, bOut ? 300.f : 150.f, Lz - 100.f); break;
		case 10: LE = FVector(Lx, bOut ? 400.f : 130.f, Lz - 300.f); break;
		case 11: LE = FVector(Lx, bOut ? 400.f : 700.f - Ly, Lz - 100.f); break;
		case 13: LE = FVector(Lx + 300.f * SinD(AngleYaw), bOut ? 400.f : 130.f, Lz + 300.f * CosD(AngleYaw)); break;
		case 15: LE = Ly >= 230.f ? FVector(Lx - 200.f, 120.f, Lz - 200.f) : FVector(Lx, 400.f, Lz - 400.f); break;
		case 16: LE = FVector(Lx, Ly + 400.f, Lz - 200.f); break;
		case 17: LE = Lz <= 0.f ? FVector(0.f, 150.f, -430.f) : FVector(SignNM(Lx) * 430.f, 150.f, 0.f); break;
		default:
			LE = Ly >= 230.f ? FVector(SignNM(Lx) * 430.f, 600.f, SignNM(Lz) * 430.f) : FVector(SignNM(Lx) * 480.f, 120.f, Lz - 150.f);
			break;
		}
		E = FVector(-LE.X, LE.Y, -LE.Z);
		T = FVector(Mx, My, Mz);
	}
	else
	{
		if (FMath::Abs(Mx) >= NM::Ring().SkirtPlane || FMath::Abs(Mz) >= NM::Ring().SkirtPlane)
		{
			Mx *= 0.9f;
			Mz *= 0.9f;
		}
		E = FVector(Mx, 200.f + 40.f * Zoom, Mz + 350.f + 80.f * Zoom);
		T = FVector(Mx, My, Mz);
		bool bFar = false, bNear = false;
		for (const FVector& H : Hips)
		{
			bFar |= H.Y >= NM::Ring().SkirtPlane;
			bNear |= H.Y <= 400.f;
		}
		if (bFar && bNear)
		{
			T.Z = (T.Z + 50.f) * 1.3f;
			E.Y += 200.f;
			E.Z -= 200.f;
		}
	}
	if (T.Y >= 250.f)
	{
		T.Y *= 1.15f;
	}
	OutEye = FVector(E.X, -E.Z, E.Y);
	OutTarget = FVector(T.X, -T.Z, T.Y);

	// Yaw guard: a turn of more than 90 deg goes only half way, so returning from a move camera never swings through the wrestlers.
	const float CurYaw = CYawOf(Eye, Target), NewYaw = CYawOf(OutEye, OutTarget);
	const float D = FMath::FindDeltaAngleDegrees(NewYaw, CurYaw);
	if (FMath::Abs(D) > 90.f)
	{
		const float Yaw = NewYaw + D * 0.5f;
		const float Dist = FVector2D(OutEye.X - OutTarget.X, OutEye.Y - OutTarget.Y).Size();
		OutEye.X = OutTarget.X + Dist * SinD(Yaw);
		OutEye.Y = OutTarget.Y - Dist * CosD(Yaw);
	}
	else if (CurYaw != 0.f && AngleMode == 0)
	{
		AngleMode = 19;
	}
	bOutDeadZone = AngleMode < 4;
}

void FNMCameraNoMercy::StepCinematic(const TArray<FVector>& Hips, int32 M, int32 P, float FocusFacing, bool bEnter, bool bCut,
	FVector& OutEye, FVector& OutTarget)
{
	M = FMath::Clamp(M, 20, 36);
	const FVector L0 = ToLogic(Hips[0]), L1 = ToLogic(Hips.Num() > 1 ? Hips[1] : Hips[0]), Lf = ToLogic(Hips[P]);
	FVector Tgt = Lf;
	if (M < 32 && !bHudLockedNow)
	{
		const float Blend = FMath::Min(FVector2D(L0.X - L1.X, L0.Z - L1.Z).Size(), 200.f) * 0.005f;
		Tgt = FMath::Lerp(Lf, (L0 + L1) * 0.5f, Blend);
	}
	const float CurYaw = CYawOf(Eye, Target) + 180.f;

	if (bEnter || M != CineMode)
	{
		CineMode = M;
		Shot = M;
		if (M == 26 || M == 30)
		{
			Shot = 20 + FMath::RandRange(0, 5);
		}
		if ((Shot == 20 || Shot == 23) && FMath::RandRange(0, 4) == 0)
		{
			Shot = 26;
		}
		if (Shot == 31 || Shot == 32)
		{
			ShotYaw = CurYaw;
			bLowOrbit = FMath::Abs(L0.Y - L1.Y) > 100.f && InsideRing(Lf);
		}
		else
		{
			// The cycle is global and never reset, as NM's.
			ShotYaw = FocusFacing + AtF(Cams().ShotQuadrants, Cycle);
			Cycle = (Cycle + 1) & 3;
			if (NM::InArea())
			{
				Cycle = 2;
				ShotYaw = 180.f;
			}
			if (!bHudLockedNow && !bReplayNow)
			{
				RollTarget = AtF(Cams().RollChoices, FMath::RandRange(0, 2));
			}
		}
	}
	const FNMCineCamera Cine = Cams().Cinematic.IsValidIndex(Shot - 20) ? Cams().Cinematic[Shot - 20] : FNMCineCamera();
	float R = Cine.Distance, H = Cine.Height;
	switch (Shot)
	{
	case 22:
	case 25:
		if (FMath::Abs(H - Tgt.Y) < 50.f)
		{
			H += 50.f;
		}
		break;
	case 31:
		if (bLowOrbit)
		{
			R -= 200.f;
			H = 100.f;
			Tgt.Y += 50.f;
		}
		[[fallthrough]];
	case 32:
		ShotYaw = FMath::UnwindDegrees(ShotYaw + 1.f);
		Tgt.Y += 20.f;
		break;
	case 33:
		ShotYaw = FocusFacing;
		H += CineBaseY;
		Tgt.Y += 20.f;
		break;
	case 34:
		ShotYaw = FocusFacing + 30.f;
		Tgt.Y += 40.f;
		break;
	case 35:
		ShotYaw = FocusFacing;
		break;
	case 36:
		Tgt = FVector(0.f, 200.f, 1250.f);
		ShotYaw = 180.f;
		break;
	default:
		break;
	}
	float Yaw = bCut ? ShotYaw : CurYaw + FMath::FindDeltaAngleDegrees(CurYaw, ShotYaw) * 0.5f;
	if (M < 32)
	{
		if ((!InsideRing(L0) || !InsideRing(L1)) && H < 120.f)
		{
			H += 250.f;
		}
		const float FarZ = NM::InArea() ? 280.f : NM::Ring().SkirtPlane;
		if (L0.Z >= FarZ || L1.Z >= FarZ)
		{
			Yaw = AtF(Cams().FarSideYaws, Cycle);
		}
	}
	else if (Lf.Z >= (NM::InArea() ? 280.f : NM::Ring().SkirtPlane))
	{
		Yaw = 180.f;
	}
	OutEye = FromLogic(FVector(Tgt.X + R * SinD(Yaw), H, Tgt.Z + R * CosD(Yaw)));
	OutTarget = FromLogic(Tgt);
}
