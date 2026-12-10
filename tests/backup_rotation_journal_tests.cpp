#include "backup/backup_rotation_journal.hpp"
#include "backup/platform_crypto.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#ifndef _WIN32
#include <sys/stat.h>
#endif

using namespace automind::backup;
namespace fs = std::filesystem;

int main() {
    const auto root = fs::temp_directory_path() / "automindai-rotation-journal-tests";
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
    assert(mac_offset < bytes.size() && bytes[mac_offset] != '\\n');
    bytes[mac_offset] = bytes[mac_offset] == '0' ? '1' : '0';
    {
        std::ofstream output(journal_path, std::ios::binary | std::ios::trunc);
        assert(output.is_open());
        output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        output.flush();
        assert(output.good());
    }
    assert(!store.load(journal_path, old_key, crypto, error));

    BackupRotationJournal unsafe = journal;
    unsafe.staged_store = root / "other-volume" / "stage";
    assert(!store.save_atomic(root / "unsafe.journal", unsafe, old_key, new_key, crypto, error));
    assert(!store.save_atomic(root / "weak.journal", unsafe,
        std::span<const std::uint8_t>(old_key.data(), 16U), new_key, crypto, error));

    fs::remove_all(root, ec);
    return 0;
}
