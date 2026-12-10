#include "runtime/windows_device_inventory.hpp"

#include <cassert>
#include <string>

#ifdef _WIN32
int main() {
    const auto inventory = automind::runtime::collect_windows_device_inventory();

    // Enumeration is bounded and intentionally excludes serial/instance IDs.
    assert(inventory.storage_devices.size() <= 256U);
    assert(inventory.present_devices.size() <= 1024U);

    for (const auto& disk : inventory.storage_devices) {
        assert(!disk.model.empty() || disk.capacity_available);
        assert(disk.capacity_available || disk.capacity_bytes == 0U);
    }
    for (const auto& device : inventory.present_devices) {
        assert(!device.name.empty() || !device.hardware_id.empty());
        assert(device.driver_version_available == !device.driver_version.empty());
    }
    return 0;
}
#else
int main() { return 0; }
#endif
