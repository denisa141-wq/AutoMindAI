#include "automindai/resource_monitor.hpp"

#include <cmath>
#include <stdexcept>

namespace automindai {
namespace {

bool percentage(const double value) {
    return std::isfinite(value) && value >= 0.0 && value <= 100.0;
}

} // namespace

bool admits_background_job(const ResourceAssessment& assessment,
                           const std::size_t active_background_jobs) noexcept {
    return !assessment.pause_background_work &&
           active_background_jobs < assessment.allowed_background_jobs;
}

ResourceMonitor::ResourceMonitor(ResourceMonitorConfig config)
    : config_(config) {
    const bool valid_thresholds =
        percentage(config_.cpu_resume_percent) &&
        percentage(config_.cpu_throttle_percent) &&
        percentage(config_.cpu_critical_percent) &&
        percentage(config_.memory_resume_percent) &&
        percentage(config_.memory_throttle_percent) &&
        percentage(config_.memory_critical_percent) &&
        percentage(config_.disk_low_free_percent) &&
        percentage(config_.disk_critical_free_percent) &&
        percentage(config_.gpu_throttle_percent) &&
        config_.cpu_resume_percent < config_.cpu_throttle_percent &&
        config_.cpu_throttle_percent < config_.cpu_critical_percent &&
        config_.memory_resume_percent < config_.memory_throttle_percent &&
        config_.memory_throttle_percent < config_.memory_critical_percent &&
        config_.disk_critical_free_percent < config_.disk_low_free_percent &&
        config_.max_background_jobs > 0;
    if (!valid_thresholds) {
        throw std::invalid_argument("Invalid resource monitor configuration");
    }
}

bool ResourceMonitor::valid(const ResourceTelemetry& telemetry) const noexcept {
    return percentage(telemetry.cpu_usage_percent) &&
           percentage(telemetry.memory_usage_percent) &&
           percentage(telemetry.disk_free_percent) &&
           (!telemetry.gpu_usage_percent ||
            percentage(*telemetry.gpu_usage_percent));
}

bool ResourceMonitor::critical(const ResourceTelemetry& telemetry) const noexcept {
    return telemetry.cpu_usage_percent >= config_.cpu_critical_percent ||
           telemetry.memory_usage_percent >= config_.memory_critical_percent ||
           telemetry.disk_free_percent <= config_.disk_critical_free_percent;
}

bool ResourceMonitor::throttled(const ResourceTelemetry& telemetry) const noexcept {
    return telemetry.cpu_usage_percent >= config_.cpu_throttle_percent ||
           telemetry.memory_usage_percent >= config_.memory_throttle_percent ||
           telemetry.disk_free_percent <= config_.disk_low_free_percent ||
           (telemetry.gpu_usage_percent &&
            *telemetry.gpu_usage_percent >= config_.gpu_throttle_percent);
}

ResourceAssessment ResourceMonitor::update(const ResourceTelemetry& telemetry) {
    std::lock_guard lock(mutex_);
    ResourceAssessment next;
    next.policy_snapshot = {
        telemetry.cpu_usage_percent,
        telemetry.memory_usage_percent,
        telemetry.interactive_workload_active
    };

    if (!valid(telemetry)) {
        next.status = ResourceStatus::Invalid;
    } else if (telemetry.interactive_workload_active) {
        next.status = ResourceStatus::Interactive;
    } else if (critical(telemetry)) {
        next.status = ResourceStatus::Critical;
    } else {
        const bool was_restricted = current_.status == ResourceStatus::Throttled ||
                                    current_.status == ResourceStatus::Critical ||
                                    current_.status == ResourceStatus::Invalid ||
                                    current_.status == ResourceStatus::Interactive;
        const bool below_resume =
            telemetry.cpu_usage_percent < config_.cpu_resume_percent &&
            telemetry.memory_usage_percent < config_.memory_resume_percent &&
            telemetry.disk_free_percent > config_.disk_low_free_percent &&
            (!telemetry.gpu_usage_percent ||
             *telemetry.gpu_usage_percent < config_.gpu_throttle_percent);
        if (throttled(telemetry) || (was_restricted && !below_resume)) {
            next.status = ResourceStatus::Throttled;
        } else {
            next.status = ResourceStatus::Normal;
        }
    }

    switch (next.status) {
    case ResourceStatus::Normal:
        next.allowed_background_jobs = config_.max_background_jobs;
        next.pause_background_work = false;
        break;
    case ResourceStatus::Throttled:
        next.allowed_background_jobs = 1;
        next.pause_background_work = false;
        break;
    case ResourceStatus::Critical:
    case ResourceStatus::Interactive:
    case ResourceStatus::Invalid:
        next.allowed_background_jobs = 0;
        next.pause_background_work = true;
        break;
    }

    current_ = next;
    return current_;
}

ResourceAssessment ResourceMonitor::current() const {
    std::lock_guard lock(mutex_);
    return current_;
}

} // namespace automindai
