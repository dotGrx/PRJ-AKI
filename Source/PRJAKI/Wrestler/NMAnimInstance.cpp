#include "Wrestler/NMAnimInstance.h"
#include "Wrestler/NMDefJamFaceTablesData.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "Algo/Find.h"
#include "Misc/Parse.h"
#include "HAL/IConsoleManager.h"
#include "Core/NMAssetIndex.h"

static TAutoConsoleVariable<int32> CVarFacePose(TEXT("nm.FacePose"), -1, TEXT("Probe: every Def Jam face shows this face pose (-1 off)"));
static TAutoConsoleVariable<int32> CVarFaceLips(TEXT("nm.FaceLips"), 0, TEXT("Probe: with nm.FacePose, this lip pose"));
static TAutoConsoleVariable<int32> CVarDefJamShoulders(TEXT("nm.DefJamShoulders"), 1,
	TEXT("Def Jam's collarbone turn on No Mercy / VPW2 clips (Docs/PRJAKI_DefJamShoulders.md): 1 on, 0 off (the clip's still collarbone)"));

namespace
{
	/**
	 * The shoulder and face-map tables as the animation workers read them. A worker must not load or rebuild them: the game thread makes
	 * an immutable copy when a table asset changes and a worker takes a reference under the lock.
	 */
	struct FDefJamPoseTables
	{
		TArray<TStaticArray<float, 7>> Side[2];
		TArray<int32> Brow, Mouth, LipMouth;
	};
	FCriticalSection GDefJamPoseLock;
	TSharedPtr<const FDefJamPoseTables, ESPMode::ThreadSafe> GDefJamPose;
	uint32 GDefJamPoseMade = MAX_uint32;

	void RefreshDefJamPoseTables()
	{
		check(IsInGameThread());
		if (GDefJamPoseMade == UNMTableAsset::Generation())
		{
			return;
		}
		TSharedRef<FDefJamPoseTables, ESPMode::ThreadSafe> T = MakeShared<FDefJamPoseTables, ESPMode::ThreadSafe>();
		if (const UNMDefJamShoulderData* D = UNMDefJamShoulderData::Get())
		{
			for (int32 S = 0; S < 2; ++S)
			{
				for (const FNMShoulderSample& X : S == 0 ? D->Left : D->Right)
				{
					TStaticArray<float, 7>& R = T->Side[S].AddDefaulted_GetRef();
					R[0] = X.ArmDirection.X; R[1] = X.ArmDirection.Y; R[2] = X.ArmDirection.Z;
					R[3] = X.CollarboneTurn.X; R[4] = X.CollarboneTurn.Y; R[5] = X.CollarboneTurn.Z; R[6] = X.CollarboneTurn.W;
				}
			}
		}
		if (const UNMFFNYFaceMapData* F = UNMFFNYFaceMapData::Get())
		{
			T->Brow = F->BrowByFacePose;
			T->Mouth = F->MouthByFacePose;
			T->LipMouth = F->MouthByLipPose;
		}
		GDefJamPoseMade = UNMTableAsset::Generation();
		FScopeLock Lock(&GDefJamPoseLock);
		GDefJamPose = T;
	}

	TSharedPtr<const FDefJamPoseTables, ESPMode::ThreadSafe> DefJamPoseTables()
	{
		FScopeLock Lock(&GDefJamPoseLock);
		return GDefJamPose;
	}

	bool HasStillCollarbones(const UAnimMontage* Montage)
	{
		if (!Montage)
		{
			return false;
		}
		const FString Name = Montage->GetName();
		return Name.Len() == 6 && Name.StartsWith(TEXT("A_")) && FParse::HexNumber(*Name.Mid(2)) < 0xB000;
	}

	FCompactPoseBoneIndex ShoulderBone(const FBoneContainer& Bones, const TCHAR* Base, const TCHAR* Side)
	{
		int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(*FString::Printf(TEXT("%s_%s"), Base, Side)));   // glTF's "." arrives as "_"
		if (MeshIndex == INDEX_NONE)
		{
			MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(*FString::Printf(TEXT("%s.%s"), Base, Side)));
		}
		return MeshIndex != INDEX_NONE ? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex)) : FCompactPoseBoneIndex(INDEX_NONE);
	}
}

UAnimMontage* NMMontages::Load(FName Name)
{
	return NMAssetIndex::Load<UAnimMontage>(NMAssetIndex::EKind::Montages, Name);
}

const UAnimSequence* NMMontages::Source(const UAnimMontage* Montage)
{
	if (!Montage || Montage->SlotAnimTracks.Num() == 0 || Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.Num() == 0)
	{
		return nullptr;
	}
	return Cast<UAnimSequence>(Montage->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference());
}

void UNMAnimInstance::PlayMontage(UAnimMontage* Montage, float StartTime, float BlendTime, bool bInNMCurve)
{
	if (Current.Montage && BlendTime > 0.f)
	{
		bNMCurve = bInNMCurve;
		BlendDuration = BlendTime;
		BlendElapsed = 0.f;
		++BlendSerial;
		FromCorrection = FTransform::Identity;
	}
	else
	{
		BlendDuration = 0.f;
	}
	Current.Montage = Montage;
	Current.Time = StartTime;
	RefreshFace();
}

void UNMAnimInstance::SetTime(float Time, float WrapAlpha, bool bWrapAnchored)
{
	Current.Time = Time;
	Current.WrapAlpha = WrapAlpha;
	Current.bWrapAnchored = bWrapAnchored;
}

void UNMAnimInstance::TickBlend(float DeltaSeconds)
{
	if (BlendDuration > 0.f)
	{
		BlendElapsed += DeltaSeconds;
		if (BlendElapsed >= BlendDuration)
		{
			BlendDuration = 0.f;
		}
	}
}

void UNMAnimInstance::SaveSnapshot(FNMAnimSnapshot& Out)
{
	Out.Current = Current;
	Out.BlendDuration = BlendDuration;
	Out.BlendElapsed = BlendElapsed;
	Out.bNMCurve = bNMCurve;
	Out.bHeadLook = bHeadLook;
	Out.HeadPitch = HeadPitch;
	Out.HeadYaw = HeadYaw;
	Out.FromCorrection = FromCorrection;
	const FNMAnimInstanceProxy& Proxy = GetProxyOnGameThread<FNMAnimInstanceProxy>();
	Out.bHasFrom = Proxy.bHasFrom;
	Out.FromPose = Proxy.FromPose;
	Out.LastPose = Proxy.LastPose;
}

