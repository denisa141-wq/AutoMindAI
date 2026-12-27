#include "automindai/resource_policy.hpp"

#include <cmath>
#include <stdexcept>

namespace automindai {

ResourcePolicy::ResourcePolicy(ResourcePolicyConfig config)
    : config_(config) {
    if (!std::isfinite(config_.max_background_cpu_percent) ||
        !std::isfinite(config_.max_memory_usage_percent) ||
        config_.max_background_cpu_percent < 0.0 ||
        config_.max_background_cpu_percent > 100.0 ||
        config_.max_memory_usage_percent < 0.0 ||
        config_.max_memory_usage_percent > 100.0 ||
        config_.max_concurrent_background_jobs == 0) {
        throw std::invalid_argument("Invalid resource policy configuration");
    }
}

bool ResourcePolicy::can_start_background_job(
    const ResourceSnapshot& resources,
    const std::size_t active_background_jobs) const noexcept {
    return can_start_background_job(resources, active_background_jobs,
                                    config_.max_concurrent_background_jobs);
}

bool ResourcePolicy::can_start_background_job(
    const ResourceSnapshot& resources,
    const std::size_t active_background_jobs,
    const std::size_t dynamic_job_limit) const noexcept {
    if (!std::isfinite(resources.cpu_usage_percent) ||
        !std::isfinite(resources.memory_usage_percent) ||
        resources.cpu_usage_percent < 0.0 ||
        resources.cpu_usage_percent > 100.0 ||
        resources.memory_usage_percent < 0.0 ||
        resources.memory_usage_percent > 100.0) {
        return false;
    }

    if (resources.interactive_workload_active ||
        resources.cpu_usage_percent > config_.max_background_cpu_percent ||
        resources.memory_usage_percent >= config_.max_memory_usage_percent ||
        dynamic_job_limit == 0 ||
        active_background_jobs >= config_.max_concurrent_background_jobs ||
        active_background_jobs >= dynamic_job_limit) {
        return false;
    }

    return true;
}

} // namespace automindai
