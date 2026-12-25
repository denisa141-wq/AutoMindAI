#include "ai/knowledge_graph.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <queue>
#include <unordered_set>

namespace automind::ai {
namespace {
constexpr char kMagic[] = "AMKG0001";
constexpr std::uint32_t kMaxItems = 1'000'000;
constexpr std::uint32_t kMaxString = 1'048'576;

bool write_string(std::ostream& out, const std::string& value) {
    if (value.size() > kMaxString) return false;
    const auto size = static_cast<std::uint32_t>(value.size());
    out.write(reinterpret_cast<const char*>(&size), sizeof(size));
    out.write(value.data(), static_cast<std::streamsize>(value.size()));
    return static_cast<bool>(out);
}

bool read_string(std::istream& in, std::string& value) {
    std::uint32_t size = 0;
    in.read(reinterpret_cast<char*>(&size), sizeof(size));
    if (!in || size > kMaxString) return false;
    value.resize(size);
    in.read(value.data(), static_cast<std::streamsize>(size));
    return static_cast<bool>(in);
}

bool write_u32(std::ostream& out, std::uint32_t value) {
    out.write(reinterpret_cast<const char*>(&value), sizeof(value));
    return static_cast<bool>(out);
}

bool read_u32(std::istream& in, std::uint32_t& value) {
    in.read(reinterpret_cast<char*>(&value), sizeof(value));
    return static_cast<bool>(in);
}

bool write_relation(std::ostream& out, const KnowledgeRelation& relation) {
    const auto kind = static_cast<std::uint32_t>(relation.kind);
    out.write(reinterpret_cast<const char*>(&kind), sizeof(kind));
    out.write(reinterpret_cast<const char*>(&relation.confidence), sizeof(relation.confidence));
    return write_string(out, relation.from_id) &&
           write_string(out, relation.to_id) && write_string(out, relation.note);
}

bool read_relation(std::istream& in, KnowledgeRelation& relation) {
    std::uint32_t kind = 0;
    in.read(reinterpret_cast<char*>(&kind), sizeof(kind));
    in.read(reinterpret_cast<char*>(&relation.confidence), sizeof(relation.confidence));
    if (!in || kind > static_cast<std::uint32_t>(KnowledgeRelationKind::DerivedFrom)) return false;
    relation.kind = static_cast<KnowledgeRelationKind>(kind);
    return read_string(in, relation.from_id) && read_string(in, relation.to_id) &&
           read_string(in, relation.note);
}

bool contains(const std::vector<std::string>& values, const std::string& value) {
    return std::find(values.begin(), values.end(), value) != values.end();
}
} // namespace

KnowledgeGraph::KnowledgeGraph(std::filesystem::path file_path)
    : file_path_(std::move(file_path)) {}

GraphResult KnowledgeGraph::load() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ifstream in(file_path_, std::ios::binary);
    if (!in) {
        if (!std::filesystem::exists(file_path_)) return {true, {}};
        return {false, "Unable to open knowledge graph file"};
    }
    char magic[sizeof(kMagic) - 1]{};
    in.read(magic, static_cast<std::streamsize>(sizeof(magic)));
    if (!in || !std::equal(std::begin(magic), std::end(magic), std::begin(kMagic)))
        return {false, "Invalid knowledge graph header"};

    std::uint32_t node_count = 0;
    std::uint32_t edge_count = 0;
    if (!read_u32(in, node_count) || !read_u32(in, edge_count) ||
        node_count > kMaxItems || edge_count > kMaxItems)
        return {false, "Invalid knowledge graph item counts"};

    std::vector<std::string> nodes;
    std::vector<KnowledgeRelation> relations;
    nodes.reserve(node_count);
    relations.reserve(edge_count);
    for (std::uint32_t i = 0; i < node_count; ++i) {
        std::string id;
        if (!read_string(in, id) || id.empty() || contains(nodes, id))
            return {false, "Corrupted or duplicate graph node"};
        nodes.push_back(std::move(id));
    }
    for (std::uint32_t i = 0; i < edge_count; ++i) {
        KnowledgeRelation relation;
        std::string error;
        if (!read_relation(in, relation) || !valid_relation(relation, error) ||
            !contains(nodes, relation.from_id) || !contains(nodes, relation.to_id))
            return {false, "Corrupted knowledge graph relation"};
        relations.push_back(std::move(relation));
    }
    if (in.peek() != std::char_traits<char>::eof())
        return {false, "Unexpected trailing data in knowledge graph"};
    nodes_ = std::move(nodes);
    relations_ = std::move(relations);
    return {true, {}};
}

