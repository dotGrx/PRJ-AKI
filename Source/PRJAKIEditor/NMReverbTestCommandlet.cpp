
#include "NMReverbTestCommandlet.h"

#include "Audio/NMReverb.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMReverbTest, Log, All);

UNMReverbTestCommandlet::UNMReverbTestCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

static bool RunOne(const FString& In, const FString& Out, double Rate)
{
	TArray<uint8> Bytes;
	if (In.IsEmpty() || Out.IsEmpty() || !FFileHelper::LoadFileToArray(Bytes, *In))
	{
		UE_LOG(LogNMReverbTest, Error, TEXT("NMREVERBTEST could not read %s"), *In);
		return false;
	}
	const int32 Frames = Bytes.Num() / int32(2 * sizeof(double));
	const double* Src = reinterpret_cast<const double*>(Bytes.GetData());
	NMReverb::FNetwork Net;
	Net.Configure(FNMReverbSettings(), Rate);
	TArray<double> Y;
	Y.SetNumUninitialized(Frames);
	double Peak = 0.0;
	for (int32 F = 0; F < Frames; ++F)
	{
		Y[F] = Net.Process(Src[2 * F], Src[2 * F + 1]);
		Peak = FMath::Max(Peak, FMath::Abs(Y[F]));
	}
	const bool bOK = FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(Y.GetData()), Y.Num() * int32(sizeof(double))), *Out);
	UE_LOG(LogNMReverbTest, Display, TEXT("NMREVERBTEST %d frames at %.0f Hz, peak %.3f -> %s%s"), Frames, Rate, Peak, *Out, bOK ? TEXT("") : TEXT(" (not written)"));
	return bOK;
}

int32 UNMReverbTestCommandlet::Main(const FString& Params)
{
	FString In, Out, Dir;
	double Rate = NMReverb::NMRate;
	FParse::Value(*Params, TEXT("in="), In);
	FParse::Value(*Params, TEXT("out="), Out);
	FParse::Value(*Params, TEXT("dir="), Dir);
	FParse::Value(*Params, TEXT("rate="), Rate);
	if (!Dir.IsEmpty())
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *FPaths::Combine(Dir, TEXT("*_in.f64")), true, false);
		bool bAll = Files.Num() > 0;
		for (const FString& F : Files)
		{
			bAll &= RunOne(FPaths::Combine(Dir, F), FPaths::Combine(Dir, F.Replace(TEXT("_in.f64"), TEXT("_cpp.f64"))), Rate);
		}
		return bAll ? 0 : 1;
	}
	if (In.IsEmpty() || Out.IsEmpty())
	{
		UE_LOG(LogNMReverbTest, Error, TEXT("NMREVERBTEST needs -in=<float64 pairs> -out=<file>, or -dir=<folder of *_in.f64>"));
		return 1;
	}
	return RunOne(In, Out, Rate) ? 0 : 1;
}
