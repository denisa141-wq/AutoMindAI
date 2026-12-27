#include "automindai/runtime_worker_pool.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>

namespace {

class FixedTelemetryProvider final : public automindai::ResourceTelemetryProvider {
public:
    std::optional<automindai::ResourceTelemetry> sample(bool interactive) override {
        return automindai::ResourceTelemetry{
            10.0, 30.0, 70.0, std::nullopt, interactive};
    }
};

void verify_reserved_worker_remains_available_during_background_work() {
    const auto path = std::filesystem::temp_directory_path() /
                      "automindai_runtime_worker_pool_tests.sqlite";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");

    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);

    assert(scheduler.enqueue(
        {"long-background", "opaque", automindai::TaskPriority::Normal}));

    std::mutex mutex;
    std::condition_variable changed;
    bool background_entered = false;
    bool release_background = false;
    std::atomic<bool> interactive_completed{false};

    automindai::RuntimeWorkerPool::Config pool_config;
    pool_config.worker_count = 2;
    pool_config.reserved_interactive_workers = 1;
    automindai::RuntimeService::Config service_config;
    service_config.idle_poll_interval = std::chrono::milliseconds(2);

    automindai::RuntimeWorkerPool pool(
        scheduler, dispatcher,
        [&](const automindai::ScheduledTask& task,
            const automindai::RuntimeService::CancellationProbe&) {
            if (task.id == "long-background") {
                std::unique_lock lock(mutex);
                background_entered = true;
                changed.notify_all();
                changed.wait(lock, [&release_background] {
                    return release_background;
                });
                return true;
            }
            if (task.id == "urgent-interactive") {
                interactive_completed.store(true, std::memory_order_release);
                changed.notify_all();
                return true;
            }
            return false;
        },
        pool_config, service_config);

