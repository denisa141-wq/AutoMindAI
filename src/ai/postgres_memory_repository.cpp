#include "ai/postgres_memory_repository.hpp"

#include <libpq-fe.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace automind::ai {
namespace {

struct ConnectionDeleter { void operator()(PGconn* p) const noexcept { if (p) PQfinish(p); } };
struct ResultDeleter { void operator()(PGresult* p) const noexcept { if (p) PQclear(p); } };
using ConnectionPtr = std::unique_ptr<PGconn, ConnectionDeleter>;
using ResultPtr = std::unique_ptr<PGresult, ResultDeleter>;

MemoryRepositoryResult failure(std::string message) { return {false, std::move(message)}; }
MemoryRepositoryResult success() { return {true, {}}; }

bool loopback_host(std::string host) {
    std::transform(host.begin(), host.end(), host.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    // An empty host preserves libpq's default local socket/loopback behavior.
    if (host.empty() || host == "localhost" || host == "::1" || host == "[::1]") return true;

    // Accept only a syntactically valid IPv4 address in 127.0.0.0/8.
    // Prefix matching (for example, "127.attacker.example") is unsafe because
    // it could incorrectly disable TLS for a remotely resolved hostname.
    std::size_t offset = 0;
    unsigned int octets[4]{};
    for (std::size_t part = 0; part < 4; ++part) {
        if (offset >= host.size()) return false;
        const std::size_t start = offset;
        unsigned int value = 0;
        while (offset < host.size() && host[offset] >= '0' && host[offset] <= '9') {
            value = value * 10U + static_cast<unsigned int>(host[offset] - '0');
            if (value > 255U) return false;
            ++offset;
        }
        if (offset == start || (offset - start > 1 && host[start] == '0')) return false;
        octets[part] = value;
        if (part < 3) {
            if (offset >= host.size() || host[offset] != '.') return false;
            ++offset;
        }
    }
    return offset == host.size() && octets[0] == 127U;
}

bool valid_memory_id(const std::string& value) {
    if (value.empty() || value.size() > 64) return false;
    for (const unsigned char ch : value) {
        const bool lower = ch >= 'a' && ch <= 'z';
        const bool upper = ch >= 'A' && ch <= 'Z';
        const bool digit = ch >= '0' && ch <= '9';
        if (!lower && !upper && !digit && ch != '_' && ch != '-') return false;
    }
    return true;
}

std::string sql_error(PGresult* result) {
    const char* state = result ? PQresultErrorField(result, PG_DIAG_SQLSTATE) : nullptr;
    return state ? std::string("PostgreSQL operation failed (SQLSTATE ") + state + ")" :
                   "PostgreSQL operation failed";
}

std::string connect_error() { return "PostgreSQL connection failed; verify endpoint and credentials"; }

bool parse_number(const char* raw, double& value) {
    if (!raw || !*raw) return false;
    char* end = nullptr;
    value = std::strtod(raw, &end);
    return end && *end == '\0' && std::isfinite(value);
}

std::string json_tags(const std::vector<std::string>& tags) {
    std::string out = "[";
    for (std::size_t i = 0; i < tags.size(); ++i) {
        if (i) out += ',';
        out += '"';
        out += tags[i]; // validate_memory_record restricts tags to safe ASCII tokens.
        out += '"';
    }
    out += ']';
    return out;
}

bool parse_tags(std::string_view json, std::vector<std::string>& tags) {
    std::size_t i = 0;
    auto ws = [&] { while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) ++i; };
    ws();
    if (i >= json.size() || json[i++] != '[') return false;
    ws();
    if (i < json.size() && json[i] == ']') { ++i; ws(); return i == json.size(); }
    while (i < json.size()) {
        ws();
        if (i >= json.size() || json[i++] != '"') return false;
        const auto start = i;
        while (i < json.size() && json[i] != '"') {
            const unsigned char c = static_cast<unsigned char>(json[i]);
            if (c < 0x20U || c == '\\') return false;
            ++i;
        }
        if (i >= json.size()) return false;
        std::string tag(json.substr(start, i - start));
        ++i;
        tags.push_back(std::move(tag));
        if (tags.size() > 32) return false;
        ws();
        if (i < json.size() && json[i] == ']') { ++i; ws(); return i == json.size(); }
        if (i >= json.size() || json[i++] != ',') return false;
    }
    return false;
}

std::optional<MemoryRecord> decode_record(PGresult* result, int row, std::string& error) {
    MemoryRecord record;
    record.memory_id = PQgetvalue(result, row, 0);
    record.content = PQgetvalue(result, row, 1);
    record.category = PQgetvalue(result, row, 2);
    record.source = PQgetvalue(result, row, 3);
    if (!parse_number(PQgetvalue(result, row, 4), record.importance) ||
        !parse_number(PQgetvalue(result, row, 5), record.created_at)) {
        error = "PostgreSQL returned an invalid numeric memory field";
        return std::nullopt;
    }
    if (!PQgetisnull(result, row, 6)) {
        double expiry = 0.0;
        if (!parse_number(PQgetvalue(result, row, 6), expiry)) {
            error = "PostgreSQL returned an invalid expiry timestamp";
            return std::nullopt;
        }
        record.expires_at = expiry;
    }
    if (!parse_tags(PQgetvalue(result, row, 7), record.tags)) {
        error = "PostgreSQL returned invalid memory tags";
        return std::nullopt;
    }
    record.user_approved = std::string_view(PQgetvalue(result, row, 8)) == "t";
    error = validate_memory_record(record);
    if (!error.empty()) return std::nullopt;
    return record;
}

class Transaction {
public:
    explicit Transaction(PGconn* connection) : connection_(connection) {
        ResultPtr result(PQexec(connection_, "BEGIN"));
        if (!result || PQresultStatus(result.get()) != PGRES_COMMAND_OK)
            throw std::runtime_error(result ? sql_error(result.get()) : "PostgreSQL transaction start failed");
    }
    ~Transaction() {
        if (!committed_) {
            ResultPtr ignored(PQexec(connection_, "ROLLBACK"));
        }
    }
    void commit() {
        ResultPtr result(PQexec(connection_, "COMMIT"));
        if (!result || PQresultStatus(result.get()) != PGRES_COMMAND_OK)
            throw std::runtime_error(result ? sql_error(result.get()) : "PostgreSQL commit failed");
        committed_ = true;
    }
private:
    PGconn* connection_;
    bool committed_{false};
};

} // namespace

