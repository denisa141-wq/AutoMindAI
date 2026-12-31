#include "backup/backup_rotation_lock.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>

#include "test_temp_directory.hpp"
#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace fs = std::filesystem;
using automind::backup::BackupRotationLock;

int main() {
    const auto root = automindai::test_support::unique_temp_path("automindai-rotation-lock-tests");
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root);
#ifndef _WIN32
    fs::permissions(root, fs::perms::owner_all, fs::perm_options::replace, ec);
    assert(!ec);
#endif

    const auto lock_path = root / "backup-rotation.lock";
    std::string error;
    BackupRotationLock first;
    BackupRotationLock second;

    assert(first.acquire(lock_path, error));
    assert(error.empty());
    assert(first.is_held());
    assert(fs::is_regular_file(lock_path));
#ifdef _WIN32
    const auto replacement_path = root / "replacement.lock";
    {
        std::ofstream replacement(replacement_path, std::ios::binary);
        replacement << "replacement";
    }
    // A held lock must prevent another process from renaming a replacement
    // over the lock path and silently creating a second lock domain.
    assert(!MoveFileExW(replacement_path.c_str(), lock_path.c_str(),
                       MOVEFILE_REPLACE_EXISTING));
    assert(fs::exists(replacement_path));
#endif

    // A second independent lock object models another process attempting to
    // enter the same critical section.
    assert(!second.acquire(lock_path, error));
    assert(!error.empty());
    assert(!second.is_held());

    first.release();
    assert(!first.is_held());
    assert(second.acquire(lock_path, error));
    assert(error.empty());
    assert(second.is_held());

    second.release();
    assert(!second.is_held());

    BackupRotationLock invalid;
    assert(!invalid.acquire(fs::path("relative.lock"), error));
    assert(!invalid.is_held());

    fs::remove_all(root, ec);
    return 0;
}
