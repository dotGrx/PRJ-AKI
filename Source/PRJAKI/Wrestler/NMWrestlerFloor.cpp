// ANMWrestler: floor <-> ring interactions (Docs/NM_FloorRingInteractions.md).

#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMMoveTuningData.h"
#include "Core/NMTableAsset.h"
#include "Backstage/NMBackstage.h"

#include "Arena/NMArena.h"
#include "Arena/NMFFNYEntity.h"
#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchTally.h"
#include "Arena/NMProps.h"
#include "Arena/NMRopes.h"
#include "Wrestler/NMAnimNotifies.h"
#include "Arena/NMCrowd.h"
#include "Arena/NMSurface.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"

namespace
{
	struct FFloorTTables
	{
		int32 KindSfx[4] = {};
		float Range[4] = {};
	};
	const FFloorTTables& FloorT()
	{
		static TNMTableCache<FFloorTTables> Cache;
		return Cache.Get([](FFloorTTables& T)
		{
			const UNMMoveTuningData& D = UNMMoveTuningData::Get();
			(void)D;
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Clips = [](const TArray<TSoftObjectPtr<UAnimMontage>>& L, int32* Out, int32 N, int32 Less) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I].IsNull() ? 0 : NMMoveTuning::AnimId(L[I]) - Less; } };
			(void)Ints; (void)Floats; (void)Clips;
			Ints(D.WallSoundOfKind, T.KindSfx, 4);
			Floats(D.WallReach, T.Range, 4);
		});
	}
}

namespace
{
	FVector2D YawVec(float Deg) { return FVector2D(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg))); }
	float VecYaw(const FVector2D& D) { return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); }
	/** Whip direction index (0 = +z, 2 = +x, odd = diagonals) -> port yaw. */
	float WhipYaw(int32 Dir) { return 90.f - 45.f * float(Dir); }
	constexpr uint32 MaskWhole = 0xFFFFE;

	float Cross2(const FVector2D& A, const FVector2D& B) { return A.X * B.Y - A.Y * B.X; }

	/** Where the segment P -> P + V crosses A..B, as a fraction of V (-1 = no crossing). */
	float SegmentHit(const FVector2D& P, const FVector2D& V, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D E = B - A;
		const float Den = Cross2(V, E);
		if (FMath::Abs(Den) < 1e-4f)
		{
			return -1.f;
		}
		const FVector2D W = A - P;
		const float T = Cross2(W, E) / Den, U = Cross2(W, V) / Den;
		return (T >= 0.f && T <= 1.f && U >= 0.f && U <= 1.f) ? T : -1.f;
	}

	int32 AxisOf(const FVector2D& N)
	{
		int32 Axis = 0;
		if (FMath::Abs(N.X) > 0.05f) { Axis |= N.X < 0.f ? 0x100 : 0x200; }
		if (FMath::Abs(N.Y) > 0.05f) { Axis |= N.Y < 0.f ? 0x400 : 0x800; }
		return Axis;
	}

	bool BonePos(const USkeletalMeshComponent* M, const TCHAR* Name, FVector& Out)
	{
		return NM::BoneGame(M, Name, Out);
	}

	/** The rope plane of side S as a face, normal into the ring; Plane = its distance from the centre. */
	FNMFace RopeFace(int32 S, float HalfLen, float Plane = NM::Ring().RopePlane)
	{
		FNMFace F;
		const FVector2D N = ANMRopes::Outward(S), A = ANMRopes::AlongAxis(S);
		F.A = N * Plane - A * HalfLen;
		F.B = N * Plane + A * HalfLen;
		F.N = -N;
		F.Id = 1 + S;
		F.Flags = NMFace::ThrowTarget | NMFace::RunEntry;
		F.Axis = AxisOf(F.N);
		return F;
	}
}

bool ANMWrestler::ProbeSegment(const FVector2D& V, FNMFace& Out) const
{
	// func_8012D58C
	TArray<FNMFace> Faces;
	if (FaceOverride.Num() > 0)
	{
		Faces = FaceOverride;
	}
	else if (Location == ENMLocation::Floor && Props)
	{
		Faces = Props->GetFloorFaces();
	}
	else if (Location == ENMLocation::Table && TableUnderMe())
	{
		TableUnderMe()->GatherTopFaces(Faces);
	}
	else if (Location == ENMLocation::Ring)
	{
		for (int32 S = 0; S < 4; ++S)
		{
			Faces.Add(RopeFace(S, NM::Ring().RopePlane));
		}
	}
	const FVector2D P = PelvisWorld();
	float Best = 2.f;
	for (const FNMFace& F : Faces)
	{
		const float T = SegmentHit(P, V, F.A, F.B);
		if (T >= 0.f && T < Best)
		{
			Best = T;
			Out = F;
		}
	}
	return Best <= 1.f;
}

void ANMWrestler::StartPlaneSlide(const FNMFace& Face, int32 N, float AngOff, float Dist)
{
	const FVector2D P = PelvisWorld();
	PrevGround += P - Ground;
	Ground = P;
	const FVector2D Target = P + Face.N * (Dist - FVector2D::DotProduct(P - Face.A, Face.N));
	ClimbSlideLeft = N;
	ClimbVel = (Target - Ground) / float(N);
	ClimbTurn = FMath::FindDeltaAngleDegrees(Facing, VecYaw(Face.N) + AngOff) / float(N);
}

void ANMWrestler::SetTossFaceOverride(int32 CrossedSide)
{
	FaceOverride.Reset();
	FaceOverride.Add(RopeFace((CrossedSide + 1) % 4, NM::Ring().FloorHalfX));
	FaceOverride.Add(RopeFace((CrossedSide + 3) % 4, NM::Ring().FloorHalfX));
}

void ANMWrestler::SetCrossingOverride(int32 CrossedSide, float Plane)
{
	FaceOverride.Reset();
	FaceOverride.Add(RopeFace((CrossedSide + 1) % 4, NM::Ring().FloorHalfX, Plane));
	FaceOverride.Add(RopeFace((CrossedSide + 3) % 4, NM::Ring().FloorHalfX, Plane));
}

bool ANMWrestler::TryReachUnder()
{
	// func_80125F5C: the opponent's distance is not checked
	bReachUnder = false;
	FNMFace F;
	if (!GrabsUnder() || !ProbeSegment(YawVec(Facing) * 80.f, F)
		|| (Opponent->Location == ENMLocation::Ring ? (!Cast<ANMRingSkirt>(F.Owner) || (F.Flags & NMFace::Post))
			: !(Cast<ANMAnnounceTable>(F.Owner) || Cast<ANMRaisedArea>(F.Owner))))
	{
		return false;
	}
	UAnimMontage* Reach = NMAnim(0x2E7D);
	if (!Reach)
	{
		return false;
	}
	bReachUnder = true;
	PlayAnim(Reach, false, 3);
	LastAction = TEXT("reach under the rope");
	return true;
}

bool ANMWrestler::ReachUnderConnects() const
{
	// func_80126384: no height test
	if (!GrabsUnder())
	{
		return false;
	}
	const uint16 OF80 = Opponent->GetF80();
	if (Opponent->State != ENMState::Grappled && (OF80 & 3))
	{
		return false;
	}
	if ((OF80 & 8) || ((OF80 & 0xC0) && !(OF80 & 0x200)) || Opponent->State == ENMState::Down || Opponent->IsLyingShape())
	{
		return false;
	}
	// the game's own pose for this update, not the drawn mesh, so the reach doesn't depend on the frame rate
	const FVector2D T = Opponent->PelvisWorld();
	TArray<FVector2D> Joints;
	JointsAtFrame(CurAnim, AnimFrame, Joints, true);
	const float Hand = Joints.IsValidIndex(17) ? float(FVector2D::Distance(Joints[17], T)) : TNumericLimits<float>::Max();
	const float UpperArm = Joints.IsValidIndex(19) ? float(FVector2D::Distance(Joints[19], T)) : TNumericLimits<float>::Max();
	static const bool bLogReach = FParse::Param(FCommandLine::Get(), TEXT("NMLogReach"));   // -NMLogReach: log the reach each update of its window
	if (bLogReach && Joints.IsValidIndex(19))
	{
		UE_LOG(LogTemp, Log, TEXT("NMREACH %d hand B (%.0f,%.0f) upper arm B (%.0f,%.0f) his pelvis (%.0f,%.0f): %.0f / %.0f of 45"), AnimFrame, Joints[17].X, Joints[17].Y,
			Joints[19].X, Joints[19].Y, T.X, T.Y, Hand, UpperArm);
	}
	return Hand <= 45.f || UpperArm <= 45.f;
}

bool ANMWrestler::TryToss(const FNMPadFrame& Pad, float CameraYawDeg)
{
	if (Location == ENMLocation::Ring && RumbleMatch() && (MatchRuleWord() & NMRule::InstantRingOut))
	{
		return false;
	}
	if (IsCageMatch())
	{
		return false;
	}
	// func_8011C5AC
	const int32 Dir = PickWhipDir(Pad, CameraYawDeg);
	FNMFace F;
	if (!ProbeSegment(YawVec(WhipYaw(Dir)) * 100.f, F) || FVector2D::DotProduct(YawVec(Facing), F.N) <= -0.7071f
		|| !(F.Flags & NMFace::ThrowTarget))
	{
		return false;
	}
	if (Location == ENMLocation::Ring && F.Id >= 1 && F.Id <= 4)
	{
		StartFloorPair(EFloorPair::TossOver, F);
		return true;
	}
	if (Location == ENMLocation::Floor && Cast<ANMRingSkirt>(F.Owner))
	{
		StartFloorPair(EFloorPair::TossIn, F);
		return true;
	}
	if (Location == ENMLocation::Floor && Cast<ANMAnnounceTable>(F.Owner))
	{
		StartFloorPair(EFloorPair::TossOntoTable, F);
		return true;
	}
	if (Location == ENMLocation::Table)
	{
		StartFloorPair(EFloorPair::TossOffTable, F);
		return true;
	}
	return false;
}

