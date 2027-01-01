// The tag team match, the wrestler's side (Docs/PRJAKI_TagMatch.md): legality, the tag and its states, the walk back.

#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMMoveTuningData.h"
#include "Core/NMTableAsset.h"

#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchRules.h"
#include "Match/NMReferee.h"
#include "Arena/NMRopes.h"
#include "Arena/NMProps.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMTag, Log, All);

namespace
{
	struct FTagTTables
	{
		FVector2D PointA[4], PointB[4];
	};
	/** UNMMoveTuningData in the shapes this file's code reads, made again when the asset changes (game thread only). */
	const FTagTTables& TagT()
	{
		static TNMTableCache<FTagTTables> Cache;
		return Cache.Get([](FTagTTables& T)
		{
			const UNMMoveTuningData& D = UNMMoveTuningData::Get();
			(void)D;
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Clips = [](const TArray<TSoftObjectPtr<UAnimMontage>>& L, int32* Out, int32 N, int32 Less) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I].IsNull() ? 0 : NMMoveTuning::AnimId(L[I]) - Less; } };
			(void)Ints; (void)Floats; (void)Clips;
			for (int32 I = 0; I < 4 && I < D.TagApronPointsA.Num(); ++I) { T.PointA[I] = D.TagApronPointsA[I]; }
			for (int32 I = 0; I < 4 && I < D.TagApronPointsB.Num(); ++I) { T.PointB[I] = D.TagApronPointsB[I]; }
		});
	}
}

namespace
{
	float YawOfV(const FVector2D& D) { return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); }
	FVector2D DirOfYawDeg(float Deg) { return FVector2D(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg))); }

	constexpr int32 SideDPad[4] = { 0x800, 0x100, 0x400, 0x200 };
	constexpr int32 DiagDPad(bool bTeamB) { return bTeamB ? 0x900 : 0x600; }

	int32 RopeTouchBit(int32 Side)
	{
		const FVector2D Out = ANMRopes::Outward(Side & 3);
		return Out.X > 0.5f ? 0x100 : Out.X < -0.5f ? 0x200 : Out.Y > 0.5f ? 0x400 : 0x800;
	}

	int32 OwnPost(bool bTeamB) { return bTeamB ? 0 : 2; }

	bool IsCornerSide(bool bTeamB, int32 Side) { return bTeamB ? (Side == 0 || Side == 1) : (Side == 2 || Side == 3); }
}

bool ANMWrestler::IsTagKind() const
{
	const ANMReferee* R = Referee();
	return R && R->GetRules().IsTag();
}

bool ANMWrestler::IsTagMatch() const
{
	return IsTagKind() && !(MatchRuleWord() & NMRule::NoTag);
}

int32 ANMWrestler::GetTagStateNumber() const
{
	switch (State)
	{
	case ENMState::TagWalkBack: return 0x92;
	case ENMState::TagIn:       return 0x93;
	case ENMState::TagOut:      return 0x94;
	case ENMState::TagReach:    return 0x95;
	default:                    return 0;
	}
}

bool ANMWrestler::TagAllowedOut() const
{
	if (!IsTagMatch() || bLegal || !TagPartner)
	{
		return true;
	}
	if (PartnerInPinOrHold())
	{
		return true;
	}
	for (const ANMWrestler* B : Bodies)
	{
		if (B && B->bInMatch && !B->bOffStage && !B->IsLost() && B->bLegal && B->Location != ENMLocation::Ring && B->Location != ENMLocation::Apron)
		{
			return true;
		}
	}
	return false;
}

bool ANMWrestler::TagHelpWindow() const
{
	if (!IsTagMatch())
	{
		return false;
	}
	for (const ANMWrestler* B : Bodies)
	{
		if (B && B->TagPartner && B->bInMatch && !B->bOffStage && !B->IsLost() && !B->bLegal && B->Location == ENMLocation::Ring
			&& (B->TagF2 & 4) && !(B->TagF2 & 2))
		{
			return true;
		}
	}
	return false;
}

bool ANMWrestler::TagMayComeIn() const
{
	if (!IsTagMatch() || bLegal || !TagPartner)
	{
		return false;
	}
	return PartnerInPinOrHold() || TagAllowedOut() || TagHelpWindow();
}

