#include "hardware_profile.hpp"
namespace automindai::hardware {
namespace {
constexpr std::uint64_t MiB = 1024ULL * 1024ULL;
constexpr std::uint64_t GiB = 1024ULL * MiB;
}
AdaptiveSettings AdaptivePerformancePlanner::choose(const HardwareProfile& profile)
{
    const auto ramGiB = profile.totalRamBytes / GiB;
    const auto vramGiB = profile.dedicatedGpuMemoryBytes / GiB;
    const auto cores = profile.logicalCpuCount;
    AdaptiveSettings result;
    if (ramGiB < 8 || cores < 4 ||
        (profile.dedicatedGpuMemoryKnown && vramGiB < 2)) {
        result.tier = PerformanceTier::Economy;
        result.targetFramesPerSecond = 30;
        result.textureBudgetMiB = 512;
        result.explanation = "Reduced rendering selected because CPU, RAM or dedicated GPU memory is limited.";
    } else if (ramGiB < 16 || cores < 8 ||
               (profile.dedicatedGpuMemoryKnown && vramGiB < 6)) {
        result.tier = PerformanceTier::Balanced;
        result.targetFramesPerSecond = 45;
        result.textureBudgetMiB = 1024;
        result.explanation = "Balanced rendering selected to preserve responsiveness under moderate hardware limits.";
    } else if (ramGiB < 32 ||
               (profile.dedicatedGpuMemoryKnown && vramGiB < 10) ||
               !profile.dedicatedGpuMemoryKnown) {
        result.tier = PerformanceTier::Performance;
        result.targetFramesPerSecond = 60;
        result.textureBudgetMiB = 2048;
        result.enableAdvancedRendering = profile.dx12Available;
        result.explanation = "High-quality rendering selected; maximum mode is withheld until GPU capacity is known.";
    } else {
        result.tier = PerformanceTier::Maximum;
        result.targetFramesPerSecond = 60;
        result.textureBudgetMiB = 4096;
        result.enableAdvancedRendering = profile.dx12Available;
        result.explanation = "Maximum rendering selected from reported CPU, RAM and dedicated GPU capacity.";
    }
    result.recommendLocalInference =
        ramGiB >= 16 && profile.dedicatedGpuMemoryKnown && vramGiB >= 6;
    return result;
}
} // namespace automindai::hardware
