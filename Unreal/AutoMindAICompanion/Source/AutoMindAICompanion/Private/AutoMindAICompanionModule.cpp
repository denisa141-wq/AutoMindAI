#include "Modules/ModuleManager.h"
#include "AutoMindAIEngineCompatibility.h"

class FAutoMindAICompanionModule final : public IModuleInterface
{
public:
    void StartupModule() override
    {
        const AutoMindAI::UnrealCompatibility::FEngineCompatibilityInfo Info =
            AutoMindAI::UnrealCompatibility::GetEngineCompatibilityInfo();

        if (Info.bSupported)
        {
            UE_LOG(LogTemp, Log, TEXT("AutoMindAI Companion initialized on Unreal Engine %s."), *Info.ToString());
        }
        else
        {
            UE_LOG(
                LogTemp,
                Error,
                TEXT("AutoMindAI Companion was built on unsupported Unreal Engine %s. UE 5.x is the supported engine family."),
                *Info.ToString());
        }
    }
};

IMPLEMENT_MODULE(FAutoMindAICompanionModule, AutoMindAICompanion)
