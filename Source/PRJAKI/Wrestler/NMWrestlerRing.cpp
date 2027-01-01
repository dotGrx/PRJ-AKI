// A wrestler's game space is his ring's local frame.

#include "Wrestler/NMWrestler.h"

#include "Arena/NMRingActor.h"
#include "Arena/NMProps.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMWrestlerRing, Log, All);

namespace
{
	struct FFrameChange
	{
		NM::FRingFrame From, To;
		FVector2D Point(const FVector2D& P) const { return NM::Mirror(To.WorldToLocal(From.LocalToWorld(NM::Mirror(P)))); }
		FVector2D Dir(const FVector2D& D) const { return NM::Mirror(To.UnrotateDir(From.RotateDir(NM::Mirror(D)))); }
		float Yaw(float Y) const { return FRotator::NormalizeAxis(Y - From.YawDeg + To.YawDeg); }
	};
}

void ANMWrestler::SetRing(ANMRingActor* InRing)
{
	Ring = InRing;
	RingRopes = InRing;
	ExpressedIn = InRing;
}

void ANMWrestler::ExpressInRing(const ANMRingActor* To)
{
	if (To == ExpressedIn)
	{
		return;
	}
	FFrameChange C;
	C.From = ExpressedIn ? ExpressedIn->GetRingFrame() : NM::FRingFrame();
	C.To = To ? To->GetRingFrame() : NM::FRingFrame();
	ExpressedIn = To;
	Ground = C.Point(Ground);
	PrevGround = C.Point(PrevGround);
	BeginGround = C.Point(BeginGround);
	PosedPelvis = C.Point(PosedPelvis);
	PosedGround = C.Point(PosedGround);
	RebaseAnchor = C.Point(RebaseAnchor);
	SeatGround = C.Point(SeatGround);
	GroundTarget = C.Point(GroundTarget);
	DiveLanding = C.Point(DiveLanding);
	for (FVector2D& P : PathP)
	{
		P = C.Point(P);
	}
	for (FVector2D* D : { &SlideStep, &ClimbVel, &RunVel, &ApronSlide, &PullSlideStep, &CatchSlideStep, &BackSlide, &PostRamVel, &Vel288 })
	{
		*D = C.Dir(*D);
	}
	for (float* Y : { &PosedFacing, &Facing, &PrevFacing, &LockTargetFacing, &SeatFacing, &DiveFace, &RunTarget, &PickFacingTarget, &PinFacingTarget, &CornerBootYaw, &ObjTurnYaw })
	{
		*Y = C.Yaw(*Y);
	}
}

void ANMWrestler::UpdateRing(const TArray<TObjectPtr<ANMRingActor>>& Rings)
{
	if (Rings.Num() < 2 || Location != ENMLocation::Floor || !Ring
		|| !(State == ENMState::Idle || State == ENMState::Walk || State == ENMState::Run))
	{
		return;
	}
	// The nearer ring's rules apply, with 60 cm of hysteresis so nobody flickers between two rings on the middle line.
	NM::FRingScope Scope(Ring);
	const FVector2D World = NM::GameToDrawn(Ground);
	ANMRingActor* Best = Ring;
	float BestD = Ring->DistanceTo(World) - 60.f;
	for (ANMRingActor* R : Rings)
	{
		const float D = R->DistanceTo(World);
		if (R != Ring && D < BestD)
		{
			Best = R;
			BestD = D;
		}
	}
	if (Best == Ring)
	{
		return;
	}
	UE_LOG(LogNMWrestlerRing, Log, TEXT("NMRING %s: %s -> %s at world (%.0f, %.0f)"), *Row.DisplayName, *Ring->GetName(), *Best->GetName(), World.X, World.Y);
	if (RingRopes)
	{
		RingRopes->ReleaseWrestler(this);
	}
	ExpressInRing(Best);
	Ring = Best;
	RingRopes = Best;
	if (HeldObject)
	{
		HeldObject->SetRing(Best);
	}
}

FNMWrestlerScope::FNMWrestlerScope(const ANMWrestler* W, const TArray<TObjectPtr<ANMWrestler>>& All)
	: RingScope(W ? W->GetRing() : nullptr)
{
	const ANMRingActor* Mine = W ? W->GetRing() : nullptr;
	for (ANMWrestler* O : All)
	{
		if (O && O != W && O->GetRing() != Mine)
		{
			O->ExpressInRing(Mine);
			Moved.Add(O);
		}
	}
}

FNMWrestlerScope::~FNMWrestlerScope()
{
	for (ANMWrestler* O : Moved)
	{
		O->ExpressInRing(O->GetRing());
	}
}