class PostgresMemoryRepository::Impl {
public:
    explicit Impl(PostgresMemoryRepositoryConfig value) : config(std::move(value)) {
        if (config.port < 1 || config.port > 65535 ||
            config.connect_timeout_seconds < 1 || config.connect_timeout_seconds > 30 ||
            config.database.empty() || config.user.empty() || config.application_name.empty())
            throw std::invalid_argument("Invalid PostgreSQL repository configuration");
        if (!loopback_host(config.host) && config.ssl_root_cert.empty())
            throw std::invalid_argument("Remote PostgreSQL connections require a trusted ssl_root_cert");
    }

    ConnectionPtr connect() const {
        const bool local = loopback_host(config.host);
        const std::string sslmode = local ? "disable" : "verify-full";
        std::vector<std::string> keys{"host", "port", "dbname", "user", "password",
            "connect_timeout", "application_name", "sslmode"};
        std::vector<std::string> values{config.host, std::to_string(config.port),
            config.database, config.user, config.password,
            std::to_string(config.connect_timeout_seconds), config.application_name, sslmode};
        if (!config.ssl_root_cert.empty()) {
            keys.push_back("sslrootcert");
            values.push_back(config.ssl_root_cert);
        }
        std::vector<const char*> key_ptrs, value_ptrs;
        for (const auto& value : keys) key_ptrs.push_back(value.c_str());
        for (const auto& value : values) value_ptrs.push_back(value.c_str());
        key_ptrs.push_back(nullptr);
        value_ptrs.push_back(nullptr);
        ConnectionPtr connection(PQconnectdbParams(key_ptrs.data(), value_ptrs.data(), 0));
        if (!connection || PQstatus(connection.get()) != CONNECTION_OK)
            throw std::runtime_error(connect_error());
        return connection;
    }

    ResultPtr params(PGconn* connection, const char* sql,
                     const std::vector<std::optional<std::string>>& values,
                     ExecStatusType expected) const {
        std::vector<const char*> pointers;
        pointers.reserve(values.size());
        for (const auto& value : values) pointers.push_back(value ? value->c_str() : nullptr);
        ResultPtr result(PQexecParams(connection, sql, static_cast<int>(pointers.size()),
            nullptr, pointers.data(), nullptr, nullptr, 0));
        if (!result || PQresultStatus(result.get()) != expected)
            throw std::runtime_error(result ? sql_error(result.get()) : "PostgreSQL query failed");
        return result;
    }

    PostgresMemoryRepositoryConfig config;
};

PostgresMemoryRepository::PostgresMemoryRepository(PostgresMemoryRepositoryConfig config)
    : impl_(std::make_unique<Impl>(std::move(config))) {}
