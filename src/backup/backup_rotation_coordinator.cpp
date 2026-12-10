#include "backup/backup_rotation_coordinator.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace automind::backup {
namespace fs = std::filesystem;
namespace {
std::atomic<unsigned long long> g_rotation_id{0U};

bool exists_without_error(const fs::path& path, bool& present, std::string& error) {
    std::error_code ec;
    const auto status = fs::symlink_status(path, ec);
    if (ec == std::errc::no_such_file_or_directory ||
        (!ec && status.type() == fs::file_type::not_found)) {
        ec.clear();
        present = false;
        return true;
    }
    if (ec) {
        error = "Cannot inspect rotation path: " + path.string() + ": " + ec.message();
        return false;
    }
    // A dangling symlink is still an occupied path and must never be treated
    // as an absent staging/rollback destination.
    present = true;
    return true;
}

#ifndef _WIN32
bool flush_directory(const fs::path& directory, std::string& error) {
    const int fd = ::open(directory.c_str(), O_RDONLY
#ifdef O_DIRECTORY
        | O_DIRECTORY
#endif
#ifdef O_CLOEXEC
        | O_CLOEXEC
#endif
    );
    if (fd < 0) {
        error = "Cannot open directory for durability sync: " + directory.string();
        return false;
    }
    const bool ok = ::fsync(fd) == 0;
    const int saved_errno = errno;
    ::close(fd);
    if (!ok) {
        error = "Cannot sync directory metadata: " + directory.string() +
            ": " + std::error_code(saved_errno, std::generic_category()).message();
        return false;
    }
    return true;
}

bool remove_tree_durable(const fs::path& path, std::string& error) {
    struct stat info {};
    if (::lstat(path.c_str(), &info) != 0) {
        if (errno == ENOENT) return true;
        error = "Cannot inspect rotation artifact: " + path.string();
        return false;
    }
    if (S_ISDIR(info.st_mode)) {
        std::error_code ec;
        for (fs::directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) {
            if (!remove_tree_durable(it->path(), error)) return false;
        }
        if (ec) {
            error = "Cannot enumerate rotation artifact: " + path.string() +
                ": " + ec.message();
            return false;
        }
        if (::rmdir(path.c_str()) != 0) {
            error = "Cannot remove rotation directory: " + path.string();
            return false;
        }
    } else if (::unlink(path.c_str()) != 0) {
        error = "Cannot remove rotation file: " + path.string();
        return false;
    }
    return flush_directory(path.parent_path(), error);
}
#endif

bool rename_absent_target(const fs::path& from, const fs::path& to, std::string& error) {
    bool source_exists = false;
    bool target_exists = false;
    if (!exists_without_error(from, source_exists, error) ||
        !exists_without_error(to, target_exists, error)) return false;
    if (!source_exists || target_exists) {
        error = "Rotation rename precondition failed: " + from.string() + " -> " + to.string();
        return false;
    }
#ifdef _WIN32
    // WRITE_THROUGH asks Windows not to return until the move is persisted.
    if (!MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) {
        error = "Durable rotation rename failed: " +
            std::error_code(static_cast<int>(GetLastError()), std::system_category()).message();
        return false;
    }
#else
    if (::rename(from.c_str(), to.c_str()) != 0) {
        error = "Rotation rename failed: " +
            std::error_code(errno, std::generic_category()).message();
        return false;
    }
    if (!flush_directory(from.parent_path(), error)) {
        error = "Rename completed but directory durability is uncertain: " + error;
        return false;
    }
    if (from.parent_path() != to.parent_path() &&
        !flush_directory(to.parent_path(), error)) {
        error = "Rename completed but destination directory durability is uncertain: " + error;
        return false;
    }
#endif
    return true;
}

bool remove_if_present(const fs::path& path, std::string& error) {
    bool present = false;
    if (!exists_without_error(path, present, error)) return false;
    if (!present) return true;
#ifdef _WIN32
    std::error_code ec;
    fs::remove_all(path, ec);
    if (ec) {
        error = "Cannot remove rotation artifact: " + path.string() + ": " + ec.message();
        return false;
    }
    return true;
#else
    return remove_tree_durable(path, error);
#endif
}

fs::path absolute_normal(const fs::path& path) {
    std::error_code ec;
    const auto absolute = fs::absolute(path, ec);
    return ec ? fs::path{} : absolute.lexically_normal();
}
}

BackupRotationCoordinator::BackupRotationCoordinator(BackupManager& manager,
    const BackupKeyStore& key_store, const Sha256Provider& crypto, fs::path active_store,
    fs::path active_key_file, fs::path journal_file, fs::path lock_file)
    : manager_(manager), key_store_(key_store), crypto_(crypto),
      active_store_(absolute_normal(active_store)),
      active_key_file_(absolute_normal(active_key_file)),
      journal_file_(absolute_normal(journal_file)),
      lock_file_(absolute_normal(lock_file)) {}

