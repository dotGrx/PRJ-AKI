// Ground mechanics: the get-up and get-up attacks, posture recovery, the ground grapple and drag, the roll-over and the hunch
// turn. Docs/NM_GroundMechanics.md

#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMMoveTuningData.h"
#include "Core/NMTableAsset.h"

#include "Arena/NMRopes.h"
#include "Wrestler/NMAnimNotifies.h"
#include "Match/NMReferee.h"
#include "AI/NMAIController.h"
#include "Algo/Find.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMGround, Log, All);

namespace
{
	struct FGroundTTables
	{
		int32 Loops[6] = {}, Tbl[8] = {};
	};
	/** Rebuilt when the asset changes; game thread only. */
	const FGroundTTables& GroundT()
	{
		static TNMTableCache<FGroundTTables> Cache;
		return Cache.Get([](FGroundTTables& T)
		{
			const UNMMoveTuningData& D = UNMMoveTuningData::Get();
			(void)D;
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Clips = [](const TArray<TSoftObjectPtr<UAnimMontage>>& L, int32* Out, int32 N, int32 Less) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I].IsNull() ? 0 : NMMoveTuning::AnimId(L[I]) - Less; } };
			(void)Ints; (void)Floats; (void)Clips;
			Clips(D.LyingLoops, T.Loops, 6, 0);
			Ints(D.GroundGrappleSlots, T.Tbl, 8);
		});
	}
}

namespace
{
	FVector2D GDir(float Deg) { return FVector2D(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg))); }
	float GYaw(const FVector2D& D) { return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); }
	/** Port yaw (0 = +x) -> NM 12-bit angle (0 = +z, 0x400 = +x), 0..0xFFF. */
	int32 ToNM(float Yaw) { return NM::DegToAngle(90.f - Yaw) & 0xFFF; }
	float NMToYaw(int32 A) { return FRotator::NormalizeAxis(90.f - NM::AngleToDeg(A & 0xFFF)); }
	/** func_8012E294 */
	int32 Wrap12(int32 D)
	{
		D &= 0xFFF;
		return D > 0x800 ? D - 0x1000 : D;
	}
	float NMUnits(int32 U) { return float(U) * (360.f / 4096.f); }
	constexpr uint32 GMaskWhole = 0xFFFFE, GMaskPelvis = 0x2;
	constexpr int32 GMaskABLR = int32(ENMButton::A) | int32(ENMButton::B) | int32(ENMButton::L) | int32(ENMButton::R);
	/** D_8014D258 */
	const int32 OctantBits[8] = { 0x800, 0x900, 0x100, 0x500, 0x400, 0x600, 0x200, 0xA00 };
	/** func_80132F28 */
	int32 DirIndex(int32 Bits)
	{
		switch (Bits & 0xF00)
		{
		case 0x800: return 1;
		case 0x900: return 2;
		case 0x100: return 3;
		case 0x500: return 4;
		case 0x400: return 5;
		case 0x600: return 6;
		case 0x200: return 7;
		case 0xA00: return 8;
		default: return 0;
		}
	}
	/** D_8014D234 */
	int32 DirAngle(int32 Dir)
	{
		static const int32 T[9] = { 0, 0, 0x200, 0x400, 0x600, 0x800, -0x600, -0x400, -0x200 };
		return T[FMath::Clamp(Dir, 0, 8)];
	}
	int32 PostureOf(const UAnimMontage* Seq)
	{
		int32 P = -1;
		if (Seq)
		{
			NMNotifies::FindEvent(Seq, ENMEvent::Posture, P);
		}
		return P;
	}
	/** func_80130690 */
	int32 GWalkIndex(float D)
	{
		const float A = FMath::Abs(D) * 4096.f / 360.f;
		if (A <= float(0x154)) return 0;
		if (A >= float(0x6AB)) return 3;
		if (D < 0.f) return A < float(0x38E) ? 1 : 2;
		return A < float(0x38E) ? 5 : 4;
	}
	const FName GWalkFields[6] = { "WalkForward", "WalkLeftBack", "WalkLeft", "WalkBack", "WalkRight", "WalkRightBack" };
}

int32 ANMWrestler::AnimA2() const
{
	return FMath::Max(0, AnimLengthFrames(CurAnim) - AnimAge);
}

int32 ANMWrestler::CurAnimId() const
{
	if (!CurAnim)
	{
		return -1;
	}
	const FString S = CurAnim->GetName();
	return S.StartsWith(TEXT("A_")) ? int32(FParse::HexNumber(*S.Mid(2))) : -1;
}

void ANMWrestler::PlayNM(int32 Id, int32 Blend, bool bRestart)
{
	// func_8012F848 ignores the id already playing; func_8012F980 restarts it
	if (!bRestart && CurAnimId() == Id)
	{
		return;
	}
	UAnimMontage* Seq = NMAnim(Id);
	if (!Seq)
	{
		static TSet<FString> Logged;   // once per wrestler and id (a missing loop would log every update)
		const FString Key = FString::Printf(TEXT("%s/%04X"), *Row.DisplayName, Id);
		if (!Logged.Contains(Key))
		{
			Logged.Add(Key);
			UE_LOG(LogNMGround, Error, TEXT("%s: anim A_%04X is missing (bake it: Docs/NM_GroundMechanics.md 9)"), *Row.DisplayName, Id);
		}
		// NM committed the facing at once; the port defers it to the next PlayAnim, which a missing anim never reaches: apply it now
		if (PendingTurn != 0.f)
		{
			Facing = PrevFacing = FRotator::NormalizeAxis(Facing + PendingTurn);
			PendingTurn = 0.f;
		}
	}
	PlayAnim(Seq, false, Blend);
}

int32 ANMWrestler::DPadBits(const FNMPadFrame& Pad, float CameraYawDeg) const
{
	// NM reads world-absolute D-pad bits; the port's pads carry the direction on the stick
	const int32 Raw = Pad.Held & 0xF00;
	if (Raw || Pad.Stick.Size() < Config->StickThreshold)
	{
		return Raw;
	}
	const FVector2D W = StickToWorld(Pad.Stick, CameraYawDeg);
	return OctantBits[((ToNM(GYaw(W)) + 0x100) >> 9) & 7];
}

