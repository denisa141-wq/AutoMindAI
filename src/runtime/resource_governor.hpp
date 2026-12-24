#pragma once

#include "runtime/hardware_profile.hpp"

#include <cstdint>

namespace automind::runtime {

enum class ResourcePressure : std::uint8_t {
    Normal,
    Moderate,
    Severe,
    Critical
};

struct ResourceGovernorConfig {
    std::uint32_t samples_to_degrade{2U};
    std::uint32_t samples_to_recover{4U};
    std::uint64_t low_available_ram_mb{1024U};
    std::uint64_t critical_available_ram_mb{512U};
    std::uint64_t low_available_gpu_memory_mb{768U};
    std::uint64_t critical_available_gpu_memory_mb{384U};
    double high_cpu_usage_percent{85.0};
    double critical_cpu_usage_percent{97.0};
};

[[nodiscard]] bool should_use_cloud_for_resource_limits(
    ResourcePressure pressure,
    bool cloud_fallback_enabled,
    bool cloud_provider_available,
    bool local_memory_budget_available) noexcept;

[[nodiscard]] bool should_allow_local_for_resource_limits(
    ResourcePressure pressure, bool local_memory_budget_available) noexcept;

struct ResourceGovernorDecision {
    RuntimeProfile profile{};
    ResourcePressure pressure{ResourcePressure::Normal};
    bool changed{false};
    std::uint32_t pressure_samples{0U};
    std::uint32_t recovery_samples{0U};
};

// Stateful policy with hysteresis. It consumes snapshots but never changes OS
// power plans, process priority, clocks, drivers, or user files.
class ResourceGovernor final {
public:
    explicit ResourceGovernor(ResourceGovernorConfig config = {});

    [[nodiscard]] ResourceGovernorDecision update(const HardwareSnapshot& hardware);
    [[nodiscard]] ResourcePressure current_pressure() const noexcept;
    void reset() noexcept;

private:
    [[nodiscard]] ResourcePressure observe_pressure(const HardwareSnapshot& hardware) const noexcept;
    [[nodiscard]] RuntimeProfile apply_pressure(
        RuntimeProfile profile, ResourcePressure pressure) const noexcept;

    ResourceGovernorConfig config_;
    ResourcePressure pressure_{ResourcePressure::Normal};
    std::uint32_t pressure_samples_{0U};
    std::uint32_t recovery_samples_{0U};
};

} // namespace automind::runtime
