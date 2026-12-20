
using UnrealBuildTool;
using System.Collections.Generic;

public class PRJAKIEditorTarget : TargetRules
{
	public PRJAKIEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("PRJAKI");
		ExtraModuleNames.Add("PRJAKIEditor");
	}
}
