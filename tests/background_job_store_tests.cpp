#include "learning/background_job_store.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>

int main() {
    namespace fs = std::filesystem;
    using namespace automind::learning;

    const auto root = fs::temp_directory_path() / "automindai-learning-job-store-tests";
    std::error_code ec;
    fs::remove_all(root, ec);
    const auto state_file = root / "state" / "jobs.dat";

    std::string error;
    std::string id;
    {
        BackgroundJobStore unopened(state_file);
        assert(!unopened.enqueue(LearningJobKind::Research, "before-load", &error));
    }
    {
    BackgroundJobStore store(state_file);
    assert(store.load(&error));
    const auto created = store.enqueue(LearningJobKind::Research, "task-001", &error);
    assert(created && *created == "job-1");
    id = *created;
    assert(store.queued_count() == 1U);
    assert(!store.save_checkpoint(id, 10U, "not-running", &error));
    assert(!store.transition(id, LearningJobState::Completed, {}, &error));
    assert(store.transition(id, LearningJobState::Running, {}, &error));
    assert(store.save_checkpoint(id, 35U, "source-page=4;cursor=abc", &error));
    assert(!store.save_checkpoint(id, 20U, "regression", &error));
    assert(!store.save_checkpoint(id, 101U, "invalid-progress", &error));
    }

    // Simulate process exit while the job is marked Running. Startup must
    // recover it as Paused and retain the last durable checkpoint.
    {
    BackgroundJobStore restored(state_file);
    assert(restored.load(&error));
    {
        BackgroundJobStore competing(state_file);
        assert(!competing.load(&error));
    }
    const auto resumed = restored.find(id);
    assert(resumed.has_value());
    assert(resumed->state == LearningJobState::Paused);
    assert(resumed->progress_percent == 35U);
    assert(resumed->checkpoint == "source-page=4;cursor=abc");
    assert(restored.transition(id, LearningJobState::Running, {}, &error));
    assert(restored.find(id)->checkpoint == "source-page=4;cursor=abc");
    assert(restored.save_checkpoint(id, 50U, "source-page=6;cursor=def", &error));
    assert(restored.transition(id, LearningJobState::Completed, {}, &error));
    assert(restored.find(id)->progress_percent == 100U);
    assert(!restored.transition(id, LearningJobState::Running, {}, &error));

    const auto second = restored.enqueue(LearningJobKind::Benchmark, "task-002", &error);
    assert(second && *second == "job-2");
    assert(!restored.enqueue(LearningJobKind::Research, "../outside", &error));
    assert(!restored.enqueue(LearningJobKind::Research, fs::absolute(root).string(), &error));

    // A corrupt replacement must not destroy the valid in-memory snapshot.
    {
        std::ofstream corrupt(state_file, std::ios::binary | std::ios::trunc);
        corrupt << "NOT_A_VALID_HEADER\n";
    }
    assert(!restored.load(&error));
    assert(restored.find(*second).has_value());
    }

    fs::remove_all(root, ec);
    return 0;
}
