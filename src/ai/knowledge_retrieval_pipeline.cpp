#include "ai/knowledge_retrieval_pipeline.hpp"

#include <algorithm>
#include <exception>
#include <cmath>
#include <utility>

namespace automind::ai {
namespace {
constexpr std::size_t kMaxEmbeddingInputBytes = 64U * 1024U;
constexpr std::size_t kMaxEmbeddingDimensions = 65536U;
constexpr std::size_t kMaxRebuildVectorBytes = 256U * 1024U * 1024U;

std::size_t utf8_safe_prefix(const std::string& value, std::size_t limit) {
    auto end = std::min(limit, value.size());
    while (end > 0 && end < value.size() &&
           (static_cast<unsigned char>(value[end]) & 0xc0U) == 0x80U) {
        --end;
    }
    return end;
}

bool valid_embedding(const std::vector<float>& embedding) {
    if (embedding.empty() || embedding.size() > kMaxEmbeddingDimensions) return false;
    return std::all_of(embedding.begin(), embedding.end(),
        [](float value) { return std::isfinite(value); });
}
} // namespace

KnowledgeRetrievalPipeline::KnowledgeRetrievalPipeline(
    std::shared_ptr<IEmbeddingProvider> embedding_provider,
    std::shared_ptr<PersistentVectorIndex> vector_index,
    std::shared_ptr<KnowledgeGraph> knowledge_graph,
    std::shared_ptr<SourceProvenance> provenance)
    : embedding_provider_(std::move(embedding_provider)),
      vector_index_(std::move(vector_index)),
      knowledge_graph_(std::move(knowledge_graph)),
      provenance_(std::move(provenance)) {}

std::string KnowledgeRetrievalPipeline::embedding_text(const KnowledgeRecord& record) {
    std::string text;
    const auto append_bounded = [&text](const std::string& value) {
        if (text.size() >= kMaxEmbeddingInputBytes) return;
        const auto remaining = kMaxEmbeddingInputBytes - text.size();
        const auto count = utf8_safe_prefix(value, remaining);
        text.append(value.data(), count);
    };

    append_bounded(record.title);
    append_bounded("\n");
    for (const auto& tag : record.tags) {
        if (text.size() >= kMaxEmbeddingInputBytes) break;
        append_bounded(tag);
        append_bounded(" ");
    }
    append_bounded("\n");
    append_bounded(record.content);
    return text;
}

VectorIndexResult KnowledgeRetrievalPipeline::index_record(
    const KnowledgeRecord& record, std::stop_token cancellation) {
    std::lock_guard lock(mutex_);
    if (!embedding_provider_ || !vector_index_) {
        return {false, "Semantic embedding provider or vector index is not configured"};
    }
    if (record.kind != RecordKind::Knowledge || record.id.empty() ||
        record.title.empty() || record.content.empty()) {
        return {false, "Only identified, non-empty knowledge records can be indexed"};
    }

    std::vector<float> embedding;
    try {
        embedding = embedding_provider_->embed_cancellable(
                embedding_text(record), cancellation);
    } catch (const std::exception& error) {
        return {false, std::string("Embedding provider failed: ") + error.what()};
    } catch (...) {
        return {false, "Embedding provider failed with an unknown error"};
    }
    if (cancellation.stop_requested())
        return {false, "Semantic record indexing cancelled"};
    if (!valid_embedding(embedding)) {
        return {false, "Embedding provider returned an invalid vector"};
    }

    return vector_index_->upsert(
        {record.id, embedding_provider_->id(), std::move(embedding)});
}

VectorIndexResult KnowledgeRetrievalPipeline::rebuild_index(
    const LocalKnowledgeStore& store, std::stop_token cancellation) {
    if (!embedding_provider_ || !vector_index_)
        return {false, "Semantic embedding provider or vector index is not configured"};

    // Build the replacement off to the side. The current persistent cache is
    // retained if any embedding request fails or returns inconsistent vectors.
    std::lock_guard lock(mutex_);
    const auto records = store.records();
    std::vector<VectorEntry> replacement;
    std::size_t replacementVectorBytes = 0U;
    const auto provider_id = embedding_provider_->id();
    for (const auto& record : records) {
        if (cancellation.stop_requested())
            return {false, "Index rebuild cancelled before the next record"};
        if (record.kind != RecordKind::Knowledge) continue;
        if (record.id.empty() || record.title.empty() || record.content.empty())
            return {false, "Cannot index an invalid knowledge record: " + record.id};

        std::vector<float> embedding;
        try {
            embedding = embedding_provider_->embed_cancellable(embedding_text(record), cancellation);
        } catch (const std::exception& error) {
            if (cancellation.stop_requested())
                return {false, "Index rebuild cancelled during embedding record " + record.id};
            return {false, "Index rebuild stopped at record " + record.id + ": " + error.what()};
        } catch (...) {
            if (cancellation.stop_requested())
                return {false, "Index rebuild cancelled during embedding record " + record.id};
            return {false, "Index rebuild stopped at record " + record.id +
                ": embedding provider failed"};
        }
        if (cancellation.stop_requested())
            return {false, "Index rebuild cancelled while embedding record " + record.id};
        if (!valid_embedding(embedding))
            return {false, "Index rebuild received an invalid vector for record " + record.id};
        if (!replacement.empty() &&
            replacement.front().embedding.size() != embedding.size())
            return {false, "Embedding dimensions changed while rebuilding the index"};
        if (embedding.size() >
            (kMaxRebuildVectorBytes - replacementVectorBytes) / sizeof(float)) {
            return {false, "Index rebuild exceeds the 256 MiB replacement-vector budget"};
        }
        replacementVectorBytes += embedding.size() * sizeof(float);
        replacement.push_back({record.id, provider_id, std::move(embedding)});
    }
    if (cancellation.stop_requested())
        return {false, "Index rebuild cancelled before committing the replacement"};
    return vector_index_->replace_all(std::move(replacement), cancellation);
}

GraphResult KnowledgeRetrievalPipeline::sync_graph(
    const LocalKnowledgeStore& store, std::stop_token cancellation) {
    std::lock_guard lock(mutex_);
    if (!knowledge_graph_) return {false, "Knowledge graph is not configured"};
    return knowledge_graph_->sync_nodes(store, cancellation);
}

KnowledgeRetrievalResult KnowledgeRetrievalPipeline::retrieve(
    const std::string& query, const LocalKnowledgeStore& store,
    KnowledgeRetrievalSettings settings) const {
    if (query.empty()) return {false, "Semantic query must not be empty", {}, {}};

    std::lock_guard lock(mutex_);
    if (!embedding_provider_ || !vector_index_ || !knowledge_graph_) {
        return {false, "Semantic retrieval dependencies are not configured", {}, {}};
    }

    std::vector<float> query_embedding;
    try {
        query_embedding = embedding_provider_->embed(query);
    } catch (const std::exception& error) {
        return {false, std::string("Query embedding failed: ") + error.what(), {}, {}};
    } catch (...) {
        return {false, "Query embedding failed with an unknown error", {}, {}};
    }
    if (!valid_embedding(query_embedding)) {
        return {false, "Embedding provider returned an invalid query vector", {}, {}};
    }

    settings.search.provider_id = embedding_provider_->id();
    if (settings.search.graph_seed_record_id.empty()) {
        const auto lexical_seed = store.search(query, 1);
        if (!lexical_seed.empty()) settings.search.graph_seed_record_id = lexical_seed.front().record.id;
    }
    HybridSearch search(store, *vector_index_, *knowledge_graph_);
    const auto hits = search.search(query, query_embedding, settings.search);
    RagContextBuilder builder(provenance_.get());
    auto context = builder.build(query, hits, settings.context);
    if (!context.success) return {false, context.error, {}, {}};

    KnowledgeRetrievalResult result;
    result.success = true;
    result.context = std::move(context.context);
    result.citations = std::move(context.citations);
    return result;
}

std::string KnowledgeRetrievalPipeline::provider_id() const {
    std::lock_guard lock(mutex_);
    return embedding_provider_ ? embedding_provider_->id() : std::string{};
}

} // namespace automind::ai
