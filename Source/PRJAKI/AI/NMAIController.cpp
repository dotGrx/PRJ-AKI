
#include "AI/NMAIController.h"
#include "AI/Tree/NMAITree.h"
#include "AI/NMAITuningData.h"
#include "Wrestler/NMWrestler.h"
#include "EngineUtils.h"
#include "Wrestler/NMAnimNotifies.h"
#include "Arena/NMProps.h"
#include "Match/NMReferee.h"
#include "Backstage/NMBackstage.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMAI, Log, All);


namespace
{
	/** func_8013CBAC */
	uint32 AbilityBits(bool bSpecials, TFunctionRef<bool(int32)> Owns)
	{
		uint32 V = 0;
		for (const FNMAIAbilityMove& E : UNMAITuningData::Get().AbilityMoves)
		{
			if (E.bSpecials == bSpecials && Owns(E.MoveSlot)) { V |= 1u << (E.Bit & 31); }
		}
		return V;
	}
	/** func_800FB35C */
	int32 FavouriteClass(int32 Fav)
	{
		const TArray<int32>& V = UNMAITuningData::Get().FavouriteClasses;
		int32 I = -1;
		switch (Fav)
		{
		case 5: case 10: case 0xF: case 0x14: I = 0; break;
		case 0x46: I = 2; break;
		case 0x49: case 0x4A: case 0x4B: case 0x4C: I = 3; break;
		case 0x4D: case 0x4E: case 0x4F: case 0x50: I = 4; break;
		case 0x51: I = 5; break;
		case 0x56: case 0x5A: I = 6; break;
		case 0x58: case 0x5C: I = 7; break;
		case 0x5E: I = 8; break;
		case 0x68: I = 17; break;
		case 0x69: I = 18; break;
		case 0x6C: case 0x71: I = 9; break;
		case 0x76: case 0x7B: I = 10; break;
		case 0x80: I = 11; break;
		case 0x82: case 0x84: I = 12; break;
		case 0x86: case 0x88: I = 13; break;
		case 0x8A: I = 14; break;
		case 0xBA: case 0xBC: case 0xBE: I = 15; break;
		case 0xC0: case 0xC2: case 0xC4: case 0xC6: I = 16; break;
		case 0xC8: case 0xCA: I = 19; break;
		case 0xCD: I = 20; break;
		case 0x100: I = 21; break;
		case 0x101: I = 22; break;
		case 0x116: I = 23; break;
		case 0x111: I = 24; break;
		case 0x113: I = 25; break;
		default: if (Fav >= 0x19 && Fav <= 0x41 && (Fav - 0x19) % 5 == 0) { I = 1; } break;
		}
		return I < 0 || !V.IsValidIndex(I) ? 0 : V[I];
	}
	FVector2D FacingVec(float YawDeg) { const float R = FMath::DegreesToRadians(YawDeg); return FVector2D(FMath::Cos(R), FMath::Sin(R)); }
	int32 Nm12(float YawDeg) { return NM::DegToAngle(90.f - YawDeg); }   // UE yaw (0 = +x) -> NM 12-bit (0 = +z, 0x400 = +x)
}

namespace
{
	const TCHAR* JointBones[20] = { nullptr, TEXT("pelvis"), TEXT("abdomen"), TEXT("chest"), TEXT("neck"), TEXT("head"),
		TEXT("shin.L"), TEXT("thigh.L"), TEXT("foot.L"), TEXT("hand.L"), TEXT("fingers.L"), TEXT("forearm.L"), TEXT("upper_arm.L"),
		TEXT("shin.R"), TEXT("thigh.R"), TEXT("foot.R"), TEXT("forearm.R"), TEXT("hand.R"), TEXT("fingers.R"), TEXT("upper_arm.R") };

	bool SampleJoints(const ANMWrestler* W, const UAnimMontage* Seq, int32 Frame, FVector Out[20])
	{
		for (int32 k = 0; k < 20; ++k) { Out[k] = FVector::ZeroVector; }
		const USkeletalMeshComponent* Mesh = W ? W->GetBodyMesh() : nullptr;
		if (!Seq || !Seq->GetSkeleton() || !Mesh)
		{
			return false;
		}
		const FReferenceSkeleton& Ref = Seq->GetSkeleton()->GetReferenceSkeleton();
		const FAnimExtractContext Ctx(double(FMath::Max(0, Frame)) / NM::FrameRate);
		TMap<int32, FTransform> Cs;
		TFunction<FTransform(int32)> Component = [&](int32 B) -> FTransform
		{
			if (const FTransform* Found = Cs.Find(B)) { return *Found; }
			const int32 P = Ref.GetParentIndex(B);
			if (P == INDEX_NONE) { Cs.Add(B, FTransform::Identity); return FTransform::Identity; }
			FTransform L;
			NMMontages::Source(Seq)->GetBoneTransform(L, FSkeletonPoseBoneIndex(B), Ctx, false);
			const FTransform R = L * Component(P);
			Cs.Add(B, R);
			return R;
		};
		for (int32 K = 1; K <= 19; ++K)
		{
			int32 B = Ref.FindBoneIndex(FName(JointBones[K]));
			if (B == INDEX_NONE) { B = Ref.FindBoneIndex(FName(*FString(JointBones[K]).Replace(TEXT("."), TEXT("_")))); }
			if (B != INDEX_NONE) { Out[K] = NM::AnimLocalToGame(Mesh->GetRelativeRotation().RotateVector(Component(B).GetLocation())); }
		}
		return true;
	}

	int32 AnimIdOf(FName N)
	{
		const FString S = N.ToString();
		return S.StartsWith(TEXT("A_")) ? int32(FParse::HexNumber(*S.Mid(2))) : 0;
	}

	int32 AnimIdOf(const UAnimMontage* M) { return M ? AnimIdOf(M->GetFName()) : 0; }

	float SegmentT(const FVector2D& P, const FVector2D& V, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D E = B - A;
		const float Den = V.X * E.Y - V.Y * E.X;
		if (FMath::Abs(Den) < 1e-6f) { return -1.f; }
		const FVector2D W = A - P;
		const float T = (W.X * E.Y - W.Y * E.X) / Den;
		const float U = (W.X * V.Y - W.Y * V.X) / Den;
		return (T >= 0.f && T <= 1.f && U >= 0.f && U <= 1.f) ? T : -1.f;
	}
}

bool FNMAISense::UsesRevengeCpu(const ANMWrestler* W)
{
	static const bool bOff = FParse::Param(FCommandLine::Get(), TEXT("NMNoRevengeCPU"));
	return W && !bOff && W->Row.CpuRules == ENMCpuRules::Revenge;
}