int32 ANMWrestler::MashTickN(const FNMPadFrame& Pad, int32 Threshold)
{
	// presses ignored for 2 updates after an accepted one
	if (MashCooldown < 2)
	{
		++MashCooldown;
		return 0;
	}
	if (!(Pad.Pressed & GMaskABLR))
	{
		return 0;
	}
	MashCooldown = 0;
	if (++MashCount < Threshold)
	{
		return 2;
	}
	MashCount = 0;
	return 1;
}

bool ANMWrestler::InputsFree() const
{
	const ANMReferee* R = Referee();
	return !(R && R->NoCount());
}

int32 ANMWrestler::GroundPairCollide(float PairDiv, uint32 Mask, float SoloDiv, ENMState PartnerState)
{
	if (Opponent && Opponent->State == PartnerState)
	{
		return WorldCollide(PairDiv, Mask, 0, Opponent, true);
	}
	return WorldCollide(SoloDiv, Mask, 0, nullptr, false);
}

bool ANMWrestler::SettleLyingLoop()
{
	// func_8013026C
	const int32 Id = CurAnimId();
	if ((Id >= 0x324D && Id <= 0x3264) || Algo::Find(GroundT().Loops, Id) || StyleLoops.Contains(CurAnim) || StyleSitLoops.Contains(CurAnim))
	{
		return true;
	}
	if (!CurAnim)
	{
		return false;
	}
	CommitAnimEnd();
	int32 P = -1;
	NMNotifies::FindEvent(CurAnim, ENMEvent::Posture, P);
	if (P >= 20 && P <= 47)
	{
		PostureF80(P);
		DownPosture = P;
		PlayNM(LyingAnimOf(P), 1);
	}
	return false;
}

void ANMWrestler::BackToLying(int32 Posture)
{
	ReturnToLying(Posture);
	LastAction = FString::Printf(TEXT("down (%d upd)"), DownTimer);
}

float ANMWrestler::GroundPushDivisor(bool& bHandled) const
{
	// func_8012C164
	bHandled = true;
	auto PairRule = [this](ENMState Partner)
	{
		int32 Limit = 255;
		NMNotifies::FindEvent(CurAnim, ENMEvent::PairPush, Limit);
		return (Opponent->State == Partner && AnimFrame <= Limit) ? 0.f : 4.f;
	};
	switch (State)
	{
	case ENMState::GetUp:
		if (bQuickGetUp)
		{
			return 4.f;
		}
		return GetUpStep == 1 ? 8.f : (GetUpStep == 4 || GetUpStep == 5) ? 4.f : 0.f;
	case ENMState::GroundGrapple:
		return (GroundStep == 7 || GroundStep == 8) ? PairRule(ENMState::GroundVictim) : 0.f;
	case ENMState::GroundVictim:
		return (GroundStep == 4 || GroundStep == 5) ? PairRule(ENMState::GroundGrapple) : 0.f;
	case ENMState::RollOver:
		return RollStep == 4 ? PairRule(ENMState::RolledOver) : 0.f;
	case ENMState::RolledOver:
		return RollStep == 2 ? PairRule(ENMState::RollOver) : 0.f;
	case ENMState::HunchTurn:
		return HunchTurnStep == 1 ? PairRule(ENMState::HunchTurned) : 0.f;
	case ENMState::HunchTurned:
		return HunchTurnStep == 1 ? PairRule(ENMState::HunchTurn) : 0.f;
	default:
		bHandled = false;
		return 0.f;
	}
}

void ANMWrestler::BeginF80(bool bSavePre)
{
	// func_800E5890: at the start of every handler pass (a re-run masks again)
	if (bSavePre)
	{
		const ANMWrestler* Partner = PartnerBody();
		F96 = Partner ? Partner->F80 : F80;
	}
	F80 &= 0xF810;
	CollideBits = 0;
	F4Bits = 0;
	if (bSavePre)
	{
		F80PreState = State;
		F80PreTurnStep = TurnStep;
		F80PrePinStep = PinStep;
	}
	if (!InputsFree())
	{
		F80 |= 1;
	}
}

void ANMWrestler::PostureF80(int32 Posture)
{
	if (Posture >= 20 && Posture <= 47)
	{
		if (Posture == 44 || Posture == 45)
		{
			F80 |= 0x10;
		}
		else
		{
			F80 &= ~0x10;
		}
	}
}