bool BackupRotationCoordinator::rotate(std::span<const std::uint8_t> old_key,
    std::span<const std::uint8_t> new_key, std::string& error) {
    error.clear();
    if (old_key.size() != 32U || new_key.size() != 32U) {
        error = "Backup rotation requires two 32-byte master keys";
        return false;
    }
    if (active_store_.empty() || active_key_file_.empty() ||
        journal_file_.empty() || lock_file_.empty()) {
        error = "Backup rotation paths must be valid absolute paths";
        return false;
    }

    BackupRotationLock process_lock;
    if (!process_lock.acquire(lock_file_, error)) return false;
    auto operation_guard = manager_.operation_gate()->acquire();

    std::string key_error;
    auto active_key = key_store_.load_existing(active_key_file_, key_error);
    if (!active_key || active_key->size() != old_key.size() ||
        !std::equal(active_key->begin(), active_key->end(), old_key.begin())) {
        if (active_key) secure_clear_key(*active_key);
        error = "Active protected key does not match the supplied old key";
        return false;
    }
    secure_clear_key(*active_key);

    bool journal_exists = false;
    if (!exists_without_error(journal_file_, journal_exists, error)) return false;
    if (journal_exists) {
        error = "An unfinished backup rotation must be recovered first";
        return false;
    }

    const auto ticks = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    BackupRotationJournal journal;
    journal.transaction_id = std::to_string(ticks) + "-" +
        std::to_string(++g_rotation_id);
    journal.phase = BackupRotationPhase::Prepared;
    journal.active_store = active_store_;
    journal.staged_store = active_store_;
    journal.staged_store += ".stage-" + journal.transaction_id;
    journal.rollback_store = active_store_;
    journal.rollback_store += ".rollback-" + journal.transaction_id;
    journal.active_key_file = active_key_file_;
    journal.staged_key_file = active_key_file_;
    journal.staged_key_file += ".stage-" + journal.transaction_id;
    // Fixed rollback-key location allows recovery to authenticate the
    // journal even when the active key path already contains the new key.
    journal.rollback_key_file = active_key_file_;
    journal.rollback_key_file += ".rotation-rollback";

    bool staged_store_exists = false, staged_key_exists = false;
    bool rollback_store_exists = false, rollback_key_exists = false;
    if (!exists_without_error(journal.staged_store, staged_store_exists, error) ||
        !exists_without_error(journal.staged_key_file, staged_key_exists, error) ||
        !exists_without_error(journal.rollback_store, rollback_store_exists, error) ||
        !exists_without_error(journal.rollback_key_file, rollback_key_exists, error)) return false;
    if (staged_store_exists || staged_key_exists ||
        rollback_store_exists || rollback_key_exists) {
        error = "A generated rotation staging or rollback path already exists";
        return false;
    }

    if (!journal_store_.save_atomic(journal_file_, journal, old_key, new_key, crypto_, error))
        return false;

    const auto abort_and_rollback = [&](const std::string& cause) {
        std::string rollback_error;
        if (!rollback(journal, rollback_error)) {
            error = cause + "; rollback incomplete: " + rollback_error;
        } else {
            error = cause;
        }
        return false;
    };

    const auto rekey = manager_.rekey_snapshot_store(journal.staged_store, new_key);
    if (!rekey.success) return abort_and_rollback(
        "Cannot prepare encrypted snapshot store: " + rekey.error);

    if (!key_store_.store_protected(journal.staged_key_file, new_key, error))
        return abort_and_rollback("Cannot stage protected replacement key: " + error);
    auto staged_key = key_store_.load_existing(journal.staged_key_file, key_error);
    const auto staged_fingerprint = staged_key
        ? BackupRotationJournalStore::key_fingerprint(*staged_key, crypto_) : std::nullopt;
    const auto expected_fingerprint = BackupRotationJournalStore::key_fingerprint(new_key, crypto_);
    if (!staged_key || !staged_fingerprint || !expected_fingerprint ||
        *staged_fingerprint != *expected_fingerprint) {
        if (staged_key) secure_clear_key(*staged_key);
        return abort_and_rollback("Staged protected key failed verification: " + key_error);
    }
    secure_clear_key(*staged_key);

    if (!rename_absent_target(journal.active_store, journal.rollback_store, error))
        return abort_and_rollback(error);
    if (!rename_absent_target(journal.staged_store, journal.active_store, error))
        return abort_and_rollback(error);
    journal.phase = BackupRotationPhase::SnapshotStoreSwapped;
    if (!journal_store_.save_atomic(journal_file_, journal, old_key, new_key, crypto_, error))
        return abort_and_rollback(error);

    if (!rename_absent_target(journal.active_key_file, journal.rollback_key_file, error))
        return abort_and_rollback(error);
    if (!rename_absent_target(journal.staged_key_file, journal.active_key_file, error))
        return abort_and_rollback(error);
    journal.phase = BackupRotationPhase::KeyStoreSwapped;
    if (!journal_store_.save_atomic(journal_file_, journal, old_key, new_key, crypto_, error))
        return abort_and_rollback(error);

    auto published_key = key_store_.load_existing(journal.active_key_file, key_error);
    const auto published_fingerprint = published_key
        ? BackupRotationJournalStore::key_fingerprint(*published_key, crypto_) : std::nullopt;
    const bool key_valid = published_fingerprint && expected_fingerprint &&
        *published_fingerprint == *expected_fingerprint;
    if (published_key) secure_clear_key(*published_key);
    if (!key_valid) return abort_and_rollback(
        "Published protected key failed fingerprint verification: " + key_error);

    journal.phase = BackupRotationPhase::Committed;
    if (!journal_store_.save_atomic(journal_file_, journal, old_key, new_key, crypto_, error))
        return abort_and_rollback(error);

    return finish_committed(journal, error);
}

