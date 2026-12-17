using UnrealBuildTool;

public class RuvyxoTutorialEditor : ModuleRules
{
	public RuvyxoTutorialEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new[] { "Slate", "SlateCore", "InputCore", "UnrealEd", "Json", "Projects", "ToolMenus" });
	}
}
