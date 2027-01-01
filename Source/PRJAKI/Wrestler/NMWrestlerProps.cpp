// ANMWrestler: weapons and ringside props.

#include "Wrestler/NMWrestler.h"
#include "Wrestler/NMMoveTuningData.h"
#include "Core/NMTableAsset.h"

#include "Arena/NMProps.h"
#include "Backstage/NMBackstage.h"
#include "FX/NMMatchFX.h"
#include "Arena/NMCrowd.h"
#include "Arena/NMRopes.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Match/NMMatchGameMode.h"
#include "Match/NMMatchTally.h"
#include "HAL/IConsoleManager.h"

namespace
{
	FAutoConsoleCommandWithWorldAndArgs GNMHoldCmd(TEXT("NMHold"),
		TEXT("NMHold <slot> <type>: dev. That wrestler holds a new object of that type now (DT_NM_Weapons: 0..25 No Mercy, 100.. VPW2, 200.. Fight for NY); what he held is removed."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const ANMMatchGameMode* GM = World ? World->GetAuthGameMode<ANMMatchGameMode>() : nullptr;
			ANMWrestler* W = GM && Args.Num() > 1 ? GM->GetWrestler(FCString::Atoi(*Args[0])) : nullptr;
			if (W)
			{
				W->DevHold(FCString::Atoi(*Args[1]));
			}
			UE_LOG(LogTemp, Log, TEXT("NMWEAPON dev hold: %s"), W ? *Args[1] : TEXT("no such wrestler"));
		}));

	FVector2D YawVec(float Deg) { return FVector2D(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg))); }
	float VecYaw(const FVector2D& D) { return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); }
}

// Def Jam: Fight for NY's armed clips: a weapon row with AnimSet 1 or 2 plays these in place of NM's object anims; clip n is
// A_B000 + n.
namespace FFNYWeapon
{
	enum : int32 { Idle, WalkForward, WalkBack, RunStart, Run, RunStop, Take, PickUp, Drop, Discard, Light, LightKick, Strong, StrongKick, Running, RunningKick, Ground, Num };
}

namespace
{
	struct FPropsTTables
	{
		int32 Clip[2][FFNYWeapon::Num] = {};
		int32 Cost[5] = {};
	};
	const FPropsTTables& PropsT()
	{
		static TNMTableCache<FPropsTTables> Cache;
		return Cache.Get([](FPropsTTables& T)
		{
			const UNMMoveTuningData& D = UNMMoveTuningData::Get();
			(void)D;
			const auto Ints = [](const TArray<int32>& L, int32* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Floats = [](const TArray<float>& L, float* Out, int32 N) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I]; } };
			const auto Clips = [](const TArray<TSoftObjectPtr<UAnimMontage>>& L, int32* Out, int32 N, int32 Less) { for (int32 I = 0; I < N && I < L.Num(); ++I) { Out[I] = L[I].IsNull() ? 0 : NMMoveTuning::AnimId(L[I]) - Less; } };
			(void)Ints; (void)Floats; (void)Clips;
			const FNMWeaponClips* Sets[2] = { &D.OneHandedClips, &D.TwoHandedClips };
			for (int32 S = 0; S < 2; ++S)
			{
				const FNMWeaponClips& W = *Sets[S];
				const TArray<TSoftObjectPtr<UAnimMontage>> L = { W.Idle, W.WalkForward, W.WalkBack, W.RunStart, W.Run, W.RunStop, W.Take, W.PickUp, W.Drop, W.Discard,
					W.LightSwing, W.LightKick, W.StrongSwing, W.StrongKick, W.RunningSwing, W.RunningKick, W.GroundSwing };
				Clips(L, T.Clip[S], FFNYWeapon::Num, 0xB000);
			}
			Ints(D.SwingWear, T.Cost, 5);
		});
	}
}

UAnimMontage* ANMWrestler::WeaponSetAnim(int32 Clip) const
{
	const int32 Set = HeldObject ? HeldObject->GetRow().AnimSet : 0;
	if (Set < 1 || Set > 2 || Clip < 0 || Clip >= FFNYWeapon::Num)
	{
		return nullptr;
	}
	return const_cast<ANMWrestler*>(this)->ResolveAnim(FName(*FString::Printf(TEXT("A_%04X"), 0xB000 + PropsT().Clip[Set - 1][Clip])));
}

void ANMWrestler::WeaponSwingLanded(ANMWrestler* Victim)
{
	if (!HeldObject)
	{
		return;
	}
	// A swing that lands costs the weapon by kind; a hit that breaks it sounds as the break, not the strike.
	if (HeldObject->Wears() && HeldObject->Wear(PropsT().Cost[FMath::Clamp(WeaponSwingKind, 0, 4)], Victim))
	{
		return;
	}
	HeldObject->PlaySound(this, 0);
}

void ANMWrestler::BreakWeaponOnKnockOut(ANMWrestler* Victim)
{
	if (bWeaponSwing && HeldObject && HeldObject->Wears() && !HeldObject->IsBroken())
	{
		HeldObject->Wear(1000, Victim);   // kinds 10000 +: the blow that knocks him out always breaks it
	}
}

