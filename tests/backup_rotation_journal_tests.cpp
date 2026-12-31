#include "backup/backup_rotation_journal.hpp"
#include "backup/platform_crypto.hpp"

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "test_temp_directory.hpp"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#endif

namespace {
bool overwrite_file_for_tamper_test(const std::filesystem::path& path, const std::string& bytes) {
#ifdef _WIN32
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER zero{};
    bool ok = SetFilePointerEx(file, zero, nullptr, FILE_BEGIN) != 0 &&
        SetEndOfFile(file) != 0;
    std::size_t offset = 0U;
    while (ok && offset < bytes.size()) {
        const auto chunk = static_cast<DWORD>(std::min<std::size_t>(
            bytes.size() - offset, static_cast<std::size_t>(MAXDWORD)));
        DWORD written = 0U;
        ok = WriteFile(file, bytes.data() + offset, chunk, &written, nullptr) != 0 &&
            written == chunk;
        offset += written;
    }
    ok = ok && FlushFileBuffers(file) != 0;
    CloseHandle(file);
    return ok;
#else
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output.is_open()) return false;
    output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    output.flush();
    return output.good();
#endif
}
} // namespace

using namespace automind::backup;
namespace fs = std::filesystem;

int main() {
    const auto root = automindai::test_support::unique_temp_path("automindai-rotation-journal-tests");
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root);
#ifndef _WIN32
    fs::permissions(root, fs::perms::owner_all, fs::perm_options::replace, ec);
    assert(!ec);
#endif
    PlatformCryptoProvider crypto;
    BackupRotationJournalStore store;
    std::vector<std::uint8_t> old_key(32U, 0x31U);
    std::vector<std::uint8_t> new_key(32U, 0x72U);
    BackupRotationJournal journal;
    journal.transaction_id = "rotation-test-001";
    journal.phase = BackupRotationPhase::Prepared;
    journal.active_store = root / "backups";
    journal.staged_store = root / "backups.stage";
    journal.rollback_store = root / "backups.rollback";
    journal.active_key_file = root / "keys" / "master.key";
    journal.staged_key_file = root / "keys" / "master.key.stage";
    journal.rollback_key_file = root / "keys" / "master.key.rollback";
    fs::create_directories(journal.active_key_file.parent_path());
#ifndef _WIN32
    fs::permissions(journal.active_key_file.parent_path(), fs::perms::owner_all, fs::perm_options::replace, ec);
    assert(!ec);
#endif
    const auto journal_path = root / "rotation.journal";
    std::string error;
    assert(store.save_atomic(journal_path, journal, old_key, new_key, crypto, error));
    assert(error.empty() && fs::is_regular_file(journal_path));
#ifndef _WIN32
    struct stat info{};
    assert(::stat(journal_path.c_str(), &info) == 0);
    assert((info.st_mode & 0777) == 0600);
#endif
    auto loaded = store.load(journal_path, old_key, crypto, error);
    assert(loaded && error.empty());
    assert(loaded->transaction_id == journal.transaction_id);
    assert(loaded->phase == BackupRotationPhase::Prepared);
    assert(loaded->active_store == journal.active_store);
    assert(store.verify_new_key(*loaded, new_key, crypto));
    assert(!store.verify_new_key(*loaded, old_key, crypto));
    assert(!store.load(journal_path, new_key, crypto, error));

    journal.phase = BackupRotationPhase::SnapshotStoreSwapped;
    assert(store.save_atomic(journal_path, journal, old_key, new_key, crypto, error));
    loaded = store.load(journal_path, old_key, crypto, error);
    assert(loaded && loaded->phase == BackupRotationPhase::SnapshotStoreSwapped);

    std::string bytes;
    {
        std::ifstream input(journal_path, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(input), {});
    }
    assert(!bytes.empty());
    // Corrupt the authenticated MAC bytes directly. This avoids relying on
    // path encoding/normalization when exercising the tamper-rejection path.
    const auto mac_marker = bytes.rfind("HMAC-SHA256 ");
    assert(mac_marker != std::string::npos);
    const auto mac_offset = mac_marker + std::string("HMAC-SHA256 ").size();
    assert(mac_offset < bytes.size() && bytes[mac_offset] != '\n');
    bytes[mac_offset] = bytes[mac_offset] == '0' ? '1' : '0';
    assert(overwrite_file_for_tamper_test(journal_path, bytes));
    assert(!store.load(journal_path, old_key, crypto, error));

    BackupRotationJournal unsafe = journal;
    unsafe.staged_store = root / "other-volume" / "stage";
    assert(!store.save_atomic(root / "unsafe.journal", unsafe, old_key, new_key, crypto, error));
    assert(!store.save_atomic(root / "weak.journal", unsafe,
        std::span<const std::uint8_t>(old_key.data(), 16U), new_key, crypto, error));

    fs::remove_all(root, ec);
    return 0;
}
