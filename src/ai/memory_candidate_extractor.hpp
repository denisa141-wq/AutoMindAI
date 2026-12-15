#pragma once

#include "ai/local_knowledge_store.hpp"

#include <string>
#include <vector>

namespace automind::ai {

// A suggestion only. Extracted candidates are never persisted automatically.
struct MemoryCandidate {
    std::string title;
    std::string content;
    std::string source_text;
};

class MemoryCandidateExtractor final {
public:
    // Extracts only statements introduced by explicit memory/preference phrases.
    // This deliberately avoids broad inference from arbitrary conversation text.
    std::vector<MemoryCandidate> extract(const std::string& user_text) const;

    // Saves only after the caller has obtained an explicit approval for this
    // exact candidate. The caller supplies a unique ID and timestamp.
    StoreResult approve_and_save(LocalKnowledgeStore& store,
                                 const MemoryCandidate& candidate,
                                 bool user_approved,
                                 std::string id,
                                 std::string created_utc) const;
};

} // namespace automind::ai