void UNMAnimInstance::RestoreSnapshot(const FNMAnimSnapshot& In)
{
	Current = In.Current;
	BlendDuration = In.BlendDuration;
	BlendElapsed = In.BlendElapsed;
	bNMCurve = In.bNMCurve;
	bHeadLook = In.bHeadLook;
	HeadPitch = In.HeadPitch;
	HeadYaw = In.HeadYaw;
	FromCorrection = In.FromCorrection;
	RefreshFace();
	FNMAnimInstanceProxy& Proxy = GetProxyOnGameThread<FNMAnimInstanceProxy>();
	Proxy.bHasFrom = In.bHasFrom;
	Proxy.FromPose = In.FromPose;
	Proxy.LastPose = In.LastPose;
	Proxy.BlendSerial = BlendSerial;
}

FAnimInstanceProxy* UNMAnimInstance::CreateAnimInstanceProxy()
{
	return new FNMAnimInstanceProxy(this);
}

void UNMAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}

void FNMAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	RefreshDefJamPoseTables();   // the game thread: the workers read the copy it makes
	const UNMAnimInstance* Inst = CastChecked<UNMAnimInstance>(InAnimInstance);
	Current = Inst->Current;
	bHeadLook = Inst->bHeadLook;
	HeadPitch = Inst->HeadPitch;
	HeadYaw = Inst->HeadYaw;
	HandState = Inst->HandState;
	HandPoses = Inst->HandPoses;
	bDefJamFace = Inst->bDefJamFace;
	FacePoses = Inst->FacePoses;
	LipPoses = Inst->LipPoses;
	EyeClip = Inst->EyeClip;
	FaceKeys = Inst->FaceKeys;
	BrowPoses = Inst->BrowPoses;
	MouthPoses = Inst->MouthPoses;
	FaceMap = Inst->FaceMap;
	FFNYFaceClip = Inst->FFNYFaceClip;
	BrowKeys = Inst->BrowKeys;
	MouthKeys = Inst->MouthKeys;
	if (Inst->BlendSerial != BlendSerial)
	{
		BlendSerial = Inst->BlendSerial;
		FromPose = LastPose;
		bHasFrom = FromPose.Num() > 0;
		if (bHasFrom)
		{
			FromPose[0] = FromPose[0] * Inst->FromCorrection;
		}
	}
	if (Inst->BlendDuration > 0.f && bHasFrom)
	{
		const float T = FMath::Clamp(Inst->BlendElapsed / Inst->BlendDuration, 0.f, 1.f);
		if (Inst->bNMCurve)
		{
			// func_80012F48: old pose weight 0.75, 0.60, 0.45, 0.30, 0.15 on frames 0..4, made continuous in time.
			const float F = T * 5.f;
			BlendAlpha = F < 1.f ? 0.4f * F : FMath::Min(1.f, 0.25f + 0.15f * F);
		}
		else
		{
			BlendAlpha = T * T * T * (T * (T * 6.f - 15.f) + 10.f);
		}
	}
	else
	{
		BlendAlpha = 1.f;
		bHasFrom = false;
	}
}

static void SamplePose(const FNMAnimLayer& Layer, FPoseContext& Out)
{
	FAnimationPoseData Data(Out);
	const double Len = Layer.Montage->GetPlayLength();
	const FAnimTrack& Track = Layer.Montage->SlotAnimTracks[0].AnimTrack;
	Track.GetAnimationPose(Data, FAnimExtractContext(FMath::Clamp(double(Layer.Time), 0.0, Len), false));
	if (Layer.WrapAlpha > 0.f)
	{
		// A loop between its last frame and frame 0: interpolate like any neighbouring frames instead of holding the last one and cutting.
		FPoseContext First(Out);
		FAnimationPoseData FirstData(First);
		Track.GetAnimationPose(FirstData, FAnimExtractContext(0.0, false));
		const int32 NumBones = Out.Pose.GetNumBones();
		if (Layer.bWrapAnchored)
		{
			// The anchored restart moves the base so frame 0's pelvis lands on the last frame's. The whole body hangs off hips, so that's what moves.
			const FBoneContainer& Bones = Out.Pose.GetBoneContainer();
			const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(TEXT("pelvis"));
			const FCompactPoseBoneIndex Pelvis = MeshIndex != INDEX_NONE ? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex)) : FCompactPoseBoneIndex(INDEX_NONE);
			if (Pelvis.IsValid())
			{
				const auto PelvisComponent = [&](const FCompactPose& Pose, FCompactPoseBoneIndex& OutTop)
				{
					FTransform T = FTransform::Identity;
					for (FCompactPoseBoneIndex B = Pelvis; B.GetInt() != 0; B = Bones.GetParentBoneIndex(B))
					{
						T = T * Pose[B];
						OutTop = B;
					}
					return T;
				};
				FCompactPoseBoneIndex Top = Pelvis;
				FVector D = PelvisComponent(Out.Pose, Top).GetTranslation() - PelvisComponent(First.Pose, Top).GetTranslation();
				D.Z = 0.f;
				First.Pose[Top].AddToTranslation(D);
			}
		}
		for (int32 i = 0; i < NumBones; ++i)
		{
			const FCompactPoseBoneIndex B(i);
			FTransform T;
			T.Blend(Out.Pose[B], First.Pose[B], Layer.WrapAlpha);
			T.NormalizeRotation();
			Out.Pose[B] = T;
		}
	}
	// The root stays at the actor; ground placement is the logic's job.
	Out.Pose[FCompactPoseBoneIndex(0)] = FTransform::Identity;
}