UAnimMontage* ANMWrestler::HeldBaseAnim(FName Field) const
{
	// func_80142E24: every object anim is base + class; the walk's six directions are in WalkFields order.
	const int32 C = HeldClass();
	ANMWrestler* Self = const_cast<ANMWrestler*>(this);   // NMAnim resolves (and caches) by name
	if (C < 0)
	{
		return nullptr;
	}
	static const FName WalkNames[6] = { "WalkForward", "WalkLeftBack", "WalkLeft", "WalkBack", "WalkRight", "WalkRightBack" };
	if (HeldObject->GetRow().AnimSet > 0)
	{
		// Anything else, and a clip that is not imported, stays NM's.
		int32 Clip = -1;
		if (Field == FName(TEXT("Idle"))) Clip = FFNYWeapon::Idle;
		else if (Field == FName(TEXT("RunStart"))) Clip = FFNYWeapon::RunStart;
		else if (Field == FName(TEXT("Run"))) Clip = FFNYWeapon::Run;
		else if (Field == FName(TEXT("RunStop"))) Clip = FFNYWeapon::RunStop;
		for (int32 D = 0; D < 6 && Clip < 0; ++D)
		{
			if (Field == WalkNames[D]) Clip = (D == 0 || D == 1 || D == 5) ? FFNYWeapon::WalkForward : FFNYWeapon::WalkBack;
		}
		if (UAnimMontage* Own = Clip >= 0 ? WeaponSetAnim(Clip) : nullptr)
		{
			return Own;
		}
	}
	if (Field == FName(TEXT("Idle"))) return Self->NMAnim(0x306C + 7 * C);
	for (int32 D = 0; D < 6; ++D)
	{
		if (Field == WalkNames[D]) return Self->NMAnim(0x306D + 7 * C + D);
	}
	if (Field == FName(TEXT("RunStart"))) return Self->NMAnim(0x30BE + 3 * C);
	if (Field == FName(TEXT("Run"))) return Self->NMAnim(0x30BE + 3 * C + 1);
	if (Field == FName(TEXT("RunStop"))) return Self->NMAnim(0x30BE + 3 * C + 2);
	if (Field == FName(TEXT("RopeHit"))) return Self->NMAnim(0x2EB7 + 2 * C);
	if (Field == FName(TEXT("RopeRebound"))) return Self->NMAnim(0x2EB8 + 2 * C);
	if (Field == FName(TEXT("RopeBackIn"))) return Self->NMAnim(0x2EC3 + C);
	if (Field == FName(TEXT("RopeBackHit"))) return Self->NMAnim(0x2EBF + C);
	return nullptr;
}

void ANMWrestler::ReleaseHeld(int32 Mode)
{
	if (ANMObject* O = HeldObject.Get())
	{
		HeldObject = nullptr;
		O->Release(Mode, this);
	}
}

ANMAnnounceTable* ANMWrestler::TableUnderMe() const
{
	if (CurTable.IsValid())
	{
		// only a table of the venue being played: one remembered from another venue (the ring's, cached before a match started in an area
		// switched its props in) is not under him
		bool bActive = !Props;
		if (Props)
		{
			for (const ANMAnnounceTable* T : Props->GetTables())
			{
				bActive = bActive || T == CurTable.Get();
			}
		}
		if (bActive)
		{
			return CurTable.Get();
		}
		CurTable = nullptr;
	}
	if (!Props)
	{
		return nullptr;
	}
	ANMAnnounceTable* T = Props->FindAnyTableOver(Ground);
	if (!T)
	{
		T = Props->GetTable();
	}
	CurTable = T;
	return T;
}

ENMLocation ANMWrestler::GetOpponentArea() const
{
	return Opponent ? Opponent->Location : ENMLocation::Ring;
}

void ANMWrestler::DevHold(int32 Type)
{
	if (Props)
	{
		TakeObject(Props->SpawnObject(Type, this));
	}
}

void ANMWrestler::TakeObject(ANMObject* O)
{
	if (O)
	{
		if (HeldObject && HeldObject != O)
		{
			ReleaseHeld(4);   // one object in hand (EF is one bit): a second one never leaves the first attached to the hand, unowned
		}
		HeldObject = O;
		O->Acquire(this);
		O->PlayGrab(this);
	}
}

bool ANMWrestler::IsOnSteps(int32 Index) const
{
	return ObjStepsIndex == Index && ((State == ENMState::ObjectAction && ObjAction == EObjAction::StepsUp) || (State == ENMState::RingTransit && bTransitSteps));
}

bool ANMWrestler::TryPropActions(const FNMPadFrame& Pad, float CameraYawDeg)
{
	if (!Props)
	{
		return false;
	}
	const FVector2D Stick = StickToWorld(Pad.Stick, CameraYawDeg);
	const FVector2D Pelvis = PelvisWorld();
	// The last touched face (never cleared, no distance test) with the stick into it, within 67.5 deg.
	auto Pushed = [this, &Stick, &Pelvis](int32 Flags, const TArray<FNMFace>& Faces) -> const FNMFace*
	{
		if (Stick.Size() < 0.1f)
		{
			return nullptr;
		}
		if (bHasLastFace && (LastFace.Flags & Flags) == Flags && FVector2D::DotProduct(Stick.GetSafeNormal(), -LastFace.N) > 0.3827f)
		{
			for (const FNMFace& F : Faces)
			{
				if (F.Id == LastFace.Id && F.Owner == LastFace.Owner)
				{
					return &F;
				}
			}
		}
		return Props->FindPushedFace(Pelvis, Stick, Flags);
	};
	if (Location == ENMLocation::Table)
	{
		if (Pad.WasPressed(ENMButton::CUp) && TableUnderMe())
		{
			TArray<FNMFace> Top;
			TableUnderMe()->GatherTopFaces(Top);
			const FNMFace* Best = nullptr;
			for (const FNMFace& F : Top)
			{
				if ((F.Flags & NMFace::ExitDown) && FVector2D::DotProduct(Stick.GetSafeNormal(), -F.N) > 0.3827f
					&& (!Best || FVector2D::DotProduct(Pelvis - F.A, F.N) < FVector2D::DotProduct(Pelvis - Best->A, Best->N)))
				{
					Best = &F;
				}
			}
			if (Best && Stick.Size() >= 0.1f)
			{
				ObjFace = *Best;
				StartObjectAction(EObjAction::TableDown);
				return true;
			}
		}
		return false;
	}
	if (Location != ENMLocation::Floor)
	{
		return false;
	}
	if (TryAisleDraw(Pad, CameraYawDeg))
	{
		return true;
	}
	if (Pad.WasPressed(ENMButton::CUp))
	{
		if (const FNMFace* F = Pushed(NMFace::ClimbUp, Props->GetFloorFaces()))
		{
			if (const ANMRingSteps* S = Cast<ANMRingSteps>(F->Owner))
			{
				if (Props->StepsInUse(S->GetIndex()))
				{
					return false;
				}
				ObjFace = *F;
				ObjStepsIndex = S->GetIndex();
				StartObjectAction(EObjAction::StepsUp);
				return true;
			}
			if (Cast<ANMAnnounceTable>(F->Owner))
			{
				ObjFace = *F;
				StartObjectAction(EObjAction::TableUp);
				return true;
			}
		}
	}
	if (Pad.WasPressed(ENMButton::CLeft))
	{
		if (const FNMFace* F = Props->FindPushedFace(Pelvis, Stick, NMFace::Crowd))
		{
			ObjFace = *F;
			if (const ANMRingSteps* S = Cast<ANMRingSteps>(F->Owner))
			{
				ObjStepsIndex = S->GetIndex();
				StartObjectAction(EObjAction::PickSteps);
			}
			else
			{
				StartObjectAction(EObjAction::Crowd);
			}
			return true;
		}
		if (const FNMFace* F = Props->FindPushedFace(Pelvis, Stick, NMFace::PlaceGrab))
		{
			ObjFace = *F;
			const bool bStand = HeldObject && HeldObject->IsLadder() && !Cast<ANMRingSkirt>(F->Owner);
			StartObjectAction(HeldObject ? (bStand ? EObjAction::StandLadder : EObjAction::Place) : EObjAction::Grab);
			return true;
		}
	}
	return false;
}

