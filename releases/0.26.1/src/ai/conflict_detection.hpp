#pragma once

#include "ai/local_knowledge_store.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace automind::ai {

// A normalized, explicitly extracted claim. This module deliberately does not
// pretend to understand arbitrary natural language; callers provide the fields.
struct FactClaim {
    std::string record_id;
    std::string subject;
    std::string predicate;
    std::string value;
    bool negated{false};
    double confidence{1.0};
};

enum class ConflictKind { DifferentValues, OppositePolarity };

struct KnowledgeConflict {
    FactClaim first;
    FactClaim second;
    ConflictKind kind{ConflictKind::DifferentValues};
    double confidence{0.0};
    std::string explanation;
};

struct ConflictScanOptions {
    std::size_t max_conflicts{500};
    double minimum_claim_confidence{0.5};
};

class ConflictDetector final {
public:
    std::vector<KnowledgeConflict> detect(
        const std::vector<FactClaim>& claims,
        const ConflictScanOptions& options = {}) const;

    // Convenience check: only claims explicitly attached to existing records
    // are accepted. It does not infer claims from free-form text.
    std::vector<KnowledgeConflict> detect_for_store(
        const LocalKnowledgeStore& store,
        const std::vector<FactClaim>& claims,
        const ConflictScanOptions& options = {}) const;
};

} // namespace automind::ai
