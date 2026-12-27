#pragma once

#include "automindai/resource_policy.hpp"

#include <cstddef>
#include <mutex>
#include <optional>

namespace automindai {

struct ResourceTelemetry {
    double cpu_usage_percent{0.0};
    double memory_usage_percent{0.0};
    double disk_free_percent{100.0};
    std::optional<double> gpu_usage_percent;
    bool interactive_workload_active{false};
};

class ResourceTelemetryProvider {
public:
    virtual ~ResourceTelemetryProvider() = default;
    [[nodiscard]] virtual std::optional<ResourceTelemetry> sample(
        bool interactive_workload_active = false) = 0;
};

struct ResourceMonitorConfig {
    double cpu_throttle_percent{70.0};
    double cpu_resume_percent{55.0};
    double cpu_critical_percent{90.0};
    double memory_throttle_percent{85.0};
    double memory_resume_percent{75.0};
    double memory_critical_percent{95.0};
    double disk_low_free_percent{10.0};
    double disk_critical_free_percent{2.0};
    double gpu_throttle_percent{90.0};
    std::size_t max_background_jobs{2};
};

enum class ResourceStatus { Normal, Throttled, Critical, Interactive, Invalid };

struct ResourceAssessment {
    ResourceStatus status{ResourceStatus::Invalid};
    std::size_t allowed_background_jobs{0};
    bool pause_background_work{true};
    ResourceSnapshot policy_snapshot{};
};

[[nodiscard]] bool admits_background_job(
    const ResourceAssessment& assessment,
    std::size_t active_background_jobs) noexcept;

class ResourceMonitor {
public:
    explicit ResourceMonitor(ResourceMonitorConfig config = {});

    [[nodiscard]] ResourceAssessment update(const ResourceTelemetry& telemetry);
    [[nodiscard]] ResourceAssessment current() const;

private:
    [[nodiscard]] bool valid(const ResourceTelemetry& telemetry) const noexcept;
    [[nodiscard]] bool critical(const ResourceTelemetry& telemetry) const noexcept;
    [[nodiscard]] bool throttled(const ResourceTelemetry& telemetry) const noexcept;

    ResourceMonitorConfig config_;
    mutable std::mutex mutex_;
    ResourceAssessment current_{};
};

} // namespace automindai
