#include "runtime/windows_device_inventory.hpp"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <setupapi.h>
#include <ntddstor.h>
#include <winioctl.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "advapi32.lib")

namespace automind::runtime {
namespace {

std::string toUtf8(const wchar_t* value) {
    if (value == nullptr || *value == L'\0')
        return {};
    const int required = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
        value, -1, nullptr, 0, nullptr, nullptr);
    if (required <= 1)
        return {};
    std::string result(static_cast<std::size_t>(required), '\0');
    const int written = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
        value, -1, result.data(), required, nullptr, nullptr);
    if (written <= 0)
        return {};
    result.resize(static_cast<std::size_t>(written - 1));
    return result;
}

std::string deviceProperty(HDEVINFO set, SP_DEVINFO_DATA& device, DWORD property) {
    DWORD type = 0;
    DWORD required = 0;
    SetupDiGetDeviceRegistryPropertyW(set, &device, property, &type,
        nullptr, 0, &required);
    if (required == 0 || required > 64U * 1024U)
        return {};
    std::vector<BYTE> buffer(required + sizeof(wchar_t), 0);
    if (!SetupDiGetDeviceRegistryPropertyW(set, &device, property, &type,
        buffer.data(), static_cast<DWORD>(buffer.size()), nullptr))
        return {};
    if (type != REG_SZ && type != REG_EXPAND_SZ && type != REG_MULTI_SZ)
        return {};
    const auto* text = reinterpret_cast<const wchar_t*>(buffer.data());
    if (type == REG_MULTI_SZ && *text == L'\0')
        return {};
    return toUtf8(text);
}

std::wstring utf8ToWide(const std::string& value) {
    const int required = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        value.c_str(), -1, nullptr, 0);
    if (required <= 1)
        return {};
    std::wstring result(static_cast<std::size_t>(required), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.c_str(),
        -1, result.data(), required) <= 0)
        return {};
    result.resize(static_cast<std::size_t>(required - 1));
    return result;
}

std::string readDriverRegistryValue(const std::string& driverKeyUtf8, const wchar_t* valueName) {
    const std::wstring driverKey = utf8ToWide(driverKeyUtf8);
    if (driverKey.empty())
        return {};
    const std::wstring path = L"SYSTEM\\CurrentControlSet\\Control\\Class\\" + driverKey;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return {};
    wchar_t value[256]{};
    DWORD bytes = sizeof(value);
    const LSTATUS status = RegQueryValueExW(key, valueName, nullptr, nullptr,
        reinterpret_cast<BYTE*>(value), &bytes);
    RegCloseKey(key);
    return status == ERROR_SUCCESS ? toUtf8(value) : std::string{};
}

std::string busTypeName(STORAGE_BUS_TYPE bus) {
    switch (bus) {
    case BusTypeScsi: return "SCSI";
    case BusTypeAtapi: return "ATAPI";
    case BusTypeAta: return "ATA";
    case BusTypeUsb: return "USB";
    case BusTypeSata: return "SATA";
    case BusTypeSd: return "SD";
    case BusTypeMmc: return "MMC";
    case BusTypeVirtual: return "Virtual";
    case BusTypeFileBackedVirtual: return "FileBackedVirtual";
    case BusTypeSpaces: return "StorageSpaces";
    case BusTypeNvme: return "NVMe";
    case BusTypeRaid: return "RAID";
    default: return "Unknown";
    }
}

