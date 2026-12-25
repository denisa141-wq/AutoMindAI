#include "runtime/hardware_profile.hpp"
#include "runtime/platform_hardware.hpp"

#include <cassert>
#include <limits>

using namespace automind::runtime;

int main() {
    HardwareSnapshot capable;
    capable.logical_cpu_cores = 12;
    capable.total_ram_mb = 32768;
    capable.available_ram_mb = 16384;
    capable.dedicated_gpu_memory_mb = 8192;
    capable.graphics_adapter_available = true;
    capable.gpu_compute_available = true;
    // Background execution is opt-in: the fixture must prove idle CPU,
    // available dedicated GPU memory, and a known normal thermal state.
    capable.cpu_usage_known = true;
    capable.cpu_usage_percent = 10.0;
    capable.available_dedicated_gpu_memory_mb = 2048U;
    capable.thermal_state = ThermalState::Normal;
    capable.power_state_known = true;
    capable.on_battery = false;
    capable.battery_saver_state_known = true;

    const auto normal = select_runtime_profile(capable);
    assert(normal.tier == PerformanceTier::High);
    assert(normal.max_parallel_tasks == 6U);
    assert(normal.allow_background_heavy_tasks);

    HardwareSnapshot unknown_cpu = capable;
    unknown_cpu.cpu_usage_known = false;
    assert(!select_runtime_profile(unknown_cpu).allow_background_heavy_tasks);

    HardwareSnapshot unknown_gpu_budget = capable;
    unknown_gpu_budget.available_dedicated_gpu_memory_mb = 0U;
    assert(!select_runtime_profile(unknown_gpu_budget).allow_background_heavy_tasks);

    HardwareSnapshot unknown_thermal = capable;
    unknown_thermal.thermal_state = ThermalState::Unknown;
    assert(!select_runtime_profile(unknown_thermal).allow_background_heavy_tasks);

    HardwareSnapshot cpu_saturated = capable;
    cpu_saturated.cpu_usage_known = true;
    cpu_saturated.cpu_usage_percent = 96.0;
    const auto cpu_limited = select_runtime_profile(cpu_saturated);
    assert(cpu_limited.tier == PerformanceTier::High);
    assert(cpu_limited.max_parallel_tasks <= 2U);
    assert(cpu_limited.reduce_animation_rate);
    assert(!cpu_limited.allow_background_heavy_tasks);

    HardwareSnapshot high_cpu = capable;
    high_cpu.cpu_usage_known = true;
    high_cpu.cpu_usage_percent = 86.0;
    const auto high_cpu_profile = select_runtime_profile(high_cpu);
    assert(high_cpu_profile.max_parallel_tasks <= 2U);
    assert(!high_cpu_profile.allow_background_heavy_tasks);

    const auto custom_cpu_threshold = select_runtime_profile(high_cpu, 95.0);
    assert(custom_cpu_threshold.tier == PerformanceTier::High);
    assert(custom_cpu_threshold.max_parallel_tasks == 6U);
    // CPU saturation threshold does not override the stricter idle-work cap.
    assert(!custom_cpu_threshold.allow_background_heavy_tasks);

    HardwareSnapshot exhausted_memory = capable;
    exhausted_memory.available_ram_mb = 0U;
    const auto memory_limited = select_runtime_profile(exhausted_memory);
    assert(memory_limited.tier == PerformanceTier::Minimal);
    assert(!memory_limited.allow_background_heavy_tasks);

    HardwareSnapshot low_disk = capable;
    low_disk.system_drive_space_known = true;
    low_disk.system_drive_total_mb = 512000U;
    low_disk.system_drive_free_mb = 1024U;
    const auto disk_limited = select_runtime_profile(low_disk);
    assert(disk_limited.max_parallel_tasks <= 2U);
    assert(disk_limited.reduce_animation_rate);
    assert(!disk_limited.allow_background_heavy_tasks);

    HardwareSnapshot invalid_disk = capable;
    invalid_disk.system_drive_space_known = true;
    invalid_disk.system_drive_total_mb = 1000U;
    invalid_disk.system_drive_free_mb = 2000U;
    const auto invalid_disk_profile = select_runtime_profile(invalid_disk);
    assert(invalid_disk_profile.max_parallel_tasks <= 2U);
    assert(!invalid_disk_profile.allow_background_heavy_tasks);

    HardwareSnapshot invalid_metrics = capable;
    invalid_metrics.cpu_usage_known = true;
    invalid_metrics.cpu_usage_percent = std::numeric_limits<double>::quiet_NaN();
    // Invalid telemetry is treated conservatively by the policy.
    const auto invalid_profile = select_runtime_profile(invalid_metrics);
    assert(invalid_profile.max_parallel_tasks <= 2U);
    assert(!invalid_profile.allow_background_heavy_tasks);

    PlatformHardwareMonitor monitor;
    const auto first_sample = monitor.sample();
    assert(!first_sample.cpu_usage_known);
#if !defined(_WIN32)
    assert(first_sample.logical_cpu_cores == 0U);
    assert(!first_sample.system_drive_space_known);
#endif
    return 0;
}