PostgresMemoryRepository::~PostgresMemoryRepository() = default;
PostgresMemoryRepository::PostgresMemoryRepository(PostgresMemoryRepository&&) noexcept = default;
PostgresMemoryRepository& PostgresMemoryRepository::operator=(PostgresMemoryRepository&&) noexcept = default;

MemoryRepositoryResult PostgresMemoryRepository::migrate() {
    try {
        auto connection = impl_->connect();
        Transaction transaction(connection.get());
        const char* statements[] = {
            "CREATE TABLE IF NOT EXISTS automindai_schema_migrations (version INTEGER PRIMARY KEY, applied_at TIMESTAMPTZ NOT NULL DEFAULT NOW())",
            "CREATE TABLE IF NOT EXISTS automindai_memories (memory_id VARCHAR(64) PRIMARY KEY, content VARCHAR(8000) NOT NULL, category VARCHAR(48) NOT NULL, source VARCHAR(48) NOT NULL, importance DOUBLE PRECISION NOT NULL CHECK (importance BETWEEN 0 AND 1), created_at DOUBLE PRECISION NOT NULL CHECK (created_at >= 0), expires_at DOUBLE PRECISION, tags JSONB NOT NULL DEFAULT '[]'::jsonb, user_approved BOOLEAN NOT NULL DEFAULT FALSE, CHECK (expires_at IS NULL OR expires_at > created_at))",
            "CREATE INDEX IF NOT EXISTS idx_automindai_memories_expiry ON automindai_memories(expires_at)",
            "CREATE INDEX IF NOT EXISTS idx_automindai_memories_importance_created ON automindai_memories(importance DESC, created_at DESC)",
            "CREATE TABLE IF NOT EXISTS automindai_memory_index_outbox (event_id BIGSERIAL PRIMARY KEY, memory_id VARCHAR(64) NOT NULL, operation VARCHAR(8) NOT NULL CHECK (operation IN ('upsert','delete')), created_at TIMESTAMPTZ NOT NULL DEFAULT NOW(), available_at TIMESTAMPTZ NOT NULL DEFAULT NOW(), locked_until TIMESTAMPTZ, attempts INTEGER NOT NULL DEFAULT 0 CHECK (attempts >= 0), processed_at TIMESTAMPTZ, last_error VARCHAR(160))",
            "CREATE INDEX IF NOT EXISTS idx_automindai_memory_index_outbox_pending ON automindai_memory_index_outbox(available_at,event_id) WHERE processed_at IS NULL",
            "INSERT INTO automindai_schema_migrations(version) VALUES (1),(2) ON CONFLICT(version) DO NOTHING"
        };
        for (const char* sql : statements) {
            ResultPtr result(PQexec(connection.get(), sql));
            if (!result || PQresultStatus(result.get()) != PGRES_COMMAND_OK)
                throw std::runtime_error(result ? sql_error(result.get()) : "PostgreSQL migration failed");
        }
        transaction.commit();
        return success();
    } catch (const std::exception& error) { return failure(error.what()); }
    catch (...) { return failure("PostgreSQL migration failed"); }
}

MemoryRepositoryResult PostgresMemoryRepository::upsert(MemoryRecord record) {
    const auto validation = validate_memory_record(record);
    if (!validation.empty()) return failure(validation);
    try {
        auto connection = impl_->connect();
        Transaction transaction(connection.get());
        const auto tags = json_tags(record.tags);
        const auto expiry = record.expires_at ? std::optional<std::string>(std::to_string(*record.expires_at)) : std::nullopt;
        impl_->params(connection.get(),
            "INSERT INTO automindai_memories(memory_id,content,category,source,importance,created_at,expires_at,tags,user_approved) VALUES($1,$2,$3,$4,$5,$6,$7,$8::jsonb,$9) ON CONFLICT(memory_id) DO UPDATE SET content=EXCLUDED.content,category=EXCLUDED.category,source=EXCLUDED.source,importance=EXCLUDED.importance,created_at=EXCLUDED.created_at,expires_at=EXCLUDED.expires_at,tags=EXCLUDED.tags,user_approved=EXCLUDED.user_approved",
            {record.memory_id, record.content, record.category, record.source,
             std::to_string(record.importance), std::to_string(record.created_at), expiry,
             tags, std::string("true")}, PGRES_COMMAND_OK);
        impl_->params(connection.get(),
            "INSERT INTO automindai_memory_index_outbox(memory_id,operation) VALUES($1,'upsert')",
            {record.memory_id}, PGRES_COMMAND_OK);
        transaction.commit();
        return success();
    } catch (const std::exception& error) { return failure(error.what()); }
    catch (...) { return failure("PostgreSQL memory upsert failed"); }
}

