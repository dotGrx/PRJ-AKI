#include "Wrestler/NMAnimNotifies.h"

#include "Core/NMTypes.h"
#include "Animation/AnimSequenceBase.h"

FString UNMNotifyState_Window::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("NM %s"), *UEnum::GetDisplayValueAsText(Window).ToString());
}

FString UNMNotify_Event::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("NM %s %d"), *UEnum::GetDisplayValueAsText(Event).ToString(), Value);
}

FString UNMNotify_BloodSweat::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("Def Jam Blood / Sweat: %s (%s)"), *UEnum::GetDisplayValueAsText(Direction).ToString(),
		*UEnum::GetDisplayValueAsText(Target).ToString());
}

FString UNMNotifyState_WeaponHit::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("Def Jam Weapon Hit Check (head %.0f, body %.0f)"), HeadRadius, BodyRadius);
}

FString UNMNotify_DefJamFace::GetNotifyName_Implementation() const
{
	return Lips == ENMDefJamLips::NoKey ? FString::Printf(TEXT("Def Jam Face %d"), int32(Face))
		: FString::Printf(TEXT("Def Jam Face %d, Lips %d"), int32(Face), int32(Lips));
}

FString UNMNotify_DefJamEyes::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("Def Jam Eyes A_%04X"), 0xFE00 + EyeClip);
}

void NMNotifies::DefJamFace(const UAnimSequenceBase* Seq, TArray<FNMFaceKey>& OutKeys, int32& OutEyeClip)
{
	OutKeys.Reset();
	OutEyeClip = -1;
	if (!Seq)
	{
		return;
	}
	for (const FAnimNotifyEvent& E : Seq->Notifies)
	{
		if (const UNMNotify_DefJamFace* F = Cast<UNMNotify_DefJamFace>(E.Notify))
		{
			FNMFaceKey& K = OutKeys.AddDefaulted_GetRef();
			K.Time = E.GetTriggerTime();
			K.Face = uint8(F->Face);
			K.Lips = uint8(F->Lips);
		}
		else if (const UNMNotify_DefJamEyes* Eyes = Cast<UNMNotify_DefJamEyes>(E.Notify))
		{
			OutEyeClip = Eyes->EyeClip;
		}
	}
	OutKeys.StableSort([](const FNMFaceKey& A, const FNMFaceKey& B) { return A.Time < B.Time; });
}

FString UNMNotify_FFNYFace::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("FFNY %s %d"), Track == ENMFFNYFaceTrack::Brow ? TEXT("Brow") : TEXT("Mouth"), Pose);
}

FString UNMNotify_FFNYFaceClip::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("FFNY Face Clip A_%04X"), 0xFC00 + Clip);
}

void NMNotifies::FFNYFace(const UAnimSequenceBase* Seq, TArray<FNMFFNYFaceKey>& OutBrow, TArray<FNMFFNYFaceKey>& OutMouth, int32& OutClip)
{
	OutBrow.Reset();
	OutMouth.Reset();
	OutClip = -1;
	if (!Seq)
	{
		return;
	}
	for (const FAnimNotifyEvent& E : Seq->Notifies)
	{
		if (const UNMNotify_FFNYFace* F = Cast<UNMNotify_FFNYFace>(E.Notify))
		{
			FNMFFNYFaceKey& K = (F->Track == ENMFFNYFaceTrack::Brow ? OutBrow : OutMouth).AddDefaulted_GetRef();
			K.Time = E.GetTriggerTime();
			K.Pose = uint8(FMath::Clamp(F->Pose, 0, 255));
		}
		else if (const UNMNotify_FFNYFaceClip* C = Cast<UNMNotify_FFNYFaceClip>(E.Notify))
		{
			OutClip = C->Clip;
		}
	}
	const auto ByTime = [](const FNMFFNYFaceKey& A, const FNMFFNYFaceKey& B) { return A.Time < B.Time; };
	OutBrow.StableSort(ByTime);
	OutMouth.StableSort(ByTime);
}

namespace
{
	int32 ToFrame(float Seconds)
	{
		return FMath::RoundToInt(Seconds * NM::FrameRate);
	}
}