bool ANMWrestler::InTagSpot() const
{
	if ((State == ENMState::Turnbuckle || (State == ENMState::TagReach && bTagTop)) && Corner == OwnPost(bTeamB))
	{
		return true;
	}
	if (Location == ENMLocation::Apron)
	{
		return bTeamB ? (Ground.X > 20.f && Ground.Y > 20.f) : (Ground.X < -20.f && Ground.Y < -20.f);
	}
	return false;
}

void ANMWrestler::TagReadyFlags()
{
	if (!TagPartner || !IsTagKind())
	{
		return;
	}
	switch (State)
	{
	case ENMState::Apron:
		TagF2 |= ApronStep == 2 ? 8 : 0;
		break;
	case ENMState::Run:
		TagF2 |= (Location == ENMLocation::Apron && RunStep >= 20 && RunStep < 23) ? 8 : 0;
		break;
	case ENMState::Taunt:
		TagF2 |= TauntStep == 11 ? 8 : 0;
		break;
	case ENMState::TagReach:
		TagF2 |= bTagTop ? 0x10 : 8;
		break;
	case ENMState::Turnbuckle:
		TagF2 |= (F4Bits & 0xA) ? 0x10 : 0;
		break;
	default:
		break;
	}
}

void ANMWrestler::TagHelpTick()
{
	if (!IsTagMatch() || !TagPartner)
	{
		TagHelpTimer = 0;
		return;
	}
	if (bLegal)
	{
		++LegalUpdates;
	}
	if (TagF2 & 1)
	{
		const ANMReferee* R = Referee();
		const int32 Limit = R ? R->GetRules().TagHelpUpdates() : 150;
		if (++TagHelpTimer > Limit)
		{
			if (!(TagF2 & 2))
			{
				UE_LOG(LogNMTag, Log, TEXT("NMTAG %s (slot %d): his help time is up (%d updates)"), *Row.DisplayName, Slot, TagHelpTimer);
			}
			TagF2 |= 2;
		}
	}
	else
	{
		TagHelpTimer = 0;
		TagF2 &= ~2;
	}
}

bool ANMWrestler::TagOutOfPlace(bool bEnter)
{
	const ANMReferee* R = Referee();
	if (!IsTagMatch() || !TagPartner || (R && R->IsMatchOver()))
	{
		return false;
	}
	if (TagAllowedOut())
	{
		TagF2 &= ~5;
	}
	else if (State != ENMState::Turnbuckle && Location == ENMLocation::Apron && IsCornerSide(bTeamB, TransitSide & 3))
	{
		TagF2 &= ~5;
	}
	else
	{
		TagF2 |= 1;
	}
	if ((TagF2 & 1) && (TagF2 & 2))
	{
		if (bEnter)
		{
			ReleaseHeld(0);
			SetState(ENMState::TagWalkBack, ENMSet::Next);
			TagStep = 0;
			WalkDir = -1;
			LastAction = TEXT("help time up: back to his corner");
			UE_LOG(LogNMTag, Log, TEXT("NMTAG %s (slot %d): state 0x92 at w+0x54 = %d, from (%.0f, %.0f) area %d"), *Row.DisplayName, Slot, TagHelpTimer, Ground.X, Ground.Y,
				int32(Location));
		}
		return true;
	}
	return false;
}

int32 ANMWrestler::TagDPadBits(const FNMPadFrame& Pad, float CameraYawDeg) const
{
	return DPadBits(Pad, CameraYawDeg);
}

