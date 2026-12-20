using UnrealBuildTool;

// Includes are written from this folder (Docs/PRJAKI_SourceLayout.md).
public class PRJAKI : ModuleRules
{
	public PRJAKI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Files share helper names in anonymous namespaces, so they can't be joined into unity files.
		bUseUnity = false;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"BinkMediaPlayer",
			"AIModule",
			"GameplayTasks",
			"UMG",
			"Slate"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { "LevelSequence", "MovieScene", "MovieSceneTracks", "ProceduralMeshComponent", "UMG", "Slate", "SlateCore", "ApplicationCore", "AudioExtensions", "AudioMixer", "Json", "JsonUtilities", "RenderCore", "RHI", "PhysicsCore", "CrowdVAT", "Niagara", "ImageCore" });

		PublicIncludePaths.Add("PRJAKI");
	}
}
