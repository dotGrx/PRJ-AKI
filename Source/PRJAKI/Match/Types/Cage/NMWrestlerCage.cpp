// The steel cage match's wrestler states (Docs/PRJAKI_CageMatch.md). ENMState::Cage carries NM's own state number in CageState and its
// step in CageStep; a man on a wall has location ENMLocation::Cage.

#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMMoveTuningData.h"
#include "Core/NMTableAsset.h"

#include "Match/Types/Cage/NMCage.h"
#include "Match/NMMatchRules.h"
#include "Arena/NMProps.h"
#include "Match/NMReferee.h"
#include "Arena/NMRingActor.h"
#include "Arena/NMRopes.h"
#include "Animation/AnimMontage.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMCageW, Log, All);

namespace
{
	struct FCageTTables
	{
		int32 CageStunRoll[4] = {}, CageGrabStunRoll[4] = {};
	};
	/** UNMMoveTuningData in the shapes this file's code reads, made again when the asset changes (game thread only). */
	const FCageTTables& CageT()
	{
		static TNMTableCache<FCageTTables> Cache;
		return Cache.Get([](FCageTTables& T)
		{
			const UNMMoveTuningData& D = UNMMoveTuningData::Get();
			(void)D;
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Clips = [](const TArray<TSoftObjectPtr<UAnimMontage>>& L, int32* Out, int32 N, int32 Less) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I].IsNull() ? 0 : NMMoveTuning::AnimId(L[I]) - Less; } };
			(void)Ints; (void)Floats; (void)Clips;
			Ints(D.CageStunChance, T.CageStunRoll, 4);
			Ints(D.CageGrabStunChance, T.CageGrabStunRoll, 4);
		});
	}
}

namespace
{
	const float CageUp[2] = { 2.58f, 3.25f };
	const float CageDown[2] = { -2.05f, -2.61f };
	const float CageAlongD8[2] = { 1.65f, 2.14f };
	const float CageAlongE8[2] = { 1.77f, 2.23f };
	const int32 CageFallRoll[2] = { 700, 900 };
	const int32 CageGrabFallRoll[2] = { 500, 700 };
	constexpr float CageWallBaseOut = 5.5f;
	constexpr float CageWallBaseY = 220.6f;
	constexpr uint32 CageMaskPelvis = 0x2, CageMaskBody = 0xFFFFE;

	bool Chance(int32 PerMille)
	{
		return FMath::RandRange(0, 999) < PerMille;
	}
	float YawOfDir(const FVector2D& D)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
	}
	FVector2D DirOfYaw(float Deg)
	{
		return FVector2D(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg)));
	}
	float WallYaw(int32 Side)
	{
		static const int32 A[4] = { 0, 0x400, 0x800, -0x400 };
		return 90.f - NM::AngleToDeg(A[Side & 3]);
	}
	int32 AngDiff(float A, float B)
	{
		return NM::DegToAngle(FMath::FindDeltaAngleDegrees(B, A)) >= 0x800 ? NM::DegToAngle(FMath::FindDeltaAngleDegrees(B, A)) - 0x1000 : NM::DegToAngle(FMath::FindDeltaAngleDegrees(B, A));
	}
}

bool ANMWrestler::IsCageMatch() const
{
	const ANMReferee* R = Referee();
	return R && R->GetRules().IsCage();
}

float ANMWrestler::CageDrawnOffset() const
{
	const ANMCageActor* C = NMCage::Get();
	if (!C || !IsOnCage() || C->ShakeOffset() == 0.f)
	{
		return 0.f;
	}
	for (const TObjectPtr<ANMWrestler>& B : Bodies)
	{
		const ANMWrestler* W = B.Get();
		if (W && W->bInMatch && W->IsOnCage())
		{
			return W == this ? C->ShakeOffset() : 0.f;
		}
	}
	return 0.f;
}

FString ANMWrestler::CageLogPart() const
{
	static const TCHAR* Loc[5] = { TEXT("ring"), TEXT("apron"), TEXT("floor"), TEXT("table"), TEXT("cage") };
	const float PelvisY = BaseZ() + PelvisLocalHeight(CurAnim, float(AnimFrame) / NM::FrameRate);
	return FString::Printf(TEXT("%s %s 0x%X:%d %s:%d base (%.1f,%.1f,%.1f) facing %.0f pelvis (%.1f,%.1f,%.1f) shown %.1f sp %.0f hp %.0f %s side %d D0 %d F7 %d"),
		*Row.DisplayName, State == ENMState::Cage ? TEXT("C") : *UEnum::GetValueAsString(State).RightChop(10), GetCageState(), CageStep,
		CurAnim ? *CurAnim->GetName() : TEXT("-"), AnimFrame, Ground.X, Ground.Y, BaseZ(), Facing, PelvisWorld().X, PelvisWorld().Y, PelvisY, PosedPelvisZ,
		Spirit, Condition, Loc[FMath::Clamp(int32(Location), 0, 4)], CageSide, CageD0, int32(CageF7));
}

UAnimMontage* ANMWrestler::CageAnim(int32 Id)
{
	// VPW2 keeps NM's cage anims but for the escape over the top: a VPW2 wrestler plays VPW2's own. Def Jam has no cage, so its fighters play NM's
	if (Id == 0x320B && NMStanceSource(Row.Stance).Game == ENMStanceGame::VPW2)
	{
		if (UAnimMontage* V = NMAnim(0x9F89))
		{
			return V;
		}
	}
	return NMAnim(Id);
}

bool ANMWrestler::TryCageClimbOn(const FNMPadFrame& Pad, float CameraYawDeg, bool bRun)
{
	ANMCageActor* Cage = NMCage::Get();
	if (!Cage || !Cage->IsStanding() || Location != ENMLocation::Ring || !IsCageMatch())
	{
		return false;
	}
	const FVector2D Pelvis = PelvisWorld();
	FVector2D In = bRun ? DirOfYaw(Facing) : StickToWorld(Pad.Stick, CameraYawDeg);
	if (!bRun && In.Size() < Config->StickThreshold)
	{
		return false;
	}
	In.Normalize();
	for (int32 S = 0; S < 4; ++S)
	{
		float Plane = 0.f, Depth = 0.f, Lat = 0.f, Clamp = 0.f, Align = 0.f, Probe = 0.f;
		if (!Cage->RopeBand(ENMCageVolumeRole::ClimbOn, S, Plane, Depth, Lat, Clamp, Align, Probe))
		{
			continue;
		}
		const FVector2D N = ANMRopes::Outward(S);
		const FVector2D P = bRun ? Pelvis + In * Probe : Pelvis;
		const float Out = FVector2D::DotProduct(P, N);
		const float Along = FVector2D::DotProduct(P, ANMRopes::AlongAxis(S));
		const float Need = bRun ? 30.f : Depth;
		if (Out >= Plane - Need && Out <= Plane + 30.f && FMath::Abs(Along) < Lat && FVector2D::DotProduct(In, N) > 0.7071f)
		{
			CageSide = S;
			ReleaseHeld(0);
			StartCageState(0x6E);
			return true;
		}
	}
	return false;
}

