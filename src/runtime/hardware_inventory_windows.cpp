#include "runtime/hardware_inventory_windows.hpp"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <algorithm>
#include <string>
#include <utility>

#if defined(_MSC_VER)
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "advapi32.lib")
#endif

namespace automind::runtime {
namespace {

using Microsoft::WRL::ComPtr;

std::string toUtf8(const wchar_t* value) {
    if (value == nullptr || *value == L'\0')
        return {};

    const int required = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, nullptr, 0, nullptr, nullptr);
    if (required <= 1)
        return {};

    std::string result(static_cast<std::size_t>(required), '\0');
    const int written = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, value, -1,
        result.data(), required, nullptr, nullptr);
    if (written <= 0)
        return {};
    result.resize(static_cast<std::size_t>(written - 1));
    return result;
}

std::string readCpuName() {
    wchar_t buffer[512]{};
    DWORD bytes = sizeof(buffer);
    const LSTATUS status = RegGetValueW(
        HKEY_LOCAL_MACHINE,
        L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
        L"ProcessorNameString",
        RRF_RT_REG_SZ,
        nullptr,
        buffer,
        &bytes);
    if (status != ERROR_SUCCESS)
        return {};
    return toUtf8(buffer);
}

std::uint64_t bytesToMegabytes(SIZE_T bytes) {
    return static_cast<std::uint64_t>(bytes / (1024ULL * 1024ULL));
}

void collectGpuAdapters(WindowsHardwareInventory& inventory) {
    ComPtr<IDXGIFactory1> factory;
    const HRESULT factoryResult = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
    if (FAILED(factoryResult) || !factory)
        return;

    inventory.gpu_enumeration_available = true;
    for (UINT index = 0;; ++index) {
        ComPtr<IDXGIAdapter1> adapter;
        const HRESULT enumResult = factory->EnumAdapters1(index, &adapter);
        if (enumResult == DXGI_ERROR_NOT_FOUND)
            break;
        if (FAILED(enumResult) || !adapter)
            continue;

        DXGI_ADAPTER_DESC1 description{};
        if (FAILED(adapter->GetDesc1(&description)))
            continue;

        const bool software =
            (description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
        if (software)
            continue;

        GpuAdapterInventory gpu;
        gpu.name = toUtf8(description.Description);
        gpu.vendor_id = description.VendorId;
        gpu.device_id = description.DeviceId;
        gpu.dedicated_memory_mb = bytesToMegabytes(description.DedicatedVideoMemory);
        gpu.software_adapter = false;
        inventory.gpu_adapters.push_back(std::move(gpu));
    }

    std::sort(inventory.gpu_adapters.begin(), inventory.gpu_adapters.end(),
        [](const GpuAdapterInventory& left, const GpuAdapterInventory& right) {
            return left.dedicated_memory_mb > right.dedicated_memory_mb;
        });

    inventory.runtime_snapshot.graphics_adapter_available = !inventory.gpu_adapters.empty();

    if (!inventory.gpu_adapters.empty()) {
        inventory.runtime_snapshot.dedicated_gpu_memory_mb =
            inventory.gpu_adapters.front().dedicated_memory_mb;
    }
}

} // namespace

WindowsHardwareInventory collect_windows_hardware_inventory() {
    WindowsHardwareInventory inventory;

    inventory.runtime_snapshot.logical_cpu_cores =
        static_cast<std::uint32_t>(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
    inventory.cpu_name = readCpuName();

    MEMORYSTATUSEX memoryStatus{};
    memoryStatus.dwLength = sizeof(memoryStatus);
    if (GlobalMemoryStatusEx(&memoryStatus) != FALSE) {
        inventory.memory_status_available = true;
        inventory.runtime_snapshot.total_ram_mb =
            bytesToMegabytes(memoryStatus.ullTotalPhys);
        inventory.runtime_snapshot.available_ram_mb =
            bytesToMegabytes(memoryStatus.ullAvailPhys);
    }

    SYSTEM_POWER_STATUS powerStatus{};
    if (GetSystemPowerStatus(&powerStatus) != FALSE) {
        inventory.power_status_available = true;
        inventory.runtime_snapshot.on_battery = powerStatus.ACLineStatus == 0;
        inventory.runtime_snapshot.battery_saver_enabled =
            (powerStatus.SystemStatusFlag & 0x01U) != 0;
    }

    // DXGI reports adapter inventory and dedicated memory only. Do not mark
    // GPU compute available until a separate compute-runtime probe succeeds.
    inventory.runtime_snapshot.gpu_compute_available = false;
    inventory.runtime_snapshot.thermal_state = ThermalState::Unknown;
    collectGpuAdapters(inventory);

    return inventory;
}

} // namespace automind::runtime

#else

namespace automind::runtime {

WindowsHardwareInventory collect_windows_hardware_inventory() {
    return {};
}

} // namespace automind::runtime

#endif
