#pragma once

#include "CoreMinimal.h"
#include "Misc/EngineVersion.h"

// AutoMindAI Companion currently targets Unreal Engine 5.x.
// Keep engine-specific decisions behind this small compatibility surface so
// runtime components do not need to hard-code a particular minor release.
#if ENGINE_MAJOR_VERSION < 5
#error "AutoMindAI Companion requires Unreal Engine 5.0 or newer."
#endif

namespace AutoMindAI::UnrealCompatibility
{
    enum class ECompatibilityBand : uint8
    {
        Unsupported,
        UE5Legacy,   // UE 5.0 - 5.3
        UE5Modern,   // Mid-generation UE5 compatibility band
        UE5Latest    // UE 5.7 - 5.9
    };

    struct FEngineCompatibilityInfo
    {
        FEngineVersion Version;
        ECompatibilityBand Band = ECompatibilityBand::Unsupported;
        bool bSupported = false;

        FString ToString() const
        {
            return FString::Printf(
                TEXT("%d.%d.%d"),
                Version.GetMajor(),
                Version.GetMinor(),
                Version.GetPatch());
        }
    };

    inline FEngineCompatibilityInfo GetEngineCompatibilityInfo()
    {
        FEngineCompatibilityInfo Info;
        Info.Version = FEngineVersion::Current();

        // UE 5.0-5.9 is the current compatibility target. UE 5.10+ and
        // future major versions require a deliberate compatibility audit.
        Info.bSupported = Info.Version.GetMajor() == 5 && Info.Version.GetMinor() <= 9;
        if (!Info.bSupported)
        {
            Info.Band = ECompatibilityBand::Unsupported;
            return Info;
        }

        const int32 Minor = Info.Version.GetMinor();
        if (Minor <= 3)
        {
            Info.Band = ECompatibilityBand::UE5Legacy;
        }
        else if (Minor <= 6)
        {
            Info.Band = ECompatibilityBand::UE5Modern;
        }
        else if (Minor <= 9)
        {
            Info.Band = ECompatibilityBand::UE5Latest;
        }
        else
        {
            Info.Band = ECompatibilityBand::Unsupported;
            Info.bSupported = false;
        }

        return Info;
    }

    inline bool IsSupportedEngineVersion()
    {
        return GetEngineCompatibilityInfo().bSupported;
    }
}