bool ANMWrestler::TryHeldActions(const FNMPadFrame& Pad)
{
	if (Pad.IsHeld(ENMButton::CLeft) && Location != ENMLocation::Apron)
	{
		if (HeldObject)
		{
			// A Fight for NY weapon or a ladder cannot be thrown: the button drops it or stands the ladder up.
			StartObjectAction(HeldObject->IsLadder() ? EObjAction::StandLadder : HeldObject->GetRow().AnimSet > 0 ? EObjAction::PutDown : EObjAction::Throw);
			return true;
		}
		if (Props)
		{
			if (ANMObject* O = Props->FindRestingObject(FVector(Ground, BaseZ()), BaseZ()))
			{
				ObjTarget = O;
				StartObjectAction(EObjAction::PickUp);
				return true;
			}
		}
		// func_8013EE00: nothing to throw or pick up, so it is for the opponent
		return TryRollOver() || TryHunchTurn() || TryCornerTurn();
	}
	return false;
}

void ANMWrestler::StartObjectAction(EObjAction Action)
{
	ObjAction = Action;
	ObjStep = 0;
	WalkDir = -1;
	RunVel = FVector2D::ZeroVector;
	SetState(ENMState::ObjectAction);
	const int32 C = FMath::Max(0, HeldClass());
	switch (Action)
	{
	case EObjAction::Crowd:
	{
		if (HeldObject && HeldObject->IsLadder())
		{
			ReleaseHeld(0);   // the ladder is left on the floor, every other weapon goes to the crowd
		}
		const FVector2D Pelvis = PelvisWorld();
		PrevGround += Pelvis - Ground;
		Ground = Pelvis;
		const FVector2D Target = Ground + ObjFace.N * (55.f - FVector2D::DotProduct(Ground - ObjFace.A, ObjFace.N));
		ClimbSlideLeft = 8;
		ClimbVel = (Target - Ground) / 8.f;
		ClimbTurn = FMath::FindDeltaAngleDegrees(Facing, VecYaw(-ObjFace.N)) / 8.f;
		UAnimMontage* Walk = BaseAnim("WalkForward");
		// a stage area's crowd wall has its own reach anim
		ObjReachAnim = Cast<ANMWeaponWall>(ObjFace.Owner) ? Cast<ANMWeaponWall>(ObjFace.Owner)->ReachAnim : 0x3056;
		PlayAnim(Walk ? Walk : NMAnim(ObjReachAnim), true, 2);
		LastAction = TEXT("to the crowd");
		break;
	}
	case EObjAction::PickSteps:
	case EObjAction::PickUp:
	{
		ReleaseHeld(0);
		FVector2D Target = PelvisWorld() + YawVec(Facing);
		if (Action == EObjAction::PickSteps && Props && Props->GetSteps(ObjStepsIndex))
		{
			Target = Props->GetSteps(ObjStepsIndex)->PickSpot();
		}
		else if (Action == EObjAction::PickUp && ObjTarget.IsValid())
		{
			Target = FVector2D(ObjTarget->GetObjectLocation());
		}
		ObjTurnYaw = VecYaw(Target - PelvisWorld());
		bObjUprightLadder = Action == EObjAction::PickUp && ObjTarget.IsValid() && ObjTarget->IsLadder() && ObjTarget->IsUpright();
		PlayAnim(NMAnim(bObjUprightLadder ? 0x32A2 : 0x305B), false, 3);
		LastAction = Action == EObjAction::PickSteps ? TEXT("picking up the steps") : bObjUprightLadder ? TEXT("taking the ladder down") : TEXT("picking it up");
		break;
	}
	case EObjAction::StandLadder:
		PlayAnim(NMAnim(0x32A5), false, 3);
		LastAction = TEXT("stands the ladder up");
		break;
	case EObjAction::Place:
		StartPlaneSlide(ObjFace, 6, 180.f, 55.f);
		PlayAnim(NMAnim(0x30AD + C), false, 2);
		LastAction = TEXT("lays it down");
		break;
	case EObjAction::Grab:
		StartPlaneSlide(ObjFace, 6, 180.f, 55.f);
		PlayAnim(NMAnim(0x2E7D), false, 2);
		LastAction = TEXT("reaches for it");
		break;
	case EObjAction::PutDown:
	{
		UAnimMontage* Own = WeaponSetAnim(FFNYWeapon::Drop);
		PlayAnim(Own ? Own : NMAnim(0x3066), false, 3);
		LastAction = TEXT("puts it down");
		break;
	}
	case EObjAction::Discard:
	{
		UAnimMontage* Own = WeaponSetAnim(FFNYWeapon::Discard);
		PlayAnim(Own ? Own : NMAnim(0x3066), false, 3);
		LastAction = TEXT("throws the broken weapon away");
		break;
	}
	case EObjAction::Throw:
		PlayAnim(NMAnim(0x30E3 + C), false, 3);
		LastAction = TEXT("throws it");
		break;
	case EObjAction::StepsUp:
		ReleaseHeld(0);
		Facing = VecYaw(-ObjFace.N);
		PlayAnim(NMAnim(0x2E30), false, 2);
		LastAction = TEXT("up the steps");
		break;
	case EObjAction::TableUp:
	{
		StartPlaneSlide(ObjFace, 6, 180.f, 65.f);
		UAnimMontage* Walk = BaseAnim("WalkForward");
		PlayAnim(Walk ? Walk : NMAnim(0x32D8), true, 0);
		LastAction = TEXT("to the announce table");
		break;
	}
	case EObjAction::TableDown:
	{
		StartPlaneSlide(ObjFace, 6, 180.f, 30.f);
		UAnimMontage* Walk = BaseAnim("WalkForward");
		PlayAnim(Walk ? Walk : NMAnim(0x32D9), true, 0);
		LastAction = TEXT("to the table edge");
		break;
	}
	case EObjAction::Catch:
		PlayAnim(NMAnim(ObjCatchAnim), false, 3);
		LastAction = TEXT("catches it");
		break;
	case EObjAction::AisleDraw:
		AisleTimer = 0;
		bAisleRolled = bAisleFound = false;
		bAisleHidden = true;
		SetActorHiddenInGame(true);
		PlayAnim(NMAnim(0x2E3F), true, 1);
		LastAction = TEXT("off up the aisle");
		break;
	default:
		break;
	}
}

