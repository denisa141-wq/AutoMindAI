#pragma once

#include "ai/local_knowledge_store.hpp"

#include <filesystem>
#include <mutex>
#include <string>
#include <stop_token>
#include <vector>

namespace automind::ai {

enum class KnowledgeRelationKind {
    RelatedTo,
    Supports,
    Contradicts,
    DependsOn,
    PartOf,
    DerivedFrom
};

struct KnowledgeRelation {
    std::string from_id;
    std::string to_id;
    KnowledgeRelationKind kind{KnowledgeRelationKind::RelatedTo};
    double confidence{1.0};
    std::string note;
};

struct GraphResult {
    bool success{false};
    std::string error;
};

class KnowledgeGraph final {
public:
    explicit KnowledgeGraph(std::filesystem::path file_path);

    GraphResult load();
    GraphResult save() const;

    // Synchronizes graph nodes with confirmed records in the knowledge store.
    // Existing relations are retained only when both endpoint records exist.
    GraphResult sync_nodes(const LocalKnowledgeStore& store,
                           std::stop_token cancellation = {});

    GraphResult add_relation(KnowledgeRelation relation);
    GraphResult remove_relation(const std::string& from_id,
                                const std::string& to_id,
                                KnowledgeRelationKind kind);

    std::vector<KnowledgeRelation> outgoing(const std::string& record_id) const;
    std::vector<KnowledgeRelation> incoming(const std::string& record_id) const;
    std::vector<std::string> related_records(const std::string& record_id,
                                             std::size_t max_depth = 1,
                                             std::size_t limit = 50) const;

    bool contains_node(const std::string& record_id) const;
    std::size_t node_count() const;
    std::size_t relation_count() const;
    const std::filesystem::path& path() const noexcept;

private:
    static bool valid_relation(const KnowledgeRelation& relation,
                               std::string& error);
    GraphResult save_locked() const;

    std::filesystem::path file_path_;
    mutable std::mutex mutex_;
    std::vector<std::string> nodes_;
    std::vector<KnowledgeRelation> relations_;
};

} // namespace automind::ai
