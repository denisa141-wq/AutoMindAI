#pragma once

#include "common/error.hpp"
#include "common/result.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <aclapi.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace automind::security::detail {
namespace fs = std::filesystem;

inline common::Result<void> restrict_private_directory(const fs::path& path) {
#ifdef _WIN32
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return common::Result<void>::failure(common::Error::make(common::ErrorCode::Io, "Cannot open process token for directory ACL"));
    DWORD needed = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &needed);
    std::vector<std::uint8_t> buffer(needed);
    if (needed == 0 || !GetTokenInformation(token, TokenUser, buffer.data(), needed, &needed)) {
        CloseHandle(token);
        return common::Result<void>::failure(common::Error::make(common::ErrorCode::Io, "Cannot read current Windows user SID"));
    }
    CloseHandle(token);
    auto* user = reinterpret_cast<TOKEN_USER*>(buffer.data());
    EXPLICIT_ACCESSW entries[2]{};
    entries[0].grfAccessPermissions = FILE_ALL_ACCESS;
    entries[0].grfAccessMode = SET_ACCESS;
    entries[0].grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
    entries[0].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    entries[0].Trustee.TrusteeType = TRUSTEE_IS_USER;
    entries[0].Trustee.ptstrName = static_cast<LPWSTR>(user->User.Sid);
    entries[1].grfAccessPermissions = FILE_ALL_ACCESS;
    entries[1].grfAccessMode = SET_ACCESS;
    entries[1].grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
    entries[1].Trustee.TrusteeForm = TRUSTEE_IS_NAME;
    entries[1].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    entries[1].Trustee.ptstrName = const_cast<LPWSTR>(L"NT AUTHORITY\\SYSTEM");
    PACL acl = nullptr;
    const DWORD acl_result = SetEntriesInAclW(2, entries, nullptr, &acl);
    if (acl_result != ERROR_SUCCESS)
        return common::Result<void>::failure(common::Error::make(common::ErrorCode::Io, "Cannot construct private directory ACL"));
    const DWORD result = SetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
        nullptr, nullptr, acl, nullptr);
    LocalFree(acl);
    if (result != ERROR_SUCCESS)
        return common::Result<void>::failure(common::Error::make(common::ErrorCode::Io, "Cannot apply private directory ACL"));
    return common::Result<void>::success();
#else
    std::error_code ec;
    fs::permissions(path, fs::perms::owner_all, fs::perm_options::replace, ec);
    if (ec) return common::Result<void>::failure(common::Error::make(common::ErrorCode::Io, "Cannot restrict private directory permissions"));
    return common::Result<void>::success();
#endif
}

inline common::Result<fs::path> write_unique_temporary(
    const fs::path& directory, std::string_view stem, std::span<const std::uint8_t> bytes) {
    static std::atomic<std::uint64_t> sequence{0};
    for (unsigned attempt = 0; attempt < 64; ++attempt) {
        const auto suffix = std::to_string(sequence.fetch_add(1, std::memory_order_relaxed));
        const fs::path candidate = directory / (std::string(stem) + "." + suffix + ".tmp");
#ifdef _WIN32
        HANDLE file = CreateFileW(candidate.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_FILE_EXISTS || GetLastError() == ERROR_ALREADY_EXISTS) continue;
            return common::Result<fs::path>::failure(common::Error::make(common::ErrorCode::Io, "Cannot exclusively create temporary file"));
        }
        bool ok = true;
        std::size_t offset = 0;
        while (offset < bytes.size()) {
            const DWORD chunk = static_cast<DWORD>((bytes.size() - offset) > 0x7fffffffU ? 0x7fffffffU : bytes.size() - offset);
            DWORD written = 0;
            if (!WriteFile(file, bytes.data() + offset, chunk, &written, nullptr) || written != chunk) {
                ok = false;
                break;
            }
            offset += written;
        }
        if (ok) ok = FlushFileBuffers(file) != 0;
        CloseHandle(file);
        if (!ok) {
            DeleteFileW(candidate.c_str());
            return common::Result<fs::path>::failure(common::Error::make(common::ErrorCode::Io, "Cannot write temporary file"));
        }
#else
        const int fd = ::open(candidate.c_str(), O_WRONLY | O_CREAT | O_EXCL
#ifdef O_CLOEXEC
                              | O_CLOEXEC
#endif
                              , S_IRUSR | S_IWUSR);
        if (fd < 0) {
            if (errno == EEXIST) continue;
            return common::Result<fs::path>::failure(common::Error::make(common::ErrorCode::Io, "Cannot exclusively create temporary file"));
        }
        bool ok = true;
        std::size_t offset = 0;
        while (offset < bytes.size()) {
            const auto written = ::write(fd, bytes.data() + offset, bytes.size() - offset);
            if (written < 0 && errno == EINTR) continue;
            if (written <= 0) { ok = false; break; }
            offset += static_cast<std::size_t>(written);
        }
        if (ok && ::fsync(fd) != 0) ok = false;
        if (::close(fd) != 0) ok = false;
        if (!ok) {
            std::error_code ignored;
            fs::remove(candidate, ignored);
            return common::Result<fs::path>::failure(common::Error::make(common::ErrorCode::Io, "Cannot write temporary file"));
        }
#endif
        return common::Result<fs::path>::success(candidate);
    }
    return common::Result<fs::path>::failure(common::Error::make(common::ErrorCode::Io, "Could not allocate a unique temporary file"));
}
} // namespace automind::security::detail
