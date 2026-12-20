// Editor-only tools: commandlets and the story viewer.

using UnrealBuildTool;

public class PRJAKIEditor : ModuleRules
{
	public PRJAKIEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Files share helper names in anonymous namespaces, so they can't be joined into unity files.
		bUseUnity = false;
		PublicIncludePaths.Add(ModuleDirectory);

		PrivateDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"UnrealEd",
			"Json",
			"JsonUtilities",
			"Niagara",
			"NiagaraCore",
			"NiagaraEditor",
			"StructUtils",
			"AssetTools",
			"PRJAKI",
			"Slate",
			"SlateCore",
			"InputCore",
			"ToolMenus",
			"UMG",
			"RenderCore",
			"RHI",
			"AIGraph",
			"BehaviorTreeEditor",
			"DataValidation",
			"AIModule",
			"GraphEditor",
			"PropertyEditor",
			"AssetDefinition",
			"EditorStyle",
			"EditorFramework",
			"LevelSequence",
			"Kismet"
		});
	}
}