bool BackupRotationCoordinator::rollback(const BackupRotationJournal& journal,
    std::string& error) const {
    error.clear();
    bool rollback_store_exists = false;
    if (!exists_without_error(journal.rollback_store, rollback_store_exists, error)) return false;
    if (rollback_store_exists) {
        if (!remove_if_present(journal.active_store, error) ||
            !rename_absent_target(journal.rollback_store, journal.active_store, error)) return false;
    } else {
        bool active_exists = false;
        if (!exists_without_error(journal.active_store, active_exists, error)) return false;
        if (!active_exists) {
            error = "Old snapshot store is unavailable; refusing destructive recovery";
            return false;
        }
    }

    bool rollback_key_exists = false;
    if (!exists_without_error(journal.rollback_key_file, rollback_key_exists, error)) return false;
    if (rollback_key_exists) {
        if (!remove_if_present(journal.active_key_file, error) ||
            !rename_absent_target(journal.rollback_key_file, journal.active_key_file, error)) return false;
    } else {
        bool active_key_exists = false;
        if (!exists_without_error(journal.active_key_file, active_key_exists, error)) return false;
        if (!active_key_exists) {
            error = "Old protected key is unavailable; refusing destructive recovery";
            return false;
        }
    }

    if (!remove_if_present(journal.staged_store, error) ||
        !remove_if_present(journal.staged_key_file, error)) return false;
    return journal_store_.remove(journal_file_, error);
}

bool BackupRotationCoordinator::finish_committed(const BackupRotationJournal& journal,
    std::string& error) const {
    error.clear();
    // Keep the journal and old authentication key until bulky rollback data
    // and staging artifacts are removed. A crash during cleanup can then retry.
    if (!remove_if_present(journal.rollback_store, error) ||
        !remove_if_present(journal.staged_store, error) ||
        !remove_if_present(journal.staged_key_file, error)) return false;
    // The journal must be removed before its old authentication key.
    if (!journal_store_.remove(journal_file_, error)) return false;
    return remove_if_present(journal.rollback_key_file, error);
}

bool BackupRotationCoordinator::recover(std::string& error) {
    error.clear();
    if (journal_file_.empty() || lock_file_.empty()) {
        error = "Backup recovery paths must be valid absolute paths";
        return false;
    }
    BackupRotationLock process_lock;
    if (!process_lock.acquire(lock_file_, error)) return false;
    auto operation_guard = manager_.operation_gate()->acquire();

    bool journal_exists = false;
    if (!exists_without_error(journal_file_, journal_exists, error)) return false;
    if (!journal_exists) return true;

    // The old key is at rollback_key_file after its atomic rename; before
    // that point it remains at active_key_file. Never create a key in recovery.
    std::string key_error;
    // Rotation rollback key uses a fixed sibling path so recovery can find it
    // before authenticating the journal that contains its transaction paths.
    auto fixed_rollback_key = active_key_file_;
    fixed_rollback_key += ".rotation-rollback";
    bool has_rollback_key = false;
    if (!exists_without_error(fixed_rollback_key, has_rollback_key, error)) return false;
    auto journal_key = key_store_.load_existing(
        has_rollback_key ? fixed_rollback_key : active_key_file_, key_error);
    if (!journal_key) {
        error = "Cannot read the old journal authentication key: " + key_error;
        return false;
    }
    std::string load_error;
    auto journal = journal_store_.load(journal_file_, *journal_key, crypto_, load_error);
    secure_clear_key(*journal_key);
    if (!journal) {
        error = "Cannot authenticate rotation journal: " + load_error;
        return false;
    }
    auto expected_rollback_key = active_key_file_;
    expected_rollback_key += ".rotation-rollback";
    if (journal->active_store != active_store_ ||
        journal->active_key_file != active_key_file_ ||
        journal->rollback_key_file != expected_rollback_key) {
        error = "Authenticated rotation journal does not belong to this coordinator";
        return false;
    }
    if (journal->phase == BackupRotationPhase::Committed) {
        auto new_key = key_store_.load_existing(journal->active_key_file, key_error);
        const bool valid = new_key && journal_store_.verify_new_key(*journal, *new_key, crypto_);
        if (new_key) secure_clear_key(*new_key);
        if (!valid) {
            error = "Committed rotation has no verifiable active replacement key";
            return false;
        }
        return finish_committed(*journal, error);
    }
    return rollback(*journal, error);
}

} // namespace automind::backup
