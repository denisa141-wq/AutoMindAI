#pragma once

#include "backup/backup_manager.hpp"

#include <filesystem>
#include <optional>
#include <span>
#include <string>

namespace automind::backup {

enum class BackupRotationPhase : unsigned int {
    Prepared = 0U,
    SnapshotStoreSwapped = 1U,
    KeyStoreSwapped = 2U,
    Committed = 3U
};

struct BackupRotationJournal {
    std::string transaction_id;
    BackupRotationPhase phase{BackupRotationPhase::Prepared};
    std::filesystem::path active_store;
    std::filesystem::path staged_store;
    std::filesystem::path rollback_store;
    std::filesystem::path active_key_file;
    std::filesystem::path staged_key_file;
    std::filesystem::path rollback_key_file;
    std::string old_key_fingerprint;
    std::string new_key_fingerprint;
};

class BackupRotationJournalStore final {
public:
    [[nodiscard]] static std::optional<std::string> key_fingerprint(
        std::span<const std::uint8_t> key, const Sha256Provider& crypto);

    // The journal is authenticated by the old key. The new key fingerprint is
    // stored so recovery can verify the staged/active key before completing.
    [[nodiscard]] bool save_atomic(const std::filesystem::path& journal_file,
        const BackupRotationJournal& journal, std::span<const std::uint8_t> old_key,
        std::span<const std::uint8_t> new_key, const Sha256Provider& crypto,
        std::string& error) const;

    // Loading fails closed on malformed data, unsafe paths, a wrong old key,
    // a symlink, an oversized file, or an invalid journal MAC.
    [[nodiscard]] std::optional<BackupRotationJournal> load(
        const std::filesystem::path& journal_file, std::span<const std::uint8_t> old_key,
        const Sha256Provider& crypto, std::string& error) const;

    [[nodiscard]] bool verify_new_key(const BackupRotationJournal& journal,
        std::span<const std::uint8_t> new_key, const Sha256Provider& crypto) const;

    [[nodiscard]] bool remove(const std::filesystem::path& journal_file,
        std::string& error) const;
};

} // namespace automind::backup
