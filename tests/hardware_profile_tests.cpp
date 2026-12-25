#include "runtime/hardware_profile.hpp"

#include <cassert>

using namespace automind::runtime;

int main() {
    HardwareSnapshot unknown;
    const auto safe = select_runtime_profile(unknown);
    assert(safe.tier == PerformanceTier::Minimal);
    assert(safe.avatar_mode == AvatarMode::TwoDimensional);
    assert(safe.max_parallel_tasks == 1U);

    HardwareSnapshot low_end;
    low_end.logical_cpu_cores = 2;
    low_end.total_ram_mb = 2048;
    low_end.available_ram_mb = 512;
    const auto minimal = select_runtime_profile(low_end);
    assert(minimal.tier == PerformanceTier::Minimal);
    assert(minimal.avatar_mode == AvatarMode::TwoDimensional);
    assert(minimal.inference_mode == InferenceMode::CloudPreferred);
    assert(minimal.max_local_model_memory_mb == 0U);
    assert(!minimal.allow_background_heavy_tasks);

    HardwareSnapshot graphics_only;
    graphics_only.logical_cpu_cores = 6;
    graphics_only.total_ram_mb = 8192;
    graphics_only.available_ram_mb = 4096;
    graphics_only.graphics_adapter_available = true;
    const auto graphics_profile = select_runtime_profile(graphics_only);
    assert(graphics_profile.tier == PerformanceTier::Balanced);
    assert(graphics_profile.avatar_mode == AvatarMode::ThreeDimensional);
    assert(graphics_profile.inference_mode == InferenceMode::CloudPreferred);
    assert(!graphics_profile.reduce_animation_rate);
    assert(!graphics_profile.allow_background_heavy_tasks);

    HardwareSnapshot unknown_power = graphics_only;
    unknown_power.power_state_known = false;
    unknown_power.on_battery = false;
    const auto unknown_power_profile = select_runtime_profile(unknown_power);
    assert(!unknown_power_profile.reduce_animation_rate);
    assert(!unknown_power_profile.allow_background_heavy_tasks);

    HardwareSnapshot balanced_on_battery = graphics_only;
    balanced_on_battery.on_battery = true;
    balanced_on_battery.power_state_known = true;
    const auto battery_profile = select_runtime_profile(balanced_on_battery);
    assert(battery_profile.tier == PerformanceTier::Balanced);
    assert(battery_profile.reduce_animation_rate);
    assert(!battery_profile.allow_background_heavy_tasks);

    HardwareSnapshot compute_only = graphics_only;
    compute_only.graphics_adapter_available = false;
    compute_only.gpu_compute_available = true;
    const auto compute_profile = select_runtime_profile(compute_only);
    assert(compute_profile.avatar_mode == AvatarMode::TwoDimensional);
    assert(compute_profile.inference_mode == InferenceMode::Hybrid);

    HardwareSnapshot capable;
    capable.logical_cpu_cores = 12;
    capable.total_ram_mb = 32768;
    capable.available_ram_mb = 16384;
    capable.dedicated_gpu_memory_mb = 8192;
    capable.graphics_adapter_available = true;
    capable.gpu_compute_available = true;
    capable.power_state_known = true;
    capable.on_battery = false;
    capable.battery_saver_state_known = true;
    capable.cpu_usage_known = true;
    capable.cpu_usage_percent = 10.0;
    capable.thermal_state = ThermalState::Normal;
    capable.available_dedicated_gpu_memory_mb = 4096U;
    const auto high = select_runtime_profile(capable);
    assert(high.tier == PerformanceTier::High);
    assert(high.avatar_mode == AvatarMode::ThreeDimensional);
    assert(high.inference_mode == InferenceMode::LocalPreferred);
    assert(high.max_parallel_tasks == 6U);
    assert(high.max_local_model_memory_mb == 8192U);
    assert(high.allow_background_heavy_tasks);

    HardwareSnapshot unknown_high_power = capable;
    unknown_high_power.power_state_known = false;
    const auto unknown_high_power_profile = select_runtime_profile(unknown_high_power);
    assert(!unknown_high_power_profile.allow_background_heavy_tasks);

    HardwareSnapshot unknown_thermal = capable;
    unknown_thermal.thermal_state = ThermalState::Unknown;
    const auto unknown_thermal_profile = select_runtime_profile(unknown_thermal);
    assert(!unknown_thermal_profile.allow_background_heavy_tasks);

    HardwareSnapshot unknown_battery_saver = capable;
    unknown_battery_saver.battery_saver_state_known = false;
    const auto unknown_saver_profile = select_runtime_profile(unknown_battery_saver);
    assert(!unknown_saver_profile.allow_background_heavy_tasks);

    capable.battery_saver_enabled = true;
    const auto saver = select_runtime_profile(capable);
    assert(saver.tier == PerformanceTier::High);
    assert(!saver.allow_background_heavy_tasks);
    assert(saver.reduce_animation_rate);
    assert(saver.max_parallel_tasks == 2U);

    capable.battery_saver_enabled = false;
    capable.thermal_state = ThermalState::Critical;
    const auto hot = select_runtime_profile(capable);
    assert(hot.tier == PerformanceTier::Minimal);
    assert(!hot.allow_background_heavy_tasks);
    return 0;
}