void ANMWrestler::StepObjectAction(const FNMPadFrame& Pad)
{
	const int32 C = FMath::Max(0, HeldClass());
	auto Finish = [this]()
	{
		const int32 P = CommitAnimEnd();
		ApplyPosture(P >= 0 && P != 4 ? P : 1, false);
	};
	switch (ObjAction)
	{
	case EObjAction::AisleDraw:
		StepAisleDraw(Pad);
		return;
	case EObjAction::Crowd:
		if (ClimbSlideLeft > 0)
		{
			Ground += ClimbVel;
			Vel288 = ClimbVel;
			Facing = FRotator::NormalizeAxis(Facing + ClimbTurn);
			if (--ClimbSlideLeft == 0)
			{
				PlayAnim(NMAnim(ObjReachAnim), false, 2);
				LastAction = TEXT("reaching into the crowd");
			}
			return;
		}
		if (ObjStep == 0)
		{
			if (AnimFramesLeft() <= 2 && HeldObject)
			{
				ReleaseHeld(4);
			}
			if (AnimAtLastFrame())
			{
				CommitAnimEnd();
				const int32 Access = int32(Row.CrowdWeapons);
				if (Props && Access > 0 && FMath::RandRange(0, 999) < 1000 / FMath::Max(1, 4 - Access))
				{
					// The crowd's list is the arena's ticked games' weapons; Revenge's draw first gives a wrestler his own named object every time.
					const int32 Given = Props->OwnObjectFor(this);
					const bool bOwnObject = Given >= 0 || (Row.FavouriteObject != 0 && Props->InCrowdPool(Row.FavouriteObject - 1) && FMath::RandRange(0, 999) <= 800);
					const int32 Type = Given >= 0 ? Given : bOwnObject ? Row.FavouriteObject - 1 : Props->PickCrowdType();
					if (Type >= 0 && Props->HasFreeObjectRow())
					{
						TakeObject(Props->SpawnObject(Type, this));
					}
					UE_LOG(LogTemp, Log, TEXT("NMWEAPON %s: the crowd (pools 0x%X) gives %s"), *Row.DisplayName, Props->CrowdPoolMask(),
						HeldObject ? *FString::Printf(TEXT("type %d, %s%s"), Type, *HeldObject->GetRow().WeaponName, bOwnObject ? TEXT(" (his own)") : TEXT("")) : TEXT("nothing"));
				}
				// NM's own "got it" anim for every weapon: Fight for NY's take clips start from another pose than NM's reach ends in.
				const bool bNMReach = ObjReachAnim != 0x3306;
				PlayAnim(NMAnim(HeldObject ? (bNMReach ? 0x3058 : 0x3307) + FMath::Max(0, HeldClass()) : (bNMReach ? 0x3057 : 0x330A)), false, 1);
				ObjStep = 1;
				LastAction = HeldObject ? FString::Printf(TEXT("got a %s"), *HeldObject->GetRow().WeaponName) : TEXT("nothing");
			}
			return;
		}
		if (AnimAtLastFrame())
		{
			Finish();
		}
		return;
	case EObjAction::PickSteps:
	case EObjAction::PickUp:
		if (ObjStep == 0)
		{
			TurnToward(ObjTurnYaw, NM::AngleToDeg(0xE3));
			if (AnimFramesLeft() <= 1)
			{
				ObjStep = 3;
				if (ObjAction == EObjAction::PickSteps && Props)
				{
					ANMRingSteps* S = Props->GetSteps(ObjStepsIndex);
					if (S && S->IsIntact() && !Props->StepsInUse(ObjStepsIndex))
					{
						S->Remove();
						Props->RebuildFaces();
						TakeObject(Props->SpawnObject(S->PickedObjectType(), this));
						ObjStep = 2;
					}
				}
				else if (ObjTarget.IsValid() && !ObjTarget->GetHolder() && (!ObjTarget->IsLadder() || ObjTarget->IsLadderFree()))
				{
					// (a ladder that got a holder, started to fall or got a climber meanwhile: the fail anim)
					ANMObject* Taken = ObjTarget.Get();
					TakeObject(Taken);
					if (Taken->IsLadder())
					{
						Taken->SetHinge(false, 4);
					}
					ObjStep = 2;
				}
				CommitAnimEnd();
				if (bObjUprightLadder)
				{
					PlayAnim(NMAnim(ObjStep == 2 ? 0x32A3 : 0x32A4), false, 3);
					return;
				}
				// NM's pair for every weapon: NM's bend to the floor doesn't end where Fight for NY's pick-up end starts.
				PlayAnim(NMAnim(ObjStep == 2 ? 0x305C + FMath::Max(0, HeldClass()) : 0x3060), false, 3);
			}
			return;
		}
		if (AnimAtLastFrame())
		{
			Finish();
		}
		return;
	case EObjAction::Place:
	case EObjAction::Grab:
		if (ClimbSlideLeft > 0)
		{
			Ground += ClimbVel;
			Vel288 = ClimbVel;
			Facing = FRotator::NormalizeAxis(Facing + ClimbTurn);
			--ClimbSlideLeft;
			return;
		}
		if (ObjAction == EObjAction::Place)
		{
			if (AnimFrame == 10 && HeldObject)
			{
				ReleaseHeld(2);
			}
		}
		else if (ObjStep == 0 && Props)
		{
			int32 First = 0, Last = -1;
			if (NMNotifies::FindWindow(CurAnim, ENMWindow::Active, First, Last) && AnimFrame >= First - 1 && AnimFrame <= Last + 1)
			{
				FTransform Fingers;
				ANMObject* O = ANMObject::LogicBoneWorld(this, AnimFrame, TEXT("fingers.R"), Fingers)
					? Props->FindObjectNearJoint(NM::DrawnToGame(Fingers.GetLocation()), 100.f) : nullptr;
				if (O)
				{
					TakeObject(O);
					PlayAnim(NMAnim(0x30B2 + FMath::Max(0, HeldClass())), false, 3);
					ObjStep = 1;
					LastAction = FString::Printf(TEXT("grabbed the %s"), *O->GetRow().WeaponName);
					return;
				}
			}
		}
		if (AnimAtLastFrame())
		{
			Finish();
		}
		return;
	case EObjAction::StandLadder:
		if (ObjStep == 0)
		{
			if (AnimAtLastFrame())
			{
				if (ANMObject* L = HeldObject.Get())
				{
					HeldObject = nullptr;
					L->ReleaseUpright(this);
					L->KnockLadder(0, FVector2D::ZeroVector);
				}
				CommitAnimEnd();
				PlayAnim(NMAnim(0x32A6), false, 0);
				ObjStep = 1;
			}
			return;
		}
		if (AnimAtLastFrame())
		{
			Finish();
		}
		return;
	case EObjAction::PutDown:
		if (AnimFrame == 3 && HeldObject)
		{
			ReleaseHeld(1);
		}
		if (AnimAtLastFrame())
		{
			ReleaseHeld(1);
			Finish();
		}
		return;
	case EObjAction::Discard:
	{
		// released at the clip's frame 31 (60 Hz at 110 %): update 14. With no such clip NM's put-down plays, and lets go at its own frame 3
		const int32 LetGo = HeldObject && CurAnim == WeaponSetAnim(FFNYWeapon::Discard) ? 14 : 3;
		if (AnimFrame >= LetGo && HeldObject)
		{
			ReleaseHeld(1);
		}
		if (AnimAtLastFrame())
		{
			ReleaseHeld(1);
			Finish();
		}
		return;
	}
	case EObjAction::Throw:
		if (AnimFrame >= 14 && HeldObject)
		{
			ReleaseHeld(3);
		}
		if (AnimAtLastFrame())
		{
			Finish();
		}
		return;
	case EObjAction::StepsUp:
		if (ObjStep == 0 && AnimAtLastFrame())
		{
			CommitAnimEnd();
			const FVector2D Stick = Pad.Stick;
			PlayAnim(NMAnim(Stick.Size() >= Config->StickThreshold ? 0x2E32 : 0x2E31), false, 1);
			ObjStep = 1;
			return;
		}
		if (ObjStep == 1 && AnimAtLastFrame())
		{
			CommitAnimEnd();
			Location = ENMLocation::Apron;
			PendingHeight = ENMLocation::Apron;
			bHeightPending = true;
			ApplyPosture(1, false);
		}
		return;
	case EObjAction::TableUp:
	case EObjAction::TableDown:
	{
		auto TableOverride = [this]()
		{
			if (ANMAnnounceTable* T = TableUnderMe())
			{
				T->BuildClimbOverride(ObjFace.N, FaceOverride);
			}
		};
		if (ObjStep == 1 && AnimAtLastFrame())
		{
			FaceOverride.Reset();
		}
		if (ObjAction == EObjAction::TableDown && ObjStep == 0)
		{
			if (ClimbSlideLeft > 0)
			{
				Ground += ClimbVel;
				Vel288 = ClimbVel;
				Facing = FRotator::NormalizeAxis(Facing + ClimbTurn);
				--ClimbSlideLeft;
			}
			if (ClimbSlideLeft == 0)
			{
				ObjStep = 1;
				Location = ENMLocation::Floor;
				TableOverride();
				PlayAnim(NMAnim(0x32D9), false, 2);
				LastAction = TEXT("off the announce table");
			}
			return;
		}
		if (ObjAction == EObjAction::TableUp && ObjStep == 0)
		{
			if (ClimbSlideLeft > 0)
			{
				Ground += ClimbVel;
				Vel288 = ClimbVel;
				Facing = FRotator::NormalizeAxis(Facing + ClimbTurn);
				--ClimbSlideLeft;
			}
			if (ClimbSlideLeft == 0)
			{
				ObjStep = 1;
				CurTable = Cast<ANMAnnounceTable>(ObjFace.Owner);
				if (!CurTable.IsValid() || !CurTable->IsIntact())
				{
					ApplyPosture(1, false);
					return;
				}
				Location = ENMLocation::Table;
				TableOverride();
				PlayAnim(NMAnim(0x32D8), false, 2);
				LastAction = TEXT("onto the announce table");
			}
			return;
		}
		if (AnimAtLastFrame())
		{
			CommitAnimEnd();
			PendingHeight = Location;
			bHeightPending = true;
			ApplyPosture(1, false);
		}
		return;
	}
	default:
		if (AnimAtLastFrame())
		{
			Finish();
		}
		return;
	}
}

