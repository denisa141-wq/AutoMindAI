#pragma once

#include "ai/hybrid_search.hpp"
#include "ai/rag_context_builder.hpp"
#include "ai/semantic_memory.hpp"
#include "ai/knowledge_graph.hpp"
#include "ai/source_provenance.hpp"

#include <memory>
#include <mutex>
#include <string>
#include <stop_token>
#include <vector>

namespace automind::ai {

struct KnowledgeRetrievalSettings {
    HybridSearchOptions search;
    RagContextOptions context;
};

struct KnowledgeRetrievalResult {
    bool success{false};
    std::string error;
    std::string context;
    std::vector<RagCitation> citations;
};

class KnowledgeRetrievalPipeline final {
public:
    KnowledgeRetrievalPipeline(
        std::shared_ptr<IEmbeddingProvider> embedding_provider,
        std::shared_ptr<PersistentVectorIndex> vector_index,
        std::shared_ptr<KnowledgeGraph> knowledge_graph,
        std::shared_ptr<SourceProvenance> provenance = {});

    // Index only after the authoritative knowledge record has been persisted.
    VectorIndexResult index_record(const KnowledgeRecord& record,
                                   std::stop_token cancellation = {});

    // Adds/updates vectors for all confirmed knowledge records. The vector
    // index is a rebuildable cache; LocalKnowledgeStore remains authoritative.
    VectorIndexResult rebuild_index(const LocalKnowledgeStore& store,
                                    std::stop_token cancellation = {});
    GraphResult sync_graph(const LocalKnowledgeStore& store,
                           std::stop_token cancellation = {});

    // Embedding or index failures are returned to the caller so the application
    // can keep lexical retrieval active and report that semantic retrieval is unavailable.
    KnowledgeRetrievalResult retrieve(
        const std::string& query,
        const LocalKnowledgeStore& store,
        KnowledgeRetrievalSettings settings = {}) const;

    std::string provider_id() const;

private:
    static std::string embedding_text(const KnowledgeRecord& record);

    std::shared_ptr<IEmbeddingProvider> embedding_provider_;
    std::shared_ptr<PersistentVectorIndex> vector_index_;
    std::shared_ptr<KnowledgeGraph> knowledge_graph_;
    std::shared_ptr<SourceProvenance> provenance_;
    mutable std::mutex mutex_;
};

} // namespace automind::ai
