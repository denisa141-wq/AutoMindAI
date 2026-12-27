#include "automindai/resource_aware_scheduler.hpp"

#include <limits>

namespace automindai {

ResourceAwareScheduler::ResourceAwareScheduler(
    Scheduler& scheduler,
    ResourceTelemetryProvider& telemetry_provider,
    ResourceMonitor& monitor,
    ResourcePolicyConfig policy_config)
    : scheduler_(scheduler),
      telemetry_provider_(telemetry_provider),
      monitor_(monitor),
      policy_(policy_config) {}

std::size_t ResourceAwareScheduler::refresh_state_locked(
    const bool interactive_workload_active) {
    std::optional<ResourceTelemetry> telemetry;
    try {
        telemetry = telemetry_provider_.sample(interactive_workload_active);
    } catch (...) {
        telemetry.reset();
    }
    if (!telemetry) {
        ResourceTelemetry invalid_telemetry{};
        invalid_telemetry.cpu_usage_percent = std::numeric_limits<double>::quiet_NaN();
        last_assessment_ = monitor_.update(invalid_telemetry);
        scheduler_.set_resource_background_paused(true);
        return 0;
    }

    // The host's explicit interaction signal is authoritative even when a
    // telemetry provider does not copy the argument into its sample.
    telemetry->interactive_workload_active =
        telemetry->interactive_workload_active || interactive_workload_active;
    last_assessment_ = monitor_.update(*telemetry);
    std::size_t allowed_background_jobs =
        last_assessment_->allowed_background_jobs;

    if (!last_assessment_->pause_background_work) {
        const auto active = scheduler_.active_background_jobs();
        if (!policy_.can_start_background_job(
                last_assessment_->policy_snapshot, active,
                allowed_background_jobs)) {
            allowed_background_jobs = 0;
        }
    }

    // Capacity exhaustion blocks new admissions but must not suspend work
    // already running. Only the monitor's explicit pause signal pauses handlers.
    scheduler_.set_resource_background_paused(last_assessment_->pause_background_work);
    return allowed_background_jobs;
}

void ResourceAwareScheduler::refresh_state(
    const bool interactive_workload_active) {
    std::lock_guard lock(mutex_);
    (void)refresh_state_locked(interactive_workload_active);
}

std::optional<ScheduledTask> ResourceAwareScheduler::take_next(
    const bool interactive_workload_active) {
    std::lock_guard lock(mutex_);
    const auto allowed_background_jobs =
        refresh_state_locked(interactive_workload_active);
    return scheduler_.take_next(allowed_background_jobs);
}

std::optional<ScheduledTask> ResourceAwareScheduler::take_next_interactive(
    const bool interactive_workload_active) {
    std::lock_guard lock(mutex_);
    (void)refresh_state_locked(interactive_workload_active);
    return scheduler_.take_next(0);
}


std::optional<ResourceAssessment>
ResourceAwareScheduler::current_assessment() const {
    std::lock_guard lock(mutex_);
    return last_assessment_;
}

} // namespace automindai