bool FNMAnimInstanceProxy::Evaluate(FPoseContext& Output)
{
	if (!Current.Montage || Current.Montage->SlotAnimTracks.Num() == 0)
	{
		Output.ResetToRefPose();
		return true;
	}
	const int32 NumBones = Output.Pose.GetNumBones();
	const bool bShoulders = HasStillCollarbones(Current.Montage) && CVarDefJamShoulders.GetValueOnAnyThread() != 0;
	if (!bHasFrom || BlendAlpha >= 1.f || FromPose.Num() != NumBones)
	{
		SamplePose(Current, Output);
		if (bShoulders)
		{
			ApplyDefJamShoulders(Output);
		}
	}
	else
	{
		FPoseContext From(Output);
		FPoseContext To(Output);
		for (int32 i = 0; i < NumBones; ++i)
		{
			From.Pose[FCompactPoseBoneIndex(i)] = FromPose[i];
		}
		From.Curve.InitFrom(Output.Curve);
		SamplePose(Current, To);
		if (bShoulders)
		{
			ApplyDefJamShoulders(To);   // before the crossfade: the shown pose it starts from has its own collarbones already
		}
		// Blend in component space, as No Mercy does: a local-space blend between two facings 160 deg apart would swing the body through an arc.
		const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
		TArray<FTransform, TInlineAllocator<64>> CSFrom, CSTo, CSOut;
		CSFrom.SetNum(NumBones);
		CSTo.SetNum(NumBones);
		CSOut.SetNum(NumBones);
		for (int32 i = 0; i < NumBones; ++i)
		{
			const FCompactPoseBoneIndex B(i);
			const FCompactPoseBoneIndex P = Bones.GetParentBoneIndex(B);
			CSFrom[i] = P.IsValid() ? From.Pose[B] * CSFrom[P.GetInt()] : From.Pose[B];
			CSTo[i] = P.IsValid() ? To.Pose[B] * CSTo[P.GetInt()] : To.Pose[B];
			CSOut[i].Blend(CSFrom[i], CSTo[i], BlendAlpha);
			Output.Pose[B] = P.IsValid() ? CSOut[i].GetRelativeTransform(CSOut[P.GetInt()]) : CSOut[i];
			Output.Pose[B].NormalizeRotation();
		}
		Output.Curve.CopyFrom(To.Curve);
	}
	if (bHeadLook)
	{
		ApplyHeadLook(Output);
	}
	ApplyHandPose(Output);
	ApplyDefJamFace(Output);
	LastPose.SetNumUninitialized(NumBones);
	for (int32 i = 0; i < NumBones; ++i)
	{
		LastPose[i] = Output.Pose[FCompactPoseBoneIndex(i)];
	}
	return true;
}

namespace
{
	constexpr int32 GHandPoseStates[] = { 7 };
	const TCHAR* const GHandPoseAnim = TEXT("A_FFF0");

	bool HasHandPose(int32 State)
	{
		return Algo::Find(GHandPoseStates, State) != nullptr;
	}
}

void UNMAnimInstance::SetHandState(int32 State)
{
	HandState = State;
	if (HasHandPose(State) && !HandPoses)
	{
		HandPoses = NMMontages::Load(GHandPoseAnim);
		UE_CLOG(!HandPoses, LogTemp, Warning, TEXT("NMHANDS no %s montage: the finger poses of NM's hand states are off (Scripts/prjaki_def_jam_move.py)"), GHandPoseAnim);
	}
}

void FNMAnimInstanceProxy::ApplyHandPose(FPoseContext& Output) const
{
	if (!HasHandPose(HandState) || !HandPoses || HandPoses->SlotAnimTracks.Num() == 0 || !Current.Montage)
	{
		return;
	}
	const FString Name = Current.Montage->GetName();
	if (Name.StartsWith(TEXT("A_")) && FParse::HexNumber(*Name.Mid(2)) >= 0xC000)
	{
		return;
	}
	FPoseContext Pose(Output);
	FAnimationPoseData Data(Pose);
	HandPoses->SlotAnimTracks[0].AnimTrack.GetAnimationPose(Data, FAnimExtractContext(FMath::Min(double(HandState) / 30.0, double(HandPoses->GetPlayLength())), false));
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	static const TCHAR* const Fingers[] = { TEXT("index1"), TEXT("index2"), TEXT("middle1"), TEXT("middle2"), TEXT("ring1"), TEXT("ring2"),
		TEXT("pinky1"), TEXT("pinky2"), TEXT("thumb0"), TEXT("thumb1"), TEXT("thumb2") };
	for (const TCHAR* Side : { TEXT("L"), TEXT("R") })
	{
		for (const TCHAR* Finger : Fingers)
		{
			int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(*FString::Printf(TEXT("%s.%s"), Finger, Side)));
			if (MeshIndex == INDEX_NONE)
			{
				MeshIndex = Bones.GetPoseBoneIndexForBoneName(FName(*FString::Printf(TEXT("%s_%s"), Finger, Side)));
			}
			if (MeshIndex == INDEX_NONE)
			{
				continue;
			}
			const FCompactPoseBoneIndex B = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
			if (B.IsValid())
			{
				Output.Pose[B].SetRotation(Pose.Pose[B].GetRotation());
			}
		}
	}
}

