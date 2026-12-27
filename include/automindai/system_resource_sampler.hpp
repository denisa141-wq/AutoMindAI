#pragma once

#include "automindai/resource_monitor.hpp"

#include <filesystem>
#include <mutex>
#include <optional>
#include <cstdint>

namespace automindai {

struct SystemResourceSamplerConfig {
    std::filesystem::path monitored_path{"."};
};

class SystemResourceSampler : public ResourceTelemetryProvider {
public:
    explicit SystemResourceSampler(SystemResourceSamplerConfig config = {});

    // The first successful call establishes a CPU baseline and returns no sample.
    [[nodiscard]] std::optional<ResourceTelemetry> sample(
        bool interactive_workload_active = false) override;

private:
    struct CpuCounters {
        std::uint64_t idle{0};
        std::uint64_t total{0};
    };

    [[nodiscard]] static std::optional<CpuCounters> read_cpu_counters();
    [[nodiscard]] static std::optional<double> read_memory_usage_percent();

    SystemResourceSamplerConfig config_;
    std::mutex mutex_;
    std::optional<CpuCounters> previous_cpu_;
};

} // namespace automindai