bool ANMWrestler::TryShortWhip(int32 Dir)
{
	// func_8011B320
	if (Location == ENMLocation::Ring && bStrongGrapple && (Dir & 1) && Opponent)
	{
		const FVector2D* Posts = NM::Ring().Posts;
		const int32 C = Dir / 2;
		const float IntoRing = VecYaw(-Posts[C]);
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(IntoRing, Facing)) <= NM::AngleToDeg(0x2FF)
			&& FVector2D::Distance(Ground, Posts[C]) < 100.f)
		{
			ShortWhipCorner = C;
			Opponent->bCornerShortWhip = true;
			StartFloorPair(EFloorPair::ShortWhip, FNMFace());
			return true;
		}
	}
	if (bCageWhip && IsCageMatch() && Opponent)
	{
		FNMFace C;
		if (ProbeSegment(YawVec(WhipYaw(Dir)) * 100.f, C) && FVector2D::DotProduct(YawVec(Facing), C.N) > -0.7071f)
		{
			Opponent->bCageRam = true;
			bCageRam = false;
			StartFloorPair(EFloorPair::ShortWhip, C);
			return true;
		}
		return false;
	}
	FNMFace F;
	if (Location != ENMLocation::Floor || !ProbeSegment(YawVec(WhipYaw(Dir)) * 100.f, F)
		|| FVector2D::DotProduct(YawVec(Facing), F.N) <= -0.7071f || !(F.Flags & NMFace::WhipInto))
	{
		return false;
	}
	StartFloorPair(EFloorPair::ShortWhip, F);
	return true;
}

void ANMWrestler::StartFloorPair(EFloorPair Kind, const FNMFace& Face)
{
	ANMWrestler* V = Opponent;
	if (!V)
	{
		return;
	}
	for (ANMWrestler* W : { this, V })
	{
		W->WalkDir = -1;
		W->RunVel = FVector2D::ZeroVector;
		W->SetState(ENMState::FloorPair, ENMSet::Pair);
		W->FloorPair = Kind;
		W->FloorPairStep = LegacyLoop() ? 1 : 0;
		W->bFloorPairAttacker = W == this;
		W->bShortWhipReversed = false;
	}
	V->ReleaseHeld(0);
	PendingFloorFace = Face;
	if (LegacyLoop())
	{
		SetupFloorPair(Kind, Face);
	}
	// both step 0s run next update: StepFloorPair (the pair leader) places both
}

void ANMWrestler::SetupFloorPair(EFloorPair Kind, const FNMFace& Face)
{
	ANMWrestler* V = Opponent;
	if (!V)
	{
		return;
	}
	FloorPairStep = 1;
	V->FloorPairStep = 1;
	if (!LegacyLoop() && V->RunsAfter(this))
	{
		V->StateSetUpdate = CurrentUpdate;
	}
	switch (Kind)
	{
	case EFloorPair::PullOut:
	case EFloorPair::Trip:
	{
		// the front pull / ankle trip. The victim's line is on the attacker's side: by a corner his own would be the other rope
		const bool bBehind = Kind == EFloorPair::Trip;
		auto SlideTo = [](ANMWrestler* W, const FVector2D& T, float Yaw)
		{
			const FVector2D P = W->PelvisWorld();
			W->PrevGround += P - W->Ground;
			W->Ground = P;
			W->ClimbSlideLeft = 6;
			W->ClimbVel = (T - P) / 6.f;
			W->ClimbTurn = FMath::FindDeltaAngleDegrees(W->Facing, Yaw) / 6.f;
		};
		const FVector2D VP = V->PelvisWorld();
		if (V->Location == ENMLocation::Table)
		{
			// func_801336D4: he stays where he reached from, facing the man above, who comes to 125 in front of him
			const FVector2D P = PelvisWorld();
			const float Yaw = VecYaw(VP - P);
			SlideTo(this, P, Yaw);
			SlideTo(V, P + YawVec(Yaw) * 125.f, bBehind ? Yaw : FRotator::NormalizeAxis(Yaw + 180.f));
			V->FloorPairAxis = 0;
			PlayAnim(NMAnim(bBehind ? 0x3312 : 0x3310), false, 3);
			V->PlayAnim(V->NMAnim(bBehind ? 0x3313 : 0x3311), false, 3);
			LastAction = bBehind ? TEXT("ankle trip on the table") : TEXT("pulled off the table");
			break;
		}
		const int32 AS = ANMRopes::SideFacing(Ground);
		const FVector2D NA = ANMRopes::Outward(AS), NV = NA;
		// from this ring's own planes, so a bigger ring doesn't slide the victim into the ring before the trip
		const float AttackerLine = NM::Ring().SkirtPlane + 65.f, VictimLine = NM::Ring().RopePlane - 40.f;
		SlideTo(this, VP + NA * (AttackerLine - FVector2D::DotProduct(VP, NA)), VecYaw(-NA));
		SlideTo(V, VP + NV * (VictimLine - FVector2D::DotProduct(VP, NV)), VecYaw(bBehind ? -NV : NV));
		V->FloorPairAxis = bBehind ? 0 : ((AS & 1) ? 0xC00 : 0x300);
		PlayAnim(NMAnim(bBehind ? 0x3272 : 0x3270), false, 3);
		V->PlayAnim(V->NMAnim(bBehind ? 0x3273 : 0x3271), false, 3);
		LastAction = bBehind ? TEXT("ankle trip under the rope") : TEXT("pulled out under the rope");
		break;
	}
	case EFloorPair::ApronFromFloor:
	{
		const int32 VS = ANMRopes::SideFacing(V->Ground);
		const float In = VecYaw(-ANMRopes::Outward(VS));
		const FVector2D P = PelvisWorld();
		PrevGround += P - Ground;
		Ground = P;
		ClimbSlideLeft = 6;
		ClimbVel = (V->PelvisWorld() - YawVec(In) * 77.f - P) / 6.f;
		ClimbTurn = FMath::FindDeltaAngleDegrees(Facing, In) / 6.f;
		V->ClimbSlideLeft = 6;
		V->ClimbVel = FVector2D::ZeroVector;
		V->ClimbTurn = FMath::FindDeltaAngleDegrees(V->Facing, In) / 6.f;
		V->FloorPairRow = FloorPairRow;
		UE_LOG(LogTemp, Log, TEXT("NMAPRONPAIR attacker pelvis (%.0f,%.0f) -> (%.0f,%.0f), victim pelvis (%.0f,%.0f), into-ring yaw %.0f"), P.X, P.Y,
			(P + ClimbVel * 6.f).X, (P + ClimbVel * 6.f).Y, V->PelvisWorld().X, V->PelvisWorld().Y, In);
		PlayAnim(FloorPairRow.AttackerMontage.Get(), false, 3);
		V->PlayAnim(FloorPairRow.ReceiverMontage.Get(), false, 2);
		LastAction = FString::Printf(TEXT("from the floor at the apron: %s"), *FloorPairRow.MoveName);
		break;
	}
	case EFloorPair::TossIn:
	case EFloorPair::TossOver:
	{
		FloorPairDist = FVector2D::Distance(Ground, V->Ground);
		StartPlaneSlide(Face, 15, 0.f, 40.f);
		const int32 Crossed = ANMRopes::SideFacing(Kind == EFloorPair::TossIn ? Face.N : -Face.N);
		SetTossFaceOverride(Crossed);
		V->FaceOverride = FaceOverride;
		const int32 Anim = Kind == EFloorPair::TossOver ? 0x2EDB : 0x2EDD;
		PlayAnim(NMAnim(Anim), false, 2);
		V->Location = Kind == EFloorPair::TossOver ? ENMLocation::Floor : ENMLocation::Ring;
		V->PlayAnim(V->NMAnim(Anim + 1), false, 2);
		LastAction = Kind == EFloorPair::TossOver ? TEXT("over the top rope") : TEXT("thrown into the ring");
		break;
	}
	case EFloorPair::TossOntoTable:
	case EFloorPair::TossOffTable:
	{
		const bool bOnto = Kind == EFloorPair::TossOntoTable;
		ANMAnnounceTable* T = bOnto ? Cast<ANMAnnounceTable>(Face.Owner) : TableUnderMe();
		FloorPairDist = FVector2D::Distance(Ground, V->Ground);
		StartPlaneSlide(Face, 15, 0.f, 40.f);
		if (T)
		{
			T->BuildClimbOverride(Face.N, FaceOverride);
		}
		V->FaceOverride = FaceOverride;
		const int32 Anim = bOnto ? 0x32EE : 0x32EC;
		PlayAnim(NMAnim(Anim), false, 2);
		if (bOnto)
		{
			V->CurTable = T;
		}
		V->Location = bOnto ? ENMLocation::Table : ENMLocation::Floor;
		V->PlayAnim(V->NMAnim(Anim + 1), false, 2);
		LastAction = bOnto ? TEXT("thrown onto the announce table") : TEXT("tossed off the announce table");
		break;
	}
	case EFloorPair::ShortWhip:
	{
		FloorPairDist = FVector2D::Distance(Ground, V->Ground);
		if (V->bCornerShortWhip)
		{
			const FVector2D* Posts = NM::Ring().Posts;
			const FVector2D Post = Posts[ShortWhipCorner];
			const float IntoRing = VecYaw(-Post);
			const FVector2D P = PelvisWorld();
			PrevGround += P - Ground;
			Ground = P;
			ClimbSlideLeft = 15;
			ClimbVel = (Post + YawVec(IntoRing) * 56.57f - P) / 15.f;
			ClimbTurn = FMath::FindDeltaAngleDegrees(Facing, IntoRing) / 15.f;
			V->bHasLastFace = false;
		}
		else
		{
			StartPlaneSlide(Face, 15, 0.f, 40.f);
			V->LastFace = Face;
			V->bHasLastFace = true;
		}
		PlayAnim(NMAnim(V->bCageRam ? 0x3217 : 0x2EDF), false, 2);
		V->PlayAnim(V->NMAnim(V->bCageRam ? 0x3218 : 0x2EE0), false, 2);
		LastAction = V->bCageRam ? TEXT("rams his head into the cage") : TEXT("short whip into the wall");
		break;
	}
	default:
		break;
	}
	V->LastAction = LastAction;
}

