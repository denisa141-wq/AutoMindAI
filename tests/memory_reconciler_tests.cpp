#include "ai/memory_reconciler.hpp"

#include <filesystem>
#include <iostream>
#include <string>

#include "test_temp_directory.hpp"
using namespace automind::ai;
namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (!value) { ++failures; std::cerr << "FAIL line " << line << ": " << expression << '\n'; }
}
#define CHECK(x) check(static_cast<bool>(x), #x, __LINE__)

KnowledgeRecord memory(std::string id, std::string content) {
    KnowledgeRecord r;
    r.id = std::move(id); r.kind = RecordKind::Memory;
    r.title = "Preference"; r.content = std::move(content);
    r.tags = {"user-approved"}; r.source = "test";
    r.created_utc = "2026-12-06T00:00:00Z";
    return r;
}

void detects_duplicates_without_mutation() {
    const auto base = automindai::test_support::unique_temp_path("automindai-015-dup");
    std::error_code ec; std::filesystem::remove(base, ec);
    LocalKnowledgeStore store(base);
    CHECK(store.load().success);
    CHECK(store.upsert(memory("m1", "I prefer concise technical answers")).success);
    MemoryReconciler reconciler;
    MemoryCandidate candidate{"Preference", "I prefer concise technical answers", "source"};
    const auto proposal = reconciler.propose(candidate, store, "m2", "2026-12-06T01:00:00Z");
    CHECK(proposal.kind == MemoryChangeKind::Duplicate);
    CHECK(store.size() == 1);
    std::filesystem::remove(base, ec);
}

void update_requires_approval_and_preserves_history() {
    const auto base = automindai::test_support::unique_temp_path("automindai-015-update.db");
    const auto history_path = automindai::test_support::unique_temp_path("automindai-015-history.log");
    std::error_code ec; std::filesystem::remove(base, ec); std::filesystem::remove(history_path, ec);
    LocalKnowledgeStore store(base);
    CHECK(store.load().success);
    CHECK(store.upsert(memory("m1", "I prefer concise technical answers")).success);
    MemoryCandidate candidate{"Preference", "I prefer concise technical answers in Russian", "source"};
    MemoryReconciler reconciler(0.98, 0.35);
    auto proposal = reconciler.propose(candidate, store, "new-id", "2026-12-06T01:00:00Z");
    CHECK(proposal.kind == MemoryChangeKind::Update);
    MemoryRevisionJournal journal(history_path);
    CHECK(!reconciler.commit(proposal, store, journal, false, "2026-12-06T02:00:00Z").success);
    CHECK(store.records()[0].content == "I prefer concise technical answers");
    CHECK(reconciler.commit(proposal, store, journal, true, "2026-12-06T02:00:00Z").success);
    CHECK(store.records()[0].content == candidate.content);
    std::string error;
    const auto revisions = journal.read_all(error);
    CHECK(error.empty());
    CHECK(revisions.size() == 1);
    CHECK(revisions[0].before_content == "I prefer concise technical answers");
    CHECK(revisions[0].after_content == candidate.content);
    std::filesystem::remove(base, ec); std::filesystem::remove(history_path, ec);
}

void rejects_stale_proposals() {
    const auto base = automindai::test_support::unique_temp_path("automindai-015-stale.db");
    const auto history_path = automindai::test_support::unique_temp_path("automindai-015-stale.log");
    std::error_code ec; std::filesystem::remove(base, ec); std::filesystem::remove(history_path, ec);
    LocalKnowledgeStore store(base);
    CHECK(store.load().success);
    CHECK(store.upsert(memory("m1", "I prefer short technical answers")).success);
    MemoryCandidate candidate{"Preference", "I prefer short technical answers in Russian", "source"};
    MemoryReconciler reconciler(0.99, 0.30);
    auto proposal = reconciler.propose(candidate, store, "new-id", "2026-12-06T01:00:00Z");
    CHECK(proposal.kind == MemoryChangeKind::Update);
    CHECK(store.upsert(memory("m1", "I now prefer detailed answers")).success);
    MemoryRevisionJournal journal(history_path);
    auto result = reconciler.commit(proposal, store, journal, true, "2026-12-06T02:00:00Z");
    CHECK(!result.success);
    CHECK(store.records()[0].content == "I now prefer detailed answers");
    std::filesystem::remove(base, ec); std::filesystem::remove(history_path, ec);
}
}
int main() {
    detects_duplicates_without_mutation();
    update_requires_approval_and_preserves_history();
    rejects_stale_proposals();
    if (failures) return 1;
    std::cout << "All memory reconciler tests passed\n";
    return 0;
}
