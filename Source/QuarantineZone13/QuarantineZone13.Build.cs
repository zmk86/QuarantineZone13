using UnrealBuildTool;

public class QuarantineZone13 : ModuleRules
{
	public QuarantineZone13(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "ApplicationCore", "UMG", "Slate", "SlateCore" });
	}
}
