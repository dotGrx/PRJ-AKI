// ANMWrestler: the instant replay's record and presentation (NMReplay.h). The logic does not run during a replay, so sounds a
// state handler plays directly are not heard, except the body-on-object sound, recorded as key bits.

#include "Wrestler/NMWrestler.h"

#include "Match/NMReplay.h"
#include "Wrestler/NMAnimInstance.h"
#include "Wrestler/NMAnimNotifies.h"
#include "FX/NMMatchFX.h"
#include "Arena/NMRopes.h"
#include "Arena/NMRingActor.h"
#include "Wrestler/NMHandParts.h"
#include "Audio/NMMusic.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"

namespace
{
	FVector2D ReplayYawDir(float Deg)
	{
		const float R = FMath::DegreesToRadians(Deg);
		return FVector2D(FMath::Cos(R), FMath::Sin(R));
	}

	FVector2D ReplayLocalToWorld(const FVector2D& Local, float Deg)
	{
		const FVector2D F = ReplayYawDir(Deg);
		const FVector2D Right(-F.Y, F.X);
		return F * Local.X - Right * Local.Y;
	}
}

bool ANMWrestler::HasBodyTypeFlag() const
{
	static const bool bClear[2] = { FParse::Param(FCommandLine::Get(), TEXT("NMVoiceClear1")), FParse::Param(FCommandLine::Get(), TEXT("NMVoiceClear2")) };
	return Row.bBodyTypeUnder6 && !(Slot >= 0 && Slot < 2 && bClear[Slot]);
}

bool ANMWrestler::RumbleBoost() const
{
	if (State == ENMState::HoldVictim && CurMove.Continuation != 2)
	{
		return BodyPart[FMath::Clamp(CurMove.HoldDefencePart, 0, 4)] < 10.f;
	}
	return HealthForRolls() <= 0x18;
}

int32 ANMWrestler::ReplayCueFrame() const
{
	int32 V = 0;
	if (CurAnim && NMNotifies::FindEvent(CurAnim, ENMEvent::ReplayCue, V) && V != 0)
	{
		return V & 0xFF;
	}
	return AnimLengthFrames(CurAnim) & 0xFF;
}

bool ANMWrestler::ReplayEligible() const
{
	if (State == ENMState::Strike || (State == ENMState::Stomp && StompStep == 1))
	{
		return false;
	}
	if (State == ENMState::Dive && !bDiveHit)
	{
		return false;
	}
	return true;
}

float ANMWrestler::GetPresentedYaw() const
{
	NM::FRingScope RingScope(Ring);
	return bReplayPose ? float(GetActorRotation().Yaw) : NM::GameToDrawnYaw(Facing);
}

void ANMWrestler::CaptureReplayPose(FNMReplayPose& Out) const
{
	Out.bValid = CurAnim != nullptr && !bOffStage;
	Out.Ring = ExpressedIn;
	Out.Anim = CurAnim;
	Out.Frame = ShownFrame;
	Out.BlendClass = (LastBlendArg == 2 || LastBlendArg == 3) ? 0x8000 : LastBlendArg == 6 ? 0x4000 : 0;
	Out.Ground = Ground;
	Out.Z = BaseZ();
	Out.Facing = Facing;
	Out.LookPitch = LookPitch;
	Out.LookYaw = LookYaw;
	Out.bLook = bLookEnabled;
	Out.bRunning = State == ENMState::Run || State == ENMState::Ropes;
	Out.Lean = (State == ENMState::Ladder && bOnLadder) ? LadderLeanQ : FQuat::Identity;
	Out.bHidden = bAisleHidden;
	Out.KeyBits = (ObjLandBits & 2) ? 0x8000 : 0;
	Out.KeyBits = (ObjLandBits & 4) ? 0x4000 : Out.KeyBits;
	Out.KeyBits = (ObjLandBits & 8) ? 0x2000 : Out.KeyBits;
	Out.KeyBits = (ObjLandBits & 0x10) ? 0x1000 : Out.KeyBits;
	Out.KeyBits = (ObjLandBits & 0x20) ? 0x800 : Out.KeyBits;
}

