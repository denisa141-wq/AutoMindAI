#include "backup/backup_key_store.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <openssl/rand.h>
#endif

namespace automind::backup {
namespace {
constexpr std::size_t kKeyBytes = 32U;
constexpr std::array<unsigned char, 8> kMagic{'A','M','K','E','Y','0','0','1'};

#ifdef _WIN32
std::optional<std::vector<std::uint8_t>> load_windows(const std::filesystem::path& path,
                                                       std::string& error) {
    std::ifstream input(path, std::ios::binary);
    if (!input) { error = "Cannot open protected key file"; return std::nullopt; }
    std::vector<unsigned char> blob((std::istreambuf_iterator<char>(input)), {});
    if (input.bad() || blob.size() <= kMagic.size() ||
        !std::equal(kMagic.begin(), kMagic.end(), blob.begin())) {
        error = "Protected key file is malformed";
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
}
#endif
}

void secure_clear_key(std::vector<std::uint8_t>& key) noexcept {
    volatile std::uint8_t* data = key.data();
    for (std::size_t i = 0; i < key.size(); ++i) data[i] = 0;
    key.clear();
    key.shrink_to_fit();
}

std::optional<std::vector<std::uint8_t>> PlatformBackupKeyStore::load_or_create(
    const std::filesystem::path& key_file, std::string& error) const {
    error.clear();
    std::error_code ec;
    if (key_file.parent_path().empty()) {
        error = "Backup key must be stored inside a dedicated private directory";
        return std::nullopt;
    }
    const bool parent_existed = std::filesystem::exists(key_file.parent_path(), ec);
    if (ec) { error = "Cannot inspect backup key directory"; return std::nullopt; }
    if (!parent_existed) std::filesystem::create_directories(key_file.parent_path(), ec);
    if (ec) { error = "Cannot create key directory: " + ec.message(); return std::nullopt; }
#ifndef _WIN32
    const auto parent_status = std::filesystem::symlink_status(key_file.parent_path(), ec);
    if (ec || std::filesystem::is_symlink(parent_status) || !std::filesystem::is_directory(parent_status)) {
        error = "Backup key directory must be a real directory, not a symlink";
        return std::nullopt;
    }
    if (!parent_existed) {
        std::filesystem::permissions(key_file.parent_path(), std::filesystem::perms::owner_all,
                                     std::filesystem::perm_options::replace, ec);
        if (ec) { error = "Cannot restrict backup key directory permissions"; return std::nullopt; }
    }
    struct stat directory_info{};
    if (::stat(key_file.parent_path().c_str(), &directory_info) != 0 ||
        directory_info.st_uid != ::getuid() || (directory_info.st_mode & 0077) != 0) {
        error = "Backup key directory must be owned by this user and have mode 0700";
        return std::nullopt;
    }
#endif

#ifdef _WIN32
    if (std::filesystem::exists(key_file, ec) && !ec) return load_windows(key_file, error);
    if (ec) { error = "Cannot inspect protected key file"; return std::nullopt; }

    std::array<std::uint8_t, kKeyBytes> random{};
    if (!BCRYPT_SUCCESS(BCryptGenRandom(nullptr, random.data(),
            static_cast<ULONG>(random.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG))) {
        error = "Windows cryptographic random generator failed";
        return std::nullopt;
    }
    DATA_BLOB plain{static_cast<DWORD>(random.size()), random.data()};
    DATA_BLOB encrypted{};
    if (!CryptProtectData(&plain, L"AutoMindAI backup key", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &encrypted)) {
        SecureZeroMemory(random.data(), random.size());
        error = "Windows DPAPI could not protect the backup key";
        return std::nullopt;
    }
    auto temporary = key_file;
    temporary += ".new";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            SecureZeroMemory(random.data(), random.size());
            SecureZeroMemory(encrypted.pbData, encrypted.cbData);
            LocalFree(encrypted.pbData);
            error = "Cannot create protected key file";
            return std::nullopt;
        }
        output.write(reinterpret_cast<const char*>(kMagic.data()),
                     static_cast<std::streamsize>(kMagic.size()));
        output.write(reinterpret_cast<const char*>(encrypted.pbData),
                     static_cast<std::streamsize>(encrypted.cbData));
        output.flush();
        if (!output.good()) {
            output.close();
            std::filesystem::remove(temporary, ec);
            SecureZeroMemory(random.data(), random.size());
            SecureZeroMemory(encrypted.pbData, encrypted.cbData);
            LocalFree(encrypted.pbData);
            error = "Cannot write protected key file";
            return std::nullopt;
        }
    }
    SecureZeroMemory(encrypted.pbData, encrypted.cbData);
    LocalFree(encrypted.pbData);
    SecureZeroMemory(random.data(), random.size());
    std::filesystem::rename(temporary, key_file, ec);
    if (ec) {
        std::filesystem::remove(temporary, ec);
        if (std::filesystem::exists(key_file)) return load_windows(key_file, error);
        error = "Cannot publish protected key file";
        return std::nullopt;
    }
    return load_windows(key_file, error);
#else
    const int existing = ::open(key_file.c_str(), O_RDONLY
#ifdef O_NOFOLLOW
                                | O_NOFOLLOW
#endif
    );
    if (existing >= 0) {
        struct stat info{};
        if (::fstat(existing, &info) != 0 || !S_ISREG(info.st_mode) ||
            info.st_uid != ::getuid() || info.st_nlink != 1 || (info.st_mode & 0077) != 0) {
            ::close(existing);
            error = "Backup key file must be owned by this user and have mode 0600";
            return std::nullopt;
        }
        std::vector<std::uint8_t> key(kKeyBytes);
        std::size_t offset = 0;
        while (offset < key.size()) {
            const auto count = ::read(existing, key.data() + offset, key.size() - offset);
            if (count <= 0) break;
            offset += static_cast<std::size_t>(count);
        }
        std::uint8_t extra{};
        const auto trailing = ::read(existing, &extra, 1);
        ::close(existing);
        if (offset != key.size() || trailing != 0) {
            secure_clear_key(key);
            error = "Backup key file has an invalid size";
            return std::nullopt;
        }
        return key;
    }
    if (errno != ENOENT) { error = "Cannot open backup key file safely"; return std::nullopt; }

