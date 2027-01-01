#include "test_temp_directory.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "automindai/runtime_supervisor.hpp"

#include <atomic>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <thread>

namespace {

class FixedTelemetryProvider final : public automindai::ResourceTelemetryProvider {
public:
    std::optional<automindai::ResourceTelemetry> sample(
        const bool interactive_workload_active) override {
        return automindai::ResourceTelemetry{
            8.0, 25.0, 70.0, std::nullopt, interactive_workload_active};
    }
};

automindai::RuntimeInstance make_instance(
    const std::filesystem::path& database,
    FixedTelemetryProvider& telemetry,
    automindai::ResourceMonitor& monitor,
    std::atomic_uint32_t* executions = nullptr,
    automindai::RuntimeWorkerPool::Config pool_config = {1, 1}) {
    automindai::RuntimeInstance instance;
    instance.scheduler = std::make_unique<automindai::Scheduler>(database);
    instance.dispatcher = std::make_unique<automindai::ResourceAwareScheduler>(
        *instance.scheduler, telemetry, monitor);

    automindai::RuntimeService::Config service_config;
    service_config.idle_poll_interval = std::chrono::milliseconds(2);
    instance.worker_pool = std::make_unique<automindai::RuntimeWorkerPool>(
        *instance.scheduler, *instance.dispatcher,
        [executions](const automindai::ScheduledTask&,
                     const automindai::RuntimeService::CancellationProbe&) {
            if (executions) {
                executions->fetch_add(1, std::memory_order_relaxed);
            }
            return true;
        },
        pool_config, service_config);
    return instance;
}

void remove_database_files(const std::filesystem::path& path) {
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_enqueue_retries_match_all_submission_fields() {
    const auto path = automindai::test_support::unique_temp_path(
        "automindai_supervisor_enqueue_idempotency.sqlite");
    remove_database_files(path);
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    std::atomic_uint32_t executions{0};

    automindai::RuntimeSupervisor::Config config;
    config.health_check_interval = std::chrono::milliseconds(2);
    config.startup_grace_period = std::chrono::seconds(1);
    config.restart_base_delay = std::chrono::milliseconds(1);
    config.restart_max_delay = std::chrono::milliseconds(5);
    config.max_restart_attempts = 2;

    automindai::RuntimeSupervisor supervisor(
        [&] { return make_instance(path, telemetry, monitor, &executions, {2, 1}); },
        config);
    std::jthread runner([&](const std::stop_token token) {
        (void)supervisor.run(token);
    });

    const auto startup_deadline = std::chrono::steady_clock::now() +
                                  std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < startup_deadline &&
           !supervisor.healthy()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(supervisor.healthy());

    automindai::ScheduledTask original;
    original.id = "idempotency-key";
    original.payload = "same task";
    original.priority = automindai::TaskPriority::Critical;
    original.not_before_unix_ms = 0;
    assert(supervisor.enqueue(original));

    assert(supervisor.enqueue(original));

    auto payload_conflict = original;
    payload_conflict.payload = "different task";
    assert(!supervisor.enqueue(payload_conflict));

    auto priority_conflict = original;
    priority_conflict.priority = automindai::TaskPriority::Normal;
    assert(!supervisor.enqueue(priority_conflict));

    auto schedule_conflict = original;
    schedule_conflict.not_before_unix_ms += 1;
    assert(!supervisor.enqueue(schedule_conflict));

    const auto completion_deadline = std::chrono::steady_clock::now() +
                                     std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < completion_deadline) {
        const auto task = supervisor.find(original.id);
        if (task && task->state == automindai::TaskState::Completed) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    const auto completed = supervisor.find(original.id);
    assert(completed && completed->state == automindai::TaskState::Completed);
    assert(executions.load(std::memory_order_relaxed) == 1);

    supervisor.request_stop();
    runner.join();
    remove_database_files(path);
}

void verify_supervisor_recovers_abandoned_running_task() {
    const auto path = automindai::test_support::unique_temp_path("automindai_supervisor_recovery.sqlite");
    remove_database_files(path);
    {
        automindai::Scheduler abandoned(path);
        assert(abandoned.load());
        assert(abandoned.enqueue(
            {"recover-after-crash", "durable task", automindai::TaskPriority::Critical}));
        const auto running = abandoned.take_next();
        assert(running && running->state == automindai::TaskState::Running);
    }

    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    std::atomic_uint32_t executions{0};
    automindai::RuntimeSupervisor::Config config;
    config.health_check_interval = std::chrono::milliseconds(5);
    config.startup_grace_period = std::chrono::seconds(1);
    config.restart_base_delay = std::chrono::milliseconds(1);
    config.restart_max_delay = std::chrono::milliseconds(5);
    config.max_restart_attempts = 2;

    automindai::RuntimeSupervisor supervisor(
        [&] { return make_instance(path, telemetry, monitor, &executions); },
        config);
    std::atomic_bool run_result{false};
    std::jthread runner([&](const std::stop_token token) {
        run_result.store(supervisor.run(token), std::memory_order_relaxed);
    });

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (std::chrono::steady_clock::now() < deadline) {
        const auto recovered = supervisor.find("recover-after-crash");
        if (recovered && recovered->state == automindai::TaskState::Completed) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    const auto recovered = supervisor.find("recover-after-crash");
    assert(recovered && recovered->state == automindai::TaskState::Completed);
    assert(executions.load(std::memory_order_relaxed) == 1);
    supervisor.request_stop();
    runner.join();
    assert(run_result.load(std::memory_order_relaxed));
    assert(supervisor.status().state == automindai::RuntimeSupervisor::State::Stopped);
    assert(supervisor.status().restart_attempts == 0);
    remove_database_files(path);
}

void verify_supervisor_rebuilds_runtime_on_restart_request() {
    const auto path = automindai::test_support::unique_temp_path("automindai_supervisor_restart.sqlite");
    remove_database_files(path);
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    std::atomic_uint32_t factory_calls{0};

    automindai::RuntimeSupervisor::Config config;
    config.health_check_interval = std::chrono::milliseconds(5);
    config.startup_grace_period = std::chrono::seconds(1);
    config.restart_base_delay = std::chrono::milliseconds(1);
    config.restart_max_delay = std::chrono::milliseconds(5);
    config.max_restart_attempts = 2;

    automindai::RuntimeSupervisor supervisor(
        [&] {
            factory_calls.fetch_add(1, std::memory_order_relaxed);
            return make_instance(path, telemetry, monitor);
        },
        config);
    std::jthread runner([&](const std::stop_token token) {
        (void)supervisor.run(token);
    });

    const auto first_deadline = std::chrono::steady_clock::now() +
                                std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < first_deadline &&
           !supervisor.healthy()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(supervisor.healthy());
    assert(factory_calls.load(std::memory_order_relaxed) == 1);

    supervisor.request_restart();
    const auto restart_deadline = std::chrono::steady_clock::now() +
                                  std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < restart_deadline &&
           (factory_calls.load(std::memory_order_relaxed) < 2 ||
            !supervisor.healthy())) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(factory_calls.load(std::memory_order_relaxed) == 2);
    assert(supervisor.healthy());
    assert(supervisor.status().restart_attempts == 1);

    supervisor.request_stop();
    runner.join();
    assert(supervisor.status().state == automindai::RuntimeSupervisor::State::Stopped);
    remove_database_files(path);
}

void verify_watchdog_detects_a_stalled_task() {
    const auto path = automindai::test_support::unique_temp_path("automindai_supervisor_stall_watchdog.sqlite");
    remove_database_files(path);
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    std::atomic_bool entered{false};
    std::atomic_bool release{false};

    automindai::RuntimeSupervisor::Config config;
    config.health_check_interval = std::chrono::milliseconds(2);
    config.startup_grace_period = std::chrono::seconds(1);
    config.restart_base_delay = std::chrono::milliseconds(1);
    config.restart_max_delay = std::chrono::milliseconds(5);
    config.max_restart_attempts = 2;
    config.task_stall_timeout = std::chrono::milliseconds(25);

    automindai::RuntimeSupervisor supervisor([&] {
        automindai::RuntimeInstance instance;
        instance.scheduler = std::make_unique<automindai::Scheduler>(path);
        instance.dispatcher = std::make_unique<automindai::ResourceAwareScheduler>(
            *instance.scheduler, telemetry, monitor);
        automindai::RuntimeService::Config service_config;
        service_config.idle_poll_interval = std::chrono::milliseconds(2);
        automindai::RuntimeWorkerPool::Config pool_config{1, 0};
        instance.worker_pool = std::make_unique<automindai::RuntimeWorkerPool>(
            *instance.scheduler, *instance.dispatcher,
            automindai::RuntimeService::CooperativeTaskExecutor{
                [&entered, &release](
                    const automindai::ScheduledTask&,
                    const automindai::RuntimeService::CancellationProbe& cancelled,
                    const automindai::RuntimeService::PauseCheckpoint&) {
                    entered.store(true, std::memory_order_release);
                    while (!release.load(std::memory_order_acquire) &&
                           !(cancelled && cancelled())) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    }
                    return true;
                }},
            pool_config, service_config);
        return instance;
    }, config);

    std::jthread runner([&](const std::stop_token token) {
        (void)supervisor.run(token);
    });
    const auto startup_deadline = std::chrono::steady_clock::now() +
                                  std::chrono::seconds(2);
    while (!supervisor.healthy() &&
           std::chrono::steady_clock::now() < startup_deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(supervisor.healthy());
    assert(supervisor.watchdog_healthy());
    assert(supervisor.enqueue(
        {"stalled-task", "test", automindai::TaskPriority::Critical}));

    const auto entered_deadline = std::chrono::steady_clock::now() +
                                  std::chrono::seconds(2);
    while (!entered.load(std::memory_order_acquire) &&
           std::chrono::steady_clock::now() < entered_deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(entered.load(std::memory_order_acquire));
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    assert(supervisor.healthy());
    assert(!supervisor.watchdog_healthy());

    release.store(true, std::memory_order_release);
    const auto completion_deadline = std::chrono::steady_clock::now() +
                                     std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < completion_deadline) {
        const auto task = supervisor.find("stalled-task");
        if (task && task->state == automindai::TaskState::Completed) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    const auto completed = supervisor.find("stalled-task");
    assert(completed && completed->state == automindai::TaskState::Completed);

    // Scheduler finalization becomes visible just before RuntimeService clears
    // its active-task watchdog counters. Wait for that final bookkeeping rather
    // than racing the two independently observable states.
    const auto watchdog_recovery_deadline = std::chrono::steady_clock::now() +
                                            std::chrono::seconds(2);
    while (!supervisor.watchdog_healthy() &&
           std::chrono::steady_clock::now() < watchdog_recovery_deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(supervisor.watchdog_healthy());

    supervisor.request_stop();
    runner.join();
    remove_database_files(path);
}

void verify_subsystem_recovery_runs_after_scheduler_load_and_before_workers() {
    const auto path = automindai::test_support::unique_temp_path("automindai_supervisor_subsystem_recovery.sqlite");
    remove_database_files(path);
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    std::atomic_bool recovery_called{false};
    std::atomic_uint32_t executions{0};
    automindai::RuntimeSupervisor::Config config;
    config.health_check_interval = std::chrono::milliseconds(3);
    config.startup_grace_period = std::chrono::milliseconds(500);
    config.restart_base_delay = std::chrono::milliseconds(1);
    config.restart_max_delay = std::chrono::milliseconds(3);
    config.max_restart_attempts = 0;

    automindai::RuntimeSupervisor supervisor([&] {
        auto instance = make_instance(path, telemetry, monitor, &executions);
        auto* scheduler = instance.scheduler.get();
        instance.restore_after_scheduler_load = [scheduler, &recovery_called](std::string&) {
            // Enqueue is possible only after Scheduler::load; workers must not
            // consume this task until this recovery callback has returned.
            automindai::ScheduledTask task;
            task.id = "recovered-by-hook";
            task.payload = "recovered";
            task.priority = automindai::TaskPriority::Critical;
            const bool queued = scheduler->enqueue(std::move(task));
            recovery_called.store(queued, std::memory_order_release);
            return queued;
        };
        return instance;
    }, config);

    std::jthread runner([&](const std::stop_token token) { (void)supervisor.run(token); });
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < deadline) {
        const auto task = supervisor.find("recovered-by-hook");
        if (task && task->state == automindai::TaskState::Completed) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    const auto completed = supervisor.find("recovered-by-hook");
    assert(recovery_called.load(std::memory_order_acquire));
    assert(completed && completed->state == automindai::TaskState::Completed);
    assert(executions.load(std::memory_order_relaxed) == 1);
    supervisor.request_stop();
    runner.join();
    remove_database_files(path);
}

void verify_failed_subsystem_recovery_prevents_worker_start() {
    const auto path = automindai::test_support::unique_temp_path("automindai_supervisor_subsystem_recovery_failure.sqlite");
    remove_database_files(path);
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    std::atomic_uint32_t executions{0};
    automindai::RuntimeSupervisor::Config config;
    config.health_check_interval = std::chrono::milliseconds(2);
    config.startup_grace_period = std::chrono::milliseconds(100);
    config.restart_base_delay = std::chrono::milliseconds(1);
    config.restart_max_delay = std::chrono::milliseconds(1);
    config.max_restart_attempts = 0;

    automindai::RuntimeSupervisor supervisor([&] {
        auto instance = make_instance(path, telemetry, monitor, &executions);
        instance.restore_after_scheduler_load = [](std::string& error) {
            error = "injected journal conflict";
            return false;
        };
        return instance;
    }, config);
    assert(!supervisor.run());
    assert(executions.load(std::memory_order_relaxed) == 0);
    const auto status = supervisor.status();
    assert(status.state == automindai::RuntimeSupervisor::State::Degraded);
    assert(status.last_error.find("injected journal conflict") != std::string::npos);
    remove_database_files(path);
}

void verify_supervisor_restart_budget_is_bounded() {
    std::atomic_uint32_t factory_calls{0};
    automindai::RuntimeSupervisor::Config config;
    config.health_check_interval = std::chrono::milliseconds(2);
    config.startup_grace_period = std::chrono::milliseconds(10);
    config.restart_base_delay = std::chrono::milliseconds(1);
    config.restart_max_delay = std::chrono::milliseconds(2);
    config.max_restart_attempts = 2;

    automindai::RuntimeSupervisor supervisor(
        [&]() -> automindai::RuntimeInstance {
            factory_calls.fetch_add(1, std::memory_order_relaxed);
            throw std::runtime_error("injected factory failure");
        },
        config);

    assert(!supervisor.run());
    const auto status = supervisor.status();
    assert(status.state == automindai::RuntimeSupervisor::State::Degraded);
    assert(status.restart_attempts == 2);
    assert(!status.last_error.empty());
    assert(factory_calls.load(std::memory_order_relaxed) == 3);
}

} // namespace

int main() {
    verify_enqueue_retries_match_all_submission_fields();
    verify_supervisor_recovers_abandoned_running_task();
    verify_supervisor_rebuilds_runtime_on_restart_request();
    verify_subsystem_recovery_runs_after_scheduler_load_and_before_workers();
    verify_failed_subsystem_recovery_prevents_worker_start();
    verify_watchdog_detects_a_stalled_task();
    verify_supervisor_restart_budget_is_bounded();
    return 0;
}
