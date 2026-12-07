#include "ai/knowledge_graph.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

std::filesystem::path test_dir() {
    auto path = std::filesystem::temp_directory_path() / "automindai_knowledge_graph_tests";
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
    std::filesystem::create_directories(path, ec);
    if (ec) throw std::runtime_error("Unable to create test directory");
    return path;
}

void add_record(automind::ai::LocalKnowledgeStore& store, const std::string& id) {
    automind::ai::KnowledgeRecord record;
    record.id = id;
    record.title = "Title " + id;
    record.content = "Content " + id;
    record.source = "test";
    record.created_utc = "2026-12-06T00:00:00Z";
    const auto result = store.upsert(std::move(record));
    require(result.success, "Unable to add knowledge record: " + result.error);
}

void test_sync_and_relations(const std::filesystem::path& dir) {
    using namespace automind::ai;
    LocalKnowledgeStore store(dir / "knowledge.bin");
    require(store.load().success, "Store load failed");
    add_record(store, "engine");
    add_record(store, "turbo");
    add_record(store, "boost");

    KnowledgeGraph graph(dir / "graph.bin");
    require(graph.load().success, "Graph load failed");
    require(graph.sync_nodes(store).success, "Node synchronization failed");
    require(graph.node_count() == 3, "Unexpected node count");

    require(graph.add_relation({"engine", "turbo", KnowledgeRelationKind::PartOf, 0.9, "test"}).success,
            "Unable to add first relation");
    require(graph.add_relation({"turbo", "boost", KnowledgeRelationKind::Supports, 0.8, "test"}).success,
            "Unable to add second relation");
    require(graph.relation_count() == 2, "Unexpected relation count");
    require(graph.outgoing("engine").size() == 1, "Outgoing relation lookup failed");
    require(graph.incoming("boost").size() == 1, "Incoming relation lookup failed");

    const auto related = graph.related_records("engine", 2, 10);
    require(related.size() == 2, "Breadth-first relation traversal failed");
    require(related[0] == "turbo" && related[1] == "boost", "Traversal order is incorrect");

    require(graph.add_relation({"engine", "turbo", KnowledgeRelationKind::PartOf, 0.95, "updated"}).success,
            "Relation update failed");
    require(graph.relation_count() == 2, "Duplicate relation was inserted instead of updated");
    require(!graph.add_relation({"engine", "missing", KnowledgeRelationKind::RelatedTo, 1.0, {}}).success,
            "Relation with missing endpoint was accepted");
    require(!graph.add_relation({"engine", "engine", KnowledgeRelationKind::RelatedTo, 1.0, {}}).success,
            "Self-relation was accepted");
    require(!graph.add_relation({"engine", "boost", KnowledgeRelationKind::RelatedTo,
                                 std::numeric_limits<double>::quiet_NaN(), {}}).success,
            "Non-finite confidence was accepted");

    KnowledgeGraph reloaded(dir / "graph.bin");
    require(reloaded.load().success, "Saved graph could not be reloaded");
    require(reloaded.node_count() == 3 && reloaded.relation_count() == 2,
            "Reloaded graph contents differ");
    require(reloaded.remove_relation("turbo", "boost", KnowledgeRelationKind::Supports).success,
            "Relation removal failed");
    require(reloaded.relation_count() == 1, "Relation removal did not update graph");
}

void test_sync_removes_orphaned_nodes(const std::filesystem::path& dir) {
    using namespace automind::ai;
    LocalKnowledgeStore store(dir / "orphan_knowledge.bin");
    require(store.load().success, "Store load failed");
    add_record(store, "a");
    add_record(store, "b");
    KnowledgeGraph graph(dir / "orphan_graph.bin");
    require(graph.load().success && graph.sync_nodes(store).success, "Initial graph sync failed");
    require(graph.add_relation({"a", "b", KnowledgeRelationKind::RelatedTo, 1.0, {}}).success,
            "Unable to add relation");
    require(store.erase("b").success, "Unable to erase record");
    require(graph.sync_nodes(store).success, "Graph resynchronization failed");
    require(graph.node_count() == 1 && graph.relation_count() == 0,
            "Orphaned graph node or relation was not removed");
}
} // namespace

int main() {
    try {
        const auto dir = test_dir();
        test_sync_and_relations(dir);
        test_sync_removes_orphaned_nodes(dir);
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::cout << "knowledge_graph_tests: all tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "knowledge_graph_tests: " << error.what() << '\n';
        return 1;
    }
}