FNMAIProfile FNMAISense::Profile(const ANMWrestler* W)
{
	FNMAIProfile P;
	{
		// NM's 64-byte params as the brain reads them, rebuilt from the wrestler's named fields.
		const FNMWrestlerRow& A = W->Row;
		const auto Put = [&P](int32 Off, int32 V) { P.Params[Off] = uint8(V); };
		const auto Put16 = [&P](int32 Off, int32 V) { P.Params[Off] = uint8(V >> 8); P.Params[Off + 1] = uint8(V); };
		Put(0x00, A.SpeedClass); Put(0x01, A.CounterStyle); Put(0x02, A.Bleed); Put(0x03, A.Regen); Put(0x04, A.RegenBleeding); Put(0x05, A.BloodySpirit);
		Put(0x06, int32(A.CrowdWeapons)); Put(0x07, A.KORecovery); Put(0x09, A.FavouriteObject);
		for (int32 i = 0; i < 5; ++i)
		{
			if (A.Offence.IsValidIndex(i)) { Put(0x0A + i, A.Offence[i]); }
			if (A.Defence.IsValidIndex(i)) { Put(0x0F + i, A.Defence[i]); }
		}
		Put(0x14, A.JumpDistance); Put(0x15, A.WeightBand); Put(0x16, A.SubmissionSkill);
		Put(0x18, A.WhipEvasion == ENMAIWhipEvasion::Often ? 2 : 0);   // the only value NM tests
		Put(0x19, int32(A.StyleVsHunchedFresh)); Put(0x1A, int32(A.StyleVsHunchedWorn)); Put16(0x1C, A.FavouriteSlot1);
		Put(0x1E, int32(A.StyleVsDownedFresh)); Put(0x1F, int32(A.StyleVsDownedWorn)); Put16(0x20, A.FavouriteSlot2);
		Put(0x22, int32(A.StrikeGrappleMix)); Put(0x23, int32(A.StrikeDefence)); Put(0x24, int32(A.GrappleDefence)); Put(0x25, int32(A.Aggression));
		Put(0x26, int32(A.RingsideStyle)); Put(0x27, int32(A.Taunting));
		Put16(0x28, A.Rivals.IsValidIndex(0) ? A.Rivals[0].NMId() : 0); Put16(0x2A, A.Rivals.IsValidIndex(1) ? A.Rivals[1].NMId() : 0);
		Put16(0x2C, A.Rivals.IsValidIndex(2) ? A.Rivals[2].NMId() : 0); Put16(0x2E, A.AccompaniedBy.NMId());
		Put(0x30, A.Rivals.IsValidIndex(0) && A.Rivals[0].IsSet() ? A.Rivals[0].Type() : 0); Put(0x31, A.Rivals.IsValidIndex(1) && A.Rivals[1].IsSet() ? A.Rivals[1].Type() : 0);
		Put(0x32, A.Rivals.IsValidIndex(2) && A.Rivals[2].IsSet() ? A.Rivals[2].Type() : 0); Put(0x33, A.AccompaniedBy.IsSet() ? A.AccompaniedBy.Type() : 0);
		const uint32 W34 = A.Params34Word();
		Put(0x34, W34 >> 24); Put(0x35, (W34 >> 16) & 0xFF); Put(0x36, (W34 >> 8) & 0xFF); Put(0x37, W34 & 0xFF);
		Put(0x3E, A.EntranceProp);
	}
	for (int32 S : W->Row.AIPreferredSlots) { P.Preferred.Add(S); }
	P.P34 = uint32(W->Params34());
	P.bRevengeRules = UsesRevengeCpu(W);
	P.bRevengeComboFighter = W->IsRevengeCombo() && W->Row.Combo.IsSet();
	TMap<int32, const FNMMoveRow*> Rows;
	for (const FNMMoveRow& Entry : W->MoveTable)
	{
		const FNMMoveRow* M = &Entry;
		P.Owned.Add(M->Slot);
		Rows.FindOrAdd(M->Slot, M);
		P.RecFlags.FindOrAdd(M->Slot) |= uint32(M->RecordFlags);
		if (AnimIdOf(M->AttackerMontage.Get()) == 0xB1B + 0x3322) { P.B1BSlots.Add(M->Slot); }
	}
	P.P38 = P38(W);
	P.P3C |= AbilityBits(true, [&P](int32 S) { return P.Owns(S); }) << 16;
	auto AnimOfSlot = [&Rows](int32 S) { const FNMMoveRow* const* M = Rows.Find(S); return M ? AnimIdOf((*M)->AttackerMontage.Get()) : 0; };
	P.Anim0xEC_B1B = AnimOfSlot(0xEC) == 0xB1B + 0x3322;
	P.Anim69 = AnimOfSlot(0x69);
	P.AnimE8 = AnimOfSlot(0xE8);
	const int32 F1C = (P.Params[0x1C] << 8) | P.Params[0x1D], F20 = (P.Params[0x20] << 8) | P.Params[0x21];
	P.Favourite = F1C ? F1C : F20;
	if (P.Anim0xEC_B1B) { P.Favourite = 0xEC; }
	for (const FNMAIAbilityMove& E : UNMAITuningData::Get().FavouriteNeeds)
	{
		if (E.MoveSlot == P.Favourite && !((E.bSpecials ? (P.P3C >> 16) : P.P38) & (1u << (E.Bit & 31)))) { P.Favourite = 0; }
	}
	P.Class84 = FavouriteClass(P.Favourite);
	// func_800ECA54
	ANMWrestler* WM = const_cast<ANMWrestler*>(W);
	auto ActiveStart = [](const UAnimMontage* Seq) { int32 A = 255, B = 255; return Seq && NMNotifies::FindWindow(Seq, ENMWindow::Active, A, B) ? A : 255; };
	const TArray<int32>& ReachSlots = UNMAITuningData::Get().ReachSlots;
	FVector J[20];
	for (int32 i = 0; i < 11; ++i)
	{
		const FNMMoveRow* const* M = ReachSlots.IsValidIndex(i) ? Rows.Find(ReachSlots[i]) : nullptr;
		P.Reach[i] = 0.f; P.ReachFrames[i] = 0;
		if (!M) { continue; }
		UAnimMontage* Seq = (*M)->AttackerMontage.Get();
		const int32 F = ActiveStart(Seq);
		const int32 Joint = (*M)->ReachJoint;
		if (SampleJoints(W, Seq, F == 255 ? 0 : F, J)) { P.Reach[i] = FVector2D(J[FMath::Clamp(Joint, 0, 19)].X, J[FMath::Clamp(Joint, 0, 19)].Y).Size(); }
		P.ReachFrames[i] = F;
	}
	const TArray<float>& DiveScale = UNMAITuningData::Get().DiveScale;
	const float Scale = DiveScale.Num() ? DiveScale[FMath::Clamp<int32>(int8(P.Params[0x14]), 0, FMath::Min(4, DiveScale.Num() - 1))] : 1.f;
	float Sum = 0.f; int32 FSum = 0, N = 0;
	for (int32 S = 0x100; S <= 0x108; ++S)
	{
		if (const FNMMoveRow* const* M = Rows.Find(S))
		{
			Sum += 2.f * (*M)->DiveRange * Scale; FSum += ActiveStart((*M)->AttackerMontage.Get()); ++N;
		}
	}
	P.Reach[11] = N ? Sum / N : 0.f;
	P.ReachFrames[11] = N ? FSum / N : 0;
	for (int32 E = 12; E <= 13; ++E)
	{
		const FNMMoveRow* const* M = Rows.Find(E == 12 ? 0x110 : 0x116);
		P.Reach[E] = M ? 2.f * (*M)->DiveRange * Scale : 0.f;
		P.ReachFrames[E] = M ? ActiveStart((*M)->AttackerMontage.Get()) : 0;
	}
	{
		UAnimMontage* Swing = WM->NMAnim(0x30CC);
		const int32 F = ActiveStart(Swing);
		const int32 Joint = Rows.Contains(0x116) && (*Rows.Find(0x116))->DiveLimb > 0 ? (*Rows.Find(0x116))->DiveLimb : 0;
		P.Reach[14] = SampleJoints(W, Swing, F == 255 ? 0 : F, J) ? FVector2D(J[Joint].X, J[Joint].Y).Size() : 0.f;
		P.ReachFrames[14] = F;
	}
	return P;
}

