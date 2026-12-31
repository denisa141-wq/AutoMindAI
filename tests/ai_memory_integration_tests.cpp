#include "ai/conversation_engine.hpp"
#include "ai/memory_repository.hpp"

#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <unordered_map>
#include <string>
#include <utility>
#include <vector>

#include "test_temp_directory.hpp"
using namespace automind::ai;

namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (!value) {
        ++failures;
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
    }
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)


class FakeMemoryRepository final : public IMemoryRepository {
public:
    MemoryRepositoryResult upsert(MemoryRecord record) override {
        const auto error = validate_memory_record(record);
        if (!error.empty()) return {false, error};
        records[record.memory_id] = std::move(record);
        return {true, {}};
    }
    MemoryRepositoryReadResult get(const std::string& id) const override {
        const auto it = records.find(id);
        return {true, {}, it == records.end() ? std::optional<MemoryRecord>{}
                                              : std::optional<MemoryRecord>{it->second}};
    }
    MemoryRepositoryResult erase(const std::string& id) override {
        records.erase(id);
        return {true, {}};
    }
    MemoryRepositorySearchResult search_text(const std::string& query,
                                              std::size_t limit) const override {
        std::vector<MemoryRecord> found;
        for (const auto& [id, record] : records) {
            (void)id;
            if (query.empty() || record.content.find("preference") != std::string::npos ||
                record.content.find(query) != std::string::npos) {
                found.push_back(record);
                if (found.size() >= limit) break;
            }
        }
        return {true, {}, std::move(found)};
    }
    MemoryRepositoryResult prune_expired(double now) override {
        for (auto it = records.begin(); it != records.end();) {
            if (it->second.expires_at && *it->second.expires_at <= now) it = records.erase(it);
            else ++it;
        }
        return {true, {}};
    }
    std::unordered_map<std::string, MemoryRecord> records;
};

class FakeProvider final : public IModelProvider {
public:
    std::string_view id() const noexcept override { return "test-provider"; }
    GenerationResult generate(const std::vector<ChatMessage>& messages,
                              const GenerationOptions&) override {
        last_messages = messages;
        return {true, "test answer", {}};
    }
    std::vector<ChatMessage> last_messages;
};

KnowledgeRecord make_record(std::string id, RecordKind kind,
                            std::string title, std::string content) {
    KnowledgeRecord record;
    record.id = std::move(id);
    record.kind = kind;
    record.title = std::move(title);
    record.content = std::move(content);
    record.tags = {"test", "retrieval", "preference"};
    record.source = "explicit-test-fixture";
    record.created_utc = "2026-12-06T00:00:00Z";
    return record;
}

bool contains(const std::vector<ChatMessage>& messages, const std::string& value) {
    for (const auto& message : messages) {
        if (message.content.find(value) != std::string::npos) return true;
    }
    return false;
}

void integration_retrieves_memory_and_knowledge() {
    const auto root = automindai::test_support::unique_temp_path("automindai-013-test");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    auto memory = std::make_shared<LocalKnowledgeStore>(root / "memory.db");
    auto knowledge = std::make_shared<LocalKnowledgeStore>(root / "knowledge.db");
    CHECK(memory->load().success);
    CHECK(knowledge->load().success);
    CHECK(memory->upsert(make_record("m1", RecordKind::Memory,
        "Preferred explanation", "User prefers concise technical answers")).success);
    CHECK(knowledge->upsert(make_record("k1", RecordKind::Knowledge,
        "OBD diagnostic reference", "P0301 indicates cylinder one misfire")).success);

    auto provider = std::make_shared<FakeProvider>();
    ConversationSettings settings;
    settings.system_prompt = "Base system prompt";
    ConversationEngine engine(provider, settings, memory, knowledge);
    const auto result = engine.send("Explain diagnostic OBD P0301 briefly");
    CHECK(result.success);
    CHECK(contains(provider->last_messages, "Base system prompt"));
    CHECK(contains(provider->last_messages, "P0301 indicates cylinder one misfire"));
    CHECK(contains(provider->last_messages, "User prefers concise technical answers"));
    CHECK(engine.history().size() == 2);
    std::filesystem::remove_all(root, ec);
}

void consent_is_required_and_memory_can_be_deleted() {
    const auto root = automindai::test_support::unique_temp_path("automindai-013-consent");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    auto memory = std::make_shared<LocalKnowledgeStore>(root / "memory.db");
    CHECK(memory->load().success);
    auto provider = std::make_shared<FakeProvider>();
    ConversationEngine engine(provider, {}, memory, {});
    auto record = make_record("m2", RecordKind::Knowledge,
        "Preference", "Remember this preference");
    CHECK(!engine.remember(record, false).success);
    CHECK(memory->size() == 0);
    CHECK(engine.remember(record, true).success);
    CHECK(memory->size() == 1);
    CHECK(engine.forget("m2").success);
    CHECK(memory->size() == 0);
    std::filesystem::remove_all(root, ec);
}


