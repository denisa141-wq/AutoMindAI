#include "learning/background_job_scheduler.hpp"

#include <utility>

namespace automind::learning {

LearningJobExecution::LearningJobExecution(
    BackgroundJobStore* store, std::string id,
    automind::runtime::ResourceTaskScheduler::Lease lease) noexcept
    : store_(store), id_(std::move(id)), lease_(std::move(lease)) {}

LearningJobExecution::~LearningJobExecution() {
    release_as_paused();
}

LearningJobExecution::LearningJobExecution(LearningJobExecution&& other) noexcept
    : store_(std::exchange(other.store_, nullptr)),
      id_(std::move(other.id_)), lease_(std::move(other.lease_)) {}

LearningJobExecution& LearningJobExecution::operator=(
    LearningJobExecution&& other) noexcept {
    if (this != &other) {
        release_as_paused();
        store_ = std::exchange(other.store_, nullptr);
        id_ = std::move(other.id_);
        lease_ = std::move(other.lease_);
    }
    return *this;
}

LearningJobExecution::operator bool() const noexcept {
    return store_ != nullptr && static_cast<bool>(lease_);
}

const std::string& LearningJobExecution::job_id() const noexcept {
    return id_;
}

bool LearningJobExecution::checkpoint(
    std::uint32_t progress_percent, std::string data, std::string* error) {
    if (!*this) {
        if (error) *error = "Learning job execution handle is not active";
        return false;
    }
    return store_->save_checkpoint(id_, progress_percent, std::move(data), error);
}

bool LearningJobExecution::complete(std::string* error) {
    if (!*this) {
        if (error) *error = "Learning job execution handle is not active";
        return false;
    }
    if (!store_->transition(id_, LearningJobState::Completed, {}, error)) return false;
    store_ = nullptr;
    id_.clear();
    lease_ = {};
    return true;
}

bool LearningJobExecution::pause(std::string* error) {
    return pause(std::string{}, error);
}

bool LearningJobExecution::pause(std::string reason, std::string* error) {
    if (!*this) {
        if (error) *error = "Learning job execution handle is not active";
        return false;
    }
    if (!store_->transition(id_, LearningJobState::Paused, std::move(reason), error)) return false;
    store_ = nullptr;
    id_.clear();
    lease_ = {};
    return true;
}

bool LearningJobExecution::fail(std::string reason, std::string* error) {
    if (!*this) {
        if (error) *error = "Learning job execution handle is not active";
        return false;
    }
    if (!store_->transition(id_, LearningJobState::Failed, std::move(reason), error)) {
        return false;
    }
    store_ = nullptr;
    id_.clear();
    lease_ = {};
    return true;
}

void LearningJobExecution::release_as_paused() noexcept {
    if (store_ != nullptr && lease_) {
        // Preserve the last durable checkpoint when an executor exits without
        // explicitly completing, pausing, or failing the job.
        (void)store_->transition(id_, LearningJobState::Paused,
                                 "Execution handle released before an explicit outcome");
    }
    store_ = nullptr;
    id_.clear();
    lease_ = {};
}

LearningJobScheduler::LearningJobScheduler(
    BackgroundJobStore& store,
    automind::runtime::ResourceTaskScheduler& scheduler) noexcept
    : store_(store), scheduler_(scheduler) {}

std::optional<LearningJobExecution> LearningJobScheduler::start_next(
    std::chrono::milliseconds timeout, std::uint64_t estimated_memory_mb,
    std::string* error) {
    // Background work is never admitted without an explicit, non-zero
    // memory estimate. Treating zero as "no budget required" would bypass
    // the verified resource-budget gate for heavy jobs.
    if (estimated_memory_mb == 0U) {
        if (error) *error = "Background learning jobs require a non-zero memory estimate";
        return std::nullopt;
    }

    for (const auto& job : store_.all()) {
        if (job.state != LearningJobState::Queued &&
            job.state != LearningJobState::Paused) {
            continue;
        }

        automind::runtime::AiTaskRequest request;
        request.task_class = automind::runtime::AiTaskClass::BackgroundHeavy;
        request.estimated_memory_mb = estimated_memory_mb;
        request.requires_memory_budget = true;

        auto lease = scheduler_.acquire(request, timeout, error);
        if (!lease) return std::nullopt;

        if (!store_.transition(job.id, LearningJobState::Running, {}, error)) {
            // A concurrent consumer may have claimed this job. Releasing the
            // local lease allows another eligible task to proceed.
            lease.reset();
            continue;
        }

        return LearningJobExecution(&store_, job.id, std::move(*lease));
    }

    if (error) *error = "No queued or paused learning jobs are available";
    return std::nullopt;
}

std::optional<LearningJobExecution> LearningJobScheduler::start_job(
    const std::string& job_id, std::chrono::milliseconds timeout,
    std::uint64_t estimated_memory_mb, std::string* error) {
    if (job_id.empty() || estimated_memory_mb == 0U) {
        if (error) *error = "A job ID and non-zero memory estimate are required";
        return std::nullopt;
    }
    const auto job = store_.find(job_id);
    if (!job || (job->state != LearningJobState::Queued &&
                 job->state != LearningJobState::Paused)) {
        if (error) *error = "Selected learning job is no longer available";
        return std::nullopt;
    }

    automind::runtime::AiTaskRequest request;
    request.task_class = automind::runtime::AiTaskClass::BackgroundHeavy;
    request.estimated_memory_mb = estimated_memory_mb;
    request.requires_memory_budget = true;
    auto lease = scheduler_.acquire(request, timeout, error);
    if (!lease) return std::nullopt;

    if (!store_.transition(job_id, LearningJobState::Running, {}, error)) {
        lease.reset();
        return std::nullopt;
    }
    return LearningJobExecution(&store_, job_id, std::move(*lease));
}

} // namespace automind::learning
