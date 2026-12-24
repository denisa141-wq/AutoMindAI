#pragma once

#include <cstddef>
#include <cstdint>

namespace automind::runtime {

enum class ThermalState {
    Unknown,
    Normal,
    Warm,
    Hot,
    Critical
};

enum class PerformanceTier {
    Minimal,
    Balanced,
    High
};

enum class AvatarMode {
    Disabled,
    TwoDimensional,
    ThreeDimensional
};

enum class InferenceMode {
    CloudPreferred,
    Hybrid,
    LocalPreferred
};

// Platform adapters populate this snapshot from OS APIs. Unknown values must
// remain zero/false/Unknown; policy decisions must not assume hardware exists.
struct HardwareSnapshot {
    std::uint32_t logical_cpu_cores{0};
    double cpu_usage_percent{0.0};
    bool cpu_usage_known{false};
    std::uint64_t total_ram_mb{0};
    std::uint64_t available_ram_mb{0};
    std::uint64_t dedicated_gpu_memory_mb{0};
    std::uint64_t system_drive_total_mb{0};
    std::uint64_t system_drive_free_mb{0};
    bool system_drive_space_known{false};
    // DXGI budget minus current usage; zero means unavailable/unknown.
    std::uint64_t available_dedicated_gpu_memory_mb{0};
    // Graphics presentation and AI compute are independent capabilities.
    bool graphics_adapter_available{false};
    bool gpu_compute_available{false};
    bool battery_saver_enabled{false};
    bool battery_saver_state_known{false};
    bool on_battery{false};
    bool power_state_known{false};
    ThermalState thermal_state{ThermalState::Unknown};
};

struct RuntimeProfile {
    PerformanceTier tier{PerformanceTier::Minimal};
    AvatarMode avatar_mode{AvatarMode::TwoDimensional};
    InferenceMode inference_mode{InferenceMode::CloudPreferred};
    std::uint32_t max_parallel_tasks{1};
    std::uint64_t max_local_model_memory_mb{0};
    bool allow_background_heavy_tasks{false};
    bool reduce_animation_rate{true};
};

// Deterministic policy only: it does not probe hardware or change OS settings.
// The caller may re-evaluate it when power, memory or thermal state changes.
// cpu_saturation_threshold_percent must match the active ResourceGovernor policy.
[[nodiscard]] RuntimeProfile select_runtime_profile(
    const HardwareSnapshot& hardware,
    double cpu_saturation_threshold_percent = 85.0);

} // namespace automind::runtime
