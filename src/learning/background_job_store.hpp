#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace automind::learning {

class BackgroundJobStoreLock;

enum class LearningJobKind : std::uint8_t {
    Research,
    KnowledgeIndex,
    Benchmark,
    CodeAnalysis
};

enum class LearningJobState : std::uint8_t {
    Queued,
    Running,
    Paused,
    Completed,
    Failed,
    Cancelled
};

struct LearningJob {
    std::string id;
    LearningJobKind kind{LearningJobKind::Research};
    LearningJobState state{LearningJobState::Queued};
    std::uint8_t progress_percent{0U};
    std::string workspace_relative;
    std::string checkpoint;
    std::string last_error;
};

// Durable job metadata and resumable checkpoints. This store does not execute
// jobs; an executor must acquire ResourceTaskScheduler leases before doing work.
class BackgroundJobStore final {
public:
    explicit BackgroundJobStore(std::filesystem::path state_file);
    ~BackgroundJobStore();

    BackgroundJobStore(const BackgroundJobStore&) = delete;
    BackgroundJobStore& operator=(const BackgroundJobStore&) = delete;

    [[nodiscard]] bool load(std::string* error = nullptr);
    [[nodiscard]] std::optional<std::string> enqueue(
        LearningJobKind kind, std::string workspace_relative,
        std::string* error = nullptr);
    [[nodiscard]] bool transition(
        const std::string& id, LearningJobState next,
        std::string error_text = {}, std::string* error = nullptr);
    [[nodiscard]] bool save_checkpoint(
        const std::string& id, std::uint32_t progress_percent,
        std::string checkpoint, std::string* error = nullptr);
    [[nodiscard]] std::vector<LearningJob> all() const;
    [[nodiscard]] std::optional<LearningJob> find(const std::string& id) const;
    [[nodiscard]] std::size_t queued_count() const;

private:
    [[nodiscard]] bool persist_locked(
        const std::vector<LearningJob>& snapshot, std::string* error) const;
    [[nodiscard]] static bool valid_workspace(const std::string& path);
    [[nodiscard]] static bool valid_text(const std::string& value,
                                         std::size_t max_size,
                                         bool allow_empty);

    std::filesystem::path state_file_;
    std::unique_ptr<BackgroundJobStoreLock> process_lock_;
    mutable std::mutex mutex_;
    std::vector<LearningJob> jobs_;
    std::uint64_t next_id_{1U};
};

} // namespace automind::learning
