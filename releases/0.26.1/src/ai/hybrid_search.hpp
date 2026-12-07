#pragma once

#include "ai/knowledge_graph.hpp"
#include "ai/local_knowledge_store.hpp"
#include "ai/persistent_vector_index.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace automind::ai {

struct HybridSearchWeights {
    double lexical{0.45};
    double semantic{0.45};
    double graph{0.10};
};

struct HybridSearchOptions {
    std::size_t limit{10};
    std::size_t candidate_limit{100};
    std::size_t graph_depth{2};
    std::string provider_id;
    std::string graph_seed_record_id;
    HybridSearchWeights weights;
};

struct HybridSearchHit {
    KnowledgeRecord record;
    double score{0.0};
    double lexical_score{0.0};
    double semantic_score{0.0};
    double graph_score{0.0};
};

class HybridSearch final {
public:
    HybridSearch(const LocalKnowledgeStore& store,
                 const PersistentVectorIndex& vector_index,
                 const KnowledgeGraph& graph);

    std::vector<HybridSearchHit> search(
        const std::string& query,
        const std::vector<float>& query_embedding,
        const HybridSearchOptions& options = {}) const;

private:
    const LocalKnowledgeStore& store_;
    const PersistentVectorIndex& vector_index_;
    const KnowledgeGraph& graph_;
};

} // namespace automind::ai
