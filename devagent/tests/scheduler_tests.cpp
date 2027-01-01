#include "automindai/scheduler.hpp"

#include "test_temp_directory.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <string>
#include <thread>
#include <sqlite3.h>

namespace {
void verify_cancel_and_handler_finalization_are_atomic() {
    for (int iteration = 0; iteration < 64; ++iteration) {
        const auto path = automindai::test_support::unique_temp_path(
            "automindai_scheduler_finalize_race_" + std::to_string(iteration) + ".sqlite");
        std::filesystem::remove(path);
        std::filesystem::remove(path.string() + "-wal");
        std::filesystem::remove(path.string() + "-shm");
        automindai::Scheduler scheduler(path);
        assert(scheduler.load());
        const auto id = "finalize-race-" + std::to_string(iteration);
        assert(scheduler.enqueue({id, "race cancellation against completion",
                                  automindai::TaskPriority::Critical}));
        const auto running = scheduler.take_next();
        assert(running && running->id == id &&
               running->state == automindai::TaskState::Running);

        std::atomic<bool> start{false};
        std::atomic<bool> cancel_result{false};
        automindai::TaskFinalization finalization =
            automindai::TaskFinalization::InvalidState;
        std::thread canceller([&] {
            while (!start.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
            cancel_result.store(scheduler.cancel(id), std::memory_order_release);
        });
        std::thread finisher([&] {
            while (!start.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
            finalization = scheduler.finalize(id, true, false);
        });
        start.store(true, std::memory_order_release);
        canceller.join();
        finisher.join();

        const auto settled = scheduler.find(id);
        assert(settled);
        assert(settled->state == automindai::TaskState::Completed ||
               settled->state == automindai::TaskState::Cancelled);
        if (settled->state == automindai::TaskState::Completed) {
            assert(finalization == automindai::TaskFinalization::Completed);
            assert(!cancel_result.load(std::memory_order_acquire));
        } else {
            assert(finalization == automindai::TaskFinalization::Cancelled);
            assert(cancel_result.load(std::memory_order_acquire));
        }

        std::filesystem::remove(path);
        std::filesystem::remove(path.string() + "-wal");
        std::filesystem::remove(path.string() + "-shm");
    }
}

void verify_corrupt_metadata_is_rejected(const std::filesystem::path& path,
                                         const std::string& next_sequence,
                                         const std::string& paused) {
    std::filesystem::remove(path);
    sqlite3* db = nullptr;
    assert(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
    assert(sqlite3_exec(db,
        "CREATE TABLE scheduler_meta(key TEXT PRIMARY KEY NOT NULL,value TEXT NOT NULL);"
        "CREATE TABLE scheduled_tasks(id TEXT PRIMARY KEY NOT NULL,payload TEXT NOT NULL,"
        "priority INTEGER NOT NULL,state INTEGER NOT NULL,sequence INTEGER NOT NULL UNIQUE,"
        "attempts INTEGER NOT NULL);", nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_stmt* statement = nullptr;
    assert(sqlite3_prepare_v2(db,
        "INSERT INTO scheduler_meta(key,value) VALUES(?1,?2);", -1,
        &statement, nullptr) == SQLITE_OK);
    assert(sqlite3_bind_text(statement, 1, "next_sequence", -1, SQLITE_STATIC) == SQLITE_OK);
    assert(sqlite3_bind_text(statement, 2, next_sequence.data(),
                          static_cast<int>(next_sequence.size()), SQLITE_TRANSIENT) == SQLITE_OK);
    assert(sqlite3_step(statement) == SQLITE_DONE);
    sqlite3_finalize(statement);
    assert(sqlite3_prepare_v2(db,
        "INSERT INTO scheduler_meta(key,value) VALUES(?1,?2);", -1,
        &statement, nullptr) == SQLITE_OK);
    assert(sqlite3_bind_text(statement, 1, "paused", -1, SQLITE_STATIC) == SQLITE_OK);
    assert(sqlite3_bind_text(statement, 2, paused.data(),
                          static_cast<int>(paused.size()), SQLITE_TRANSIENT) == SQLITE_OK);
    assert(sqlite3_step(statement) == SQLITE_DONE);
    sqlite3_finalize(statement);
    assert(sqlite3_close(db) == SQLITE_OK);

    automindai::Scheduler scheduler(path);
    assert(!scheduler.load());
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}
void verify_failed_enqueue_does_not_reuse_sequence(const std::filesystem::path& root) {
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    const auto blocker = root / "blocker";
    {
        std::ofstream file(blocker);
        assert(file);
        file << "not a directory";
    }
    const auto path = blocker / "state.sqlite";
    automindai::Scheduler scheduler(path);
    assert(!scheduler.enqueue({"retry", "first attempt", automindai::TaskPriority::Critical}));

    std::filesystem::remove(blocker);
    std::filesystem::create_directories(blocker);
    assert(scheduler.enqueue({"retry", "retry with lower priority", automindai::TaskPriority::Low}));
    const auto retried_enqueue = scheduler.find("retry");
    assert(retried_enqueue && retried_enqueue->sequence == 1);
    assert(scheduler.enqueue({"interactive", "must run first", automindai::TaskPriority::Normal}));
    const auto interactive_enqueue = scheduler.find("interactive");
    assert(interactive_enqueue && interactive_enqueue->sequence == 2);

    const auto next = scheduler.take_next();
    assert(next && next->id == "interactive");
    std::filesystem::remove_all(root);
}
void verify_cancel_requested_background_task_keeps_resource_slot() {
    const auto path = automindai::test_support::unique_temp_path("automindai_scheduler_cancel_slot.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    automindai::Scheduler scheduler(path);
    assert(scheduler.load());
    assert(scheduler.enqueue({"background-running", "first", automindai::TaskPriority::Normal}));
    assert(scheduler.enqueue({"background-waiting", "second", automindai::TaskPriority::Normal}));

    const auto first = scheduler.take_next(1);
    assert(first && first->id == "background-running");
    assert(scheduler.active_background_jobs() == 1);
    assert(scheduler.cancel(first->id));
    assert(scheduler.cancellation_requested(first->id));
    assert(scheduler.active_background_jobs() == 1);

    assert(!scheduler.take_next(1));
    assert(scheduler.queued_background_jobs() == 1);
    assert(scheduler.acknowledge_cancel(first->id));
    assert(scheduler.active_background_jobs() == 0);

    const auto second = scheduler.take_next(1);
    assert(second && second->id == "background-waiting");
    assert(scheduler.fail(second->id));
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}
void verify_scheduler_rejects_unpersistable_text() {
    const auto path = automindai::test_support::unique_temp_path("automindai_scheduler_text_validation.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    {
        automindai::Scheduler scheduler(path);
        assert(scheduler.load());
        assert(!scheduler.enqueue({std::string("embedded\0id", 11), "payload",
                                   automindai::TaskPriority::Normal}));
        assert(!scheduler.enqueue({"control\nid", "payload",
                                   automindai::TaskPriority::Normal}));
        assert(!scheduler.enqueue({std::string(257, 'i'), "payload",
                                   automindai::TaskPriority::Normal}));
        assert(!scheduler.enqueue({"embedded-payload-nul", std::string("a\0b", 3),
                                   automindai::TaskPriority::Normal}));
        assert(!scheduler.enqueue({"oversized-payload", std::string(1024U * 1024U + 1U, 'p'),
                                   automindai::TaskPriority::Normal}));
        assert(scheduler.enqueue({"valid-task", "valid payload",
                                  automindai::TaskPriority::Normal}));
    }
    {
        automindai::Scheduler recovered(path);
        assert(recovered.load());
        const auto task = recovered.find("valid-task");
        assert(task && task->payload == "valid payload");
        assert(!recovered.find("embedded"));
    }
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}


void verify_scheduler_rejects_corrupt_persisted_text() {
    for (int field = 0; field < 2; ++field) {
        const auto path = automindai::test_support::unique_temp_path(
            "automindai_scheduler_corrupt_text_" + std::to_string(field) + ".sqlite");
        std::filesystem::remove(path);
        std::filesystem::remove(path.string() + "-wal");
        std::filesystem::remove(path.string() + "-shm");

        sqlite3* db = nullptr;
        assert(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
        assert(sqlite3_exec(db,
            "CREATE TABLE scheduler_meta(key TEXT PRIMARY KEY NOT NULL,value TEXT NOT NULL);"
            "CREATE TABLE scheduled_tasks(id TEXT PRIMARY KEY NOT NULL,payload TEXT NOT NULL,"
            "priority INTEGER NOT NULL,state INTEGER NOT NULL,sequence INTEGER NOT NULL UNIQUE,"
            "attempts INTEGER NOT NULL,not_before_ms INTEGER NOT NULL DEFAULT 0);"
            "INSERT INTO scheduler_meta(key,value) VALUES('next_sequence','2'),('paused','0');",
            nullptr, nullptr, nullptr) == SQLITE_OK);

        const std::string id = field == 0 ? std::string("bad\0id", 6) : "valid-id";
        const std::string payload = field == 1 ? std::string("bad\0payload", 11) : "valid payload";
        sqlite3_stmt* statement = nullptr;
        assert(sqlite3_prepare_v2(db,
            "INSERT INTO scheduled_tasks(id,payload,priority,state,sequence,attempts,not_before_ms)"
            " VALUES(?1,?2,1,0,1,0,0);", -1, &statement, nullptr) == SQLITE_OK);
        assert(sqlite3_bind_text(statement, 1, id.data(),
            static_cast<int>(id.size()), SQLITE_TRANSIENT) == SQLITE_OK);
        assert(sqlite3_bind_text(statement, 2, payload.data(),
            static_cast<int>(payload.size()), SQLITE_TRANSIENT) == SQLITE_OK);
        assert(sqlite3_step(statement) == SQLITE_DONE);
        sqlite3_finalize(statement);
        assert(sqlite3_close(db) == SQLITE_OK);

        automindai::Scheduler scheduler(path);
        assert(!scheduler.load());

        std::filesystem::remove(path);
        std::filesystem::remove(path.string() + "-wal");
        std::filesystem::remove(path.string() + "-shm");
    }
}

} // namespace

void verify_retry_requeues_behind_waiting_work() {
    const auto path = automindai::test_support::unique_temp_path("automindai_scheduler_retry_tests.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    {
        automindai::Scheduler scheduler(path);
        assert(scheduler.load());
        assert(scheduler.enqueue({"retry-first", "retry", automindai::TaskPriority::Low}));
        assert(scheduler.enqueue({"wait-second", "waiting", automindai::TaskPriority::Low}));
        const auto first = scheduler.take_next();
        assert(first && first->id == "retry-first" && first->attempts == 1);
        assert(scheduler.retry(first->id));
        const auto second = scheduler.take_next();
        assert(second && second->id == "wait-second");
        assert(scheduler.complete(second->id));
        const auto retried = scheduler.take_next();
        assert(retried && retried->id == "retry-first" && retried->attempts == 2);
        assert(scheduler.complete(retried->id));
    }
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_initial_task_deadline_is_preserved_and_delays_dispatch() {
    const auto path = automindai::test_support::unique_temp_path(
        "automindai_scheduler_initial_deadline.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    const auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const auto deadline = now_ms + 60'000;
    {
        automindai::Scheduler scheduler(path);
        assert(scheduler.load());

        automindai::ScheduledTask invalid;
        invalid.id = "negative-deadline";
        invalid.payload = "must be rejected";
        invalid.not_before_unix_ms = -1;
        assert(!scheduler.enqueue(invalid));

        automindai::ScheduledTask delayed;
        delayed.id = "initially-delayed";
        delayed.payload = "wait until deadline";
        delayed.priority = automindai::TaskPriority::Critical;
        delayed.not_before_unix_ms = deadline;
        assert(scheduler.enqueue(delayed));

        const auto queued = scheduler.find(delayed.id);
        assert(queued && queued->state == automindai::TaskState::Pending);
        assert(queued->not_before_unix_ms == deadline);
        assert(!scheduler.take_next());
    }
    {
        automindai::Scheduler recovered(path);
        assert(recovered.load());
        const auto queued = recovered.find("initially-delayed");
        assert(queued && queued->state == automindai::TaskState::Pending);
        assert(queued->not_before_unix_ms == deadline);
        assert(!recovered.take_next());
    }
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_delayed_retry_is_persisted_and_does_not_block_interactive() {
    const auto path = automindai::test_support::unique_temp_path("automindai_scheduler_delayed_retry.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    std::int64_t persisted_deadline = 0;
    {
        automindai::Scheduler scheduler(path);
        assert(scheduler.load());
        assert(scheduler.enqueue({"delayed-background", "retry", automindai::TaskPriority::Low}));
        const auto first = scheduler.take_next();
        assert(first && first->id == "delayed-background" && first->attempts == 1);
        assert(scheduler.retry(first->id, std::chrono::seconds(60)));
        assert(scheduler.enqueue({"interactive", "must bypass delayed retry",
                                  automindai::TaskPriority::Critical}));
        const auto interactive = scheduler.take_next();
        assert(interactive && interactive->id == "interactive");
        assert(scheduler.complete(interactive->id));
        const auto delayed = scheduler.find("delayed-background");
        assert(delayed && delayed->state == automindai::TaskState::Pending);
        persisted_deadline = delayed->not_before_unix_ms;
        const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        assert(persisted_deadline > now);
        assert(!scheduler.take_next());
    }
    {
        automindai::Scheduler recovered(path);
        assert(recovered.load());
        const auto delayed = recovered.find("delayed-background");
        assert(delayed && delayed->state == automindai::TaskState::Pending);
        assert(delayed->attempts == 1);
        assert(delayed->not_before_unix_ms == persisted_deadline);
        assert(!recovered.take_next());
    }
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}
void verify_existing_scheduler_schema_migrates_retry_deadline() {
    const auto path = automindai::test_support::unique_temp_path("automindai_scheduler_schema_migration.sqlite");
    std::filesystem::remove(path);
    sqlite3* db = nullptr;
    assert(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
    assert(sqlite3_exec(db,
        "CREATE TABLE scheduler_meta(key TEXT PRIMARY KEY NOT NULL,value TEXT NOT NULL);"
        "CREATE TABLE scheduled_tasks(id TEXT PRIMARY KEY NOT NULL,payload TEXT NOT NULL,"
        "priority INTEGER NOT NULL,state INTEGER NOT NULL,sequence INTEGER NOT NULL UNIQUE,"
        "attempts INTEGER NOT NULL);"
        "INSERT INTO scheduler_meta(key,value) VALUES('next_sequence','2'),('paused','0');"
        "INSERT INTO scheduled_tasks(id,payload,priority,state,sequence,attempts) "
        "VALUES('legacy-row','existing task',0,0,1,0);",
        nullptr, nullptr, nullptr) == SQLITE_OK);
    assert(sqlite3_close(db) == SQLITE_OK);
    {
        automindai::Scheduler scheduler(path);
        assert(scheduler.load());
        const auto task = scheduler.find("legacy-row");
        assert(task && task->not_before_unix_ms == 0);
        const auto dispatched = scheduler.take_next();
        assert(dispatched && dispatched->id == "legacy-row");
    }
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

void verify_load_refuses_reload_while_handler_is_active() {
    const auto path = automindai::test_support::unique_temp_path("automindai_scheduler_active_reload_guard.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    automindai::Scheduler scheduler(path);
    assert(scheduler.load());

    assert(scheduler.enqueue(
        {"active-critical", "must not be requeued by in-place reload",
         automindai::TaskPriority::Critical}));
    const auto active = scheduler.take_next();
    assert(active && active->id == "active-critical");
    assert(active->state == automindai::TaskState::Running);
    assert(!scheduler.load());
    const auto still_running = scheduler.find(active->id);
    assert(still_running && still_running->state == automindai::TaskState::Running);
    assert(scheduler.complete(active->id));
    assert(scheduler.load());

    assert(scheduler.enqueue(
        {"cancel-requested", "cancellation is still an active handler",
         automindai::TaskPriority::Normal}));
    const auto cancellable = scheduler.take_next();
    assert(cancellable && cancellable->id == "cancel-requested");
    assert(scheduler.cancel(cancellable->id));
    assert(!scheduler.load());
    assert(scheduler.acknowledge_cancel(cancellable->id));
    assert(scheduler.load());

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

int main() {
    verify_cancel_and_handler_finalization_are_atomic();
    verify_scheduler_rejects_unpersistable_text();
    verify_scheduler_rejects_corrupt_persisted_text();
    verify_load_refuses_reload_while_handler_is_active();
    verify_existing_scheduler_schema_migrates_retry_deadline();
    verify_initial_task_deadline_is_preserved_and_delays_dispatch();
    verify_delayed_retry_is_persisted_and_does_not_block_interactive();
    verify_retry_requeues_behind_waiting_work();
    verify_cancel_requested_background_task_keeps_resource_slot();
    verify_failed_enqueue_does_not_reuse_sequence(
        automindai::test_support::unique_temp_path("automindai_scheduler_failed_enqueue"));
    const auto path = automindai::test_support::unique_temp_path("automindai_scheduler_tests.sqlite");
    std::filesystem::remove(path);
    verify_corrupt_metadata_is_rejected(path.string() + ".negative", "-1", "0");
    verify_corrupt_metadata_is_rejected(path.string() + ".suffix", "1junk", "0");
    verify_corrupt_metadata_is_rejected(path.string() + ".paused", "1", "false");
    verify_corrupt_metadata_is_rejected(path.string() + ".embedded_nul",
                                        std::string("1\0junk", 6), "0");
    verify_corrupt_metadata_is_rejected(path.string() + ".oversized",
                                        std::string(65, '1'), "0");

    {
        automindai::Scheduler scheduler(path);
        assert(scheduler.load());
        assert(scheduler.enqueue({"low", "background", automindai::TaskPriority::Low}));
        assert(scheduler.enqueue({"critical", "interactive follow-up",
                                  automindai::TaskPriority::Critical}));
        assert(scheduler.enqueue({"paused", "deferred", automindai::TaskPriority::High}));
        assert(scheduler.enqueue({"cancel-on-restart", "cooperative stop", automindai::TaskPriority::High}));
        assert(scheduler.pause_task("paused"));
        assert(!scheduler.pause_task("missing"));

        scheduler.pause();
        assert(scheduler.is_paused());
        assert(!scheduler.take_next());
        scheduler.resume();
        assert(!scheduler.is_paused());

        const auto first = scheduler.take_next();
        assert(first && first->id == "critical");
        assert(first->state == automindai::TaskState::Running);
        assert(first->attempts == 1);
        assert(scheduler.cancel("critical"));
        assert(scheduler.cancellation_requested("critical"));
        assert(!scheduler.complete("critical"));
        assert(scheduler.acknowledge_cancel("critical"));
        assert(!scheduler.cancellation_requested("critical"));
        const auto cancelled = scheduler.find("critical");
        assert(cancelled && cancelled->state == automindai::TaskState::Cancelled);
        assert(scheduler.cancel("low"));
        assert(!scheduler.cancel("low"));
        assert(!scheduler.complete("critical"));
        const auto cancellable = scheduler.take_next();
        assert(cancellable && cancellable->id == "cancel-on-restart");
        assert(scheduler.cancel("cancel-on-restart"));
        assert(scheduler.cancellation_requested("cancel-on-restart"));
        assert(scheduler.resume_task("paused"));
    }

    {
        automindai::Scheduler recovered(path);
        assert(recovered.load());
        const auto recovered_cancel = recovered.find("cancel-on-restart");
        assert(recovered_cancel && recovered_cancel->state == automindai::TaskState::Cancelled);
        const auto interrupted = recovered.take_next();
        assert(interrupted && interrupted->id == "paused");
        assert(interrupted->state == automindai::TaskState::Running);
        assert(interrupted->attempts == 1);
    }

    {
        automindai::Scheduler after_crash(path);
        assert(after_crash.load());
        const auto retried = after_crash.take_next();
        assert(retried && retried->id == "paused");
        assert(retried->state == automindai::TaskState::Running);
        assert(retried->attempts == 2);
        assert(after_crash.fail("paused"));
    }

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");

    const auto legacy_path = automindai::test_support::unique_temp_path("automindai_scheduler_legacy.state");
    auto legacy_backup = legacy_path;
    legacy_backup += ".legacy.bak";
    std::filesystem::remove(legacy_path);
    std::filesystem::remove(legacy_backup);
    {
        std::ofstream legacy(legacy_path);
        assert(legacy);
        legacy << "AUTOMINDAI_SCHEDULER_V1 8 1\n";
        legacy << std::quoted(std::string("legacy-task")) << ' '
               << std::quoted(std::string("preserve existing task")) << " 2 0 7 3\n";
    }
    {
        automindai::Scheduler migrated(legacy_path);
        assert(migrated.load());
        const auto restored = migrated.find("legacy-task");
        assert(restored && restored->state == automindai::TaskState::Pending);
        assert(restored->sequence == 7 && restored->attempts == 3);
        assert(migrated.is_paused());
        assert(std::filesystem::exists(legacy_backup));
    }
    std::filesystem::remove(legacy_path);
    std::filesystem::remove(legacy_backup);
    std::filesystem::remove(legacy_path.string() + "-wal");
    std::filesystem::remove(legacy_path.string() + "-shm");
    return 0;
}
