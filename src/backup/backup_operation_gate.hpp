#pragma once

#include <mutex>
#include <optional>
#include <utility>

namespace automind::backup {

// In-process serialization for backup mutations and watcher scans.
// Share one instance between BackupManager and BackupChangeWatcher.
class BackupOperationGate final {
public:
    using Guard = std::unique_lock<std::recursive_mutex>;

    BackupOperationGate() = default;
    BackupOperationGate(const BackupOperationGate&) = delete;
    BackupOperationGate& operator=(const BackupOperationGate&) = delete;

    [[nodiscard]] Guard acquire() const { return Guard(mutex_); }

    [[nodiscard]] std::optional<Guard> try_acquire() const {
        Guard guard(mutex_, std::try_to_lock);
        if (!guard.owns_lock()) return std::nullopt;
        return std::optional<Guard>(std::move(guard));
    }

private:
    mutable std::recursive_mutex mutex_;
};

} // namespace automind::backup
