#include "learning/background_job_scheduler.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <string>

#include "test_temp_directory.hpp"
using namespace automind::learning;
using namespace automind::runtime;
using namespace std::chrono_literals;

int main() {
    const auto root = automindai::test_support::unique_temp_path("automindai-learning-scheduler-bridge-tests");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root);

    {
        BackgroundJobStore store(root / "jobs.state");
        std::string error;
        assert(store.load(&error));

        ResourceTaskScheduler scheduler;
        AiTaskPolicy policy;
        policy.max_parallel_tasks = 2U;
        policy.allow_background_heavy_tasks = true;
        policy.memory_budget_known = true;
        policy.available_task_memory_mb = 4096U;
        scheduler.update_policy(policy);

        LearningJobScheduler bridge(store, scheduler);
        const auto id = store.enqueue(LearningJobKind::Research, "research/job-1", &error);
        assert(id.has_value());

        {
            auto execution = bridge.start_next(50ms, 1024U, &error);
            assert(execution.has_value());
            assert(execution->job_id() == *id);
            assert(scheduler.active_tasks() == 1U);
            assert(store.find(*id)->state == LearningJobState::Running);
            assert(execution->checkpoint(35U, "source cursor=35", &error));
            assert(execution->pause(&error));
            assert(scheduler.active_tasks() == 0U);
            const auto paused = store.find(*id);
            assert(paused && paused->state == LearningJobState::Paused);
            assert(paused->progress_percent == 35U);
            assert(paused->checkpoint == "source cursor=35");
        }

        {
            auto resumed = bridge.start_next(50ms, 1024U, &error);
            assert(resumed.has_value());
            assert(resumed->checkpoint(70U, "source cursor=70", &error));
            assert(resumed->complete(&error));
            assert(scheduler.active_tasks() == 0U);
            const auto completed = store.find(*id);
            assert(completed && completed->state == LearningJobState::Completed);
            assert(completed->progress_percent == 100U);
        }

        const auto abandoned_id =
            store.enqueue(LearningJobKind::CodeAnalysis, "analysis/job-2", &error);
        assert(abandoned_id.has_value());
        {
            auto abandoned = bridge.start_next(50ms, 512U, &error);
            assert(abandoned.has_value());
            assert(abandoned->job_id() == *abandoned_id);
        }
        const auto recovered = store.find(*abandoned_id);
        assert(recovered && recovered->state == LearningJobState::Paused);
        assert(scheduler.active_tasks() == 0U);

        // A zero estimate must never bypass the verified memory budget,
        // even while background work is otherwise enabled.
        policy.allow_background_heavy_tasks = true;
        scheduler.update_policy(policy);
        const auto zero_budget_id = store.enqueue(
            LearningJobKind::Benchmark, "bench/job-zero-memory", &error);
        assert(zero_budget_id.has_value());
        auto zero_budget = bridge.start_next(5ms, 0U, &error);
        assert(!zero_budget.has_value());
        const auto zero_budget_job = store.find(*zero_budget_id);
        assert(zero_budget_job && zero_budget_job->state == LearningJobState::Queued);

        policy.allow_background_heavy_tasks = false;
        scheduler.update_policy(policy);
        const auto blocked_id = store.enqueue(
            LearningJobKind::Benchmark, "bench/job-3", &error);
        assert(blocked_id.has_value());
        auto blocked = bridge.start_next(5ms, 512U, &error);
        assert(!blocked.has_value());
        const auto blocked_job = store.find(*blocked_id);
        assert(blocked_job && blocked_job->state == LearningJobState::Queued);
    }

    std::filesystem::remove_all(root, ec);
    assert(!ec);
    return 0;
}
