#include "runtime/hardware_profile.hpp"

#include <algorithm>
#include <cmath>

namespace automind::runtime {

RuntimeProfile select_runtime_profile(
    const HardwareSnapshot& hardware, double cpu_saturation_threshold_percent) {
    RuntimeProfile profile;

    const bool memory_known = hardware.total_ram_mb > 0;
    const bool memory_constrained = memory_known &&
        (hardware.total_ram_mb < 4096U ||
         hardware.available_ram_mb < 768U ||
         hardware.available_ram_mb > hardware.total_ram_mb);
    const bool cpu_constrained =
        hardware.logical_cpu_cores > 0 && hardware.logical_cpu_cores < 4U;
    const bool cpu_metric_invalid = hardware.cpu_usage_known &&
        (!std::isfinite(hardware.cpu_usage_percent) ||
         hardware.cpu_usage_percent < 0.0 || hardware.cpu_usage_percent > 100.0);
    const double safe_cpu_threshold = std::isfinite(cpu_saturation_threshold_percent)
        ? std::clamp(cpu_saturation_threshold_percent, 1.0, 100.0)
        : 85.0;
    const bool cpu_saturated = hardware.cpu_usage_known &&
        (cpu_metric_invalid || hardware.cpu_usage_percent >= safe_cpu_threshold);
    const bool disk_metric_invalid = hardware.system_drive_space_known &&
        (hardware.system_drive_total_mb == 0U ||
         hardware.system_drive_free_mb > hardware.system_drive_total_mb);
    const bool disk_constrained = hardware.system_drive_space_known &&
        (disk_metric_invalid || hardware.system_drive_free_mb < 2048U);
    const bool thermally_constrained =
        hardware.thermal_state == ThermalState::Warm ||
        hardware.thermal_state == ThermalState::Hot ||
        hardware.thermal_state == ThermalState::Critical;
    const bool power_constrained =
        hardware.battery_saver_enabled ||
        (hardware.power_state_known && hardware.on_battery);
    // Heavy background work requires affirmative evidence that both power
    // sources are safe. Unknown power or battery-saver state fails closed.
    const bool background_power_safe =
        hardware.power_state_known && !hardware.on_battery &&
        hardware.battery_saver_state_known && !hardware.battery_saver_enabled;
    // Heavy background work requires affirmative idle telemetry, not merely
    // the absence of a detected pressure condition. Unknown metrics fail closed.
    const bool background_cpu_safe = hardware.cpu_usage_known &&
        std::isfinite(hardware.cpu_usage_percent) &&
        hardware.cpu_usage_percent >= 0.0 &&
        hardware.cpu_usage_percent <= 25.0;
    const bool background_memory_safe = hardware.available_ram_mb >= 4096U;
    const bool background_gpu_safe = hardware.gpu_compute_available &&
        hardware.available_dedicated_gpu_memory_mb >= 1024U;
    const bool background_thermal_safe = hardware.thermal_state == ThermalState::Normal;

    if (!memory_known || hardware.logical_cpu_cores == 0U ||
        memory_constrained || cpu_constrained ||
        hardware.thermal_state == ThermalState::Critical) {
        profile.tier = PerformanceTier::Minimal;
    } else if (hardware.total_ram_mb >= 8192U &&
               hardware.logical_cpu_cores >= 8U &&
               hardware.gpu_compute_available &&
               hardware.dedicated_gpu_memory_mb >= 2048U &&
               hardware.available_ram_mb >= 2048U &&
               hardware.thermal_state != ThermalState::Hot &&
               hardware.thermal_state != ThermalState::Warm) {
        profile.tier = PerformanceTier::High;
    } else {
        profile.tier = PerformanceTier::Balanced;
    }

    switch (profile.tier) {
    case PerformanceTier::Minimal:
        profile.avatar_mode = AvatarMode::TwoDimensional;
        profile.inference_mode = InferenceMode::CloudPreferred;
        profile.max_parallel_tasks = 1U;
        profile.max_local_model_memory_mb = 0U;
        profile.allow_background_heavy_tasks = false;
        profile.reduce_animation_rate = true;
        break;
    case PerformanceTier::Balanced:
        profile.avatar_mode = hardware.graphics_adapter_available
            ? AvatarMode::ThreeDimensional : AvatarMode::TwoDimensional;
        profile.inference_mode = hardware.gpu_compute_available
            ? InferenceMode::Hybrid : InferenceMode::CloudPreferred;
        profile.max_parallel_tasks = 2U;
        profile.max_local_model_memory_mb = 512U;
        profile.allow_background_heavy_tasks = false;
        // Balanced mode remains fully animated unless power or thermal pressure
        // is explicitly reported by the platform collector.
        profile.reduce_animation_rate = false;
        break;
    case PerformanceTier::High:
        profile.avatar_mode = hardware.graphics_adapter_available
            ? AvatarMode::ThreeDimensional : AvatarMode::TwoDimensional;
        profile.inference_mode = InferenceMode::LocalPreferred;
        profile.max_parallel_tasks = std::clamp(hardware.logical_cpu_cores / 2U, 2U, 8U);
        profile.max_local_model_memory_mb = std::min<std::uint64_t>(
            hardware.available_ram_mb / 2U, 8192U);
        profile.allow_background_heavy_tasks = background_power_safe &&
            background_cpu_safe && background_memory_safe && background_gpu_safe &&
            background_thermal_safe;
        profile.reduce_animation_rate = power_constrained || thermally_constrained;
        break;
    }

    // Resource pressure overrides expensive background work without
    // confusing display graphics capability with AI compute capability.
    if (power_constrained || thermally_constrained || cpu_saturated || disk_constrained) {
        profile.allow_background_heavy_tasks = false;
        profile.reduce_animation_rate = true;
        if (cpu_saturated || disk_constrained) {
            profile.max_parallel_tasks = std::min(profile.max_parallel_tasks, 2U);
        }
        if (profile.tier == PerformanceTier::High) {
            profile.max_parallel_tasks = std::min(profile.max_parallel_tasks, 2U);
        }
    }

    return profile;
}

} // namespace automind::runtime
