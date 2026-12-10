#pragma once

#include "runtime/hardware_profile.hpp"

#include <cstdint>

namespace automind::runtime {

// Stateful monitor: CPU load requires two samples. The first sample therefore
// reports CPU utilization as unknown instead of fabricating a zero value.
class PlatformHardwareMonitor final {
public:
    [[nodiscard]] HardwareSnapshot sample();

private:
    std::uint64_t previous_idle_100ns_{0};
    std::uint64_t previous_total_100ns_{0};
    bool cpu_sample_initialized_{false};
};

// One-shot compatibility helper. Stateful CPU utilization is available from
// a long-lived PlatformHardwareMonitor instance.
[[nodiscard]] HardwareSnapshot collect_hardware_snapshot();

} // namespace automind::runtime
