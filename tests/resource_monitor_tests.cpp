#include "automindai/resource_monitor.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <stdexcept>

using automindai::ResourceMonitor;
using automindai::ResourceMonitorConfig;
using automindai::ResourcePolicy;
using automindai::ResourceStatus;

int main() {
    ResourceMonitor monitor;

    auto state = monitor.update({20.0, 40.0, 70.0, 30.0, false});
    assert(state.status == ResourceStatus::Normal);
    assert(state.allowed_background_jobs == 2);
    assert(!state.pause_background_work);

    const ResourcePolicy policy({100.0, 100.0, 2});
    assert(policy.can_start_background_job(state.policy_snapshot, 0,
                                           state.allowed_background_jobs));

    state = monitor.update({75.0, 40.0, 70.0, 30.0, false});
    assert(state.status == ResourceStatus::Throttled);
    assert(state.allowed_background_jobs == 1);
    assert(policy.can_start_background_job(state.policy_snapshot, 0,
                                           state.allowed_background_jobs));
    assert(!policy.can_start_background_job(state.policy_snapshot, 1,
                                            state.allowed_background_jobs));

    state = monitor.update({60.0, 40.0, 70.0, 30.0, false});
    assert(state.status == ResourceStatus::Throttled);
    state = monitor.update({50.0, 40.0, 70.0, 30.0, false});
    assert(state.status == ResourceStatus::Normal);

    state = monitor.update({95.0, 40.0, 70.0, 30.0, false});
    assert(state.status == ResourceStatus::Critical);
    assert(state.pause_background_work);
    assert(state.allowed_background_jobs == 0);

    state = monitor.update({20.0, 40.0, 70.0, 30.0, true});
    assert(state.status == ResourceStatus::Interactive);
    assert(state.pause_background_work);
    state = monitor.update({60.0, 40.0, 70.0, 30.0, false});
    assert(state.status == ResourceStatus::Throttled);
    state = monitor.update({50.0, 40.0, 70.0, 30.0, false});
    assert(state.status == ResourceStatus::Normal);

    state = monitor.update({20.0, 40.0, 1.0, std::nullopt, false});
    assert(state.status == ResourceStatus::Critical);
    assert(state.allowed_background_jobs == 0);

    state = monitor.update({20.0, 40.0, 70.0, 101.0, false});
    assert(state.status == ResourceStatus::Invalid);
    assert(state.pause_background_work);

    // Invalid telemetry pauses background work. Recovery must pass the
    // resume thresholds rather than immediately returning to Normal.
    state = monitor.update({60.0, 40.0, 70.0, 30.0, false});
    assert(state.status == ResourceStatus::Throttled);
    assert(state.allowed_background_jobs == 1);
    state = monitor.update({50.0, 40.0, 70.0, 30.0, false});
    assert(state.status == ResourceStatus::Normal);

    bool rejected_config = false;
    try {
        ResourceMonitorConfig invalid_config;
        invalid_config.cpu_throttle_percent = 70.0;
        invalid_config.cpu_resume_percent = 75.0;
        ResourceMonitor invalid(invalid_config);
        (void)invalid;
    } catch (const std::invalid_argument&) {
        rejected_config = true;
    }
    assert(rejected_config);
    return 0;
}