void ANMWrestler::StepFloorPair()
{
	if (FloorPairStep == 0)
	{
		if (bFloorPairAttacker)
		{
			SetupFloorPair(FloorPair, PendingFloorFace);
		}
		return;
	}
	ANMWrestler* O = Opponent;
	const bool bPull = FloorPair == EFloorPair::PullOut || FloorPair == EFloorPair::Trip;
	const bool bApronPair = FloorPair == EFloorPair::ApronFromFloor;
	if (ClimbSlideLeft > 0)
	{
		Ground += ClimbVel;
		Vel288 = ClimbVel;
		Facing = FRotator::NormalizeAxis(Facing + ClimbTurn);
		--ClimbSlideLeft;
		if (bFloorPairAttacker && !bPull && !bApronPair && O && O->State == ENMState::FloorPair)
		{
			O->Facing = FRotator::NormalizeAxis(Facing + 180.f);
			O->Ground = Ground + YawVec(Facing) * FloorPairDist;
		}
	}
	else
	{
		FloorPairStep = 2;
		if (bApronPair)
		{
		}
		else if (bFloorPairAttacker)
		{
			WorldCollide(FloorPair == EFloorPair::TossOntoTable || FloorPair == EFloorPair::TossOffTable ? 12.f : 4.f,
				MaskWhole, 0, O && O->State == ENMState::FloorPair ? O : nullptr, !bPull);
		}
		else if (!bCornerShortWhip)
		{
			WorldCollide(FloorPair == EFloorPair::TossOntoTable || FloorPair == EFloorPair::TossOffTable ? 12.f : 4.f,
				MaskWhole, bPull ? FloorPairAxis : 0, nullptr, false);
		}
	}
	if (!bFloorPairAttacker && FloorPair == EFloorPair::ShortWhip && !bShortWhipReversed && bReversalArmed && O && O->State == ENMState::FloorPair
		&& Notes.Events.ContainsByPredicate([](const TPair<ENMEvent, int32>& E) { return E.Key == ENMEvent::ReversalPoint; })
		&& NMAnim(bCageRam ? 0x321A : 0x2EE1) && O->NMAnim(bCageRam ? 0x3219 : 0x2EE2))
	{
		// the short whip reversed: the roles swap and nobody is placed
		bReversalArmed = false;
		ChangeSpirit(7.f, true);
		O->ChangeSpirit(-3.f, true);
		bFloorPairAttacker = true;
		O->bFloorPairAttacker = false;
		bStrongGrapple = O->bStrongGrapple;
		O->bCornerShortWhip = bCornerShortWhip;
		O->bHasLastFace = bHasLastFace;
		O->LastFace = LastFace;
		bCornerShortWhip = false;
		O->bShortWhipReversed = true;
		ClimbSlideLeft = O->ClimbSlideLeft = 0;
		O->bCageRam = bCageRam;
		bCageRam = false;
		PlayAnim(NMAnim(O->bCageRam ? 0x321A : 0x2EE1), false, 3);
		O->PlayAnim(O->NMAnim(O->bCageRam ? 0x3219 : 0x2EE2), false, 3);
		LastAction = TEXT("short whip reversed!");
		O->LastAction = TEXT("short whip reversed");
		UE_LOG(LogTemp, Log, TEXT("NMSHORTWHIP %s reverses the short whip (A_2EE1 / A_2EE2)"), *Row.DisplayName);
		return;
	}
	if (!bFloorPairAttacker && FloorPair == EFloorPair::ShortWhip && !bShortWhipReversed && AnimFrame == 29 && (bHasLastFace || bCornerShortWhip))
	{
		if (bCornerShortWhip)
		{
			OnAnimEvent.Broadcast(this, ENMEvent::Sound, 7);
		}
		else
		{
			PlaySurfaceImpact(LastFace);
		}
	}
	if (!AnimAtLastFrame())
	{
		return;
	}
	const int32 P = CommitAnimEnd();
	const FNMMoveRow* KORec = nullptr;
	if (bFloorPairAttacker && O && (bApronPair || FloorPair == EFloorPair::ShortWhip))
	{
		NMTally::CountHit(this, O, 0);
	}
	if (bApronPair && bFloorPairAttacker && O)
	{
		O->ApplyHit(this, FloorPairRow);
	}
	if (!bFloorPairAttacker)
	{
		const bool bStrong = O && O->bStrongGrapple;
		int32 Rec = 0;
		switch (FloorPair)
		{
		case EFloorPair::PullOut:   Rec = 21; break;
		case EFloorPair::Trip:      Rec = 22; break;
		case EFloorPair::TossIn:    Rec = bStrong ? 8 : 91; break;
		case EFloorPair::TossOver:  Rec = bStrong ? 7 : 90; break;
		case EFloorPair::TossOntoTable: Rec = bStrong ? 8 : 91; break;
		case EFloorPair::TossOffTable:  Rec = bStrong ? 7 : 90; break;
		case EFloorPair::ShortWhip:
			Rec = bCageRam ? (bShortWhipReversed ? 0x32 : 0x31) : bStrong ? 9 : 93;
			break;
		default: break;
		}
		if (Props && O)
		{
			if (const FNMMoveRow* R = Props->GenericRecord(Rec))
			{
				ApplyHit(O, *R);
				KORec = R;
			}
		}
		int32 Code = 0;
		if (NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code) && Code >= 1 && Code <= 3)
		{
			Location = Code == 2 ? ENMLocation::Floor : Code == 3 ? ENMLocation::Apron : ENMLocation::Ring;
		}
		PendingHeight = Location;
		bHeightPending = true;
	}
	FaceOverride.Reset();
	FloorPair = EFloorPair::None;
	bCornerShortWhip = false;
	bShortWhipReversed = false;
	bCageRam = false;
	if (KORec && O && TryKnockOut(O, *KORec, 2, P >= 0 ? P : 1))
	{
		return;
	}
	ApplyPosture(P >= 0 ? P : 1, !bFloorPairAttacker);
}

int32 ANMWrestler::SurfaceSfx(const FNMFace& Face)
{
	// func_800EE4D4
	if (const ANMWall* Wall = Cast<ANMWall>(Face.Owner); Wall && Wall->SoundKind >= 0)
	{
		return FloorT().KindSfx[FMath::Clamp(Wall->SoundKind, 0, 3)];
	}
	if (const ANMRaisedArea* Raised = Cast<ANMRaisedArea>(Face.Owner); Raised && !Raised->bBoxSound)
	{
		return (Face.Flags & 0x2000) ? 6 : 8;
	}
	if (Cast<ANMLockerChair>(Face.Owner))
	{
		return (Face.Flags & 0x2000) ? 6 : 8;
	}
	if (Cast<ANMRingSteps>(Face.Owner)) return 40;
	if (Cast<ANMRingSkirt>(Face.Owner) || Cast<ANMAnnounceTable>(Face.Owner)) return 7;
	if (Cast<ANMBarricade>(Face.Owner)) return 6;
	return (Face.Flags & 0x2000) ? 6 : 8;
}

void ANMWrestler::PlaySurfaceImpact(const FNMFace& Face)
{
	const ANMStaticProp* Prop = Cast<ANMStaticProp>(Face.Owner);
	const FNMImpactSound* S = (Prop && Prop->Surface) ? Prop->Surface->ImpactNow() : nullptr;
	if (S && S->Sound)
	{
		const float Pitch = FMath::FRandRange(FMath::Min(S->PitchMin, S->PitchMax), FMath::Max(S->PitchMin, S->PitchMax));
		UGameplayStatics::PlaySound2D(this, S->Sound, UNMCrowd::DistanceVolume(GetWorld(), PelvisWorld()), Pitch > 0.f ? Pitch : 1.f);
		UE_LOG(LogTemp, Log, TEXT("NMSURFACE %s: %s (style %d)"), *Prop->Surface->GetName(), *S->Sound->GetName(), int32(UNMPhysicalMaterial::GetActiveStyle()));
		return;
	}
	OnAnimEvent.Broadcast(this, ENMEvent::Sound, S ? S->NMSfx : SurfaceSfx(Face));
}

void ANMWrestler::StartWallCrash(const FNMFace& Face)
{
	// func_80110D7C
	const FVector2D P = PelvisWorld();
	const FVector2D Post(FMath::Sign(P.X) * NM::Ring().SkirtPlane, FMath::Sign(P.Y) * NM::Ring().SkirtPlane);
	// a ring whose posts stand on the floor outside its corners (Def Jam's): the post is the walls round it
	const float PostW = NM::Ring().FloorPost;
	const bool bPost = Cast<ANMRingSkirt>(Face.Owner)
		&& (PostW > 0.f ? (Face.Flags & NMFace::Post) != 0 && FVector2D::Distance(P, Post + Post.GetSignVector() * (0.5f * PostW)) < 60.f
			: FVector2D::Distance(P, Post) < 55.f);
	if (ANMFFNYEntity* Entity = Cast<ANMFFNYEntity>(Face.Owner))
	{
		FNMFace Wall;
		if (UNMFFNYHotspotComponent* H = Entity->StickyHotspotAt(P, Face.N, Wall))
		{
			StartWallStick(Wall, H->bLineUpOnCentre);
			StuckEntity = Entity;
			StuckHotspot = H;
			UE_LOG(LogTemp, Log, TEXT("NMFFNY %s: the wall is %s of %s (moves 0x%X)"), *Row.DisplayName, *H->GetName(), *Entity->GetName(), H->StickyMask());
			return;
		}
	}
	if (FFNYEnvironment())
	{
		if (bPost && WallMoveMask(true) != 0)
		{
			FNMFace PostFace = PostWallFace(P, &Face);
			PostFace.Owner = Face.Owner;
			StartWallStick(PostFace, true);
			return;
		}
		if (!bPost && (Face.Flags & NMFace::Crowd) && !Cast<ANMRingSteps>(Face.Owner))
		{
			StartWallStick(Face);
			return;
		}
	}
	bWhipped = false;
	RunVel = FVector2D::ZeroVector;
	WalkDir = -1;
	SetState(ENMState::WallCrash);
	RerunHandler();
	LastFace = Face;
	if (bPost)
	{
		CrashStep = 10;
		PlayAnim(NMAnim(0x3151), false, 3);
		LastAction = TEXT("into the ring post");
		return;
	}
	CrashStep = 1;
	CrashTurnLeft = 6;
	CrashTurn = FMath::FindDeltaAngleDegrees(Facing, VecYaw(Face.N)) / 6.f;
	bCrashTried = bCrashEscape = false;
	PlayAnim(NMAnim(0x2EE5), false, 3);
	LastAction = TEXT("whipped into the wall");
}

