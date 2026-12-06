#pragma once

#include "ai/local_knowledge_store.hpp"
#include "ai/memory_candidate_extractor.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace automind::ai {

enum class MemoryChangeKind { Create, Duplicate, Update, Merge };

struct MemoryProposal {
    MemoryChangeKind kind{MemoryChangeKind::Create};
    KnowledgeRecord proposed;
    std::string target_id;
    KnowledgeRecord previous;
    double similarity{0.0};
    std::string explanation;
};

struct MemoryCommitResult {
    bool success{false};
    bool changed{false};
    std::string error;
};

struct MemoryRevision {
    std::string timestamp_utc;
    std::string action;
    std::string record_id;
    std::string before_title;
    std::string before_content;
    std::string after_title;
    std::string after_content;
};

class MemoryRevisionJournal final {
public:
    explicit MemoryRevisionJournal(std::filesystem::path path);
    bool append(const MemoryRevision& revision, std::string& error);
    std::vector<MemoryRevision> read_all(std::string& error) const;

private:
    std::filesystem::path path_;
};

class MemoryReconciler final {
public:
    explicit MemoryReconciler(double duplicate_threshold = 0.90,
                              double update_threshold = 0.45);

    // Produces a proposal only. It never mutates the store.
    MemoryProposal propose(const MemoryCandidate& candidate,
                           const LocalKnowledgeStore& store,
                           std::string new_id,
                           std::string created_utc) const;

    // Applies only after explicit approval. Updates preserve the previous
    // version in the append-only journal before replacing the current record.
    MemoryCommitResult commit(const MemoryProposal& proposal,
                              LocalKnowledgeStore& store,
                              MemoryRevisionJournal& journal,
                              bool user_approved,
                              std::string timestamp_utc) const;

private:
    double duplicate_threshold_;
    double update_threshold_;
};

} // namespace automind::ai
