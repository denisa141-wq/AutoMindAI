#include "ai/semantic_memory.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace automind::ai {

SemanticMemory::SemanticMemory(std::shared_ptr<IEmbeddingProvider> provider,
                               SemanticSearchSettings settings)
    : provider_(std::move(provider)), settings_(settings) {
    if (settings_.max_results == 0) settings_.max_results = 5;
    if (settings_.related_threshold < 0.0 || settings_.related_threshold > 1.0)
        settings_.related_threshold = 0.45;
    if (settings_.duplicate_threshold < settings_.related_threshold ||
        settings_.duplicate_threshold > 1.0)
        settings_.duplicate_threshold = 0.92;
    if (settings_.conflict_threshold < settings_.related_threshold ||
        settings_.conflict_threshold > 1.0)
        settings_.conflict_threshold = 0.70;
}

bool SemanticMemory::valid_vector(const std::vector<float>& vector) {
    if (vector.empty() || vector.size() > 65536U) return false;
    for (float value : vector) {
        if (!std::isfinite(value)) return false;
    }
    return true;
}

double SemanticMemory::cosine_similarity(const std::vector<float>& a,
                                         const std::vector<float>& b) {
    if (a.size() != b.size() || a.empty()) return -1.0;
    double dot = 0.0, norm_a = 0.0, norm_b = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        dot += static_cast<double>(a[i]) * static_cast<double>(b[i]);
        norm_a += static_cast<double>(a[i]) * static_cast<double>(a[i]);
        norm_b += static_cast<double>(b[i]) * static_cast<double>(b[i]);
    }
    if (norm_a <= 0.0 || norm_b <= 0.0) return -1.0;
    return dot / (std::sqrt(norm_a) * std::sqrt(norm_b));
}

bool SemanticMemory::rebuild(const LocalKnowledgeStore& store,
                             std::string& error) {
    if (!provider_) { error = "Embedding provider is not configured"; return false; }
    std::vector<Entry> rebuilt;
    for (const auto& record : store.records()) {
        if (record.kind != RecordKind::Memory) continue;
        std::vector<float> vector;
        try {
            vector = provider_->embed(record.title + "\n" + record.content);
        } catch (...) {
            error = "Embedding provider failed while rebuilding semantic index";
            return false;
        }
        if (!valid_vector(vector)) {
            error = "Embedding provider returned an invalid vector";
            return false;
        }
        if (!rebuilt.empty() && rebuilt.front().vector.size() != vector.size()) {
            error = "Embedding dimensions changed within one index";
            return false;
        }
        rebuilt.push_back({record.id, std::move(vector)});
    }
    entries_ = std::move(rebuilt);
    error.clear();
    return true;
}

bool SemanticMemory::index_record(const KnowledgeRecord& record,
                                  std::string& error) {
    if (!provider_) { error = "Embedding provider is not configured"; return false; }
    if (record.kind != RecordKind::Memory || record.id.empty()) {
        error = "Only identified memory records can be indexed";
        return false;
    }
    std::vector<float> vector;
    try {
        vector = provider_->embed(record.title + "\n" + record.content);
    } catch (...) {
        error = "Embedding provider failed";
        return false;
    }
    if (!valid_vector(vector)) {
        error = "Embedding provider returned an invalid vector";
        return false;
    }
    if (!entries_.empty() && entries_.front().vector.size() != vector.size()) {
        error = "Embedding dimension does not match the current index";
        return false;
    }
    auto found = std::find_if(entries_.begin(), entries_.end(),
        [&](const Entry& entry) { return entry.record_id == record.id; });
    if (found == entries_.end()) entries_.push_back({record.id, std::move(vector)});
    else found->vector = std::move(vector);
    error.clear();
    return true;
}

std::vector<SemanticHit> SemanticMemory::search(
    const std::string& query, const LocalKnowledgeStore& store,
    std::string& error) const {
    std::vector<SemanticHit> hits;
    if (!provider_) { error = "Embedding provider is not configured"; return hits; }
    if (query.empty() || query.size() > 16384U) {
        error = "Semantic query is empty or exceeds 16 KiB";
        return hits;
    }
    std::vector<float> query_vector;
    try {
        query_vector = provider_->embed(query);
    } catch (...) {
        error = "Embedding provider failed while encoding the query";
        return hits;
    }
    if (!valid_vector(query_vector)) {
        error = "Embedding provider returned an invalid query vector";
        return hits;
    }

    std::unordered_map<std::string, KnowledgeRecord> records;
    for (const auto& record : store.records()) {
        if (record.kind == RecordKind::Memory) records.emplace(record.id, record);
    }

    for (const auto& entry : entries_) {
        const auto record = records.find(entry.record_id);
        if (record == records.end()) continue; // deleted/stale index entry
        const double score = cosine_similarity(query_vector, entry.vector);
        if (score < settings_.related_threshold) continue;

        SemanticRelation relation = SemanticRelation::Related;
        if (score >= settings_.duplicate_threshold) {
            relation = SemanticRelation::PossibleDuplicate;
        } else if (score >= settings_.conflict_threshold) {
            relation = SemanticRelation::PossibleConflict;
        }
        hits.push_back({record->second, score, relation});
    }
    std::stable_sort(hits.begin(), hits.end(),
        [](const SemanticHit& left, const SemanticHit& right) {
            return left.similarity > right.similarity;
        });
    if (hits.size() > settings_.max_results) hits.resize(settings_.max_results);
    error.clear();
    return hits;
}

std::size_t SemanticMemory::indexed_count() const { return entries_.size(); }

std::string SemanticMemory::provider_id() const {
    return provider_ ? provider_->id() : std::string{};
}

} // namespace automind::ai
