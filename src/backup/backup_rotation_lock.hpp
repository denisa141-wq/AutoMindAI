#pragma once

#include <filesystem>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace automind::backup {

// Process-wide advisory lock. The lock file is intentionally persistent: the
// OS lock, not file existence, represents ownership and is released on crash.
class BackupRotationLock final {
public:
    BackupRotationLock() = default;
    ~BackupRotationLock() { release(); }

    BackupRotationLock(const BackupRotationLock&) = delete;
    BackupRotationLock& operator=(const BackupRotationLock&) = delete;

    [[nodiscard]] bool acquire(const std::filesystem::path& lock_file,
                               std::string& error) {
        error.clear();
        if (held_) {
            error = "Backup rotation lock is already held by this instance";
            return false;
        }
        if (lock_file.empty() || !lock_file.is_absolute() ||
            lock_file.filename().empty() || lock_file.parent_path().empty()) {
            error = "Backup rotation lock path must be an absolute file path";
            return false;
        }

#ifdef _WIN32
        HANDLE handle = CreateFileW(lock_file.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE) {
            error = "Cannot open backup rotation lock file";
            return false;
        }
        OVERLAPPED overlapped{};
        if (!LockFileEx(handle, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY,
                        0, MAXDWORD, MAXDWORD, &overlapped)) {
            CloseHandle(handle);
            error = "Another process currently owns the backup rotation lock";
            return false;
        }
        handle_ = handle;
        overlapped_ = overlapped;
#else
        const int fd = ::open(lock_file.c_str(), O_RDWR | O_CREAT | O_CLOEXEC
#ifdef O_NOFOLLOW
                              | O_NOFOLLOW
#endif
                              , 0600);
        if (fd < 0) {
            error = "Cannot safely open backup rotation lock file";
            return false;
        }
        struct stat info{};
        if (::fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) ||
            info.st_uid != ::getuid() || info.st_nlink != 1 ||
            (info.st_mode & 0077) != 0) {
            ::close(fd);
            error = "Backup rotation lock file must be private and owned by this user";
            return false;
        }
        if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
            ::close(fd);
            error = errno == EWOULDBLOCK || errno == EAGAIN
                ? "Another process currently owns the backup rotation lock"
                : "Cannot acquire backup rotation lock";
            return false;
        }
        fd_ = fd;
#endif
        held_ = true;
        return true;
    }

    void release() noexcept {
        if (!held_) return;
#ifdef _WIN32
        UnlockFileEx(static_cast<HANDLE>(handle_), 0, MAXDWORD, MAXDWORD, &overlapped_);
        CloseHandle(static_cast<HANDLE>(handle_));
        handle_ = nullptr;
        overlapped_ = {};
#else
        (void)::flock(fd_, LOCK_UN);
        (void)::close(fd_);
        fd_ = -1;
#endif
        held_ = false;
    }

    [[nodiscard]] bool is_held() const noexcept { return held_; }

private:
    bool held_{false};
#ifdef _WIN32
    HANDLE handle_{nullptr};
    OVERLAPPED overlapped_{};
#else
    int fd_{-1};
#endif
};

} // namespace automind::backup