void ANMWrestler::EndF80()
{
	switch (State)
	{
	case ENMState::Taunt:
		if (TauntStep == 7 || TauntStep == 10)
		{
			F80 |= 1;
		}
		break;
	case ENMState::Down:
		if (!bRollingAway && DownStep < 4)
		{
			F80 |= (StateSetUpdate == CurrentUpdate) ? 9 : 8;
		}
		PostureF80(DownPosture);
		break;
	case ENMState::Hunched:
		if (bHunchBusy)
		{
			F80 |= 1;
		}
		break;
	case ENMState::Apron:
		if (ApronBusy > 0)
		{
			F80 |= 1;
		}
		break;
	case ENMState::HitReact:
		if (bDownReact)
		{
			F80 |= 9;
		}
		break;
	case ENMState::Run: case ENMState::Ropes:
		F80 |= 0x20;
		break;
	case ENMState::Lockup: case ENMState::GrappleHold: case ENMState::GrappleDecode: case ENMState::Grappled: case ENMState::ChangePosition:
	case ENMState::GrappleBreak:
		F80 |= 1;
		break;
	case ENMState::HoldAttacker:
		if (CurMove.Continuation == 2)
		{
			F80 |= 0x140;
		}
		else if (!bInExit)
		{
			F80 |= 0x140 | ((CurMove.Part2Flags & 8) ? 0x400 : 0);
		}
		break;
	case ENMState::HoldVictim:
		if (CurMove.Continuation == 2)
		{
			F80 |= bInExit ? 9 : 0x180;
		}
		else if (!bInExit)
		{
			F80 |= 0x180 | ((CurMove.Part2Flags & 8) ? 0x400 : 0);
		}
		break;
	case ENMState::RingTransit:
		if (TransitStep == 0)
		{
			F80 |= 1;
		}
		break;
	case ENMState::PickUp:
		if (PickStep <= 2)
		{
			F80 |= 1;

		}
		break;
	case ENMState::PickedUp:
		if (PickStep <= 1)
		{
			F80 |= 1;
		}
		break;
	case ENMState::Turnbuckle:
		if (F80PreState == ENMState::Turnbuckle && F80PreTurnStep == 1 && TurnStep == 2)
		{
			F80 |= 1;
		}
		if (TurnStep == 2)
		{
			F80 |= 4;
		}
		if (TurnStep == 4)
		{
			F80 |= 4;
		}
		if (TurnStep == 3)
		{
			int32 First = 0, Last = -1;
			if (CurAnim && NMNotifies::FindWindow(CurAnim, ENMWindow::Invulnerable, First, Last) && AnimFrame < First)
			{
				F80 |= 4;
			}
		}
		break;
	case ENMState::Dive:
		F80 |= 4;
		break;
	case ENMState::TagIn: case ENMState::TagOut:
		F80 |= 1;
		break;
	case ENMState::PinApproach:
		if (F80PreState != ENMState::PinApproach || F80PrePinStep <= 2)
		{
			F80 |= 1;
		}
		break;
	case ENMState::PinCovered:
		F80 |= 9;
		break;
	case ENMState::ObjectAction:
		if (ObjAction == EObjAction::Crowd && CurAnim != NMAnim(0x3056))
		{
			F80 |= 1;
		}
		break;
	default:
		break;
	}
	// func_80118368
	const int32 F = FMath::Max(AnimFrame, 1);
	const int32 Id = CurAnimId();
	int32 DownFrom = 255;
	const bool bPastDown = CurAnim && NMNotifies::FindEvent(CurAnim, ENMEvent::DownFrame, DownFrom) && F >= DownFrom
		&& Id != 0x30E7 && Id != 0x31C9;
	if (bPastDown)
	{
		F80 |= 8;
		PostureF80(PostureOf(CurAnim));
	}
	if (!(F80 & 9))
	{
		int32 First = 0, Last = -1;
		if (CurAnim && NMNotifies::FindWindow(CurAnim, ENMWindow::Invulnerable, First, Last) && F >= First && F <= Last)
		{
			F80 |= 1;
		}
	}
	static const bool bLogGround = FParse::Param(FCommandLine::Get(), TEXT("NMLogGround"));
	if (bLogGround)
	{
		UE_LOG(LogNMGround, Log, TEXT("NMGND %s u%d %s step %d f80 %04X cb %03X"), *Row.DisplayName, CurrentUpdate,
			*UEnum::GetValueAsString(State), State == ENMState::GetUp ? GetUpStep : GroundStep, F80, CollideBits);
	}
}

int32 ANMWrestler::GetUpAnimId() const
{
	// func_8013FEF4
	const bool bSpecialLying = DownPosture == 44 || DownPosture == 45;
	const bool bFaceDown = (DownPosture & 1) != 0;
	const int32 First = bSpecialLying ? (bFaceDown ? 0x2FD5 : 0x2FBC) : (bFaceDown ? 0x2F7E : 0x2F79);
	if (IsSpecial())
	{
		return bSpecialLying ? First : (bFaceDown ? 0x2F87 : 0x2F86);
	}
	if (bQuickGetUp)
	{
		return First;
	}
	const int32 BE = int32(LastDamage), AA = int32(Condition);
	int32 K;
	if (BE >= 30) K = bSpecialLying ? 2 : 3;
	else if (BE >= 22) K = 2;
	else if (BE < 15 || AA < 64) K = AA < 64 ? 2 : AA < 128 ? 1 : 0;
	else K = 1;
	return First + K;
}

void ANMWrestler::StartGetUp(bool bFromLying)
{
	// state 0x4F (func_8013FBB8)
	SetState(ENMState::GetUp);
	bQuickGetUp = false;
	WalkDir = -1;
	if (!bFromLying)
	{
		GetUpStep = 3;
		GetUpPhase = 1;
		GetUpB2 = 60;
		FNMPadFrame None;
		StepGetUp(None, 0.f);
		return;
	}
	const int32 Id = GetUpAnimId();
	PlayNM(Id, 6);
	GetUpB2 = 60;
	GetUpStep = 1;
	GetUpPhase = 0;
	LastAction = FString::Printf(TEXT("getting up (A_%04X)"), Id);
}

void ANMWrestler::StartQuickGetUp(int32 Step)
{
	// state 0x4E (func_8013F9DC)
	SetState(ENMState::GetUp);
	bQuickGetUp = true;
	WalkDir = -1;
	GetUpStep = Step;
	GetUpPhase = Step <= 1 ? 0 : 1;
}

