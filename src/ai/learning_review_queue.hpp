#pragma once

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace automind::ai {

enum class LearningReviewStatus : std::uint32_t { Pending = 0, Approved = 1, Rejected = 2 };

struct LearningCandidate {
    std::string id;
    std::string title;
    std::string content;
    std::string source_id;
    std::string reviewer;
    std::int64_t created_at_utc{0};
    std::int64_t reviewed_at_utc{0};
    LearningReviewStatus status{LearningReviewStatus::Pending};
};

struct LearningQueueResult {
    bool success{false};
    std::string error;
};

class LearningReviewQueue final {
public:
    explicit LearningReviewQueue(std::filesystem::path file_path);

    LearningQueueResult load();
    LearningQueueResult stage(LearningCandidate candidate);
    LearningQueueResult approve(const std::string& candidate_id,
                                const std::string& reviewer,
                                std::int64_t reviewed_at_utc,
                                bool explicit_user_confirmation);
    LearningQueueResult reject(const std::string& candidate_id,
                               const std::string& reviewer,
                               std::int64_t reviewed_at_utc,
                               bool explicit_user_confirmation);
    std::vector<LearningCandidate> candidates() const;
    std::vector<LearningCandidate> approved() const;
    std::vector<LearningCandidate> pending() const;

private:
    LearningQueueResult decide_locked(const std::string& candidate_id,
                                      const std::string& reviewer,
                                      std::int64_t reviewed_at_utc,
                                      bool explicit_user_confirmation,
                                      LearningReviewStatus status);
    LearningQueueResult persist_locked() const;
    static bool valid_candidate(const LearningCandidate& candidate, std::string& error);

    std::filesystem::path file_path_;
    mutable std::mutex mutex_;
    std::vector<LearningCandidate> candidates_;
};

} // namespace automind::ai