bool ANMWrestler::TryCageShake(const FNMPadFrame& Pad, float CameraYawDeg, bool bRun)
{
	ANMCageActor* Cage = NMCage::Get();
	if (!Cage || !Cage->IsStanding() || Location != ENMLocation::Ring || !IsCageMatch() || HeldObject)
	{
		return false;
	}
	bool bAB = false;
	if (!bRun && !Pad.WasPressed(ENMButton::CRight))
	{
		if (!(Pad.WasPressed(ENMButton::A) || Pad.WasPressed(ENMButton::B)) || !Opponent || !Opponent->IsOnCage())
		{
			return false;
		}
		if (DistanceToOpponent() <= 100.f && Opponent->BaseZ() <= 350.f)
		{
			return false;
		}
		bAB = true;
	}
	const FVector2D Pelvis = PelvisWorld();
	FVector2D In = bRun ? DirOfYaw(Facing) : StickToWorld(Pad.Stick, CameraYawDeg);
	const bool bDir = In.Size() >= Config->StickThreshold;
	In = In.GetSafeNormal();
	for (int32 S = 0; S < 4; ++S)
	{
		float Plane = 0.f, Depth = 0.f, Lat = 0.f, Clamp = 0.f, Align = 0.f, Probe = 0.f;
		if (!Cage->RopeBand(ENMCageVolumeRole::Shake, S, Plane, Depth, Lat, Clamp, Align, Probe))
		{
			continue;
		}
		const FVector2D N = ANMRopes::Outward(S);
		const FVector2D P = bRun ? Pelvis + In * Probe : Pelvis;
		const float Out = FVector2D::DotProduct(P, N);
		if (Out < Plane - (bRun ? 30.f : Depth) || Out > Plane + 30.f || FMath::Abs(FVector2D::DotProduct(P, ANMRopes::AlongAxis(S))) >= Lat)
		{
			continue;
		}
		if ((bAB || !bRun) && (!bDir || FVector2D::DotProduct(In, N) <= 0.7071f))
		{
			continue;
		}
		CageCC = S;
		ReleaseHeld(0);
		StartCageState(0xC8);
		return true;
	}
	return false;
}

bool ANMWrestler::TryCageLegGrab()
{
	if (Location != ENMLocation::Ring || !Opponent || !Opponent->IsOnCage() || !IsCageMatch())
	{
		return false;
	}
	if (DistanceToOpponent() >= 100.f)
	{
		return false;
	}
	if (FMath::Abs(AngDiff(Facing, WallYaw(Opponent->CageSide))) >= 0x400)
	{
		return false;
	}
	CageSide = Opponent->CageSide;
	StartCageState(0xC9);
	return true;
}

bool ANMWrestler::TryCageRunStrike()
{
	if (!Opponent || !Opponent->IsOnCage() || Location != ENMLocation::Ring || !IsCageMatch())
	{
		return false;
	}
	StartCageState(0xCB);
	return true;
}

bool ANMWrestler::TryCagePull()
{
	if (!Opponent || !Opponent->IsOnCage() || Opponent->State != ENMState::Cage || Location != ENMLocation::Ring)
	{
		return false;
	}
	const int32 S = Opponent->CageState;
	if (S != 1 && S != 0xC6 && S != 0xCA)
	{
		return false;
	}
	if (Opponent->BaseZ() >= 320.f || !TryConnect())
	{
		return false;
	}
	StartCagePull(Opponent);
	return true;
}

void ANMWrestler::StartCagePull(ANMWrestler* Victim)
{
	if (!Victim)
	{
		return;
	}
	ReleaseHeld(0);
	CagePartner = Victim;
	Victim->CagePartner = this;
	CageSide = Victim->CageSide;
	StartCageState(0xCD);
	Victim->StartCageState(0xCE);
	UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s pulls %s off the cage (side %d)"), *Row.DisplayName, *Victim->Row.DisplayName, CageSide);
}