void structured_repository_requires_consent_and_drives_context() {
    auto repository = std::make_shared<FakeMemoryRepository>();
    auto provider = std::make_shared<FakeProvider>();
    ConversationSettings settings;
    settings.system_prompt = "Structured memory test";
    ConversationEngine engine(provider, settings,
        MemoryRepositoryBinding{repository});

    MemoryRecord record;
    record.memory_id = "structured-1";
    record.content = "User prefers preference summaries in Russian";
    record.category = "preference";
    record.source = "conversation";
    record.importance = 0.9;
    record.created_at = 1764979200.0;
    record.tags = {"language", "response_style"};
    CHECK(!engine.remember(record, false).success);
    CHECK(repository->records.empty());

    CHECK(engine.remember(record, true).success);
    CHECK(repository->records.size() == 1);

    // Defend the model context even if a repository implementation returns
    // stale or malformed rows instead of filtering them itself.
    auto expired = record;
    expired.memory_id = "expired-1";
    expired.content = "preference expired marker";
    expired.created_at = 1.0;
    expired.expires_at = 2.0;
    repository->records[expired.memory_id] = expired;
    auto unapproved = record;
    unapproved.memory_id = "unapproved-1";
    unapproved.content = "preference unapproved marker";
    unapproved.user_approved = false;
    repository->records[unapproved.memory_id] = unapproved;

    CHECK(engine.send("Give a short answer").success);
    CHECK(contains(provider->last_messages, "User prefers preference summaries in Russian"));
    CHECK(!contains(provider->last_messages, "preference expired marker"));
    CHECK(!contains(provider->last_messages, "preference unapproved marker"));

    CHECK(engine.forget("structured-1").success);
    repository->records.erase("expired-1");
    repository->records.erase("unapproved-1");
    CHECK(repository->records.empty());
}

void structured_repository_rejects_invalid_expiry_and_unapproved_records() {
    MemoryRecord record;
    record.memory_id = "invalid-expiry";
    record.content = "Some personal fact";
    record.category = "general";
    record.source = "conversation";
    record.created_at = 100.0;
    record.expires_at = 100.0;
    record.user_approved = true;
    CHECK(!validate_memory_record(record).empty());
    record.expires_at = 200.0;
    record.user_approved = false;
    CHECK(!validate_memory_record(record).empty());
}

void structured_repository_accepts_russian_text_up_to_8000_characters() {
    MemoryRecord record;
    record.memory_id = "utf8-memory";
    record.category = "general";
    record.source = "conversation";
    record.created_at = 100.0;
    record.user_approved = true;
    for (int i = 0; i < 8000; ++i) record.content += "\xD1\x8F";
    CHECK(validate_memory_record(record).empty());
    record.content += "\xD1\x8F";
    CHECK(!validate_memory_record(record).empty());
    record.content = std::string("\xC0\xAF", 2);
    CHECK(!validate_memory_record(record).empty());
    record.content = std::string("valid\0invalid", 13);
    CHECK(!validate_memory_record(record).empty());
}

void memory_can_be_disabled_for_model_context() {
    const auto root = automindai::test_support::unique_temp_path("automindai-013-disabled");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    auto memory = std::make_shared<LocalKnowledgeStore>(root / "memory.db");
    CHECK(memory->load().success);
    CHECK(memory->upsert(make_record("m3", RecordKind::Memory,
        "Private preference", "Distinctive private marker")).success);
    auto provider = std::make_shared<FakeProvider>();
    ConversationSettings settings;
    settings.include_confirmed_memory = false;
    ConversationEngine engine(provider, settings, memory, {});
    CHECK(engine.send("Tell me about the distinctive private marker").success);
    CHECK(!contains(provider->last_messages, "Distinctive private marker"));
    std::filesystem::remove_all(root, ec);
}
}

int main() {
    integration_retrieves_memory_and_knowledge();
    consent_is_required_and_memory_can_be_deleted();
    memory_can_be_disabled_for_model_context();
    structured_repository_requires_consent_and_drives_context();
    structured_repository_rejects_invalid_expiry_and_unapproved_records();
    structured_repository_accepts_russian_text_up_to_8000_characters();
    if (failures != 0) {
        std::cerr << failures << " integration checks failed\n";
        return 1;
    }
    std::cout << "All AI memory integration tests passed\n";
    return 0;
}
