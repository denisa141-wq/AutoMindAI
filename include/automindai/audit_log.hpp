#pragma once

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace automindai {

struct AuditEvent {
    std::string task_id;
    std::string actor;
    std::string agent_version;
    std::string action;
    std::vector<std::string> files;
    std::string diff_sha256;
    std::optional<std::string> approval_id;
    std::string result;
};

class AuditLog {
public:
    explicit AuditLog(std::filesystem::path database_file);

    // Appends one structured event. Existing records cannot be updated or
    // deleted through the database schema.
    [[nodiscard]] bool append(const AuditEvent& event);

private:
    std::filesystem::path database_file_;
    std::mutex mutex_;
};

} // namespace automindai
