// Game space vs drawn space.

#include "Core/NMTypes.h"

#include "Components/SkeletalMeshComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "Arena/NMRingActor.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMDrawSpace, Log, All);

namespace
{
	const NM::FRingDims GDefaultRingDims;

	/** A backstage area's ring: none, so nothing is in the ring. */
	NM::FRingDims MakeAreaDims()
	{
		NM::FRingDims D;
		D.RopePlane = 0.f;
		D.RopeBandLow = D.RopeBandHigh = 0.f;
		D.RopeHeights[0] = D.RopeHeights[1] = D.RopeHeights[2] = 0.f;
		D.MatZ = 0.f;
		D.SkirtPlane = 0.f;
		D.FloorPost = 0.f;
		D.ApronInner = D.ApronOuter = D.ApronHalfAlong = D.ApronLine = D.ApronAlongMax = 0.f;
		for (FVector2D& P : D.Posts)
		{
			P *= 1.e6f / 230.f;
		}
		D.CornerStand = 0.f;
		D.FloorHalfX = 1.e5f;
		D.FloorMinZ = -1.e5f;
		D.FloorMaxZ = 1.e5f;
		D.AisleHalfX = 0.f;
		D.AisleMaxZ = 1.e5f;
		return D;
	}
	const NM::FRingDims GAreaDims = MakeAreaDims();
}

NM::FRingFrame NM::GRingFrame;
const NM::FRingDims* NM::GRingDims = &GDefaultRingDims;
ANMRingActor* NM::GActiveRing = nullptr;
int32 NM::GVenue = 0;
bool NM::GInArea = false;
NM::FRingFrame NM::GAreaFrame;
int32 NM::GMatchArena = 0;
bool NM::GWorldCollisionOff = false;

void NM::SetBaseRing(const ANMRingActor* Ring)
{
	GRingFrame = GInArea ? GAreaFrame : Ring ? Ring->GetRingFrame() : FRingFrame();
	GRingDims = GInArea ? &GAreaDims : Ring ? &Ring->GetDims() : &GDefaultRingDims;
	GActiveRing = const_cast<ANMRingActor*>(Ring);
}

void NM::SetVenue(int32 Venue, const FRingFrame& Frame)
{
	GVenue = Venue;
	GInArea = Venue >= 10;
	GAreaFrame = GInArea ? Frame : FRingFrame();
	SetBaseRing(GActiveRing);
	UE_LOG(LogNMDrawSpace, Log, TEXT("NMVENUE %d%s (frame at %.0f, %.0f, %.0f yaw %.0f)"), Venue, GInArea ? TEXT(" (backstage)") : TEXT(""), Frame.Origin.X, Frame.Origin.Y,
		Frame.Origin.Z, Frame.YawDeg);
}

NM::FRingFrame NM::FrameOf(const ANMRingActor* Ring)
{
	return GInArea ? GAreaFrame : Ring ? Ring->GetRingFrame() : FRingFrame();
}

NM::FRingScope::FRingScope(const ANMRingActor* Ring)
	: SavedFrame(GRingFrame), SavedDims(GRingDims), SavedRing(GActiveRing)
{
	GRingFrame = GInArea ? GAreaFrame : Ring ? Ring->GetRingFrame() : FRingFrame();
	GRingDims = GInArea ? &GAreaDims : Ring ? &Ring->GetDims() : &GDefaultRingDims;
	GActiveRing = const_cast<ANMRingActor*>(Ring);
}

NM::FRingScope::~FRingScope()
{
	GRingFrame = SavedFrame;
	GRingDims = SavedDims;
	GActiveRing = SavedRing;
}

bool NM::DrawSpace()
{
	static const bool bDrawn = []()
	{
		const bool bOld = FParse::Param(FCommandLine::Get(), TEXT("NMGameSpaceRender"));
		UE_LOG(LogNMDrawSpace, Log, TEXT("NMDRAWSPACE %s"), bOld ? TEXT("off (-NMGameSpaceRender: the logic's game space is shown directly, x mirrored vs NM)")
			: TEXT("on (presented in NM's drawn space: UE X = -NM x)"));
		return !bOld;
	}();
	return bDrawn;
}

bool NM::BoneGame(const USkeletalMeshComponent* Mesh, const TCHAR* Bone, FVector& Out)
{
	if (!Mesh || !Bone)
	{
		return false;
	}
	FName N(Bone);
	if (Mesh->GetBoneIndex(N) == INDEX_NONE)
	{
		N = FName(*FString(Bone).Replace(TEXT("."), TEXT("_")));
		if (Mesh->GetBoneIndex(N) == INDEX_NONE)
		{
			return false;
		}
	}
	Out = DrawnToGame(FVector(Mesh->GetBoneLocation(N)));
	return true;
}

FVector NM::BoneGame(const USkeletalMeshComponent* Mesh, const TCHAR* Bone)
{
	FVector P = FVector::ZeroVector;
	if (!BoneGame(Mesh, Bone, P) && Mesh)
	{
		P = DrawnToGame(Mesh->GetComponentLocation());
	}
	return P;
}