void FNMAnimInstanceProxy::ApplyDefJamShoulders(FPoseContext& Pose)
{
	const TSharedPtr<const FDefJamPoseTables, ESPMode::ThreadSafe> PoseTables = DefJamPoseTables();
	const FBoneContainer& Bones = Pose.Pose.GetBoneContainer();
	for (int32 S = 0; S < 2; ++S)
	{
		const TCHAR* Side = S == 0 ? TEXT("L") : TEXT("R");
		const FCompactPoseBoneIndex Frame = ShoulderBone(Bones, TEXT("shoulder_frame"), Side), Clavicle = ShoulderBone(Bones, TEXT("clavicle"), Side);
		const FCompactPoseBoneIndex UpperArm = ShoulderBone(Bones, TEXT("upper_arm"), Side), Forearm = ShoulderBone(Bones, TEXT("forearm"), Side);
		if (!Frame.IsValid() || !Clavicle.IsValid() || !UpperArm.IsValid() || !Forearm.IsValid() || Bones.GetParentBoneIndex(Clavicle) != Frame
			|| Bones.GetParentBoneIndex(UpperArm) != Clavicle || Bones.GetParentBoneIndex(Forearm) != UpperArm)
		{
			continue;
		}
		const FTransform& FrameLocal = Pose.Pose[Frame];
		const FTransform ClavicleChest = Pose.Pose[Clavicle] * FrameLocal;
		const FTransform UpperArmChest = Pose.Pose[UpperArm] * ClavicleChest;
		const FVector Arm = (Pose.Pose[Forearm] * UpperArmChest).GetLocation() - UpperArmChest.GetLocation();
		const FVector Dir = Arm.GetSafeNormal();
		if (Dir.IsNearlyZero())
		{
			continue;
		}
		// Def Jam's mean turn for an arm pointing there, weighted by a 12-degree kernel.
		FQuat4f Sum(0.f, 0.f, 0.f, 0.f), First(0.f, 0.f, 0.f, 1.f);
		bool bFirst = true;
		float Total = 0.f;
		static const TArray<TStaticArray<float, 7>> NoGrid;
		const TArray<TStaticArray<float, 7>>& Grid = PoseTables ? PoseTables->Side[S] : NoGrid;
		for (int32 G = 0; G < Grid.Num(); ++G)
		{
			const float* Row = Grid[G].GetData();
			const float Cos = FMath::Clamp(float(Dir.X) * Row[0] + float(Dir.Y) * Row[1] + float(Dir.Z) * Row[2], -1.f, 1.f);
			if (Cos < 0.8f)
			{
				continue;
			}
			const float A = FMath::Acos(Cos) / FMath::DegreesToRadians(12.f);
			const float W = FMath::Exp(-0.5f * A * A);
			FQuat4f Q(Row[3], Row[4], Row[5], Row[6]);
			if (bFirst)
			{
				First = Q;
				bFirst = false;
			}
			else if ((Q | First) < 0.f)
			{
				Q = Q * -1.f;   // the same hemisphere, so the weighted sum doesn't cancel
			}
			Sum = Sum + Q * W;
			Total += W;
		}
		if (Total <= KINDA_SMALL_NUMBER)
		{
			continue;
		}
		Sum.Normalize();
		const FTransform NewClavicleChest(ClavicleChest.GetRotation() * FQuat(Sum), ClavicleChest.GetLocation());
		Pose.Pose[Clavicle] = NewClavicleChest.GetRelativeTransform(FrameLocal);
		Pose.Pose[Clavicle].NormalizeRotation();
		Pose.Pose[UpperArm] = UpperArmChest.GetRelativeTransform(NewClavicleChest);
		Pose.Pose[UpperArm].NormalizeRotation();
	}
}

void FNMAnimInstanceProxy::ApplyHeadLook(FPoseContext& Output) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(TEXT("head"));
	if (MeshIndex == INDEX_NONE)
	{
		return;
	}
	const FCompactPoseBoneIndex Head = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	if (!Head.IsValid())
	{
		return;
	}
	TArray<FCompactPoseBoneIndex, TInlineAllocator<8>> Chain;
	for (FCompactPoseBoneIndex B = Head; B.IsValid(); B = Bones.GetParentBoneIndex(B))
	{
		Chain.Insert(B, 0);
	}
	FTransform CS = FTransform::Identity, RefCS = FTransform::Identity, ParentCS = FTransform::Identity;
	for (const FCompactPoseBoneIndex B : Chain)
	{
		if (B == Head)
		{
			ParentCS = CS;
		}
		CS = Output.Pose[B] * CS;
		RefCS = Bones.GetRefPoseTransform(B) * RefCS;
	}
	// The character faces -Y in component space: pitch turns about -X, yaw about +Z.
	const FQuat Look = FQuat(FVector::UpVector, FMath::DegreesToRadians(HeadYaw)) * FQuat(FVector(-1.f, 0.f, 0.f), FMath::DegreesToRadians(HeadPitch));
	// No Mercy's anims' upright head is the bind head turned 180 deg about up.
	const FQuat Upright = FQuat(FVector::UpVector, PI) * RefCS.GetRotation();
	static int32 DebugCount = 0;
	if (DebugCount < 6 && FParse::Param(FCommandLine::Get(), TEXT("NMLogHead")))
	{
		++DebugCount;
		const FQuat A = CS.GetRotation(), R = RefCS.GetRotation();
		UE_LOG(LogTemp, Log, TEXT("NMHEAD anim fwd %s up %s | ref fwd %s up %s | angle %.1f | chain %d root ref %s"),
			*A.GetForwardVector().ToCompactString(), *A.GetUpVector().ToCompactString(), *R.GetForwardVector().ToCompactString(),
			*R.GetUpVector().ToCompactString(), FMath::RadiansToDegrees(A.AngularDistance(Upright)), Chain.Num(),
			*Bones.GetRefPoseTransform(Chain[0]).ToString());
	}
	FTransform NewHead = CS;
	NewHead.SetRotation(Look * Upright);
	Output.Pose[Head] = NewHead.GetRelativeTransform(ParentCS);
	Output.Pose[Head].NormalizeRotation();
}


namespace
{
	const TCHAR* const GFaceBones[] = { TEXT("face_nose"), TEXT("face_mouth_L"), TEXT("face_mouth_R"), TEXT("face_lip"), TEXT("face_brow"), TEXT("face_lids"),
		TEXT("face_jaw"), TEXT("face_eye_L"), TEXT("face_eye_R") };
	constexpr int32 GFaceBoneCount = UE_ARRAY_COUNT(GFaceBones);
	constexpr int32 GLipBones[] = { 1, 2, 3, 6 };
	constexpr int32 GEyeBones[] = { 7, 8 };
	constexpr int32 GFacePoseCount = 11, GLipPoseCount = 12;
	const TCHAR* const GFaceAnim = TEXT("A_FFF1");
	const TCHAR* const GLipAnim = TEXT("A_FFF2");
	constexpr double GFaceMix = 0.6;

	/** FUN_001b7020: as the game's, it takes non-unit quaternions and doesn't normalise the result. */
	FQuat GameSlerp(double Alpha, const FQuat& A, FQuat B)
	{
		double D = A.X * B.X + A.Y * B.Y + A.Z * B.Z + A.W * B.W;
		if (D < 0.0)
		{
			B = FQuat(-B.X, -B.Y, -B.Z, -B.W);
			D = -D;
		}
		double WA = Alpha, WB = 1.0 - Alpha;
		if (1.0 - D > 1e-3)
		{
			const double Th = FMath::Acos(FMath::Min(1.0, D));
			const double S = FMath::Sin(Th);
			WB = FMath::Sin(Th * (1.0 - Alpha)) / S;
			WA = FMath::Sin(Th * Alpha) / S;
		}
		return FQuat(A.X * WA + B.X * WB, A.Y * WA + B.Y * WB, A.Z * WA + B.Z * WB, A.W * WA + B.W * WB);
	}

