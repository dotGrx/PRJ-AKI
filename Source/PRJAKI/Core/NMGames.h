// The games the port brings together, as data.

#pragma once

#include "CoreMinimal.h"

enum class ENMGame : uint8
{
	NoMercy,
	VPW2,
	Revenge,
	WM2000,
	Count
};

namespace NMGames
{
	inline const TCHAR* Name(ENMGame G)
	{
		switch (G)
		{
		case ENMGame::NoMercy: return TEXT("No Mercy");
		case ENMGame::VPW2: return TEXT("VPW2");
		case ENMGame::Revenge: return TEXT("WCW/nWo Revenge");
		case ENMGame::WM2000: return TEXT("WrestleMania 2000");
		default: return TEXT("?");
		}
	}
}