FNMFrameNotifies NMNotifies::Query(const UAnimSequenceBase* Seq, int32 Frame)
{
	FNMFrameNotifies Out;
	if (!Seq)
	{
		return Out;
	}
	for (const FAnimNotifyEvent& E : Seq->Notifies)
	{
		if (const UNMNotifyState_Window* W = Cast<UNMNotifyState_Window>(E.NotifyStateClass))
		{
			// Inclusive, in whole game frames.
			if (Frame >= ToFrame(E.GetTriggerTime()) && Frame <= ToFrame(E.GetEndTriggerTime()) - 1)
			{
				Out.ActiveWindows |= 1u << uint32(W->Window);
			}
		}
		else if (const UNMNotify_Event* N = Cast<UNMNotify_Event>(E.Notify))
		{
			if (ToFrame(E.GetTriggerTime()) == Frame)
			{
				Out.Events.Emplace(N->Event, N->Value);
			}
		}
		else if (const UNMNotify_BloodSweat* B = Cast<UNMNotify_BloodSweat>(E.Notify))
		{
			if (ToFrame(E.GetTriggerTime()) == Frame)
			{
				FNMSprayNote& Note = Out.Sprays.AddDefaulted_GetRef();
				Note.Direction = B->Direction;
				Note.Target = B->Target;
				Note.Damage = B->Damage;
			}
		}
	}
	return Out;
}

bool NMNotifies::FindWindow(const UAnimSequenceBase* Seq, ENMWindow Window, int32& OutFirst, int32& OutLast)
{
	if (Seq)
	{
		for (const FAnimNotifyEvent& E : Seq->Notifies)
		{
			const UNMNotifyState_Window* W = Cast<UNMNotifyState_Window>(E.NotifyStateClass);
			if (W && W->Window == Window)
			{
				OutFirst = ToFrame(E.GetTriggerTime());
				OutLast = ToFrame(E.GetEndTriggerTime()) - 1;
				return true;
			}
		}
	}
	return false;
}

bool NMNotifies::FindEvent(const UAnimSequenceBase* Seq, ENMEvent Event, int32& OutValue, int32* OutFrame)
{
	if (Seq)
	{
		for (const FAnimNotifyEvent& E : Seq->Notifies)
		{
			const UNMNotify_Event* N = Cast<UNMNotify_Event>(E.Notify);
			if (N && N->Event == Event)
			{
				OutValue = N->Value;
				if (OutFrame)
				{
					*OutFrame = ToFrame(E.GetTriggerTime());
				}
				return true;
			}
		}
	}
	return false;
}

bool NMNotifies::HasSprays(const UAnimSequenceBase* Seq, ENMSprayTarget Target)
{
	if (Seq)
	{
		for (const FAnimNotifyEvent& E : Seq->Notifies)
		{
			const UNMNotify_BloodSweat* B = Cast<UNMNotify_BloodSweat>(E.Notify);
			if (B && B->Target == Target)
			{
				return true;
			}
		}
	}
	return false;
}

bool NMNotifies::FindWeaponHit(const UAnimSequenceBase* Seq, FNMWeaponHitNote& Out)
{
	if (Seq)
	{
		for (const FAnimNotifyEvent& E : Seq->Notifies)
		{
			if (const UNMNotifyState_WeaponHit* W = Cast<UNMNotifyState_WeaponHit>(E.NotifyStateClass))
			{
				Out.Start = E.GetTriggerTime();
				Out.End = E.GetEndTriggerTime();
				Out.HeadRadius = W->HeadRadius;
				Out.BodyRadius = W->BodyRadius;
				Out.Reach = W->Reach;
				Out.Rate = W->ChecksPerSecond;
				return true;
			}
		}
	}
	return false;
}

int32 NMNotifies::EventValueAt(const UAnimSequenceBase* Seq, ENMEvent Event, int32 Frame, int32 Default)
{
	int32 Value = Default, BestFrame = -1;
	if (Seq)
	{
		for (const FAnimNotifyEvent& E : Seq->Notifies)
		{
			const UNMNotify_Event* N = Cast<UNMNotify_Event>(E.Notify);
			const int32 F = N && N->Event == Event ? ToFrame(E.GetTriggerTime()) : -1;
			if (F >= 0 && F <= Frame && F >= BestFrame)
			{
				Value = N->Value;
				BestFrame = F;
			}
		}
	}
	return Value;
}