bool ANMWrestler::TryWeaponStrike(int32 K, bool bGround)
{
	if (!HeldObject || !Props)
	{
		return false;
	}
	const int32 C = FMath::Max(0, HeldClass());
	UAnimMontage* Anim = NMAnim(0x30CA + 5 * C + K);
	static const int32 SetClip[5] = { FFNYWeapon::Light, FFNYWeapon::Strong, FFNYWeapon::Running, FFNYWeapon::Ground, FFNYWeapon::Ground };
	UAnimMontage* Own = WeaponSetAnim(SetClip[FMath::Clamp(K, 0, 4)] + (bWeaponKick && K <= 2 ? 1 : 0));
	if (Own)
	{
		Anim = Own;
	}
	const bool bWears = HeldObject->Wears();
	const FNMMoveRow* Rec = K == 4 ? (bWears ? Props->WeaponRecord(HeldObject->GetRow(), 3) : Props->GenericRecord(0x68)) : Props->WeaponRecord(HeldObject->GetRow(), K);
	if (!Anim || !Rec)
	{
		return false;
	}
	CurMove = *Rec;
	WeaponSwingKind = K;
	if (bWears)
	{
		const float Scale = HeldObject->DamageScale();
		CurMove.Damage *= Scale;
		for (float& Part : CurMove.PartDamage)
		{
			Part *= Scale;
		}
		UE_LOG(LogTemp, Log, TEXT("NMWEAPON %s: %s swing k%d%s, damage %.1f (x %.2f at %d of %d hit points)"), *Row.DisplayName, *HeldObject->GetRow().WeaponName, K,
			bWeaponKick && K <= 2 ? TEXT(" (second clip)") : TEXT(""), CurMove.Damage, Scale, HeldObject->GetHp(), HeldObject->GetRow().Durability);
	}
	CurMove.Slot = K <= 2 ? 0x6B + K : K == 3 ? 0x6E : 0x68;
	CurMove.MoveName = FString::Printf(TEXT("%s swing"), *HeldObject->GetRow().WeaponName);
	CurMove.Grapple = K == 0 ? ENMGrapple::StrikeWeak : K == 2 ? ENMGrapple::Running : ENMGrapple::StrikeStrong;
	bWeaponSwing = true;
	bHitDone = false;
	bGroundStrike = bGround;
	WalkDir = -1;
	RunVel = FVector2D::ZeroVector;
	SetState(ENMState::Strike);
	PlayAnim(Anim, false, K == 2 && !Own ? 1 : 3);
	if (bGround && Opponent)
	{
		int32 First = 0, Last = 0;
		if (NMNotifies::FindWindow(Anim, ENMWindow::Active, First, Last))
		{
			Opponent->DownTimer += Last;
		}
	}
	LastAction = CurMove.MoveName;
	return true;
}

