#include "ai/conversation_engine.hpp"

#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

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
    const auto root = std::filesystem::temp_directory_path() / "automindai-013-test";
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
    const auto root = std::filesystem::temp_directory_path() / "automindai-013-consent";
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

void memory_can_be_disabled_for_model_context() {
    const auto root = std::filesystem::temp_directory_path() / "automindai-013-disabled";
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
    if (failures != 0) {
        std::cerr << failures << " integration checks failed\n";
        return 1;
    }
    std::cout << "All AI memory integration tests passed\n";
    return 0;
}