// Def Jam: Fight for NY's wall stick

namespace
{
	constexpr float FFNYUnit = 8.25f;                    // cm per Fight for NY unit
	constexpr float StuckMark = 2.f * FFNYUnit;
	constexpr float WallMoveGap = 8.5f * FFNYUnit;
	constexpr int32 StuckSlideUpdates = 9;
	constexpr float StuckMin = 36.f, StuckRange = 84.f;
	constexpr float StuckMashTick = 1.5f * 1.15f;
	constexpr int32 StuckHitFrame = 4;
	const FName StuckHit(TEXT("A_B100")), StuckLoop(TEXT("A_B101")), StuckRecover(TEXT("A_B102")), StuckStruck(TEXT("A_B103")),
		StuckKnockedOff(TEXT("A_B104"));
}

bool ANMWrestler::FFNYEnvironment() const
{
	static const bool bForce = FParse::Param(FCommandLine::Get(), TEXT("NMFFNYEnv"));
	const UNMArenaData* Arena = ANMWorldSettings::ArenaOf(this);
	return bForce || (Arena && Arena->bDefJamEnvironmentalMoves);
}

float ANMWrestler::WallStunRatio() const
{
	// No Mercy has no stun meter: the health he has lost and not yet won back stands in for it
	const float Full = FMath::Max(1.f, GetFullHealth());
	return FMath::Clamp((MaxHealth - Condition) / (0.5f * Full), 0.f, 1.f);
}

const FNMFace* ANMWrestler::NearestStickyWall(const FVector2D& From, float& OutDist) const
{
	const FNMFace* Best = nullptr;
	OutDist = TNumericLimits<float>::Max();
	if (!Props)
	{
		return nullptr;
	}
	for (const FNMFace& F : Props->GetFloorFaces())
	{
		const float D = FMath::Abs(FVector2D::DotProduct(From - F.A, F.N));
		const FVector2D AB = F.B - F.A;
		const float Along = FVector2D::DotProduct(From - F.A, AB) / FMath::Max(1.f, float(AB.SizeSquared()));
		if ((F.Flags & NMFace::Crowd) && !Cast<ANMRingSteps>(F.Owner) && Along >= 0.f && Along <= 1.f && D < OutDist)
		{
			OutDist = D;
			Best = &F;
		}
	}
	return Best;
}

bool ANMWrestler::WallShoveYaw(float& OutYaw) const
{
	// the throw range table's last entry (9.2) is the game's own slip, kept
	const ANMWrestler* V = Opponent;
	if (!V || Location != ENMLocation::Floor || V->Location != Location || !FFNYEnvironment())
	{
		return false;
	}
	float ToVictim = 0.f;
	const FNMFace* F = NearestStickyWall(V->Ground, ToVictim);
	if (!F)
	{
		return false;
	}
	const float Health = V->Condition / FMath::Max(1.f, V->GetFullHealth());
	const int32 Entry = (bStrongGrapple ? 1 : 0) + (Health < 0.3f ? 2 : (Health < 0.5f ? 1 : 0));
	if (FMath::Abs(FVector2D::DotProduct(Ground - F->A, F->N)) > FloorT().Range[Entry] * FFNYUnit)
	{
		return false;
	}
	OutYaw = VecYaw(-F->N);
	return true;
}

int32 ANMWrestler::WallMoveMask(bool bPost) const
{
	const UNMArenaData* Arena = ANMWorldSettings::ArenaOf(this);
	if (Arena && Arena->bDefJamEnvironmentalMoves)
	{
		return bPost ? Arena->DefJamPostMoves : Arena->DefJamBarricadeMoves;
	}
	return bPost ? NMArena::PostWallMoves : NMArena::BarricadeWallMoves;
}

FNMFace ANMWrestler::PostWallFace(const FVector2D& From, const FNMFace* Met) const
{
	// a floor-standing post's wall is the outer face he came in on, so he leans flat on it
	FNMFace F;
	const FVector2D Sg(FMath::Sign(From.X), FMath::Sign(From.Y));
	const float S = NM::Ring().SkirtPlane, W = NM::Ring().FloorPost;
	if (W > 0.f)
	{
		const bool bXSide = (Met && (Met->Flags & NMFace::Post)) ? FMath::Abs(Met->N.X) > FMath::Abs(Met->N.Y) : FMath::Abs(From.X) >= FMath::Abs(From.Y);
		F.A = F.B = bXSide ? FVector2D(Sg.X * (S + W), Sg.Y * (S + 0.5f * W)) : FVector2D(Sg.X * (S + 0.5f * W), Sg.Y * (S + W));
		F.N = bXSide ? FVector2D(Sg.X, 0.f) : FVector2D(0.f, Sg.Y);
	}
	else
	{
		F.A = F.B = Sg * S;
		F.N = Sg.GetSafeNormal();
	}
	F.Flags = NMFace::Post;
	return F;
}

void ANMWrestler::StartWallStick(const FNMFace& Face, bool bPost)
{
	ANMWrestler* O = Opponent;
	bWhipped = false;
	RunVel = FVector2D::ZeroVector;
	WalkDir = -1;
	SetState(ENMState::WallCrash);
	RerunHandler();
	LastFace = Face;
	StuckEntity = nullptr;
	StuckHotspot = nullptr;
	ReleaseHeld(0);
	if (Props && O)
	{
		if (const FNMMoveRow* R = Props->GenericRecord(15))
		{
			ApplyHit(O, *R);
		}
	}
	CrashStep = WallStuckHitStep;
	StuckHits = 0;
	StuckTimer = 0.f;
	bCrashTried = false;
	bStuckOnPost = bPost;
	PlayAnim(ResolveAnim(StuckHit), false, 3);
	// always his back to the wall: there is no face-first stuck clip
	const FVector2D OnPlane = bPost ? Face.A : Ground - Face.N * FVector2D::DotProduct(Ground - Face.A, Face.N);
	StuckSlideLeft = StuckSlideUpdates;
	StuckSlideStep = (OnPlane + Face.N * StuckMark - Ground) / float(StuckSlideUpdates);
	StuckTurnStep = FMath::FindDeltaAngleDegrees(Facing, VecYaw(Face.N)) / float(StuckSlideUpdates);
	LastAction = TEXT("stuck on the wall");
	UE_LOG(LogTemp, Log, TEXT("NMFFNY %s: thrown into the %s at (%.0f, %.0f), normal (%.2f, %.2f): sticks, %.0f from his mark, turning %.0f"), *Row.DisplayName,
		bPost ? TEXT("ring post") : TEXT("wall"), Ground.X, Ground.Y, Face.N.X, Face.N.Y, (StuckSlideStep * float(StuckSlideUpdates)).Size(), StuckTurnStep * float(StuckSlideUpdates));
}

void ANMWrestler::StepWallStick(const FNMPadFrame& Pad)
{
	if (StuckSlideLeft > 0)
	{
		Ground += StuckSlideStep;
		Facing = FRotator::NormalizeAxis(Facing + StuckTurnStep);
		--StuckSlideLeft;
	}
	if (Opponent)
	{
		Opponent->WarmWallMoves();   // measured before his grab can come
	}
	switch (CrashStep)
	{
	case WallStuckHitStep:
		if (AnimFrame >= StuckHitFrame && !bCrashTried)
		{
			bCrashTried = true;
			PlaySurfaceImpact(LastFace);
		}
		if (!AnimAtLastFrame())
		{
			return;
		}
		PlayAnim(ResolveAnim(StuckLoop), true, 2);
		StuckTimer = StuckMin + StuckRange * WallStunRatio();
		CrashStep = WallStuckLoop;
		UE_LOG(LogTemp, Log, TEXT("NMFFNY %s: stuck for %.0f frames of 1/60 s (stun %.2f)"), *Row.DisplayName, StuckTimer, WallStunRatio());
		return;
	case WallStuckStruck:
		if (AnimAtLastFrame())
		{
			PlayAnim(ResolveAnim(StuckLoop), true, 2);
			CrashStep = WallStuckLoop;
		}
		[[fallthrough]];
	case WallStuckLoop:
	{
		// an update is two of the game's ticks
		StuckTimer -= Pad.Pressed != 0 ? 1.f + StuckMashTick : 2.f;
		if (StuckTimer > 0.f)
		{
			return;
		}
		// He always pushes off the wall and stands: the game's dive-roll escape read as a reversal out of nowhere
		PlayAnim(ResolveAnim(StuckRecover), false, 2);
		CrashStep = WallStuckRecover;
		StuckSlideLeft = 0;
		UE_LOG(LogTemp, Log, TEXT("NMFFNY %s: off the wall (G406)"), *Row.DisplayName);
		return;
	}
	case WallStuckRecover:
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			ApplyPosture(P >= 0 ? P : 1, false);
		}
		return;
	case WallStuckKnockedOff:
		if (AnimAtLastFrame())
		{
			const int32 P = CommitAnimEnd();
			ApplyPosture(P >= 0 ? P : 21, true);
		}
		return;
	default:
		return;
	}
}

