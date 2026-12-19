#pragma once

#include "runtime/resource_task_scheduler.hpp"
#include "learning/background_job_store.hpp"

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

namespace automind::learning {

// Owns both the durable Running state and the scheduler lease for one job.
// The scheduler and store must outlive every execution handle.
class LearningJobExecution final {
public:
    LearningJobExecution() = default;
    ~LearningJobExecution();
    LearningJobExecution(const LearningJobExecution&) = delete;
    LearningJobExecution& operator=(const LearningJobExecution&) = delete;
    LearningJobExecution(LearningJobExecution&& other) noexcept;
    LearningJobExecution& operator=(LearningJobExecution&& other) noexcept;

    [[nodiscard]] explicit operator bool() const noexcept;
    [[nodiscard]] const std::string& job_id() const noexcept;
    [[nodiscard]] bool checkpoint(std::uint32_t progress_percent,
                                  std::string data,
                                  std::string* error = nullptr);
    [[nodiscard]] bool complete(std::string* error = nullptr);
    [[nodiscard]] bool pause(std::string* error = nullptr);
    [[nodiscard]] bool pause(std::string reason, std::string* error = nullptr);
    [[nodiscard]] bool fail(std::string reason,
                            std::string* error = nullptr);

private:
    friend class LearningJobScheduler;
    LearningJobExecution(BackgroundJobStore* store, std::string id,
                         automind::runtime::ResourceTaskScheduler::Lease lease) noexcept;
    void release_as_paused() noexcept;

    BackgroundJobStore* store_{nullptr};
    std::string id_;
    automind::runtime::ResourceTaskScheduler::Lease lease_;
};

// Admission adapter: background learning work must obtain a lease from the
// existing global ResourceTaskScheduler before its durable state becomes Running.
// It does not execute downloaded code or implement a worker itself.
class LearningJobScheduler final {
public:
    LearningJobScheduler(BackgroundJobStore& store,
                         automind::runtime::ResourceTaskScheduler& scheduler) noexcept;

    [[nodiscard]] std::optional<LearningJobExecution> start_next(
        std::chrono::milliseconds timeout,
        std::uint64_t estimated_memory_mb = 0U,
        std::string* error = nullptr);
    [[nodiscard]] std::optional<LearningJobExecution> start_job(
        const std::string& job_id,
        std::chrono::milliseconds timeout,
        std::uint64_t estimated_memory_mb,
        std::string* error = nullptr);

private:
    BackgroundJobStore& store_;
    automind::runtime::ResourceTaskScheduler& scheduler_;
};

} // namespace automind::learning