bool ANMWrestler::WeaponSwingHits() const
{
	// No facing or angle test. The circle and target joints come from the logic poses: the rendered meshes lag up to two updates,
	// which made the reach depend on the frame rate.
	return Opponent && HeldObject && Opponent->IsStrikeTarget() && Opponent->State != ENMState::Turnbuckle
		&& FVector2D::Distance(PosedPelvis, Opponent->PosedPelvis) <= 460.f
		&& HeldObject->CircleHits(PosedPelvis, Opponent);
}

bool ANMWrestler::WeaponSweepHits(const FNMWeaponHitNote& Note)
{
	// Fight for NY's weapon sweep (FUN_00314018 mode 8): the weapon's segment this tick and its two ends' paths since the last, tested
	// from above against the victim's head and root in his height band. An update runs the two 60 Hz ticks that end in its pose.
	constexpr float Unit = 8.25f;                 // cm to a Fight for NY unit (the shared rig's scale)
	constexpr float Band = 21.f * Unit, FirstDrop = 0.1f * Unit, Eps = 1.e-4f;
	ANMWrestler* V = Opponent;
	if (!V || !HeldObject || Note.Rate <= 0.f)
	{
		return false;
	}
	const float Step = 1.f / Note.Rate;
	const float Now = float(AnimFrame) / NM::FrameRate;
	const int32 Ticks = FMath::Max(1, FMath::RoundToInt(Note.Rate / NM::FrameRate));
	bool bVictim = false, bCanHit = false;
	FVector Head = FVector::ZeroVector, HisPelvis = FVector::ZeroVector;
	float Bottom = 0.f, Top = 0.f;
	const auto ReadVictim = [&]()
	{
		bVictim = true;
		FTransform J;
		if (!V->IsStrikeTarget() || V->State == ENMState::Turnbuckle || FVector2D::Distance(PelvisWorld(), V->PelvisWorld()) >= Note.Reach
			|| !ANMObject::LogicBoneWorld(V, V->AnimFrame, TEXT("head"), J))
		{
			return;
		}
		Head = NM::DrawnToGame(J.GetLocation());
		if (!ANMObject::LogicBoneWorld(V, V->AnimFrame, TEXT("pelvis"), J))
		{
			return;
		}
		HisPelvis = NM::DrawnToGame(J.GetLocation());
		Bottom = float(NM::DrawnToGame(DrawnActorTransform(V->Ground, V->BaseZ(), V->Facing).GetLocation()).Z);
		for (const TCHAR* Foot : { TEXT("foot.L"), TEXT("foot.R") })
		{
			if (ANMObject::LogicBoneWorld(V, V->AnimFrame, Foot, J))
			{
				Bottom = FMath::Min(Bottom, float(NM::DrawnToGame(J.GetLocation()).Z));
			}
		}
		Top = FMath::Max(Bottom + Band, float(Head.Z));
		bCanHit = true;
	};
	// FUN_002e3dd8(r, point, A, B), on the floor plane: how far the point is outside the box round A-B (under 0 = inside: a hit)
	const auto Outside = [](float R, const FVector& P, const FVector& A, const FVector& B)
	{
		const FVector2D AB(B.X - A.X, B.Y - A.Y), AP(P.X - A.X, P.Y - A.Y);
		const float Len = AB.Size();
		const FVector2D Dir = Len > KINDA_SMALL_NUMBER ? AB / Len : FVector2D(0.f, 1.f);   // (the game's atan2(0, 0) = 0: its z axis)
		const float Along = FVector2D::DotProduct(AP, Dir), Side = FMath::Abs(FVector2D::CrossProduct(Dir, AP));
		return FMath::Max3(Side - R, -R - Along, Along - (Len + R));
	};
	bool bHit = false;
	for (int32 K = Ticks - 1; K >= 0 && !bHit; --K)
	{
		const float T = Now - float(K) * Step;
		FVector P[2];
		if (T < Note.Start - Eps || T > Note.End + Eps || !HeldObject->GetHeldEndsAt(T, P[0], P[1]))
		{
			continue;
		}
		const bool bFirst = T - Step < Note.Start - Eps || SweepPrevAnim != CurAnim || FMath::Abs(SweepPrevTime - (T - Step)) > Eps;
		const FVector Q[2] = { bFirst ? P[0] - FVector(0.f, 0.f, FirstDrop) : SweepPrev[0], bFirst ? P[1] - FVector(0.f, 0.f, FirstDrop) : SweepPrev[1] };
		SweepPrev[0] = P[0];
		SweepPrev[1] = P[1];
		SweepPrevTime = T;
		SweepPrevAnim = CurAnim;
		if (!bVictim)
		{
			ReadVictim();
		}
		if (!bCanHit)
		{
			UE_LOG(LogTemp, Log, TEXT("NMHITW sweep t %.3f%s: no target"), T, bFirst ? TEXT(" (first)") : TEXT(""));
			continue;
		}
		const FVector* Seg[3][2] = { { &P[0], &P[1] }, { &P[0], &Q[0] }, { &P[1], &Q[1] } };
		static const TCHAR* const SegName[3] = { TEXT("the weapon"), TEXT("the path of end 0"), TEXT("the path of end 1") };
		float Best = TNumericLimits<float>::Max();
		int32 BestSeg = -1, BestPoint = 0, InBand = 0;
		for (int32 S = 0; S < 3; ++S)
		{
			const float ZA = float(Seg[S][0]->Z), ZB = float(Seg[S][1]->Z);
			if (!((ZA > Bottom && ZA < Top) || (ZB > Bottom && ZB < Top)))
			{
				continue;
			}
			++InBand;
			const float D[2] = { Outside(Note.HeadRadius, Head, *Seg[S][0], *Seg[S][1]), Outside(Note.BodyRadius, HisPelvis, *Seg[S][0], *Seg[S][1]) };
			for (int32 I = 0; I < 2; ++I)
			{
				if (D[I] < Best) { Best = D[I]; BestSeg = S; BestPoint = I; }
			}
		}
		bHit = BestSeg >= 0 && Best < 0.f;
		UE_LOG(LogTemp, Log, TEXT("NMHITW sweep t %.3f%s: weapon %.0f cm, ends moved %.0f / %.0f, %d of 3 in his height band; nearest %s to his %s, %.1f %s -> %d, f%d"),
			T, bFirst ? TEXT(" (first)") : TEXT(""), FVector::Dist(P[0], P[1]), FVector::Dist(P[0], Q[0]), FVector::Dist(P[1], Q[1]), InBand,
			BestSeg >= 0 ? SegName[BestSeg] : TEXT("-"), BestPoint == 0 ? TEXT("head") : TEXT("pelvis"), FMath::Abs(Best), Best < 0.f ? TEXT("inside") : TEXT("short"),
			bHit ? 1 : 0, AnimFrame);
	}
	return bHit;
}

