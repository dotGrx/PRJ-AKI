// PRJ AKI - the ambient occlusion look (Docs/PRJAKI_AmbientOcclusion.md)

#pragma once

#include "CoreMinimal.h"
#include "Core/NMPaths.h"

namespace NMStencil
{
	/** The custom stencil value of a wrestler's meshes. */
	constexpr int32 Wrestler = 1;
	/** The same for the 3D crowd's figures. */
	constexpr int32 Crowd = 2;
}

namespace NMAmbientOcclusion
{
	/** The game's own look, where no asset names another. */
	inline const TCHAR* DefaultLook() { return NMPaths::AmbientOcclusionLook; }
	inline const TCHAR* BaseMaterial() { return NMPaths::AmbientOcclusionMaterial; }
}
