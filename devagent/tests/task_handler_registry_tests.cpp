#include "automindai/task_handler_registry.hpp"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <atomic>
#include <cstdint>
#include <cassert>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

std::optional<std::string> resolve_prefix(const automindai::ScheduledTask& task) {
    const auto separator = task.id.find('/');
    if (separator == std::string::npos) {
        return std::nullopt;
    }
    return task.id.substr(0, separator);
}

void verify_registry_dispatches_only_registered_types() {
    automindai::TaskHandlerRegistry registry(resolve_prefix);
    std::atomic_uint32_t calls{0};

    assert(registry.register_handler(
        "diagnostics.echo",
        [&calls](const automindai::ScheduledTask& task,
                 const automindai::RuntimeService::CancellationProbe& cancelled,
                 const automindai::RuntimeService::PauseCheckpoint& pause) {
            if (cancelled() || !pause()) {
                return false;
            }
            if (task.payload != "hello") {
                return false;
            }
            calls.fetch_add(1, std::memory_order_relaxed);
            return true;
        }));

    assert(!registry.register_handler(
        "diagnostics.echo",
        [](const automindai::ScheduledTask&,
           const automindai::RuntimeService::CancellationProbe&,
           const automindai::RuntimeService::PauseCheckpoint&) { return true; }));
    assert(!registry.register_handler(
        "Invalid.Type",
        [](const automindai::ScheduledTask&,
           const automindai::RuntimeService::CancellationProbe&,
           const automindai::RuntimeService::PauseCheckpoint&) { return true; }));
    assert(!registry.register_handler("diagnostics.empty", {}));
    assert(registry.contains("diagnostics.echo"));
    assert(!registry.contains("missing.handler"));
    assert(registry.handler_count() == 1);

    const auto execute = registry.executor();
    automindai::ScheduledTask task;
    task.id = "diagnostics.echo/1";
    task.payload = "hello";
    assert(execute(task, [] { return false; }, [] { return true; }));
    assert(calls.load(std::memory_order_relaxed) == 1);

    task.id = "missing.handler/2";
    assert(!execute(task, [] { return false; }, [] { return true; }));
    task.id = "diagnostics.echo/3";
    assert(!execute(task, [] { return true; }, [] { return true; }));
    const auto stats = registry.stats();
    assert(stats.handler_invocations == 1);
    assert(stats.unhandled_tasks == 1);
    assert(stats.resolver_failures == 0);
}

void verify_registry_contains_resolver_failures_and_is_thread_safe() {
    automindai::TaskHandlerRegistry failing(
        [](const automindai::ScheduledTask&) -> std::optional<std::string> {
            throw std::runtime_error("resolver failure");
        });
    const auto failing_executor = failing.executor();
    automindai::ScheduledTask task;
    task.id = "diagnostics.echo/1";
    assert(!failing_executor(task, [] { return false; }, [] { return true; }));
    assert(failing.stats().resolver_failures == 1);

    automindai::TaskHandlerRegistry registry(resolve_prefix);
    std::atomic_uint32_t calls{0};
    assert(registry.register_handler(
        "diagnostics.echo",
        [&calls](const automindai::ScheduledTask&,
                 const automindai::RuntimeService::CancellationProbe&,
                 const automindai::RuntimeService::PauseCheckpoint&) {
            calls.fetch_add(1, std::memory_order_relaxed);
            return true;
        }));
    const auto execute = registry.executor();

    std::vector<std::thread> workers;
    for (int worker = 0; worker < 4; ++worker) {
        workers.emplace_back([execute, &task]() {
            for (int index = 0; index < 50; ++index) {
                assert(execute(task, [] { return false; }, [] { return true; }));
            }
        });
    }
    for (auto& worker : workers) {
        worker.join();
    }
    assert(calls.load(std::memory_order_relaxed) == 200);
    assert(registry.stats().handler_invocations == 200);
}

void verify_registry_requires_resolver() {
    bool rejected = false;
    try {
        automindai::TaskHandlerRegistry registry({});
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);
}

} // namespace

int main() {
    verify_registry_dispatches_only_registered_types();
    verify_registry_contains_resolver_failures_and_is_thread_safe();
    verify_registry_requires_resolver();
    return 0;
}
