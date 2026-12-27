using UnrealBuildTool;

public class Nightveil : ModuleRules
{
	public Nightveil(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "AIModule", "NavigationSystem", "Json"
		});
		PublicIncludePaths.Add(ModuleDirectory);
	}
}
