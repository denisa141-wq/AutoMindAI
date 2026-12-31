#include "backup/backup_rotation_coordinator.hpp"
#include "backup/platform_crypto.hpp"

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <vector>

#include "test_temp_directory.hpp"
using namespace automind::backup;
namespace fs = std::filesystem;

class TestKeyStore final : public BackupKeyStore {
public:
    std::optional<std::vector<std::uint8_t>> load_or_create(
        const fs::path& path, std::string& error) const override {
        auto existing = load_existing(path, error);
        if (existing) return existing;
        error.clear();
        std::vector<std::uint8_t> key(32U, 0x11U);
        if (!store_protected(path, key, error)) return std::nullopt;
        return key;
    }

    std::optional<std::vector<std::uint8_t>> load_existing(
        const fs::path& path, std::string& error) const override {
        error.clear();
        std::ifstream input(path, std::ios::binary);
        if (!input) {
            error = "Key file does not exist";
            return std::nullopt;
        }
        std::vector<std::uint8_t> key((std::istreambuf_iterator<char>(input)), {});
        if (input.bad() || key.size() != 32U) {
            error = "Key file is malformed";
            return std::nullopt;
        }
        return key;
    }

    bool store_protected(const fs::path& path, std::span<const std::uint8_t> key,
        std::string& error) const override {
        error.clear();
        if (key.size() != 32U || fs::exists(path)) {
            error = "Invalid key or destination already exists";
            return false;
        }
        std::ofstream output(path, std::ios::binary | std::ios::out);
        if (!output) {
            error = "Cannot create key file";
            return false;
        }
        output.write(reinterpret_cast<const char*>(key.data()),
            static_cast<std::streamsize>(key.size()));
        output.flush();
        if (!output.good()) {
            error = "Cannot write key file";
            return false;
        }
#ifndef _WIN32
        std::error_code ec;
        fs::permissions(path, fs::perms::owner_read | fs::perms::owner_write,
            fs::perm_options::replace, ec);
        if (ec) {
            error = "Cannot secure key file";
            return false;
        }
#endif
        return true;
    }
};

int main() {
    const auto root = automindai::test_support::unique_temp_path("automindai-rotation-coordinator-tests");
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "source");
    fs::create_directories(root / "backups");
    fs::create_directories(root / "keys");
#ifndef _WIN32
    fs::permissions(root, fs::perms::owner_all, fs::perm_options::replace, ec);
    assert(!ec);
    fs::permissions(root / "keys", fs::perms::owner_all, fs::perm_options::replace, ec);
    assert(!ec);
#endif
    {
        std::ofstream source(root / "source" / "ecu.bin", std::ios::binary);
        source << "sample ecu flash payload";
        assert(source.good());
    }

    PlatformCryptoProvider crypto;
    TestKeyStore keys;
    const std::vector<std::uint8_t> old_key(32U, 0x31U);
    const std::vector<std::uint8_t> new_key(32U, 0x72U);
    std::string error;
    assert(keys.store_protected(root / "keys" / "master.key", old_key, error));

    auto gate = std::make_shared<BackupOperationGate>();
    BackupManager manager(root / "source", root / "backups", crypto, old_key, gate);
    const auto snapshot = manager.create_snapshot({"ecu.bin"});
    assert(snapshot.success);

    BackupRotationCoordinator coordinator(manager, keys, crypto, root / "backups",
        root / "keys" / "master.key", root / "rotation.journal", root / "rotation.lock");
    if (!coordinator.rotate(old_key, new_key, error)) {
        std::cerr << "Backup rotation failed: " << error << '\n';
        return 1;
    }
    assert(error.empty());
    assert(!fs::exists(root / "rotation.journal"));
    assert(!fs::exists(root / "backups.rotation-rollback"));
    assert(!fs::exists(root / "keys" / "master.key.rotation-rollback"));

    BackupManager rotated_manager(root / "source", root / "backups", crypto, new_key, gate);
    const auto verified = rotated_manager.verify_snapshot(snapshot.snapshot_id);
    assert(verified.valid && verified.files.size() == 1U);
    assert(coordinator.recover(error));
    assert(error.empty());

    // Simulate a process crash after both active paths were swapped but before
    // the transaction was committed. Recovery must restore the complete old pair.
    const auto crash_root = root / "crash-recovery";
    fs::create_directories(crash_root / "source");
    fs::create_directories(crash_root / "backups");
    fs::create_directories(crash_root / "backups.rollback-crash");
    fs::create_directories(crash_root / "keys");
#ifndef _WIN32
    fs::permissions(crash_root, fs::perms::owner_all, fs::perm_options::replace, ec);
    assert(!ec);
    fs::permissions(crash_root / "keys", fs::perms::owner_all, fs::perm_options::replace, ec);
    assert(!ec);
