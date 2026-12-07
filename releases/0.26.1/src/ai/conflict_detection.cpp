#include "ai/conflict_detection.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace automind::ai {
namespace {
std::string normalize(std::string value) {
    auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char c) {
        return c <= 0x20;
    });
    auto last = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char c) {
        return c <= 0x20;
    }).base();
    if (first >= last) return {};
    value = std::string(first, last);
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    });
    return value;
}

bool valid(const FactClaim& claim) {
    return !claim.record_id.empty() && !normalize(claim.subject).empty() &&
           !normalize(claim.predicate).empty() && !normalize(claim.value).empty() &&
           std::isfinite(claim.confidence) && claim.confidence >= 0.0 &&
           claim.confidence <= 1.0;
}
}

std::vector<KnowledgeConflict> ConflictDetector::detect(
    const std::vector<FactClaim>& claims, const ConflictScanOptions& options) const {
    if (options.max_conflicts == 0 || !std::isfinite(options.minimum_claim_confidence) ||
        options.minimum_claim_confidence < 0.0 || options.minimum_claim_confidence > 1.0)
        return {};

    using Key = std::pair<std::string, std::string>;
    std::map<Key, std::vector<FactClaim>> groups;
    for (const auto& claim : claims) {
        if (!valid(claim) || claim.confidence < options.minimum_claim_confidence) continue;
        groups[{normalize(claim.subject), normalize(claim.predicate)}].push_back(claim);
    }

    std::vector<KnowledgeConflict> result;
    for (const auto& [key, group] : groups) {
        (void)key;
        for (std::size_t i = 0; i < group.size(); ++i) {
            for (std::size_t j = i + 1; j < group.size(); ++j) {
                const auto& a = group[i];
                const auto& b = group[j];
                if (a.record_id == b.record_id) continue;
                const bool same_value = normalize(a.value) == normalize(b.value);
                const bool opposite = a.negated != b.negated;
                if (same_value && !opposite) continue;

                const auto kind = same_value ? ConflictKind::OppositePolarity
                                             : ConflictKind::DifferentValues;
                const double confidence = std::min(a.confidence, b.confidence);
                result.push_back({a, b, kind, confidence,
                    same_value ? "Claims have opposite polarity for the same value"
                               : "Claims assign different values to the same subject and predicate"});
                if (result.size() >= options.max_conflicts) return result;
            }
        }
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.confidence != b.confidence) return a.confidence > b.confidence;
        return std::tie(a.first.record_id, a.second.record_id) <
               std::tie(b.first.record_id, b.second.record_id);
    });
    return result;
}

std::vector<KnowledgeConflict> ConflictDetector::detect_for_store(
    const LocalKnowledgeStore& store, const std::vector<FactClaim>& claims,
    const ConflictScanOptions& options) const {
    std::vector<std::string> ids;
    for (const auto& record : store.records()) ids.push_back(record.id);
    std::vector<FactClaim> confirmed;
    for (const auto& claim : claims) {
        if (std::find(ids.begin(), ids.end(), claim.record_id) != ids.end())
            confirmed.push_back(claim);
    }
    return detect(confirmed, options);
}

} // namespace automind::ai
