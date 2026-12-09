#pragma once

#include "runtime/hardware_profile.hpp"

namespace automind::runtime {

// Collects only metrics exposed by the current platform adapter. Unsupported
// metrics remain unknown (zero/false/ThermalState::Unknown).
[[nodiscard]] HardwareSnapshot collect_hardware_snapshot();

} // namespace automind::runtime
