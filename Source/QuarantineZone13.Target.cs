using UnrealBuildTool;
using System.Collections.Generic;

public class QuarantineZone13Target : TargetRules
{
	public QuarantineZone13Target(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("QuarantineZone13");
	}
}
