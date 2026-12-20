#include "FrontEnd/NMMovie.h"

#include "BinkMediaPlayer.h"
#include "BinkMediaTexture.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogNMMovie, Log, All);

UNMMovie* UNMMovie::Open(UObject* Outer, const FString& Name, bool bLoop)
{
	const FString Relative = FString::Printf(TEXT("Movies/%s.bk2"), *Name);
	if (!IFileManager::Get().FileExists(*(FPaths::ProjectContentDir() / Relative)))
	{
		UE_LOG(LogNMMovie, Error, TEXT("NMMOVIE no %s: tools/movieexport/nm_make_bk2.py"), *Relative);
		return nullptr;
	}
	UNMMovie* Movie = NewObject<UNMMovie>(Outer);
	Movie->Player = NewObject<UBinkMediaPlayer>(Movie);
	Movie->Player->Looping = bLoop;
	Movie->Player->StartImmediately = true;
	const bool bOpened = Movie->Player->OpenUrl(Relative);
	Movie->Texture = NewObject<UBinkMediaTexture>(Movie);
	Movie->Texture->SetMediaPlayer(Movie->Player);
	Movie->Texture->UpdateResource();
	UE_LOG(LogNMMovie, Log, TEXT("NMMOVIE %s: opened %d"), *Relative, bOpened ? 1 : 0);
	return Movie;
}

UTexture* UNMMovie::GetTexture() const
{
	return Texture;
}

void UNMMovie::SetPaused(bool bPaused)
{
	if (Player && bPaused != bIsPaused)
	{
		bIsPaused = bPaused;
		if (bPaused)
		{
			Player->Pause();
		}
		else
		{
			Player->Play();
		}
	}
}

void UNMMovie::Close()
{
	if (Player)
	{
		Player->CloseUrl();
	}
}