void collectStorage(WindowsDeviceInventory& inventory) {
    HDEVINFO set = SetupDiGetClassDevsW(&GUID_DEVINTERFACE_DISK, nullptr, nullptr,
        DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE)
        return;
    inventory.storage_enumeration_available = true;

    for (DWORD index = 0; index < 256; ++index) {
        SP_DEVICE_INTERFACE_DATA interfaceData{};
        interfaceData.cbSize = sizeof(interfaceData);
        if (!SetupDiEnumDeviceInterfaces(set, nullptr, &GUID_DEVINTERFACE_DISK,
            index, &interfaceData)) {
            if (GetLastError() == ERROR_NO_MORE_ITEMS)
                break;
            continue;
        }

        DWORD required = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &interfaceData, nullptr, 0, &required, nullptr);
        if (required < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W) || required > 64U * 1024U)
            continue;
        std::vector<BYTE> detailBuffer(required, 0);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(detailBuffer.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &interfaceData, detail, required, nullptr, nullptr))
            continue;

        HANDLE disk = CreateFileW(detail->DevicePath, 0,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (disk == INVALID_HANDLE_VALUE)
            continue;

        StorageDeviceInventory item;
        STORAGE_PROPERTY_QUERY query{};
        query.PropertyId = StorageDeviceProperty;
        query.QueryType = PropertyStandardQuery;
        BYTE descriptorBuffer[4096]{};
        DWORD returned = 0;
        if (DeviceIoControl(disk, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof(query),
            descriptorBuffer, sizeof(descriptorBuffer), &returned, nullptr) &&
            returned >= sizeof(STORAGE_DEVICE_DESCRIPTOR)) {
            const auto* descriptor =
                reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR*>(descriptorBuffer);
            const auto readField = [&](DWORD offset) -> std::string {
                if (offset == 0 || offset >= returned)
                    return {};
                const char* field = reinterpret_cast<const char*>(descriptorBuffer + offset);
                const std::size_t remaining = returned - offset;
                const void* terminator = std::memchr(field, 0, remaining);
                if (terminator == nullptr)
                    return {};
                return std::string(field, static_cast<const char*>(terminator) - field);
            };
            item.vendor = readField(descriptor->VendorIdOffset);
            item.model = readField(descriptor->ProductIdOffset);
            item.firmware_revision = readField(descriptor->ProductRevisionOffset);
            item.bus_type = busTypeName(descriptor->BusType);
        }

        GET_LENGTH_INFORMATION lengthInfo{};
        if (DeviceIoControl(disk, IOCTL_DISK_GET_LENGTH_INFO, nullptr, 0,
            &lengthInfo, sizeof(lengthInfo), &returned, nullptr) &&
            lengthInfo.Length.QuadPart >= 0) {
            item.capacity_bytes = static_cast<std::uint64_t>(lengthInfo.Length.QuadPart);
            item.capacity_available = true;
        }
        CloseHandle(disk);

        if (!item.model.empty() || item.capacity_available)
            inventory.storage_devices.push_back(std::move(item));
    }

    SetupDiDestroyDeviceInfoList(set);
}

void collectPresentDevices(WindowsDeviceInventory& inventory) {
    HDEVINFO set = SetupDiGetClassDevsW(nullptr, nullptr, nullptr,
        DIGCF_ALLCLASSES | DIGCF_PRESENT);
    if (set == INVALID_HANDLE_VALUE)
        return;
    inventory.pnp_enumeration_available = true;

    for (DWORD index = 0; index < 1024; ++index) {
        SP_DEVINFO_DATA device{};
        device.cbSize = sizeof(device);
        if (!SetupDiEnumDeviceInfo(set, index, &device)) {
            if (GetLastError() == ERROR_NO_MORE_ITEMS)
                break;
            continue;
        }

        PnpDeviceInventory item;
        item.name = deviceProperty(set, device, SPDRP_DEVICEDESC);
        item.manufacturer = deviceProperty(set, device, SPDRP_MFG);
        item.hardware_id = deviceProperty(set, device, SPDRP_HARDWAREID);
        item.class_name = deviceProperty(set, device, SPDRP_CLASS);
        const std::string driverKey = deviceProperty(set, device, SPDRP_DRIVER);
        item.driver_provider = readDriverRegistryValue(driverKey, L"ProviderName");
        item.driver_version = readDriverRegistryValue(driverKey, L"DriverVersion");
        item.driver_version_available = !item.driver_version.empty();

        if (!item.name.empty() || !item.hardware_id.empty())
            inventory.present_devices.push_back(std::move(item));
    }
    SetupDiDestroyDeviceInfoList(set);
}

} // namespace

WindowsDeviceInventory collect_windows_device_inventory() {
    WindowsDeviceInventory inventory;
    collectStorage(inventory);
    collectPresentDevices(inventory);
    return inventory;
}

} // namespace automind::runtime

#else

namespace automind::runtime {
WindowsDeviceInventory collect_windows_device_inventory() { return {}; }
} // namespace automind::runtime

#endif
