#pragma once

#include "automindai/resource_monitor.hpp"
#include "automindai/resource_policy.hpp"
#include "automindai/scheduler.hpp"

#include <cstddef>
#include <mutex>
#include <optional>

namespace automindai {

class ResourceAwareScheduler {
public:
    ResourceAwareScheduler(Scheduler& scheduler,
                           ResourceTelemetryProvider& telemetry_provider,
                           ResourceMonitor& monitor,
                           ResourcePolicyConfig policy_config = {});

    // Returns interactive tasks during pressure, but admits background tasks
    // only within the latest telemetry-derived concurrency limit.
    [[nodiscard]] std::optional<ScheduledTask> take_next(
        bool interactive_workload_active = false);

    // Admit only High/Critical tasks without forcing the resource monitor into
    // an interactive state; used by reserved worker-pool slots.
    [[nodiscard]] std::optional<ScheduledTask> take_next_interactive(
        bool interactive_workload_active = false);

    // Refresh resource and interactive state while a cooperative handler runs.
    void refresh_state(bool interactive_workload_active = false);

    [[nodiscard]] std::optional<ResourceAssessment> current_assessment() const;

private:
    Scheduler& scheduler_;
    ResourceTelemetryProvider& telemetry_provider_;
    ResourceMonitor& monitor_;
    ResourcePolicy policy_;
    mutable std::mutex mutex_;
    std::optional<ResourceAssessment> last_assessment_;

    [[nodiscard]] std::size_t refresh_state_locked(bool interactive_workload_active);
};

} // namespace automindai
