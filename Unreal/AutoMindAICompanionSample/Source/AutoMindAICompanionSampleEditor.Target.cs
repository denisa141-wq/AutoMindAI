using UnrealBuildTool;

public class AutoMindAICompanionSampleEditorTarget : TargetRules
{
    public AutoMindAICompanionSampleEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V5;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_6;
        ExtraModuleNames.Add("AutoMindAICompanionSample");
    }
}
