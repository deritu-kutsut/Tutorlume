using UnrealBuildTool;

public class TutorlumeTutorialEditor : ModuleRules
{
	public TutorlumeTutorialEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new[] { "Slate", "SlateCore", "InputCore", "UnrealEd", "Json", "Projects", "ToolMenus" });
	}
}