void ANMWrestler::StepGetUp(const FNMPadFrame& Pad, float CameraYawDeg)
{
	auto Stand = [this]()
	{
		PlayNM(0x2F7D, 1);
		const int32 D = Wrap12(ToNM(YawToOpponent()) - ToNM(Facing));
		StandTurnNM = D / FMath::Max(1, AnimLengthFrames(CurAnim));
		GetUpStep = 4;
		GetUpPhase = 1;
	};
	if (bQuickGetUp)
	{
		switch (GetUpStep)
		{
		case 0:
			PlayNM(GetUpAnimId(), 6);
			GetUpStep = 1;
			LastAction = TEXT("getting up (quick)");
			return;
		case 1:
			if (AnimA2() != 1)
			{
				return;
			}
			CommitAnimEnd();
			PlayNM(0x2F8B, 1);
			GetUpStep = 3;
			GetUpPhase = 1;
			return;
		case 2:
			GetUpStep = 3;
			[[fallthrough]];
		case 3:
			if (InputsFree())
			{
				if (TryGroundGrapple(Pad, CameraYawDeg))
				{
					bCrouched8 = true;
					return;
				}
				if (AnalogDeflected(Pad))   // the analog stick, never the walk stick
				{
					SetState(ENMState::Taunt);
					TauntStep = 2;
					RerunHandler();
					return;
				}
				// func_8013F2B4
			}
			Stand();
			return;
		case 4:
			Facing = FRotator::NormalizeAxis(Facing - NMUnits(StandTurnNM));
			if (AnimA2() < 2)
			{
				CommitAnimEnd();
				SetState(ENMState::Recover);
			}
			return;
		default:
			return;
		}
	}
	{
		switch (GetUpStep)
		{
		case 1:
			if (AnimA2() >= 1)
			{
				return;
			}
			CommitAnimEnd();
			GetUpPhase = 1;
			if (InputsFree() && Pad.IsHeld(ENMButton::R))
			{
				PlayNM(0x2F8B, 1);
				GetUpStep = 2;
				LastAction = TEXT("getting up (crouched)");
				return;
			}
			GetUpStep = 3;
			RerunHandler();
			return;
		case 2:
		{
			TryTargetSwitch(Pad);
			TurnToward(YawToOpponent(), NM::AngleToDeg(0x71));
			if (AnalogDeflected(Pad))
			{
				SetState(ENMState::Taunt);
				TauntStep = 2;
				RerunHandler();
				return;
			}
			if (Pad.IsHeld(ENMButton::L))
			{
				PlayNM(0x2F8C, 1);
				GetUpStep = 5;
				LastAction = TEXT("crouch roll");
				return;
			}
			--GetUpB2;
			if (Pad.IsHeld(ENMButton::R))
			{
				if (GetUpB2 < 0)
				{
					GetUpStep = 3;
					return;
				}
				if (Pad.IsHeld(ENMButton::A))
				{
					StartCrouchGrab();
					return;
				}
				if (Pad.IsHeld(ENMButton::B))
				{
					StartCrouchStrike();
					return;
				}
				return;
			}
			GetUpStep = 3;
			return;
		}
		case 3:
			Stand();
			return;
		case 4:
			Facing = FRotator::NormalizeAxis(Facing - NMUnits(StandTurnNM));
			if (AnimA2() < 1)
			{
				GetUpFinish(Pad, CameraYawDeg);
			}
			return;
		case 5:
			if (AnimA2() < 1)
			{
				GetUpFinish(Pad, CameraYawDeg);
			}
			return;
		default:
			return;
		}
	}
}

void ANMWrestler::GetUpFinish(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// func_8013FE48
	CommitAnimEnd();
	GetUpPhase = 1;
	const bool bGetUpAttack = TagAllowedOut() || Location == ENMLocation::Floor;
	if (bGetUpAttack && Pad.IsHeld(ENMButton::B))
	{
		SetState(ENMState::GrappleStart);
		bStrikeLatch = true;
		LatchUpdates = 1;
		bGrappleVictimDummy = false;
		LastAction = TEXT("get-up strike...");
		RerunHandler();
		return;
	}
	if (bGetUpAttack && Pad.IsHeld(ENMButton::A))
	{
		SetState(ENMState::GrappleStart);
		LatchUpdates = 1;
		bGrappleVictimDummy = false;
		LastAction = TEXT("get-up grab...");
		RerunHandler();
		return;
	}
	SetState(ENMState::Recover);
}

void ANMWrestler::StartCrouchStrike()
{
	// state 0x25 (func_80123A78)
	const FNMMoveRow* Crouch = FindMoveBySlot(0xD9);
	if (!Crouch || !Crouch->AttackerMontage.Get())
	{
		UE_LOG(LogNMGround, Error, TEXT("%s: crouch strike slot 0xD9 is not exported / baked (Docs/NM_GroundMechanics.md 9): standing up"), *Row.DisplayName);
		GetUpStep = 3;
		return;
	}
	StartSlotStrike(*Crouch);
	CurMove.Grapple = ENMGrapple::CrouchStrike;
	LastAction = FString::Printf(TEXT("crouch strike: %s"), *Crouch->MoveName);
}

void ANMWrestler::StartCrouchGrab()
{
	// state 0x50 at step 7 (func_80125900)
	SetState(ENMState::GrappleAttempt);
	bCrouchGrab = true;
	bStrongGrapple = IsSpecial();
	bSpecialAtAttempt = IsSpecial();
	bGrappleVictimDummy = false;
	PlayNM(0x2E76, 3);
	LastAction = TEXT("crouch grab attempt");
}

