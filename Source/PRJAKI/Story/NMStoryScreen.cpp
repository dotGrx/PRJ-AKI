
#include "Story/NMStoryScreen.h"

UNMStoryScreenData* UNMStoryScreenData::Get()
{
	static TWeakObjectPtr<UNMStoryScreenData> Cached;
	if (!Cached.IsValid())
	{
		Cached = LoadObject<UNMStoryScreenData>(nullptr, Path);
	}
	return Cached.Get();
}

const FNMStoryScreenStateInfo* UNMStoryScreenData::FindState(int32 State) const
{
	return States.FindByPredicate([State](const FNMStoryScreenStateInfo& S) { return int32(S.State) == State; });
}

int32 UNMStoryScreenData::LayoutIndex(FName Name) const
{
	return Layouts.IndexOfByPredicate([Name](const FNMStoryScreenLayout& L) { return L.Name == Name; });
}

int32 UNMStoryScreenData::ButtonId(ENMStoryButton B)
{
	switch (B)
	{
	case ENMStoryButton::Invisible: return 0xFFFF;
	case ENMStoryButton::Continue: return 0x61A;
	case ENMStoryButton::NewGame: return 0x619;
	case ENMStoryButton::Save: return 0x629;
	default: return 0;
	}
}

TArray<FString> UNMStoryScreenData::GetLayoutNames()
{
	TArray<FString> Out;
	if (const UNMStoryScreenData* S = Get())
	{
		for (const FNMStoryScreenLayout& L : S->Layouts)
		{
			Out.Add(L.Name.ToString());
		}
	}
	return Out;
}