void ANMWrestler::StartCageState(int32 NMState)
{
	CageState = NMState;
	CageStep = 0;
	Cage84 = 0;
	WalkDir = -1;
	RunVel = FVector2D::ZeroVector;
	SetState(ENMState::Cage);
	ANMCageActor* Cage = NMCage::Get();
	NM::FRingScope Scope(Ring);
	switch (NMState)
	{
	case 0x6E:
	{
		Location = ENMLocation::Cage;
		PlayNM(0x3203, 2);
		const FVector2D N = ANMRopes::Outward(CageSide), A = ANMRopes::AlongAxis(CageSide);
		float Plane = NM::Ring().RopePlane, Depth = 42.f, Lat = Plane, Clamp = 225.f, Align = 60.f, Probe = 50.f;
		if (Cage)
		{
			Cage->RopeBand(ENMCageVolumeRole::ClimbOn, CageSide, Plane, Depth, Lat, Clamp, Align, Probe);
		}
		const FVector2D Pelvis = PelvisWorld();
		PrevGround += Pelvis - Ground;
		Ground = Pelvis;
		float Lateral = FVector2D::DotProduct(Ground, A);
		if (Opponent && Opponent->IsOnCage() && Opponent->CageSide == CageSide && Opponent->PosedPelvisZ < 400.f)
		{
			const float His = FVector2D::DotProduct(Opponent->PelvisWorld(), A);
			if (FMath::Abs(Lateral - His) < 25.f)
			{
				Lateral = His + (Lateral >= His ? 25.f : -25.f);
				if (FMath::Abs(Lateral) > 185.f)
				{
					Lateral -= FMath::Sign(Lateral) * 50.f;
				}
			}
		}
		const FVector2D Target = N * (Plane - Align) + A * Lateral;
		CageSlideLeft = 6;
		CageSlideVel = (Target - Ground) / 6.f;
		CageSlideTurn = FMath::FindDeltaAngleDegrees(Facing, YawOfDir(N)) / 6.f;
		CageClampHalf = Clamp;
		CageClampSide = CageSide;
		LastAction = TEXT("climbs the cage");
		UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s climbs on at side %d: base (%.1f, %.1f) -> (%.1f, %.1f)"), *Row.DisplayName, CageSide, Ground.X, Ground.Y, Target.X, Target.Y);
		break;
	}
	case 1:
		LastAction = TEXT("on the cage");
		break;
	case 0x6F:
	{
		Location = ENMLocation::Ring;
		Cage84 |= 0x40;
		PlayNM(0x3205, 0xE);
		CageClampHalf = Cage ? Cage->ClimbDownHalf(CageSide) : NM::Ring().RopePlane;
		CageClampSide = CageSide;
		CageStep = 3;
		LastAction = TEXT("climbs back down into the ring");
		break;
	}
	case 0xC4:
		LastAction = TEXT("at the top of the cage");
		break;
	case 0xC5:
		LastAction = TEXT("goes over the top of the cage");
		break;
	case 0xC6:
		LastAction = TEXT("stunned on the cage");
		break;
	case 0xC7:
		LastAction = TEXT("falls off the cage");
		break;
	case 0xC8:
	{
		PlayNM(0x3238, 2);
		const FVector2D N = ANMRopes::Outward(CageCC), A = ANMRopes::AlongAxis(CageCC);
		float Plane = NM::Ring().RopePlane, Depth = 42.f, Lat = Plane, Clamp = 0.f, Align = 60.f, Probe = 45.f;
		if (Cage)
		{
			Cage->RopeBand(ENMCageVolumeRole::Shake, CageCC, Plane, Depth, Lat, Clamp, Align, Probe);
		}
		const FVector2D Pelvis = PelvisWorld();
		PrevGround += Pelvis - Ground;
		Ground = Pelvis;
		const FVector2D Target = N * (Plane - Align) + A * FVector2D::DotProduct(Ground, A);
		CageSlideLeft = 8;
		CageSlideVel = (Target - Ground) / 8.f;
		CageSlideTurn = FMath::FindDeltaAngleDegrees(Facing, YawOfDir(N)) / 8.f;
		CageD0 = (140 - FMath::TruncToInt(Spirit)) / 8;
		CageD2 = 0;
		CageStep = 1;
		LastAction = TEXT("shakes the cage");
		break;
	}
	case 0xC9:
		PlayNM(0x3231, 3);
		CageApplyRecord(-0x3E, nullptr);
		bHitDone = false;
		CageStep = 1;
		LastAction = TEXT("grabs the climber's leg");
		break;
	case 0xCA:
		LastAction = TEXT("hangs on to the cage");
		break;
	case 0xCB:
		PlayNM(0x3237, 3);
		CageStep = 1;
		LastAction = TEXT("runs at the cage");
		break;
	case 0xCC:
	{
		const int32 U = Opponent ? AngDiff(YawToOpponent(), WallYaw(CageSide)) : 0x800;
		const int32 Id = FMath::Abs(U) < 0x71D ? (U >= 0 ? 0x3236 : 0x3234) : 0x3235;
		CageApplyRecord(-(Id - 0x31F3), nullptr);
		PlayNM(Id, 0xE);
		bHitDone = false;
		CageStep = 1;
		LastAction = TEXT("kicks down from the cage");
		break;
	}
	case 0xCD:
	{
		PlayNM(0x3232, 2);
		ANMWrestler* V = CagePartner.Get();
		const FVector2D Pelvis = PelvisWorld();
		PrevGround += Pelvis - Ground;
		Ground = Pelvis;
		FVector2D Target = Ground;
		float Turn = Facing;
		if (V)
		{
			const FVector2D VP = V->PelvisWorld();
			const FVector2D Dir = (Ground - VP).GetSafeNormal();
			Target = VP + (Dir.IsNearlyZero() ? -ANMRopes::Outward(CageSide) : Dir) * 50.f;
			Turn = YawOfDir(VP - Target);
		}
		CageSlideLeft = 12;
		CageSlideVel = (Target - Ground) / 12.f;
		CageSlideTurn = FMath::FindDeltaAngleDegrees(Facing, Turn) / 12.f;
		CageStep = 1;
		LastAction = TEXT("pulls the climber off the cage");
		break;
	}
	case 0xCE:
		PlayNM(0x3233, 0xE);
		CageD0 = 12;
		CageClampHalf = Cage ? Cage->ClimbDownHalf(CageSide) : NM::Ring().RopePlane;
		CageClampSide = CageSide;
		CageStep = 1;
		LastAction = TEXT("pulled off the cage");
		break;
	case 0xCF:
		CageApplyRecord(-0x3D, nullptr);
		DiveRow = CurMove;
		PlayNM(0x322B, 0xE);
		CageStep = 1;
		LastAction = TEXT("dives off the cage");
		break;
	default:
		break;
	}
}

void ANMWrestler::CageApplyRecord(int32 Index, ANMWrestler* By)
{
	const FNMMoveRow* Rec = Props ? Props->GenericRecord(FMath::Abs(Index)) : nullptr;
	if (!Rec)
	{
		UE_LOG(LogNMCageW, Warning, TEXT("NMCAGE no generic record 0x%X"), FMath::Abs(Index));
		return;
	}
	if (Index < 0)
	{
		CurMove = *Rec;
		return;
	}
	ApplyHit(By ? By : this, *Rec);
}

