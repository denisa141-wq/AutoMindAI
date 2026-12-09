#pragma once
#include "hardware_profile.hpp"
namespace automindai::hardware {
class HardwareDetector {
public:
    // Read-only discovery; does not install drivers or change system settings.
    [[nodiscard]] static HardwareProfile detect();
};
} // namespace automindai::hardware
