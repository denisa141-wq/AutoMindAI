#pragma once

#include "runtime/hardware_profile.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace automind::runtime {

struct GpuAdapterInventory {
    std::string name;
    std::uint32_t vendor_id{0};
    std::uint32_t device_id{0};
    std::uint64_t dedicated_memory_mb{0};
    bool software_adapter{false};
};

struct WindowsHardwareInventory {
    HardwareSnapshot runtime_snapshot;
    std::string cpu_name;
    std::vector<GpuAdapterInventory> gpu_adapters;
    bool memory_status_available{false};
    bool power_status_available{false};
    bool gpu_enumeration_available{false};
};

// Read-only Windows inventory. Sensor values that cannot be established from
// these APIs remain unknown; DXGI enumeration alone does not prove compute support.
[[nodiscard]] WindowsHardwareInventory collect_windows_hardware_inventory();

} // namespace automind::runtime
