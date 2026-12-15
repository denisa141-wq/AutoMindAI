#pragma once

#include "backup/backup_key_store.hpp"
#include "backup/backup_manager.hpp"
#include "backup/backup_rotation_journal.hpp"
#include "backup/backup_rotation_lock.hpp"

#include <filesystem>
#include <span>
#include <string>

namespace automind::backup {

// Coordinates the snapshot-store and protected-key swap as one recoverable
// transaction. The BackupManager must use active_store and the same operation
// gate as its watcher; all paths must reside on their respective active roots.
class BackupRotationCoordinator final {
public:
    BackupRotationCoordinator(BackupManager& manager, const BackupKeyStore& key_store,
        const Sha256Provider& crypto, std::filesystem::path active_store,
        std::filesystem::path active_key_file, std::filesystem::path journal_file,
        std::filesystem::path lock_file);

    [[nodiscard]] bool rotate(std::span<const std::uint8_t> old_key,
        std::span<const std::uint8_t> new_key, std::string& error);

    // Idempotently rolls back an unfinished transaction or completes cleanup
    // for a committed one. It never creates a key during recovery.
    [[nodiscard]] bool recover(std::string& error);

private:
    [[nodiscard]] bool rollback(const BackupRotationJournal& journal,
        std::string& error) const;
    [[nodiscard]] bool finish_committed(const BackupRotationJournal& journal,
        std::string& error) const;

    BackupManager& manager_;
    const BackupKeyStore& key_store_;
    const Sha256Provider& crypto_;
    std::filesystem::path active_store_;
    std::filesystem::path active_key_file_;
    std::filesystem::path journal_file_;
    std::filesystem::path lock_file_;
    BackupRotationJournalStore journal_store_;
};

} // namespace automind::backup
