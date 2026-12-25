#pragma once

#include "ai/local_knowledge_store.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <stop_token>
#include <stdexcept>
#include <vector>

namespace automind::ai {

// Embeddings are supplied by an implementation selected by the application.
// This module intentionally does not invent an embedding model or download one.
class IEmbeddingProvider {
public:
    virtual ~IEmbeddingProvider() = default;
    virtual std::string id() const = 0;
    virtual std::vector<float> embed(const std::string& text) = 0;
    virtual std::vector<float> embed_cancellable(
        const std::string& text, std::stop_token cancellation) {
        if (cancellation.stop_requested()) throw std::runtime_error("Embedding cancelled");
        auto result = embed(text);
        if (cancellation.stop_requested()) throw std::runtime_error("Embedding cancelled");
        return result;
    }
};

enum class SemanticRelation { Related, PossibleDuplicate, PossibleConflict };

struct SemanticHit {
    KnowledgeRecord record;
    double similarity{0.0};
    SemanticRelation relation{SemanticRelation::Related};
};

struct SemanticSearchSettings {
    std::size_t max_results{5};
    double related_threshold{0.45};
    double duplicate_threshold{0.92};
    double conflict_threshold{0.70};
};

class SemanticMemory final {
public:
    SemanticMemory(std::shared_ptr<IEmbeddingProvider> provider,
                   SemanticSearchSettings settings = {});

    // Rebuilds the in-memory vector index from confirmed memory records.
    bool rebuild(const LocalKnowledgeStore& store, std::string& error);

    // Adds or replaces a vector only after the record exists in the store.
    bool index_record(const KnowledgeRecord& record, std::string& error);

    // Search is read-only. Conflicts are candidates for human review, never
    // automatic updates or deletions.
    std::vector<SemanticHit> search(const std::string& query,
                                    const LocalKnowledgeStore& store,
                                    std::string& error) const;

    std::size_t indexed_count() const;
    std::string provider_id() const;

private:
    struct Entry {
        std::string record_id;
        std::vector<float> vector;
    };

    static bool valid_vector(const std::vector<float>& vector);
    static double cosine_similarity(const std::vector<float>& a,
                                    const std::vector<float>& b);

    std::shared_ptr<IEmbeddingProvider> provider_;
    SemanticSearchSettings settings_;
    std::vector<Entry> entries_;
};

} // namespace automind::ai