	void PickFaceKeys(const TArray<FNMFaceKey>& Keys, bool bLips, double T, int32& OutA, int32& OutB, double& OutW)
	{
		const int32 N = Keys.Num();
		OutA = 0;
		OutB = N - 1;
		for (int32 i = 0; i < N; ++i)
		{
			if ((bLips ? Keys[i].Lips : Keys[i].Face) != 0 && Keys[i].Time <= T)
			{
				OutA = i;
			}
		}
		for (int32 i = N - 1; i >= 0; --i)
		{
			if ((bLips ? Keys[i].Lips : Keys[i].Face) != 0 && T <= Keys[i].Time)
			{
				OutB = i;
			}
		}
		const double Span = double(Keys[OutB].Time) - double(Keys[OutA].Time);
		OutW = OutA != OutB && FMath::Abs(Span) > 1e-6 ? 1.0 - (T - double(Keys[OutA].Time)) / Span : 1.0;
	}

	void SampleFaceBones(const UAnimMontage* Montage, double Time, const FPoseContext& Like, const FCompactPoseBoneIndex (&Index)[GFaceBoneCount], FQuat* Out)
	{
		FPoseContext Pose(Like);
		FAnimationPoseData Data(Pose);
		Montage->SlotAnimTracks[0].AnimTrack.GetAnimationPose(Data, FAnimExtractContext(FMath::Clamp(Time, 0.0, double(Montage->GetPlayLength())), false));
		for (int32 i = 0; i < GFaceBoneCount; ++i)
		{
			Out[i] = Index[i].IsValid() ? Pose.Pose[Index[i]].GetRotation() : FQuat::Identity;
		}
	}
}

void UNMAnimInstance::SetDefJamFace(bool bOn)
{
	static bool bForceRead = false;
	if (!bForceRead)
	{
		bForceRead = true;
		FString Arg;
		if (FParse::Value(FCommandLine::Get(), TEXT("NMFacePose="), Arg))
		{
			FString F, L;
			if (!Arg.Split(TEXT(","), &F, &L))
			{
				F = Arg;
			}
			CVarFacePose->Set(FCString::Atoi(*F));
			CVarFaceLips->Set(FCString::Atoi(*L));
		}
	}
	bDefJamFace = bOn;
	if (bOn && !FacePoses)
	{
		FacePoses = NMMontages::Load(GFaceAnim);
		LipPoses = NMMontages::Load(GLipAnim);
		UE_CLOG(!FacePoses || !LipPoses, LogTemp, Warning, TEXT("NMFACE no %s / %s montage: Def Jam's face is off (Scripts/prjaki_def_jam_face.py, PRJAKI_ONLY=defjamfaces)"), GFaceAnim, GLipAnim);
	}
	if (bOn && !BrowPoses)
	{
		BrowPoses = NMMontages::Load(TEXT("A_FFF3"));
		MouthPoses = NMMontages::Load(TEXT("A_FFF4"));
		FaceMap = NMMontages::Load(TEXT("A_FFF5"));
	}
	RefreshFace();
}

void UNMAnimInstance::RefreshFace()
{
	FaceKeys.Reset();
	EyeClip = nullptr;
	BrowKeys.Reset();
	MouthKeys.Reset();
	FFNYFaceClip = nullptr;
	if (!bDefJamFace || !Current.Montage)
	{
		return;
	}
	int32 Eye = -1;
	NMNotifies::DefJamFace(Current.Montage, FaceKeys, Eye);
	if (Eye >= 0)
	{
		EyeClip = NMMontages::Load(FName(*FString::Printf(TEXT("A_%04X"), 0xFE00 + Eye)));
		UE_CLOG(!EyeClip, LogTemp, Warning, TEXT("NMFACE %s: no eye clip A_%04X"), *Current.Montage->GetName(), 0xFE00 + Eye);
	}
	int32 Clip = -1;
	NMNotifies::FFNYFace(Current.Montage, BrowKeys, MouthKeys, Clip);
	if (Clip >= 0)
	{
		FFNYFaceClip = NMMontages::Load(FName(*FString::Printf(TEXT("A_%04X"), 0xFC00 + Clip)));
		UE_CLOG(!FFNYFaceClip, LogTemp, Warning, TEXT("NMFACE %s: no Fight for NY face clip A_%04X"), *Current.Montage->GetName(), 0xFC00 + Clip);
	}
}

namespace
{
	int32 FFNYMapPick(int32 Which, int32 Pose)
	{
		const TSharedPtr<const FDefJamPoseTables, ESPMode::ThreadSafe> T = DefJamPoseTables();
		const TArray<int32>* L = !T ? nullptr : Which == 0 ? &T->Brow : Which == 1 ? &T->Mouth : &T->LipMouth;
		return L && L->IsValidIndex(Pose) ? (*L)[Pose] : 0;
	}
	int32 GFFNYMapBrowOf(int32 P) { return FFNYMapPick(0, P); }
	int32 GFFNYMapMouthOf(int32 P) { return FFNYMapPick(1, P); }
	int32 GFFNYLipMouthOf(int32 P) { return FFNYMapPick(2, P); }

	const TCHAR* const GFFNYBones[] = { TEXT("ffny_JAW"), TEXT("ffny_BotLip"), TEXT("ffny_L_Lip"), TEXT("ffny_R_Lip"), TEXT("ffny_Sneer"),
		TEXT("ffny_Squint"), TEXT("ffny_L_Brow"), TEXT("ffny_R_Brow"), TEXT("ffny_Blink"), TEXT("ffny_L_Eye"), TEXT("ffny_R_Eye") };
	constexpr int32 GFFNYBoneCount = UE_ARRAY_COUNT(GFFNYBones);
	enum : int32 { FJaw = 0, FBotLip, FLLip, FRLip, FSneer, FSquint, FLBrow, FRBrow, FBlink, FLEye, FREye };
	constexpr int32 GFFNYBrowBones[] = { FSquint, FLBrow, FRBrow };
	constexpr int32 GFFNYMouthBones[] = { FRLip, FLLip, FBotLip, FSneer };
	constexpr int32 GFFNYClipBones[] = { FJaw, FBlink, FLEye, FREye };
	constexpr int32 GFFNYBrowPoses = 13, GFFNYMouthPoses = 15, GFFNYMapFrames = 23;

