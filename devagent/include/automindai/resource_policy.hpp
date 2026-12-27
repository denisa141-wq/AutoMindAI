#pragma once

#include <cstddef>

namespace automindai {

struct ResourceSnapshot {
    double cpu_usage_percent{0.0};
    double memory_usage_percent{0.0};
    bool interactive_workload_active{false};
};

struct ResourcePolicyConfig {
    double max_background_cpu_percent{35.0};
    double max_memory_usage_percent{80.0};
    std::size_t max_concurrent_background_jobs{1};
};

class ResourcePolicy {
public:
    explicit ResourcePolicy(ResourcePolicyConfig config = {});

    [[nodiscard]] bool can_start_background_job(
        const ResourceSnapshot& resources,
        std::size_t active_background_jobs) const noexcept;

    [[nodiscard]] bool can_start_background_job(
        const ResourceSnapshot& resources,
        std::size_t active_background_jobs,
        std::size_t dynamic_job_limit) const noexcept;

private:
    ResourcePolicyConfig config_;
};

} // namespace automindai
