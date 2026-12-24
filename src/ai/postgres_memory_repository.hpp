#pragma once

#include "ai/memory_repository.hpp"

#include <memory>
#include <string>

namespace automind::ai {

struct PostgresMemoryRepositoryConfig {
    std::string host{"127.0.0.1"};
    int port{5432};
    std::string database{"automindai"};
    std::string user{"postgres"};
    std::string password;
    std::string ssl_root_cert;
    std::string application_name{"AutoMindAI"};
    int connect_timeout_seconds{5};
};

// libpq-backed repository. Each operation owns its connection and transaction;
// the adapter is safe to call concurrently and never logs connection secrets.
class PostgresMemoryRepository final : public IMemoryRepository {
public:
    explicit PostgresMemoryRepository(PostgresMemoryRepositoryConfig config);
    ~PostgresMemoryRepository() override;
    PostgresMemoryRepository(PostgresMemoryRepository&&) noexcept;
    PostgresMemoryRepository& operator=(PostgresMemoryRepository&&) noexcept;
    PostgresMemoryRepository(const PostgresMemoryRepository&) = delete;
    PostgresMemoryRepository& operator=(const PostgresMemoryRepository&) = delete;

    MemoryRepositoryResult migrate();
    MemoryRepositoryResult upsert(MemoryRecord record) override;
    MemoryRepositoryReadResult get(const std::string& memory_id) const override;
    MemoryRepositoryResult erase(const std::string& memory_id) override;
    MemoryRepositorySearchResult search_text(
        const std::string& query, std::size_t limit = 20) const override;
    MemoryRepositoryResult prune_expired(double now_utc_seconds) override;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace automind::ai
