using UnrealBuildTool;

public class BotanicusAnimEditor : ModuleRules
{
	public BotanicusAnimEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[] {
			"Core", "CoreUObject", "Engine", "Botanicus", "AnimGraph", "AnimGraphRuntime",
			"BlueprintGraph", "UnrealEd"
		});
	}
}
