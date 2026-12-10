#include "runtime/hardware_inventory_windows.hpp"

#include <cassert>

#ifdef _WIN32
int main() {
    const auto inventory =
        automind::runtime::collect_windows_hardware_inventory();

    // CPU topology and physical memory are mandatory Windows API inventory.
    assert(inventory.runtime_snapshot.logical_cpu_cores > 0U);
    assert(inventory.memory_status_available);
    assert(inventory.runtime_snapshot.total_ram_mb > 0U);
    assert(inventory.runtime_snapshot.available_ram_mb > 0U);
    assert(inventory.runtime_snapshot.available_ram_mb <=
           inventory.runtime_snapshot.total_ram_mb);

    // DXGI can be unavailable in virtualized/remote environments. If it is
    // available, all returned adapters must be hardware adapters.
    if (inventory.gpu_enumeration_available) {
        for (const auto& gpu : inventory.gpu_adapters) {
            assert(!gpu.software_adapter);
            assert(!gpu.name.empty());
        }
    }

    // Enumeration is not a compute-runtime test.
    assert(!inventory.runtime_snapshot.gpu_compute_available);
    assert(inventory.runtime_snapshot.graphics_adapter_available ==
           !inventory.gpu_adapters.empty());
    return 0;
}
#else
int main() {
    return 0;
}
#endif
