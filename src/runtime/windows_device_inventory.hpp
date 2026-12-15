#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace automind::runtime {

struct StorageDeviceInventory {
    std::string model;
    std::string vendor;
    std::string firmware_revision;
    std::string bus_type;
    std::uint64_t capacity_bytes{0};
    bool capacity_available{false};
};

struct PnpDeviceInventory {
    std::string name;
    std::string manufacturer;
    std::string hardware_id;
    std::string driver_provider;
    std::string driver_version;
    std::string class_name;
    bool driver_version_available{false};
};

struct WindowsDeviceInventory {
    std::vector<StorageDeviceInventory> storage_devices;
    std::vector<PnpDeviceInventory> present_devices;
    bool storage_enumeration_available{false};
    bool pnp_enumeration_available{false};
};

// Read-only inventory. Device serial numbers and unique instance identifiers
// are deliberately not collected or returned.
[[nodiscard]] WindowsDeviceInventory collect_windows_device_inventory();

} // namespace automind::runtime