int32 FNMAISense::SlotOf(const ANMWrestler* W) { return W->Slot; }

int32 FNMAISense::CageTouch(const ANMWrestler* W) { return W && W->IsOnCage() ? W->CageTouch : 0; }

int32 FNMAISense::UpdateOf(const ANMWrestler* W) { return W->CurrentUpdate; }

uint32 FNMAISense::P38(const ANMWrestler* W)
{
	uint32 V = 0, FEB = 0, F109 = 0, F10A = 0;
	bool b109 = false, b10A = false;
	for (const FNMMoveRow& M : W->MoveTable)
	{
		V |= AbilityBits(false, [&M](int32 S) { return S == M.Slot; });
		if (M.Slot == 0xEB) { FEB |= uint32(M.RecordFlags); }
		if (M.Slot == 0x109) { F109 |= uint32(M.RecordFlags); b109 = true; }
		if (M.Slot == 0x10A) { F10A |= uint32(M.RecordFlags); b10A = true; }
	}
	if (FEB & 8) { V |= 1; }
	if (b109 && (F109 & 0x20)) { V |= 4; }
	if (b10A && (F10A & 0x20)) { V |= 8; }
	return V;
}

int32 FNMAISense::ReadAll(const ANMWrestler* Self, const ANMWrestler* Opp, FNMAIW Out[NM::MaxBodies], const ANMWrestler* OutBodies[NM::MaxBodies])
{
	for (int32 i = 0; i < NM::MaxBodies; ++i)
	{
		Out[i] = FNMAIW();
		Out[i].bPresent = false;
		Out[i].Pidx = Out[i].OppIdx = Out[i].PartIdx = i;
		Out[i].E9 = 0;
		Out[i].bLegal = false;
		OutBodies[i] = nullptr;
	}
	auto Put = [&](const ANMWrestler* B)
	{
		if (!B || B->Slot < 0 || B->Slot >= NM::MaxBodies || OutBodies[B->Slot]) { return; }
		if (B != Self && !B->bInMatch) { return; }
		OutBodies[B->Slot] = B;
		Out[B->Slot] = B == Self ? Read(B, nullptr, true) : Read(B, Self, B == Opp);
	};
	Put(Self);
	Put(Opp);
	for (const ANMWrestler* B : Self->Bodies) { Put(B); }
	{
		// A legal man's partner is slot | 2, a second's or run-in's slot & 1; the link is set at the load, so a run-in still off stage counts.
		bool bSide[NM::MaxBodies] = {};
		auto Note = [&bSide](const ANMWrestler* B) { if (B && B->Slot >= 0 && B->Slot < NM::MaxBodies && B->GetSideRole() != 0) { bSide[B->Slot] = true; } };
		Note(Self);
		Note(Opp);
		for (const ANMWrestler* B : Self->Bodies) { Note(B); }
		for (int32 i = 0; i < NM::MaxBodies; ++i)
		{
			if (!Out[i].bPresent) { continue; }
			if (OutBodies[i] && OutBodies[i]->GetTagPartner()) { Out[i].PartIdx = OutBodies[i]->GetTagPartner()->Slot; }
			else if (Out[i].E9 & 3) { Out[i].PartIdx = i & 1; }
			else if (i < 2 && (i | 2) < NM::MaxBodies && bSide[i | 2]) { Out[i].PartIdx = i | 2; }
		}
	}
	return FMath::Clamp(Self->Slot, 0, NM::MaxBodies - 1);
}

ANMWrestler* FNMAISense::BodyInSlot(ANMWrestler* Self, int32 InSlot)
{
	if (!Self) { return nullptr; }
	if (Self->Slot == InSlot) { return Self; }
	if (Self->Opponent && Self->Opponent->Slot == InSlot && Self->Opponent->bInMatch) { return Self->Opponent; }
	for (ANMWrestler* B : Self->Bodies)
	{
		if (B && B->Slot == InSlot && B->bInMatch) { return B; }
	}
	return nullptr;
}

void FNMAISense::DevPlace(ANMWrestler* W, const FString& Where)
{
	if (Where.Equals(TEXT("floor"), ESearchCase::IgnoreCase))
	{
		W->Location = W->HeightLevel = W->PendingHeight = ENMLocation::Floor;
		W->bHeightPending = false;
	}
	else if (Where.Equals(TEXT("apron"), ESearchCase::IgnoreCase))
	{
		W->Location = ENMLocation::Apron;
		W->HeightLevel = W->PendingHeight = ENMLocation::Ring;
		W->bHeightPending = false;
		W->SettleOnApron(false);
	}
	else if (Where.Equals(TEXT("table"), ESearchCase::IgnoreCase))
	{
		W->Location = W->HeightLevel = W->PendingHeight = ENMLocation::Table;
		W->bHeightPending = false;
	}
}

bool FNMAISense::Ray(const ANMWrestler* W, const FVector2D& V, float& OutDist, int32& OutFace)
{
	TArray<FNMFace> Faces;
	if (W->FaceOverride.Num() > 0) { Faces = W->FaceOverride; }
	else if (W->Location == ENMLocation::Floor && W->Props) { Faces = W->Props->GetFloorFaces(); }
	else if (W->Location == ENMLocation::Table && W->TableUnderMe()) { W->TableUnderMe()->GatherTopFaces(Faces); }
	else if (W->Location == ENMLocation::Ring)
	{
		static const FVector2D N[4] = { FVector2D(0, -1), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(1, 0) };
		for (int32 S = 0; S < 4; ++S)
		{
			FNMFace F;
			const FVector2D C = -N[S] * NM::Ring().RopePlane, T(-N[S].Y, N[S].X);
			F.A = C - T * NM::Ring().RopePlane; F.B = C + T * NM::Ring().RopePlane; F.N = N[S]; F.Id = 1 + S;
			Faces.Add(F);
		}
	}
	const FVector2D P = W->PelvisWorld();
	float Best = 2.f;
	for (const FNMFace& F : Faces)
	{
		const float T = SegmentT(P, V, F.A, F.B);
		if (T >= 0.f && T < Best) { Best = T; OutFace = F.Id; }
	}
	if (Best > 1.f) { return false; }
	OutDist = Best * V.Size();
	return true;
}