#endif
    {
        std::ofstream active(crash_root / "backups" / "generation.txt");
        active << "new-store";
        std::ofstream rollback_store(crash_root / "backups.rollback-crash" / "generation.txt");
        rollback_store << "old-store";
    }
    assert(keys.store_protected(crash_root / "keys" / "master.key", new_key, error));
    auto rollback_key_path = crash_root / "keys" / "master.key";
    rollback_key_path += ".rotation-rollback";
    assert(keys.store_protected(rollback_key_path, old_key, error));

    BackupRotationJournal interrupted;
    interrupted.transaction_id = "crash-recovery-001";
    interrupted.phase = BackupRotationPhase::KeyStoreSwapped;
    interrupted.active_store = crash_root / "backups";
    interrupted.staged_store = crash_root / "backups.stage-crash";
    interrupted.rollback_store = crash_root / "backups.rollback-crash";
    interrupted.active_key_file = crash_root / "keys" / "master.key";
    interrupted.staged_key_file = crash_root / "keys" / "master.key.stage-crash";
    interrupted.rollback_key_file = rollback_key_path;
    BackupRotationJournalStore journal_store;
    assert(journal_store.save_atomic(crash_root / "rotation.journal", interrupted,
        old_key, new_key, crypto, error));

    BackupManager recovery_manager(crash_root / "source", crash_root / "backups",
        crypto, old_key);
    BackupRotationCoordinator recovery(recovery_manager, keys, crypto,
        crash_root / "backups", crash_root / "keys" / "master.key",
        crash_root / "rotation.journal", crash_root / "rotation.lock");
    assert(recovery.recover(error));
    assert(error.empty());
    assert(!fs::exists(crash_root / "rotation.journal"));
    assert(!fs::exists(rollback_key_path));
    {
        std::ifstream restored_store(crash_root / "backups" / "generation.txt");
        std::string generation;
        restored_store >> generation;
        assert(generation == "old-store");
    }
    auto restored_key = keys.load_existing(crash_root / "keys" / "master.key", error);
    assert(restored_key && *restored_key == old_key);
    secure_clear_key(*restored_key);

    // Exercise recovery at each observable rename boundary, including the
    // crash windows where the journal phase still describes the prior step.
    struct RecoveryCase {
        const char* name;
        BackupRotationPhase phase;
        bool active_store;
        bool staged_store;
        bool rollback_store;
        bool active_key;
        bool staged_key;
        bool rollback_key;
        bool committed;
    };
    const std::vector<RecoveryCase> recovery_cases{
        {"prepared-before-rename", BackupRotationPhase::Prepared, true, true, false, true, true, false, false},
        {"prepared-after-store-backup", BackupRotationPhase::Prepared, false, true, true, true, true, false, false},
        {"prepared-after-store-publish", BackupRotationPhase::Prepared, true, false, true, true, true, false, false},
        {"store-swapped-after-key-backup", BackupRotationPhase::SnapshotStoreSwapped, true, false, true, false, true, true, false},
        {"store-swapped-after-key-publish", BackupRotationPhase::SnapshotStoreSwapped, true, false, true, true, false, true, false},
        {"committed-cleanup-retry", BackupRotationPhase::Committed, true, false, true, true, false, true, true}
    };
    for (const auto& test_case : recovery_cases) {
        const auto case_root = root / test_case.name;
        const auto active_store = case_root / "backups";
        const auto staged_store = case_root / "backups.stage-tx";
        const auto rollback_store = case_root / "backups.rollback-tx";
        const auto active_key = case_root / "keys" / "master.key";
        const auto staged_key = case_root / "keys" / "master.key.stage-tx";
        const auto rollback_key = case_root / "keys" / "master.key.rotation-rollback";
        fs::create_directories(case_root / "source");
        fs::create_directories(case_root / "keys");
#ifndef _WIN32
        fs::permissions(case_root, fs::perms::owner_all, fs::perm_options::replace, ec);
        assert(!ec);
        fs::permissions(case_root / "keys", fs::perms::owner_all, fs::perm_options::replace, ec);
        assert(!ec);
#endif
        const auto write_store = [&](const fs::path& path, const char* value) {
            fs::create_directories(path);
            std::ofstream output(path / "generation.txt");
            output << value;
            assert(output.good());
        };
        if (test_case.active_store) write_store(active_store,
            test_case.committed ? "new" : (test_case.rollback_store ? "new" : "old"));
        if (test_case.staged_store) write_store(staged_store, "new");
        if (test_case.rollback_store) write_store(rollback_store, "old");
        if (test_case.active_key) assert(keys.store_protected(active_key,
            test_case.committed || test_case.rollback_key ? new_key : old_key, error));
        if (test_case.staged_key) assert(keys.store_protected(staged_key, new_key, error));
        if (test_case.rollback_key) assert(keys.store_protected(rollback_key, old_key, error));

        BackupRotationJournal journal;
        journal.transaction_id = "recovery-boundary-test";
        journal.phase = test_case.phase;
        journal.active_store = active_store;
        journal.staged_store = staged_store;
        journal.rollback_store = rollback_store;
        journal.active_key_file = active_key;
        journal.staged_key_file = staged_key;
        journal.rollback_key_file = rollback_key;
        assert(journal_store.save_atomic(case_root / "rotation.journal", journal,
            old_key, new_key, crypto, error));

        BackupManager case_manager(case_root / "source", active_store, crypto,
            old_key);
        BackupRotationCoordinator case_coordinator(case_manager, keys, crypto,
            active_store, active_key, case_root / "rotation.journal",
            case_root / "rotation.lock");
        assert(case_coordinator.recover(error));
        assert(error.empty());
        assert(!fs::exists(case_root / "rotation.journal"));
        {
            std::ifstream generation(active_store / "generation.txt");
            std::string value;
            generation >> value;
            assert(value == (test_case.committed ? "new" : "old"));
        }
        auto recovered_key = keys.load_existing(active_key, error);
        assert(recovered_key && *recovered_key ==
            (test_case.committed ? new_key : old_key));
        secure_clear_key(*recovered_key);
        assert(!fs::exists(rollback_store));
        assert(!fs::exists(staged_store));
        assert(!fs::exists(staged_key));
        assert(!fs::exists(rollback_key));
    }

    fs::remove_all(root, ec);
    return 0;
}