void ANMWrestler::BeginReplayPose()
{
	bReplayPose = true;
	ReplayShownAnim = nullptr;
	ReplayFiredAnim = nullptr;
	ReplayFiredFrame = -1;
	ReplaySoundAnim = nullptr;
	ReplaySoundFrame = -1;
	ReplayHandAnim = nullptr;
	ReplayHandFrame = -1;
	if (RingRopes)
	{
		RingRopes->ReleaseWrestler(this);
	}
}

void ANMWrestler::GetEntranceData(UAnimMontage*& OutWalk, UAnimMontage*& OutIdle, UAnimMontage*& OutPose, UAnimMontage*& OutTaunt, float& OutSpeed, int32& OutTron, int32& OutMusic, bool& bOutVPW2) const
{
	const FNMMoveRow* Walk = nullptr;
	const FNMMoveRow* Pose = nullptr;
	const FNMMoveRow* Taunt = nullptr;
	for (const FNMMoveRow& M : MoveTable)
	{
		Taunt = M.Slot == 0xE5 ? &M : Taunt;
		Walk = M.Slot == 0xE1 ? &M : Walk;
		Pose = M.Slot == 0xE2 ? &M : Pose;
	}
	OutWalk = Walk ? Walk->AttackerMontage.Get() : nullptr;
	OutIdle = StanceAnim();
	OutTaunt = Taunt ? Taunt->AttackerMontage.Get() : nullptr;
	OutPose = Pose ? Pose->AttackerMontage.Get() : nullptr;
	const int32 C = FMath::Clamp(Costume, 0, FMath::Max(0, Row.Costumes.Num() - 1));
	OutTron = Row.Costumes.IsValidIndex(C) ? Row.Costumes[C].TitantronCode : 0;
	OutMusic = Row.Costumes.IsValidIndex(C) ? Row.Costumes[C].MusicId : 0;
	OutSpeed = Row.EntranceWalkSpeed > 0 ? float(Row.EntranceWalkSpeed) : 4.f;
	bOutVPW2 = Row.WalkoutStyle == ENMWalkoutStyle::VPW2;
	if (Row.WalkoutStyle != ENMWalkoutStyle::NoMercy)
	{
		OutMusic = UNMMusicSubsystem::TrackNumber(Row.WalkoutTheme);
	}
	if (bOutVPW2)
	{
		OutIdle = OutWalk;
		if (UAnimMontage* VWalk = NMMontages::Load(TEXT("A_31C2")))
		{
			OutWalk = VWalk;
		}
	}
}

UAnimMontage* ANMWrestler::GetSlotMontage(int32 MoveSlot) const
{
	for (const FNMMoveRow& M : MoveTable)
	{
		if (M.Slot == MoveSlot)
		{
			return M.AttackerMontage.Get();
		}
	}
	return nullptr;
}

void ANMWrestler::PlayEntranceAnim(UAnimMontage* Anim, bool bCarryPose, int32 BlendUpdates)
{
	if (AnimInst && Anim)
	{
		AnimInst->PlayMontage(Anim, 0.f, float(BlendUpdates) / NM::FrameRate, true);
		bBlendCorrectionPending = bCarryPose;
	}
	HandParts->SetState(0);
}

void ANMWrestler::StepEntranceEvents(UAnimMontage* Anim, int32 After, int32 Upto, bool bSounds)
{
	HandParts->Commit();
	for (int32 F = After + 1; Anim && F <= Upto; ++F)
	{
		for (const TPair<ENMEvent, int32>& E : NMNotifies::Query(Anim, F).Events)
		{
			if (E.Key == ENMEvent::Effect)
			{
				HandParts->HandleEvent(E.Value);
			}
			if (bSounds && (E.Key == ENMEvent::Effect || E.Key == ENMEvent::Sound || E.Key == ENMEvent::Shout))
			{
				OnAnimEvent.Broadcast(this, E.Key, E.Value);
			}
		}
	}
}