bool FNMAISense::NearObject(const ANMWrestler* W)
{
	float Best = 1e9f; const ANMObject* BestO = nullptr;
	for (TActorIterator<ANMObject> It(W->GetWorld()); It; ++It)
	{
		const ANMObject* O = *It;
		if (!IsValid(O) || !O->IsPickable()) { continue; }   // a broken weapon is never picked up
		const float D = FVector2D::Distance(W->Ground, FVector2D(O->GetObjectLocation()));
		if (D < Best) { Best = D; BestO = O; }
	}
	return BestO && Best < 100.f && BestO->GetRow().Type != 25;
}

FNMAIW FNMAISense::Read(const ANMWrestler* W, const ANMWrestler* Viewer, bool bFull)
{
	FNMAIW R;
	using S = ENMState;
	const S St = W->State;
	R.Step = 0;
	R.bPresent = true;
	R.Pidx = W->Slot;
	R.OppIdx = W->Opponent ? W->Opponent->Slot : W->Slot;
	R.PartIdx = W->Slot;
	R.E9 = uint8((W->GetSideRole() & 3) | (W->bGuestRef ? 4 : 0) | (W->bLegal ? 0x10 : 0));
	R.F1 = uint8((W->bRumblePending ? 1 : 0) | (W->IsRunInActive() ? 2 : 0) | (W->bRumbleEntered ? 0x10 : 0));
	R.W94 = uint16(W->LossFlags);
	R.E9 |= W->IsTeamB() ? 0x20 : 0;
	R.bTeamB = W->IsTeamB();
	R.F2 = W->GetTagFlags();
	R.DC = W->GetLegalUpdates();
	R.DE = W->GetLegalHealth();
	R.bMayComeIn = W->TagMayComeIn();
	R.bAllowedOut = W->TagAllowedOut();
	R.ApronSide = W->TransitSide & 3;
	if (W->CurMove.Slot > 0)
	{
		if (const FNMMoveRow* M = W->FindMoveBySlot(W->CurMove.Slot)) { R.MoveRec20 = uint32(M->RecordFlags); }
	}
	switch (St)
	{
	case S::Idle: R.State = 1; break;
	case S::Walk: R.State = 1; break;   // NM has no walk state: idle and walk are both state 1 (func_80131E08 picks the anim)
	// The running plans press their strike only at step 2, so the step must be right.
	case S::Run: R.State = W->ForcedRunLeft > 0 ? 0xA5 : 3; R.Step = W->RunStep <= 3 ? W->RunStep : (W->RunStep >= 20 && W->RunStep <= 23) ? W->RunStep - 20 : 0; break;
	case S::Ropes: R.State = 4; break;
	case S::Strike: R.State = W->bGroundStrike ? 0x28 : (W->CurMove.Grapple == ENMGrapple::CrouchStrike ? 0x25
		: (W->CurMove.Grapple == ENMGrapple::StrikeStrong || W->CurMove.Grapple == ENMGrapple::StrikeCombo) ? 0x23 : 0x22); R.Step = 2; break;
	// B pressed: NM is in the strike router 0x22, which we run inside the 0x50 latch. Read as 0x50, the strong-strike plan gives up
	// after one update and its B comes out a tap.
	case S::GrappleStart: R.State = W->bStrikeLatch ? 0x22 : 0x50; R.Step = 1; break;
	// A missed grab is step 5: the CPU reads situation 0x11 from it, not the reach's 0xB.
	case S::GrappleAttempt: case S::CatchAttempt: R.State = 0x50; R.Step = (St == S::GrappleAttempt && W->bAttemptWhiff) ? 5 : 4; break;
	case S::Lockup: R.State = 0x51; R.Step = 0; break;
	case S::GrappleHold: R.State = 0x51; R.Step = 2; break;
	case S::GrappleDecode: R.State = 0x51; R.Step = 3; break;
	case S::GrappleBreak: R.State = 0x51; R.Step = 7; break;
	case S::ChangePosition: R.State = 0x51; R.Step = 10; break;
	case S::Grappled: R.State = 0x52; R.Step = 2; break;
	case S::Recover: R.State = 0x30; break;
	case S::MoveAttacker: R.State = W->bCarryPart1 ? 0x59 : W->bTopGrab ? 0x88 : 0x55; break;
	case S::MoveVictim: R.State = W->bCarryPart1 ? 0x5A : W->bTopGrab ? 0x89 : 0x56; break;
	case S::HitReact: R.State = W->bDownReact ? 0x63 : 0x2D; break;
	case S::Dazed: R.State = 0x33; break;
	case S::Down: R.State = 0x31; R.Step = 3; break;
	case S::GetUp: R.State = W->IsQuickGetUp() ? 0x4E : 0x4F; R.Step = W->GetGetUpStep(); break;
	case S::Block:
		if (W->BlockStep == 5) { R.State = 0x66; }
		else if (W->BlockStep == 6) { R.State = 0x86; }
		else { R.State = (W->BlockStep == 4 || (W->Opponent && W->Opponent->State == S::LegCaught && W->Opponent->LegStep < 10)) ? 0x69 : 0x4C; }
		break;
	case S::HoldAttacker: if (W->bTos) { R.State = 0x53; R.Step = 1; break; } R.State = W->bCarry ? 0x59 : W->CurMove.Continuation == 2 ? (W->bCoverPin ? 0x44 : 0x4A) : 0x48; R.Step = W->bCarry ? 3 : 1; break;
	case S::HoldVictim: if (W->bTos) { R.State = 0x53; R.Step = 1; break; } R.State = W->bCarry ? 0x5A : W->CurMove.Continuation == 2 ? (W->bCoverPin ? 0x45 : 0x4B) : 0x49; R.Step = W->bCarry ? 2 : 1; break;
	case S::PinApproach: R.State = 0x42; R.Step = W->PinStep; break;
	case S::PinCovered: R.State = 0x43; R.Step = W->PinStep; break;
	case S::GroundVictim: R.State = 0x47; R.Step = W->GetGroundStep(); break;
	case S::RollOver: R.State = 0x36; R.Step = W->RollStep; break;
	case S::RolledOver: R.State = 0x37; R.Step = W->RollStep; break;
	case S::HunchTurn: R.State = 0x97; R.Step = W->HunchTurnStep; break;
	case S::HunchTurned: R.State = 0x98; R.Step = W->HunchTurnStep; break;
	case S::Turnbuckle:
		R.State = 0xA;
		R.Step = W->TurnStep == 1 ? (W->ClimbSlideLeft > 0 ? 1 : 2) : W->TurnStep == 2 ? 3 : W->TurnStep == 3 ? 4 : W->TurnStep == 4 ? 6 : 0;
		break;
	case S::Dive: R.State = W->bSlideDive ? 0x71 : (W->bDiveOutside ? 0x7A : (W->bDiveLying ? 0x7B : 0x79)); R.Step = W->DiveStep; break;
	case S::Taunt:
		R.State = W->TauntStep == 10 ? 0x1C : 0x1B;
		if (W->TauntStep == 20) { R.Step = W->bVictoryStance ? 6 : 5; }
		break;
	case S::KnockedOut: R.State = 0x2E; R.Step = W->KOStep; break;
	case S::Bleeding: R.State = 0x2F; R.Step = W->KOStep; break;
	case S::Whip: R.State = 0xB; break;
	case S::Whipped: R.State = 0xC; break;
	case S::CornerDazed:
		{
			static const int32 CornerStepNM[7] = { 0, 1, 4, 5, 6, 0, 1 };
			R.State = W->CornerStep == 5 ? 0x19 : W->CornerStep == 6 ? 0x2D : 0x18;
			R.Step = CornerStepNM[FMath::Clamp(W->CornerStep, 0, 6)];
		}
		break;
	case S::TreeOfWoe: R.State = 0x34; break;
	case S::GroundGrapple: R.State = 0x46; R.Step = W->GetGroundStep(); break;
	case S::LegCaught: R.State = W->LegStep >= 20 ? 0x87 : (W->LegStep >= 10 ? 0x67 : 0x6A); break;
	case S::RopeStagger: R.State = 0x17; break;
	case S::OverTop: R.State = 0x70; break;
	case S::RingTransit: R.State = W->bTransitIn ? 0x6F : 0x6E; break;
	// NM's apron settle (0x30) keeps the record's situation: a man just landed there over the top stays the 0x29 the others strike at.
	case S::Apron: R.State = W->IsApronGuard() ? 9 : W->ApronBusy > 0 ? 0x30 : (W->ApronStep >= 2 ? 1 : 0x32); break;
	case S::ObjectAction: R.State = W->ObjAction == EObjAction::TableUp ? 0x6F : W->ObjAction == EObjAction::TableDown ? 0x6E : W->ObjAction == EObjAction::Crowd ? 0x8A
		: (W->ObjAction == EObjAction::PickUp ? 0x8C : W->ObjAction == EObjAction::StandLadder ? 0x8D : 0x8B); break;
	case S::Ladder: R.State = W->LadderState; R.Step = W->LadderStep; break;
	case S::FloorPair: R.State = 0x86; break;
	case S::WallCrash: R.State = 0x15; break;
	case S::RunEntry: R.State = W->Location == ENMLocation::Ring ? 0x9B : 0x9A; break;
	case S::Evade: R.State = 0x1D; break;
	case S::RunUnder: R.State = 0x1E; break;
	case S::CounterStance: R.State = 0x6B; break;
	case S::Bump: R.State = 5; break;
	case S::PickUp: R.State = 0x38; R.Step = W->PickStep; break;
	case S::PickedUp: R.State = 0x39; break;
	case S::Hunched: R.State = 0x32; break;
	case S::CornerPull: R.State = 0x3C; break;
	case S::CornerPulled: R.State = 0x3D; break;
	case S::BackDrag: R.State = 0x7F; R.Step = W->BackStep; break;
	case S::BackDragged: R.State = 0x80; R.Step = W->BackStep; break;
	case S::BackCarry: R.State = 0x81; R.Step = W->BackStep; break;
	case S::BackCarried: R.State = 0x82; R.Step = W->BackStep; break;
	case S::DoubleTeamLead: R.State = 0x83; R.Step = W->TeamStep; break;
	case S::DoubleTeamJoin: R.State = 0x84; R.Step = W->TeamStep; break;
	case S::DoubleTeamVictim: R.State = 0x85; R.Step = W->TeamStep; break;
	// Read as 0, a CPU targeting the guest referee took him for a body not yet in the match.
	case S::GuestRef: R.State = W->RefState; R.Step = W->RefStep; break;
	case S::Stomp: R.State = W->bStompRun ? 0x2A : 0x29; R.Step = W->StompStep; break;
	case S::Entry: R.State = 0xA3; R.Step = W->EntryStep; break;
	case S::LeaveRing: R.State = 0xA4; R.Step = W->LeaveStep; break;
	case S::LostRoll: R.State = 0x99; R.Step = W->LostStep; break;
	case S::LostWalk: R.State = 0x96; R.Step = W->LostStep; break;
	case S::TagWalkBack: R.State = 0x92; R.Step = W->TagStep; break;
	case S::TagIn: R.State = 0x93; R.Step = W->TagStep; break;
	case S::TagOut: R.State = 0x94; R.Step = W->TagStep; break;
	case S::TagReach: R.State = 0x95; R.Step = W->TagStep; break;
	case S::Cage: R.State = W->CageState; R.Step = W->CageStep; break;
	case S::Backstage: R.State = W->AreaState; R.Step = W->AreaStep; break;
	case S::ComboVictim: R.State = UsesRevengeCpu(W) ? 0x52 : 0; R.Step = UsesRevengeCpu(W) ? 2 : 0; break;
	default: R.State = 0; break;
	}
	const int32 AnimId = AnimIdOf(W->GetAnimName());
	switch (W->Location)
	{
	case ENMLocation::Ring: R.Loc = 1; break;
	case ENMLocation::Apron: R.Loc = 2; break;
	case ENMLocation::Floor: R.Loc = 4; break;
	case ENMLocation::Cage: R.Loc = 0x400; break;
	default:
	{
		const ANMAnnounceTable* T = W->CurTable.Get();
		const int32 Bit = T ? T->TopLocationBit() : 0x40;
		R.Loc = Bit == 0x40 ? 0x44 : (Bit | 0x20);
		break;
	}
	}
	if (St == S::OverTop && W->TransitStep == 1)
	{
		// Our Location stays the ring until the anim ends, as its collision needs, so the AI is given NM's word.
		if (AnimId == 0x2F71 || AnimId == 0x2F72) { R.Loc = 2; }
		else if (AnimId == 0x2F6F || AnimId == 0x2F70) { R.Loc = 4; }
	}
	if (W->GetRing() != NM::ActiveRing())
	{
		R.Loc = 4;   // several rings: a wrestler in another ring reads as outside (NM's AI then leaves the ring and goes after him)
	}
	R.F80 = W->GetF80();
	const bool bLying = (R.F80 & 8) != 0;
	R.bFaceDown = bLying && !W->bDownFaceUp;
	R.EE = uint8(W->SpiritFlags & 7);
	R.bHolding = W->HeldObject != nullptr;
	R.bHoldingLadder = W->HeldObject != nullptr && W->HeldObject->IsLadder();
	R.bOnLadder = W->bOnLadder || W->bDiveLadderSlot;
	R.bLadderTop = W->bLadderTop;
	R.LadderLevel = W->LadderLevel;
	R.Blocker = W->BodyTouch;
	R.bWhipped = W->IsWhipLike();
	R.bCornerRun = W->bCornerRun && (St == S::Run || St == S::RunUnder);
	R.bDPadRun = (St == S::Run || St == S::Ropes) && !W->bNoInputRun;
	R.bStrongWhip = W->bStrongWhip;
	R.bLegal = W->IsLegal();
	R.LastDamage = W->LastDamage;
	R.bDownFrozen = W->bDownFrozen;
	// The game's CPU reads the state only, never the stuck flag or the timer.
	R.bWallStuck = W->IsOnWall();
	if (!Viewer && R.State == 0x51)
	{
		float Yaw = 0.f;
		if (W->WallShoveYaw(Yaw)) { R.bWallShove = true; R.WallShoveAng = Nm12(Yaw); }
	}
	{
		const int32 Sl = W->CurMove.Slot;
		if (Sl > 0)
		{
			const ANMWrestler* Owner = W;
			if (W->Opponent)
			{
				// the record a victim loads is the attacker's: the owner is the wrestler whose moveset row has this anim
				const FNMMoveRow* M = W->FindMoveBySlot(Sl);
				if (!M || M->AttackerMontage != W->CurMove.AttackerMontage) { Owner = W->Opponent; }
			}
			if (Owner->Row.AIPreferredSlots.Contains(Sl)) { R.F8C |= 1; }
			if (Sl == W->Row.FavouriteSlot1 || Sl == W->Row.FavouriteSlot2) { R.F8C |= 2; }
			if (Sl == 0x46 || Sl == 0x51) { R.F8C |= 4; }
		}
		if (St == S::HitReact && !W->bDownReact && (AnimId == 0x311F || AnimId == 0x3120 || AnimId == 0x3136 || AnimId == 0x3137)) { R.F8C |= 0x20; }
		if (St == S::CornerDazed && AnimId == 0x2F1C) { R.F8C |= 0x40; }
	}
	R.Health = W->Condition;
	R.Spirit = W->Spirit;
	for (int32 i = 0; i < 5; ++i) { R.Parts[i] = W->BodyPart[i]; }
	R.Timer = float(W->DownTimer);
	R.SpecialTimer = float(W->SpiritTimer);
	R.HoldTimer = W->HoldTimer;
	R.Pelvis = W->PelvisWorld();
	R.Base = W->Ground;
	R.Facing = Nm12(W->Facing);
	R.AFrame = W->AnimFrame;
	R.FramesLeft = W->AnimFramesLeft();
	{
		int32 First = 0, Last = 0;
		R.ActiveStart = (W->CurAnim && NMNotifies::FindWindow(W->CurAnim, ENMWindow::Active, First, Last)) ? First : 255;
	}
	if (bFull)
	{
		FVector J[20];
		if (SampleJoints(W, W->CurAnim, W->AnimFrame, J))
		{
			for (int32 k = 0; k < 20; ++k) { R.JointY[k] = W->BaseZ() + J[k].Z; }
			R.PelvisY = R.JointY[1];
		}
	}
	R.MoveLimbs[0] = W->CurMove.DiveLimbGroups.Num() > 0 ? W->CurMove.DiveLimbGroups[0] : W->CurMove.DiveLimb;
	R.MoveLimbs[1] = W->CurMove.DiveLimbGroups.Num() > 1 ? W->CurMove.DiveLimbGroups[1] : 0;
	R.MoveLimbs[2] = W->CurMove.DiveLimbGroups.Num() > 2 ? W->CurMove.DiveLimbGroups[2] : 0;
	if (W->bStrongGrapple) { R.Gfl |= 4; }
	if (W->bBackGrapple) { R.Gfl |= 0x80; }
	if (W->bCornerGrapple) { R.Gfl |= 0x100; }
	if (W->bApronGrapple) { R.Gfl |= 0x200; }
	if (W->bApronAttack) { R.Gfl |= 0x400; }
	if (W->bSpecialAtAttempt) { R.Gfl |= 1; }
	if (W->bRunGrapple) { R.Gfl |= 0x40; }
	R.Corner = W->Corner;
	R.F4 = W->F4Bits;
	R.bTreeOfWoe = St == S::TreeOfWoe;
	if (W->bHasLastFace)
	{
		R.LastFaceId = W->LastFace.Id; R.LastFaceMid = (W->LastFace.A + W->LastFace.B) * 0.5f;
		// NM's rope faces carry 0x94, which ours leave out.
		R.LastFaceDir = uint16(W->LastFace.Axis & 0xF00);
		R.LastFaceFlags = uint16(W->LastFace.Flags ? W->LastFace.Flags : (W->LastFace.Id >= 1 && W->LastFace.Id <= 4 ? 0x94 : 0));
	}
	{
		const auto Side = [](const FVector2D& P) { return ((NM::DegToAngle(FMath::RadiansToDegrees(FMath::Atan2(P.X, P.Y))) + 0x200) >> 10) & 3; };
		R.Side60 = Side(R.Base);
		R.Side64 = Side(R.Pelvis);
	}
	R.Touch = uint16(W->GetCollideBits());
	R.RunSpeed = W->RunSpeed();
	R.P34 = uint32(W->Params34());
	R.bCpu = true;
	if (Viewer)
	{
		FVector2D Centre;
		W->ShapeRadius(FVector2D(1.f, 0.f), Centre);
		const FVector2D Dir = (Viewer->PelvisWorld() - Centre).GetSafeNormal();
		R.BodyReach = W->ShapeRadius(Dir.IsNearlyZero() ? FVector2D(1.f, 0.f) : Dir, Centre) + 90.f;
	}
	return R;
}