	FQuat NLerp(const FQuat& A, FQuat B, double W)
	{
		if ((A | B) < 0.0)
		{
			B = FQuat(-B.X, -B.Y, -B.Z, -B.W);
		}
		return FQuat(A.X + (B.X - A.X) * W, A.Y + (B.Y - A.Y) * W, A.Z + (B.Z - A.Z) * W, A.W + (B.W - A.W) * W).GetNormalized();
	}

	double SmoothStep01(double F)
	{
		F = FMath::Clamp(F, 0.0, 1.0);
		return F * F * (3.0 - 2.0 * F);
	}

	/** FUN_0020b2a0: the last key at or before T and the smoothstep weight toward the next. */
	void PickTrack(const TArray<FNMFFNYFaceKey>& Keys, double T, int32& OutA, int32& OutB, double& OutW)
	{
		const int32 N = Keys.Num();
		OutA = OutB = 0;
		OutW = 0.0;
		if (N == 0 || T <= Keys[0].Time)
		{
			return;
		}
		if (T >= Keys[N - 1].Time)
		{
			OutA = OutB = N - 1;
			return;
		}
		int32 I = 0;
		while (I + 1 < N && Keys[I + 1].Time <= T)
		{
			++I;
		}
		OutA = I;
		OutB = FMath::Min(I + 1, N - 1);
		const double Span = double(Keys[OutB].Time) - double(Keys[OutA].Time);
		OutW = Span > 1e-6 ? SmoothStep01((T - double(Keys[OutA].Time)) / Span) : 0.0;
	}

	void SampleFFNYBones(const UAnimMontage* Montage, double Time, const FPoseContext& Like, const FCompactPoseBoneIndex (&Index)[GFFNYBoneCount], FQuat* OutQ,
		FVector* OutT)
	{
		FPoseContext Pose(Like);
		FAnimationPoseData Data(Pose);
		Montage->SlotAnimTracks[0].AnimTrack.GetAnimationPose(Data, FAnimExtractContext(FMath::Clamp(Time, 0.0, double(Montage->GetPlayLength())), false));
		for (int32 i = 0; i < GFFNYBoneCount; ++i)
		{
			OutQ[i] = Index[i].IsValid() ? Pose.Pose[Index[i]].GetRotation() : FQuat::Identity;
			if (OutT)
			{
				OutT[i] = Index[i].IsValid() ? Pose.Pose[Index[i]].GetTranslation() : FVector::ZeroVector;
			}
		}
	}
}

