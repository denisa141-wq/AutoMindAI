#pragma once

#include "automindai/resource_aware_scheduler.hpp"
#include "automindai/runtime_worker_pool.hpp"
#include "automindai/scheduler.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

namespace automindai {

// A factory returns a fresh, not-yet-loaded runtime graph on every call;
// RuntimeSupervisor calls Scheduler::load() before starting its workers. Field
// order is intentional: workers are destroyed before dispatcher/scheduler.
struct RuntimeInstance {
    std::unique_ptr<Scheduler> scheduler;
    std::unique_ptr<ResourceAwareScheduler> dispatcher;
    std::unique_ptr<RuntimeWorkerPool> worker_pool;
    // Optional durable subsystem recovery, called after scheduler recovery and before workers start.
    std::function<bool(std::string&)> restore_after_scheduler_load{};
};

class RuntimeSupervisor {
public:
    enum class State {
        Stopped,
        Starting,
        Running,
        Restarting,
        Stopping,
        Degraded
    };

    struct Config {
        std::chrono::milliseconds health_check_interval{250};
        std::chrono::milliseconds startup_grace_period{2000};
        std::chrono::milliseconds restart_base_delay{250};
        std::chrono::milliseconds restart_max_delay{10000};
        std::uint32_t max_restart_attempts{3};
        std::chrono::milliseconds task_stall_timeout{std::chrono::minutes(5)};
    };

    struct Status {
        State state{State::Stopped};
        std::uint32_t restart_attempts{0};
        std::uint64_t worker_failures{0};
        std::size_t active_workers{0};
        bool healthy{false};
        std::string last_error;
    };

    using RuntimeFactory = std::function<RuntimeInstance()>;

    explicit RuntimeSupervisor(RuntimeFactory factory);
    RuntimeSupervisor(RuntimeFactory factory, Config config);

    RuntimeSupervisor(const RuntimeSupervisor&) = delete;
    RuntimeSupervisor& operator=(const RuntimeSupervisor&) = delete;
    // The owner must join the thread executing run() before destroying this object.
    ~RuntimeSupervisor();

    // Runs the watchdog loop on the caller's thread until stop is requested.
    // Returns false if the bounded restart budget is exhausted.
    [[nodiscard]] bool run(std::stop_token stop_token = {});

    void request_restart() noexcept;
    void request_stop() noexcept;

    // Idempotent for a previously accepted task with the same id, payload,
    // priority and not-before timestamp. Reusing an id for different work or
    // scheduling is rejected so a lost response can be safely retried.
    [[nodiscard]] bool enqueue(ScheduledTask task);
    [[nodiscard]] std::optional<ScheduledTask> find(const std::string& id) const;
    [[nodiscard]] std::vector<ScheduledTask> quarantined_tasks() const;
    [[nodiscard]] bool cancel_task(const std::string& id);
    [[nodiscard]] bool healthy() const noexcept;
    // False when a running task has stopped reporting cooperative progress.
    // OS service managers can use this to withhold watchdog heartbeats and
    // restart the whole process; worker threads are never force-killed in-process.
    [[nodiscard]] bool watchdog_healthy() const noexcept;
    [[nodiscard]] Status status() const;

private:
    [[nodiscard]] bool build_and_start(std::stop_token stop_token);
    [[nodiscard]] bool restart(std::stop_token stop_token);
    void destroy_instance(State next_state);
    [[nodiscard]] bool wait_for(std::chrono::milliseconds duration,
                                std::stop_token stop_token,
                                bool wake_on_restart);
    [[nodiscard]] std::chrono::milliseconds backoff_for(
        std::uint32_t attempt) const noexcept;
    void set_error(std::string message);

    RuntimeFactory factory_;
    Config config_;
    mutable std::mutex mutex_;
    std::optional<RuntimeInstance> instance_;
    State state_{State::Stopped};
    std::uint32_t restart_attempts_{0};
    std::uint64_t total_worker_failures_{0};
    std::string last_error_;
    bool run_started_{false};

    std::atomic_bool stop_requested_{false};
    std::atomic_bool restart_requested_{false};
    std::mutex wait_mutex_;
    std::condition_variable_any wake_;
};

} // namespace automindai
