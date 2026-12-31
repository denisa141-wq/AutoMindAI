#include "automindai/runtime_service.hpp"

#include <algorithm>
#include <exception>
#include <utility>

namespace automindai {
namespace {
std::int64_t steady_now_ns() noexcept {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
} // namespace

RuntimeService::RuntimeService(Scheduler& scheduler,
                               ResourceAwareScheduler& dispatcher,
                               TaskExecutor executor)
    : RuntimeService(scheduler, dispatcher, std::move(executor), Config{}) {}

RuntimeService::RuntimeService(Scheduler& scheduler,
                               ResourceAwareScheduler& dispatcher,
                               CooperativeTaskExecutor executor)
    : RuntimeService(scheduler, dispatcher, std::move(executor), Config{}) {}

RuntimeService::RuntimeService(Scheduler& scheduler,
                               ResourceAwareScheduler& dispatcher,
                               CooperativeTaskExecutor executor,
                               Config config)
    : RuntimeService(scheduler, dispatcher, TaskExecutor{}, config) {
    cooperative_executor_ = std::move(executor);
}

RuntimeService::RuntimeService(Scheduler& scheduler,
                               ResourceAwareScheduler& dispatcher,
                               TaskExecutor executor,
                               Config config)
    : scheduler_(scheduler),
      dispatcher_(dispatcher),
      executor_(std::move(executor)),
      config_(config) {
    if (config_.idle_poll_interval <= std::chrono::milliseconds::zero()) {
        config_.idle_poll_interval = std::chrono::milliseconds(100);
    }
    if (config_.max_attempts == 0) {
        config_.max_attempts = 1;
    }
    if (config_.retry_base_delay <= std::chrono::milliseconds::zero()) {
        config_.retry_base_delay = std::chrono::milliseconds(250);
    } else if (config_.retry_base_delay > std::chrono::milliseconds(30000)) {
        config_.retry_base_delay = std::chrono::milliseconds(30000);
    }
}

bool RuntimeService::run_once(const bool interactive_workload_active,
                              const std::stop_token stop_token) {
    if (stop_token.stop_requested()) {
        return false;
    }

    bool interactive_active = interactive_workload_active;
    if (config_.interactive_workload_probe) {
        try {
            interactive_active = interactive_active || config_.interactive_workload_probe();
        } catch (...) {
            // Unknown interaction state must never admit new background work.
            interactive_active = true;
        }
    }

    auto task = config_.interactive_only_worker
        ? dispatcher_.take_next_interactive(interactive_active)
        : dispatcher_.take_next(interactive_active);
    if (!task) {
        return false;
    }
    started_.fetch_add(1, std::memory_order_relaxed);
    task_active_.store(true, std::memory_order_release);
    task_last_progress_ns_.store(steady_now_ns(), std::memory_order_release);
    if (config_.audit_log &&
        !append_audit_event(*task, "task.started", "execution accepted")) {
        const auto finalization = scheduler_.finalize(task->id, false, false);
        if (finalization == TaskFinalization::Cancelled) {
            cancelled_.fetch_add(1, std::memory_order_relaxed);
        } else if (finalization == TaskFinalization::Failed) {
            failed_.fetch_add(1, std::memory_order_relaxed);
        } else if (finalization == TaskFinalization::PersistenceFailure) {
            persistence_failures_.fetch_add(1, std::memory_order_relaxed);
        }
        audit_failures_.fetch_add(1, std::memory_order_relaxed);
        task_active_.store(false, std::memory_order_release);
        task_last_progress_ns_.store(0, std::memory_order_release);
        return true;
    }

    const CancellationProbe cancellation_requested = [this, &task, stop_token] {
        if (stop_token.stop_requested()) {
            // Signal the cooperative handler even if persisting CancelRequested
            // fails. The finalizer will then either durably settle the task or
            // leave it recoverable without trapping shutdown in the handler.
            (void)scheduler_.cancel(task->id);
            return true;
        }
        return scheduler_.cancellation_requested(task->id);
    };

    const PauseCheckpoint pause_checkpoint = [this, &task, &cancellation_requested,
                                                stop_token, interactive_active] {
        mark_task_progress();
        const bool background = task->priority == TaskPriority::Low ||
                                task->priority == TaskPriority::Normal;
        const auto refresh_interactive_state = [this, interactive_active] {
            bool interactive = interactive_active;
            if (config_.interactive_workload_probe) {
                try {
                    interactive = config_.interactive_workload_probe();
                } catch (...) {
                    interactive = true;
                }
            }
            // Refresh resource telemetry even when no interaction probe is configured.
            dispatcher_.refresh_state(interactive);
        };

        refresh_interactive_state();
        while (background && scheduler_.background_paused()) {
            if (cancellation_requested()) {
                return false;
            }
            std::unique_lock lock(wait_mutex_);
            (void)wake_.wait_for(lock, stop_token, std::chrono::milliseconds(50), [this] {
                return !scheduler_.background_paused();
            });
            mark_task_progress();
            refresh_interactive_state();
        }
        return !cancellation_requested();
    };

    bool succeeded = false;
    try {
        if (cooperative_executor_) {
            succeeded = cooperative_executor_(*task, cancellation_requested, pause_checkpoint);
        } else if (executor_) {
            succeeded = executor_(*task, cancellation_requested);
        }
    } catch (const std::exception&) {
        succeeded = false;
    } catch (...) {
        succeeded = false;
    }

    if (stop_token.stop_requested()) {
        (void)scheduler_.cancel(task->id);
    }

    const auto exponent = std::min<std::uint32_t>(task->attempts - 1U, 16U);
    const auto multiplier = std::uint64_t{1} << exponent;
    const auto delay_count = std::min<std::uint64_t>(
        static_cast<std::uint64_t>(config_.retry_base_delay.count()) * multiplier,
        30000U);
    const bool retry_requested = !succeeded && task->attempts < config_.max_attempts;
    const auto finalization = scheduler_.finalize(
        task->id, succeeded, retry_requested,
        retry_requested ? std::chrono::milliseconds(delay_count) : std::chrono::milliseconds::zero(),
        !succeeded && !retry_requested && config_.quarantine_on_exhaustion);

    switch (finalization) {
    case TaskFinalization::Completed:
        completed_.fetch_add(1, std::memory_order_relaxed);
        if (config_.audit_log &&
            !append_audit_event(*task, "task.completed", "handler succeeded")) {
            audit_failures_.fetch_add(1, std::memory_order_relaxed);
        }
        break;
    case TaskFinalization::Cancelled:
        cancelled_.fetch_add(1, std::memory_order_relaxed);
        if (config_.audit_log &&
            !append_audit_event(*task, "task.cancelled", "cancellation acknowledged")) {
            audit_failures_.fetch_add(1, std::memory_order_relaxed);
        }
        break;
    case TaskFinalization::Retried:
        retried_.fetch_add(1, std::memory_order_relaxed);
        if (config_.audit_log &&
            !append_audit_event(*task, "task.retry_scheduled", "bounded retry scheduled")) {
            audit_failures_.fetch_add(1, std::memory_order_relaxed);
        }
        break;
    case TaskFinalization::Failed:
        failed_.fetch_add(1, std::memory_order_relaxed);
        if (config_.audit_log &&
            !append_audit_event(*task, "task.failed", "handler failed; quarantine disabled")) {
            audit_failures_.fetch_add(1, std::memory_order_relaxed);
        }
        break;
    case TaskFinalization::Quarantined:
        quarantined_.fetch_add(1, std::memory_order_relaxed);
        if (config_.audit_log &&
            !append_audit_event(*task, "task.quarantined",
                                "bounded retry budget exhausted; operator review required")) {
            audit_failures_.fetch_add(1, std::memory_order_relaxed);
        }
        break;
    case TaskFinalization::PersistenceFailure:
        // Never replay a handler whose external effects may already have occurred.
        persistence_failures_.fetch_add(1, std::memory_order_relaxed);
        if (config_.audit_log &&
            !append_audit_event(*task, "task.finalization_persistence_failed",
                                "durable outcome failed; automatic retry withheld")) {
            audit_failures_.fetch_add(1, std::memory_order_relaxed);
        }
        break;
    case TaskFinalization::InvalidState:
        persistence_failures_.fetch_add(1, std::memory_order_relaxed);
        if (config_.audit_log &&
            !append_audit_event(*task, "task.finalization_state_conflict",
                                "task was not in an executable state at finalization")) {
            audit_failures_.fetch_add(1, std::memory_order_relaxed);
        }
        break;
    }
    task_active_.store(false, std::memory_order_release);
    task_last_progress_ns_.store(0, std::memory_order_release);
    return true;
}

void RuntimeService::run(const std::stop_token stop_token) {
    while (!stop_token.stop_requested()) {
        if (run_once(false, stop_token)) {
            continue;
        }

        std::unique_lock lock(wait_mutex_);
        (void)wake_.wait_for(lock, stop_token, config_.idle_poll_interval,
                             [] { return false; });
    }
}

void RuntimeService::mark_task_progress() noexcept {
    if (task_active_.load(std::memory_order_acquire)) {
        task_last_progress_ns_.store(steady_now_ns(), std::memory_order_release);
    }
}

RuntimeService::Stats RuntimeService::stats() const noexcept {
    Stats result;
    result.started = started_.load(std::memory_order_relaxed);
    result.completed = completed_.load(std::memory_order_relaxed);
    result.failed = failed_.load(std::memory_order_relaxed);
    result.cancelled = cancelled_.load(std::memory_order_relaxed);
    result.retried = retried_.load(std::memory_order_relaxed);
    result.quarantined = quarantined_.load(std::memory_order_relaxed);
    result.persistence_failures = persistence_failures_.load(std::memory_order_relaxed);
    result.audit_failures = audit_failures_.load(std::memory_order_relaxed);
    result.task_active = task_active_.load(std::memory_order_acquire);
    if (result.task_active) {
        const auto last_progress = task_last_progress_ns_.load(std::memory_order_acquire);
        const auto now = steady_now_ns();
        if (last_progress > 0 && now > last_progress) {
            result.task_idle_ms = static_cast<std::uint64_t>(
                (now - last_progress) / 1000000);
        }
    }
    return result;
}

bool RuntimeService::append_audit_event(const ScheduledTask& task,
                                        const std::string& action,
                                        const std::string& result) {
    if (!config_.audit_log) {
        return true;
    }
    return config_.audit_log->append({
        task.id,
        "runtime-service",
        "0.1.0",
        action,
        {},
        "",
        std::nullopt,
        result
    });
}

} // namespace automindai