void ANMWrestler::StepRecover(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// state 0x30 (func_800E7CA0)
	F80 |= 1;
	if (StateFrame == 0)
	{
		RecoverPosture = PostureOf(CurAnim);
		const int32 P = RecoverPosture;
		const int32 Blend = Location == ENMLocation::Apron ? 0 : 1;
		switch (P)
		{
		case 0: case 1: case 13: case 49:
			if (HeldObject)
			{
				PlayAnim(BaseAnim("Idle"), true, Blend);
				return;
			}
			if (Location == ENMLocation::Apron)
			{
				SettleOnApron(false);
				return;
			}
			PlayRecoverAnim(P == 1 ? 0x30E7 : 0x31C9, Blend);
			return;
		case 2:
			PlayNM(0x2F8B, Blend);
			return;
		case 3:
			StartDazed();
			return;
		case 4:
			if (Location == ENMLocation::Apron)
			{
				SettleOnApron(true);
				return;
			}
			PlayRecoverAnim(0x31C9, Blend);
			return;
		case 9:
			PlayNM(0x2F3C, Blend);
			return;
		case 12:
			StartForcedRun();
			return;
		default:
			if (P >= 20 && P <= 47)
			{
				DownPosture = P;
				bDownFaceUp = (P & 1) == 0;
				PlayNM(LyingAnimOf(P), Blend);
				return;
			}
			PlayRecoverAnim(0x30E7, Blend);
			return;
		}
	}
	const int32 P = RecoverPosture;
	const bool bRise = bRise8A10;
	bRise8A10 = false;
	if (P == 2)
	{
		if (bRise)
		{
			SetState(ENMState::GetUp);
			bQuickGetUp = false;
			GetUpStep = 2;
			GetUpPhase = 1;
			GetUpB2 = 60;
		}
		else
		{
			StartQuickGetUp(2);
		}
		RerunHandler();
		return;
	}
	if (P >= 20 && P <= 47)
	{
		if (bRise)
		{
			StartGetUp(true);
		}
		else
		{
			StartQuickGetUp(0);
			RerunHandler();
		}
		return;

	}
	if (P == 3)
	{
		StartDazed();
		return;
	}
	if (P == 4)
	{
		StartHunched();
		return;
	}
	if (P == 9)
	{
		SetState(ENMState::Turnbuckle);
		TurnStep = 2;
		HoldTop = 0;
		RerunHandler();
		return;

	}
	if (bStrikeDucked && (P == 0 || P == 1 || P == 13 || P == 49) && NMAnim(0x3114))
	{
		SetState(ENMState::GrappleAttempt);
		bAttemptWhiff = true;
		bCrouchGrab = false;
		bApronGrab = false;
		bReachUnder = false;
		PlayNM(0x3114, 3);
		StateFrame = 1;
		LastAction = TEXT("strike ducked: spun round");
		return;
	}
	ToIdle();
}

void ANMWrestler::PlayRecoverAnim(int32 Id, int32 Blend)
{
	if (!NMAnim(Id))
	{
		// 0x31C9 missing: show 0x30E7 instead, logged once per wrestler and id
		static TSet<FString> Logged;
		const FString Key = FString::Printf(TEXT("%s/%04X"), *Row.DisplayName, Id);
		if (!Logged.Contains(Key))
		{
			Logged.Add(Key);
			UE_LOG(LogNMGround, Error, TEXT("%s: recovery anim A_%04X is missing (bake it): 0x30E7 shown"), *Row.DisplayName, Id);
		}
		Id = 0x30E7;
	}
	PlayNM(Id, Blend);
}

bool ANMWrestler::TryGroundGrapple(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// func_8013E870
	const int32 Held = (Pad.Held & ~0xF00) | DPadBits(Pad, CameraYawDeg);
	const bool bA = (Held & int32(ENMButton::A)) != 0;
	if (!bA && (!(Held & int32(ENMButton::CLeft)) || !(Held & 0xF00) || !(Location == ENMLocation::Ring || Location == ENMLocation::Floor)))
	{
		return false;
	}
	ANMWrestler* V = Opponent;
	if (!V || (V->F80 & 9) != 8 || Location != V->Location || Location == ENMLocation::Apron)
	{
		return false;
	}
	const FVector2D Me = PelvisWorld();
	FVector2D Centre;
	float Radius = 0.f;
	V->LyingEllipse(Me, Centre, Radius);
	if (FVector2D::Distance(Me, Centre) >= 100.f + Radius)
	{
		return false;
	}
	bCrouched8 = false;
	ReleaseHeld(0);
	WalkDir = -1;
	SetState(ENMState::GroundGrapple, ENMSet::Pair);
	V->SetState(ENMState::GroundVictim, ENMSet::Pair);
	V->WalkDir = -1;
	GroundStep = 0;
	V->GroundStep = 0;
	Ground9C = 0;
	V->Ground9C = 0;
	GroundEB = bA ? 0 : 0x20;
	if ((Held & 0xC000) == 0xC000 && IsSpecial())
	{
		GroundEB |= 0x10;
	}
	bGroundTried = bGroundArmed = false;
	LastAction = bA ? TEXT("ground grapple") : TEXT("ground (C-left)");
	V->LastAction = TEXT("grabbed on the ground");
	return true;
}