GraphResult KnowledgeGraph::save() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return save_locked();
}

GraphResult KnowledgeGraph::save_locked() const {
    std::error_code ec;
    if (!file_path_.parent_path().empty())
        std::filesystem::create_directories(file_path_.parent_path(), ec);
    if (ec) return {false, "Unable to create graph directory: " + ec.message()};

    auto temporary = file_path_;
    temporary += ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) return {false, "Unable to create temporary graph file"};
        out.write(kMagic, static_cast<std::streamsize>(sizeof(kMagic) - 1));
        if (nodes_.size() > kMaxItems || relations_.size() > kMaxItems ||
            !write_u32(out, static_cast<std::uint32_t>(nodes_.size())) ||
            !write_u32(out, static_cast<std::uint32_t>(relations_.size())))
            return {false, "Knowledge graph exceeds supported limits"};
        for (const auto& node : nodes_) {
            if (!write_string(out, node)) return {false, "Failed writing graph node"};
        }
        for (const auto& relation : relations_) {
            if (!write_relation(out, relation)) return {false, "Failed writing graph relation"};
        }
        out.flush();
        if (!out) return {false, "Failed flushing graph file"};
    }
    std::filesystem::rename(temporary, file_path_, ec);
    if (ec && std::filesystem::exists(file_path_)) {
        // Preserve the existing graph until the replacement file is installed.
        auto backup = file_path_;
        backup += ".bak";
        std::error_code backup_error;
        if (std::filesystem::exists(backup, backup_error)) {
            if (!backup_error) backup_error = std::make_error_code(std::errc::file_exists);
        } else if (!backup_error) {
            std::filesystem::rename(file_path_, backup, backup_error);
        }
        if (!backup_error) {
            ec.clear();
            std::filesystem::rename(temporary, file_path_, ec);
            if (ec) {
                std::error_code restore_error;
                std::filesystem::rename(backup, file_path_, restore_error);
                if (restore_error)
                    ec = std::make_error_code(std::errc::state_not_recoverable);
            } else {
                std::error_code cleanup_error;
                std::filesystem::remove(backup, cleanup_error);
            }
        } else {
            ec = backup_error;
        }
    }
    if (ec) {
        std::error_code cleanup_error;
        std::filesystem::remove(temporary, cleanup_error);
        return {false, "Unable to replace graph file: " + ec.message()};
    }
    return {true, {}};
}

GraphResult KnowledgeGraph::sync_nodes(const LocalKnowledgeStore& store,
                                       std::stop_token cancellation) {
    if (cancellation.stop_requested()) return {false, "Graph sync cancelled"};
    const auto records = store.records();
    std::vector<std::string> nodes;
    nodes.reserve(records.size());
    std::unordered_set<std::string> nodeIds;
    nodeIds.reserve(records.size());
    for (const auto& record : records) {
        if (cancellation.stop_requested()) return {false, "Graph sync cancelled"};
        if (!record.id.empty() && nodeIds.insert(record.id).second)
            nodes.push_back(record.id);
    }
    if (cancellation.stop_requested()) return {false, "Graph sync cancelled"};

    std::lock_guard lock(mutex_);
    // Prepare all potentially-throwing copies before changing the live graph.
    auto candidate_relations = relations_;
    candidate_relations.erase(
        std::remove_if(candidate_relations.begin(), candidate_relations.end(),
            [&nodeIds](const auto& edge) {
                return !nodeIds.contains(edge.from_id) || !nodeIds.contains(edge.to_id);
            }),
        candidate_relations.end());
    if (cancellation.stop_requested()) return {false, "Graph sync cancelled"};

    auto previous_nodes = std::move(nodes_);
    auto previous_relations = std::move(relations_);
    nodes_ = std::move(nodes);
    relations_ = std::move(candidate_relations);
    if (cancellation.stop_requested()) {
        nodes_ = std::move(previous_nodes);
        relations_ = std::move(previous_relations);
        return {false, "Graph sync cancelled"};
    }
    auto result = save_locked();
    if (!result.success) {
        nodes_ = std::move(previous_nodes);
        relations_ = std::move(previous_relations);
    }
    return result;
}