void ANMWrestler::StepCageState(const FNMPadFrame& Pad)
{
	NM::FRingScope Scope(Ring);
	CageF7 &= ~0xC;
	CageTouch = 0;
	switch (CageState)
	{
	case 0x6E: StepCageClimbOn(); return;
	case 1:    StepCageWall(Pad); return;
	case 0x6F: StepCageClimbDown(); return;
	case 0xC4: StepCageTop(Pad); return;
	case 0xC5: StepCageEscape(); return;
	case 0xC6: StepCageStunned(Pad); return;
	case 0xC7: StepCageFall(); return;
	case 0xC8: StepCageShake(Pad); return;
	case 0xC9: StepCageLegGrab(); return;
	case 0xCA: StepCageHoldsOn(); return;
	case 0xCB: StepCageRunStrike(); return;
	case 0xCC: StepCageKick(); return;
	case 0xCD: StepCagePuller(); return;
	case 0xCE: StepCagePulled(); return;
	case 0xCF: StepCageDive(); return;
	case 0xC2:
	case 0xC3: StepCageRun(); return;
	default:
		if (IsOnCage())
		{
			CageToWall(false);
		}
		else
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
}

void ANMWrestler::CageToWall(bool bNewBase)
{
	if (bNewBase)
	{
		// the base is shown at once: NM writes it with the new pose in one update
		FNMCageClimbBox B;
		if (ANMCageActor* Cage = NMCage::Get())
		{
			Cage->ClimbBox(CageSide, B);
		}
		const FVector2D Out = ANMRopes::Outward(CageSide), A = ANMRopes::AlongAxis(CageSide);
		Ground = Out * (B.Wall.Plane + CageWallBaseOut) + A * FVector2D::DotProduct(Ground, A);
		BaseZOffset = CageWallBaseY;
		PrevGround = Ground;
		PrevBaseZ = BaseZ();
		bRebaseAnchorSet = false;
		Facing = YawOfDir(Out);
		CageClampHalf = 0.f;
	}
	CageState = 1;
	CageStep = 0;
	CageE0 = 0;
	CageVel = FVector::ZeroVector;
	PlayNM(0x3204, 0xE);
	LastAction = TEXT("on the cage");
}

void ANMWrestler::CageLanded()
{
	BaseZOffset = 0.f;
	FallVel = 0.f;
	PrevBaseZ = BaseZ();
}

int32 ANMWrestler::CageStunAnim() const
{
	return (CageF7 & 8) ? ((Cage84 & 1) ? 0x324C : 0x3248) : 0x323D;
}

int32 ANMWrestler::CageCollide(float Div)
{
	const ANMCageActor* Cage = NMCage::Get();
	FNMCageClimbBox B;
	if (!Cage || !Cage->ClimbBox(CageSide, B))
	{
		B.Wall.Along = ANMRopes::AlongAxis(CageSide);
	}
	const FVector2D P = PelvisWorld();
	const float PY = BaseZ() + PelvisLocalHeight(CurAnim, float(AnimFrame) / NM::FrameRate);
	const float Lat = FVector2D::DotProduct(P - B.Centre, B.Wall.Along);
	const float D = FMath::Max(Div, 1.f);
	int32 Touch = 0;
	if (PY > B.YHi - B.Radius)
	{
		BaseZOffset -= (PY - (B.YHi - B.Radius)) / D;
		Touch |= B.TopFlags;
	}
	else if (PY < B.YLo + B.Radius)
	{
		BaseZOffset += ((B.YLo + B.Radius) - PY) / D;
		Touch |= B.BottomFlags;
	}
	const float LatMax = B.LatHalf - B.Radius;
	if (Lat > LatMax)
	{
		Ground -= B.Wall.Along * ((Lat - LatMax) / D);
		Touch |= 0x10000;
	}
	else if (Lat < -LatMax)
	{
		Ground += B.Wall.Along * ((-LatMax - Lat) / D);
		Touch |= 0x10000;
	}
	CageTouch |= Touch;
	return Touch;
}

void ANMWrestler::StepCageClimbOn()
{
	if (CageStep == 0)
	{
		F80 |= 1;
		if (CageSlideLeft > 0)
		{
			Ground += CageSlideVel;
			Facing = FRotator::NormalizeAxis(Facing + CageSlideTurn);
			--CageSlideLeft;
		}
		if (CageSlideLeft <= 0)
		{
			CageStep = 3;
		}
		return;
	}
	if (CageClampHalf > 0.f)
	{
		const FVector2D A = ANMRopes::AlongAxis(CageClampSide);
		const float Lat = FVector2D::DotProduct(Ground, A);
		const float Max = CageClampHalf - 30.f;
		if (FMath::Abs(Lat) > Max)
		{
			Ground -= A * (Lat - FMath::Sign(Lat) * Max) / 4.f;
		}
	}
	if (AnimAtLastFrame())
	{
		CommitAnimEnd();
		ChangeSpirit(-10.f, false);
		CageToWall(true);
		UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s on the wall: side %d base (%.1f, %.1f, %.1f) spirit %.0f"), *Row.DisplayName, CageSide, Ground.X, Ground.Y, BaseZ(), Spirit);
	}
}

int32 ANMWrestler::CageClimbAnim(int32 Dir)
{
	const int32 Sp = IsSpecial() ? 1 : 0;
	CageVel = FVector::ZeroVector;
	int32 Tier = 0;
	switch (Dir)
	{
	case 0:
		CageVel.Y = CageUp[Sp];
		if (!Sp)
		{
			Tier = FMath::Min(4, FMath::TruncToInt(Spirit) / 20);
			CageVel.Y = CageUp[0] - float(4 - Tier) * 0.37f;
		}
		break;
	case 1:
		CageVel.Y = CageDown[Sp];
		break;
	case 2:
		switch (CageSide)
		{
		case 1: CageVel.Z = -CageAlongD8[Sp]; break;
		case 0: CageVel.X = CageAlongD8[Sp]; break;
		case 2: CageVel.X = -CageAlongE8[Sp]; break;
		default: CageVel.Z = CageAlongD8[Sp]; break;
		}
		break;
	default:
		switch (CageSide)
		{
		case 1: CageVel.Z = CageAlongE8[Sp]; break;
		case 0: CageVel.X = -CageAlongE8[Sp]; break;
		case 2: CageVel.X = CageAlongD8[Sp]; break;
		default: CageVel.Z = -CageAlongE8[Sp]; break;
		}
		break;
	}
	if (Sp)
	{
		return 0x320E + Dir;
	}
	const float K = ((BodyPart[2] + BodyPart[3]) * 0.5f + 50.f) * 0.01f;
	CageVel *= K;
	return Dir != 0 ? 0x3207 + Dir : 0x3212 + Tier;
}

void ANMWrestler::StepCageWall(const FNMPadFrame& Pad)
{
	if (const ANMReferee* Over = Referee(); Over && Over->IsMatchOver())
	{
		StartCageState(0xC7);
		RerunHandler();
		return;
	}
	const bool bUp = Pad.Stick.Y >= Config->StickThreshold, bDown = Pad.Stick.Y <= -Config->StickThreshold;
	const bool bRight = Pad.Stick.X >= Config->StickThreshold, bLeft = Pad.Stick.X <= -Config->StickThreshold;
	const auto Move = [this]()
	{
		Ground += FVector2D(CageVel.X, CageVel.Z);
		BaseZOffset += CageVel.Y;
	};
	const int32 Id = CurAnimId();
	if (!bUp && !bDown && !bRight && !bLeft)
	{
		CageE0 = 0;
		if (Id == 0x3204)
		{
			if (AnimAtLastFrame())
			{
				ChangeSpirit(-2.f, false);
			}
			if (IsDanger())
			{
				PlayNM(0x323D, 0xE);
				StartCageState(0xC6);
				CageCollide(1.f);
				return;
			}
			// an opponent climbing on to this wall doesn't push me: the body list skips caged wrestlers
			if (CageReaction(0))
			{
				return;
			}
		}
		else
		{
			Move();
			if (AnimA2() < 1)
			{
				PlayNM(0x3204, 0xE);
			}
			if (CageReaction(1))
			{
				return;
			}
		}
	}
	else
	{
		int32 Dir = bDown ? 1 : bUp ? 0 : bRight ? 2 : 3;
		if (CageSide == 2 && Dir > 1)
		{
			Dir ^= 1;
		}
		const bool bClimbing = (Id > 0x3207 && Id < 0x320B) || (Id > 0x320D && Id < 0x3217);
		bool bNew = true;
		if (bClimbing)
		{
			Move();
			if (CageReaction(1))
			{
				return;
			}
			if (AnimA2() > 0)
			{
				bNew = false;
			}
		}
		if (bNew)
		{
			const int32 Anim = CageClimbAnim(Dir);
			PlayNM(Anim, 0xE, true);
			Move();
			CageE0 = 0;
			const int32 Case = Anim - 0x3207;
			if (Case == 0 || (Case >= 0xB && Case <= 0xF))
			{
				ChangeSpirit(-5.f, false);
			}
			else if (Case == 2 || Case == 3)
			{
				ChangeSpirit(-3.f, false);
			}
			if (IsDanger())
			{
				PlayNM(0x323D, 0xE);
				StartCageState(0xC6);
				CageCollide(1.f);
				return;
			}
		}
	}
	const int32 Touch = CageCollide(1.f);
	FNMCageClimbBox B;
	if (const ANMCageActor* Cage = NMCage::Get())
	{
		Cage->ClimbBox(CageSide, B);
	}
	if ((Touch & B.TopFlags) && bUp)
	{
		if (++CageE0 > 20 || Pad.WasPressed(ENMButton::CUp))
		{
			StartCageState(0xC4);
			RerunHandler();
			return;
		}
	}
	else if ((Touch & B.BottomFlags) && bDown)
	{
		if (++CageE0 >= 21 || Pad.WasPressed(ENMButton::CUp))
		{
			StartCageState(0x6F);
			return;
		}
	}
	if (Pad.IsHeld(ENMButton::A))
	{
		StartCageState(0xCF);
		RerunHandler();
		return;
	}
	if (Pad.IsHeld(ENMButton::B) && Opponent && Opponent->Location == ENMLocation::Ring && !Opponent->IsOnCage())
	{
		StartCageState(0xCC);
		RerunHandler();
		return;
	}
}

void ANMWrestler::StepCageClimbDown()
{
	if (CageClampHalf > 0.f)
	{
		const FVector2D A = ANMRopes::AlongAxis(CageClampSide);
		const float Lat = FVector2D::DotProduct(Ground, A);
		const float Max = CageClampHalf - 30.f;
		if (FMath::Abs(Lat) > Max)
		{
			Ground -= A * (Lat - FMath::Sign(Lat) * Max) / 4.f;
		}
	}
	if (AnimAtLastFrame())
	{
		const int32 P = CommitAnimEnd();
		CageLanded();
		CageClampHalf = 0.f;
		UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s back in the ring"), *Row.DisplayName);
		ApplyPosture(P >= 0 && P != 4 ? P : 1, false);
	}
}

void ANMWrestler::StepCageTop(const FNMPadFrame& Pad)
{
	const int32 Half = (Cage84 & 1) ? 4 : 0;
	switch (CageStep)
	{
	case 0:
		PlayNM(0x3245 + Half, 9);
		CageStep = 1;
		return;
	case 1:
		if (AnimAtLastFrame())
		{
			PlayNM(0x3246 + Half, 9);
			bAnimLoop = true;
			CageD0 = (IsSpecial() ? 20 : 30) - 5 + FMath::RandRange(0, 999) % 10;
			CageE0 = 0;
			CageStep = 2;
			UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s at the top (half %d): %d presses to go"), *Row.DisplayName, Half ? 2 : 1, CageD0 + 1);
		}
		return;
	case 2:
	{
		CageF7 |= 8;
		const ANMReferee* Ref = Referee();
		if (Ref && Ref->IsMatchOver())
		{
			StartCageState(0xC7);
			RerunHandler();
			return;
		}
		if (CageD0 < 0)
		{
			if ((LossFlags & 0x1001) || (Opponent && Opponent->GetCageState() == 0xC5))
			{
				return;
			}
			if (Cage84 & 1)
			{
				StartCageState(0xC5);
				SetState(ENMState::Cage, ENMSet::Next);
				return;
			}
			StartCageState(0xC4);
			SetState(ENMState::Cage, ENMSet::Next);
			Cage84 |= 1;
			return;
		}
		if (Pad.WasPressed(ENMButton::A) || Pad.WasPressed(ENMButton::B) || Pad.WasPressed(ENMButton::L) || Pad.WasPressed(ENMButton::R))
		{
			--CageD0;
		}
		const bool bDown = Pad.Stick.Y <= -Config->StickThreshold;
		if (bDown && (Pad.WasPressed(ENMButton::CUp) || ++CageE0 >= 21))
		{
			PlayNM(0x3247 + Half, 0xE);
			CageStep = 3;
			return;
		}
		if (!bDown)
		{
			CageE0 = 0;
		}
		if (AnimAtLastFrame())
		{
			ChangeSpirit(-5.f, false);
		}
		if (IsDanger())
		{
			PlayNM(CageStunAnim(), 0xE);
			StartCageState(0xC6);
			return;
		}
		return;
	}
	default:
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			CageToWall(false);
		}
		return;
	}
}