void ANMWrestler::ReceiveThrownObject(ANMObject* O, float Height)
{
	ANMWrestler* Thrower = O ? O->GetOwnerWrestler() : nullptr;
	if (!Thrower || !Props)
	{
		return;
	}
	const int32 HeightClass = Height > 140.f ? 0 : Height > 70.f ? 2 : 3;
	// A block stance entered < 3 updates ago, met from the front, catches it; the low catch deflects.
	const FVector2D FromThrower = PelvisWorld() - Thrower->PelvisWorld();
	const float AttackYaw = FRotator::NormalizeAxis(Thrower->Facing + 0.5f * FMath::FindDeltaAngleDegrees(Thrower->Facing, FMath::RadiansToDegrees(FMath::Atan2(FromThrower.Y, FromThrower.X))));
	const bool bFromBehind = FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, AttackYaw)) < 90.f;
	const bool bStance = State == ENMState::Block && BlockStep == 1 && BlockTimer < 3;
	// A man in a daze who counters in time catches it too, or from behind steps aside.
	const bool bCounter = !bStance && StruggleCounter(2);
	if (bCounter && bFromBehind)
	{
		StartSidestep(Thrower);
		return;
	}
	if ((bStance || bCounter) && !bFromBehind)
	{
		ObjCatchAnim = HeightClass == 0 ? 0x30AA : HeightClass == 2 ? 0x30AB : 0x30AC;
		if (HeightClass != 3)
		{
			ReleaseHeld(0);
			TakeObject(O);
		}
		else
		{
			O->Deflect();
		}
		StartObjectAction(EObjAction::Catch);
		return;
	}
	const FNMMoveRow* Rec = Props->WeaponRecord(O->GetRow(), 4);
	if (!Rec)
	{
		return;
	}
	FNMMoveRow Hit = *Rec;
	Hit.Grapple = ENMGrapple::StrikeStrong;
	Thrower->bWeaponSwing = true;   // a thrown object is never blocked (0x100600)
	bThrownHit = true;
	ThrownHeight = HeightClass;
	ReceiveHit(Thrower, Hit);
	bThrownHit = false;
	Thrower->bWeaponSwing = Thrower->State == ENMState::Strike && Thrower->HeldObject != nullptr;
}

void ANMWrestler::BreakTableAtDamageFrame()
{
	if (Location == ENMLocation::Table && Notes.Events.ContainsByPredicate([](const TPair<ENMEvent, int32>& E) { return E.Key == ENMEvent::Contact; }))
	{
		TryBreakTable();
	}
}

