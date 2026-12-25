#pragma once

#include "learning/apsds_planner.hpp"
#include "learning/background_job_service.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <stop_token>

namespace automind::learning::apsds {

// Bridges the planner to AutoMindAI's existing durable job store, cooperative
// BackgroundJobService, and global ResourceTaskScheduler. Only trusted native
// step handlers can execute; protected-risk steps remain blocked.
class JobBridge final {
public:
    using StepHandler = std::function<BackgroundJobOutcome(
        const Goal&, const Step&, LearningJobExecution&, std::stop_token)>;
    using StepVerifier = std::function<bool(
        const Goal&, const Step&, const LearningJob&, std::stop_token, std::string&)>;

    JobBridge(PlanningEngine& planner,
              BackgroundJobStore& store,
              BackgroundJobService& service,
              std::uint64_t estimated_memory_mb,
              StepHandler handler,
              StepVerifier verifier,
              LearningJobKind job_kind = LearningJobKind::CodeAnalysis);

    JobBridge(const JobBridge&) = delete;
    JobBridge& operator=(const JobBridge&) = delete;

    [[nodiscard]] bool register_handler(std::string* error = nullptr);
    [[nodiscard]] std::optional<std::size_t> enqueue_ready_steps(
        std::string* error = nullptr);

private:
    [[nodiscard]] BackgroundJobOutcome execute(
        const LearningJob& job, LearningJobExecution& execution,
        std::stop_token stop_token);
    [[nodiscard]] static std::string workspace_for(
        const std::string& goal_id, const std::string& step_id);

    PlanningEngine& planner_;
    BackgroundJobStore& store_;
    BackgroundJobService& service_;
    std::uint64_t estimated_memory_mb_{0};
    StepHandler handler_;
    StepVerifier verifier_;
    LearningJobKind job_kind_{LearningJobKind::CodeAnalysis};
    bool registered_{false};
};

} // namespace automind::learning::apsds
