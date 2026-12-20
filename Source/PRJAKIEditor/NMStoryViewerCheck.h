// Story viewer checks: console NMStoryViewer.Check <out dir>, or -run=NMStoryViewer -check [-out=<file>] without the Slate.

#pragma once

#include "CoreMinimal.h"

class FNMStoryViewerModel;

namespace NMStoryViewerCheck
{
	void Start(const TArray<FString>& Args);
	/** Returns the cases that differ. */
	int32 RunCases(FNMStoryViewerModel& Model, TArray<FString>& Report, TFunction<int32(int32 Chapter)> ViewRow = nullptr);
	/** Returns the failures. */
	int32 RunKeyEdits(FNMStoryViewerModel& Model, TArray<FString>& Report);
	FString SaveFilesState();
}
