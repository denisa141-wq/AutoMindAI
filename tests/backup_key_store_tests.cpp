#include "backup/backup_key_store.hpp"
#include <cassert>
#include <filesystem>
#ifndef _WIN32
#include <sys/stat.h>
#endif

using namespace automind::backup;
int main() {
    const auto root = std::filesystem::temp_directory_path() / "automindai-key-store-tests";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    PlatformBackupKeyStore store;
    std::string error;
    auto first = store.load_or_create(root / "private" / "backup.key", error);
    assert(first && first->size() == 32U && error.empty());
    auto second = store.load_or_create(root / "private" / "backup.key", error);
    assert(second && *first == *second && error.empty());
#ifndef _WIN32
    struct stat info{};
    assert(::stat((root / "private" / "backup.key").c_str(), &info) == 0);
    assert((info.st_mode & 0777) == 0600);
    assert(::stat((root / "private").c_str(), &info) == 0);
    assert((info.st_mode & 0777) == 0700);
#endif
    secure_clear_key(*first);
    secure_clear_key(*second);
    std::filesystem::remove_all(root, ec);
    return 0;
}