    assert(pool.start());
    assert(!pool.start());
    {
        std::unique_lock lock(mutex);
        assert(changed.wait_for(lock, std::chrono::seconds(3), [&] {
            return background_entered;
        }));
    }
    for (int attempt = 0; attempt < 200 && !pool.healthy(); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(pool.healthy());
    assert(pool.stats().active_workers == 2);

    assert(scheduler.enqueue(
        {"urgent-interactive", "opaque", automindai::TaskPriority::Critical}));
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (!interactive_completed.load(std::memory_order_acquire) &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(interactive_completed.load(std::memory_order_acquire));

    {
        std::lock_guard lock(mutex);
        release_background = true;
    }
    changed.notify_all();
    const auto background_deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (std::chrono::steady_clock::now() < background_deadline) {
        const auto background = scheduler.find("long-background");
        if (background && background->state == automindai::TaskState::Completed) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    const auto background = scheduler.find("long-background");
    const auto interactive = scheduler.find("urgent-interactive");
    assert(background && background->state == automindai::TaskState::Completed);
    assert(interactive && interactive->state == automindai::TaskState::Completed);
    pool.stop();
    assert(!pool.running());
    const auto stats = pool.stats();
    assert(stats.started == 2);
    assert(stats.completed == 2);
    assert(stats.worker_failures == 0);
    assert(stats.active_workers == 0);
    assert(!pool.healthy());

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_worker_pool_rejects_invalid_capacity() {
    const auto path = std::filesystem::temp_directory_path() /
                      "automindai_runtime_worker_pool_invalid.sqlite";
    std::filesystem::remove(path);
    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);
    const automindai::RuntimeService::TaskExecutor executor =
        [](const automindai::ScheduledTask&,
           const automindai::RuntimeService::CancellationProbe&) { return true; };

    bool zero_rejected = false;
    try {
        automindai::RuntimeWorkerPool::Config config;
        config.worker_count = 0;
        automindai::RuntimeWorkerPool pool(scheduler, dispatcher, executor, config);
    } catch (const std::invalid_argument&) {
        zero_rejected = true;
    }
    assert(zero_rejected);

    bool excess_reservation_rejected = false;
    try {
        automindai::RuntimeWorkerPool::Config config;
        config.worker_count = 1;
        config.reserved_interactive_workers = 2;
        automindai::RuntimeWorkerPool pool(scheduler, dispatcher, executor, config);
    } catch (const std::invalid_argument&) {
        excess_reservation_rejected = true;
    }
    assert(excess_reservation_rejected);

    std::filesystem::remove(path);
}

void verify_cooperative_executor_constructor_and_checkpoint() {
    const auto path = std::filesystem::temp_directory_path() /
                      "automindai_runtime_worker_pool_cooperative.sqlite";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");

    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    assert(scheduler.enqueue(
        {"interactive-cooperative", "opaque", automindai::TaskPriority::Critical}));
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);

    automindai::RuntimeWorkerPool::Config pool_config{1, 1};
    automindai::RuntimeService::Config service_config;
    service_config.idle_poll_interval = std::chrono::milliseconds(2);
    automindai::RuntimeWorkerPool pool(
        scheduler, dispatcher,
        automindai::RuntimeService::CooperativeTaskExecutor{
            [](const automindai::ScheduledTask&,
               const automindai::RuntimeService::CancellationProbe& cancelled,
               const automindai::RuntimeService::PauseCheckpoint& checkpoint) {
                return !cancelled() && checkpoint();
            }},
        pool_config, service_config);

    assert(pool.start());
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (std::chrono::steady_clock::now() < deadline) {
        const auto task = scheduler.find("interactive-cooperative");
        if (task && task->state == automindai::TaskState::Completed) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    pool.stop();
    const auto completed = scheduler.find("interactive-cooperative");
    assert(completed && completed->state == automindai::TaskState::Completed);
    assert(pool.stats().started == 1);
    assert(pool.stats().completed == 1);

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_reserved_interactive_worker_skips_background_only_tasks() {
    const auto path = std::filesystem::temp_directory_path() /
                      "automindai_runtime_worker_pool_interactive_only.sqlite";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    assert(scheduler.enqueue(
        {"background-only", "reserved worker must not take this",
         automindai::TaskPriority::Normal}));

    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);
    std::atomic_bool executed{false};
    automindai::RuntimeWorkerPool::Config pool_config{1, 1};
    automindai::RuntimeService::Config service_config;
    service_config.idle_poll_interval = std::chrono::milliseconds(2);
    automindai::RuntimeWorkerPool pool(
        scheduler, dispatcher,
        [&executed](const automindai::ScheduledTask&,
                    const automindai::RuntimeService::CancellationProbe&) {
            executed.store(true, std::memory_order_release);
            return true;
        },
        pool_config, service_config);

    assert(pool.start());
    for (int attempt = 0; attempt < 100 && !pool.healthy(); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(pool.healthy());
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    pool.stop();
    const auto pending = scheduler.find("background-only");
    assert(!executed.load(std::memory_order_acquire));
    assert(pending && pending->state == automindai::TaskState::Pending);
    assert(pool.stats().started == 0);

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_stop_cancels_cooperative_background_worker() {
    const auto path = std::filesystem::temp_directory_path() /
                      "automindai_runtime_worker_pool_stop.sqlite";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    assert(scheduler.enqueue(
        {"cooperative-background", "pause until pool shutdown",
         automindai::TaskPriority::Normal}));

    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);
    std::atomic_bool entered{false};
    std::atomic_bool checkpoint_ready{false};
    automindai::RuntimeWorkerPool::Config pool_config{2, 1};
    automindai::RuntimeService::Config service_config;
    service_config.idle_poll_interval = std::chrono::milliseconds(2);
    automindai::RuntimeWorkerPool pool(
        scheduler, dispatcher,
        automindai::RuntimeService::CooperativeTaskExecutor{
            [&entered, &checkpoint_ready](
                const automindai::ScheduledTask&,
                const automindai::RuntimeService::CancellationProbe& cancelled,
                const automindai::RuntimeService::PauseCheckpoint& checkpoint) {
                entered.store(true, std::memory_order_release);
                while (!checkpoint_ready.load(std::memory_order_acquire)) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                return !cancelled() && checkpoint();
            }},
        pool_config, service_config);

    assert(pool.start());
    for (int attempt = 0; attempt < 200 &&
         !entered.load(std::memory_order_acquire); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(entered.load(std::memory_order_acquire));
    scheduler.set_background_paused(true);
    checkpoint_ready.store(true, std::memory_order_release);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    assert(scheduler.background_paused());

    pool.stop();
    const auto cancelled = scheduler.find("cooperative-background");
    assert(cancelled && cancelled->state == automindai::TaskState::Cancelled);
    assert(pool.stats().cancelled == 1);
    assert(pool.stats().worker_failures == 0);
    assert(pool.stats().active_workers == 0);
    assert(!pool.healthy());

    scheduler.set_background_paused(false);
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}


void verify_concurrent_stop_calls_join_workers_once() {
    const auto path = std::filesystem::temp_directory_path() /
                      "automindai_runtime_worker_pool_concurrent_stop.sqlite";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");

    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    assert(scheduler.enqueue(
        {"blocked-interactive", "wait for concurrent stop test",
         automindai::TaskPriority::Critical}));
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);

    std::mutex mutex;
    std::condition_variable changed;
    bool entered = false;
    bool release = false;
    std::atomic_bool first_stop_returned{false};
    std::atomic_bool second_stop_returned{false};

    automindai::RuntimeWorkerPool::Config pool_config{1, 1};
    automindai::RuntimeService::Config service_config;
    service_config.idle_poll_interval = std::chrono::milliseconds(2);
    automindai::RuntimeWorkerPool pool(
        scheduler, dispatcher,
        [&](const automindai::ScheduledTask&,
            const automindai::RuntimeService::CancellationProbe&) {
            std::unique_lock lock(mutex);
            entered = true;
            changed.notify_all();
            changed.wait(lock, [&release] { return release; });
            return true;
        },
        pool_config, service_config);

    assert(pool.start());
    {
        std::unique_lock lock(mutex);
        assert(changed.wait_for(lock, std::chrono::seconds(3), [&entered] {
            return entered;
        }));
    }

    std::thread first([&] {
        pool.stop();
        first_stop_returned.store(true, std::memory_order_release);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    std::thread second([&] {
        pool.stop();
        second_stop_returned.store(true, std::memory_order_release);
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    assert(!first_stop_returned.load(std::memory_order_acquire));
    assert(!second_stop_returned.load(std::memory_order_acquire));

    {
        std::lock_guard lock(mutex);
        release = true;
    }
    changed.notify_all();
    first.join();
    second.join();

    assert(first_stop_returned.load(std::memory_order_acquire));
    assert(second_stop_returned.load(std::memory_order_acquire));
    assert(!pool.running());
    assert(pool.stats().active_workers == 0);

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}


void verify_stop_interrupts_join_already_owning_workers() {
    const auto path = std::filesystem::temp_directory_path() /
                      "automindai_runtime_worker_pool_join_stop_race.sqlite";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");

    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    assert(scheduler.enqueue(
        {"join-stop-race", "cooperative handler waits for pool stop",
         automindai::TaskPriority::Critical}));
    FixedTelemetryProvider telemetry;
    automindai::ResourceMonitor monitor;
    automindai::ResourceAwareScheduler dispatcher(scheduler, telemetry, monitor);
    std::atomic_bool entered{false};
    std::atomic_bool join_returned{false};
    std::atomic_bool stop_returned{false};

    automindai::RuntimeWorkerPool pool(
        scheduler, dispatcher,
        [&entered](const automindai::ScheduledTask&,
                   const automindai::RuntimeService::CancellationProbe& cancelled) {
            entered.store(true, std::memory_order_release);
            while (!cancelled()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            return false;
        },
        automindai::RuntimeWorkerPool::Config{1, 1},
        automindai::RuntimeService::Config{});

    assert(pool.start());
    for (int attempt = 0; attempt < 300 &&
         !entered.load(std::memory_order_acquire); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(entered.load(std::memory_order_acquire));

    std::thread joiner([&] {
        pool.join();
        join_returned.store(true, std::memory_order_release);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    std::thread stopper([&] {
        pool.stop();
        stop_returned.store(true, std::memory_order_release);
    });

    joiner.join();
    stopper.join();
    assert(join_returned.load(std::memory_order_acquire));
    assert(stop_returned.load(std::memory_order_acquire));
    assert(!pool.running());
    assert(pool.stats().active_workers == 0);
    const auto cancelled = scheduler.find("join-stop-race");
    assert(cancelled && cancelled->state == automindai::TaskState::Cancelled);

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

} // namespace

int main() {
    verify_stop_interrupts_join_already_owning_workers();
    verify_concurrent_stop_calls_join_workers_once();
    verify_stop_cancels_cooperative_background_worker();
    verify_reserved_interactive_worker_skips_background_only_tasks();
    verify_cooperative_executor_constructor_and_checkpoint();
    verify_reserved_worker_remains_available_during_background_work();
    verify_worker_pool_rejects_invalid_capacity();
    return 0;
}
