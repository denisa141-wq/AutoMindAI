#include "runtime/resource_governor.hpp"

#include <cassert>
#include <limits>

using namespace automind::runtime;

namespace {

HardwareSnapshot healthy_hardware() {
    HardwareSnapshot hardware;
    hardware.logical_cpu_cores = 8U;
    hardware.total_ram_mb = 16384U;
    hardware.available_ram_mb = 8192U;
    hardware.graphics_adapter_available = true;
    hardware.gpu_compute_available = true;
    hardware.dedicated_gpu_memory_mb = 4096U;
    hardware.available_dedicated_gpu_memory_mb = 2048U;
    hardware.cpu_usage_known = true;
    hardware.cpu_usage_percent = 10.0;
    hardware.thermal_state = ThermalState::Normal;
    hardware.power_state_known = true;
    hardware.on_battery = false;
    hardware.battery_saver_state_known = true;
    return hardware;
}

} // namespace

int main() {
    assert(should_allow_local_for_resource_limits(ResourcePressure::Normal, true));
    assert(should_allow_local_for_resource_limits(ResourcePressure::Moderate, true));
    assert(!should_allow_local_for_resource_limits(ResourcePressure::Severe, true));
    assert(!should_allow_local_for_resource_limits(ResourcePressure::Critical, true));
    assert(!should_allow_local_for_resource_limits(ResourcePressure::Normal, false));

    assert(should_use_cloud_for_resource_limits(
        ResourcePressure::Normal, true, true, false));
    assert(!should_use_cloud_for_resource_limits(
        ResourcePressure::Normal, true, true, true));
    assert(should_use_cloud_for_resource_limits(
        ResourcePressure::Severe, true, true, true));
    assert(!should_use_cloud_for_resource_limits(
        ResourcePressure::Severe, false, true, false));
    assert(!should_use_cloud_for_resource_limits(
        ResourcePressure::Critical, true, false, false));
    ResourceGovernor governor;
    auto hardware = healthy_hardware();

    const auto idle_profile = select_runtime_profile(hardware);
    assert(idle_profile.tier == PerformanceTier::High);
    assert(idle_profile.allow_background_heavy_tasks);

    auto unsafe_background = hardware;
    unsafe_background.cpu_usage_known = false;
    assert(!select_runtime_profile(unsafe_background).allow_background_heavy_tasks);
    unsafe_background = hardware;
    unsafe_background.cpu_usage_percent = 35.0;
    assert(!select_runtime_profile(unsafe_background).allow_background_heavy_tasks);
    unsafe_background = hardware;
    unsafe_background.available_ram_mb = 3072U;
    assert(!select_runtime_profile(unsafe_background).allow_background_heavy_tasks);
    unsafe_background = hardware;
    unsafe_background.available_dedicated_gpu_memory_mb = 512U;
    assert(!select_runtime_profile(unsafe_background).allow_background_heavy_tasks);
    unsafe_background = hardware;
    unsafe_background.thermal_state = ThermalState::Unknown;
    assert(!select_runtime_profile(unsafe_background).allow_background_heavy_tasks);
    unsafe_background = hardware;
    unsafe_background.power_state_known = false;
    assert(!select_runtime_profile(unsafe_background).allow_background_heavy_tasks);

    auto decision = governor.update(hardware);
    assert(decision.pressure == ResourcePressure::Normal);
    assert(!decision.changed);

    hardware.available_ram_mb = 900U;
    decision = governor.update(hardware);
    assert(decision.pressure == ResourcePressure::Normal);
    assert(decision.pressure_samples == 1U);

    decision = governor.update(hardware);
    assert(decision.pressure == ResourcePressure::Severe);
    assert(decision.changed);
    assert(decision.profile.tier == PerformanceTier::Minimal);
    assert(decision.profile.max_parallel_tasks == 1U);
    assert(decision.profile.max_local_model_memory_mb == 0U);
    assert(!decision.profile.allow_background_heavy_tasks);
    assert(decision.profile.reduce_animation_rate);

    hardware.available_ram_mb = 8192U;
    decision = governor.update(hardware);
    assert(decision.pressure == ResourcePressure::Severe);
    assert(decision.recovery_samples == 1U);
    decision = governor.update(hardware);
    decision = governor.update(hardware);
    assert(decision.pressure == ResourcePressure::Severe);
    decision = governor.update(hardware);
    assert(decision.pressure == ResourcePressure::Normal);
    assert(decision.changed);

    hardware.thermal_state = ThermalState::Critical;
    decision = governor.update(hardware);
    assert(decision.pressure == ResourcePressure::Critical);
    assert(decision.profile.avatar_mode == AvatarMode::TwoDimensional);
    assert(decision.profile.max_parallel_tasks == 1U);

    governor.reset();
    assert(governor.current_pressure() == ResourcePressure::Normal);

    // The profile selector must honor the same configurable CPU threshold
    // as the governor; otherwise policy state and effective profile diverge.
    ResourceGovernorConfig custom_threshold_config;
    custom_threshold_config.samples_to_degrade = 1U;
    custom_threshold_config.samples_to_recover = 1U;
    custom_threshold_config.high_cpu_usage_percent = 95.0;
    custom_threshold_config.critical_cpu_usage_percent = 99.0;
    ResourceGovernor custom_threshold_governor(custom_threshold_config);
    auto custom_threshold_hardware = healthy_hardware();
    custom_threshold_hardware.gpu_compute_available = true;
    custom_threshold_hardware.dedicated_gpu_memory_mb = 4096U;
    custom_threshold_hardware.cpu_usage_known = true;
    custom_threshold_hardware.cpu_usage_percent = 90.0;
    auto custom_threshold_decision = custom_threshold_governor.update(custom_threshold_hardware);
    assert(custom_threshold_decision.pressure == ResourcePressure::Normal);
    assert(custom_threshold_decision.profile.tier == PerformanceTier::High);
    assert(custom_threshold_decision.profile.max_parallel_tasks == 4U);
    // A relaxed saturation threshold does not authorize heavy work at 90% CPU.
    assert(!custom_threshold_decision.profile.allow_background_heavy_tasks);

    custom_threshold_hardware.cpu_usage_percent = 96.0;
    custom_threshold_decision = custom_threshold_governor.update(custom_threshold_hardware);
    assert(custom_threshold_decision.pressure == ResourcePressure::Severe);
    assert(!custom_threshold_decision.profile.allow_background_heavy_tasks);

    custom_threshold_hardware.cpu_usage_percent = 99.0;
    custom_threshold_decision = custom_threshold_governor.update(custom_threshold_hardware);
    assert(custom_threshold_decision.pressure == ResourcePressure::Critical);

    ResourceGovernorConfig fast_config;
    fast_config.samples_to_degrade = 1U;
    fast_config.samples_to_recover = 1U;
    ResourceGovernor fast_governor(fast_config);
    hardware = healthy_hardware();
    hardware.battery_saver_enabled = true;
    decision = fast_governor.update(hardware);
    assert(decision.pressure == ResourcePressure::Moderate);
    assert(decision.profile.reduce_animation_rate);
    assert(!decision.profile.allow_background_heavy_tasks);

    hardware.battery_saver_enabled = false;
    hardware.gpu_compute_available = true;
    hardware.available_dedicated_gpu_memory_mb = 300U;
    decision = fast_governor.update(hardware);
    assert(decision.pressure == ResourcePressure::Severe);

    // CPU saturation is a first-class resource pressure and is debounced
    // using the same degradation/recovery hysteresis as RAM/GPU pressure.
    fast_governor.reset();
    hardware = healthy_hardware();
    hardware.cpu_usage_known = true;
    hardware.cpu_usage_percent = 90.0;
    decision = fast_governor.update(hardware);
    assert(decision.pressure == ResourcePressure::Severe);
    assert(!decision.profile.allow_background_heavy_tasks);
    assert(decision.profile.max_parallel_tasks == 1U);

    hardware.cpu_usage_percent = 98.0;
    decision = fast_governor.update(hardware);
    assert(decision.pressure == ResourcePressure::Critical);

    hardware.cpu_usage_percent = 10.0;
    decision = fast_governor.update(hardware);
    assert(decision.pressure == ResourcePressure::Normal);

    // A platform adapter claiming an invalid CPU measurement must fail
    // conservatively rather than interpreting it as an idle processor.
    hardware.cpu_usage_percent = std::numeric_limits<double>::quiet_NaN();
    decision = fast_governor.update(hardware);
    assert(decision.pressure == ResourcePressure::Severe);
    assert(!decision.profile.allow_background_heavy_tasks);

    // Unknown telemetry must not be interpreted as a zero-memory emergency.
    HardwareSnapshot unknown;
    ResourceGovernor unknown_governor;
    decision = unknown_governor.update(unknown);
    assert(decision.pressure == ResourcePressure::Normal);
    assert(decision.profile.tier == PerformanceTier::Minimal);
    return 0;
}