void ANMWrestler::WallStuckHit(ANMWrestler* Attacker, const FNMMoveRow& Strike)
{
	ApplyHit(Attacker, Strike);
	++StuckHits;
	const bool bStanding = Strike.Grapple == ENMGrapple::StrikeWeak || Strike.Grapple == ENMGrapple::StrikeStrong;
	const bool bOff = !bStanding || FMath::FRand() < 0.075f * float(StuckHits);
	StuckSlideLeft = 0;
	bHitFromBehind = false;
	if (bOff)
	{
		PlayAnim(ResolveAnim(StuckKnockedOff), false, 3);
		CrashStep = WallStuckKnockedOff;
	}
	else
	{
		PlayAnim(ResolveAnim(StuckStruck), false, 2);
		CrashStep = WallStuckStruck;
	}
	LastAction = bOff ? TEXT("knocked off the wall") : TEXT("struck on the wall");
	UE_LOG(LogTemp, Log, TEXT("NMFFNY %s: struck on the wall by %s (hit %d): %s"), *Row.DisplayName, *Strike.MoveName, StuckHits,
		bOff ? TEXT("knocked off, G505") : TEXT("jolted, G503"));
}

namespace
{
	int32 GFFNYForceMove = -1;   // dev (console NMFFNYMove): the wall move every draw gives, 0..11
}

// The room a wall move needs: the game's walls each have a list written for their room; here any barricade face is a wall, so the list
// is narrowed to the moves that fit where the victim stands.

namespace
{
	/**
	 * The floor a wall move covers, in the wall's frame: the low joints' hull (tested against other walls) and the pelvises' hull (tested
	 * against everything else on the floor).
	 */
	struct FWallMoveShape
	{
		TArray<FVector2D> Hull, Body;
		float MinAlong = 0.f, MaxAlong = 0.f, MaxOut = 0.f;
	};
	TMap<TPair<FName, FName>, FWallMoveShape> GWallMoveShapes;

	constexpr float WallShapeLow = 105.f;     // an arm over a rail is no fault
	constexpr float WallShapeMargin = 12.f;
	constexpr float WallShapeNear = 8.f;      // the clips go through the wall's own plane by design
	constexpr int32 WallShapeStep = 3;
	constexpr float WallMoveEasyShift = 40.f;
	constexpr float WallMoveMaxShift = 320.f;
	constexpr float WallMoveShiftStep = 8.f;

	/** Andrew's monotone chain: P becomes its convex hull, counter-clockwise. */
	void ConvexHull(TArray<FVector2D>& P)
	{
		const int32 Num = P.Num();
		if (Num < 3)
		{
			return;
		}
		P.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });
		TArray<FVector2D> H;
		H.SetNumUninitialized(2 * Num);
		int32 K = 0;
		for (int32 I = 0; I < Num; ++I)
		{
			while (K >= 2 && Cross2(H[K - 1] - H[K - 2], P[I] - H[K - 1]) <= 0.f) { --K; }
			H[K++] = P[I];
		}
		for (int32 I = Num - 2, Lower = K + 1; I >= 0; --I)
		{
			while (K >= Lower && Cross2(H[K - 1] - H[K - 2], P[I] - H[K - 1]) <= 0.f) { --K; }
			H[K++] = P[I];
		}
		H.SetNum(FMath::Max(0, K - 1));
		P = MoveTemp(H);
	}

	bool InsideHull(const TArray<FVector2D>& H, const FVector2D& P)
	{
		for (int32 I = 0, Num = H.Num(); I < Num; ++I)
		{
			if (Cross2(H[(I + 1) % Num] - H[I], P - H[I]) < 0.f)
			{
				return false;
			}
		}
		return H.Num() >= 3;
	}

	bool WallCutsHull(const TArray<FVector2D>& H, float Shift, FVector2D A, FVector2D B)
	{
		A.X -= Shift;
		B.X -= Shift;
		if (InsideHull(H, A) || InsideHull(H, B))
		{
			return true;
		}
		for (int32 I = 0, Num = H.Num(); I < Num; ++I)
		{
			const FVector2D& P = H[I];
			const FVector2D& Q = H[(I + 1) % Num];
			const float D1 = Cross2(B - A, P - A), D2 = Cross2(B - A, Q - A), D3 = Cross2(Q - P, A - P), D4 = Cross2(Q - P, B - P);
			if ((D1 > 0.f) != (D2 > 0.f) && (D3 > 0.f) != (D4 > 0.f))
			{
				return true;
			}
		}
		return false;
	}
}

void ANMWrestler::WallMoveCloud(const UAnimMontage* Seq, bool bAttacker, bool bPelvisOnly, TArray<FVector2D>& Out) const
{
	if (!Seq)
	{
		return;
	}
	const FVector2D F = YawVec(Facing), Perp(-F.Y, F.X);
	const int32 Last = AnimLengthFrames(Seq) - 1;
	TArray<FVector2D> Joints;
	TArray<float> Heights;
	for (int32 Frame = 0; ; Frame = FMath::Min(Frame + (bPelvisOnly ? 1 : WallShapeStep), Last))
	{
		JointsAtFrame(Seq, Frame, Joints, true, &Heights);
		for (int32 K = 1; K <= (bPelvisOnly ? 1 : 19) && K < Joints.Num(); ++K)
		{
			if (bPelvisOnly || Heights[K] < WallShapeLow)
			{
				const FVector2D D = Joints[K] - Ground;
				const float Forward = float(FVector2D::DotProduct(D, F)), Side = -float(FVector2D::DotProduct(D, Perp));
				Out.Add(bAttacker ? FVector2D(Side, StuckMark + WallMoveGap - Forward) : FVector2D(-Side, StuckMark + Forward));
			}
		}
		if (Frame >= Last)
		{
			break;
		}
	}
}

bool ANMWrestler::MeasureWallMove(const FNMMoveRow& Move) const
{
	if (!Move.AttackerMontage || !Move.ReceiverMontage)
	{
		return false;
	}
	const TPair<FName, FName> Key(Move.AttackerMontage->GetFName(), Move.ReceiverMontage->GetFName());
	if (GWallMoveShapes.Contains(Key))
	{
		return false;
	}
	const double Start = FPlatformTime::Seconds();
	FWallMoveShape Shape;
	TArray<FVector2D> Cloud;
	WallMoveCloud(Move.AttackerMontage, true, false, Cloud);
	WallMoveCloud(Move.ReceiverMontage, false, false, Cloud);
	Shape.Hull.Reserve(Cloud.Num() * 4);
	for (const FVector2D& P : Cloud)
	{
		const float Y = FMath::Max(float(P.Y), WallShapeNear);
		const float Lo = FMath::Max(Y - WallShapeMargin, WallShapeNear), Hi = Y + WallShapeMargin;
		Shape.Hull.Add(FVector2D(P.X - WallShapeMargin, Lo));
		Shape.Hull.Add(FVector2D(P.X + WallShapeMargin, Lo));
		Shape.Hull.Add(FVector2D(P.X - WallShapeMargin, Hi));
		Shape.Hull.Add(FVector2D(P.X + WallShapeMargin, Hi));
	}
	WallMoveCloud(Move.AttackerMontage, true, true, Shape.Body);
	WallMoveCloud(Move.ReceiverMontage, false, true, Shape.Body);
	float BodyOut = 0.f;
	for (FVector2D& P : Shape.Body)
	{
		P.Y = FMath::Max(float(P.Y), WallShapeNear);
		BodyOut = FMath::Max(BodyOut, float(P.Y));
		Shape.Hull.Add(P);
	}
	ConvexHull(Shape.Hull);
	ConvexHull(Shape.Body);
	for (const FVector2D& P : Shape.Hull)
	{
		Shape.MinAlong = FMath::Min(Shape.MinAlong, float(P.X));
		Shape.MaxAlong = FMath::Max(Shape.MaxAlong, float(P.X));
		Shape.MaxOut = FMath::Max(Shape.MaxOut, float(P.Y));
	}
	UE_LOG(LogTemp, Log, TEXT("NMFFNY room: %s (slot 0x%03X) covers %.0f..%+.0f along the wall and %.0f out from it; the pelvises go %.0f out (hulls of %d and %d, %.1f ms)"), *Move.MoveName,
		Move.Slot, Shape.MinAlong, Shape.MaxAlong, Shape.MaxOut, BodyOut, Shape.Hull.Num(), Shape.Body.Num(), (FPlatformTime::Seconds() - Start) * 1000.0);
	GWallMoveShapes.Add(Key, MoveTemp(Shape));
	return true;
}

void ANMWrestler::WarmWallMoves() const
{
	for (int32 I = 0; I < WallMoveCount; ++I)
	{
		const FNMMoveRow* M = FindMoveBySlot(WallMoveSlot + I);
		if (M && MeasureWallMove(*M))
		{
			return;
		}
	}
}