bool KnowledgeGraph::valid_relation(const KnowledgeRelation& relation, std::string& error) {
    if (relation.from_id.empty() || relation.to_id.empty()) {
        error = "Relation endpoints must not be empty";
        return false;
    }
    if (relation.from_id == relation.to_id) {
        error = "Self-relations are not allowed";
        return false;
    }
    if (!std::isfinite(relation.confidence) || relation.confidence < 0.0 ||
        relation.confidence > 1.0) {
        error = "Relation confidence must be between 0 and 1";
        return false;
    }
    if (static_cast<std::uint32_t>(relation.kind) >
        static_cast<std::uint32_t>(KnowledgeRelationKind::DerivedFrom)) {
        error = "Unknown relation kind";
        return false;
    }
    return true;
}

GraphResult KnowledgeGraph::add_relation(KnowledgeRelation relation) {
    std::string error;
    if (!valid_relation(relation, error)) return {false, std::move(error)};
    std::lock_guard lock(mutex_);
    if (!contains(nodes_, relation.from_id) || !contains(nodes_, relation.to_id))
        return {false, "Both relation endpoints must exist in the graph"};
    const auto previous_relations = relations_;
    const auto found = std::find_if(relations_.begin(), relations_.end(), [&relation](const auto& item) {
        return item.from_id == relation.from_id && item.to_id == relation.to_id &&
               item.kind == relation.kind;
    });
    if (found == relations_.end()) relations_.push_back(std::move(relation));
    else *found = std::move(relation);
    auto result = save_locked();
    if (!result.success) relations_ = previous_relations;
    return result;
}

GraphResult KnowledgeGraph::remove_relation(const std::string& from_id,
                                             const std::string& to_id,
                                             KnowledgeRelationKind kind) {
    std::lock_guard lock(mutex_);
    const auto previous_relations = relations_;
    const auto old_size = relations_.size();
    relations_.erase(std::remove_if(relations_.begin(), relations_.end(),
        [&from_id, &to_id, kind](const auto& item) {
            return item.from_id == from_id && item.to_id == to_id && item.kind == kind;
        }), relations_.end());
    if (old_size == relations_.size()) return {false, "Relation not found"};
    auto result = save_locked();
    if (!result.success) relations_ = previous_relations;
    return result;
}

std::vector<KnowledgeRelation> KnowledgeGraph::outgoing(const std::string& record_id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<KnowledgeRelation> result;
    for (const auto& edge : relations_) if (edge.from_id == record_id) result.push_back(edge);
    return result;
}

std::vector<KnowledgeRelation> KnowledgeGraph::incoming(const std::string& record_id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<KnowledgeRelation> result;
    for (const auto& edge : relations_) if (edge.to_id == record_id) result.push_back(edge);
    return result;
}

std::vector<std::string> KnowledgeGraph::related_records(const std::string& record_id,
                                                          std::size_t max_depth,
                                                          std::size_t limit) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> result;
    if (!contains(nodes_, record_id) || max_depth == 0 || limit == 0) return result;
    std::queue<std::pair<std::string, std::size_t>> pending;
    std::unordered_set<std::string> visited{record_id};
    pending.push({record_id, 0});
    while (!pending.empty() && result.size() < limit) {
        auto current = std::move(pending.front());
        pending.pop();
        if (current.second >= max_depth) continue;
        for (const auto& edge : relations_) {
            std::string next;
            if (edge.from_id == current.first) next = edge.to_id;
            else if (edge.to_id == current.first) next = edge.from_id;
            else continue;
            if (visited.insert(next).second) {
                result.push_back(next);
                pending.push({std::move(next), current.second + 1});
                if (result.size() >= limit) break;
            }
        }
    }
    return result;
}

bool KnowledgeGraph::contains_node(const std::string& record_id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return contains(nodes_, record_id);
}

std::size_t KnowledgeGraph::node_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return nodes_.size();
}

std::size_t KnowledgeGraph::relation_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return relations_.size();
}

const std::filesystem::path& KnowledgeGraph::path() const noexcept { return file_path_; }

} // namespace automind::ai
