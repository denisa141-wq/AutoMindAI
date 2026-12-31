#include "automindai/audit_log.hpp"

#include "test_temp_directory.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <filesystem>
#include <sqlite3.h>
#include <string>

int main() {
    const auto path = automindai::test_support::unique_temp_path("automindai_audit_log_tests.sqlite");
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");

    automindai::AuditLog log(path);
    assert(!log.append({"task-1", "agent", "0.1.0", "", {}, "", std::nullopt, "ok"}));

    const automindai::AuditEvent event{
        "task-1", "runtime", "0.1.0", "file_change",
        {"src/main.cpp", "docs/quote\"name.md"},
        "0123456789abcdef", std::string("approval-7"), "success"
    };
    assert(log.append(event));

    sqlite3* database = nullptr;
    assert(sqlite3_open(path.string().c_str(), &database) == SQLITE_OK);
    sqlite3_stmt* statement = nullptr;
    assert(sqlite3_prepare_v2(
        database,
        "SELECT timestamp_utc,task_id,files_json,approval_id,result "
        "FROM audit_events;",
        -1, &statement, nullptr) == SQLITE_OK);
    assert(sqlite3_step(statement) == SQLITE_ROW);

    const auto* timestamp =
        reinterpret_cast<const char*>(sqlite3_column_text(statement, 0));
    const auto* task_id =
        reinterpret_cast<const char*>(sqlite3_column_text(statement, 1));
    const auto* files =
        reinterpret_cast<const char*>(sqlite3_column_text(statement, 2));
    const auto* approval =
        reinterpret_cast<const char*>(sqlite3_column_text(statement, 3));
    const auto* result =
        reinterpret_cast<const char*>(sqlite3_column_text(statement, 4));
    assert(timestamp && std::string(timestamp).size() == 24);
    assert(timestamp[23] == 'Z');
    assert(task_id && std::string(task_id) == "task-1");
    assert(files && std::string(files) ==
        "[\"src/main.cpp\",\"docs/quote\\\"name.md\"]");
    assert(approval && std::string(approval) == "approval-7");
    assert(result && std::string(result) == "success");
    sqlite3_finalize(statement);

    assert(sqlite3_exec(database,
        "UPDATE audit_events SET result='tampered' WHERE task_id='task-1';",
        nullptr, nullptr, nullptr) != SQLITE_OK);
    assert(sqlite3_exec(database,
        "DELETE FROM audit_events WHERE task_id='task-1';",
        nullptr, nullptr, nullptr) != SQLITE_OK);

    assert(sqlite3_prepare_v2(database,
        "SELECT COUNT(*) FROM audit_events;", -1, &statement, nullptr) == SQLITE_OK);
    assert(sqlite3_step(statement) == SQLITE_ROW);
    assert(sqlite3_column_int(statement, 0) == 1);
    sqlite3_finalize(statement);
    assert(sqlite3_close(database) == SQLITE_OK);

    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    return 0;
}