void ANMWrestler::StepGroundGrapple(const FNMPadFrame& Pad, float CameraYawDeg)
{
	ANMWrestler* V = Opponent;
	if (!V)
	{
		SetState(ENMState::Recover);
		return;
	}
	for (int32 Pass = 0; Pass < 4; ++Pass)
	{
		switch (GroundStep)
		{
		case 0:
			if (!bCrouched8)
			{
				F80 |= 1;
				UAnimMontage* Walk = BaseAnim(GWalkFields[GWalkIndex(FMath::FindDeltaAngleDegrees(Facing, 90.f))]);
				PlayAnim(Walk ? Walk : BaseAnim("Idle"), true, 3);
			}
			else
			{
				PlayNM(0x2F8D, 3);
			}
			GroundStep = 1;
			return;
		case 1:
		{
			if (V->GroundStep == 0)
			{
				V->SettleLyingLoop();
			}
			const bool bFaceDown = (V->DownPosture & 1) != 0;
			const bool bSpecialLying = (V->F80 & 0x10) != 0;
			if (bFaceDown)
			{
				GroundEB |= 2;
			}
			FVector2D P = V->PelvisWorld();
			if (bSpecialLying)
			{
				float R = 0.f;
				V->LyingEllipse(PelvisWorld(), P, R);
			}
			const int32 D = FMath::Abs(Wrap12(ToNM(V->Facing) - ToNM(GYaw(P - PelvisWorld()))));
			if (bFaceDown ? D > 0x400 : D < 0x400)
			{
				GroundEB |= 1;
			}
			UE_LOG(LogNMGround, Log, TEXT("%s: ground side: his posture %d facing %.1f anim %s, my pelvis (%.1f,%.1f), his point (%.1f,%.1f) pelvis (%.1f,%.1f), d 0x%03X -> %s"),
				*Row.DisplayName, V->DownPosture, V->Facing, *GetNameSafe(V->CurAnim), PelvisWorld().X, PelvisWorld().Y, P.X, P.Y,
				V->PelvisWorld().X, V->PelvisWorld().Y, D, (GroundEB & 1) ? TEXT("head") : TEXT("feet"));
			float Along;
			const bool bSeat = !(GroundEB & 0x20) && bSpecialLying;
			if (GroundEB & 1)
			{
				Along = bSeat ? (bFaceDown ? -130.f : -80.f) : -130.f;
			}
			else
			{
				Along = bSeat ? (bFaceDown ? 110.f : 140.f) : 150.f;
			}
			if (bFaceDown)
			{
				Along = -Along;
			}
			GroundTarget = V->Ground + GDir(V->Facing) * Along;
			PathBegin(GroundTarget);
			GroundStep = 2;
			continue;
		}
		case 2:
		{
			F80 |= 1;
			PathCollide(4.f, GMaskWhole);
			const bool bPathDone = PathAdvance();
			const float ToHim = YawToOpponent();
			const bool bTurned = FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, ToHim)) < NM::AngleToDeg(0x155);
			TurnToward(ToHim, NM::AngleToDeg(0x155));
			if (!bPathDone || !bTurned)
			{
				return;
			}
			if (!bCrouched8)
			{
				PlayNM(0x2F88, 2);
			}
			GroundStep = 3;
			return;
		}
		case 3:
			if (AnimA2() >= 1 && !bCrouched8)
			{
				return;
			}
			if (!(GroundEB & 0x20))
			{
				GroundStep = 4;
				RerunHandler();
				return;
			}
			if (!Pad.IsHeld(ENMButton::CLeft) || !(Location == ENMLocation::Ring || Location == ENMLocation::Floor))
			{
				SetState(ENMState::RollOver, ENMSet::PairRerun);
				RollStep = 3;
				V->SetState(ENMState::RolledOver, ENMSet::PairRerun);
				V->RollStep = 1;
				Ground9C = 0;
				RerunHandler();
				V->RerunHandler();
				return;
			}
			DragDist = float(FVector2D::Distance(Ground, V->Ground));
			DragAngleNM = ToNM(GYaw(Ground - V->Ground));
			GroundStep = 6;
			RerunHandler();
			return;
		case 4:
		{
			WorldCollide(4.f, GMaskWhole, 0, V, true);
			const bool bSpecialLying = (V->F80 & 0x10) != 0;
			const int32 Slot0 = GroundT().Tbl[4 * (GroundEB & 1) + (bSpecialLying ? 2 : 0) + ((GroundEB & 2) ? 1 : 0)];
			const ANMWrestler* Src = (GroundEB & 0x10) ? V : this;
			const FNMAIProfile Prof = FNMAISense::Profile(Src);
			// params+0x3C is not in the ROM params: it is ORed in at moveset load
			const int32 P3C = int32(Prof.P3C >> 16);
			int32 S = Slot0;
			if ((GroundEB & 0x10) || (IsSpecial() && !bSpecialLying))
			{
				if (Slot0 == 0xEC && (P3C & 0x1000)) S = 0x9B;
				else if (Slot0 == 0xEE && (P3C & 0x2000)) S = 0x9C;
				else if (Slot0 == 0xF0 && (P3C & 0x4000)) S = 0x9D;
				else if (Slot0 == 0xF2 && (P3C & 0x8000)) S = 0x9E;
			}
			UE_LOG(LogNMGround, Log, TEXT("%s: ground move pick EB 0x%02X slot0 0x%02X special %d lying-special %d params+0x3C 0x%04X owned 0x9B %d -> slot 0x%02X"),
				*Row.DisplayName, GroundEB, Slot0, IsSpecial() ? 1 : 0, bSpecialLying ? 1 : 0, P3C, Prof.Owns(0x9B) ? 1 : 0, S);
			if (bGroundArmed || (V->Ground9C & 0x10))
			{
				Ground9C |= 2;
				if (const FNMMoveRow* Rev = V->FindMoveBySlot(Slot0 + 1))
				{
					StartImmediateCounter(V, *Rev, TEXT("ground reversal!"), 2, 6);
					return;
				}
				UE_LOG(LogNMGround, Error, TEXT("%s: ground reversal armed but %s has no slot 0x%02X (not exported)"),
					*Row.DisplayName, *V->GetDisplayName(), Slot0 + 1);
			}
			const FNMMoveRow* Move = Src->FindMoveBySlot(S);
			if (!Move)
			{
				UE_LOG(LogNMGround, Error, TEXT("%s: ground slot 0x%02X is not exported"), *Row.DisplayName, S);
				SetState(ENMState::Recover);
				V->BackToLying(V->DownPosture);
				return;
			}
			Ground9C |= 1;
			CurMove = *Move;
			StartPairMove(V, CurMove, 2, 6, 0.f, false);
			LastAction = FString::Printf(TEXT("ground: %s"), *Move->MoveName);
			return;
		}
		case 6:
		{
			Ground9C |= 4;
			const int32 Start = ((GroundEB & 1) ? 0x3026 : 0x302E) + ((GroundEB & 2) ? 0x10 : 0);
			if (CurAnimId() != Start && CurAnimId() != Start + 2)
			{
				GroundAnimId = Start;
				PlayNM(Start, 0);
				LastAction = TEXT("drag");
			}
			WorldCollide(4.f, GMaskWhole, 0, V, false);
			if (AnimA2() > 0)
			{
				return;
			}
			GroundAnimId = Start + 2;
			PlayNM(GroundAnimId, 0);
			bLoopWrapAnchored = true;
			GroundStep = 7;
			return;
		}
		case 7:
		{
			if (!(V->Ground9C & 0x10))
			{
				bool bTurning = false;
				const int32 Dir = DirIndex(DPadBits(Pad, CameraYawDeg));
				if (Dir)
				{
					const int32 D = Wrap12(ToNM(Facing) - DirAngle(Dir));
					if (FMath::Abs(D) < 0x600)
					{
						const int32 R = D < 0 ? -0xE : 0xE;
						Facing = FRotator::NormalizeAxis(Facing - NMUnits(R));
						V->Facing = FRotator::NormalizeAxis(V->Facing - NMUnits(R));
						DragAngleNM = (DragAngleNM + R) & 0xFFF;
						bTurning = true;
					}
				}
				Ground = V->Ground + GDir(NMToYaw(DragAngleNM)) * DragDist;
				if (bTurning)
				{
					const FVector2D Step = GDir(Facing) * 2.f;
					Ground += Step;
					V->Ground += Step;
				}
			}
			if (AnimA2() < 1)
			{
				if (!Pad.IsHeld(ENMButton::CLeft))
				{
					V->Ground9C |= 8;
				}
				if (!(V->Ground9C & 0x18))
				{
					PlayNM(GroundAnimId, 1, true);
				}
				else
				{
					Ground9C |= 0x20;
					GroundAnimId += 4;
					PlayNM(GroundAnimId, 1);
					GroundStep = 8;
				}
			}
			CollideBits = WorldCollide(1.f, GMaskWhole, 0, V, false);
			return;
		}
		case 8:
			GroundPairCollide(2.f, GMaskWhole, 2.f, ENMState::GroundVictim);
			if (AnimA2() < 2)
			{
				CommitAnimEnd();
				SetState(ENMState::Recover);
			}
			return;
		default:
			return;
		}
	}
}

