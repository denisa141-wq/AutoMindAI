#include "runtime/resource_governor.hpp"

#include <algorithm>
#include <cmath>

namespace automind::runtime {
namespace {

int severity(ResourcePressure pressure) noexcept {
    return static_cast<int>(pressure);
}

} // namespace

bool should_use_cloud_for_resource_limits(
    ResourcePressure pressure, bool cloud_fallback_enabled,
    bool cloud_provider_available, bool local_memory_budget_available) noexcept {
    if (!cloud_fallback_enabled || !cloud_provider_available) return false;
    return pressure == ResourcePressure::Severe ||
        pressure == ResourcePressure::Critical || !local_memory_budget_available;
}

bool should_allow_local_for_resource_limits(
    ResourcePressure pressure, bool local_memory_budget_available) noexcept {
    return local_memory_budget_available &&
        pressure != ResourcePressure::Severe &&
        pressure != ResourcePressure::Critical;
}

ResourceGovernor::ResourceGovernor(ResourceGovernorConfig config)
    : config_(config) {
    config_.samples_to_degrade = std::clamp(config_.samples_to_degrade, 1U, 1000U);
    config_.samples_to_recover = std::clamp(config_.samples_to_recover, 1U, 1000U);
    if (config_.critical_available_ram_mb > config_.low_available_ram_mb) {
        config_.critical_available_ram_mb = config_.low_available_ram_mb;
    }
    if (config_.critical_available_gpu_memory_mb > config_.low_available_gpu_memory_mb) {
        config_.critical_available_gpu_memory_mb = config_.low_available_gpu_memory_mb;
    }
    if (!std::isfinite(config_.high_cpu_usage_percent)) {
        config_.high_cpu_usage_percent = 85.0;
    }
    if (!std::isfinite(config_.critical_cpu_usage_percent)) {
        config_.critical_cpu_usage_percent = 97.0;
    }
    config_.high_cpu_usage_percent = std::clamp(
        config_.high_cpu_usage_percent, 1.0, 100.0);
    config_.critical_cpu_usage_percent = std::clamp(
        config_.critical_cpu_usage_percent,
        config_.high_cpu_usage_percent, 100.0);
}

ResourcePressure ResourceGovernor::observe_pressure(
    const HardwareSnapshot& hardware) const noexcept {
    const bool cpu_metric_invalid = hardware.cpu_usage_known &&
        (!std::isfinite(hardware.cpu_usage_percent) ||
         hardware.cpu_usage_percent < 0.0 ||
         hardware.cpu_usage_percent > 100.0);
    const bool cpu_critical = hardware.cpu_usage_known &&
        !cpu_metric_invalid &&
        hardware.cpu_usage_percent >= config_.critical_cpu_usage_percent;

    if (hardware.thermal_state == ThermalState::Critical || cpu_critical ||
        (hardware.available_ram_mb > 0U &&
         hardware.available_ram_mb < config_.critical_available_ram_mb)) {
        return ResourcePressure::Critical;
    }

    if (cpu_metric_invalid ||
        (hardware.cpu_usage_known &&
         hardware.cpu_usage_percent >= config_.high_cpu_usage_percent) ||
        hardware.thermal_state == ThermalState::Hot ||
        (hardware.available_ram_mb > 0U &&
         hardware.available_ram_mb < config_.low_available_ram_mb) ||
        (hardware.gpu_compute_available &&
         hardware.available_dedicated_gpu_memory_mb > 0U &&
         hardware.available_dedicated_gpu_memory_mb <
             config_.critical_available_gpu_memory_mb) ||
        (hardware.logical_cpu_cores > 0U && hardware.logical_cpu_cores < 2U)) {
        return ResourcePressure::Severe;
    }

    if (hardware.thermal_state == ThermalState::Warm ||
        hardware.battery_saver_enabled ||
        (hardware.power_state_known && hardware.on_battery) ||
        (hardware.gpu_compute_available &&
         hardware.available_dedicated_gpu_memory_mb > 0U &&
         hardware.available_dedicated_gpu_memory_mb <
             config_.low_available_gpu_memory_mb)) {
        return ResourcePressure::Moderate;
    }

    return ResourcePressure::Normal;
}

RuntimeProfile ResourceGovernor::apply_pressure(
    RuntimeProfile profile, ResourcePressure pressure) const noexcept {
    switch (pressure) {
    case ResourcePressure::Normal:
        break;
    case ResourcePressure::Moderate:
        profile.max_parallel_tasks = std::min(profile.max_parallel_tasks, 2U);
        profile.allow_background_heavy_tasks = false;
        profile.reduce_animation_rate = true;
        break;
    case ResourcePressure::Severe:
        profile.tier = PerformanceTier::Minimal;
        profile.avatar_mode = AvatarMode::TwoDimensional;
        profile.inference_mode = InferenceMode::CloudPreferred;
        profile.max_parallel_tasks = 1U;
        profile.max_local_model_memory_mb = 0U;
        profile.allow_background_heavy_tasks = false;
        profile.reduce_animation_rate = true;
        break;
    case ResourcePressure::Critical:
        profile.tier = PerformanceTier::Minimal;
        profile.avatar_mode = AvatarMode::TwoDimensional;
        profile.inference_mode = InferenceMode::CloudPreferred;
        profile.max_parallel_tasks = 1U;
        profile.max_local_model_memory_mb = 0U;
        profile.allow_background_heavy_tasks = false;
        profile.reduce_animation_rate = true;
        break;
    }
    return profile;
}

ResourceGovernorDecision ResourceGovernor::update(const HardwareSnapshot& hardware) {
    const ResourcePressure observed = observe_pressure(hardware);
    const ResourcePressure previous = pressure_;

    if (severity(observed) > severity(pressure_)) {
        recovery_samples_ = 0U;
        if (observed == ResourcePressure::Critical) {
            pressure_ = observed;
            pressure_samples_ = 0U;
        } else {
            pressure_samples_ = std::min(
                pressure_samples_ + 1U, config_.samples_to_degrade);
            if (pressure_samples_ >= config_.samples_to_degrade) {
                pressure_ = observed;
                pressure_samples_ = 0U;
            }
        }
    } else if (severity(observed) < severity(pressure_)) {
        pressure_samples_ = 0U;
        recovery_samples_ = std::min(
            recovery_samples_ + 1U, config_.samples_to_recover);
        if (recovery_samples_ >= config_.samples_to_recover) {
            pressure_ = observed;
            recovery_samples_ = 0U;
        }
    } else {
        pressure_samples_ = 0U;
        recovery_samples_ = 0U;
    }

    ResourceGovernorDecision decision;
    decision.profile = apply_pressure(
        select_runtime_profile(hardware, config_.high_cpu_usage_percent), pressure_);
    decision.pressure = pressure_;
    decision.changed = previous != pressure_;
    decision.pressure_samples = pressure_samples_;
    decision.recovery_samples = recovery_samples_;
    return decision;
}

ResourcePressure ResourceGovernor::current_pressure() const noexcept {
    return pressure_;
}

void ResourceGovernor::reset() noexcept {
    pressure_ = ResourcePressure::Normal;
    pressure_samples_ = 0U;
    recovery_samples_ = 0U;
}

} // namespace automind::runtime