    std::vector<std::uint8_t> key(kKeyBytes);
    if (RAND_bytes(key.data(), static_cast<int>(key.size())) != 1) {
        error = "OpenSSL random generator failed";
        return std::nullopt;
    }
    const int created = ::open(key_file.c_str(), O_WRONLY | O_CREAT | O_EXCL
#ifdef O_NOFOLLOW
                               | O_NOFOLLOW
#endif
                               , 0600);
    if (created < 0) {
        secure_clear_key(key);
        if (errno == EEXIST) return load_or_create(key_file, error);
        error = "Cannot create private backup key file";
        return std::nullopt;
    }
    std::size_t offset = 0;
    while (offset < key.size()) {
        const auto count = ::write(created, key.data() + offset, key.size() - offset);
        if (count <= 0) { error = "Cannot write backup key file"; break; }
        offset += static_cast<std::size_t>(count);
    }
    const bool synced = ::fsync(created) == 0;
    ::close(created);
    if (offset != key.size() || !synced) {
        ::unlink(key_file.c_str());
        secure_clear_key(key);
        if (error.empty()) error = "Cannot flush backup key file";
        return std::nullopt;
    }
    return key;
#endif
}

bool PlatformBackupKeyStore::store_protected(const std::filesystem::path& key_file,
    std::span<const std::uint8_t> key, std::string& error) const {
    error.clear();
    if (key.size() != kKeyBytes || key_file.parent_path().empty()) {
        error = "Imported backup key must be exactly 32 bytes and use a private directory";
        return false;
    }
    std::error_code ec;
#ifndef _WIN32
    const bool parent_existed = std::filesystem::exists(key_file.parent_path(), ec);
    if (ec) { error = "Cannot inspect key directory"; return false; }
    if (!parent_existed) std::filesystem::create_directories(key_file.parent_path(), ec);
    if (ec) { error = "Cannot create key directory: " + ec.message(); return false; }
    const auto parent_status = std::filesystem::symlink_status(key_file.parent_path(), ec);
    if (ec || std::filesystem::is_symlink(parent_status) || !std::filesystem::is_directory(parent_status)) {
        error = "Backup key directory must be a real directory, not a symlink";
        return false;
    }
    if (!parent_existed) {
        std::filesystem::permissions(key_file.parent_path(), std::filesystem::perms::owner_all,
                                     std::filesystem::perm_options::replace, ec);
        if (ec) { error = "Cannot restrict key directory permissions"; return false; }
    }
    struct stat directory_info{};
    if (::stat(key_file.parent_path().c_str(), &directory_info) != 0 ||
        directory_info.st_uid != ::getuid() || (directory_info.st_mode & 0077) != 0) {
        error = "Backup key directory must be owned by this user and have mode 0700";
        return false;
    }
    const int fd = ::open(key_file.c_str(), O_WRONLY | O_CREAT | O_EXCL
#ifdef O_NOFOLLOW
                          | O_NOFOLLOW
#endif
                          , 0600);
    if (fd < 0) { error = errno == EEXIST ? "Destination key already exists" : "Cannot create imported key file"; return false; }
    std::size_t offset = 0;
    while (offset < key.size()) {
        const auto count = ::write(fd, key.data() + offset, key.size() - offset);
        if (count <= 0) break;
        offset += static_cast<std::size_t>(count);
    }
    const bool synced = ::fsync(fd) == 0;
    ::close(fd);
    if (offset != key.size() || !synced) {
        ::unlink(key_file.c_str());
        error = "Cannot persist imported key safely";
        return false;
    }
    return true;
#else
    std::filesystem::create_directories(key_file.parent_path(), ec);
    if (ec) { error = "Cannot create key directory: " + ec.message(); return false; }
    if (std::filesystem::exists(key_file, ec) || ec) { error = "Destination key already exists or cannot be inspected"; return false; }
    DATA_BLOB plain{static_cast<DWORD>(key.size()), const_cast<BYTE*>(key.data())};
    DATA_BLOB encrypted{};
    if (!CryptProtectData(&plain, L"AutoMindAI imported backup key", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &encrypted)) {
        error = "Windows DPAPI could not protect imported key";
        return false;
    }
    HANDLE output = CreateFileW(key_file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                               FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
    if (output == INVALID_HANDLE_VALUE) {
        SecureZeroMemory(encrypted.pbData, encrypted.cbData);
        LocalFree(encrypted.pbData);
        error = GetLastError() == ERROR_FILE_EXISTS ? "Destination key already exists" : "Cannot create imported DPAPI key file";
        return false;
    }
    bool written = true;
    DWORD count = 0;
    written = WriteFile(output, kMagic.data(), static_cast<DWORD>(kMagic.size()), &count, nullptr) != 0 &&
              count == kMagic.size();
    if (written) {
        written = WriteFile(output, encrypted.pbData, encrypted.cbData, &count, nullptr) != 0 &&
                  count == encrypted.cbData;
    }
    written = written && FlushFileBuffers(output) != 0;
    CloseHandle(output);
    SecureZeroMemory(encrypted.pbData, encrypted.cbData);
    LocalFree(encrypted.pbData);
    if (!written) {
        DeleteFileW(key_file.c_str());
        error = "Cannot persist imported DPAPI key safely";
        return false;
    }
    return true;
#endif
}

} // namespace automind::backup