MemoryRepositoryReadResult PostgresMemoryRepository::get(const std::string& memory_id) const {
    if (!valid_memory_id(memory_id))
        return {false, "Invalid memory id", std::nullopt};
    try {
        auto connection = impl_->connect();
        auto result = impl_->params(connection.get(),
            "SELECT memory_id,content,category,source,importance,created_at,expires_at,tags::text,user_approved FROM automindai_memories WHERE memory_id=$1",
            {memory_id}, PGRES_TUPLES_OK);
        if (PQntuples(result.get()) == 0) return {true, {}, std::nullopt};
        std::string error;
        auto record = decode_record(result.get(), 0, error);
        return record ? MemoryRepositoryReadResult{true, {}, std::move(record)} :
                        MemoryRepositoryReadResult{false, std::move(error), std::nullopt};
    } catch (const std::exception& error) { return {false, error.what(), std::nullopt}; }
    catch (...) { return {false, "PostgreSQL memory read failed", std::nullopt}; }
}

MemoryRepositoryResult PostgresMemoryRepository::erase(const std::string& memory_id) {
    if (!valid_memory_id(memory_id))
        return failure("Invalid memory id");
    try {
        auto connection = impl_->connect();
        Transaction transaction(connection.get());
        impl_->params(connection.get(), "DELETE FROM automindai_memories WHERE memory_id=$1",
            {memory_id}, PGRES_COMMAND_OK);
        impl_->params(connection.get(),
            "INSERT INTO automindai_memory_index_outbox(memory_id,operation) VALUES($1,'delete')",
            {memory_id}, PGRES_COMMAND_OK);
        transaction.commit();
        return success();
    } catch (const std::exception& error) { return failure(error.what()); }
    catch (...) { return failure("PostgreSQL memory delete failed"); }
}

MemoryRepositorySearchResult PostgresMemoryRepository::search_text(
    const std::string& query, std::size_t limit) const {
    if (query.empty() || limit == 0) return {true, {}, {}};
    if (query.size() > 4096 || query.find('\0') != std::string::npos)
        return {false, "Memory search query is invalid or exceeds 4096 bytes", {}};
    limit = std::min<std::size_t>(limit, 100);
    std::string escaped;
    escaped.reserve(query.size());
    for (char c : query) {
        if (c == '!' || c == '%' || c == '_') escaped += '!';
        escaped += c;
    }
    try {
        auto connection = impl_->connect();
        auto result = impl_->params(connection.get(),
            "SELECT memory_id,content,category,source,importance,created_at,expires_at,tags::text,user_approved FROM automindai_memories WHERE (expires_at IS NULL OR expires_at>$1) AND user_approved=TRUE AND content ILIKE $2 ESCAPE '!' ORDER BY importance DESC,created_at DESC LIMIT $3",
            {std::to_string(static_cast<double>(std::time(nullptr))),
             std::string("%") + escaped + "%", std::to_string(limit)}, PGRES_TUPLES_OK);
        std::vector<MemoryRecord> records;
        records.reserve(static_cast<std::size_t>(PQntuples(result.get())));
        for (int row = 0; row < PQntuples(result.get()); ++row) {
            std::string error;
            auto record = decode_record(result.get(), row, error);
            if (!record) return {false, std::move(error), {}};
            records.push_back(std::move(*record));
        }
        return {true, {}, std::move(records)};
    } catch (const std::exception& error) { return {false, error.what(), {}}; }
    catch (...) { return {false, "PostgreSQL memory search failed", {}}; }
}

MemoryRepositoryResult PostgresMemoryRepository::prune_expired(double now_utc_seconds) {
    if (!std::isfinite(now_utc_seconds) || now_utc_seconds < 0.0)
        return failure("Invalid expiry cleanup timestamp");
    try {
        auto connection = impl_->connect();
        Transaction transaction(connection.get());
        auto removed = impl_->params(connection.get(),
            "DELETE FROM automindai_memories WHERE expires_at IS NOT NULL AND expires_at<=$1 RETURNING memory_id",
            {std::to_string(now_utc_seconds)}, PGRES_TUPLES_OK);
        for (int row = 0; row < PQntuples(removed.get()); ++row) {
            const std::string id = PQgetvalue(removed.get(), row, 0);
            impl_->params(connection.get(),
                "INSERT INTO automindai_memory_index_outbox(memory_id,operation) VALUES($1,'delete')",
                {id}, PGRES_COMMAND_OK);
        }
        transaction.commit();
        return success();
    } catch (const std::exception& error) { return failure(error.what()); }
    catch (...) { return failure("PostgreSQL expiry cleanup failed"); }
}

} // namespace automind::ai