void ANMWrestler::EndEntranceHands()
{
	HandParts->SetState(0);
	HandParts->Commit();
}

FVector ANMWrestler::GetEntrancePelvis() const
{
	return Mesh->GetBoneLocation(TEXT("pelvis"));
}

void ANMWrestler::PresentEntranceAnim(float Seconds, float Wrap, float DeltaSeconds)
{
	if (AnimInst)
	{
		AnimInst->SetTime(Seconds, Wrap);
		AnimInst->SetHeadLook(false, 0.f, 0.f);
		AnimInst->TickBlend(DeltaSeconds);
	}
}

void ANMWrestler::CarryEntrancePose(const FTransform& Before)
{
	if (AnimInst)
	{
		const FTransform Rel = Mesh->GetRelativeTransform();
		AnimInst->SetBlendFromCorrection(Rel * Before * GetActorTransform().Inverse() * Rel.Inverse());
	}
}

void ANMWrestler::SetEntranceBody(bool bOn)
{
	// its own component rather than swapping Mesh's: the ring body keeps its materials, hands and pose, and this follows them
	const TArray<FNMCostumeStats>& Costumes = Row.Costumes;
	USkeletalMesh* Gear = nullptr;
	if (bOn && Costumes.IsValidIndex(Costume))
	{
		Gear = Row.IsModular(Costume) ? (Costumes[Costume].Appearance.EntranceItem != 0 ? Row.BodyForCostume(Costume, true) : nullptr)
		                              : Costumes[Costume].EntranceMesh.LoadSynchronous();
	}
	if (Gear)
	{
		if (!EntranceBody)
		{
			EntranceBody = NewObject<USkeletalMeshComponent>(this);
			EntranceBody->SetRenderCustomDepth(true);
			EntranceBody->SetCustomDepthStencilValue(NMStencil::Wrestler);
			EntranceBody->SetupAttachment(Mesh);
			EntranceBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			EntranceBody->RegisterComponent();
		}
		EntranceBody->SetSkeletalMesh(Gear);
		EntranceBody->SetLeaderPoseComponent(Mesh);
		EntranceBody->SetVisibility(true);
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Mesh->SetVisibility(false, false);
	}
	else
	{
		if (EntranceBody)
		{
			EntranceBody->DestroyComponent();
			EntranceBody = nullptr;
			Mesh->SetVisibility(true, false);
		}
	}
}

void ANMWrestler::SaveReelPresentation()
{
	if (AnimInst)
	{
		AnimInst->SaveSnapshot(ReelSaved.Anim);
	}
	ReelSaved.Actor = GetActorTransform();
	ReelSaved.PrevGround = PrevGround;
	ReelSaved.PrevFacing = PrevFacing;
	ReelSaved.PrevBaseZ = PrevBaseZ;
	ReelSaved.bBlendCorrectionPending = bBlendCorrectionPending;
}

void ANMWrestler::RestoreReelPresentation()
{
	if (AnimInst)
	{
		AnimInst->RestoreSnapshot(ReelSaved.Anim);
	}
	SetActorTransform(ReelSaved.Actor);
	PrevGround = ReelSaved.PrevGround;
	PrevFacing = ReelSaved.PrevFacing;
	PrevBaseZ = ReelSaved.PrevBaseZ;
	bBlendCorrectionPending = ReelSaved.bBlendCorrectionPending;
}