void ANMWrestler::StepCageEscape()
{
	switch (CageStep)
	{
	case 0:
		PlayAnim(CageAnim(0x320B), false, 9);
		CageStep = 1;
		return;
	case 1:
		if (AnimAtLastFrame())
		{
			if (ANMReferee* Ref = Referee())
			{
				Ref->RingBell();
			}
			if (Opponent)
			{
				Opponent->AddLossFlags(0x1000);
				Opponent->CreditSlot = Slot;
			}
			CommitAnimEnd();
			float Drop = 218.f, Speed = 2.61f, Floor = 0.f;
			if (const ANMCageActor* Cage = NMCage::Get())
			{
				Cage->Escape(CageSide, Drop, Speed, Floor);
			}
			Facing = YawOfDir(-ANMRopes::Outward(CageSide));
			PrevFacing = Facing;   // written with the new anim in one update (no turn shown)
			CageVel = FVector(0.f, -Speed, 0.f);
			PlayNM(0x320F, 9);
			CageStep = 2;
			UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s escapes over side %d: the bell"), *Row.DisplayName, CageSide);
		}
		return;
	case 2:
	{
		float Drop = 218.f, Speed = 2.61f, Floor = 0.f;
		if (const ANMCageActor* Cage = NMCage::Get())
		{
			Cage->Escape(CageSide, Drop, Speed, Floor);
		}
		if (AnimAtLastFrame())
		{
			PlayNM(0x320F, 8, true);
			return;
		}
		Ground += FVector2D(CageVel.X, CageVel.Z);
		BaseZOffset += CageVel.Y;
		if (BaseZ() < Drop)
		{
			PlayNM(0x3206, 0xE);
			CageStep = 3;
		}
		return;
	}
	default:
		// 0x3206 carries the loop bit, so it ends on its last frame: a frame later its frame 0 would show for an update
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			Location = ENMLocation::Floor;
			HeightLevel = ENMLocation::Floor;
			BaseZOffset = 0.f;
			FallVel = 0.f;
			PrevBaseZ = BaseZ();
			UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s on the floor outside: anchored at (%.1f, %.1f) (base before the commit (%.1f, %.1f))"), *Row.DisplayName,
				RebaseAnchor.X, RebaseAnchor.Y, Ground.X, Ground.Y);
			ApplyPosture(P >= 0 && P != 4 ? P : 1, false);
		}
		return;
	}
}