bool ANMWrestler::TryTag(const FNMPadFrame& Pad, float CameraYawDeg, bool bFromTop)
{
	// neither needs the other's buttons
	if (!IsTagMatch() || !TagPartner)
	{
		return false;
	}
	ANMWrestler* P = TagPartner;
	if (!P->bInMatch || P->bOffStage || P->IsLost())
	{
		return false;
	}
	const float Dist = float(FVector2D::Distance(PelvisWorld(), P->PelvisWorld()));
	if (bLegal)
	{
		if (Location != ENMLocation::Ring || P->bLegal || !P->InTagSpot() || Dist >= 130.f)
		{
			return false;   // the legal man on the apron, just tagged in, can't tag back out until he is in the ring
		}
		const int32 D = TagDPadBits(Pad, CameraYawDeg);
		if ((P->TagF2 & 8) && P->Location == ENMLocation::Apron && (D & SideDPad[P->TransitSide & 3]))
		{
			StartTagPair(P, false);
			return true;
		}
		if ((P->TagF2 & 0x10) && (D & DiagDPad(bTeamB)) == DiagDPad(bTeamB))
		{
			StartTagPair(P, true);
			return true;
		}
		return false;
	}
	if (!InTagSpot() || Dist >= 130.f || !P->bLegal || P->Location != ENMLocation::Ring || !(P->State == ENMState::Idle || P->State == ENMState::Walk))
	{
		return false;
	}
	StartTagPair(P, bFromTop || State == ENMState::Turnbuckle);
	return true;
}

void ANMWrestler::StartTagPair(ANMWrestler* Partner, bool bTop)
{
	ANMWrestler* In = bLegal ? Partner : this;
	ANMWrestler* Out = bLegal ? this : Partner;
	for (ANMWrestler* W : { Out, In })
	{
		W->SetState(W == Out ? ENMState::TagOut : ENMState::TagIn, ENMSet::Next);
		W->StateSetUpdate = FMath::Max(W->StateSetUpdate, CurrentUpdate);
		W->TagStep = bTop ? 2 : 0;
		W->bTagTop = bTop;
		W->WalkDir = -1;
	}
	Out->LastAction = TEXT("tags his partner");
	In->LastAction = TEXT("tagged in");
	UE_LOG(LogNMTag, Log, TEXT("NMTAG tag%s: %s (slot %d, legal) to %s (slot %d), %.0f apart, pressed by %s"), bTop ? TEXT(" on the post") : TEXT(""), *Out->Row.DisplayName,
		Out->Slot, *In->Row.DisplayName, In->Slot, FVector2D::Distance(Out->PelvisWorld(), In->PelvisWorld()), *Row.DisplayName);
}

void ANMWrestler::StepTagOut()
{
	if (TagStep == 0 || TagStep == 2)
	{
		ReleaseHeld(0);
		const ANMWrestler* P = TagPartner;
		FVector2D Inward(0.f, 0.f);
		if (P)
		{
			if (TagStep == 2)
			{
				Inward = (-NM::Ring().Posts[P->Corner & 3]).GetSafeNormal();
			}
			else
			{
				Inward = -ANMRopes::Outward(P->TransitSide & 3);
			}
		}
		const FVector2D Target = P ? P->PelvisWorld() + Inward * 80.f : Ground;
		const float FaceYaw = YawOfV(-Inward);
		PrevGround += PelvisWorld() - Ground;   // the base under the pelvis first, as NM does for its slides
		Ground = PelvisWorld();
		TagSlideLeft = 12;
		TagSlideVel = (Target - Ground) / 12.f;
		TagSlideTurn = FMath::FindDeltaAngleDegrees(Facing, FaceYaw) / 12.f;
		PlayAnim(NMAnim(0x327C), false, 2);
		TagStep += 1;
		LastAction = TEXT("tags his partner");
	}
	if (TagSlideLeft > 0)
	{
		Ground += TagSlideVel;
		Facing = FRotator::NormalizeAxis(Facing + TagSlideTurn);
		--TagSlideLeft;
	}
	if (AnimAtLastFrame())
	{
		CommitAnimEnd();
		ToIdle();
		LastAction = TEXT("tagged out");
	}
}