ANMAIController::ANMAIController()
{
	PrimaryActorTick.bCanEverTick = false;
	bWantsPlayerState = false;
	bStartAILogicOnPossess = false;
}

void ANMAIController::SetupCpu(ANMWrestler* InSelf, ANMWrestler* InOpp, int32 Level, uint32 Seed)
{
	SelfW = InSelf;
	OppW = InOpp;
	SelfW96 = SelfF80Seen = 0;
	SelfF80Update = -1;
	bLostWalkSeen = false;
	Brain.Init(FNMAISense::SlotOf(InSelf), Level, FNMAISense::Profile(InSelf), Seed);
	Brain.RayFn = [this](const FVector2D& V, float& D, int32& F) { return SelfW && FNMAISense::Ray(SelfW, V, D, F); };
	Brain.NearObjectFn = [this]() { return SelfW && FNMAISense::NearObject(SelfW); };
	{
		const FNMAIProfile Pf = FNMAISense::Profile(InSelf);
		FString Rs;
		for (int32 i = 0; i < 15; ++i) { Rs += FString::Printf(TEXT(" %d:%.0f/%d"), i, Pf.Reach[i], Pf.ReachFrames[i]); }
		UE_LOG(LogNMAI, Log, TEXT("NMAI reach (ai+0x8C):%s; B1B slots %d, anim 0x69 %X, 0xE8 %X"), *Rs, Pf.B1BSlots.Num(), Pf.Anim69, Pf.AnimE8);
	}
	UE_LOG(LogNMAI, Log, TEXT("NMAI slot %d (%s): level %d skill %d favourite 0x%X class 0x%X P38 0x%X P3C 0x%X, tree %s"), FNMAISense::SlotOf(InSelf),
		*InSelf->GetDisplayName(), Brain.Level, Brain.Skill, FNMAISense::Profile(InSelf).Favourite, FNMAISense::Profile(InSelf).Class84,
		FNMAISense::Profile(InSelf).P38, FNMAISense::Profile(InSelf).P3C, UNMAITreeSet::Get() && UNMAITreeSet::Get()->Update ? TEXT("BT_NM_CPU") : TEXT("MISSING (PRJAKI_ONLY=aitrees)"));
}