bool ANMWrestler::CageReaction(int32 Moving)
{
	ANMWrestler* Att = Opponent.Get();
	if (!IsOnCage() || !Att)
	{
		return false;
	}
	const int32 AttSp = Att->IsSpecial() ? 1 : 0;
	if ((Att->CageF7 & 1) && Att->CageCC == CageSide)
	{
		Att->CageF7 &= ~1;
		if (!(CageF7 & 4))
		{
			const int32 P = CageT().CageStunRoll[(Moving ? 2 : 0) | AttSp];
			const bool bStun = Chance(P);
			UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s shaken by %s (chance %d): %s"), *Row.DisplayName, *Att->Row.DisplayName, P, bStun ? TEXT("stunned") : TEXT("holds on"));
			if (bStun)
			{
				PlayNM(CageStunAnim(), 0xE);
				StartCageState(0xC6);
				return true;
			}
		}
		else
		{
			const bool bFall = Chance(CageFallRoll[AttSp]);
			UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s stunned and shaken by %s: %s"), *Row.DisplayName, *Att->Row.DisplayName, bFall ? TEXT("falls") : TEXT("hangs on"));
			if (bFall)
			{
				StartCageState(0xC7);
				RerunHandler();
				return true;
			}
		}
	}
	if (!(Att->CageF7 & 2))
	{
		return false;
	}
	Att->CageF7 &= ~2;
	ApplyHit(Att, Att->CurMove);
	if (!(CageF7 & 4))
	{
		const bool bStun = Chance(CageT().CageGrabStunRoll[(Moving ? 2 : 0) | AttSp]);
		UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s's leg grabbed by %s: %s"), *Row.DisplayName, *Att->Row.DisplayName, bStun ? TEXT("stunned") : TEXT("holds on"));
		if (bStun)
		{
			PlayNM(CageStunAnim(), 0xE);
			StartCageState(0xC6);
		}
		else
		{
			StartCageState(0xCA);
			RerunHandler();
		}
		return true;
	}
	const bool bFall = Chance(CageGrabFallRoll[AttSp]);
	UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s (stunned) leg grabbed by %s: %s"), *Row.DisplayName, *Att->Row.DisplayName, bFall ? TEXT("falls") : TEXT("hangs on"));
	if (bFall)
	{
		StartCageState(0xC7);
		RerunHandler();
	}
	else
	{
		StartCageState(0xCA);
		CageStep = 2;
		RerunHandler();
	}
	return true;
}

void ANMWrestler::StepCageStunned(const FNMPadFrame& Pad)
{
	const ANMReferee* Ref = Referee();
	switch (CageStep)
	{
	case 0:
		// the stun anims carry the loop bit, so their last frame ends them
		if (AnimAtLastFrame())
		{
			MashCooldown = 2;
			MashCount = 0;
			CageTimer = IsSpecial() ? 0 : FMath::Max(0, (100 - (FMath::TruncToInt(Spirit) / 2 + FMath::TruncToInt(Condition) / 4)) * 4);
			PlayNM(0x323E, 9);
			bAnimLoop = true;
			CageStep = 1;
			UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s hangs stunned: timer %d"), *Row.DisplayName, CageTimer);
		}
		CageCollide(1.f);
		return;
	case 1:
		CageF7 |= 4;
		if (AnimAtLastFrame())
		{
			ChangeSpirit(-2.f, false);
		}
		if (!IsDanger())
		{
			// func_80132E24: the timer down one an update and one more per counted press; a deflected analog stick holds it at 0
			CageTimer -= 1;
			if (MashTick(Pad) == 1)
			{
				CageTimer -= 1;
			}
			if (CageTimer < 0)
			{
				if (AnalogDeflected(Pad))
				{
					CageTimer = 0;
				}
				else
				{
					PlayNM(0x323F, 0xE);
					CageStep = 2;
				}
			}
			if (!(Ref && Ref->IsMatchOver()))
			{
				CageReaction(0);
				CageCollide(1.f);
				return;
			}
		}
		StartCageState(0xC7);
		RerunHandler();
		return;
	default:
		CageCollide(1.f);
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			CageToWall(false);
		}
		return;
	}
}

void ANMWrestler::StepCageHoldsOn()
{
	switch (CageStep)
	{
	case 0:
		PlayNM(0x323B, 0xE);
		CageStep = 1;
		return;
	case 1:
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			CageToWall(false);
		}
		return;
	case 2:
		PlayNM(0x323C, 9);
		CageStep = 3;
		return;
	default:
		if (AnimAtLastFrame())
		{
			MashCooldown = 2;
			MashCount = 0;
			CageTimer = IsSpecial() ? 0 : FMath::Max(0, (100 - (FMath::TruncToInt(Spirit) / 2 + FMath::TruncToInt(Condition) / 4)) * 4);
			PlayNM(0x323E, 9);
			bAnimLoop = true;
			CageState = 0xC6;
			CageStep = 1;
		}
		return;
	}
}