void ANMWrestler::TryBreakTable()
{
	ANMAnnounceTable* T = Location == ENMLocation::Table ? TableUnderMe() : nullptr;
	UE_LOG(LogTemp, Log, TEXT("NMTABLEBREAK %s at the damage frame on %s (%s)"), *Row.DisplayName, T ? *T->GetName() : TEXT("no table"),
		T && T->IsIntact() ? TEXT("intact") : TEXT("not intact"));
	if (!Props || !T || !T->IsIntact())
	{
		return;
	}
	if (const ANMRaisedArea* Raised = Cast<ANMRaisedArea>(T); Raised && !Raised->IsBreakable())
	{
		return;   // breaks the pool table and the locker table only: the trailer stands
	}
	if (Props->GetFx() && Props->GetFx()->GetCrowd())
	{
		UE_LOG(LogTemp, Log, TEXT("NMSFX 51 vol 1.00 (the table breaks)"));
		Props->GetFx()->GetCrowd()->PlayVoice(0x33, 1.f, false, true);
	}
	const float FallFrom = T->GetStandHeight();
	if (T->TopLocationBit() == 0x40)
	{
		NMTally::AddEndBits(0x40);
	}
	T->Break();
	Props->RebuildFaces();
	for (ANMWrestler* W : { this, Opponent.Get() })
	{
		if (W && W->Location == ENMLocation::Table && W->TableUnderMe() == T)
		{
			W->Location = ENMLocation::Floor;
			W->HeightLevel = ENMLocation::Floor;
			W->BaseZOffset = FallFrom;
			W->FallVel = -8.f;
		}
	}
	LastAction = TEXT("through the announce table!");
}

void ANMWrestler::StepFall()
{
	if (FallVel != 0.f || BaseZOffset > 0.f)
	{
		if (FallVel == 0.f)
		{
			return;
		}
		BaseZOffset = FMath::Max(0.f, BaseZOffset + FallVel);
		FallVel -= 4.f;
		if (BaseZOffset <= 0.f)
		{
			FallVel = 0.f;
		}
	}
}

bool ANMWrestler::TryAisleDraw(const FNMPadFrame& Pad, float CameraYawDeg)
{
	// Revenge's aisle draw: Z and the D-pad up the aisle, in an Aisle Weapon Draw's area, hands empty.
	if (!Props || HeldObject || Pad.Pressed != 0 || !Pad.IsHeld(ENMButton::Z) || Pad.Stick.Size() < Config->StickThreshold)
	{
		return false;
	}
	ANMAisleWeaponDraw* Spot = Props->FindAisleDraw(Ground);
	if (!Spot)
	{
		return false;
	}
	const FVector2D Up = Spot->AisleDirection();
	const FVector2D Stick = StickToWorld(Pad.Stick, CameraYawDeg).GetSafeNormal();
	if (FVector2D::DotProduct(Stick, Up) < FMath::Cos(PI / 8.f)
		|| FVector2D::DotProduct(YawVec(Facing), Up) < FMath::Cos(FMath::DegreesToRadians(Spot->FacingAngle)))
	{
		return false;
	}
	AisleSpot = Spot;
	AisleVel = Ground - PrevGround;
	StartObjectAction(EObjAction::AisleDraw);
	UE_LOG(LogTemp, Log, TEXT("NMWEAPON %s: off up the aisle (%s) from (%.0f, %.0f) at %.2f an update, spirit %.0f"), *Row.DisplayName, *Spot->GetName(),
		Ground.X, Ground.Y, AisleVel.Size(), Spirit);
	return true;
}

void ANMWrestler::StepAisleDraw(const FNMPadFrame& Pad)
{
	const ANMAisleWeaponDraw* Spot = AisleSpot.Get();
	if (!Spot)
	{
		ShowAfterAisle();
		SetState(ENMState::Idle);
		return;
	}
	if (ObjStep == 0)
	{
		Ground += AisleVel;
		Vel288 = AisleVel;
		const int32 Search = int32(ENMButton::A) | int32(ENMButton::B) | int32(ENMButton::L) | int32(ENMButton::R);
		if (!bAisleRolled && (Pad.Pressed & Search))
		{
			bAisleRolled = true;
			const int32 Chance = Spot->ChanceFor(Spirit);
			bAisleFound = FMath::RandRange(0, 999) <= Chance;
			UE_LOG(LogTemp, Log, TEXT("NMWEAPON %s: searches backstage, spirit %.0f, chance %d in 1000: %s"), *Row.DisplayName, Spirit, Chance,
				bAisleFound ? TEXT("found") : TEXT("nothing"));
		}
		if (++AisleTimer < Spot->RunOutUpdates)
		{
			return;
		}
		if (bAisleFound && Props)
		{
			const int32 Given = Props->OwnObjectFor(this);
			const int32 Type = Given >= 0 ? Given : Props->PickCrowdType();
			if (Type >= 0)
			{
				TakeObject(Props->SpawnObject(Type, this));
				if (HeldObject)
				{
					HeldObject->SetActorHiddenInGame(true);
				}
			}
			UE_LOG(LogTemp, Log, TEXT("NMWEAPON %s: the aisle (pools 0x%X) gives %s"), *Row.DisplayName, Props->CrowdPoolMask(),
				HeldObject ? *FString::Printf(TEXT("type %d, %s%s"), Type, *HeldObject->GetRow().WeaponName, Given >= 0 ? TEXT(" (his own)") : TEXT("")) : TEXT("nothing"));
		}
		Ground = Spot->OntoMiddleLine(Ground);
		PrevGround = Ground;
		const FVector2D Back = -Spot->AisleDirection();
		Facing = PrevFacing = VecYaw(Back);
		AisleVel = Back * RunSpeed();
		PlayAnim(BaseAnim("Run"), true, 1);
		ObjStep = 1;
		LastAction = HeldObject ? FString::Printf(TEXT("back down the aisle with a %s"), *HeldObject->GetRow().WeaponName) : TEXT("back down the aisle");
		return;
	}
	Ground += AisleVel;
	Vel288 = AisleVel;
	const float Inside = Spot->InsideStageEnd(Ground);
	if (bAisleHidden && Inside > 0.f)
	{
		ShowAfterAisle();
	}
	if (Inside > Spot->StopInside)
	{
		ShowAfterAisle();
		SetState(ENMState::Run);
		RunStep = 2;
		RunTarget = Facing;
		RunVel = AisleVel;
		RopeHits = 0;
		RunUnders = 0;
		RunRopesLeft = 0;
		LastAction = TEXT("run");
	}
}

void ANMWrestler::ShowAfterAisle()
{
	if (!bAisleHidden)
	{
		return;
	}
	bAisleHidden = false;
	SetActorHiddenInGame(false);
	if (HeldObject)
	{
		HeldObject->SetActorHiddenInGame(false);
	}
}

