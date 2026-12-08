using UnrealBuildTool;

public class AutoMindAICompanionSample : ModuleRules
{
    public AutoMindAICompanionSample(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "AutoMindAICompanion" });
    }
}
