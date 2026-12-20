#include "Audio/NMCommentary.h"

#include "Wrestler/NMWrestler.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMCommentary, Log, All);

void UNMCommentary::Setup(UWorld* World, const TArray<ANMWrestler*>& InWrestlers)
{
	SetWrestlers(InWrestlers);
	Speakers.SetNum(FMath::Max(SpeakerCount, 1));
	UE_LOG(LogNMCommentary, Log, TEXT("NMCOMM setup: %s, %d speaker(s)"), *GetClass()->GetName(), Speakers.Num());
}

void UNMCommentary::SetWrestlers(const TArray<ANMWrestler*>& InWrestlers)
{
	Wrestlers.Reset();
	for (ANMWrestler* W : InWrestlers)
	{
		Wrestlers.Add(W);
	}
}

UWorld* UNMCommentary::GetCommentaryWorld() const
{
	return GetOuter() ? GetOuter()->GetWorld() : nullptr;
}

bool UNMCommentary::IsSpeaking(int32 Speaker) const
{
	for (int32 I = 0; I < Speakers.Num(); ++I)
	{
		if ((Speaker < 0 || Speaker == I) && CurrentFrame < Speakers[I].EndFrame)
		{
			return true;
		}
	}
	return false;
}

void UNMCommentary::Step(int32 MatchFrame)
{
	CurrentFrame = MatchFrame;
	const bool bSpeaking = IsSpeaking();
	QuietUpdates = bSpeaking ? 0 : QuietUpdates + 1;
	for (int32 I = 0; I < Speakers.Num(); ++I)
	{
		FNMCommentarySpeaker& S = Speakers[I];
		if (MatchFrame >= S.EndFrame)
		{
			S.Comp = nullptr;
			S.Priority = -1;
		}
		if (!S.Waiting)
		{
			continue;
		}
		if (MatchFrame > S.WaitingUntil || bPaused)
		{
			UE_LOG(LogNMCommentary, Log, TEXT("NMCOMM %s: waited too long, dropped"), *S.WaitingWhy);
			S.Waiting = nullptr;
			continue;
		}
		if (!IsSpeaking() && QuietUpdates >= MinGap)
		{
			USoundBase* Line = S.Waiting;
			S.Waiting = nullptr;
			Start(I, Line, S.WaitingPriority, *S.WaitingWhy);
		}
	}
}

bool UNMCommentary::Say(USoundBase* Line, int32 Priority, int32 Speaker, int32 Patience, const TCHAR* Why)
{
	if (!Line || bPaused || !Speakers.IsValidIndex(Speaker))
	{
		return false;
	}
	FNMCommentarySpeaker& S = Speakers[Speaker];
	const bool bBusy = IsSpeaking();
	if (!bBusy && QuietUpdates >= MinGap)
	{
		return Start(Speaker, Line, Priority, Why);
	}
	if (bBusy && IsSpeaking(Speaker) && Priority > S.Priority)
	{
		if (IsValid(S.Comp) && S.Comp->IsPlaying())
		{
			S.Comp->FadeOut(0.08f, 0.f);   // cut: the new line is more important
		}
		UE_LOG(LogNMCommentary, Log, TEXT("NMCOMM %s: cuts the line of priority %d"), Why ? Why : TEXT("?"), S.Priority);
		return Start(Speaker, Line, Priority, Why);
	}
	if (Patience > 0 && (!S.Waiting || Priority >= S.WaitingPriority))
	{
		S.Waiting = Line;
		S.WaitingPriority = Priority;
		S.WaitingUntil = CurrentFrame + Patience;
		S.WaitingWhy = Why ? Why : TEXT("?");
		UE_LOG(LogNMCommentary, Log, TEXT("NMCOMM %s: %s waits (up to %d updates)"), *S.WaitingWhy, *Line->GetName(), Patience);
		return false;
	}
	UE_LOG(LogNMCommentary, Log, TEXT("NMCOMM %s: %s dropped (speaking or within the gap)"), Why ? Why : TEXT("?"), *Line->GetName());
	return false;
}

bool UNMCommentary::Start(int32 Speaker, USoundBase* Line, int32 Priority, const TCHAR* Why)
{
	UWorld* World = GetCommentaryWorld();
	if (!World)
	{
		return false;
	}
	FNMCommentarySpeaker& S = Speakers[Speaker];
	// a silent run (-nosound) makes no component: the line is still timed and logged, so the commentary runs as it would be heard
	UAudioComponent* A = UGameplayStatics::CreateSound2D(World, Line, Volume, 1.f, 0.f, nullptr, false, true);
	if (A)
	{
		A->Play();
	}
	S.Comp = A;
	S.Priority = Priority;
	S.EndFrame = CurrentFrame + FMath::Max(1, FMath::CeilToInt(Line->GetDuration() * 30.f));
	QuietUpdates = 0;
	UE_LOG(LogNMCommentary, Log, TEXT("NMCOMM %s: says %s (speaker %d, priority %d) at NMF %d"), Why ? Why : TEXT("?"), *Line->GetName(), Speaker, Priority, CurrentFrame);
	return true;
}

USoundBase* UNMCommentary::PickLine(FName Group, const TArray<TObjectPtr<USoundBase>>& Lines, int32 Avoid)
{
	TArray<int32> Choices;
	TArray<int32>& Last = Recent.FindOrAdd(Group);
	const int32 Keep = FMath::Clamp(Avoid, 0, Lines.Num() - 1);
	for (int32 I = 0; I < Lines.Num(); ++I)
	{
		if (Lines[I] && !Last.Contains(I))
		{
			Choices.Add(I);
		}
	}
	if (Choices.Num() == 0)
	{
		for (int32 I = 0; I < Lines.Num(); ++I)
		{
			if (Lines[I])
			{
				Choices.Add(I);
			}
		}
	}
	if (Choices.Num() == 0)
	{
		return nullptr;
	}
	const int32 Pick = Choices[FMath::RandRange(0, Choices.Num() - 1)];
	Last.Add(Pick);
	while (Last.Num() > Keep)
	{
		Last.RemoveAt(0);
	}
	return Lines[Pick];
}

void UNMCommentary::SetPaused(bool bInPaused)
{
	if (bInPaused && !bPaused)
	{
		for (FNMCommentarySpeaker& S : Speakers)
		{
			if (IsValid(S.Comp) && S.Comp->IsPlaying())
			{
				S.Comp->FadeOut(0.1f, 0.f);
			}
			S.Waiting = nullptr;
			S.EndFrame = CurrentFrame;
		}
	}
	bPaused = bInPaused;
}

void UNMCommentary::StopAll(float Seconds)
{
	for (FNMCommentarySpeaker& S : Speakers)
	{
		if (IsValid(S.Comp) && S.Comp->IsPlaying())
		{
			S.Comp->FadeOut(Seconds, 0.f);
		}
		S.Waiting = nullptr;
		S.EndFrame = CurrentFrame;
	}
}