void ANMWrestler::StepCageFall()
{
	switch (CageStep)
	{
	case 0:
		PlayNM(0x3240, 9);
		CageStep = 1;
		return;
	case 1:
		if (AnimAtLastFrame())
		{
			CageVel = FVector(0.f, -20.f, 0.f);
			PlayNM(0x3241, 9);
			bAnimLoop = true;
			F80 = 1;
			CageStep = 2;
			RerunHandler();
		}
		return;
	case 2:
		// the location is still the cage while he falls: its climb box collides
		Ground += FVector2D(CageVel.X, CageVel.Z);
		BaseZOffset += CageVel.Y;
		CageVel.Y -= 3.f;
		if (PosedPelvisZ - BeginBaseZ + BaseZ() <= 100.f || BaseZ() <= NM::Ring().MatZ)
		{
			CageLanded();
			PlayNM(0x3242, 1);
			CageStep = 3;
			UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s lands in the ring: base (%.1f, %.1f)"), *Row.DisplayName, Ground.X, Ground.Y);
		}
		return;
	default:
		if (AnimAtLastFrame())
		{
			Location = ENMLocation::Ring;
			HeightLevel = ENMLocation::Ring;
			CageApplyRecord(0x40, Opponent.Get());
			ApplyPosture(CommitAnimEnd(), true);
		}
		return;
	}
}

void ANMWrestler::StepCageKick()
{
	if (!bHitDone && Opponent && Notes.In(ENMWindow::Active) && Opponent->Location == ENMLocation::Ring && Opponent->IsStrikeTarget()
		&& RunAttackContact())
	{
		bHitDone = true;
		Opponent->ReceiveHit(this, CurMove);
		if (CageState != 0xCC)
		{
			UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s's kick down blocked by %s: pulled off"), *Row.DisplayName, *Opponent->Row.DisplayName);
			return;
		}
		UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s's kick down lands on %s"), *Row.DisplayName, *Opponent->Row.DisplayName);
	}
	CageCollide(1.f);
	if (AnimAtLastFrame())
	{
		CageToWall(false);
	}
}

void ANMWrestler::StepCageDive()
{
	switch (CageStep)
	{
	case 1:
		if (AnimAtLastFrame())
		{
			CageVel = FVector(0.f, -8.f, 0.f);
			PlayNM(0x322C, 9);
			bAnimLoop = true;
			Location = ENMLocation::Ring;
			Cage84 = 0;
			CageStep = 2;
			RerunHandler();
		}
		return;
	case 2:
		WorldCollide(4.f, CageMaskBody, 0, nullptr, false);
		if (!(Cage84 & 1) && Opponent && Opponent->Location == ENMLocation::Ring && DiveContact())
		{
			Cage84 |= 1;
			Opponent->ReceiveDiveHit(this, DiveRow);
			UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s's dive off the cage hits %s"), *Row.DisplayName, *Opponent->Row.DisplayName);
		}
		Ground += FVector2D(CageVel.X, CageVel.Z);
		BaseZOffset += CageVel.Y;
		CageVel.Y -= 3.f;
		if (BaseZ() <= 161.5f)
		{
			BaseZOffset = 161.5f - NM::Ring().MatZ;
			PlayNM(0x322D, 9);
			CageStep = 3;
		}
		return;
	default:
		if (!(Cage84 & 1) && Opponent && Opponent->Location == ENMLocation::Ring && DiveContact())
		{
			Cage84 |= 1;
			Opponent->ReceiveDiveHit(this, DiveRow);
			UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s's dive off the cage hits %s"), *Row.DisplayName, *Opponent->Row.DisplayName);
		}
		WorldCollide(4.f, CageMaskBody, 0, nullptr, false);
		if (BaseZOffset > 0.f && AnimFrame >= 3)
		{
			CageLanded();
		}
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			CageLanded();
			if (Cage84 & 1)
			{
				ApplyPosture(P, false);
				return;
			}
			ChangeSpirit(DiveRow.DiveSpiritOnMiss != 0.f ? DiveRow.DiveSpiritOnMiss : -10.f, false);
			CageApplyRecord(0x19, this);
			UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s's dive off the cage misses"), *Row.DisplayName);
			ApplyPosture(P, true);
		}
		return;
	}
}