bool ANMWrestler::WallMoveFits(const FNMMoveRow& Move, const FNMFace& Face, const FVector2D& OnPlane, bool bPost, float MaxShift, float& OutShift) const
{
	OutShift = 0.f;
	if (!Props || !Move.AttackerMontage || !Move.ReceiverMontage)
	{
		return true;
	}
	MeasureWallMove(Move);
	const FWallMoveShape* Shape = GWallMoveShapes.Find(TPair<FName, FName>(Move.AttackerMontage->GetFName(), Move.ReceiverMontage->GetFName()));
	if (!Shape || Shape->Hull.Num() < 3 || Shape->Body.Num() < 3)
	{
		return true;
	}
	const FVector2D N = Face.N, T(-N.Y, N.X);
	const bool bEntity = Cast<ANMFFNYEntity>(Face.Owner) != nullptr;
	struct FWall { FVector2D A, B; bool bRail; };
	TArray<FWall, TInlineAllocator<16>> Walls;
	for (const FNMFace& G : Props->GetFloorFaces())
	{
		const FVector2D A(FVector2D::DotProduct(G.A - OnPlane, T), FVector2D::DotProduct(G.A - OnPlane, N));
		const FVector2D B(FVector2D::DotProduct(G.B - OnPlane, T), FVector2D::DotProduct(G.B - OnPlane, N));
		if ((bPost && (G.Flags & NMFace::Post)) || (bEntity && G.Owner == Face.Owner) || FMath::Max(A.Y, B.Y) < WallShapeNear || FMath::Min(A.Y, B.Y) > Shape->MaxOut
			|| FMath::Max(A.X, B.X) < Shape->MinAlong - MaxShift || FMath::Min(A.X, B.X) > Shape->MaxAlong + MaxShift)
		{
			continue;
		}
		Walls.Add({ A, B, (G.Flags & NMFace::Crowd) && !Cast<ANMRingSteps>(G.Owner) });
	}
	float Lo = -TNumericLimits<float>::Max(), Hi = TNumericLimits<float>::Max();
	if (!bPost && !bEntity)
	{
		const float A = float(FVector2D::DotProduct(Face.A - OnPlane, T)), B = float(FVector2D::DotProduct(Face.B - OnPlane, T));
		Lo = FMath::Min(A, B) - WallShapeMargin;
		Hi = FMath::Max(A, B) + WallShapeMargin;
	}
	auto Fits = [&](float Shift)
	{
		if (Shape->MinAlong + Shift < Lo || Shape->MaxAlong + Shift > Hi)
		{
			return false;
		}
		for (const FWall& W : Walls)
		{
			if (WallCutsHull(W.bRail ? Shape->Hull : Shape->Body, Shift, W.A, W.B))
			{
				return false;
			}
		}
		return true;
	};
	for (float Shift = 0.f; Shift <= MaxShift + 0.01f; Shift += WallMoveShiftStep)
	{
		if (Fits(Shift))
		{
			OutShift = Shift;
			return true;
		}
		if (Shift > 0.f && Fits(-Shift))
		{
			OutShift = -Shift;
			return true;
		}
	}
	return false;
}

const FNMMoveRow* ANMWrestler::PickWallMove(bool bPost, const FNMFace& Face, const FVector2D& OnPlane, float& OutShift)
{
	// FUN_00308250, plus the port's room rule: a move that fits within a short step first, then the shortest step; any move only when none
	// fits on this wall
	OutShift = 0.f;
	const ANMWrestler* On = Opponent;
	const bool bEntity = On && On->StuckEntity.IsValid() && On->StuckHotspot.IsValid();
	const int32 Mask = GFFNYForceMove >= 0 ? (1 << GFFNYForceMove) : bEntity ? On->StuckHotspot->StickyMask() : WallMoveMask(bPost);
	struct FChoice { const FNMMoveRow* Move = nullptr; bool bFits = false; float Shift = 0.f; };
	TArray<FChoice, TInlineAllocator<WallMoveCount>> List;
	FString Rooms;
	for (int32 I = 0; I < WallMoveCount; ++I)
	{
		const FNMMoveRow* M = (Mask & (1 << I)) ? FindMoveBySlot(WallMoveSlot + I) : nullptr;
		if (M && M->AttackerMontage && M->ReceiverMontage)
		{
			FChoice C;
			C.Move = M;
			C.bFits = WallMoveFits(*M, Face, OnPlane, bPost, bPost ? 0.f : WallMoveMaxShift, C.Shift);
			List.Add(C);
			Rooms += C.bFits ? FString::Printf(TEXT(" %s %+.0f,"), *M->MoveName, C.Shift) : FString::Printf(TEXT(" %s no,"), *M->MoveName);
		}
	}
	if (List.Num() == 0)
	{
		return nullptr;
	}
	const bool bSeveral = List.Num() > 1;
	auto Draw = [&List](TFunctionRef<bool(const FChoice&)> Ok) -> const FChoice*
	{
		TArray<const FChoice*, TInlineAllocator<WallMoveCount>> Pool;
		for (const FChoice& C : List)
		{
			if (Ok(C))
			{
				Pool.Add(&C);
			}
		}
		return Pool.Num() ? Pool[FMath::RandRange(0, Pool.Num() - 1)] : nullptr;
	};
	auto Easy = [](const FChoice& C) { return C.bFits && FMath::Abs(C.Shift) <= WallMoveEasyShift; };
	auto NotLast = [this, bSeveral](const FChoice& C) { return !bSeveral || C.Move->Slot != LastWallSlot; };
	const TCHAR* How = TEXT("room for it");
	const FChoice* Pick = Draw([&](const FChoice& C) { return Easy(C) && NotLast(C); });
	if (!Pick)
	{
		Pick = Draw(Easy);
		How = TEXT("the only one with room: his last move again");
	}
	if (!Pick)
	{
		for (const FChoice& C : List)
		{
			if (C.bFits && (!Pick || FMath::Abs(C.Shift) < FMath::Abs(Pick->Shift)))
			{
				Pick = &C;
			}
		}
		How = TEXT("none within a short step: the nearest that fits");
	}
	if (!Pick)
	{
		Pick = Draw(NotLast);
		How = TEXT("NO ROOM for any on this wall: drawn as the game does, where he stands");
	}
	OutShift = Pick->bFits ? Pick->Shift : 0.f;
	UE_LOG(LogTemp, Log, TEXT("NMFFNY %s: room on the %s at (%.0f, %.0f), step along the wall per move:%s drew %s, %+.0f (%s)"), *Row.DisplayName,
		bPost ? TEXT("ring post") : TEXT("wall"), OnPlane.X, OnPlane.Y, *Rooms, *Pick->Move->MoveName, OutShift, How);
	return Pick->Move;
}

bool ANMWrestler::TryWallMove()
{
	ANMWrestler* V = Opponent;
	if (!V || !bStrongGrapple || !V->IsWallStuck() || V->Location != Location)
	{
		return false;
	}
	const bool bPost = V->bStuckOnPost;
	const FNMFace Face = V->LastFace;
	const FVector2D Stuck = bPost ? Face.A : V->Ground - Face.N * FVector2D::DotProduct(V->Ground - Face.A, Face.N);
	float Shift = 0.f;
	const FNMMoveRow* Wall = PickWallMove(bPost, Face, Stuck, Shift);
	if (!Wall)
	{
		UE_LOG(LogTemp, Warning, TEXT("NMFFNY %s: no wall move for the %s (mask 0x%X) in slots 0x%03X..: an ordinary lock-up"), *Row.DisplayName,
			bPost ? TEXT("ring post") : TEXT("barricade"), WallMoveMask(bPost), WallMoveSlot);
		return false;
	}
	LastWallSlot = Wall->Slot;
	// Both take their marks as their clips start, not now: moved now, the lunge clip carries the attacker inside the wall for an update.
	// -NMFFNYCut: the game's one-on-one cut instead of the cross-fade
	static const bool bCut = FParse::Param(FCommandLine::Get(), TEXT("NMFFNYCut"));
	const int32 Blend = bCut ? 0 : 2;
	const FVector2D OnPlane = Stuck + FVector2D(-Face.N.Y, Face.N.X) * Shift;
	const FVector2D VictimMark = OnPlane + Face.N * StuckMark;
	const FVector2D AttackerMark = VictimMark + Face.N * WallMoveGap;
	UE_LOG(LogTemp, Log, TEXT("NMFFNY %s: wall move %s (slot 0x%03X, %s) on %s: attacker (%.0f, %.0f) -> (%.0f, %.0f), victim (%.0f, %.0f) -> (%.0f, %.0f)"), *Row.DisplayName,
		*Wall->MoveName, Wall->Slot, bPost ? TEXT("ring post") : TEXT("barricade"), *V->Row.DisplayName, Ground.X, Ground.Y, AttackerMark.X, AttackerMark.Y,
		V->Ground.X, V->Ground.Y, VictimMark.X, VictimMark.Y);
	V->StuckSlideLeft = 0;
	LastFace = Face;
	bWallMove = V->bWallMove = true;
	V->bWallEntityUsed = false;
	V->bHotspotMove = false;
	const FNMMoveRow Move = *Wall;
	StartPairMove(V, Move, Blend, Blend, 0.f, false);
	bSeatOnStart = V->bSeatOnStart = true;
	SeatGround = AttackerMark;
	SeatFacing = VecYaw(-Face.N);
	V->SeatGround = VictimMark;
	V->SeatFacing = VecYaw(Face.N);
	return true;
}

namespace
{
	int32 GFFNYForceHotspot = -1;
	constexpr float HotspotReach = 14.f * FFNYUnit;
	constexpr float HotspotAttackerMark = 8.5f * FFNYUnit;
	constexpr float HotspotVictimMark = 17.f * FFNYUnit;
}

