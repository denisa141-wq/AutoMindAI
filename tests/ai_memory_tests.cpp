#include "ai/local_knowledge_store.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>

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

std::filesystem::path test_path(const std::string& name) {
    auto path = std::filesystem::temp_directory_path() / ("automindai-" + name + ".db");
    std::error_code ec;
    std::filesystem::remove(path, ec);
    return path;
}

KnowledgeRecord memory(std::string id, std::string title, std::string content) {
    KnowledgeRecord record;
    record.id = std::move(id);
    record.kind = RecordKind::Memory;
    record.title = std::move(title);
    record.content = std::move(content);
    record.tags = {"preference", "assistant"};
    record.source = "user-confirmed";
    record.created_utc = "2026-12-06T00:00:00Z";
    return record;
}

void persists_and_reloads() {
    const auto path = test_path("persist");
    {
        LocalKnowledgeStore store(path);
        CHECK(store.load().success);
        CHECK(store.upsert(memory("m1", "Answer style", "Use concise technical explanations")).success);
        CHECK(store.size() == 1);
    }
    {
        LocalKnowledgeStore store(path);
        CHECK(store.load().success);
        CHECK(store.size() == 1);
        const auto records = store.records();
        CHECK(records[0].id == "m1");
        CHECK(records[0].content == "Use concise technical explanations");
        CHECK(records[0].kind == RecordKind::Memory);
    }
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

void search_ranks_title_and_tags() {
    const auto path = test_path("search");
    LocalKnowledgeStore store(path);
    CHECK(store.load().success);
    CHECK(store.upsert(memory("m1", "Mercedes OM613 turbo", "Boost pressure diagnosis")).success);
    auto second = memory("k1", "General maintenance", "Routine inspection interval");
    second.kind = RecordKind::Knowledge;
    second.tags = {"maintenance"};
    CHECK(store.upsert(second).success);
    const auto hits = store.search("OM613 turbo", 5);
    CHECK(hits.size() == 1);
    CHECK(hits[0].record.id == "m1");
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

void upsert_and_delete() {
    const auto path = test_path("mutate");
    LocalKnowledgeStore store(path);
    CHECK(store.load().success);
    CHECK(store.upsert(memory("m1", "First", "One")).success);
    CHECK(store.upsert(memory("m1", "Updated", "Two")).success);
    CHECK(store.size() == 1);
    CHECK(store.records()[0].content == "Two");
    const auto updated_hits = store.search("Updated Two", 5);
    CHECK(updated_hits.size() == 1);
    CHECK(updated_hits[0].record.id == "m1");
    CHECK(store.erase("m1").success);
    CHECK(store.size() == 0);
    CHECK(store.search("Updated Two", 5).empty());
    CHECK(!store.erase("missing").success);
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

void invalid_records_rejected() {
    const auto path = test_path("invalid");
    LocalKnowledgeStore store(path);
    auto record = memory("", "Title", "Content");
    CHECK(!store.upsert(record).success);
    record.id = "valid";
    record.title.clear();
    CHECK(!store.upsert(record).success);
    CHECK(store.size() == 0);
}

void corrupt_store_is_not_silently_accepted() {
    const auto path = test_path("corrupt");
    {
        std::ofstream out(path, std::ios::binary);
        out << "not-a-valid-store";
    }
    LocalKnowledgeStore store(path);
    const auto result = store.load();
    CHECK(!result.success);
    CHECK(result.error.find("header") != std::string::npos);
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

void empty_path_rejected() {
    LocalKnowledgeStore store(std::filesystem::path{});
    CHECK(!store.load().success);
    CHECK(!store.save().success);
}

void empty_query_and_limit() {
    const auto path = test_path("query");
    LocalKnowledgeStore store(path);
    CHECK(store.load().success);
    CHECK(store.upsert(memory("m1", "Diagnostic memory", "OBD scan result")).success);
    CHECK(store.search("", 10).empty());
    CHECK(store.search("diagnostic", 0).empty());
    std::error_code ec;
    std::filesystem::remove(path, ec);
}
}

int main() {
    persists_and_reloads();
    search_ranks_title_and_tags();
    upsert_and_delete();
    invalid_records_rejected();
    corrupt_store_is_not_silently_accepted();
    empty_query_and_limit();
    empty_path_rejected();
    if (failures != 0) {
        std::cerr << failures << " memory tests failed\n";
        return 1;
    }
    std::cout << "All local memory tests passed\n";
    return 0;
}