void ANMWrestler::EndReplayPose()
{
	if (SideRole == 2)
	{
		SetActorHiddenInGame(bOffStage);
	}
	if (!bReplayPose)
	{
		return;
	}
	bReplayPose = false;
	bReplayPoseEnded = true;
	if (RingRopes)
	{
		RingRopes->ReleaseWrestler(this);
	}
	if (ReplayHandAnim != CurAnim)
	{
		HandParts->SetState(0);
	}
	if (AnimInst && CurAnim)
	{
		AnimInst->PlayMontage(CurAnim, float(ShownFrame) / NM::FrameRate, 0.f, false);
	}
	NM::FRingScope RingScope(Ring);
	const FTransform Live = DrawnActorTransform(Ground, BaseZ(), Facing);
	SetActorLocationAndRotation(Live.GetLocation(), Live.GetRotation());
	PrevGround = Ground;
	PrevFacing = Facing;
	PrevBaseZ = BaseZ();
	bBlendCorrectionPending = false;
}

void ANMWrestler::PresentReplayPose(const FNMReplayPose& A, const FNMReplayPose* B, float T, float DeltaSeconds, float Rate,
	bool bCut, UNMMatchFX* FX)
{
	if (!A.bValid || !A.Anim || !AnimInst)
	{
		return;
	}
	NM::FRingScope RingScope(A.Ring ? A.Ring : Ring.Get());
	const bool bLerp = B && B->bValid && B->Anim == A.Anim && B->Frame >= A.Frame && B->Frame <= A.Frame + 1;
	const FVector2D G = bLerp ? FMath::Lerp(A.Ground, B->Ground, T) : A.Ground;
	const float Z = bLerp ? FMath::Lerp(A.Z, B->Z, T) : A.Z;
	const float Yaw = bLerp ? A.Facing + FMath::FindDeltaAngleDegrees(A.Facing, B->Facing) * T : A.Facing;
	const int32 Len = AnimLengthFrames(A.Anim);
	const float Frame = FMath::Min(float(A.Frame) + (bLerp ? float(B->Frame - A.Frame) * T : 0.f), float(Len - 1));
	FTransform NewActor = DrawnActorTransform(G, Z, Yaw);
	{
		// -NMLogPose: log the record each body shows, once per record
		static const bool bLogReplayPose = FParse::Param(FCommandLine::Get(), TEXT("NMLogPose"));
		if (bLogReplayPose && (A.Anim != ReplayHandAnim || A.Frame != ReplayHandFrame))
		{
			UE_LOG(LogTemp, Log, TEXT("NMRPOSE %s %s f%d base (%.1f,%.1f) yaw %.1f%s"), *Row.DisplayName, *A.Anim->GetName(), A.Frame, A.Ground.X, A.Ground.Y, A.Facing,
				bCut ? TEXT(" cut") : TEXT(""));
		}
	}
	{
		const FQuat Lean = bLerp ? FQuat::Slerp(A.Lean, B->Lean, T) : A.Lean;
		if (!Lean.IsIdentity(1.e-4f))
		{
			NewActor.SetRotation((NM::Frame().bIdentity ? Lean : NM::Frame().Quat() * Lean * NM::Frame().Quat().Inverse()) * NewActor.GetRotation());
		}
	}
	if (A.Anim != ReplayHandAnim || A.Frame != ReplayHandFrame)
	{
		HandParts->Commit();
		int32 HandFrame = A.Frame;
		if (bCut)
		{
			HandFrame = A.Frame & 0x3FE;
		}
		else if (A.Anim != ReplayHandAnim)
		{
			HandParts->SetState(0);
			HandFrame = 0;
		}
		ReplayHandAnim = A.Anim;
		ReplayHandFrame = A.Frame;
		for (const TPair<ENMEvent, int32>& E : NMNotifies::Query(A.Anim, HandFrame).Events)
		{
			if (E.Key == ENMEvent::Effect)
			{
				HandParts->HandleEvent(E.Value);
			}
		}
	}
	if (A.Anim != ReplayShownAnim)
	{
		const bool bFade = !bCut && (A.BlendClass & 0xC000) != 0;
		const float StartFrame = bCut ? float(A.Frame & 0x3FE) : Frame;
		const FTransform OldActor = GetActorTransform();
		AnimInst->PlayMontage(A.Anim, StartFrame / NM::FrameRate, bFade ? 5.f / NM::FrameRate : 0.f, bFade);
		if (bFade)
		{
			const FTransform Rel = Mesh->GetRelativeTransform();
			AnimInst->SetBlendFromCorrection(Rel * OldActor * NewActor.Inverse() * Rel.Inverse());
		}
		ReplayShownAnim = A.Anim;
		if (RingRopes)
		{
			RingRopes->ReleaseWrestler(this);
		}
	}
	SetActorLocationAndRotation(NewActor.GetLocation(), NewActor.GetRotation());
	AnimInst->SetTime(Frame / NM::FrameRate);
	AnimInst->SetHeadLook(A.bLook, A.LookPitch, NM::GameToDrawnTurn(A.LookYaw));
	AnimInst->TickBlend(DeltaSeconds / FMath::Max(1.f, Rate));
	if (FX && (A.Anim != ReplayFiredAnim || A.Frame != ReplayFiredFrame))
	{
		ReplayFiredAnim = A.Anim;
		ReplayFiredFrame = A.Frame;
		const FVector2D Pelvis = A.Ground + ReplayLocalToWorld(PelvisGround(A.Anim, float(A.Frame) / NM::FrameRate), A.Facing);
		for (const TPair<ENMEvent, int32>& E : NMNotifies::Query(A.Anim, A.Frame).Events)
		{
			if (E.Key == ENMEvent::Effect && E.Value > 0xA9)
			{
				FX->ReplayEffect(this, E.Value, Pelvis, A.bRunning, true);
			}
		}
	}
}

