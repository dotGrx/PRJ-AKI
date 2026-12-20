using UnrealBuildTool;

public class CrowdVAT : ModuleRules
{
	public CrowdVAT(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		// Without the Private sources the shipped binaries in Binaries and Intermediate are used.
		bUsePrecompiled = !System.IO.Directory.Exists(System.IO.Path.Combine(ModuleDirectory, "Private"));
	}
}