bool ANMAIController::PrepareInputs(FNMAIW All[NM::MaxBodies], int32& Me)
{
	if (!SelfW || !OppW)
	{
		return false;
	}
	if (const ANMReferee* Ref = ANMReferee::Get(SelfW))
	{
		FNMAIMatch& M = Brain.Match;
		const FNMMatchRules& Ru = Ref->GetRules();
		static const int32 TimeOpt[6] = { 1, 2, 3, 4, 5, 0 };
		M.Rules = Ref->GetRuleWord();
		M.Kind = uint32(Ru.MatchFlags);
		M.CountMode = Ru.RingOut == ENMRingOut::Count10 ? 1 : (Ru.RingOut == ENMRingOut::Count20 ? 2 : 0);
		M.bCountOn = Ref->IsCountOutOn();
		M.CountLeft = Ref->GetCountOutRemaining();
		M.ClockMin = Ref->GetClockMinutes();
		M.TimeOpt = TimeOpt[FMath::Clamp(Ru.TimeLimitOption, 0, 5)];
		M.bLadder = Ru.IsLadder();
	}
	{
		FNMAIMatch& M = Brain.Match;
		M.Venue = NM::Venue();
		M.WayBack = 0;
		if (M.Venue > 9 && SelfW->GetProps())
		{
			for (const TObjectPtr<ANMDoor>& D : SelfW->GetProps()->GetDoors())
			{
				if (!D || D->CPUWayBack == ENMCPUWayBack::None)
				{
					continue;
				}
				D->GetCPUTarget(M.WayPoint, M.WayHeading);
				M.WayBack = D->CPUWayBack == ENMCPUWayBack::Heading ? 1 : 2;
				M.WayHalfWidth = D->CPUHeadingHalfWidth;
				break;
			}
		}
	}
	{
		FNMAILadder& AL = Brain.Ladder;
		const ANMObject* LO = SelfW->GetProps() ? SelfW->GetProps()->GetLadder() : nullptr;
		AL.bValid = LO != nullptr;
		if (LO)
		{
			AL.Holder = LO->GetHolder() ? LO->GetHolder()->GetSlot() : -1;
			AL.bUpright = LO->IsUpright();
			const FVector P = LO->GetObjectLocation();
			AL.Pos = FVector2D(P);
			AL.N[0] = FVector2D(ANMWrestler::LadderSideNormal(LO, 0)).GetSafeNormal();
			AL.N[1] = -AL.N[0];
			const float Rope = NM::Ring().RopePlane;
			AL.Region = FMath::Abs(P.X) < Rope && FMath::Abs(P.Y) < Rope ? 1 : 4;
		}
	}
	const ANMWrestler* Bodies[NM::MaxBodies];
	Me = FNMAISense::ReadAll(SelfW, OppW, All, Bodies);
	for (int32 i = 0; i < NM::MaxBodies; ++i)
	{
		if (Bodies[i])
		{
			const TWeakObjectPtr<const ANMWrestler> Key(Bodies[i]);
			const uint32* Known = P38Cache.Find(Key);
			All[i].P38 = Known ? *Known : P38Cache.Add(Key, FNMAISense::P38(Bodies[i]));
		}
	}
	{
		// After updates in which the AI did not run, this update's word stands in for the missing one.
		const int32 Upd = FNMAISense::UpdateOf(SelfW);
		const uint16 PartnerF80 = All[FMath::Clamp(All[Me].PartIdx, 0, NM::MaxBodies - 1)].F80;
		if (Upd != SelfF80Update)
		{
			SelfW96 = Upd == SelfF80Update + 1 ? SelfF80Seen : PartnerF80;
			SelfF80Seen = PartnerF80;
			SelfF80Update = Upd;
		}
		All[Me].W96 = SelfW96;
	}
	{
		// The touches are the last handler pass's: the AI runs before it, as NM's does.
		const int32 T = FNMAISense::CageTouch(SelfW);
		if (!SelfW->IsOnCage()) { CageFace = 0; }
		else if (T & 8) { CageFace = 8; }
		else if (T & 4) { CageFace = 4; }
		else if (T & 0x10000) { CageFace = 1; }
		if (CageFace)
		{
			All[Me].LastFaceDir = 0x4F00;
			All[Me].LastFaceFlags = uint16(CageFace & 0xC);
		}
	}
	{
		// NM finds a man lost in its idle handler after the C-right test, so in the update he is found lost the AI still sees state 1 and
		// may press C-right once before he walks out.
		const bool bLostWalk = All[Me].State == 0x96;
		if (bLostWalk && !bLostWalkSeen) { All[Me].State = 1; }
		bLostWalkSeen = bLostWalk;
	}
	return true;
}

