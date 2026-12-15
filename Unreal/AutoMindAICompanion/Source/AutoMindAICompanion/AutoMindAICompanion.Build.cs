using UnrealBuildTool;

public class AutoMindAICompanion : ModuleRules
{
    public AutoMindAICompanion(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[]
        {
            "Core", "CoreUObject", "Engine", "WebSockets", "Json", "JsonUtilities"
        });
    }
}