bool FNMAnimInstanceProxy::ApplyFFNYFace(FPoseContext& Output)
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	FCompactPoseBoneIndex Index[GFFNYBoneCount] = { FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE),
		FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE),
		FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) };
	uint32 Found = 0;
	for (int32 i = 0; i < GFFNYBoneCount; ++i)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(GFFNYBones[i]);
		if (MeshIndex != INDEX_NONE)
		{
			Index[i] = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
			Found |= Index[i].IsValid() ? 1u << i : 0u;
		}
	}
	if (!(Found & 1u) || !BrowPoses || !MouthPoses || !FaceMap || BrowPoses->SlotAnimTracks.Num() == 0 || MouthPoses->SlotAnimTracks.Num() == 0
		|| FaceMap->SlotAnimTracks.Num() == 0)
	{
		return false;
	}
	if (BrowLibrary.Num() != GFFNYBrowPoses * GFFNYBoneCount || FFNYLibraryBones != Found)
	{
		BrowLibrary.SetNum(GFFNYBrowPoses * GFFNYBoneCount);
		for (int32 P = 0; P < GFFNYBrowPoses; ++P)
		{
			SampleFFNYBones(BrowPoses, P / 30.0, Output, Index, &BrowLibrary[P * GFFNYBoneCount], nullptr);
		}
		MouthLibrary.SetNum(GFFNYMouthPoses * GFFNYBoneCount);
		MouthMoves.SetNum(GFFNYMouthPoses * GFFNYBoneCount);
		for (int32 P = 0; P < GFFNYMouthPoses; ++P)
		{
			SampleFFNYBones(MouthPoses, P / 30.0, Output, Index, &MouthLibrary[P * GFFNYBoneCount], &MouthMoves[P * GFFNYBoneCount]);
		}
		MapLibrary.SetNum(GFFNYMapFrames * GFFNYBoneCount);
		for (int32 P = 0; P < GFFNYMapFrames; ++P)
		{
			SampleFFNYBones(FaceMap, P / 30.0, Output, Index, &MapLibrary[P * GFFNYBoneCount], nullptr);
		}
		FFNYLibraryBones = Found;
	}
	const auto Brow = [this](int32 P, int32 B) { return BrowLibrary[FMath::Clamp(P, 0, GFFNYBrowPoses - 1) * GFFNYBoneCount + B]; };
	const auto Mouth = [this](int32 P, int32 B) { return MouthLibrary[FMath::Clamp(P, 0, GFFNYMouthPoses - 1) * GFFNYBoneCount + B]; };
	const auto Move = [this](int32 P, int32 B) { return MouthMoves[FMath::Clamp(P, 0, GFFNYMouthPoses - 1) * GFFNYBoneCount + B]; };
	const auto Map = [this](int32 F, int32 B) { return MapLibrary[FMath::Clamp(F, 0, GFFNYMapFrames - 1) * GFFNYBoneCount + B]; };

	FQuat Q[GFFNYBoneCount];
	FVector Tr[GFFNYBoneCount];
	for (int32 i = 0; i < GFFNYBoneCount; ++i)
	{
		Q[i] = Mouth(0, i);
		Tr[i] = Move(0, i);
	}
	for (const int32 B : GFFNYBrowBones)
	{
		Q[B] = Brow(0, B);
	}
	Q[FJaw] = Map(0, FJaw);
	Q[FBlink] = Map(0, FBlink);

	const double T = Current.Time;
	const int32 ForceFace = CVarFacePose.GetValueOnAnyThread(), ForceLips = CVarFaceLips.GetValueOnAnyThread();
	static const bool bLogFace = FParse::Param(FCommandLine::Get(), TEXT("NMLogFace"));
	if (ForceFace < 0 && (BrowKeys.Num() > 0 || MouthKeys.Num() > 0))
	{
		int32 A, B;
		double W;
		if (BrowKeys.Num() > 0)
		{
			PickTrack(BrowKeys, T, A, B, W);
			for (const int32 Bn : GFFNYBrowBones)
			{
				Q[Bn] = NLerp(Brow(BrowKeys[A].Pose, Bn), Brow(BrowKeys[B].Pose, Bn), W);
			}
		}
		if (MouthKeys.Num() > 0)
		{
			PickTrack(MouthKeys, T, A, B, W);
			for (const int32 Bn : GFFNYMouthBones)
			{
				Q[Bn] = NLerp(Mouth(MouthKeys[A].Pose, Bn), Mouth(MouthKeys[B].Pose, Bn), W);
				Tr[Bn] = FMath::Lerp(Move(MouthKeys[A].Pose, Bn), Move(MouthKeys[B].Pose, Bn), W);
			}
			if (bLogFace && (A != LoggedA || B != LoggedB || Current.Montage != LoggedMontage))
			{
				LoggedA = A;
				LoggedB = B;
				LoggedMontage = Current.Montage;
				UE_LOG(LogTemp, Log, TEXT("NMFACE FFNY %s t %.3f mouth keys %d (%.3f pose %d) .. %d (%.3f pose %d) w %.2f, %d brow keys, clip %s"), *Current.Montage->GetName(), T,
					A, MouthKeys[A].Time, MouthKeys[A].Pose, B, MouthKeys[B].Time, MouthKeys[B].Pose, W, BrowKeys.Num(), *GetNameSafe(FFNYFaceClip));
			}
		}
		if (FFNYFaceClip && FFNYFaceClip->SlotAnimTracks.Num() > 0)
		{
			FQuat C[GFFNYBoneCount];
			SampleFFNYBones(FFNYFaceClip, T, Output, Index, C, nullptr);
			for (const int32 Bn : GFFNYClipBones)
			{
				Q[Bn] = C[Bn];
			}
		}
	}
	else
	{
		// Only Def Jam Face keys: picked as Vendetta picks them, each pose mapped to the Fight for NY keys.
		TArray<FNMFaceKey> Forced;
		if (ForceFace >= 0)
		{
			FNMFaceKey& K = Forced.AddDefaulted_GetRef();
			K.Face = uint8(ForceFace);
			K.Lips = uint8(ForceLips);
		}
		const TArray<FNMFaceKey>& Keys = ForceFace >= 0 ? Forced : FaceKeys;
		const double TK = ForceFace >= 0 ? 0.0 : T;
		if (Keys.Num() > 0)
		{
			int32 A, B;
			double W;
			PickFaceKeys(Keys, false, TK, A, B, W);
			const double F = 1.0 - W, S = SmoothStep01(F);
			const int32 PA = FMath::Clamp<int32>(Keys[A].Face, 0, 10), PB = FMath::Clamp<int32>(Keys[B].Face, 0, 10);
			for (const int32 Bn : GFFNYBrowBones)
			{
				Q[Bn] = NLerp(Brow(GFFNYMapBrowOf(PA), Bn), Brow(GFFNYMapBrowOf(PB), Bn), S);
			}
			for (const int32 Bn : GFFNYMouthBones)
			{
				Q[Bn] = NLerp(Mouth(GFFNYMapMouthOf(PA), Bn), Mouth(GFFNYMapMouthOf(PB), Bn), S);
				Tr[Bn] = FMath::Lerp(Move(GFFNYMapMouthOf(PA), Bn), Move(GFFNYMapMouthOf(PB), Bn), S);
			}
			Q[FJaw] = NLerp(Map(PA, FJaw), Map(PB, FJaw), F);
			Q[FBlink] = NLerp(Map(PA, FBlink), Map(PB, FBlink), F);
			if (bLogFace && (A != LoggedA || B != LoggedB || Current.Montage != LoggedMontage))
			{
				LoggedA = A;
				LoggedB = B;
				LoggedMontage = Current.Montage;
				UE_LOG(LogTemp, Log, TEXT("NMFACE FFNY-map %s t %.3f keys %d (face %d) .. %d (face %d) w %.2f -> brow %d..%d mouth %d..%d"), *GetNameSafe(Current.Montage), TK,
					A, Keys[A].Face, B, Keys[B].Face, W, GFFNYMapBrowOf(PA), GFFNYMapBrowOf(PB), GFFNYMapMouthOf(PA), GFFNYMapMouthOf(PB));
			}
			PickFaceKeys(Keys, true, TK, A, B, W);
			if (Keys[A].Lips != 0 && Keys[B].Lips != 0)
			{
				const int32 LA = FMath::Clamp<int32>(Keys[A].Lips, 0, 11), LB = FMath::Clamp<int32>(Keys[B].Lips, 0, 11);
				const double LF = 1.0 - W, LS = SmoothStep01(LF);
				for (const int32 Bn : GFFNYMouthBones)
				{
					Q[Bn] = NLerp(Mouth(GFFNYLipMouthOf(LA), Bn), Mouth(GFFNYLipMouthOf(LB), Bn), LS);
					Tr[Bn] = FMath::Lerp(Move(GFFNYLipMouthOf(LA), Bn), Move(GFFNYLipMouthOf(LB), Bn), LS);
				}
				Q[FJaw] = NLerp(Map(11 + LA, FJaw), Map(11 + LB, FJaw), LF);
			}
		}
	}
	if (bLogFace)
	{
		const float Jaw = float(FMath::RadiansToDegrees(Q[FJaw].AngularDistance(Map(0, FJaw)))), Lid = float(FMath::RadiansToDegrees(Q[FBlink].AngularDistance(Map(0, FBlink))));
		if (FMath::Abs(Jaw - LoggedJaw) >= 1.f || FMath::Abs(Lid - LoggedLid) >= 1.f)
		{
			LoggedJaw = Jaw;
			LoggedLid = Lid;
			UE_LOG(LogTemp, Log, TEXT("NMFACE FFNY %s t %.3f JAW %.1f deg, Blink %.1f deg (forced %d / %d)"), *GetNameSafe(Current.Montage), T, Jaw, Lid, ForceFace, ForceLips);
		}
	}
	for (int32 i = 0; i < GFFNYBoneCount; ++i)
	{
		if (Index[i].IsValid())
		{
			Output.Pose[Index[i]].SetRotation(Q[i]);
			if (i == FLLip || i == FRLip)
			{
				Output.Pose[Index[i]].SetTranslation(Tr[i]);
			}
		}
	}
	return true;
}