void ANMWrestler::PlayReplayPoseSounds(const FNMReplayPose& A, bool bCut, bool bMatchOver, bool bAnimSounds, UNMMatchFX* FX)
{
	if (!A.bValid || !A.Anim || !FX)
	{
		return;
	}
	NM::FRingScope RingScope(A.Ring ? A.Ring : Ring.Get());
	int32 Frame = A.Frame;
	if (bCut)
	{
		Frame = A.Frame & 0x3FE;
		ReplaySoundAnim = A.Anim;
		ReplaySoundFrame = -1;
	}
	else if (A.Anim != ReplaySoundAnim)
	{
		Frame = 0;
		ReplaySoundAnim = A.Anim;
		ReplaySoundFrame = -1;
	}
	const auto PelvisAt = [&]() { return A.Ground + ReplayLocalToWorld(PelvisGround(A.Anim, float(Frame) / NM::FrameRate), A.Facing); };
	// the ring bell's id ANDs to 0, so retail never replays the bell
	if (!bMatchOver)
	{
		int32 Key = (A.KeyBits & 0x8000) ? 0x36 : 0;
		Key = (A.KeyBits & 0x4000) ? 0x2F : Key;
		Key = (A.KeyBits & 0x2000) ? 0x28 : Key;
		Key = (A.KeyBits & 0x1000) ? 0 : Key;
		Key = (A.KeyBits & 0x800) ? 0x37 : Key;
		if (Key != 0)
		{
			const FVector2D Pelvis = PelvisAt();
			FX->PlaySfx(Key, &Pelvis, false, this);
		}
	}
	if (Frame == ReplaySoundFrame)
	{
		return;
	}
	ReplaySoundFrame = Frame;
	if (!bAnimSounds || Frame >= AnimLengthFrames(A.Anim))
	{
		return;
	}
	for (const TPair<ENMEvent, int32>& E : NMNotifies::Query(A.Anim, Frame).Events)
	{
		if (E.Key == ENMEvent::Effect && E.Value >= 0x01 && E.Value <= 0xA9)
		{
			FX->ReplayEffect(this, E.Value, PelvisAt(), A.bRunning, true);
		}
		else if (E.Key == ENMEvent::Shout)
		{
			FX->PlayShout(this, E.Value, PelvisAt());
		}
	}
}