void ANMWrestler::StepTagIn()
{
	switch (TagStep)
	{
	case 0:
	{
		ReleaseHeld(0);
		const FVector2D N = ANMRopes::Outward(TransitSide & 3), A = ANMRopes::AlongAxis(TransitSide & 3);
		Ground = N * NM::Ring().ApronLine + A * float(FVector2D::DotProduct(Ground, A));
		Facing = YawOfV(-N);
		PlayAnim(NMAnim(0x327B), false, 2);
		TagStep = 1;
		return;
	}
	case 1:
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			TagSwap();
			SetState(ENMState::Apron, ENMSet::Next);
			ApronStep = 2;
			ApronBusy = 0;
			ApronPostPush = 0;
			PlayAnim(NMAnim(0x2DE1), true, 2);
			LastAction = TEXT("legal, on the apron");
		}
		return;
	case 2:
	{
		ReleaseHeld(0);
		const float Inward = YawOfV(-NM::Ring().Posts[Corner & 3]);
		const bool bFront = FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, Inward)) <= 90.f;
		PlayAnim(NMAnim(bFront ? 0x327E : 0x327F), false, 2);
		TagStep = 3;
		return;
	}
	default:
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			TagSwap();
			SetState(ENMState::Turnbuckle, ENMSet::Next);
			TurnStep = 2;
			HoldTop = 0;
			PlayAnim(NMAnim(0x2F3C), true, 2);
			LastAction = TEXT("legal, on the top rope");
		}
		return;
	}
}

void ANMWrestler::StepTagReach(const FNMPadFrame& Pad)
{
	// the reach does not tag by itself
	switch (TagStep)
	{
	case 0:
		PlayAnim(NMAnim((TagPartner && (TagPartner->F80 & 8)) ? 0x3278 : 0x3277), false, 2);
		TagStep = 1;
		return;
	case 1:
		if ((Pad.WasPressed(ENMButton::CUp) && PartnerInPinOrHold()) || AnimAtLastFrame())
		{
			CommitAnimEnd();
			SetState(ENMState::Apron, ENMSet::Next);
			ApronStep = 2;
			ApronBusy = 0;
			PlayAnim(NMAnim(0x2DE1), true, 2);
		}
		return;
	case 2:
	{
		const float Inward = YawOfV(-NM::Ring().Posts[Corner & 3]);
		const bool bFront = FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, Inward)) <= 90.f;
		PlayAnim(NMAnim(bFront ? 0x3279 : 0x327A), false, 1);
		TagStep = 3;
		return;
	}
	default:
		++HoldTop;
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			SetState(ENMState::Turnbuckle, ENMSet::Next);
			TurnStep = 2;
			PlayAnim(NMAnim(0x2F3C), true, 1);
		}
		return;
	}
}

bool ANMWrestler::StartTagReach(bool bTop)
{
	if (!IsTagMatch() || bLegal || !TagPartner || !TagPartner->bLegal || !InTagSpot() || !NMAnim(bTop ? 0x3279 : 0x3277))
	{
		return false;
	}
	SetState(ENMState::TagReach, ENMSet::Rerun);
	TagStep = bTop ? 2 : 0;
	bTagTop = bTop;
	WalkDir = -1;
	LastAction = TEXT("reaches for the tag");
	return true;
}

void ANMWrestler::TagSwap()
{
	ANMWrestler* Out = TagPartner;
	bLegal = true;
	LegalUpdates = 0;
	LegalHealth = Condition;
	TagF2 &= ~5;
	TagHelpTimer = 0;
	if (Out)
	{
		Out->bLegal = false;
		Out->TagF2 |= 4;
	}
	ANMWrestler* Same = nullptr;
	ANMWrestler* Other = nullptr;
	for (ANMWrestler* B : Bodies)
	{
		if (!B || B == this || B == Out || B->bTeamB == bTeamB)
		{
			continue;
		}
		if (B->Slot == (Slot ^ 2)) Same = B;
		if (B->Slot == (Slot ^ 3)) Other = B;
	}
	ANMWrestler* NewTarget = (Same && Same->bInMatch && Same->bLegal) ? Same : (Other ? Other : Same);
	if (NewTarget)
	{
		Opponent = NewTarget;
	}
	for (ANMWrestler* B : Bodies)
	{
		if (B && B->bTeamB != bTeamB)
		{
			B->Opponent = this;
		}
	}
	if (ANMMatchGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ANMMatchGameMode>() : nullptr)
	{
		GM->OnTagSwap(this, Out);
	}
	UE_LOG(LogNMTag, Log, TEXT("NMTAG swap: %s (slot %d) is legal, %s (slot %d) out; his target slot %d"), *Row.DisplayName, Slot, Out ? *Out->Row.DisplayName : TEXT("-"),
		Out ? Out->Slot : -1, Opponent ? Opponent->Slot : -1);
}

