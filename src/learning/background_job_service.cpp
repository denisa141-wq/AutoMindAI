#include "learning/background_job_service.hpp"

#include <exception>
#include <utility>

namespace automind::learning {

BackgroundJobOutcome BackgroundJobOutcome::completed() {
    return {BackgroundJobOutcomeKind::Completed, {}};
}

BackgroundJobOutcome BackgroundJobOutcome::paused(std::string reason) {
    return {BackgroundJobOutcomeKind::Paused, std::move(reason)};
}

BackgroundJobOutcome BackgroundJobOutcome::failed(std::string reason) {
    return {BackgroundJobOutcomeKind::Failed, std::move(reason)};
}

BackgroundJobService::BackgroundJobService(
    BackgroundJobStore& store,
    automind::runtime::ResourceTaskScheduler& scheduler)
    : store_(store), scheduler_bridge_(store, scheduler) {}

BackgroundJobService::~BackgroundJobService() {
    stop();
}

bool BackgroundJobService::valid_kind(LearningJobKind kind) noexcept {
    return static_cast<unsigned int>(kind) <=
        static_cast<unsigned int>(LearningJobKind::CodeAnalysis);
}

bool BackgroundJobService::register_handler(
    LearningJobKind kind, std::uint64_t estimated_memory_mb,
    Handler handler, std::string* error) {
    if (!valid_kind(kind) || estimated_memory_mb == 0U || !handler) {
        if (error) *error = "A valid job kind, non-zero memory estimate, and handler are required";
        return false;
    }

    std::lock_guard lock(mutex_);
    if (started_) {
        if (error) *error = "Handlers cannot be changed while the background service is running";
        return false;
    }
    const auto key = static_cast<unsigned int>(kind);
    if (handlers_.contains(key)) {
        if (error) *error = "A handler is already registered for this job kind";
        return false;
    }
    handlers_.emplace(key, RegisteredHandler{estimated_memory_mb, std::move(handler)});
    return true;
}

void BackgroundJobService::set_enabled(bool enabled) noexcept {
    {
        std::lock_guard lock(mutex_);
        enabled_ = enabled;
        if (!enabled_) current_job_stop_.request_stop();
    }
    changed_.notify_all();
}

bool BackgroundJobService::start(std::string* error) {
    std::lock_guard lock(mutex_);
    if (started_) {
        if (error) *error = "Background job service is already running";
        return false;
    }
    for (unsigned int kind = 0U;
         kind <= static_cast<unsigned int>(LearningJobKind::CodeAnalysis); ++kind) {
        if (!handlers_.contains(kind)) {
            if (error) *error =
                "Register a trusted built-in handler for every supported job kind before starting the worker";
            return false;
        }
    }
    started_ = true;
    worker_ = std::jthread([this](std::stop_token token) { worker_loop(token); });
    return true;
}

void BackgroundJobService::stop() noexcept {
    {
        std::lock_guard lock(mutex_);
        if (!started_) return;
        enabled_ = false;
        current_job_stop_.request_stop();
        worker_.request_stop();
    }
    changed_.notify_all();
    if (worker_.joinable()) worker_.join();
    {
        std::lock_guard lock(mutex_);
        started_ = false;
    }
}

bool BackgroundJobService::running() const noexcept {
    std::lock_guard lock(mutex_);
    return started_;
}

bool BackgroundJobService::run_one(
    std::chrono::milliseconds timeout, std::string* error) {
    std::lock_guard execution_lock(execution_mutex_);

    RegisteredHandler registered;
    LearningJob pending;
    {
        std::lock_guard lock(mutex_);
        if (!enabled_) {
            if (error) *error = "Background learning is disabled";
            return false;
        }
    }

    bool found = false;
    for (const auto& job : store_.all()) {
        if (job.state == LearningJobState::Queued ||
            job.state == LearningJobState::Paused) {
            pending = job;
            found = true;
            break;
        }
    }
    if (!found) {
        if (error) *error = "No queued or paused learning jobs are available";
        return false;
    }

    std::stop_token job_token;
    {
        std::lock_guard lock(mutex_);
        const auto it = handlers_.find(static_cast<unsigned int>(pending.kind));
        if (!enabled_) {
            if (error) *error = "Background learning was disabled before the job was claimed";
            return false;
        }
        if (it == handlers_.end()) {
            if (error) *error = "No trusted built-in handler is registered for this job kind";
            return false;
        }
        registered = it->second;
        current_job_stop_ = std::stop_source{};
        job_token = current_job_stop_.get_token();
    }

    auto execution = scheduler_bridge_.start_next(
        timeout, registered.estimated_memory_mb, error);
    if (!execution) return false;

    const auto claimed = store_.find(execution->job_id());
    if (!claimed) {
        (void)execution->fail("Claimed learning job disappeared from the durable store");
        if (error) *error = "Claimed learning job could not be reloaded";
        return false;
    }
    if (claimed->kind != pending.kind) {
        (void)execution->pause("Job kind changed while another consumer claimed the queue");
        if (error) *error = "Claimed job kind did not match the selected handler";
        return false;
    }

    BackgroundJobOutcome outcome;
    try {
        outcome = registered.callback(*claimed, *execution, job_token);
    } catch (const std::exception& exception) {
        outcome = BackgroundJobOutcome::failed(
            std::string("Built-in learning handler threw: ") + exception.what());
    } catch (...) {
        outcome = BackgroundJobOutcome::failed(
            "Built-in learning handler threw an unknown exception");
    }

    // Disabling or stopping is cooperative: handlers must poll the supplied
    // stop token and persist checkpoints before returning Paused.
    if (job_token.stop_requested() &&
        outcome.kind == BackgroundJobOutcomeKind::Completed) {
        outcome = BackgroundJobOutcome::paused(
            "Background learning was paused before completion was committed");
    }

    switch (outcome.kind) {
    case BackgroundJobOutcomeKind::Completed:
        return execution->complete(error);
    case BackgroundJobOutcomeKind::Paused:
        return execution->pause(std::move(outcome.message), error);
    case BackgroundJobOutcomeKind::Failed:
        return execution->fail(
            outcome.message.empty() ? "Background job handler reported failure"
                                     : std::move(outcome.message), error);
    }
    if (error) *error = "Background handler returned an invalid outcome";
    return false;
}

void BackgroundJobService::worker_loop(std::stop_token stop_token) noexcept {
    while (!stop_token.stop_requested()) {
        {
            std::unique_lock lock(mutex_);
            changed_.wait_for(lock, std::chrono::milliseconds(100));
            if (stop_token.stop_requested()) break;
            if (!enabled_) continue;
        }

        std::string ignored_error;
        (void)run_one(std::chrono::milliseconds(250), &ignored_error);
    }
}

} // namespace automind::learning
