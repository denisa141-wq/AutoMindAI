#pragma once

#include "ai/hybrid_search.hpp"
#include "ai/source_provenance.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace automind::ai {

struct RagContextOptions {
    std::size_t max_context_bytes{12000};
    std::size_t max_documents{8};
    double minimum_score{0.0};
    bool include_source_details{true};
};

struct RagCitation {
    std::string marker;
    std::string record_id;
    std::string title;
    std::string source_id;
    std::string source_title;
    std::string source_uri;
    bool truncated{false};
};

struct RagContextResult {
    bool success{false};
    std::string error;
    std::string context;
    std::vector<RagCitation> citations;
    std::size_t omitted_documents{0};
};

class RagContextBuilder final {
public:
    explicit RagContextBuilder(const SourceProvenance* provenance = nullptr);

    RagContextResult build(const std::string& query,
                           const std::vector<HybridSearchHit>& hits,
                           const RagContextOptions& options = {}) const;

private:
    const SourceProvenance* provenance_;
};

} // namespace automind::ai
