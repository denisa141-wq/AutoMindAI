#include "automindai/runtime_service.hpp"
#include "automindai/resource_monitor.hpp"

#include "test_temp_directory.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <atomic>
#include <cstdint>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <thread>
#include <vector>
#include <sqlite3.h>

namespace {

class FixedTelemetryProvider final : public automindai::ResourceTelemetryProvider {
public:
    std::optional<automindai::ResourceTelemetry> sample(
        const bool interactive_workload_active) override {
        return automindai::ResourceTelemetry{
            10.0, 30.0, 70.0, std::nullopt, interactive_workload_active};
    }
};

} // namespace

void verify_successful_handler_is_not_retried_when_completion_write_fails() {
    const auto path = automindai::test_support::unique_temp_path("automindai_runtime_completion_persistence_failure.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");

    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    assert(scheduler.enqueue(
        {"completion-write-failure", "idempotent handler test",
         automindai::TaskPriority::Critical}));

    sqlite3* database = nullptr;
    assert(sqlite3_open(path.string().c_str(), &database) == SQLITE_OK);
    char* error_message = nullptr;
    const char* trigger =
        "CREATE TRIGGER reject_completed_state "
        "BEFORE INSERT ON scheduled_tasks "
        "WHEN NEW.id='completion-write-failure' AND NEW.state=3 "
        "BEGIN SELECT RAISE(ABORT, 'forced completion persistence failure'); END;";
    assert(sqlite3_exec(database, trigger, nullptr, nullptr, &error_message) == SQLITE_OK);
    sqlite3_free(error_message);
    assert(sqlite3_close(database) == SQLITE_OK);

    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);
    std::uint32_t executions = 0;
    automindai::RuntimeService::Config config;
    config.max_attempts = 3;
    config.retry_base_delay = std::chrono::milliseconds(1);
    automindai::RuntimeService service(
        scheduler, dispatcher,
        [&executions](const automindai::ScheduledTask&,
                      const automindai::RuntimeService::CancellationProbe&) {
            ++executions;
            return true;
        },
        config);

    assert(service.run_once());
    const auto task = scheduler.find("completion-write-failure");
    assert(executions == 1);
    assert(task && task->state == automindai::TaskState::Running);
    assert(service.stats().completed == 0);
    assert(service.stats().retried == 0);
    assert(service.stats().persistence_failures == 1);

    automindai::Scheduler recovered(path);
    assert(recovered.load());
    const auto recovered_task = recovered.find("completion-write-failure");
    assert(recovered_task && recovered_task->state == automindai::TaskState::Pending);

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_stop_token_reaches_handler_when_cancel_persistence_fails() {
    const auto path = automindai::test_support::unique_temp_path("automindai_runtime_stop_cancel_persistence_failure.sqlite");
    std::filesystem::remove_all(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");

    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    assert(scheduler.enqueue(
        {"stop-cancel-persistence-failure", "cooperative cancellation",
         automindai::TaskPriority::Critical}));

    sqlite3* database = nullptr;
    assert(sqlite3_open(path.string().c_str(), &database) == SQLITE_OK);
    const char* trigger =
        "CREATE TRIGGER reject_cancel_requested "
        "BEFORE INSERT ON scheduled_tasks "
        "WHEN NEW.id='stop-cancel-persistence-failure' AND NEW.state=6 "
        "BEGIN SELECT RAISE(ABORT, 'forced cancellation persistence failure'); END;";
    assert(sqlite3_exec(database, trigger, nullptr, nullptr, nullptr) == SQLITE_OK);
    assert(sqlite3_close(database) == SQLITE_OK);

    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);
    std::stop_source stop;
    std::atomic_bool cancellation_observed{false};
    automindai::RuntimeService::Config config;
    config.max_attempts = 3;
    config.retry_base_delay = std::chrono::milliseconds(1);
    automindai::RuntimeService service(
        scheduler, dispatcher,
        [&stop, &cancellation_observed](
            const automindai::ScheduledTask&,
            const automindai::RuntimeService::CancellationProbe& cancelled) {
            stop.request_stop();
            cancellation_observed.store(cancelled(), std::memory_order_release);
            return !cancellation_observed.load(std::memory_order_acquire);
        },
        config);

    assert(service.run_once(false, stop.get_token()));
    assert(cancellation_observed.load(std::memory_order_acquire));
    const auto task = scheduler.find("stop-cancel-persistence-failure");
    assert(task && task->state == automindai::TaskState::Pending);
    assert(service.stats().retried == 1);
    assert(service.stats().persistence_failures == 0);

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_cooperative_background_pause_checkpoint() {
    const auto path = automindai::test_support::unique_temp_path("automindai_runtime_pause_checkpoint.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);
    assert(scheduler.enqueue(
        {"cooperative-background", "opaque task data", automindai::TaskPriority::Normal}));

    std::atomic<bool> interactive{false};
    std::atomic<bool> entered{false};
    std::atomic<bool> checkpoint_ready{false};
    std::atomic<bool> resumed{false};
    automindai::RuntimeService::Config pause_config;
    pause_config.interactive_workload_probe = [&interactive] {
        return interactive.load(std::memory_order_acquire);
    };
    automindai::RuntimeService service(
        scheduler, dispatcher,
        automindai::RuntimeService::CooperativeTaskExecutor{
            [&entered, &checkpoint_ready, &resumed](
                const automindai::ScheduledTask&,
                const automindai::RuntimeService::CancellationProbe& cancelled,
                const automindai::RuntimeService::PauseCheckpoint& checkpoint) {
                entered.store(true, std::memory_order_release);
                while (!checkpoint_ready.load(std::memory_order_acquire)) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                if (cancelled() || !checkpoint()) {
                    return false;
                }
                resumed.store(true, std::memory_order_release);
                return true;
            }},
        pause_config);
    std::thread worker([&service] { assert(service.run_once()); });
    for (int attempt = 0; attempt < 200 &&
         !entered.load(std::memory_order_acquire); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(entered.load(std::memory_order_acquire));
    interactive.store(true, std::memory_order_release);
    checkpoint_ready.store(true, std::memory_order_release);
    for (int attempt = 0; attempt < 200 && !scheduler.background_paused(); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(scheduler.background_paused());
    assert(!resumed.load(std::memory_order_acquire));
    interactive.store(false, std::memory_order_release);
    worker.join();
    assert(resumed.load(std::memory_order_acquire));
    const auto completed = scheduler.find("cooperative-background");
    assert(completed && completed->state == automindai::TaskState::Completed);

    assert(scheduler.enqueue(
        {"cooperative-cancel", "opaque task data", automindai::TaskPriority::Normal}));
    std::atomic<bool> cancel_interactive{false};
    std::atomic<bool> cancel_entered{false};
    std::atomic<bool> cancel_checkpoint_ready{false};
    std::stop_source stop;
    automindai::RuntimeService::Config cancel_config;
    cancel_config.interactive_workload_probe = [&cancel_interactive] {
        return cancel_interactive.load(std::memory_order_acquire);
    };
    automindai::RuntimeService cancel_service(
        scheduler, dispatcher,
        automindai::RuntimeService::CooperativeTaskExecutor{
            [&cancel_entered, &cancel_checkpoint_ready](
                const automindai::ScheduledTask&,
                const automindai::RuntimeService::CancellationProbe& cancelled,
                const automindai::RuntimeService::PauseCheckpoint& checkpoint) {
                cancel_entered.store(true, std::memory_order_release);
                while (!cancel_checkpoint_ready.load(std::memory_order_acquire)) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                return !cancelled() && checkpoint();
            }},
        cancel_config);
    std::thread cancel_worker([&cancel_service, token = stop.get_token()] {
        assert(cancel_service.run_once(false, token));
    });
    for (int attempt = 0; attempt < 200 &&
         !cancel_entered.load(std::memory_order_acquire); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(cancel_entered.load(std::memory_order_acquire));
    cancel_interactive.store(true, std::memory_order_release);
    cancel_checkpoint_ready.store(true, std::memory_order_release);
    for (int attempt = 0; attempt < 200 && !scheduler.background_paused(); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(scheduler.background_paused());
    stop.request_stop();
    cancel_worker.join();
    const auto cancelled = scheduler.find("cooperative-cancel");
    assert(cancelled && cancelled->state == automindai::TaskState::Cancelled);
    assert(cancel_service.stats().cancelled == 1);

    scheduler.set_background_paused(false);
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_runtime_loop_uses_interactive_workload_probe() {
    const auto path = automindai::test_support::unique_temp_path("automindai_runtime_interactive_probe.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    assert(scheduler.enqueue(
        {"background-task", "must wait during interaction",
         automindai::TaskPriority::Normal}));

    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);
    std::atomic_bool probe_called{false};
    std::atomic_bool executor_ran{false};
    automindai::RuntimeService::Config config;
    config.idle_poll_interval = std::chrono::milliseconds(5);
    config.interactive_workload_probe = [&probe_called] {
        probe_called.store(true, std::memory_order_relaxed);
        return true;
    };
    automindai::RuntimeService service(
        scheduler, dispatcher,
        [&executor_ran](const automindai::ScheduledTask&,
                        const automindai::RuntimeService::CancellationProbe&) {
            executor_ran.store(true, std::memory_order_relaxed);
            return true;
        },
        config);

    std::stop_source stop;
    std::thread worker([&service, token = stop.get_token()] { service.run(token); });
    for (int attempt = 0; attempt < 50 &&
         !probe_called.load(std::memory_order_relaxed); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    stop.request_stop();
    worker.join();

    assert(probe_called.load(std::memory_order_relaxed));
    assert(!executor_ran.load(std::memory_order_relaxed));
    const auto pending = scheduler.find("background-task");
    assert(pending && pending->state == automindai::TaskState::Pending);
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_live_interactive_probe_pauses_running_cooperative_handler() {
    const auto path = automindai::test_support::unique_temp_path("automindai_runtime_live_interactive_pause.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);
    assert(scheduler.enqueue(
        {"live-interactive-pause", "pause at cooperative checkpoint",
         automindai::TaskPriority::Normal}));

    std::atomic_bool interactive{false};
    std::atomic_bool entered{false};
    std::atomic_bool checkpoint_ready{false};
    std::atomic_bool resumed{false};
    automindai::RuntimeService::Config config;
    config.interactive_workload_probe = [&interactive] {
        return interactive.load(std::memory_order_relaxed);
    };
    automindai::RuntimeService service(
        scheduler, dispatcher,
        automindai::RuntimeService::CooperativeTaskExecutor{
            [&entered, &checkpoint_ready, &resumed](
                const automindai::ScheduledTask&,
                const automindai::RuntimeService::CancellationProbe& cancelled,
                const automindai::RuntimeService::PauseCheckpoint& checkpoint) {
                entered.store(true, std::memory_order_release);
                while (!checkpoint_ready.load(std::memory_order_acquire)) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                if (cancelled() || !checkpoint()) {
                    return false;
                }
                resumed.store(true, std::memory_order_release);
                return true;
            }},
        config);
    std::thread worker([&service] { assert(service.run_once()); });
    for (int attempt = 0; attempt < 200 &&
         !entered.load(std::memory_order_acquire); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(entered.load(std::memory_order_acquire));
    interactive.store(true, std::memory_order_relaxed);
    checkpoint_ready.store(true, std::memory_order_release);

    for (int attempt = 0; attempt < 200 && !scheduler.background_paused(); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(scheduler.background_paused());
    assert(!resumed.load(std::memory_order_acquire));
    interactive.store(false, std::memory_order_relaxed);
    worker.join();
    assert(resumed.load(std::memory_order_acquire));
    const auto completed = scheduler.find("live-interactive-pause");
    assert(completed && completed->state == automindai::TaskState::Completed);

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_interactive_probe_exception_fails_closed() {
    const auto path = automindai::test_support::unique_temp_path("automindai_runtime_interactive_probe_exception.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    assert(scheduler.enqueue(
        {"background-task", "must remain pending on probe failure",
         automindai::TaskPriority::Normal}));

    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);
    std::atomic_bool probe_called{false};
    std::atomic_bool executor_ran{false};
    automindai::RuntimeService::Config config;
    config.idle_poll_interval = std::chrono::milliseconds(5);
    config.interactive_workload_probe = [&probe_called]() -> bool {
        probe_called.store(true, std::memory_order_relaxed);
        throw std::runtime_error("interactive state unavailable");
    };
    automindai::RuntimeService service(
        scheduler, dispatcher,
        [&executor_ran](const automindai::ScheduledTask&,
                        const automindai::RuntimeService::CancellationProbe&) {
            executor_ran.store(true, std::memory_order_relaxed);
            return true;
        },
        config);

    std::stop_source stop;
    std::thread worker([&service, token = stop.get_token()] { service.run(token); });
    for (int attempt = 0; attempt < 200 &&
         !scheduler.background_paused(); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    stop.request_stop();
    worker.join();

    assert(probe_called.load(std::memory_order_relaxed));
    assert(scheduler.background_paused());
    assert(!executor_ran.load(std::memory_order_relaxed));
    const auto pending = scheduler.find("background-task");
    assert(pending && pending->state == automindai::TaskState::Pending);
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_foreground_task_runs_while_background_worker_is_paused() {
    const auto path = automindai::test_support::unique_temp_path("automindai_runtime_foreground_while_paused.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);
    assert(scheduler.enqueue(
        {"background-paused", "cooperative background work",
         automindai::TaskPriority::Normal}));

    std::atomic_bool interactive{false};
    std::atomic_bool background_entered{false};
    std::atomic_bool checkpoint_ready{false};
    std::atomic_bool foreground_ran{false};
    automindai::RuntimeService::Config config;
    config.interactive_workload_probe = [&interactive] {
        return interactive.load(std::memory_order_relaxed);
    };
    automindai::RuntimeService service(
        scheduler, dispatcher,
        automindai::RuntimeService::CooperativeTaskExecutor{
            [&background_entered, &checkpoint_ready, &foreground_ran](
                const automindai::ScheduledTask& task,
                const automindai::RuntimeService::CancellationProbe& cancelled,
                const automindai::RuntimeService::PauseCheckpoint& checkpoint) {
                if (task.id == "foreground-critical") {
                    foreground_ran.store(true, std::memory_order_release);
                    return true;
                }
                background_entered.store(true, std::memory_order_release);
                while (!checkpoint_ready.load(std::memory_order_acquire)) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                return !cancelled() && checkpoint();
            }},
        config);

    std::stop_source background_stop;
    std::thread background_worker([&service, token = background_stop.get_token()] {
        assert(service.run_once(false, token));
    });
    for (int attempt = 0; attempt < 200 &&
         !background_entered.load(std::memory_order_acquire); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(background_entered.load(std::memory_order_acquire));
    interactive.store(true, std::memory_order_relaxed);
    checkpoint_ready.store(true, std::memory_order_release);
    for (int attempt = 0; attempt < 200 && !scheduler.background_paused(); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(scheduler.background_paused());

    assert(scheduler.enqueue(
        {"foreground-critical", "interactive work",
         automindai::TaskPriority::Critical}));
    std::thread foreground_worker([&service] { assert(service.run_once(true)); });
    foreground_worker.join();
    assert(foreground_ran.load(std::memory_order_acquire));
    assert(scheduler.background_paused());

    background_stop.request_stop();
    background_worker.join();
    const auto cancelled = scheduler.find("background-paused");
    const auto completed = scheduler.find("foreground-critical");
    assert(cancelled && cancelled->state == automindai::TaskState::Cancelled);
    assert(completed && completed->state == automindai::TaskState::Completed);

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_run_once_applies_live_interaction_probe_before_dispatch() {
    const auto path = automindai::test_support::unique_temp_path("automindai_runtime_run_once_interaction_probe.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    assert(scheduler.enqueue(
        {"run-once-background", "must remain pending during interaction",
         automindai::TaskPriority::Normal}));

    class ProbeTelemetry final : public automindai::ResourceTelemetryProvider {
    public:
        std::atomic<bool> fail{true};
        std::atomic<bool> interactive{true};
        std::optional<automindai::ResourceTelemetry> sample(bool) override {
            if (fail.load(std::memory_order_acquire)) {
                throw std::runtime_error("telemetry unavailable");
            }
            return automindai::ResourceTelemetry{
                10.0, 30.0, 70.0, std::nullopt,
                interactive.load(std::memory_order_acquire)};
        }
    } telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);
    std::atomic<std::uint32_t> executions{0};
    automindai::RuntimeService::Config config;
    config.interactive_workload_probe = [] { return false; };
    automindai::RuntimeService service(
        scheduler, dispatcher,
        [&executions](const automindai::ScheduledTask&,
                      const automindai::RuntimeService::CancellationProbe&) {
            executions.fetch_add(1, std::memory_order_relaxed);
            return true;
        },
        config);

    // Probe says idle, but telemetry is unavailable: dispatcher must fail closed.
    assert(!service.run_once());
    auto pending = scheduler.find("run-once-background");
    assert(pending && pending->state == automindai::TaskState::Pending);
    assert(executions.load(std::memory_order_relaxed) == 0);

    telemetry.fail.store(false, std::memory_order_release);
    telemetry.interactive.store(false, std::memory_order_release);
    // run_once must consult the live probe before dispatch, not only in run().
    // Config is copied into the service, so use a separate service with the active probe.
    automindai::RuntimeService::Config active_config;
    active_config.interactive_workload_probe = [] { return true; };
    automindai::RuntimeService active_service(
        scheduler, dispatcher,
        [&executions](const automindai::ScheduledTask&,
                      const automindai::RuntimeService::CancellationProbe&) {
            executions.fetch_add(1, std::memory_order_relaxed);
            return true;
        },
        active_config);
    assert(!active_service.run_once());
    pending = scheduler.find("run-once-background");
    assert(pending && pending->state == automindai::TaskState::Pending);
    assert(executions.load(std::memory_order_relaxed) == 0);

    telemetry.interactive.store(false, std::memory_order_release);
    automindai::RuntimeService::Config idle_config;
    idle_config.interactive_workload_probe = [] { return false; };
    automindai::RuntimeService idle_service(
        scheduler, dispatcher,
        [&executions](const automindai::ScheduledTask&,
                      const automindai::RuntimeService::CancellationProbe&) {
            executions.fetch_add(1, std::memory_order_relaxed);
            return true;
        },
        idle_config);
    assert(idle_service.run_once());
    const auto completed = scheduler.find("run-once-background");
    assert(completed && completed->state == automindai::TaskState::Completed);
    assert(executions.load(std::memory_order_relaxed) == 1);

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_interactive_only_worker_never_takes_background_tasks() {
    const auto path = automindai::test_support::unique_temp_path("automindai_interactive_only_worker.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");

    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);

    assert(scheduler.enqueue(
        {"background-low", "opaque", automindai::TaskPriority::Low}));
    assert(scheduler.enqueue(
        {"background-normal", "opaque", automindai::TaskPriority::Normal}));
    assert(scheduler.enqueue(
        {"interactive-high", "opaque", automindai::TaskPriority::High}));
    assert(scheduler.enqueue(
        {"interactive-critical", "opaque", automindai::TaskPriority::Critical}));

    std::vector<std::string> executed;
    automindai::RuntimeService::Config config;
    config.interactive_only_worker = true;
    automindai::RuntimeService service(
        scheduler, dispatcher,
        [&executed](const automindai::ScheduledTask& task,
                    const automindai::RuntimeService::CancellationProbe&) {
            executed.push_back(task.id);
            return true;
        },
        config);

    assert(service.run_once());
    assert(service.run_once());
    assert(!service.run_once());
    assert((executed == std::vector<std::string>{
        "interactive-critical", "interactive-high"}));

    const auto low = scheduler.find("background-low");
    const auto normal = scheduler.find("background-normal");
    assert(low && low->state == automindai::TaskState::Pending);
    assert(normal && normal->state == automindai::TaskState::Pending);

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

int main() {
    verify_stop_token_reaches_handler_when_cancel_persistence_fails();
    verify_interactive_only_worker_never_takes_background_tasks();
    verify_run_once_applies_live_interaction_probe_before_dispatch();
    verify_interactive_probe_exception_fails_closed();
    verify_live_interactive_probe_pauses_running_cooperative_handler();
    verify_cooperative_background_pause_checkpoint();
    verify_runtime_loop_uses_interactive_workload_probe();
    verify_successful_handler_is_not_retried_when_completion_write_fails();
    const auto path = automindai::test_support::unique_temp_path("automindai_runtime_service_tests.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");

    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);

    assert(scheduler.enqueue(
        {"completed-task", "opaque task data", automindai::TaskPriority::Critical}));
    automindai::RuntimeService service(
        scheduler, dispatcher,
        [](const automindai::ScheduledTask& task,
           const automindai::RuntimeService::CancellationProbe& cancelled) {
            assert(task.id == "completed-task");
            assert(!cancelled());
            return true;
        });

    assert(service.run_once());
    auto completed = scheduler.find("completed-task");
    assert(completed && completed->state == automindai::TaskState::Completed);

    assert(scheduler.enqueue(
        {"cancelled-task", "opaque task data", automindai::TaskPriority::Critical}));
    automindai::RuntimeService cancellation_service(
        scheduler, dispatcher,
        [&scheduler](const automindai::ScheduledTask& task,
                     const automindai::RuntimeService::CancellationProbe& cancelled) {
            assert(scheduler.cancel(task.id));
            assert(cancelled());
            return true;
        });

    assert(cancellation_service.run_once());
    auto cancelled = scheduler.find("cancelled-task");
    assert(cancelled && cancelled->state == automindai::TaskState::Cancelled);
    assert(cancellation_service.stats().cancelled == 1);

    assert(scheduler.enqueue(
        {"failed-task", "opaque task data", automindai::TaskPriority::Critical}));
    automindai::RuntimeService::Config no_retry_config;
    no_retry_config.max_attempts = 1;
    automindai::RuntimeService failure_service(
        scheduler, dispatcher,
        [](const automindai::ScheduledTask&,
           const automindai::RuntimeService::CancellationProbe&) {
            return false;
        },
        no_retry_config);

    assert(failure_service.run_once());
    auto failed = scheduler.find("failed-task");
    assert(failed && failed->state == automindai::TaskState::Quarantined);
    assert(failure_service.stats().failed == 0);
    assert(failure_service.stats().quarantined == 1);

    assert(scheduler.enqueue(
        {"failed-task-no-quarantine", "explicitly retain legacy failure state",
         automindai::TaskPriority::Critical}));
    auto legacy_failure_config = no_retry_config;
    legacy_failure_config.quarantine_on_exhaustion = false;
    automindai::RuntimeService legacy_failure_service(
        scheduler, dispatcher,
        [](const automindai::ScheduledTask&,
           const automindai::RuntimeService::CancellationProbe&) {
            return false;
        },
        legacy_failure_config);
    assert(legacy_failure_service.run_once());
    const auto legacy_failed = scheduler.find("failed-task-no-quarantine");
    assert(legacy_failed && legacy_failed->state == automindai::TaskState::Failed);
    assert(legacy_failure_service.stats().failed == 1);

    assert(scheduler.enqueue(
        {"retry-task", "opaque task data", automindai::TaskPriority::Low}));
    std::uint32_t execution_attempts = 0;
    bool interactive_ran_before_retry = false;
    automindai::RuntimeService::Config retry_config;
    retry_config.max_attempts = 2;
    retry_config.retry_base_delay = std::chrono::seconds(2);
    const auto wait_for_retry_deadline = [&scheduler](const std::string& task_id) {
        const auto pending = scheduler.find(task_id);
        assert(pending && pending->state == automindai::TaskState::Pending);
        const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto remaining = pending->not_before_unix_ms - now;
        if (remaining > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(remaining + 5));
        }
    };
    automindai::RuntimeService retry_service(
        scheduler, dispatcher,
        [&execution_attempts, &interactive_ran_before_retry](
            const automindai::ScheduledTask& task,
            const automindai::RuntimeService::CancellationProbe&) {
            if (task.id == "interactive-after-retry") {
                interactive_ran_before_retry = true;
                return true;
            }
            ++execution_attempts;
            return execution_attempts == 2;
        },
        retry_config);
    assert(retry_service.run_once());
    const auto pending_retry = scheduler.find("retry-task");
    assert(pending_retry && pending_retry->state == automindai::TaskState::Pending);
    assert(retry_service.stats().retried == 1);
    assert(scheduler.enqueue(
        {"interactive-after-retry", "urgent work bypasses retry delay",
         automindai::TaskPriority::Critical}));
    assert(retry_service.run_once());
    assert(interactive_ran_before_retry);
    wait_for_retry_deadline("retry-task");
    assert(retry_service.run_once());
    const auto successful_retry = scheduler.find("retry-task");
    assert(successful_retry && successful_retry->state == automindai::TaskState::Completed);
    assert(retry_service.stats().started == 3);
    assert(retry_service.stats().completed == 2);

    assert(scheduler.enqueue(
        {"retry-exhausted", "opaque task data", automindai::TaskPriority::Critical}));
    automindai::RuntimeService exhausted_service(
        scheduler, dispatcher,
        [](const automindai::ScheduledTask&,
           const automindai::RuntimeService::CancellationProbe&) {
            return false;
        },
        retry_config);
    assert(exhausted_service.run_once());
    assert(exhausted_service.stats().retried == 1);
    wait_for_retry_deadline("retry-exhausted");
    assert(exhausted_service.run_once());
    const auto exhausted = scheduler.find("retry-exhausted");
    assert(exhausted && exhausted->state == automindai::TaskState::Quarantined);
    assert(exhausted->attempts == retry_config.max_attempts);
    assert(exhausted_service.stats().failed == 0);
    assert(exhausted_service.stats().quarantined == 1);

    // Quarantine is durable: it survives restart and cannot re-enter dispatch.
    {
        automindai::Scheduler recovered(path);
        assert(recovered.load());
        const auto quarantined = recovered.find("retry-exhausted");
        assert(quarantined && quarantined->state == automindai::TaskState::Quarantined);
        assert(quarantined->attempts == retry_config.max_attempts);
        assert(!recovered.cancel("retry-exhausted"));
        assert(!recovered.take_next());
    }

    const auto audit_path = automindai::test_support::unique_temp_path("automindai_runtime_audit_tests.sqlite");
    std::filesystem::remove(audit_path);
    std::filesystem::remove(audit_path.string() + "-wal");
    std::filesystem::remove(audit_path.string() + "-shm");
    automindai::AuditLog audit_log(audit_path);
    assert(scheduler.enqueue(
        {"audited-task", "opaque task data", automindai::TaskPriority::Critical}));
    automindai::RuntimeService::Config audited_config;
    audited_config.audit_log = &audit_log;
    automindai::RuntimeService audited_service(
        scheduler, dispatcher,
        [](const automindai::ScheduledTask&,
           const automindai::RuntimeService::CancellationProbe&) {
            return true;
        },
        audited_config);
    assert(audited_service.run_once());
    assert(audited_service.stats().audit_failures == 0);

    assert(scheduler.enqueue(
        {"quarantined-audited-task", "requires operator inspection",
         automindai::TaskPriority::Critical}));
    auto quarantine_config = audited_config;
    quarantine_config.max_attempts = 1;
    quarantine_config.retry_base_delay = std::chrono::milliseconds(1);
    automindai::RuntimeService quarantine_service(
        scheduler, dispatcher,
        [](const automindai::ScheduledTask&,
           const automindai::RuntimeService::CancellationProbe&) {
            return false;
        },
        quarantine_config);
    assert(quarantine_service.run_once());
    const auto quarantined_audit_task = scheduler.find("quarantined-audited-task");
    assert(quarantined_audit_task &&
           quarantined_audit_task->state == automindai::TaskState::Quarantined);
    assert(quarantine_service.stats().quarantined == 1);
    assert(quarantine_service.stats().audit_failures == 0);

    sqlite3* audit_database = nullptr;
    assert(sqlite3_open(audit_path.string().c_str(), &audit_database) == SQLITE_OK);
    sqlite3_stmt* audit_statement = nullptr;
    assert(sqlite3_prepare_v2(audit_database,
        "SELECT COUNT(*) FROM audit_events WHERE task_id='audited-task';",
        -1, &audit_statement, nullptr) == SQLITE_OK);
    assert(sqlite3_step(audit_statement) == SQLITE_ROW);
    assert(sqlite3_column_int(audit_statement, 0) == 2);
    sqlite3_finalize(audit_statement);
    assert(sqlite3_prepare_v2(audit_database,
        "SELECT action FROM audit_events WHERE task_id='quarantined-audited-task' ORDER BY id;",
        -1, &audit_statement, nullptr) == SQLITE_OK);
    assert(sqlite3_step(audit_statement) == SQLITE_ROW);
    const auto* started_action = reinterpret_cast<const char*>(sqlite3_column_text(audit_statement, 0));
    assert(started_action && std::string(started_action) == "task.started");
    assert(sqlite3_step(audit_statement) == SQLITE_ROW);
    const auto* quarantined_action = reinterpret_cast<const char*>(sqlite3_column_text(audit_statement, 0));
    assert(quarantined_action && std::string(quarantined_action) == "task.quarantined");
    assert(sqlite3_step(audit_statement) == SQLITE_DONE);
    sqlite3_finalize(audit_statement);
    assert(sqlite3_close(audit_database) == SQLITE_OK);

    const auto blocked_root = automindai::test_support::unique_temp_path("automindai_runtime_audit_blocked");
    std::filesystem::remove_all(blocked_root);
    std::filesystem::create_directories(blocked_root.parent_path());
    {
        std::ofstream blocker(blocked_root);
        assert(blocker);
        blocker << "not a directory";
    }
    automindai::AuditLog unavailable_audit(blocked_root / "audit.sqlite");
    assert(scheduler.enqueue(
        {"audit-required-task", "opaque task data", automindai::TaskPriority::Critical}));
    bool unsafe_execution_started = false;
    automindai::RuntimeService::Config required_audit_config;
    required_audit_config.audit_log = &unavailable_audit;
    automindai::RuntimeService required_audit_service(
        scheduler, dispatcher,
        [&unsafe_execution_started](
            const automindai::ScheduledTask&,
            const automindai::RuntimeService::CancellationProbe&) {
            unsafe_execution_started = true;
            return true;
        },
        required_audit_config);
    assert(required_audit_service.run_once());
    assert(!unsafe_execution_started);
    const auto audit_blocked_task = scheduler.find("audit-required-task");
    assert(audit_blocked_task &&
           audit_blocked_task->state == automindai::TaskState::Failed);
    assert(required_audit_service.stats().audit_failures == 1);

    std::filesystem::remove_all(blocked_root);
    std::filesystem::remove(audit_path);
    std::filesystem::remove(audit_path.string() + "-wal");
    std::filesystem::remove(audit_path.string() + "-shm");

    std::stop_source stopped;
    stopped.request_stop();
    assert(!failure_service.run_once(false, stopped.get_token()));

    const auto stats = service.stats();
    assert(stats.started == 1 && stats.completed == 1);
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    return 0;
}
