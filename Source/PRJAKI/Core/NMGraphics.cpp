#include "Core/NMGraphics.h"
#include "Core/NMPaths.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMGraphics, Log, All);

const UNMGraphicsData* UNMGraphicsData::Get()
{
	return Cast<UNMGraphicsData>(LoadResident(NMPaths::GraphicsData, StaticClass()));
}

namespace
{
	/** The ambient occlusion an overall quality takes. */
	int32 OcclusionOf(int32 Overall) { return FMath::Clamp(Overall + 1, 0, 3); }

	/** 0..3, or -1 when the quality rows differ. */
	int32 OverallOf(const FNMGraphicsEdit& E)
	{
		const int32 Q = E.Quality.ShadowQuality;
		const bool bSame = E.Quality.TextureQuality == Q && E.Quality.EffectsQuality == Q
			&& E.Quality.AntiAliasingQuality == Q && E.AmbientOcclusion == OcclusionOf(Q);
		return bSame ? Q : -1;
	}

	void SetOverall(FNMGraphicsEdit& E, int32 Q)
	{
		const float Scale = E.Quality.ResolutionQuality;
		E.Quality.SetFromSingleQualityLevel(Q);
		E.Quality.ResolutionQuality = Scale;
		E.AmbientOcclusion = OcclusionOf(Q);
	}

	float ValueOf(ENMGraphicsSetting S, const FNMGraphicsEdit& E)
	{
		switch (S)
		{
		case ENMGraphicsSetting::DisplayMode: return float(E.DisplayMode);
		case ENMGraphicsSetting::VSync: return E.bVSync ? 1.f : 0.f;
		case ENMGraphicsSetting::FrameRateLimit: return E.FrameRateLimit;
		case ENMGraphicsSetting::RenderScale: return E.Quality.ResolutionQuality;
		case ENMGraphicsSetting::AntiAliasing: return float(E.AntiAliasing);
		case ENMGraphicsSetting::Brightness: return E.Brightness;
		case ENMGraphicsSetting::Overall: return float(OverallOf(E));
		case ENMGraphicsSetting::Shadows: return float(E.Quality.ShadowQuality);
		case ENMGraphicsSetting::Textures: return float(E.Quality.TextureQuality);
		case ENMGraphicsSetting::Effects: return float(E.Quality.EffectsQuality);
		case ENMGraphicsSetting::AmbientOcclusion: return float(E.AmbientOcclusion);
		default: return 0.f;
		}
	}

	void SetValue(ENMGraphicsSetting S, FNMGraphicsEdit& E, float V)
	{
		const int32 I = FMath::RoundToInt(V);
		switch (S)
		{
		case ENMGraphicsSetting::DisplayMode: E.DisplayMode = EWindowMode::ConvertIntToWindowMode(I); break;
		case ENMGraphicsSetting::VSync: E.bVSync = I != 0; break;
		case ENMGraphicsSetting::FrameRateLimit: E.FrameRateLimit = V; break;
		case ENMGraphicsSetting::RenderScale: E.Quality.ResolutionQuality = V; break;
		case ENMGraphicsSetting::AntiAliasing: E.AntiAliasing = I; break;
		case ENMGraphicsSetting::Brightness: E.Brightness = V; break;
		case ENMGraphicsSetting::Overall: SetOverall(E, I); break;
		case ENMGraphicsSetting::Shadows: E.Quality.ShadowQuality = I; break;
		case ENMGraphicsSetting::Textures: E.Quality.TextureQuality = I; break;
		case ENMGraphicsSetting::Effects: E.Quality.EffectsQuality = I; break;
		case ENMGraphicsSetting::AmbientOcclusion: E.AmbientOcclusion = I; break;
		default: break;
		}
	}

	FIntPoint Desktop()
	{
		// as it was before the game's window: a fullscreen resolution changes what Windows reports afterwards
		FDisplayMetrics Metrics;
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().GetInitialDisplayMetrics(Metrics);
		}
		return Metrics.PrimaryDisplayWidth > 0 ? FIntPoint(Metrics.PrimaryDisplayWidth, Metrics.PrimaryDisplayHeight) : FIntPoint(1920, 1080);
	}

	/** The choice whose value is the nearest. */
	int32 ChoiceOf(const FNMGraphicsRow& Row, float V)
	{
		int32 Best = INDEX_NONE;
		for (int32 I = 0; I < Row.Choices.Num(); ++I)
		{
			if (Best == INDEX_NONE || FMath::Abs(Row.Choices[I].Value - V) < FMath::Abs(Row.Choices[Best].Value - V))
			{
				Best = I;
			}
		}
		return Best;
	}
}