bool ANMWrestler::TryHotspotAttack(const FNMPadFrame& Pad, float CameraYawDeg)
{
	ANMWrestler* V = Opponent;
	if (!V || !Props || Location != ENMLocation::Floor || V->Location != Location)
	{
		return false;
	}
	const FVector2D In = StickToWorld(Pad.Stick, CameraYawDeg);
	const FVector2D Dir = In.Size() >= Config->StickThreshold ? In.GetSafeNormal() : -YawVec(Facing);
	FNMFace Wall;
	ANMFFNYEntity* Entity = nullptr;
	UNMFFNYHotspotComponent* H = Props->HotspotAlong(Ground, Dir, HotspotReach, Wall, Entity);
	if (!H || FVector2D::DotProduct(YawVec(Facing), Wall.N) <= -0.174f)
	{
		return false;
	}
	const int32 Mask = GFFNYForceHotspot >= 0 ? (1 << GFFNYForceHotspot) : H->HotspotMask();
	TArray<const FNMMoveRow*, TInlineAllocator<HotspotMoveCount>> List;
	for (int32 I = 0; I < HotspotMoveCount; ++I)
	{
		const FNMMoveRow* M = (Mask & (1 << I)) ? FindMoveBySlot(HotspotMoveSlot + I) : nullptr;
		if (M && M->AttackerMontage && M->ReceiverMontage)
		{
			List.Add(M);
		}
	}
	if (List.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("NMFFNY %s: no hotspot attack for %s of %s (mask 0x%X) in slots 0x%03X..: the whip"), *Row.DisplayName, *H->GetName(), *Entity->GetName(), Mask, HotspotMoveSlot);
		return false;
	}
	if (List.Num() > 1)
	{
		List.RemoveAll([this](const FNMMoveRow* M) { return M->Slot == LastHotspotSlot; });
	}
	const FNMMoveRow Move = *List[FMath::RandRange(0, List.Num() - 1)];
	LastHotspotSlot = Move.Slot;
	const FVector2D OnPlane = H->bLineUpHotspotOnCentre ? (Wall.A + Wall.B) * 0.5f : Ground - Wall.N * FVector2D::DotProduct(Ground - Wall.A, Wall.N);
	const FVector2D AttackerMark = OnPlane + Wall.N * HotspotAttackerMark, VictimMark = OnPlane + Wall.N * HotspotVictimMark;
	UE_LOG(LogTemp, Log, TEXT("NMFFNY %s: hotspot attack %s (slot 0x%03X) on %s against %s of %s (list 0x%X): attacker (%.0f, %.0f) -> (%.0f, %.0f), victim (%.0f, %.0f) -> (%.0f, %.0f)"),
		*Row.DisplayName, *Move.MoveName, Move.Slot, *V->Row.DisplayName, *H->GetName(), *Entity->GetName(), Mask, Ground.X, Ground.Y, AttackerMark.X, AttackerMark.Y,
		V->Ground.X, V->Ground.Y, VictimMark.X, VictimMark.Y);
	static const bool bCut = FParse::Param(FCommandLine::Get(), TEXT("NMFFNYCut"));
	const int32 Blend = bCut ? 0 : 2;
	LastFace = V->LastFace = Wall;
	bWallMove = V->bWallMove = true;
	V->bWallEntityUsed = false;
	V->bHotspotMove = true;
	V->StuckEntity = Entity;
	V->StuckHotspot = H;
	StartPairMove(V, Move, Blend, Blend, 0.f, false);
	bSeatOnStart = V->bSeatOnStart = true;
	SeatGround = AttackerMark;
	SeatFacing = VecYaw(Wall.N);
	V->SeatGround = VictimMark;
	V->SeatFacing = VecYaw(-Wall.N);
	return true;
}

bool ANMWrestler::DevWallStick(bool bPost)
{
	if (!Props || Location != ENMLocation::Floor)
	{
		return false;
	}
	if (bPost)
	{
		StartWallStick(PostWallFace(Ground), true);
		return true;
	}
	{
		FNMFace Wall;
		ANMFFNYEntity* Entity = nullptr;
		if (UNMFFNYHotspotComponent* H = Props->NearestEntityHotspot(Ground, 250.f, Wall, Entity))
		{
			StartWallStick(Wall, H->bLineUpOnCentre);
			StuckEntity = Entity;
			StuckHotspot = H;
			UE_LOG(LogTemp, Log, TEXT("NMFFNY %s: the wall is %s of %s (moves 0x%X)"), *Row.DisplayName, *H->GetName(), *Entity->GetName(), H->StickyMask());
			return true;
		}
	}
	float BestD = 0.f;
	const FNMFace* Best = NearestStickyWall(Ground, BestD);
	if (!Best)
	{
		return false;
	}
	const FNMFace Face = *Best;
	StartWallStick(Face);
	return true;
}

namespace
{
	FAutoConsoleCommandWithWorldAndArgs GFFNYStickCmd(TEXT("NMFFNYStick"),
		TEXT("NMFFNYStick <slot> [post]: dev. That wrestler (on the floor) is stuck on the nearest barricade wall, or with \"post\" on the ring post of his corner (where the post stands on the floor: on its outer face on the side he stands), as Fight for NY's whip into it leaves him."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const ANMMatchGameMode* GM = World ? World->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
			ANMWrestler* W = GM && Args.Num() > 0 ? GM->GetWrestler(FCString::Atoi(*Args[0])) : nullptr;
			const bool bPost = Args.Num() > 1 && Args[1].Equals(TEXT("post"), ESearchCase::IgnoreCase);
			UE_LOG(LogTemp, Log, TEXT("NMFFNY dev stick: %s"), W ? (W->DevWallStick(bPost) ? TEXT("stuck") : TEXT("no barricade wall beside him, or not on the floor")) : TEXT("no such wrestler"));
		}));
	FAutoConsoleCommandWithWorldAndArgs GFFNYHotspotCmd(TEXT("NMFFNYHotspot"),
		TEXT("NMFFNYHotspot <0..7 | -1>: dev. Every hotspot attack drawn is that one of the eight (ENMFFNYHotspotMove), whatever the wall lists; -1 = the lists again."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			GFFNYForceHotspot = Args.Num() > 0 ? FMath::Clamp(FCString::Atoi(*Args[0]), -1, 7) : -1;
			UE_LOG(LogTemp, Log, TEXT("NMFFNY dev hotspot attack: %d"), GFFNYForceHotspot);
		}));
	FAutoConsoleCommandWithWorldAndArgs GFFNYMoveCmd(TEXT("NMFFNYMove"),
		TEXT("NMFFNYMove <0..11 | -1>: dev. Every wall move drawn is that one of the twelve (ENMFFNYWallMove), whatever the surface lists; -1 = the lists again."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			GFFNYForceMove = Args.Num() > 0 ? FMath::Clamp(FCString::Atoi(*Args[0]), -1, 11) : -1;
			UE_LOG(LogTemp, Log, TEXT("NMFFNY dev move: %d"), GFFNYForceMove);
		}));
}

void ANMWrestler::StepWallCrash(const FNMPadFrame& Pad)
{
	if (CrashStep >= WallStuckHitStep)
	{
		StepWallStick(Pad);
		return;
	}
	ANMWrestler* O = Opponent;
	if (CrashStep == 1)
	{
		// func_800E6424
		if (CrashTurnLeft > 0)
		{
			Facing = FRotator::NormalizeAxis(Facing + CrashTurn);
			--CrashTurnLeft;
		}
		constexpr int32 Escape = int32(ENMButton::A) | int32(ENMButton::B) | int32(ENMButton::R) | int32(ENMButton::L);
		if (!bCrashTried && (Pad.Pressed & Escape) && (IsSpecial() || !(O && O->IsSpecial())))
		{
			bCrashTried = true;
			bCrashEscape = WhipSpecialRoll();
		}
		if (!AnimAtLastFrame())
		{
			return;
		}
		CommitAnimEnd();
		PlayAnim(NMAnim(bCrashEscape ? 0x2EE4 : 0x2EE3), false, 3);
		CrashStep = bCrashEscape ? 3 : 2;
		PlaySurfaceImpact(LastFace);
		return;
	}
	if (!AnimAtLastFrame())
	{
		return;
	}
	const int32 P = CommitAnimEnd();
	if (CrashStep == 2)
	{
		// func_8011241C case 4
		DownTimer = IsSpecial() ? 0 : 180 - (FMath::TruncToInt(Spirit) / 2 + FMath::TruncToInt(Condition) / 4);
		MashCount = 0;
		MashCooldown = 2;
	}
	const int32 Rec = CrashStep == 2 ? 15 : CrashStep == 3 ? 16 : 10;
	if (Props && O)
	{
		if (const FNMMoveRow* R = Props->GenericRecord(Rec))
		{
			ApplyHit(O, *R);
			if (Rec == 10 && TryKnockOut(O, *R, 2, P >= 0 ? P : 1))
			{
				return;
			}
		}
	}
	ApplyPosture(CrashStep == 3 ? 1 : (P >= 0 ? P : 1), true);
}

namespace
{
	enum : int32 { EntryThroughRopes = 1, EntryApronHop, EntrySlideOut, EntrySlideIn, EntryTableOn, EntryTableOff, EntryStepOver = 9 };
}

bool ANMWrestler::ProbeSphere(const FVector2D& V, float R, FNMFace& Out) const
{
	TArray<FNMFace> Faces;
	if (Location == ENMLocation::Floor && Props)
	{
		Faces = Props->GetFloorFaces();
	}
	else if (Location == ENMLocation::Table && TableUnderMe())
	{
		TableUnderMe()->GatherTopFaces(Faces);
	}
	else if (Location == ENMLocation::Ring)
	{
		for (int32 S = 0; S < 4; ++S)
		{
			Faces.Add(RopeFace(S, NM::Ring().RopePlane));
		}
	}
	const FVector2D C = PelvisWorld() + V;
	float Best = TNumericLimits<float>::Max();
	for (const FNMFace& F : Faces)
	{
		const FVector2D AB = F.B - F.A;
		const float Len = FMath::Max(1.f, float(AB.Size()));
		const float Along = FVector2D::DotProduct(C - F.A, AB) / Len;
		const float D = FVector2D::DotProduct(C - F.A, F.N);
		if (-R < D && D < R && Along >= -0.98f * R && Along <= Len + 0.98f * R && R - D < Best)
		{
			Best = R - D;
			Out = F;
		}
	}
	return Best < TNumericLimits<float>::Max();
}