void ANMWrestler::StepGroundVictim(const FNMPadFrame& Pad)
{
	// state 0x47 (func_80136AA8)
	F80 |= 9;
	ANMWrestler* A = Opponent;
	if (!A)
	{
		BackToLying(DownPosture);
		return;
	}
	switch (GroundStep)
	{
	case 0:
		SettleLyingLoop();
		GroundStep = 1;
		[[fallthrough]];
	case 1:
		// func_80136FBC: the victim's one reversal try
		if (A->State == ENMState::GroundGrapple && !A->bGroundTried && (IsSpecial() || !A->IsSpecial()) && (Pad.Pressed & GMaskABLR))
		{
			A->bGroundTried = true;
			A->bGroundArmed = ReversalRoll(0, A);
			LastAction = A->bGroundArmed ? TEXT("ground reversal ready") : TEXT("ground reversal failed");
		}
		if (A->State == ENMState::GroundGrapple && (A->Ground9C & 4))
		{
			PlayNM(A->GroundAnimId + 1, 6);
			GroundStep = 3;
			return;
		}
		if (A->State != ENMState::GroundGrapple)
		{
			UE_LOG(LogNMGround, Warning, TEXT("%s: ground victim without an attacker (%s): lying again"), *Row.DisplayName, *UEnum::GetValueAsString(A->State));
			BackToLying(DownPosture);
		}
		return;
	case 3:
		WorldCollide(4.f, GMaskWhole, 0, A, false);
		if (AnimA2() > 0)
		{
			return;
		}
		PlayNM(A->GroundAnimId + 1, 0);
		bLoopWrapAnchored = true;
		GroundStep = 4;
		return;
	case 4:
	{
		// func_80132E7C
		DownTimer -= 1;
		if (MashTickN(Pad, 8) == 1)
		{
			DownTimer -= 1;
		}
		if (FMath::RandRange(0, 999) <= 750)
		{
			DownTimer += 1;
		}
		if (DownTimer < 1)
		{
			if (!AnalogDeflected(Pad))
			{
				Ground9C |= 0x10;
				LastAction = TEXT("escaped the drag");
			}
			else
			{
				DownTimer = 0;
			}
		}
		if (AnimA2() < 1)
		{
			if (!(A->Ground9C & 0x20))
			{
				PlayNM(CurAnimId(), 1, true);
			}
			else
			{
				PlayNM(A->GroundAnimId + 1, 1);
				GroundStep = 5;
			}
		}
		WorldCollide(4.f, GMaskWhole, 0, A, false);
		return;
	}
	case 5:
	{
		GroundPairCollide(2.f, GMaskWhole, 2.f, ENMState::GroundGrapple);
		if (AnimA2() >= 1)
		{
			return;
		}
		const int32 P = CommitAnimEnd();
		if (Ground9C & 8)
		{
			BackToLying(P);
		}
		else
		{
			bRise8A10 = true;
			SetState(ENMState::Recover);
		}
		return;
	}
	default:
		return;
	}
}

bool ANMWrestler::TryRollOver()
{
	ANMWrestler* V = Opponent;
	if (!V || (V->F80 & 9) != 8 || Location != V->Location || Location == ENMLocation::Apron)
	{
		return false;
	}
	const FVector2D Me = PelvisWorld();
	FVector2D Centre;
	float Radius = 0.f;
	V->LyingEllipse(Me, Centre, Radius);
	if (FVector2D::Distance(Me, Centre) >= 100.f + Radius)
	{
		return false;
	}
	ReleaseHeld(0);
	WalkDir = -1;
	SetState(ENMState::RollOver, ENMSet::Pair);
	RollStep = 0;
	Ground9C = 0;
	V->SetState(ENMState::RolledOver, ENMSet::Pair);
	V->RollStep = 0;
	V->WalkDir = -1;
	LastAction = TEXT("walks over to roll him over");
	return true;
}

