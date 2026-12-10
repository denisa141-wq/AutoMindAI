#include "runtime/resource_governor.hpp"

#include <cassert>

using namespace automind::runtime;

namespace {

HardwareSnapshot healthy_hardware() {
    HardwareSnapshot hardware;
    hardware.logical_cpu_cores = 8U;
    hardware.total_ram_mb = 16384U;
    hardware.available_ram_mb = 8192U;
    hardware.graphics_adapter_available = true;
    hardware.power_state_known = true;
    hardware.on_battery = false;
    hardware.battery_saver_state_known = true;
    return hardware;
}

} // namespace

int main() {
    ResourceGovernor governor;
    auto hardware = healthy_hardware();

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

    // Unknown telemetry must not be interpreted as a zero-memory emergency.
    HardwareSnapshot unknown;
    ResourceGovernor unknown_governor;
    decision = unknown_governor.update(unknown);
    assert(decision.pressure == ResourcePressure::Normal);
    assert(decision.profile.tier == PerformanceTier::Minimal);
    return 0;
}