void FNMAnimInstanceProxy::ApplyDefJamFace(FPoseContext& Output)
{
	if (bDefJamFace && ApplyFFNYFace(Output))
	{
		return;
	}
	if (!bDefJamFace || !FacePoses || FacePoses->SlotAnimTracks.Num() == 0)
	{
		return;
	}
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	FCompactPoseBoneIndex Index[GFaceBoneCount] = { FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE),
		FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE),
		FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE) };
	uint32 Found = 0;
	for (int32 i = 0; i < GFaceBoneCount; ++i)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(GFaceBones[i]);
		if (MeshIndex != INDEX_NONE)
		{
			Index[i] = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
			Found |= Index[i].IsValid() ? 1u << i : 0u;
		}
	}
	if (!Found)
	{
		return;
	}
	if (FaceLibrary.Num() != GFacePoseCount * GFaceBoneCount || LibraryBones != Found)
	{
		FaceLibrary.SetNum(GFacePoseCount * GFaceBoneCount);
		for (int32 P = 0; P < GFacePoseCount; ++P)
		{
			SampleFaceBones(FacePoses, P / 30.0, Output, Index, &FaceLibrary[P * GFaceBoneCount]);
		}
		LipLibrary.Reset();
		if (LipPoses && LipPoses->SlotAnimTracks.Num() > 0)
		{
			LipLibrary.SetNum(GLipPoseCount * GFaceBoneCount);
			for (int32 P = 0; P < GLipPoseCount; ++P)
			{
				SampleFaceBones(LipPoses, P / 30.0, Output, Index, &LipLibrary[P * GFaceBoneCount]);
			}
		}
		LibraryBones = Found;
	}
	double T = Current.Time;
	// -NMFacePose=<face>,<lips> (or nm.FacePose / nm.FaceLips): every Def Jam face shows that pose; -1 is off.
	const int32 ForceFace = CVarFacePose.GetValueOnAnyThread(), ForceLips = CVarFaceLips.GetValueOnAnyThread();
	TArray<FNMFaceKey> Forced;
	if (ForceFace >= 0)
	{
		FNMFaceKey& K = Forced.AddDefaulted_GetRef();
		K.Face = uint8(ForceFace);
		K.Lips = uint8(ForceLips);
		T = 0.0;
	}
	const TArray<FNMFaceKey>& Keys = ForceFace >= 0 ? Forced : FaceKeys;
	FQuat Face[GFaceBoneCount];
	if (Keys.Num() == 0)
	{
		for (int32 i = 0; i < GFaceBoneCount; ++i)
		{
			Face[i] = FaceLibrary[i];
		}
	}
	else
	{
		int32 A, B;
		double W;
		PickFaceKeys(Keys, false, T, A, B, W);
		const int32 PA = FMath::Min<int32>(Keys[A].Face, GFacePoseCount - 1), PB = FMath::Min<int32>(Keys[B].Face, GFacePoseCount - 1);
		static const bool bLogFace = FParse::Param(FCommandLine::Get(), TEXT("NMLogFace"));
		if (bLogFace && (A != LoggedA || B != LoggedB || Current.Montage != LoggedMontage))
		{
			LoggedA = A;
			LoggedB = B;
			LoggedMontage = Current.Montage;
			UE_LOG(LogTemp, Log, TEXT("NMFACE %s t %.3f keys %d (%.3f face %d lips %d) .. %d (%.3f face %d lips %d) w %.2f of %d"), *Current.Montage->GetName(), T,
				A, Keys[A].Time, Keys[A].Face, Keys[A].Lips, B, Keys[B].Time, Keys[B].Face, Keys[B].Lips, W, Keys.Num());
		}
		for (int32 i = 0; i < GFaceBoneCount; ++i)
		{
			Face[i] = GameSlerp(W, FaceLibrary[PA * GFaceBoneCount + i], FaceLibrary[PB * GFaceBoneCount + i]).GetNormalized();
		}
		// The game's face x lip product isn't a unit quaternion; its matrix is I + |c|^2 (R(c) - I), drawn here as that matrix's rotation.
		if (LipLibrary.Num() == GLipPoseCount * GFaceBoneCount)
		{
			PickFaceKeys(Keys, true, T, A, B, W);
			if (Keys[A].Lips != 0 && Keys[B].Lips != 0)
			{
				const int32 LA = FMath::Min<int32>(Keys[A].Lips, GLipPoseCount - 1), LB = FMath::Min<int32>(Keys[B].Lips, GLipPoseCount - 1);
				for (const int32 i : GLipBones)
				{
					const FQuat L = GameSlerp(W, LipLibrary[LA * GFaceBoneCount + i], LipLibrary[LB * GFaceBoneCount + i]);
					const FQuat F = Face[i];
					const FQuat Mixed = GameSlerp(GFaceMix, FQuat(F.X, F.Y, F.Z, F.W * GFaceMix), FQuat::Identity);
					const FQuat C = Mixed * L;
					const double N2 = C.X * C.X + C.Y * C.Y + C.Z * C.Z + C.W * C.W;
					const double Inv = 1.0 / FMath::Sqrt(FMath::Max(N2, 1e-12));
					FQuat U(C.X * Inv, C.Y * Inv, C.Z * Inv, C.W * Inv);
					if (U.W < 0.0)
					{
						U = FQuat(-U.X, -U.Y, -U.Z, -U.W);
					}
					const double SinHalf = FMath::Sqrt(U.X * U.X + U.Y * U.Y + U.Z * U.Z);
					if (SinHalf < 1e-9)
					{
						Face[i] = FQuat::Identity;
						continue;
					}
					const double Th = 2.0 * FMath::Atan2(SinHalf, U.W);
					const double Phi = FMath::Atan2(N2 * FMath::Sin(Th), 1.0 + N2 * (FMath::Cos(Th) - 1.0));
					Face[i] = FQuat(FVector(U.X, U.Y, U.Z) / SinHalf, Phi);
				}
			}
		}
	}
	if (EyeClip && EyeClip->SlotAnimTracks.Num() > 0)
	{
		FQuat Eye[GFaceBoneCount];
		SampleFaceBones(EyeClip, T, Output, Index, Eye);
		for (const int32 i : GEyeBones)
		{
			Face[i] = Eye[i];
		}
	}
	for (int32 i = 0; i < GFaceBoneCount; ++i)
	{
		if (Index[i].IsValid())
		{
			Output.Pose[Index[i]].SetRotation(Face[i]);
		}
	}
}
