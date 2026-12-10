#include "backup/backup_key_store.hpp"

#include <algorithm>
#include <array>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincrypt.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace automind::backup {
namespace {
constexpr std::size_t kKeyBytes = 32U;
constexpr std::array<unsigned char, 8> kMagic{'A','M','K','E','Y','0','0','1'};
}

std::optional<std::vector<std::uint8_t>> PlatformBackupKeyStore::load_existing(
    const std::filesystem::path& key_file, std::string& error) const {
    error.clear();
    if (key_file.empty() || key_file.parent_path().empty()) {
        error = "Backup key path must be inside a private directory";
        return std::nullopt;
    }
#ifndef _WIN32
    std::error_code ec;
    const auto parent_status = std::filesystem::symlink_status(key_file.parent_path(), ec);
    if (ec || std::filesystem::is_symlink(parent_status) ||
        !std::filesystem::is_directory(parent_status)) {
        error = "Backup key directory must be a real directory";
        return std::nullopt;
    }
    struct stat directory_info{};
    if (::stat(key_file.parent_path().c_str(), &directory_info) != 0 ||
        directory_info.st_uid != ::getuid() || (directory_info.st_mode & 0077) != 0) {
        error = "Backup key directory must be private and owned by this user";
        return std::nullopt;
    }
    const int fd = ::open(key_file.c_str(), O_RDONLY | O_CLOEXEC
#ifdef O_NOFOLLOW
                          | O_NOFOLLOW
#endif
    );
    if (fd < 0) {
        error = errno == ENOENT ? "Backup key does not exist" : "Cannot safely open backup key";
        return std::nullopt;
    }
    struct stat info{};
    if (::fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) ||
        info.st_uid != ::getuid() || info.st_nlink != 1 || (info.st_mode & 0077) != 0) {
        ::close(fd);
        error = "Backup key file must be private, regular, and owned by this user";
        return std::nullopt;
    }
    std::vector<std::uint8_t> key(kKeyBytes);
    std::size_t offset = 0U;
    while (offset < key.size()) {
        const auto count = ::read(fd, key.data() + offset, key.size() - offset);
        if (count <= 0) break;
        offset += static_cast<std::size_t>(count);
    }
    std::uint8_t extra{};
    const auto trailing = ::read(fd, &extra, 1U);
    ::close(fd);
    if (offset != key.size() || trailing != 0) {
        secure_clear_key(key);
        error = "Backup key file has an invalid size";
        return std::nullopt;
    }
    return key;
#else
    HANDLE file = CreateFileW(key_file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = GetLastError() == ERROR_FILE_NOT_FOUND
            ? "Backup key does not exist" : "Cannot open protected backup key";
        return std::nullopt;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= static_cast<LONGLONG>(kMagic.size()) ||
        size.QuadPart > 1024 * 1024) {
        CloseHandle(file);
        error = "Protected backup key file has an invalid size";
        return std::nullopt;
    }
    std::vector<unsigned char> blob(static_cast<std::size_t>(size.QuadPart));
    DWORD read_count = 0U;
    const bool read_ok = ReadFile(file, blob.data(), static_cast<DWORD>(blob.size()),
                                  &read_count, nullptr) != 0 && read_count == static_cast<DWORD>(blob.size());
    CloseHandle(file);
    if (!read_ok || !std::equal(kMagic.begin(), kMagic.end(), blob.begin())) {
        error = "Protected backup key file is malformed";
        return std::nullopt;
    }
    DATA_BLOB encrypted{static_cast<DWORD>(blob.size() - kMagic.size()),
                        blob.data() + kMagic.size()};
    DATA_BLOB plain{};
    if (!CryptUnprotectData(&encrypted, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &plain)) {
        error = "Windows DPAPI could not unlock the backup key";
        return std::nullopt;
    }
    std::vector<std::uint8_t> key(plain.pbData, plain.pbData + plain.cbData);
    SecureZeroMemory(plain.pbData, plain.cbData);
    LocalFree(plain.pbData);
    if (key.size() != kKeyBytes) {
        secure_clear_key(key);
        error = "Unlocked backup key has an invalid length";
        return std::nullopt;
    }
    return key;
#endif
}

} // namespace automind::backup