void ANMAIController::ResumeCpu()
{
	Brain.Plan = Brain.PStep = Brain.PCount = 0;
	Brain.Held = Brain.Press = 0;
	PrevHeld = 0;
	bPrevTaunt = false;
}

float FNMAISense::CameraMoveDamage(const ANMWrestler* W)
{
	return W ? W->CurMove.Damage : 0.f;
}

FNMPadFrame ANMAIController::StepCpu(float CameraYawDeg)
{
	// func_80118368: a record off stage runs nothing at all; a CPU entrant (state 0xA3) gets an empty pad and its AI is not called:
	// no perception, no RNG draw, no plan.
	if (SelfW && (SelfW->IsOffStage() || SelfW->GetFighterState() == ENMState::Entry))
	{
		Brain.Held = Brain.Press = 0;
		Brain.StickX = Brain.StickY = 0;
		PrevHeld = 0;
		bPrevTaunt = false;
		return FNMPadFrame();
	}
	if (SelfW && SelfW->GetOpponent() && SelfW->GetOpponent() != OppW)
	{
		OppW = SelfW->GetOpponent();
	}
	{
		FNMAIW All[NM::MaxBodies];
		int32 Me = 0;
		if (PrepareInputs(All, Me))
		{
			LastPath.Reset();
			Brain.UpdateByTrees(All, Me, bTraceLogLine() || bTraceWanted ? &LastPath : nullptr);
		}
	}
	if (Brain.TargetWrite >= 0)
	{
		// The AI wrote its own target: it is the wrestler's target at once, as NM's write is (a second pass in this update reads it).
		if (ANMWrestler* T = FNMAISense::BodyInSlot(SelfW, Brain.TargetWrite))
		{
			SelfW->SetOpponent(T);
			OppW = T;
		}
		Brain.TargetWrite = -1;
	}
	FNMPadFrame F = MakePad(CameraYawDeg);
	MountPad(F, CameraYawDeg);
	return F;
}

