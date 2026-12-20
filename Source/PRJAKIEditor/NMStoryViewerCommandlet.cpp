
#include "NMStoryViewerCommandlet.h"

#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "NMStoryViewerCheck.h"
#include "NMStoryViewerModel.h"

UNMStoryViewerCommandlet::UNMStoryViewerCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UNMStoryViewerCommandlet::Main(const FString& Params)
{
	TSharedRef<FNMStoryViewerModel> Model = MakeShared<FNMStoryViewerModel>();
	if (!Model->Data())
	{
		UE_LOG(LogNMStoryViewer, Error, TEXT("NMSTORYVIEW no story data (/Game/NoMercy/Story: PRJAKI_ONLY=story)"));
		return 1;
	}
	FParse::Value(*Params, TEXT("player="), Model->PlayerRow);
	FParse::Value(*Params, TEXT("partner="), Model->PartnerRow);
	FParse::Value(*Params, TEXT("rival="), Model->RivalText);
	FParse::Value(*Params, TEXT("choice="), Model->BootChoice);

	FString Play;
	if (FParse::Value(*Params, TEXT("play="), Play))
	{
		TArray<FString> Parts;
		Play.ParseIntoArray(Parts, TEXT(":"));
		const int32 Chapter = Parts.Num() > 0 ? FCString::Atoi(*Parts[0]) : 0;
		const int32 Scene = Parts.Num() > 1 ? FCString::Atoi(*Parts[1]) : 0;
		const bool bPost = Parts.Num() > 2 && Parts[2] == TEXT("post");
		FString Msg, Extra, PidFile;
		FParse::Value(*Params, TEXT("extra="), Extra, false);
		FParse::Value(*Params, TEXT("pidfile="), PidFile);
		if (!Model->SetFromChapter(Chapter, Msg))
		{
			UE_LOG(LogNMStoryViewer, Error, TEXT("NMSTORYVIEW play: %s"), *Msg);
			return 1;
		}
		UE_LOG(LogNMStoryViewer, Display, TEXT("NMSTORYVIEW play: %s"), *Msg);
		for (const FNMStorySceneSlot& S : Model->SceneCast(Chapter, Scene, bPost))
		{
			UE_LOG(LogNMStoryViewer, Display, TEXT("NMSTORYVIEW play: the viewer's cast of scene %d, slot %d%s: %s%s%s"), Scene, S.Slot, S.bActor ? TEXT(" (actor)") : TEXT(""),
				*FNMStoryViewerModel::WhoText(S.Cast), S.bActor && !S.Cast.IsEmpty() ? (S.bBody ? TEXT(", has a body") : TEXT(", no body")) : TEXT(""),
				S.Message.IsEmpty() ? TEXT("") : *(TEXT(" | ") + S.Message));
		}
		uint32 Pid = 0;
		const bool bQuit = !FParse::Param(*Params, TEXT("keep"));
		if (!Model->PlayScene(Chapter, Scene, bPost, bQuit, Extra, true, Msg, &Pid))
		{
			UE_LOG(LogNMStoryViewer, Error, TEXT("NMSTORYVIEW play: %s"), *Msg);
			return 1;
		}
		if (!PidFile.IsEmpty())
		{
			FFileHelper::SaveStringToFile(FString::Printf(TEXT("%u"), Pid), *PidFile);
		}
		return 0;
	}

	if (FParse::Param(*Params, TEXT("check")))
	{
		TArray<FString> Report;
		const FString Before = NMStoryViewerCheck::SaveFilesState();
		Report.Add(FString::Printf(TEXT("save files before: %s"), *Before));
		int32 Fail = NMStoryViewerCheck::RunCases(*Model, Report);
		Fail += NMStoryViewerCheck::RunKeyEdits(*Model, Report);
		const FString After = NMStoryViewerCheck::SaveFilesState();
		Report.Add(FString::Printf(TEXT("save files after: %s (%s)"), *After, After == Before ? TEXT("unchanged") : TEXT("CHANGED")));
		Fail += After == Before ? 0 : 1;
		Report.Add(FString::Printf(TEXT("check done: %d failure(s)"), Fail));
		for (const FString& L : Report)
		{
			UE_LOG(LogNMStoryViewer, Display, TEXT("NMSTORYVIEW %s"), *L);
		}
		FString Out;
		if (FParse::Value(*Params, TEXT("out="), Out))
		{
			FFileHelper::SaveStringArrayToFile(Report, *Out);
		}
		return Fail == 0 ? 0 : 1;
	}
	UE_LOG(LogNMStoryViewer, Display, TEXT("NMSTORYVIEW -run=NMStoryViewer -play=<chapter>:<scene>[:post] | -check (NMStoryViewerCommandlet.h)"));
	return 0;
}