void ANMWrestler::StepRollOver()
{
	// state 0x36 (func_80111AF0)
	ANMWrestler* V = Opponent;
	if (!V)
	{
		SetState(ENMState::Recover);
		return;
	}
	// where he stands by the lying man, from D_80146190: across, along, and his facing against the other's
	static constexpr float Spot[4][3] = { { 0.f, -130.f, 0.f }, { -100.f, -25.f, 90.f }, { 0.f, 150.f, 180.f }, { 100.f, -25.f, -90.f } };
	const auto SideOf = [this, V]()
	{
		const int32 D = Wrap12(ToNM(V->Facing) - ToNM(YawToOpponent()));
		const int32 Side = FMath::Abs(D) > 0x600 ? 2 : FMath::Abs(D) < 0x200 ? 0 : (D >= 0 ? 3 : 1);
		return (V->DownPosture & 1) ? (Side + 2) & 3 : Side;
	};
	switch (RollStep)
	{
	case 0:
	{
		F80 |= 1;
		UAnimMontage* Walk = BaseAnim(GWalkFields[GWalkIndex(FMath::FindDeltaAngleDegrees(Facing, 90.f))]);
		PlayAnim(Walk ? Walk : BaseAnim("Idle"), true, 3);
		RollStep = 1;
		return;
	}
	case 1:
	{
		const float* At = Spot[SideOf()];
		const float Sign = (V->DownPosture & 1) ? -1.f : 1.f;
		RollFacing = FRotator::NormalizeAxis(V->Facing - At[2] + (Sign < 0.f ? 180.f : 0.f));
		PathBegin(V->Ground + GDir(V->Facing - 90.f) * (Sign * At[0]) + GDir(V->Facing) * (Sign * At[1]));
		RollStep = 2;
		[[fallthrough]];
	}
	case 2:
	{
		F80 |= 1;
		PathCollide(2.f, GMaskWhole);
		const bool bPathDone = PathAdvance();
		const bool bTurned = FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, RollFacing)) <= NM::AngleToDeg(0x71);
		TurnToward(RollFacing, NM::AngleToDeg(0x71));
		if (bPathDone && bTurned)
		{
			PlayNM(0x2F88, 2);
			RollStep = 3;
		}
		return;
	}
	case 3:
	{
		if (AnimA2() > 0)
		{
			return;
		}
		const int32 Side = SideOf();
		const bool bFaceDown = (V->DownPosture & 1) != 0;
		RollSide = Side;
		RollAnimId = (bFaceDown ? 0x3046 : 0x304E) + 2 * Side;
		PlayNM(RollAnimId, 0);
		Ground9C |= 1;
		RollStep = 4;
		LastAction = TEXT("rolling him over");
		return;
	}
	case 4:
		GroundPairCollide(2.f, GMaskPelvis, 2.f, ENMState::RolledOver);
		if (AnimA2() < 2)
		{
			CommitAnimEnd();
			SetState(ENMState::Recover);
		}
		return;
	default:
		return;
	}
}

void ANMWrestler::StepRolledOver()
{
	// state 0x37 (func_80111DA8)
	ANMWrestler* A = Opponent;
	switch (RollStep)
	{
	case 0:
		RollStep = 1;
		[[fallthrough]];
	case 1:
		F80 |= 9;
		if (A && A->State == ENMState::RollOver && (A->Ground9C & 1))
		{
			PlayNM(A->RollAnimId + 1, 6);
			RollStep = 2;
		}
		else if (!A || A->State != ENMState::RollOver)
		{
			BackToLying(DownPosture);
		}
		return;
	case 2:
	{
		F80 |= 1;
		GroundPairCollide(2.f, GMaskPelvis, 2.f, ENMState::RollOver);
		if (AnimA2() > 2)
		{
			return;
		}
		BackToLying(CommitAnimEnd());
		return;
	}
	default:
		return;
	}
}

bool ANMWrestler::TryHunchTurn()
{
	// func_8013EB58
	ANMWrestler* V = Opponent;
	if (!V || V->State != ENMState::Hunched || Location != V->Location || Location == ENMLocation::Apron
		|| FVector2D::Distance(PelvisWorld(), V->PelvisWorld()) >= 85.f)
	{
		return false;
	}
	WalkDir = -1;
	SetState(ENMState::HunchTurn, ENMSet::Pair);
	V->SetState(ENMState::HunchTurned, ENMSet::Pair);

	HunchTurnStep = 0;
	V->HunchTurnStep = 0;
	LastAction = TEXT("turning him around");
	V->LastAction = TEXT("turned around");
	return true;
}

void ANMWrestler::StepHunchTurn()
{
	// state 0x97 (func_800EAAE4)
	ANMWrestler* V = Opponent;
	GroundPairCollide(4.f, GMaskWhole, 4.f, ENMState::HunchTurned);
	if (!V)
	{
		SetState(ENMState::Recover);
		return;
	}
	if (HunchTurnStep == 0)
	{
		const int32 MyAngle = ToNM(YawToOpponent());
		const int32 D = FMath::Abs(Wrap12(MyAngle - ToNM(V->Facing)));
		V->HunchTargetNM = D < 0x400 ? (MyAngle + 0x800) & 0xFFF : MyAngle;
		const int32 U = Wrap12(V->HunchTargetNM - ToNM(V->Facing));
		PlayNM(U >= 0 ? 0x3111 : 0x3110, 3);
		HunchTurnNM = Wrap12(MyAngle - ToNM(Facing)) / 6;
		HunchTurnCount = 0;
		HunchTurnStep = 1;
	}
	if (++HunchTurnCount < 7)
	{
		Facing = FRotator::NormalizeAxis(Facing - NMUnits(HunchTurnNM));
	}
	if (AnimA2() < 2)
	{
		CommitAnimEnd();
		SetState(ENMState::Recover);
	}
}

void ANMWrestler::StepHunchTurned(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// state 0x98 (func_800EAC40)
	GroundPairCollide(4.f, GMaskWhole, 4.f, ENMState::HunchTurn);
	if (HunchTurnStep == 0)
	{
		HunchTurnCount = 0;
		HunchTurnNM = Wrap12(HunchTargetNM - ToNM(Facing)) / 20;
		HunchTurnStep = 1;
	}
	Facing = FRotator::NormalizeAxis(Facing - NMUnits(HunchTurnNM));
	if (CurAnimId() == 0x310D && AnimA2() < 1)
	{
		PlayAnim(BaseAnim("Idle"), true, 2);
	}
	if (++HunchTurnCount > 20)
	{
		if (CurAnimId() == 0x310C)
		{
			SetState(ENMState::Hunched);
			WalkDir = -1;
			HunchStep = 1;
			bHunchBusy = true;
		}
		else
		{
			ToIdle();
		}
	}
	(void)Pad;
	(void)CameraYawDeg;
}

