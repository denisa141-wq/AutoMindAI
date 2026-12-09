#include "runtime/platform_hardware.hpp"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace automind::runtime {

HardwareSnapshot collect_hardware_snapshot() {
    HardwareSnapshot snapshot;
#if defined(_WIN32)
    SYSTEM_INFO system_info{};
    GetSystemInfo(&system_info);
    snapshot.logical_cpu_cores = system_info.dwNumberOfProcessors;

    MEMORYSTATUSEX memory_status{};
    memory_status.dwLength = sizeof(memory_status);
    if (GlobalMemoryStatusEx(&memory_status) != 0) {
        constexpr ULONGLONG bytes_per_mb = 1024ULL * 1024ULL;
        snapshot.total_ram_mb = memory_status.ullTotalPhys / bytes_per_mb;
        snapshot.available_ram_mb = memory_status.ullAvailPhys / bytes_per_mb;
    }

    SYSTEM_POWER_STATUS power_status{};
    if (GetSystemPowerStatus(&power_status) != 0) {
        // ACLineStatus == 0 means the machine is on battery. Unknown (255)
        // is deliberately not treated as either mains or battery power.
        snapshot.on_battery = power_status.ACLineStatus == 0;
    }
#endif
    // GPU compute, dedicated VRAM, battery-saver and thermal state are left
    // unknown until a validated backend/platform-specific adapter is present.
    return snapshot;
}

} // namespace automind::runtime
