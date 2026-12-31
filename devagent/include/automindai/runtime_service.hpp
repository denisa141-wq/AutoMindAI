#pragma once

#include "automindai/audit_log.hpp"
#include "automindai/resource_aware_scheduler.hpp"
#include "automindai/scheduler.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <stop_token>

namespace automindai {

class RuntimeService {
public:
    using CancellationProbe = std::function<bool()>;
    // Call at safe points in long-running handlers. Blocks background work
    // while paused and returns false when cancellation is requested.
    using PauseCheckpoint = std::function<bool()>;
    using CooperativeTaskExecutor =
        std::function<bool(const ScheduledTask&, const CancellationProbe&, const PauseCheckpoint&)>;
    // Executors are explicitly registered native handlers. Task payloads are
    // data only; this interface does not interpret them as commands or scripts.
    // Handlers must be idempotent: recovery may replay work after a crash between
    // an external side effect and durable task completion.
    using TaskExecutor =
        std::function<bool(const ScheduledTask&, const CancellationProbe&)>;

    struct Config {
        std::chrono::milliseconds idle_poll_interval{100};
        AuditLog* audit_log{nullptr};
        std::uint32_t max_attempts{3};
        std::chrono::milliseconds retry_base_delay{250};
        // Failed tasks are durably quarantined after the bounded retry budget is exhausted.
        bool quarantine_on_exhaustion{true};
        // Probe exceptions fail closed for background admission.
        std::function<bool()> interactive_workload_probe{};
        // Reserved pool workers dispatch only High/Critical tasks.
        bool interactive_only_worker{false};
    };

    struct Stats {
        std::uint64_t started{0};
        std::uint64_t completed{0};
        std::uint64_t failed{0};
        std::uint64_t cancelled{0};
        std::uint64_t retried{0};
        std::uint64_t quarantined{0};
        std::uint64_t persistence_failures{0};
        std::uint64_t audit_failures{0};
        bool task_active{false};
        std::uint64_t task_idle_ms{0};
    };

    RuntimeService(Scheduler& scheduler,
                   ResourceAwareScheduler& dispatcher,
                   TaskExecutor executor);
    RuntimeService(Scheduler& scheduler,
                   ResourceAwareScheduler& dispatcher,
                   TaskExecutor executor,
                   Config config);
    RuntimeService(Scheduler& scheduler,
                   ResourceAwareScheduler& dispatcher,
                   CooperativeTaskExecutor executor);
    RuntimeService(Scheduler& scheduler,
                   ResourceAwareScheduler& dispatcher,
                   CooperativeTaskExecutor executor,
                   Config config);

    // Executes at most one scheduled task. Returns false when no task is ready.
    [[nodiscard]] bool run_once(
        bool interactive_workload_active = false,
        std::stop_token stop_token = {});

    // One run() call is one worker loop. Hosts that need foreground dispatch while a
    // background handler is paused must run a bounded pool with one reserved interactive
    // worker; executor and probe callbacks must be thread-safe.
    // Executors must cooperate with cancellation and cooperative pause checkpoints.
    void run(std::stop_token stop_token);

    [[nodiscard]] Stats stats() const noexcept;

private:
    Scheduler& scheduler_;
    ResourceAwareScheduler& dispatcher_;
    TaskExecutor executor_;
    CooperativeTaskExecutor cooperative_executor_;
    Config config_;
    mutable std::mutex wait_mutex_;
    std::condition_variable_any wake_;
    std::atomic<std::uint64_t> started_{0};
    std::atomic<std::uint64_t> completed_{0};
    std::atomic<std::uint64_t> failed_{0};
    std::atomic<std::uint64_t> cancelled_{0};
    std::atomic<std::uint64_t> retried_{0};
    std::atomic<std::uint64_t> quarantined_{0};
    std::atomic<std::uint64_t> persistence_failures_{0};
    std::atomic<std::uint64_t> audit_failures_{0};
    std::atomic_bool task_active_{false};
    std::atomic<std::int64_t> task_last_progress_ns_{0};

    void mark_task_progress() noexcept;
    [[nodiscard]] bool append_audit_event(const ScheduledTask& task,
                                          const std::string& action,
                                          const std::string& result);
};

} // namespace automindai
