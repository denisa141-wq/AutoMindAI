#include "ai/postgres_memory_repository.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <stdexcept>
#include <thread>
#include <vector>
#include <utility>

using namespace automind::ai;

namespace {
std::string env(const char* name, const char* fallback = "") {
    const char* value = std::getenv(name);
    return value ? value : fallback;
}
bool check(bool value, const char* message) {
    if (!value) std::cerr << "FAIL: " << message << '\n';
    return value;
}
}

int main() {
    PostgresMemoryRepositoryConfig config;
    config.host = env("PGHOST", "127.0.0.1");
    config.port = std::atoi(env("PGPORT", "5432").c_str());
    config.database = env("PGDATABASE", "automindai");
    config.user = env("PGUSER", "postgres");
    config.password = env("PGPASSWORD");
    config.ssl_root_cert = env("PGSSLROOTCERT");
    bool remote_without_ca_rejected = false;
    auto remote_config = config;
    remote_config.host = "db.example.invalid";
    remote_config.ssl_root_cert.clear();
    try {
        PostgresMemoryRepository remote_repository(std::move(remote_config));
        (void)remote_repository;
    } catch (const std::invalid_argument&) {
        remote_without_ca_rejected = true;
    }
    if (!check(remote_without_ca_rejected, "require trusted CA for remote database connections"))
        return 1;

    bool malformed_loopback_rejected = false;
    auto malformed_loopback = config;
    malformed_loopback.host = "127.attacker.example";
    malformed_loopback.ssl_root_cert.clear();
    try {
        PostgresMemoryRepository rejected(std::move(malformed_loopback));
        (void)rejected;
    } catch (const std::invalid_argument&) {
        malformed_loopback_rejected = true;
    }
    if (!check(malformed_loopback_rejected, "reject malformed 127-prefixed remote hostname"))
        return 1;

    bool ambiguous_ipv4_rejected = false;
    auto ambiguous_ipv4 = config;
    ambiguous_ipv4.host = "0127.0.0.1";
    ambiguous_ipv4.ssl_root_cert.clear();
    try {
        PostgresMemoryRepository rejected(std::move(ambiguous_ipv4));
        (void)rejected;
    } catch (const std::invalid_argument&) {
        ambiguous_ipv4_rejected = true;
    }
    if (!check(ambiguous_ipv4_rejected, "reject ambiguous leading-zero IPv4 octets"))
        return 1;

    bool default_local_host_accepted = true;
    try {
        auto default_local = config;
        default_local.host.clear();
        default_local.ssl_root_cert.clear();
        PostgresMemoryRepository accepted(std::move(default_local));
        (void)accepted;
    } catch (...) {
        default_local_host_accepted = false;
    }
    if (!check(default_local_host_accepted, "preserve libpq default local host behavior"))
        return 1;

    bool valid_loopback_accepted = true;
    try {
        auto valid_loopback = config;
        valid_loopback.host = "127.0.0.1";
        valid_loopback.ssl_root_cert.clear();
        PostgresMemoryRepository accepted(std::move(valid_loopback));
        (void)accepted;
    } catch (...) {
        valid_loopback_accepted = false;
    }
    if (!check(valid_loopback_accepted, "allow valid 127.0.0.1 loopback without TLS"))
        return 1;

    PostgresMemoryRepository repository(config);

    const auto migrated = repository.migrate();
    if (!check(migrated.success, "schema migration")) {
        std::cerr << migrated.error << '\n';
        return 1;
    }

    const auto stamp = std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const auto suffix = std::to_string(static_cast<long long>(stamp * 1000000.0));
    MemoryRecord record;
    record.memory_id = "cpp-ci-" + suffix;
    record.content = "AutoMindAI C++ PostgreSQL integration memory";
    record.category = "ci";
    record.source = "integration";
    record.importance = 0.8;
    record.created_at = stamp;
    record.tags = {"cpp", "integration"};
    record.user_approved = true;

    bool ok = true;
    ok &= check(repository.upsert(record).success, "insert approved memory");
    const auto loaded = repository.get(record.memory_id);
    ok &= check(loaded.success && loaded.record.has_value(), "read memory");
    if (loaded.record) {
        ok &= check(loaded.record->content == record.content, "content round trip");
        ok &= check(loaded.record->tags == record.tags, "tag round trip");
        ok &= check(loaded.record->user_approved, "approval round trip");
    }
    const auto found = repository.search_text("PostgreSQL integration memory", 10);
    bool matched = false;
    for (const auto& item : found.records) if (item.memory_id == record.memory_id) matched = true;
    ok &= check(found.success && matched, "parameterized text search");

    auto denied = record;
    denied.memory_id += "-denied";
    denied.user_approved = false;
    ok &= check(!repository.upsert(denied).success, "reject unapproved memory");

    auto expired = record;
    expired.memory_id += "-expired";
    expired.created_at = stamp - 20.0;
    expired.expires_at = stamp - 10.0;
    expired.content = "expired integration marker";
    ok &= check(repository.upsert(expired).success, "insert expiring memory");
    ok &= check(repository.prune_expired(stamp).success, "prune expired memory");
    const auto expired_read = repository.get(expired.memory_id);
    ok &= check(expired_read.success && !expired_read.record, "expired memory removed");

    std::vector<std::thread> writers;
    std::vector<int> results(4, 0);
    for (std::size_t i = 0; i < results.size(); ++i) {
        writers.emplace_back([&, i] {
            auto concurrent = record;
            concurrent.memory_id += "-thread-" + std::to_string(i);
            results[i] = repository.upsert(std::move(concurrent)).success ? 1 : 0;
        });
    }
    for (auto& writer : writers) writer.join();
    for (int result : results) ok &= check(result, "concurrent independent connections");

    ok &= check(repository.erase(record.memory_id).success, "delete memory");
    for (std::size_t i = 0; i < results.size(); ++i)
        repository.erase(record.memory_id + "-thread-" + std::to_string(i));

    if (!ok) return 1;
    std::cout << "PostgreSQL C++ repository integration passed\n";
    return 0;
}
