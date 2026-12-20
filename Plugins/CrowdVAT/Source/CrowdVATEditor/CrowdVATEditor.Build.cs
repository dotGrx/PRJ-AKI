using UnrealBuildTool;

public class CrowdVATEditor : ModuleRules
{
	public CrowdVATEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "CrowdVAT" });
		PrivateDependencyModuleNames.AddRange(new string[] {
			"UnrealEd", "EditorFramework", "Slate", "SlateCore", "InputCore", "PropertyEditor", "AssetRegistry", "AssetTools", "RenderCore"
		});
		// Without the Private sources the shipped binaries in Binaries and Intermediate are used.
		bUsePrecompiled = !System.IO.Directory.Exists(System.IO.Path.Combine(ModuleDirectory, "Private"));
	}
}