void ANMWrestler::TagRetargetAtRopes()
{
	const ANMWrestler* P = TagPartner;
	if (!P)
	{
		return;
	}
	const ENMState S = P->State;
	if (S == ENMState::HoldAttacker || S == ENMState::BackDrag || S == ENMState::BackCarry)
	{
		for (ANMWrestler* B : Bodies)
		{
			if (B && B->bTeamB != bTeamB && !B->bLegal && B->bInMatch)
			{
				Opponent = B;
			}
		}
	}
	else if ((S == ENMState::HoldVictim || S == ENMState::BackDragged || S == ENMState::BackCarried) && P->Opponent)
	{
		Opponent = P->Opponent;
	}
}

bool ANMWrestler::TagApronInput(const FNMPadFrame& Pad, float CameraYawDeg)
{
	if (!Pad.WasPressed(ENMButton::CUp) || !IsTagMatch() || !TagPartner)
	{
		return false;
	}
	if (TryTag(Pad, CameraYawDeg, false))
	{
		return true;
	}
	const bool bTowardRing = (TagDPadBits(Pad, CameraYawDeg) & SideDPad[(TransitSide + 2) & 3]) != 0;
	if (!bTowardRing || bLegal)
	{
		return false;
	}
	if (!TagMayComeIn())
	{
		StartTagReach(false);
		return true;
	}
	TagRetargetAtRopes();
	return false;
}

bool ANMWrestler::TagTopInput(const FNMPadFrame& Pad, float CameraYawDeg)
{
	if (!IsTagMatch() || !TagPartner || bLegal || Corner != OwnPost(bTeamB) || !(Pad.WasPressed(ENMButton::L) || Pad.WasPressed(ENMButton::CUp)))
	{
		return false;
	}
	if (TryTag(Pad, CameraYawDeg, true))
	{
		return true;
	}
	return StartTagReach(true);
}

void ANMWrestler::StepTagWalkBack()
{
	if (TagAllowedOut())
	{
		TagF2 &= ~5;
		if (Location == ENMLocation::Apron)
		{
			SetState(ENMState::Apron, ENMSet::Next);
			ApronStep = 2;
			PlayAnim(NMAnim(0x2DE1), true, 2);
		}
		else
		{
			ToIdle();
		}
		return;
	}
	switch (Location)
	{
	case ENMLocation::Ring:
	{
		if (TagStep == 0)
		{
			WalkBackAim = (Slot & 1) ? -1 : 1;
			TagStep = 1;
		}
		const FVector2D Post = NM::Ring().Posts[OwnPost(bTeamB)];
		const float Aim = YawOfV(Post - Ground) + float(WalkBackAim) * NM::AngleToDeg(0xAA);
		TurnToward(Aim, NM::AngleToDeg(0x155));
		const FVector2D Dir = DirOfYawDeg(Facing);
		StepWalk(FNMPadFrame(), 0.f, false, &Dir);
		const int32 Bits = WorldCollide(1.f, 0x2u, 0, nullptr, false);
		const FVector2D P = PelvisWorld();
		const bool bQuad = bTeamB ? (P.X > 0.f && P.Y > 0.f) : (P.X < 0.f && P.Y < 0.f);
		for (int32 Side = 0; Side < 4 && bQuad; ++Side)
		{
			if (IsCornerSide(bTeamB, Side) && (Bits & RopeTouchBit(Side)))
			{
				ReleaseHeld(0);
				StartRingExit(Side);
				LastAction = TEXT("back to his corner: out");
				return;
			}
		}
		return;
	}
	case ENMLocation::Apron:
		if (IsCornerSide(bTeamB, TransitSide & 3))
		{
			TagF2 &= ~5;
			SetState(ENMState::Apron, ENMSet::Next);
			ApronStep = 2;
			PlayAnim(NMAnim(0x2DE1), true, 2);
			return;
		}
		if (NMAnim(0x2F60))
		{
			bTransitIn = false;
			SetState(ENMState::RingTransit);
			TransitStep = 3;
			PlayAnim(NMAnim(0x2F60), false, 2);
			LastAction = TEXT("back to his corner: down from the far apron");
		}
		return;
	case ENMLocation::Table:
		if (const ANMAnnounceTable* T = TableUnderMe())
		{
			TArray<FNMFace> Top;
			T->GatherTopFaces(Top);
			const FNMFace* Best = nullptr;
			const FVector2D P = PelvisWorld();
			for (const FNMFace& F : Top)
			{
				if ((F.Flags & NMFace::ExitDown) && (!Best || FVector2D::DotProduct(P - F.A, F.N) < FVector2D::DotProduct(P - Best->A, Best->N)))
				{
					Best = &F;
				}
			}
			if (Best)
			{
				ObjFace = *Best;
				StartObjectAction(EObjAction::TableDown);
			}
		}
		return;
	default:
	{
		const FVector2D* Points = bTeamB ? TagT().PointB : TagT().PointA;
		for (int32 Side = 0; Side < 4; ++Side)
		{
			if (IsCornerSide(bTeamB, Side) && FVector2D::Distance(Ground, Points[Side]) <= 10.f && !IsLost())
			{
				StartClimbFromFloor(Side);
				LastAction = TEXT("back to his corner: up onto the apron");
				return;
			}
		}
		const int32 Side = ANMRopes::SideFacing(PelvisWorld()) & 3;
		const FVector2D To = Points[Side] - Ground;
		TurnToward(YawOfV(To), NM::AngleToDeg(0x155));
		const FVector2D Dir = To.GetSafeNormal();
		if (To.Size() <= WalkSpeed(false))
		{
			Ground = Points[Side];   // the last step lands on the point: the 10 test takes it next update
			return;
		}
		StepWalk(FNMPadFrame(), 0.f, false, &Dir);
		return;
	}
	}
}

