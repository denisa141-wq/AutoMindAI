#include "ai/semantic_memory.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "test_temp_directory.hpp"
using namespace automind::ai;
namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (!value) { ++failures; std::cerr << "FAIL line " << line << ": " << expression << '\n'; }
}
#define CHECK(x) check(static_cast<bool>(x), #x, __LINE__)

class FakeEmbedding final : public IEmbeddingProvider {
public:
    std::string id() const override { return "test-vector-provider"; }
    std::vector<float> embed(const std::string& text) override {
        if (text.find("conflict") != std::string::npos) return {0.8F, 0.6F, 0.0F};
        if (text.find("car") != std::string::npos ||
            text.find("vehicle") != std::string::npos) return {1.0F, 0.0F, 0.0F};
        if (text.find("food") != std::string::npos) return {0.0F, 1.0F, 0.0F};
        return {0.0F, 0.0F, 1.0F};
    }
};

KnowledgeRecord make_memory(std::string id, std::string content) {
    KnowledgeRecord record;
    record.id = std::move(id);
    record.kind = RecordKind::Memory;
    record.title = "Test memory";
    record.content = std::move(content);
    record.source = "test";
    record.created_utc = "2026-12-06T00:00:00Z";
    return record;
}

void semantic_search_ranks_related_memory() {
    const auto path = automindai::test_support::unique_temp_path("automindai-016.db");
    std::error_code ec; std::filesystem::remove(path, ec);
    LocalKnowledgeStore store(path);
    CHECK(store.load().success);
    CHECK(store.upsert(make_memory("m1", "I own a car")).success);
    CHECK(store.upsert(make_memory("m2", "I like food")).success);

    SemanticMemory semantic(std::make_shared<FakeEmbedding>());
    std::string error;
    CHECK(semantic.rebuild(store, error));
    CHECK(semantic.indexed_count() == 2);
    const auto hits = semantic.search("vehicle", store, error);
    CHECK(error.empty());
    CHECK(hits.size() == 1);
    CHECK(hits[0].record.id == "m1");
    CHECK(hits[0].similarity > 0.99);
    std::filesystem::remove(path, ec);
}

void marks_possible_conflicts_for_review_only() {
    const auto path = automindai::test_support::unique_temp_path("automindai-016-conflict.db");
    std::error_code ec; std::filesystem::remove(path, ec);
    LocalKnowledgeStore store(path);
    CHECK(store.load().success);
    CHECK(store.upsert(make_memory("m1", "I own a car")).success);
    SemanticMemory semantic(std::make_shared<FakeEmbedding>());
    std::string error;
    CHECK(semantic.rebuild(store, error));
    const auto hits = semantic.search("conflict about car", store, error);
    CHECK(hits.size() == 1);
    CHECK(hits[0].relation == SemanticRelation::PossibleConflict);
    CHECK(store.records()[0].content == "I own a car"); // search never mutates
    std::filesystem::remove(path, ec);
}

void rejects_bad_provider_vectors() {
    class Bad final : public IEmbeddingProvider {
    public:
        std::string id() const override { return "bad"; }
        std::vector<float> embed(const std::string&) override {
            return {std::numeric_limits<float>::quiet_NaN()};
        }
    };
    const auto path = automindai::test_support::unique_temp_path("automindai-016-bad.db");
    std::error_code ec; std::filesystem::remove(path, ec);
    LocalKnowledgeStore store(path);
    CHECK(store.load().success);
    CHECK(store.upsert(make_memory("m1", "test")).success);
    SemanticMemory semantic(std::make_shared<Bad>());
    std::string error;
    CHECK(!semantic.rebuild(store, error));
    CHECK(!error.empty());
    std::filesystem::remove(path, ec);
}
}
int main() {
    semantic_search_ranks_related_memory();
    marks_possible_conflicts_for_review_only();
    rejects_bad_provider_vectors();
    if (failures) return 1;
    std::cout << "All semantic memory tests passed\n";
    return 0;
}