void ANMAIController::MountPad(FNMPadFrame& F, float CameraYawDeg)
{
	ENMState S = SelfW ? SelfW->GetFighterState() : ENMState::Idle;
	if (S != ENMState::Mount && S != ENMState::Mounted && S != ENMState::ComboAttacker && S != ENMState::ComboVictim)
	{
		MountWait = 0;
		return;
	}
	const bool bCombo = S == ENMState::ComboAttacker || S == ENMState::ComboVictim;
	if (S == ENMState::ComboVictim && FNMAISense::UsesRevengeCpu(SelfW))
	{
		// No draw of the global stream here.
		MountWait = 0;
		return;
	}
	if (bCombo)
	{
		S = S == ENMState::ComboAttacker ? ENMState::Mount : ENMState::Mounted;
	}
	auto Stick = [CameraYawDeg](int32 Dir)
	{
		static const FVector2D W[5] = { FVector2D::ZeroVector, FVector2D(0.f, 1.f), FVector2D(1.f, 0.f), FVector2D(0.f, -1.f), FVector2D(-1.f, 0.f) };
		return Dir ? NM::GameToStick(W[Dir], CameraYawDeg) : FVector2D::ZeroVector;
	};
	F.Held = F.Pressed = 0;
	F.Analog = FVector2D::ZeroVector;
	F.Stick = FVector2D::ZeroVector;
	if (--MountWait > 0)
	{
		if (S == ENMState::Mounted)
		{
			F.Stick = Stick(MountGuardDir);
			if (MountWait % 6 == 0)
			{
				F.Pressed = F.Held = int32(ENMButton::A);
			}
		}
		return;
	}
	if (S == ENMState::Mount && bCombo && SelfW->IsRevengeCombo())
	{
		static const int32 FinishDir[3] = { 1, 3, 0 };
		const bool bFinish = FMath::RandRange(0, 999) < 100;
		if (bFinish && SelfW->HadSpecialAtGrab())
		{
			if (FMath::RandBool())
			{
				F.Pressed = F.Held = int32(ENMButton::A) | int32(ENMButton::B);
			}
			else
			{
				F.Held = int32(ENMButton::Taunt);
				F.Analog = FVector2D(1.f, 0.f);
			}
		}
		else
		{
			F.Stick = Stick(bFinish ? FinishDir[FMath::RandRange(0, 2)] : FMath::RandRange(0, 4));
			F.Pressed = F.Held = int32(bFinish ? ENMButton::A : ENMButton::B);
		}
		MountWait = FMath::RandRange(8, 20);
	}
	else if (S == ENMState::Mount)
	{
		const bool bMove = FMath::RandRange(0, bCombo ? 5 : 3) == 0;
		F.Stick = Stick((bMove && !bCombo) ? 0 : FMath::RandRange(0, 4));
		F.Pressed = F.Held = int32(bMove ? ENMButton::A : ENMButton::B);
		MountWait = bCombo ? FMath::RandRange(8, 20) : FMath::RandRange(10, 40);
	}
	else
	{
		MountGuardDir = FMath::RandRange(0, 4);
		F.Stick = Stick(MountGuardDir);
		MountWait = FMath::RandRange(15, 45);
	}
}

FNMPadFrame ANMAIController::MakePad(float CameraYawDeg)
{
	// The CPU's controller words are the AI's held / press words as written: no press edges are derived from held.
	FNMPadFrame F;
	const uint16 H = Brain.Held, P = Brain.Press;
	if (SelfW)
	{
		SelfW->SwitchPreferSlot = Brain.PreferTarget;
	}
	Brain.PreferTarget = -1;
	const int32 Buttons = 0xF0FF;
	F.Held = H & Buttons;
	F.Pressed = (P & Buttons) | (P & 0xF00);
	PrevHeld = F.Held;
	// D-pad: world-absolute in NM (up = +z, right = +x). Opposite pairs ("any direction", "stop") take the facing.
	const uint16 D = (H | P) & 0xF00;
	if (D)
	{
		const FVector2D Fwd = FacingVec(SelfW ? SelfW->GetFacing() : 0.f);
		float X = float(!!(D & 0x100)) - float(!!(D & 0x200));
		float Z = float(!!(D & 0x800)) - float(!!(D & 0x400));
		const bool bPairX = (D & 0x300) == 0x300, bPairZ = (D & 0xC00) == 0xC00;
		const bool bLiteral = Brain.SelfSit == 0xD && (H & (NMAIPad::A | NMAIPad::B));
		if (bLiteral)
		{
			if (bPairX) { X = 1.f; }
			if (bPairZ) { Z = 1.f; }
			F.Stick = FVector2D(X, Z).GetSafeNormal();
		}
		else
		{
			FVector2D World(X, Z);
			if (bPairX || bPairZ) { World = Fwd; }
			World.Normalize();
			F.Stick = NM::GameToStick(World, CameraYawDeg);
			if (SelfW && (SelfW->GetFighterState() == ENMState::Ladder || SelfW->IsOnCage()))
			{
				// On the ladder and the cage wall NM reads the D-pad raw: the wrestler takes the stick as it comes.
				F.Stick = FVector2D(X, Z).GetSafeNormal();
			}
		}
	}
	const bool bTaunt = Brain.StickX != 0 || Brain.StickY != 0;
	if (bTaunt)
	{
		F.Analog = FVector2D(Brain.StickX, Brain.StickY) / 80.f;
		F.Held |= int32(ENMButton::Taunt);
		if (!bPrevTaunt) { F.Pressed |= int32(ENMButton::Taunt); }
	}
	bPrevTaunt = bTaunt;
	return F;
}

FString ANMAIController::DebugLine() const
{
	return FString::Printf(TEXT("plan %02X.%d self %02X opp %02X loc %X d %.0f skill %d pad %04X/%04X st %d,%d det %d f80 %X/%X cb %X/%X rules %X cnt %d/%d clk %d tgt %d kind %X"),
		Brain.Plan, Brain.PStep, Brain.SelfSit, Brain.OppSit, Brain.Cat82,
		SelfW && OppW ? FVector2D::Distance(SelfW->GetPelvisGround(), OppW->GetPelvisGround()) : 0.f,
		Brain.Skill, Brain.Held, Brain.Press, Brain.StickX, Brain.StickY, Brain.GetScratch9C(),
		SelfW ? SelfW->GetF80() : 0, OppW ? OppW->GetF80() : 0, SelfW ? SelfW->GetCollideBits() : 0, OppW ? OppW->GetCollideBits() : 0,
		Brain.Match.Rules, Brain.Match.bCountOn ? 1 : 0, Brain.Match.CountLeft, Brain.Match.ClockMin, Brain.GetTargetSlot(), Brain.Match.Kind)
		+ ((Brain.Match.Kind & 0x10000) ? TEXT(" ") + Brain.CageLine() : FString())
		+ (Brain.Match.Venue > 9 || Brain.OnRaisedTop() ? TEXT(" ") + Brain.BackstageLine() : FString())
		+ (Brain.IsRevengeRules() ? FString::Printf(TEXT(" rv %d/%d"), Brain.RvLockChoice, Brain.RvLockCount) : FString())
		+ (bTraceLogLine() && LastPath.Num() ? TEXT(" path ") + FString::Join(LastPath, TEXT(" > ")) : FString());
}

bool ANMAIController::bTraceLogLine()
{
	static const bool b = FParse::Param(FCommandLine::Get(), TEXT("NMAITrace"));
	return b;
}
