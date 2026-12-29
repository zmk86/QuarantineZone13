using UnrealBuildTool;
using System.Collections.Generic;

public class QuarantineZone13EditorTarget : TargetRules
{
	public QuarantineZone13EditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("QuarantineZone13");
	}
}