bool FNMGraphicsEdit::operator==(const FNMGraphicsEdit& O) const
{
	return DisplayMode == O.DisplayMode && Resolution == O.Resolution && bVSync == O.bVSync && FrameRateLimit == O.FrameRateLimit
		&& AntiAliasing == O.AntiAliasing && AmbientOcclusion == O.AmbientOcclusion && Brightness == O.Brightness && Quality == O.Quality;
}

UNMGameUserSettings* UNMGameUserSettings::Get()
{
	return Cast<UNMGameUserSettings>(UGameUserSettings::GetGameUserSettings());
}

void UNMGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	AntiAliasing = 4;
	AmbientOcclusion = 3;
	Brightness = 100.f;
}

void UNMGameUserSettings::ApplyNonResolutionSettings()
{
	Super::ApplyNonResolutionSettings();
	// the editor's own picture stays as it is
	if (GIsEditor)
	{
		return;
	}
	AntiAliasing = FMath::Clamp(AntiAliasing, 0, 5);
	AmbientOcclusion = FMath::Clamp(AmbientOcclusion, 0, 3);
	Brightness = FMath::Clamp(Brightness, 50.f, 150.f);
	if (IConsoleVariable* Method = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod")))
	{
		Method->Set(AntiAliasing, ECVF_SetByGameSetting);
	}
	if (GEngine)
	{
		GEngine->DisplayGamma = 2.2f * Brightness / 100.f;
	}
}

FNMGraphicsEdit UNMGameUserSettings::Read() const
{
	FNMGraphicsEdit E;
	E.DisplayMode = GetFullscreenMode();
	E.Resolution = E.DisplayMode == EWindowMode::WindowedFullscreen ? Desktop() : GetScreenResolution();
	E.bVSync = IsVSyncEnabled();
	E.FrameRateLimit = GetFrameRateLimit();
	E.AntiAliasing = AntiAliasing;
	E.AmbientOcclusion = AmbientOcclusion;
	E.Brightness = Brightness;
	E.Quality = ScalabilityQuality;
	return E;
}

FNMGraphicsEdit UNMGameUserSettings::Defaults() const
{
	FNMGraphicsEdit E;
	E.Resolution = Desktop();
	E.Quality.ResolutionQuality = 0.f;
	SetOverall(E, 3);
	return E;
}

bool UNMGameUserSettings::ApplyEdit(const FNMGraphicsEdit& Edit)
{
	if (GIsEditor)
	{
		UE_LOG(LogNMGraphics, Log, TEXT("NMGFX not applied: the editor keeps its own graphics settings"));
		return false;
	}
	const FNMGraphicsEdit Now = Read();
	const bool bDisplay = Edit.DisplayMode != Now.DisplayMode || Edit.Resolution != Now.Resolution;
	if (bDisplay)
	{
		// what is on screen now is what an unanswered change goes back to
		ConfirmVideoMode();
	}
	SetFullscreenMode(Edit.DisplayMode);
	SetScreenResolution(Edit.Resolution);
	SetVSyncEnabled(Edit.bVSync);
	SetFrameRateLimit(Edit.FrameRateLimit);
	ScalabilityQuality = Edit.Quality;
	AntiAliasing = Edit.AntiAliasing;
	AmbientOcclusion = Edit.AmbientOcclusion;
	Brightness = Edit.Brightness;
	if (bDisplay)
	{
		ApplyResolutionSettings(false);
	}
	ApplyNonResolutionSettings();
	UE_LOG(LogNMGraphics, Log, TEXT("NMGFX applied: mode %d, %d x %d, vsync %d, limit %.0f, scale %.0f, anti-aliasing %d, occlusion %d, brightness %.0f, shadows %d textures %d effects %d smoothing %d%s"),
		int32(Edit.DisplayMode), Edit.Resolution.X, Edit.Resolution.Y, Edit.bVSync ? 1 : 0, Edit.FrameRateLimit, Edit.Quality.ResolutionQuality, AntiAliasing, AmbientOcclusion, Brightness,
		Edit.Quality.ShadowQuality, Edit.Quality.TextureQuality, Edit.Quality.EffectsQuality, Edit.Quality.AntiAliasingQuality, bDisplay ? TEXT(", display changed") : TEXT(""));
	if (!bDisplay)
	{
		SaveSettings();
	}
	return bDisplay;
}

void UNMGameUserSettings::KeepDisplay()
{
	ConfirmVideoMode();
	SaveSettings();
	UE_LOG(LogNMGraphics, Log, TEXT("NMGFX display kept"));
}

void UNMGameUserSettings::RevertDisplay()
{
	RevertVideoMode();
	ApplyResolutionSettings(false);
	SaveSettings();
	UE_LOG(LogNMGraphics, Log, TEXT("NMGFX display back to mode %d, %d x %d"), int32(GetFullscreenMode()), GetScreenResolution().X, GetScreenResolution().Y);
}

namespace NMGraphics
{
	const TArray<FIntPoint>& Resolutions()
	{
		static TArray<FIntPoint> List;
		if (List.Num() == 0)
		{
			TArray<FIntPoint> Found;
			UKismetSystemLibrary::GetSupportedFullscreenResolutions(Found);
			for (const FIntPoint& R : Found)
			{
				if (R.X >= 1024 && R.Y >= 720)
				{
					List.AddUnique(R);
				}
			}
			List.AddUnique(Desktop());
			List.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
		}
		return List;
	}

	bool CanChange(const FNMGraphicsRow& Row, const FNMGraphicsEdit& Edit)
	{
		return Row.Setting != ENMGraphicsSetting::Resolution || Edit.DisplayMode != EWindowMode::WindowedFullscreen;
	}

	void Cycle(const FNMGraphicsRow& Row, FNMGraphicsEdit& Edit, bool bRight)
	{
		if (!CanChange(Row, Edit))
		{
			return;
		}
		if (Row.Setting == ENMGraphicsSetting::Resolution)
		{
			const TArray<FIntPoint>& List = Resolutions();
			int32 At = List.Find(Edit.Resolution);
			if (At == INDEX_NONE)
			{
				// a window the player sized: the nearest listed size below it, or above
				const int32 Above = List.IndexOfByPredicate([&](const FIntPoint& R) { return R.X * R.Y > Edit.Resolution.X * Edit.Resolution.Y; });
				At = bRight ? (Above == INDEX_NONE ? List.Num() - 1 : Above) : (Above == INDEX_NONE ? List.Num() : Above) - 1;
				Edit.Resolution = List[FMath::Clamp(At, 0, List.Num() - 1)];
				return;
			}
			Edit.Resolution = List[(At + (bRight ? 1 : List.Num() - 1)) % List.Num()];
			return;
		}
		const int32 N = Row.Choices.Num();
		if (N == 0)
		{
			return;
		}
		const float V = ValueOf(Row.Setting, Edit);
		const bool bCustom = Row.Setting == ENMGraphicsSetting::Overall && V < 0.f;
		const int32 At = bCustom ? (bRight ? N - 1 : 0) : ChoiceOf(Row, V);
		SetValue(Row.Setting, Edit, Row.Choices[(At + (bRight ? 1 : N - 1)) % N].Value);
		if (Row.Setting == ENMGraphicsSetting::DisplayMode)
		{
			const FIntPoint Full = Desktop();
			if (Edit.DisplayMode == EWindowMode::WindowedFullscreen)
			{
				Edit.Resolution = Full;
			}
			else if (Edit.DisplayMode == EWindowMode::Windowed && (Edit.Resolution.X >= Full.X || Edit.Resolution.Y >= Full.Y))
			{
				// a window the size of the desktop hangs off it: the largest that fits
				for (const FIntPoint& R : Resolutions())
				{
					if (R.X < Full.X && R.Y < Full.Y)
					{
						Edit.Resolution = R;
					}
				}
			}
			else if (Edit.DisplayMode == EWindowMode::Fullscreen)
			{
				Edit.Resolution = Full;
			}
		}
	}

	FString NameOf(const FNMGraphicsRow& Row, const FNMGraphicsEdit& Edit)
	{
		if (Row.Setting == ENMGraphicsSetting::Resolution)
		{
			return FString::Printf(TEXT("%d x %d"), Edit.Resolution.X, Edit.Resolution.Y);
		}
		const float V = ValueOf(Row.Setting, Edit);
		if (Row.Setting == ENMGraphicsSetting::Overall && V < 0.f)
		{
			const UNMGraphicsData* Data = UNMGraphicsData::Get();
			return Data ? Data->Custom : FString();
		}
		const int32 At = ChoiceOf(Row, V);
		return Row.Choices.IsValidIndex(At) ? Row.Choices[At].Name : FString();
	}
}
