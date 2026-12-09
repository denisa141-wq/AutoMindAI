#pragma once
#include <cstdint>
#include <string>
namespace automindai::hardware {
enum class PerformanceTier { Economy, Balanced, Performance, Maximum };
struct HardwareProfile {
    std::string cpuName;
    std::string gpuName;
    std::uint32_t logicalCpuCount = 0;
    std::uint64_t totalRamBytes = 0;
    std::uint64_t availableRamBytes = 0;
    std::uint64_t dedicatedGpuMemoryBytes = 0;
    std::uint64_t availableSystemDriveBytes = 0;
    bool dedicatedGpuMemoryKnown = false;
    bool dx12Available = false;
    bool windows = false;
};
struct AdaptiveSettings {
    PerformanceTier tier = PerformanceTier::Economy;
    std::uint32_t targetFramesPerSecond = 30;
    std::uint32_t textureBudgetMiB = 512;
    bool enableAdvancedRendering = false;
    bool recommendLocalInference = false;
    std::string explanation;
};
class AdaptivePerformancePlanner {
public:
    [[nodiscard]] static AdaptiveSettings choose(const HardwareProfile& profile);
};
} // namespace automindai::hardware