void ANMWrestler::StepCageShake(const FNMPadFrame& Pad)
{
	switch (CageStep)
	{
	case 1:
		if (CageSlideLeft > 0)
		{
			Ground += CageSlideVel;
			Facing = FRotator::NormalizeAxis(Facing + CageSlideTurn);
			--CageSlideLeft;
		}
		if (CageSlideLeft <= 0)
		{
			CageStep = 2;
		}
		return;
	case 2:
		if (AnimAtLastFrame())
		{
			PlayNM(0x3239, 1);
			bAnimLoop = true;
			CageStep = 3;
		}
		return;
	case 3:
	{
		if (AnimAtLastFrame())
		{
			if (!(Cage84 & 1))
			{
				PlayNM(0x323A, 3);
				CageStep = 4;
				return;
			}
			Cage84 &= ~1;
		}
		const int32 Mash = int32(ENMButton::A) | int32(ENMButton::B) | int32(ENMButton::L) | int32(ENMButton::R) | int32(ENMButton::CRight);
		if (Pad.Pressed & Mash)
		{
			Cage84 |= 1;
			++CageD2;
			if (CageD2 % 6 == 0 && Opponent && Opponent->IsOnCage() && Opponent->CageSide == CageCC)
			{
				ChangeSpirit(1.f, false);
				Opponent->ChangeSpirit(-1.f, false);
			}
			if (CageD2 > CageD0)
			{
				CageF7 |= 1;
				CageD2 = 0;
			}
		}
		return;
	}
	default:
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
}

void ANMWrestler::StepCageLegGrab()
{
	if (CageStep == 1 && Opponent && Opponent->IsOnCage() && Notes.In(ENMWindow::Active) && RunAttackContact())
	{
		CageStep = 2;
		CageF7 |= 2;
		UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s grabs %s's leg"), *Row.DisplayName, *Opponent->Row.DisplayName);
	}
	WorldCollide(4.f, CageMaskPelvis, 0, nullptr, false);
	if (AnimAtLastFrame())
	{
		CageF7 &= ~2;
		ApplyPosture(CommitAnimEnd(), false);
	}
}

void ANMWrestler::StepCageRunStrike()
{
	BodyPush(2.f);
	int32 First = 0, Last = -1;
	NMNotifies::FindWindow(CurAnim, ENMWindow::Active, First, Last);
	if (AnimFrame <= Last)
	{
		const int32 Hit = WorldCollide(4.f, CageMaskPelvis, 0, nullptr, false);
		if (Hit && !(Cage84 & 1) && AnimFrame >= First && bHasLastFace && LastFace.Id >= 1 && LastFace.Id <= 4)
		{
			Cage84 |= 1;
			CageF7 |= 1;
			CageCC = LastFace.Id - 1;
			UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s's running strike meets the cage at side %d"), *Row.DisplayName, CageCC);
		}
	}
	else
	{
		CageF7 &= ~1;
		WorldCollide(4.f, CageMaskBody, 0, nullptr, false);
	}
	if (AnimAtLastFrame())
	{
		ApplyPosture(CommitAnimEnd(), false);
	}
}

void ANMWrestler::StepCagePuller()
{
	if (CageStep == 1)
	{
		if (CageSlideLeft > 0)
		{
			Ground += CageSlideVel;
			Facing = FRotator::NormalizeAxis(Facing + CageSlideTurn);
			--CageSlideLeft;
		}
		if (CageSlideLeft <= 0)
		{
			CageStep = 2;
		}
		return;
	}
	WorldCollide(4.f, CageMaskBody, 0, nullptr, false);
	if (AnimAtLastFrame())
	{
		ApplyPosture(CommitAnimEnd(), false);
	}
}

void ANMWrestler::StepCagePulled()
{
	if (CageD0 > 0)
	{
		const float Y = BaseZ();
		BaseZOffset += (308.f - Y) / float(CageD0);
		--CageD0;
	}
	constexpr int32 F2F9 = 54;
	if (AnimFrame > F2F9 && IsOnCage())
	{
		Location = ENMLocation::Ring;
	}
	if (!IsOnCage())
	{
		WorldCollide(4.f, CageMaskBody, 0, nullptr, false);
	}
	if (AnimAtLastFrame())
	{
		const int32 P = CommitAnimEnd();
		Location = ENMLocation::Ring;
		HeightLevel = ENMLocation::Ring;
		CageLanded();
		CageClampHalf = 0.f;
		CageApplyRecord(0x3F, CagePartner.IsValid() ? CagePartner.Get() : Opponent.Get());
		ApplyPosture(P, true);
	}
}

void ANMWrestler::StartCageRun(ANMWrestler* Victim, int32 Side)
{
	if (!Victim)
	{
		return;
	}
	CagePartner = Victim;
	Victim->CagePartner = this;
	CageCC = Side & 3;
	Victim->CageCC = Side & 3;
	for (ANMWrestler* W : { this, Victim })
	{
		W->WalkDir = -1;
		W->RunVel = FVector2D::ZeroVector;
		W->CageState = W == this ? 0xC2 : 0xC3;
		W->CageStep = 0;
		W->Cage84 = 0;
		W->CageRun9C = 0;
		W->CageVel = FVector::ZeroVector;
		W->SetState(ENMState::Cage, ENMSet::Pair);
	}
	bCageWhip = false;
	LastAction = TEXT("runs him into the cage");
	Victim->LastAction = TEXT("run into the cage");
	UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s runs %s into the cage (side %d)"), *Row.DisplayName, *Victim->Row.DisplayName, CageCC);
}

void ANMWrestler::StepCageRun()
{
	ANMWrestler* O = CagePartner.Get();
	const bool bAtt = CageState == 0xC2;
	const auto PairCollide = [this, O](float Div, uint32 Mask)
	{
		WorldCollide(Div, Mask, 0, O && O->State == ENMState::Cage ? O : nullptr, false);
	};
	if (bAtt)
	{
		switch (CageStep)
		{
		case 0:
		{
			PlayNM(0x321B, 2);
			const int32 Nf = FMath::Max(2, AnimLengthFrames(CurAnim));
			CageSlideTurn = FMath::FindDeltaAngleDegrees(Facing, WallYaw(CageCC) + 180.f) / float(Nf - 1);
			CageStep = 1;
			return;
		}
		case 1:
			// the victim stands 73.5 in front of me facing me (NM's local +z is the model's back)
			Facing = FRotator::NormalizeAxis(Facing + CageSlideTurn);
			if (O)
			{
				O->Facing = FRotator::NormalizeAxis(O->Facing + CageSlideTurn);
				O->Ground = Ground - DirOfYaw(O->Facing) * 73.5f;
			}
			if (AnimAtLastFrame())
			{
				const FVector2D V = DirOfYaw(WallYaw(CageCC)) * 9.f;
				CageVel = FVector(V.X, 0.f, V.Y);
				PlayNM(0x321D, 0);
				bAnimLoop = true;
				CageStep = 2;
			}
			PairCollide(1.f, CageMaskPelvis);
			return;
		case 2:
		{
			Ground += FVector2D(CageVel.X, CageVel.Z);
			const FVector2D P = PelvisWorld();
			const float Across = FMath::Abs((CageCC & 1) ? P.X : P.Y);
			if (Across > 149.f)
			{
				CageRun9C |= 1;
				int32 Anim = 0x321F;
				CageStep = 3;
				if (O && O->bReversalArmed)
				{
					O->bReversalArmed = false;
					CageRun9C |= 2;
					Anim = 0x3221;
					CageStep = 4;
				}
				PlayNM(Anim, 6);
				UE_LOG(LogNMCageW, Log, TEXT("NMCAGE %s swings %s into the cage%s"), *Row.DisplayName, O ? *O->Row.DisplayName : TEXT("-"), (CageRun9C & 2) ? TEXT(": reversed") : TEXT(""));
			}
			PairCollide(1.f, CageMaskPelvis);
			return;
		}
		case 3:
		case 4:
		{
			if (AnimFrame > (CageStep == 4 ? 44 : 13))
			{
				PairCollide(4.f, CageMaskBody);
			}
			if (AnimAtLastFrame())
			{
				const int32 P = CommitAnimEnd();
				if (CageStep == 4)
				{
					CageApplyRecord(0x34, O);
					ApplyPosture(P, true);
					return;
				}
				ApplyPosture(P, false);
			}
			return;
		}
		default:
			return;
		}
	}
	switch (CageStep)
	{
	case 0:
		PlayNM(0x321C, 2);
		CageStep = 1;
		return;
	case 1:
		if (AnimAtLastFrame())
		{
			PlayNM(0x321E, 0);
			bAnimLoop = true;
			CageStep = 2;
		}
		PairCollide(1.f, CageMaskPelvis);
		return;
	case 2:
		if (O)
		{
			Ground += FVector2D(O->CageVel.X, O->CageVel.Z);
			if (O->CageRun9C & 1)
			{
				PlayNM(O->CurAnimId() + 1, 2);
				CageStep = (O->CageRun9C & 2) ? 4 : 3;
			}
		}
		PairCollide(1.f, CageMaskPelvis);
		return;
	default:
	{
		if (AnimFrame > (CageStep == 4 ? 44 : 13))
		{
			PairCollide(4.f, CageMaskBody);
		}
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			if (CageStep == 3)
			{
				CageApplyRecord(0x33, O);
				ApplyPosture(P, true);
				return;
			}
			ApplyPosture(P, false);
		}
		return;
	}
	}
}

