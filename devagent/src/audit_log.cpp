#include "automindai/audit_log.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <system_error>
#include <sqlite3.h>
#include <utility>

namespace automindai {
namespace {

bool execute(sqlite3* db, const char* sql) {
    char* message = nullptr;
    const int result = sqlite3_exec(db, sql, nullptr, nullptr, &message);
    sqlite3_free(message);
    return result == SQLITE_OK;
}

std::string json_escape(const std::string& value) {
    std::ostringstream output;
    for (const unsigned char character : value) {
        switch (character) {
        case '"': output << "\\\""; break;
        case '\\': output << "\\\\"; break;
        case '\b': output << "\\b"; break;
        case '\f': output << "\\f"; break;
        case '\n': output << "\\n"; break;
        case '\r': output << "\\r"; break;
        case '\t': output << "\\t"; break;
        default:
            if (character < 0x20U) {
                output << "\\u" << std::hex << std::setw(4)
                       << std::setfill('0') << static_cast<unsigned int>(character)
                       << std::dec;
            } else {
                output << static_cast<char>(character);
            }
        }
    }
    return output.str();
}

std::string encode_files(const std::vector<std::string>& files) {
    std::ostringstream output;
    output << '[';
    for (std::size_t index = 0; index < files.size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        output << '"' << json_escape(files[index]) << '"';
    }
    output << ']';
    return output.str();
}

std::string utc_timestamp() {
    const auto now = std::chrono::system_clock::now();
    const auto milliseconds =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()) % 1000;
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
#if defined(_WIN32)
    gmtime_s(&utc, &time);
#else
    gmtime_r(&time, &utc);
#endif
    std::ostringstream output;
    output << std::put_time(&utc, "%Y-%m-%dT%H:%M:%S")
           << '.' << std::setw(3) << std::setfill('0')
           << milliseconds.count() << 'Z';
    return output.str();
}

bool bind_text(sqlite3_stmt* statement, const int index,
               const std::string& value) {
    return sqlite3_bind_text(statement, index, value.c_str(),
                             static_cast<int>(value.size()),
                             SQLITE_TRANSIENT) == SQLITE_OK;
}

} // namespace

AuditLog::AuditLog(std::filesystem::path database_file)
    : database_file_(std::move(database_file)) {}

bool AuditLog::append(const AuditEvent& event) {
    if (database_file_.empty() || event.task_id.empty() || event.actor.empty() ||
        event.agent_version.empty() || event.action.empty() || event.result.empty()) {
        return false;
    }

    std::lock_guard lock(mutex_);
    std::error_code error;
    const auto parent = database_file_.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, error);
        if (error) {
            return false;
        }
    }

    sqlite3* database = nullptr;
    if (sqlite3_open_v2(database_file_.string().c_str(), &database,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE |
                            SQLITE_OPEN_FULLMUTEX,
                        nullptr) != SQLITE_OK) {
        sqlite3_close(database);
        return false;
    }

    sqlite3_busy_timeout(database, 5000);
    bool ok = execute(database, "PRAGMA journal_mode=WAL;") &&
              execute(database, "PRAGMA synchronous=FULL;") &&
              execute(database,
                  "CREATE TABLE IF NOT EXISTS audit_events("
                  "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                  "timestamp_utc TEXT NOT NULL,"
                  "task_id TEXT NOT NULL,"
                  "actor TEXT NOT NULL,"
                  "agent_version TEXT NOT NULL,"
                  "action TEXT NOT NULL,"
                  "files_json TEXT NOT NULL,"
                  "diff_sha256 TEXT NOT NULL,"
                  "approval_id TEXT,"
                  "result TEXT NOT NULL);") &&
              execute(database,
                  "CREATE TRIGGER IF NOT EXISTS audit_events_no_update "
                  "BEFORE UPDATE ON audit_events "
                  "BEGIN SELECT RAISE(ABORT,'audit log is append-only'); END;") &&
              execute(database,
                  "CREATE TRIGGER IF NOT EXISTS audit_events_no_delete "
                  "BEFORE DELETE ON audit_events "
                  "BEGIN SELECT RAISE(ABORT,'audit log is append-only'); END;");

    if (ok) {
        ok = execute(database, "BEGIN IMMEDIATE;");
    }

    sqlite3_stmt* statement = nullptr;
    if (ok) {
        ok = sqlite3_prepare_v2(
            database,
            "INSERT INTO audit_events(timestamp_utc,task_id,actor,agent_version,"
            "action,files_json,diff_sha256,approval_id,result) "
            "VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9);",
            -1, &statement, nullptr) == SQLITE_OK;
    }

    if (ok) {
        const std::string timestamp = utc_timestamp();
        const std::string files = encode_files(event.files);
        ok = bind_text(statement, 1, timestamp) &&
             bind_text(statement, 2, event.task_id) &&
             bind_text(statement, 3, event.actor) &&
             bind_text(statement, 4, event.agent_version) &&
             bind_text(statement, 5, event.action) &&
             bind_text(statement, 6, files) &&
             bind_text(statement, 7, event.diff_sha256) &&
             bind_text(statement, 9, event.result);
        if (ok) {
            if (event.approval_id) {
                ok = bind_text(statement, 8, *event.approval_id);
            } else {
                ok = sqlite3_bind_null(statement, 8) == SQLITE_OK;
            }
        }
        if (ok) {
            ok = sqlite3_step(statement) == SQLITE_DONE;
        }
    }

    sqlite3_finalize(statement);
    if (ok) {
        ok = execute(database, "COMMIT;");
    }
    if (!ok) {
        (void)execute(database, "ROLLBACK;");
    }
    sqlite3_close(database);
    return ok;
}

} // namespace automindai