bool ANMWrestler::TagWinnerClimbIn()
{
	const ANMReferee* R = Referee();
	// a triple threat / handicap too: the branch reads no kind
	if (!R || !R->IsMatchOver() || !(LossFlags & 4) || !(IsTagKind() || R->GetRules().IsThreeWay()) || !NMAnim(0x2F5A))
	{
		return false;
	}
	bTransitIn = true;
	Location = ENMLocation::Ring;
	SetState(ENMState::RingTransit);
	TransitStep = 3;
	PlayAnim(NMAnim(ApronEntryAnim()), false, 2);
	LastAction = TEXT("WINNER: in for his taunt");
	return true;
}

bool ANMWrestler::StartApronTaunt()
{
	const FNMMoveRow* T = FindMoveBySlot(0xEA);
	UAnimMontage* Anim = T ? T->AttackerMontage.Get() : nullptr;
	if (!Anim || Location != ENMLocation::Apron)
	{
		return false;
	}
	TauntRow = *T;
	CurMove = *T;
	bSpecialTaunt = false;
	WalkDir = -1;
	SetState(ENMState::Taunt);
	TauntStep = 11;
	PlayAnim(Anim, false, 3);
	LastAction = FString::Printf(TEXT("apron taunt: %s"), *T->MoveName);
	return true;
}

void ANMWrestler::StepApronTaunt(const FNMPadFrame& Pad, float CameraYawDeg)
{
	if (Pad.WasPressed(ENMButton::CUp))
	{
		CommitAnimEnd();
		SetState(ENMState::Apron, ENMSet::Same);
		ApronStep = 2;
		ApronBusy = 0;
		StepApron(Pad, CameraYawDeg);
		if (State == ENMState::Apron && ApronStep == 2 && CurAnim != NMAnim(0x2DE1))
		{
			PlayAnim(NMAnim(0x2DE1), true, 2);
		}
		return;
	}
	if (!AnimAtLastFrame())
	{
		return;
	}
	ChangeSpirit(TauntRow.SpiritAttacker + (Condition < 49.f ? 3.f : 0.f), true);
	if (Opponent)
	{
		Opponent->ChangeSpirit(TauntRow.SpiritVictim, true);
	}
	const int32 P = CommitAnimEnd();
	ApplyPosture(P >= 0 ? P : 1, false);
}