bool ANMWrestler::TryRunEntry(const FNMPadFrame& Pad, float Heading)
{
	// func_80110A90
	if (Location == ENMLocation::Apron || bCornerRun || bWhipped)
	{
		return false;
	}
	if (IsCageMatch() && Location == ENMLocation::Ring)
	{
		if (Pad.IsHeld(ENMButton::CUp) && !bNoInputRun && TryCageClimbOn(Pad, 0.f, true))
		{
			return true;
		}
		if (Pad.IsHeld(ENMButton::CRight) && TryCageShake(Pad, 0.f, true))
		{
			return true;
		}
		return false;
	}
	const FVector2D V = YawVec(Heading) * 50.f;
	FNMFace F;
	if (!ProbeSphere(V, 30.f, F) || !(F.Flags & NMFace::RunEntry))
	{
		return false;
	}
	const bool bRope = Location == ENMLocation::Ring && F.Id >= 1 && F.Id <= 4;
	const bool bSkirt = Location == ENMLocation::Floor && Cast<ANMRingSkirt>(F.Owner) != nullptr;
	const bool bTable = Location == ENMLocation::Floor && Cast<ANMAnnounceTable>(F.Owner) != nullptr;
	const bool bTableTop = Location == ENMLocation::Table;
	const float Cos = FVector2D::DotProduct(V.GetSafeNormal(), F.N);
	if (Pad.IsHeld(ENMButton::CUp) && !bNoInputRun && (bRope || (bSkirt && MayEnterRing())) && Cos < -0.9994f)
	{
		StartRunEntry(bRope ? EntryThroughRopes : EntryApronHop, F, Heading);
		return true;
	}
	if (!bCDownHeld || Cos >= -0.6428f)
	{
		return false;
	}
	int32 Kind = 0;
	if (bRope && Opponent && Opponent->Location != ENMLocation::Ring && MayGoToFloor()) Kind = EntrySlideOut;
	else if (bSkirt && MayEnterRing()) Kind = EntrySlideIn;
	else if (bTable && F.Owner->IsIntact()) Kind = EntryTableOn;
	else if (bTableTop) Kind = EntryTableOff;
	if (!Kind)
	{
		return false;
	}
	StartRunEntry(Kind, F, Heading);
	return true;
}

void ANMWrestler::StartRunEntry(int32 Kind, const FNMFace& Face, float Heading)
{
	// a held object: only the C-up entries drop it; the jump onto the table drops only a ladder
	if (Kind == EntryThroughRopes || Kind == EntryApronHop || (Kind == EntryTableOn && HeldObject && HeldObject->GetPropType() == 25))
	{
		ReleaseHeld(0);
	}
	RunVel = FVector2D::ZeroVector;
	WalkDir = -1;
	SetState(ENMState::RunEntry);
	RerunHandler();
	EntryKind = Kind;
	EntryHeading = Heading;
	LastFace = Face;
	bHasLastFace = true;
	FaceOverride.Reset();
	const int32 Crossed = ANMRopes::SideFacing(Location == ENMLocation::Ring ? -Face.N : Face.N);
	auto Lateral = [this, Crossed](float Plane) { SetCrossingOverride(Crossed, Plane); };
	bEntryCollide = true;
	EntryDiv = 6.f;
	EntryTurnLeft = 3;
	ClimbSlideLeft = 0;
	switch (Kind)
	{
	case EntryThroughRopes:
	case EntryApronHop:
		Location = ENMLocation::Apron;
		EntryTurnLeft = 0;
		StartPlaneSlide(Face, 3, 180.f, Kind == EntryThroughRopes ? 80.f : 55.f);
		Lateral((NM::Ring().RopePlane - 32.f));
		PlayAnim(NMAnim(Kind == EntryThroughRopes ? 0x2E4F : 0x2E51), false, 2);
		LastAction = Kind == EntryThroughRopes ? TEXT("through the ropes") : TEXT("onto the apron");
		break;
	case EntrySlideIn:
	case EntrySlideOut:
		Location = ENMLocation::Apron;
		Lateral(NM::Ring().RopePlane);
		PlayAnim(NMAnim(Kind == EntrySlideIn ? 0x2E4D : 0x2E4C), false, 3);
		LastAction = Kind == EntrySlideIn ? TEXT("slides into the ring") : TEXT("slides out of the ring");
		break;
	case EntryTableOn:
	{
		Location = ENMLocation::Table;
		CurTable = Cast<ANMAnnounceTable>(Face.Owner);
		TArray<FNMFace> Top;
		TableUnderMe()->GatherTopFaces(Top);
		for (const FNMFace& T : Top)
		{
			if (FMath::Abs(FVector2D::DotProduct(T.N, Face.N)) < 0.5f)
			{
				FaceOverride.Add(T);
			}
		}
		PlayAnim(NMAnim(0x32DA), false, 3);
		LastAction = TEXT("jumps onto the announce table");
		break;
	}
	case EntryTableOff:
	{
		TArray<FNMFace> Top;
		TableUnderMe()->GatherTopFaces(Top);
		for (const FNMFace& T : Top)
		{
			if (T.Id == 0x43)
			{
				FaceOverride.Add(T);
			}
		}
		Location = ENMLocation::Floor;
		EntryDiv = 2.f;
		PlayAnim(NMAnim(0x32DB), false, 3);
		LastAction = TEXT("jumps off the announce table");
		break;
	}
	default:
		break;
	}
}

bool ANMWrestler::TryStepOver(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// func_8013E108: any body, not only the target
	ANMWrestler* const Target = Opponent;
	for (ANMWrestler* B : OtherBodies())
	{
		Opponent = B;
		const bool bDone = StepOverBody(Pad, CameraYawDeg);
		Opponent = Target;
		if (bDone)
		{
			return true;
		}
	}
	return false;
}

bool ANMWrestler::StepOverBody(const FNMPadFrame& Pad, float CameraYawDeg)
{
	if (!Opponent || !SameArea() || !(Opponent->State == ENMState::Down || Opponent->IsLyingShape()))
	{
		return false;
	}
	FVector2D Centre;
	float R = 0.f;
	const FVector2D Me = PelvisWorld();
	// offset by the last velocity a state wrote, stale in the idle, as NM's
	const FVector2D Probe = Me + Vel288;
	Opponent->LyingEllipse(Probe, Centre, R);
	const float Dist = FVector2D::Distance(Probe, Centre);
	UE_LOG(LogTemp, Log, TEXT("NMSTEPOVER %s: w+0x288 (%.1f, %.1f), contact %.1f (unshifted %.1f) vs %.1f"), *Row.DisplayName, Vel288.X,
		Vel288.Y, Dist, FVector2D::Distance(Me, Centre), R + 53.f);
	if (Dist >= R + 33.f + 20.f)
	{
		return false;
	}
	const FVector2D In = StickToWorld(Pad.Stick, CameraYawDeg);
	const float Dir = In.Size() >= Config->StickThreshold ? VecYaw(In) : Facing;
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(Dir, VecYaw(Opponent->PelvisWorld() - Me))) >= 80.f)
	{
		return false;
	}
	UAnimMontage* Step = NMAnim(0x2ECB);
	if (!Step)
	{
		return false;
	}
	WalkDir = -1;
	SetState(ENMState::RunEntry);
	RerunHandler();
	EntryKind = EntryStepOver;
	EntryTurnLeft = 0;
	ClimbSlideLeft = 0;
	bEntryCollide = false;
	Facing = Dir;
	Opponent->DownTimer += 24;
	PlayAnim(Step, false, 3);
	LastAction = TEXT("steps over");
	return true;
}

void ANMWrestler::StepRunEntry()
{
	if (EntryKind == EntryStepOver)
	{
		// without this a step-over toward a corner ends past the turnbuckle and snaps back
		WorldCollide(1.f, 0x2u, 0, nullptr, false);
		if (AnimAtLastFrame())
		{
			ApplyPosture(CommitAnimEnd(), false);
		}
		return;
	}
	if (bEntrySliding)
	{
		EntryCamera();
	}
	if (ClimbSlideLeft > 0)
	{
		Ground += ClimbVel;
		Vel288 = ClimbVel;
		Facing = FRotator::NormalizeAxis(Facing + ClimbTurn);
		--ClimbSlideLeft;
	}
	else if (EntryTurnLeft > 0)
	{
		Facing = FRotator::NormalizeAxis(Facing + FMath::FindDeltaAngleDegrees(Facing, EntryHeading) / float(EntryTurnLeft));
		--EntryTurnLeft;
	}
	if (bEntryCollide && FaceOverride.Num() > 0 && !(EntryKind == EntryTableOff && AnimFrame < 13))
	{
		WorldCollide(EntryDiv, 0x2Eu, 0, nullptr, false);
	}
	if (EntryKind == EntrySlideIn && AnimFrame >= 17)
	{
		Location = ENMLocation::Ring;
	}
	if (EntryKind == EntrySlideOut && AnimFrame >= 21)
	{
		Location = ENMLocation::Floor;
	}
	if (!AnimAtLastFrame())
	{
		return;
	}
	const int32 P = CommitAnimEnd();
	int32 Code = 0;
	if (NMNotifies::FindEvent(CurAnim, ENMEvent::Location, Code) && Code >= 1 && Code <= 3)
	{
		Location = Code == 2 ? ENMLocation::Floor : Code == 3 ? ENMLocation::Apron : ENMLocation::Ring;
	}
	if (EntryKind == EntryTableOn)
	{
		Location = ENMLocation::Table;
	}
	PendingHeight = Location;
	bHeightPending = true;
	FaceOverride.Reset();
	ApplyPosture(P >= 0 ? P : 1, false);
	if (bEntrySliding)
	{
		FinishEntry();
	}
}

int32 ANMWrestler::RunnerLyingContact() const
{
	// func_801112F0
	if (!Opponent || !SameArea() || !(Opponent->State == ENMState::Down || Opponent->IsLyingShape()))
	{
		return 0;
	}
	FVector2D Centre;
	float R = 0.f;
	const FVector2D Me = PelvisWorld();
	Opponent->LyingEllipse(Me, Centre, R);
	if (FVector2D::Distance(Me, Centre) >= R + 33.f + 20.f)
	{
		return 0;
	}
	if (bHoppedOpponent)
	{
		return 3;
	}
	if (!bWhipped && bCDownHeld && Location != ENMLocation::Apron
		&& FMath::Abs(FMath::FindDeltaAngleDegrees(State == ENMState::Run && RunStep == 1 ? RunTarget : Facing, VecYaw(Opponent->PelvisWorld() - Me))) < 60.f)
	{
		return 2;
	}
	return 1;
}

