#include "ai/hybrid_search.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace automind::ai {
namespace {
bool valid_weights(const HybridSearchWeights& w) {
    if (!std::isfinite(w.lexical) || !std::isfinite(w.semantic) || !std::isfinite(w.graph)) return false;
    if (w.lexical < 0.0 || w.semantic < 0.0 || w.graph < 0.0) return false;
    return (w.lexical + w.semantic + w.graph) > 0.0;
}
}

HybridSearch::HybridSearch(const LocalKnowledgeStore& store,
                           const PersistentVectorIndex& vector_index,
                           const KnowledgeGraph& graph)
    : store_(store), vector_index_(vector_index), graph_(graph) {}

std::vector<HybridSearchHit> HybridSearch::search(
    const std::string& query,
    const std::vector<float>& query_embedding,
    const HybridSearchOptions& options) const {
    if (query.empty() || options.limit == 0 || options.candidate_limit == 0 ||
        !valid_weights(options.weights)) return {};

    const auto lexical_hits = store_.search(query, options.candidate_limit);
    const auto semantic_hits = options.provider_id.empty() || query_embedding.empty()
        ? std::vector<VectorSearchHit>{}
        : vector_index_.search(options.provider_id, query_embedding, options.candidate_limit);

    std::unordered_map<std::string, KnowledgeRecord> records;
    std::unordered_map<std::string, double> lexical_scores;
    std::unordered_map<std::string, double> semantic_scores;
    std::unordered_set<std::string> graph_records;
    double max_lexical = 0.0;

    for (const auto& hit : lexical_hits) {
        records.emplace(hit.record.id, hit.record);
        lexical_scores[hit.record.id] = std::max(0.0, hit.score);
        max_lexical = std::max(max_lexical, std::max(0.0, hit.score));
    }
    for (const auto& hit : semantic_hits) {
        semantic_scores[hit.record_id] = std::clamp((hit.similarity + 1.0) / 2.0, 0.0, 1.0);
    }
    if (!options.graph_seed_record_id.empty()) {
        const auto related = graph_.related_records(options.graph_seed_record_id,
                                                     options.graph_depth,
                                                     options.candidate_limit);
        graph_records.insert(related.begin(), related.end());
    }

    // Materialize records only from the authoritative knowledge store. Vector and
    // graph indexes may contain stale IDs and are never treated as record content.
    if (!semantic_scores.empty() || !graph_records.empty()) {
        for (const auto& record : store_.records()) {
            if (semantic_scores.contains(record.id) || graph_records.contains(record.id))
                records.emplace(record.id, record);
        }
    }

    const auto& w = options.weights;
    const double weight_sum = w.lexical + w.semantic + w.graph;
    std::vector<HybridSearchHit> result;
    result.reserve(records.size());
    for (const auto& [id, record] : records) {
        const auto lexical_it = lexical_scores.find(id);
        const auto semantic_it = semantic_scores.find(id);
        const double lexical = lexical_it == lexical_scores.end() || max_lexical == 0.0
            ? 0.0 : lexical_it->second / max_lexical;
        const double semantic = semantic_it == semantic_scores.end() ? 0.0 : semantic_it->second;
        const double graph = graph_records.contains(id) ? 1.0 : 0.0;
        const double score = (w.lexical * lexical + w.semantic * semantic + w.graph * graph) / weight_sum;
        result.push_back({record, score, lexical, semantic, graph});
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.score == b.score) return a.record.id < b.record.id;
        return a.score > b.score;
    });
    if (result.size() > options.limit) result.resize(options.limit);
    return result;
}

} // namespace automind::ai
