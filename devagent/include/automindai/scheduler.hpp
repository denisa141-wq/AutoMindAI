#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <cstddef>
#include <optional>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>

namespace automindai {

inline constexpr std::size_t kMaxScheduledTaskIdBytes = 256;

// Low/Normal are background work; High/Critical are interactive work.
enum class TaskPriority : std::uint8_t { Low = 0, Normal = 1, High = 2, Critical = 3 };
// Values are persisted in SQLite. Append new states; never renumber existing ones.
enum class TaskState : std::uint8_t {
    Pending = 0, Running = 1, Paused = 2, Completed = 3,
    Cancelled = 4, Failed = 5, CancelRequested = 6, Quarantined = 7
};

struct ScheduledTask {
    std::string id;
    std::string payload;
    TaskPriority priority{TaskPriority::Normal};
    TaskState state{TaskState::Pending};
    std::uint64_t sequence{0};
    std::uint32_t attempts{0};
    std::int64_t not_before_unix_ms{0};
};

enum class TaskFinalization : std::uint8_t {
    Completed, Cancelled, Retried, Failed, Quarantined, PersistenceFailure, InvalidState
};

class Scheduler {
public:
    explicit Scheduler(std::filesystem::path persistence_file);

    [[nodiscard]] bool enqueue(ScheduledTask task);
    [[nodiscard]] std::optional<ScheduledTask> take_next();
    [[nodiscard]] std::optional<ScheduledTask> take_next(std::size_t max_background_jobs);
    // Explicit operator/runtime pause and telemetry-derived pause are independent.
    void set_background_paused(bool paused);
    void set_resource_background_paused(bool paused);
    [[nodiscard]] bool background_paused() const;
    [[nodiscard]] std::size_t active_background_jobs() const;
    [[nodiscard]] std::size_t queued_background_jobs() const;
    [[nodiscard]] bool cancel(const std::string& id);
    [[nodiscard]] bool cancellation_requested(const std::string& id) const;
    [[nodiscard]] bool acknowledge_cancel(const std::string& id);
    [[nodiscard]] bool pause_task(const std::string& id);
    [[nodiscard]] bool resume_task(const std::string& id);
    void pause();
    void resume();
    [[nodiscard]] bool complete(const std::string& id);
    [[nodiscard]] bool fail(const std::string& id);
    [[nodiscard]] bool retry(const std::string& id,
                             std::chrono::milliseconds delay = {});
    // Atomically resolves cancellation against the handler outcome under the scheduler lock.
    [[nodiscard]] TaskFinalization finalize(const std::string& id,
                                            bool succeeded,
                                            bool retry_requested,
                                            std::chrono::milliseconds retry_delay = {},
                                            bool quarantine_on_exhaustion = false);
    // Reconcile an externally committed completion after crash recovery.
    [[nodiscard]] bool reconcile_completed(const std::string& id);

    [[nodiscard]] bool load();
    [[nodiscard]] bool save() const;
    [[nodiscard]] std::optional<ScheduledTask> find(const std::string& id) const;
    [[nodiscard]] std::vector<ScheduledTask> snapshot() const;
    [[nodiscard]] bool is_paused() const;

private:
    struct QueueEntry {
        TaskPriority priority;
        std::uint64_t sequence;
        std::string id;
    };
    struct QueueOrder {
        bool operator()(const QueueEntry& lhs, const QueueEntry& rhs) const noexcept;
    };

    [[nodiscard]] bool save_locked() const;
    void queue_locked(const ScheduledTask& task);

    std::filesystem::path persistence_file_;
    mutable std::mutex mutex_;
    std::unordered_map<std::string, ScheduledTask> tasks_;
    std::priority_queue<QueueEntry, std::vector<QueueEntry>, QueueOrder> ready_;
    std::uint64_t next_sequence_{1};
    bool paused_{false};
    bool background_paused_{false};
    bool resource_background_paused_{false};
};

} // namespace automindai
