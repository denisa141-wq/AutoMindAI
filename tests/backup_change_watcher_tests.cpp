#include "backup/backup_change_watcher.hpp"
#include "backup/platform_crypto.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>

#include "test_temp_directory.hpp"
using namespace automind::backup;
static void write_file(const std::filesystem::path& path, const char* text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}
int main() {
    namespace fs = std::filesystem;
    const auto root = automindai::test_support::unique_temp_path("automindai-change-watcher-tests");
    std::error_code ec;
    fs::remove_all(root, ec);
    write_file(root / "config" / "assistant.ini", "language=ru\n");
    write_file(root / "config" / "same-size.txt", "1111");
    PlatformCryptoProvider crypto;
    BackupChangeWatcher watcher(root,
        {"config/assistant.ini", "config/same-size.txt", "knowledge/notes.db", "../outside.txt", "config/assistant.ini"},
        crypto);
    assert(watcher.poll().empty());
    write_file(root / "config" / "assistant.ini", "language=en-US\n");
    auto changes = watcher.poll();
    assert(changes.size() == 1U);
    assert(changes[0].relative_path == fs::path("config/assistant.ini"));
    assert(changes[0].kind == BackupChangeKind::modified);
    write_file(root / "knowledge" / "notes.db", "new knowledge");
    changes = watcher.poll();
    assert(changes.size() == 1U && changes[0].kind == BackupChangeKind::created);
    fs::remove(root / "config" / "assistant.ini", ec);
    changes = watcher.poll();
    assert(changes.size() == 1U && changes[0].kind == BackupChangeKind::removed);
    assert(watcher.poll(true).empty());
    const auto same_path = root / "config" / "same-size.txt";
    const auto original_time = fs::last_write_time(same_path);
    write_file(same_path, "2222");
    fs::last_write_time(same_path, original_time);
    assert(watcher.poll().empty());
    changes = watcher.poll(true);
    assert(changes.size() == 1U && changes[0].kind == BackupChangeKind::modified);
    watcher.reset();
    assert(watcher.poll().empty());
    fs::remove_all(root, ec);
    return 0;
}
