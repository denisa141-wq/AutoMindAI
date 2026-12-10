#include "runtime/platform_hardware.hpp"

#include <algorithm>
#include <cstdint>
#include <iterator>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi1_4.h>
#include <algorithm>
#endif

namespace automind::runtime {
namespace {
#if defined(_WIN32)
std::uint64_t file_time_value(const FILETIME& value) {
    ULARGE_INTEGER converted{};
    converted.LowPart = value.dwLowDateTime;
    converted.HighPart = value.dwHighDateTime;
    return converted.QuadPart;
}
#endif
} // namespace

HardwareSnapshot PlatformHardwareMonitor::sample() {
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

    FILETIME idle_time{}, kernel_time{}, user_time{};
    if (GetSystemTimes(&idle_time, &kernel_time, &user_time) != 0) {
        const std::uint64_t idle = file_time_value(idle_time);
        const std::uint64_t total = file_time_value(kernel_time) + file_time_value(user_time);
        if (cpu_sample_initialized_ && total >= previous_total_100ns_ && idle >= previous_idle_100ns_) {
            const std::uint64_t total_delta = total - previous_total_100ns_;
            const std::uint64_t idle_delta = idle - previous_idle_100ns_;
            if (total_delta > 0U && idle_delta <= total_delta) {
                const double busy = 100.0 * (1.0 - static_cast<double>(idle_delta) / static_cast<double>(total_delta));
                snapshot.cpu_usage_percent = std::clamp(busy, 0.0, 100.0);
                snapshot.cpu_usage_known = true;
            }
        }
        previous_idle_100ns_ = idle;
        previous_total_100ns_ = total;
        cpu_sample_initialized_ = true;
    }
    wchar_t windows_directory[MAX_PATH]{};
    const UINT windows_length = GetWindowsDirectoryW(windows_directory, static_cast<UINT>(std::size(windows_directory)));
    if (windows_length >= 3U && windows_length < std::size(windows_directory) && windows_directory[1] == L':') {
        wchar_t system_root[] = {windows_directory[0], L':', L'\\', L'\0'};
        ULARGE_INTEGER available_bytes{}, total_bytes{}, total_free_bytes{};
        if (GetDiskFreeSpaceExW(system_root, &available_bytes, &total_bytes, &total_free_bytes) != 0) {
            constexpr ULONGLONG bytes_per_mb = 1024ULL * 1024ULL;
            snapshot.system_drive_free_mb = available_bytes.QuadPart / bytes_per_mb;
            snapshot.system_drive_total_mb = total_bytes.QuadPart / bytes_per_mb;
            snapshot.system_drive_space_known = true;
        }
    }

    SYSTEM_POWER_STATUS power_status{};
    if (GetSystemPowerStatus(&power_status) != 0) {
        // ACLineStatus == 0 means the machine is on battery. Unknown (255)
        // is deliberately not treated as either mains or battery power.
        snapshot.power_state_known = power_status.ACLineStatus == 0 ||
            power_status.ACLineStatus == 1;
        snapshot.on_battery = snapshot.power_state_known &&
            power_status.ACLineStatus == 0;
        // SYSTEM_POWER_STATUS exposes the Windows battery-saver flag.
        snapshot.battery_saver_state_known = true;
        snapshot.battery_saver_enabled = power_status.SystemStatusFlag != 0U;
    }

    // DXGI reports display adapters and dedicated video memory. This does
    // not imply CUDA/DirectML/ONNX/Vulkan compute support; that is detected
    // separately by the inference backend when it is initialized.
    IDXGIFactory1* factory = nullptr;
    if (SUCCEEDED(CreateDXGIFactory1(
            __uuidof(IDXGIFactory1),
            reinterpret_cast<void**>(&factory)))) {
        std::uint64_t largest_dedicated_memory_mb = 0;
        for (UINT index = 0; ; ++index) {
            IDXGIAdapter1* adapter = nullptr;
            const HRESULT result = factory->EnumAdapters1(index, &adapter);
            if (result == DXGI_ERROR_NOT_FOUND) {
                break;
            }
            if (FAILED(result) || adapter == nullptr) {
                continue;
            }

            DXGI_ADAPTER_DESC1 description{};
            if (SUCCEEDED(adapter->GetDesc1(&description)) &&
                (description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0U) {
                snapshot.graphics_adapter_available = true;
                constexpr std::uint64_t bytes_per_mb = 1024ULL * 1024ULL;
                const auto dedicated_mb =
                    static_cast<std::uint64_t>(description.DedicatedVideoMemory) /
                    bytes_per_mb;
                if (dedicated_mb > largest_dedicated_memory_mb) {
                    largest_dedicated_memory_mb = dedicated_mb;
                }

                IDXGIAdapter3* adapter3 = nullptr;
                if (SUCCEEDED(adapter->QueryInterface(
                        __uuidof(IDXGIAdapter3),
                        reinterpret_cast<void**>(&adapter3)))) {
                    DXGI_QUERY_VIDEO_MEMORY_INFO memory_info{};
                    if (SUCCEEDED(adapter3->QueryVideoMemoryInfo(
                            0U, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &memory_info))) {
                        const auto available_bytes =
                            memory_info.Budget > memory_info.CurrentUsage
                                ? memory_info.Budget - memory_info.CurrentUsage : 0ULL;
                        const auto available_mb = static_cast<std::uint64_t>(
                            available_bytes / bytes_per_mb);
                        snapshot.available_dedicated_gpu_memory_mb = (std::max)(
                            snapshot.available_dedicated_gpu_memory_mb, available_mb);
                    }
                    adapter3->Release();
                }
            }
            adapter->Release();
        }
        snapshot.dedicated_gpu_memory_mb = largest_dedicated_memory_mb;
        factory->Release();
    }
#endif
    // GPU compute and thermal state remain unavailable until their respective
    // runtime/platform adapters validate those capabilities. Battery-saver
    // state is populated from SYSTEM_POWER_STATUS on Windows.
    return snapshot;
}

HardwareSnapshot collect_hardware_snapshot() {
    PlatformHardwareMonitor one_shot_monitor;
    return one_shot_monitor.sample();
}

} // namespace automind::runtime
