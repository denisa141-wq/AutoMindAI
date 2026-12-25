#include "learning/background_job_service.hpp"

#include <cassert>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <memory>
#include <optional>
#include <string>
#include <stdexcept>
#include <thread>

using namespace automind::learning;

namespace automind::learning {
struct BackgroundJobServiceTestAccess {
    static BackgroundWorkDecision apply_runtime_context(
        BackgroundJobService& service, const BackgroundWorkContext& context) noexcept {
        return BackgroundJobServiceTestAccess::apply_runtime_context(service, context);
    }
};
} // namespace automind::learning
using namespace automind::runtime;
using namespace std::chrono_literals;

int main() {
    const auto root = std::filesystem::temp_directory_path() /
        "automindai-background-job-service-tests";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root);

    const auto enable_with_valid_context = [](BackgroundJobService& service) {
        BackgroundWorkContext context;
        context.runtime_context_validated = true;
        context.enabled = true;
        context.resource_pressure = ResourcePressure::Normal;
        context.heavy_tasks_allowed = true;
        return BackgroundJobServiceTestAccess::apply_runtime_context(service, context).may_run;
    };

    {
        BackgroundJobStore store(root / "jobs.state");
        std::string error;
        assert(store.load(&error));

        ResourceTaskScheduler scheduler;
        AiTaskPolicy policy;
        policy.max_parallel_tasks = 1U;
        policy.allow_background_heavy_tasks = true;
        policy.memory_budget_known = true;
        policy.available_task_memory_mb = 2048U;
        scheduler.update_policy(policy);

        BackgroundJobService service(store, scheduler);
        assert(!service.register_handler(LearningJobKind::Research, 0U,
            [](const LearningJob&, LearningJobExecution&, std::stop_token) {
                return BackgroundJobOutcome::completed();
            }, &error));
        assert(service.register_handler(LearningJobKind::Research, 256U,
            [](const LearningJob& job, LearningJobExecution& execution,
               std::stop_token token) {
                assert(job.kind == LearningJobKind::Research);
                assert(!token.stop_requested());
                assert(execution.checkpoint(40U, "research cursor=40"));
                return BackgroundJobOutcome::completed();
            }, &error));
        auto index_runs = std::make_shared<unsigned int>(0U);
        assert(service.register_handler(LearningJobKind::KnowledgeIndex, 128U,
            [index_runs](const LearningJob&, LearningJobExecution&, std::stop_token) {
                ++(*index_runs);
                return *index_runs == 1U
                    ? BackgroundJobOutcome::paused("Indexing handler test pause")
                    : BackgroundJobOutcome::completed();
            }, &error));
        assert(service.register_handler(LearningJobKind::Benchmark, 512U,
            [](const LearningJob&, LearningJobExecution&, std::stop_token) {
                return BackgroundJobOutcome::failed("Benchmark intentionally failed");
            }, &error));
        assert(service.register_handler(LearningJobKind::CodeAnalysis, 256U,
            [](const LearningJob&, LearningJobExecution&, std::stop_token) -> BackgroundJobOutcome {
                throw std::runtime_error("controlled test exception");
            }, &error));

        const auto research_id =
            store.enqueue(LearningJobKind::Research, "research/task-1", &error);
        assert(research_id.has_value());
        assert(!service.run_one(10ms, &error)); // disabled by default
        assert(enable_with_valid_context(service));
        assert(service.run_one(100ms, &error));
        const auto completed = store.find(*research_id);
        assert(completed && completed->state == LearningJobState::Completed);
        assert(completed->progress_percent == 100U);
        assert(completed->checkpoint == "research cursor=40");
        assert(scheduler.active_tasks() == 0U);
        assert(scheduler.reserved_memory_mb() == 0U);

        const auto index_id =
            store.enqueue(LearningJobKind::KnowledgeIndex, "index/task-2", &error);
        assert(index_id.has_value());
        assert(service.run_one(100ms, &error));
        const auto paused = store.find(*index_id);
        assert(paused && paused->state == LearningJobState::Paused);
        assert(paused->last_error == "Indexing handler test pause");

        const auto benchmark_id =
            store.enqueue(LearningJobKind::Benchmark, "benchmark/task-3", &error);
        assert(benchmark_id.has_value());
        // The older paused job is resumed first and completed before the
        // benchmark queued behind it, preserving FIFO job selection.
        assert(service.run_one(100ms, &error));
        const auto resumed_index = store.find(*index_id);
        assert(resumed_index && resumed_index->state == LearningJobState::Completed);
        assert(service.run_one(100ms, &error));
        const auto failed = store.find(*benchmark_id);
        assert(failed && failed->state == LearningJobState::Failed);
        assert(failed->last_error == "Benchmark intentionally failed");

        // An exception from the pre-registered trusted handler is contained and recorded.
        const auto exception_id =
            store.enqueue(LearningJobKind::CodeAnalysis, "analysis/exception", &error);
        assert(exception_id.has_value());
        assert(service.run_one(100ms, &error));
        const auto exception_job = store.find(*exception_id);
        assert(exception_job && exception_job->state == LearningJobState::Failed);
        assert(exception_job->last_error.find("controlled test exception") != std::string::npos);
        service.stop();
        assert(!service.running());
    }

    {
        BackgroundJobStore store(root / "partial-handlers.state");
        std::string error;
        assert(store.load(&error));
        ResourceTaskScheduler scheduler;
        AiTaskPolicy policy;
        policy.max_parallel_tasks = 1U;
        policy.allow_background_heavy_tasks = true;
        policy.memory_budget_known = true;
        policy.available_task_memory_mb = 1024U;
        scheduler.update_policy(policy);

        BackgroundJobService service(store, scheduler);
        assert(!service.start(&error)); // zero handlers must fail closed
        assert(service.register_handler(LearningJobKind::Research, 128U,
            [](const LearningJob&, LearningJobExecution&, std::stop_token) {
                return BackgroundJobOutcome::completed();
            }, &error));
        assert(service.start(&error)); // one trusted handler is sufficient

        const auto unsupported =
            store.enqueue(LearningJobKind::CodeAnalysis, "analysis/not-yet-supported", &error);
        const auto supported =
            store.enqueue(LearningJobKind::Research, "research/supported", &error);
        assert(unsupported.has_value() && supported.has_value());

        assert(enable_with_valid_context(service));
        // start() owns a worker thread. Do not race that worker with run_one():
        // wait for its observable completion instead of attempting a second consumer.
        const auto deadline = std::chrono::steady_clock::now() + 2s;
        std::optional<LearningJob> completed;
        while (std::chrono::steady_clock::now() < deadline) {
            completed = store.find(*supported);
            if (completed && completed->state == LearningJobState::Completed) {
                break;
            }
            std::this_thread::sleep_for(2ms);
        }
        const auto skipped = store.find(*unsupported);
        assert(skipped && skipped->state == LearningJobState::Queued);
        assert(completed && completed->state == LearningJobState::Completed);
        service.stop();
    }

    {
        BackgroundJobStore store(root / "threaded.state");
        std::string error;
        assert(store.load(&error));
        ResourceTaskScheduler scheduler;
        AiTaskPolicy policy;
        policy.max_parallel_tasks = 1U;
        policy.allow_background_heavy_tasks = true;
        policy.memory_budget_known = true;
        policy.available_task_memory_mb = 1024U;
        scheduler.update_policy(policy);

        std::mutex mutex;
        std::condition_variable changed;
        bool called = false;
        BackgroundJobService service(store, scheduler);
        assert(service.register_handler(LearningJobKind::Research, 128U,
            [&](const LearningJob&, LearningJobExecution&, std::stop_token) {
                {
                    std::lock_guard lock(mutex);
                    called = true;
                }
                changed.notify_one();
                return BackgroundJobOutcome::completed();
            }, &error));
        for (const auto kind : {LearningJobKind::KnowledgeIndex,
                                LearningJobKind::Benchmark,
                                LearningJobKind::CodeAnalysis}) {
            assert(service.register_handler(kind, 128U,
                [](const LearningJob&, LearningJobExecution&, std::stop_token) {
                    return BackgroundJobOutcome::completed();
                }, &error));
        }
        assert(service.start(&error));
        assert(service.running());
        assert(enable_with_valid_context(service));
        const auto id = store.enqueue(LearningJobKind::Research, "research/threaded", &error);
        assert(id.has_value());
        {
            std::unique_lock lock(mutex);
            assert(changed.wait_for(lock, 2s, [&] { return called; }));
        }
        // The callback signals just before returning. Wait until run_one has
        // committed Completed before stop() requests cooperative cancellation.
        const auto deadline = std::chrono::steady_clock::now() + 2s;
        while (std::chrono::steady_clock::now() < deadline) {
            const auto job = store.find(*id);
            if (job && job->state == LearningJobState::Completed) break;
            std::this_thread::sleep_for(1ms);
        }
        const auto before_stop = store.find(*id);
        assert(before_stop && before_stop->state == LearningJobState::Completed);
        service.stop();
        const auto completed = store.find(*id);
        assert(completed && completed->state == LearningJobState::Completed);
        assert(scheduler.active_tasks() == 0U);
    }

    {
        BackgroundJobStore store(root / "pause-before-dispatch.state");
        std::string error;
        assert(store.load(&error));

        ResourceTaskScheduler scheduler;
        AiTaskPolicy policy;
        policy.max_parallel_tasks = 1U;
        policy.allow_background_heavy_tasks = true;
        policy.memory_budget_known = true;
        policy.available_task_memory_mb = 1024U;
        scheduler.update_policy(policy);

        // Occupy the only scheduler slot so run_one() must wait before it can
        // claim a lease for the background job.
        AiTaskRequest foreground_request;
        foreground_request.task_class = AiTaskClass::ForegroundInference;
        auto foreground_lease = scheduler.acquire(foreground_request, 100ms, &error);
        assert(foreground_lease.has_value());

        bool handler_called = false;
        BackgroundJobService service(store, scheduler);
        assert(service.register_handler(LearningJobKind::Research, 128U,
            [&](const LearningJob&, LearningJobExecution&, std::stop_token) {
                handler_called = true;
                return BackgroundJobOutcome::completed();
            }, &error));
        const auto id = store.enqueue(LearningJobKind::Research,
                                      "research/paused-before-dispatch", &error);
        assert(id.has_value());
        assert(enable_with_valid_context(service));

        bool run_result = false;
        std::string run_error;
        std::thread runner([&] {
            run_result = service.run_one(2s, &run_error);
        });

        const auto waiting_deadline = std::chrono::steady_clock::now() + 1s;
        while (scheduler.waiting_tasks() == 0U &&
               std::chrono::steady_clock::now() < waiting_deadline) {
            std::this_thread::sleep_for(1ms);
        }
        assert(scheduler.waiting_tasks() > 0U);

        // Simulate the app becoming active/resource pressure rising while the
        // background task is blocked on admission.
        service.pause();
        foreground_lease.reset();
        runner.join();

        assert(run_result);
        assert(!handler_called);
        const auto paused = store.find(*id);
        assert(paused && paused->state == LearningJobState::Paused);
        assert(paused->last_error ==
               "Background execution was paused before trusted handler dispatch");
        assert(scheduler.active_tasks() == 0U);
        assert(scheduler.reserved_memory_mb() == 0U);
        service.stop();
    }

    {
        BackgroundJobStore store(root / "runtime-gate.state");
        std::string error;
        assert(store.load(&error));
        ResourceTaskScheduler scheduler;
        BackgroundJobService service(store, scheduler);
        assert(!service.enabled());
        service.set_enabled(true);
        assert(!service.enabled());
        service.resume();
        assert(!service.enabled());

        BackgroundWorkContext context;
        context.enabled = true;
        context.resource_pressure = ResourcePressure::Normal;
        context.heavy_tasks_allowed = true;
        auto decision = BackgroundJobServiceTestAccess::apply_runtime_context(service, context);
        assert(!decision.may_run);
        assert(decision.reason == BackgroundPauseReason::RuntimeContextUnvalidated);
        assert(!service.enabled());

        context.runtime_context_validated = true;
        decision = BackgroundJobServiceTestAccess::apply_runtime_context(service, context);
        assert(decision.may_run);
        assert(service.enabled());

        // A missing/stale runtime sample must revoke the previous admission.
        context.runtime_context_validated = false;
        decision = BackgroundJobServiceTestAccess::apply_runtime_context(service, context);
        assert(!decision.may_run);
        assert(decision.reason == BackgroundPauseReason::RuntimeContextUnvalidated);
        assert(!service.enabled());

        context.runtime_context_validated = true;
        decision = BackgroundJobServiceTestAccess::apply_runtime_context(service, context);
        assert(decision.may_run && service.enabled());

        context.foreground_busy = true;
        decision = BackgroundJobServiceTestAccess::apply_runtime_context(service, context);
        assert(!decision.may_run);
        assert(decision.reason == BackgroundPauseReason::ForegroundBusy);
        assert(!service.enabled());
        service.resume();
        assert(!service.enabled());

        context.foreground_busy = false;
        context.vehicle_diagnostics_active = true;
        decision = BackgroundJobServiceTestAccess::apply_runtime_context(service, context);
        assert(!decision.may_run);
        assert(decision.reason == BackgroundPauseReason::VehicleDiagnosticsActive);

        context.vehicle_diagnostics_active = false;
        context.resource_pressure = ResourcePressure::Severe;
        decision = BackgroundJobServiceTestAccess::apply_runtime_context(service, context);
        assert(!decision.may_run);
        assert(decision.reason == BackgroundPauseReason::ResourcePressure);

        context.resource_pressure = ResourcePressure::Normal;
        context.heavy_task = true;
        context.heavy_tasks_allowed = false;
        decision = BackgroundJobServiceTestAccess::apply_runtime_context(service, context);
        assert(!decision.may_run);
        assert(decision.reason == BackgroundPauseReason::HeavyTaskNotAllowed);

        context.heavy_tasks_allowed = true;
        decision = BackgroundJobServiceTestAccess::apply_runtime_context(service, context);
        assert(decision.may_run && service.enabled());
        service.pause();
        assert(!service.enabled());
        service.resume();
        assert(service.enabled());
        service.stop();
    }

    std::filesystem::remove_all(root, ec);
    assert(!ec);
    return 0;
}
