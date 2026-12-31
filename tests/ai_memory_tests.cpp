#include "ai/local_knowledge_store.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>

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

std::filesystem::path test_path(const std::string& name) {
    auto path = automindai::test_support::unique_temp_path("automindai-" + name + ".db");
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

void migration_handles_first_run_and_upgrade() {
    const auto root = automindai::test_support::unique_temp_path("automindai-migration-upgrade");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    const auto legacy = root / "old" / "data" / "memory.bin";
    const auto target = root / "new" / "data" / "memory.bin";
    {
        LocalKnowledgeStore source(legacy);
        CHECK(source.load().success);
        CHECK(source.upsert(memory("legacy-id", "Legacy preference", "Keep this data")).success);
    }
    CHECK(migrate_store_file(legacy, target).success);
    CHECK(std::filesystem::exists(legacy));
    {
        LocalKnowledgeStore migrated(target);
        CHECK(migrated.load().success);
        CHECK(migrated.size() == 1);
        CHECK(migrated.records()[0].id == "legacy-id");
    }
    CHECK(migrate_store_file(legacy, target).success);
    CHECK(std::filesystem::exists(legacy));
    std::filesystem::remove_all(root, ec);
}

void migration_never_overwrites_existing_target() {
    const auto root = automindai::test_support::unique_temp_path("automindai-migration-conflict");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    const auto legacy = root / "old.bin";
    const auto target = root / "new.bin";
    {
        LocalKnowledgeStore oldStore(legacy);
        CHECK(oldStore.load().success);
        CHECK(oldStore.upsert(memory("old", "Old", "Legacy")).success);
        LocalKnowledgeStore newStore(target);
        CHECK(newStore.load().success);
        CHECK(newStore.upsert(memory("new", "New", "Current")).success);
    }
    CHECK(migrate_store_file(legacy, target).success);
    LocalKnowledgeStore result(target);
    CHECK(result.load().success);
    CHECK(result.size() == 1);
    CHECK(result.records()[0].id == "new");
    CHECK(std::filesystem::exists(legacy));
    std::filesystem::remove_all(root, ec);
}

void migration_rejects_corrupt_legacy_and_preserves_source() {
    const auto root = automindai::test_support::unique_temp_path("automindai-migration-corrupt");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    const auto legacy = root / "old.bin";
    const auto target = root / "new.bin";
    std::filesystem::create_directories(root);
    { std::ofstream out(legacy, std::ios::binary); out << "broken-store"; }
    CHECK(!migrate_store_file(legacy, target).success);
    CHECK(std::filesystem::exists(legacy));
    CHECK(!std::filesystem::exists(target));
    CHECK(migrate_store_file(root / "missing.bin", target).success);
    CHECK(!std::filesystem::exists(target));
    std::filesystem::remove_all(root, ec);
}

void indexed_search_preserves_term_frequency_and_tag_ranking() {
    const auto path = test_path("indexed-search");
    LocalKnowledgeStore store(path);
    CHECK(store.load().success);

    auto frequent = memory("frequent", "General notes", "injector injector injector injector injector injector");
    frequent.tags = {"fuel-system"};
    CHECK(store.upsert(frequent).success);

    auto tagged = memory("tagged", "General notes", "Routine inspection");
    tagged.tags = {"injector"};
    CHECK(store.upsert(tagged).success);

    const auto hits = store.search("injector injector", 2);
    CHECK(hits.size() == 2);
    CHECK(hits[0].record.id == "frequent");
    CHECK(hits[1].record.id == "tagged");

    auto replacement = memory("frequent", "Updated injector", "single occurrence");
    CHECK(store.upsert(replacement).success);
    const auto updated = store.search("injector", 2);
    CHECK(updated.size() == 2);
    CHECK(updated[0].record.id == "frequent");
    std::error_code ec;
    std::filesystem::remove(path, ec);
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
    indexed_search_preserves_term_frequency_and_tag_ranking();
    migration_handles_first_run_and_upgrade();
    migration_never_overwrites_existing_target();
    migration_rejects_corrupt_legacy_and_preserves_source();
    empty_path_rejected();
    if (failures != 0) {
        std::cerr << failures << " memory tests failed\n";
        return 1;
    }
    std::cout << "All local memory tests passed\n";
    return 0;
}
