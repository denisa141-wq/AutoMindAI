#include "ai/knowledge_graph.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <stop_token>

#include "test_temp_directory.hpp"
namespace {
void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

std::filesystem::path test_dir() {
    auto path = automindai::test_support::unique_temp_path("automindai_knowledge_graph_tests");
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
    std::stop_source cancelledSync;
    cancelledSync.request_stop();
    require(!graph.sync_nodes(store, cancelledSync.get_token()).success,
        "Cancelled graph synchronization must not mutate the graph");
    require(graph.node_count() == 3 && graph.contains_node("engine"),
        "Cancelled graph synchronization preserves the existing graph state");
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

void test_failed_mutations_restore_in_memory_state(const std::filesystem::path& dir) {
    using namespace automind::ai;
    LocalKnowledgeStore store(dir / "rollback_knowledge.bin");
    require(store.load().success, "Rollback store load failed");
    add_record(store, "a");
    add_record(store, "b");

    const auto blocked_parent = dir / "blocked_graph_parent";
    const auto graph_path = blocked_parent / "graph.bin";
    KnowledgeGraph graph(graph_path);
    require(graph.load().success, "Rollback graph initial load failed");
    require(graph.sync_nodes(store).success, "Rollback graph initial sync failed");
    require(graph.add_relation({"a", "b", KnowledgeRelationKind::RelatedTo, 0.9, "original"}).success,
            "Rollback graph initial relation failed");

    std::error_code ec;
    std::filesystem::remove_all(blocked_parent, ec);
    require(!ec, "Unable to remove graph parent before failure injection");
    {
        std::ofstream blocker(dir / "blocked_graph_parent", std::ios::binary);
        require(static_cast<bool>(blocker), "Unable to create graph parent blocker");
        blocker << "not a directory";
    }

    const auto update = graph.add_relation(
        {"a", "b", KnowledgeRelationKind::RelatedTo, 0.2, "must roll back"});
    require(!update.success, "Graph relation update unexpectedly succeeded with blocked parent");
    auto relations = graph.outgoing("a");
    require(relations.size() == 1 && std::abs(relations.front().confidence - 0.9) < 1e-12 &&
            relations.front().note == "original",
            "Failed relation update changed in-memory graph state");

    const auto removal = graph.remove_relation("a", "b", KnowledgeRelationKind::RelatedTo);
    require(!removal.success, "Graph relation removal unexpectedly succeeded with blocked parent");
    require(graph.relation_count() == 1,
            "Failed relation removal changed in-memory graph state");

    require(store.erase("b").success, "Unable to remove record for failed graph sync test");
    const auto sync = graph.sync_nodes(store);
    require(!sync.success, "Graph synchronization unexpectedly succeeded with blocked parent");
    require(graph.node_count() == 2 && graph.relation_count() == 1,
            "Failed graph synchronization changed in-memory graph state");
}

} // namespace

int main() {
    try {
        const auto dir = test_dir();
        test_sync_and_relations(dir);
        test_sync_removes_orphaned_nodes(dir);
        test_failed_mutations_restore_in_memory_state(dir);
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::cout << "knowledge_graph_tests: all tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "knowledge_graph_tests: " << error.what() << '\n';
        return 1;
    }
}
