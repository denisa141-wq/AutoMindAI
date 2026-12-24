#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <utility>

namespace automind::ai {

// Structured personal-memory contract shared by local and remote repositories.
// Timestamps are Unix seconds; expires_at is absent for non-expiring records.
struct MemoryRecord {
    std::string memory_id;
    std::string content;
    std::string category{"general"};
    std::string source{"conversation"};
    double importance{0.5};
    double created_at{0.0};
    std::optional<double> expires_at;
    std::vector<std::string> tags;
    bool user_approved{false};
};

struct MemoryRepositoryResult {
    bool success{false};
    std::string error;
};

struct MemoryRepositoryReadResult {
    bool success{false};
    std::string error;
    std::optional<MemoryRecord> record;
};

struct MemoryRepositorySearchResult {
    bool success{false};
    std::string error;
    std::vector<MemoryRecord> records;
};

class IMemoryRepository {
public:
    virtual ~IMemoryRepository() = default;
    virtual MemoryRepositoryResult upsert(MemoryRecord record) = 0;
    virtual MemoryRepositoryReadResult get(const std::string& memory_id) const = 0;
    virtual MemoryRepositoryResult erase(const std::string& memory_id) = 0;
    virtual MemoryRepositorySearchResult search_text(
        const std::string& query, std::size_t limit = 20) const = 0;
    virtual MemoryRepositoryResult prune_expired(double now_utc_seconds) = 0;
};

struct MemoryRepositoryBinding {
    explicit MemoryRepositoryBinding(std::shared_ptr<IMemoryRepository> value)
        : repository(std::move(value)) {}
    std::shared_ptr<IMemoryRepository> repository;
};

// Shared validation contract for all C++ memory repository implementations.
// Returns an empty string when the record is valid.
std::string validate_memory_record(const MemoryRecord& record);

} // namespace automind::ai
