#pragma once

#include "ai/local_knowledge_store.hpp"
#include "ai/memory_repository.hpp"
#include "ai/interaction_mode_router.hpp"
#include "ai/model_provider.hpp"
#include "ai/persistent_vector_index.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <stop_token>
#include <vector>

namespace automind::ai {

struct ConversationSettings {
    std::string system_prompt;
    std::size_t max_history_messages{40};
    std::size_t max_memory_hits{5};
    std::size_t max_knowledge_hits{5};
    std::size_t max_semantic_knowledge_hits{5};
    std::size_t max_semantic_context_bytes{8U * 1024U};
    std::size_t max_retrieved_context_bytes{16U * 1024U};
    bool include_confirmed_memory{true};
    GenerationOptions generation;
};

struct ConversationResult {
    bool success{false};
    std::string answer;
    std::string error;
};

class ConversationEngine final {
public:
    explicit ConversationEngine(
        std::shared_ptr<IModelProvider> provider,
        ConversationSettings settings = {},
        std::shared_ptr<LocalKnowledgeStore> memory_store = {},
        std::shared_ptr<LocalKnowledgeStore> knowledge_store = {},
        std::shared_ptr<class KnowledgeRetrievalPipeline> retrieval_pipeline = {});

    // Structured repository binding is additive; the legacy LocalKnowledgeStore
    // constructor remains source-compatible and is used as the offline fallback.
    ConversationEngine(std::shared_ptr<IModelProvider> provider,
        ConversationSettings settings, MemoryRepositoryBinding memory_repository,
        std::shared_ptr<LocalKnowledgeStore> knowledge_store = {},
        std::shared_ptr<class KnowledgeRetrievalPipeline> retrieval_pipeline = {});

    ConversationResult send(std::string user_text);
    ConversationResult send(std::string user_text, std::stop_token cancellation);
    void reset();
    std::vector<ChatMessage> history() const;
    // Restore only user/assistant turns; system prompts are always rebuilt locally.
    StoreResult restore_history(std::vector<ChatMessage> history);
    std::string provider_id() const;
    std::string semantic_embedding_provider_id() const;
    InteractionMode interaction_mode() const;
    bool automatic_interaction_mode() const;
    void set_interaction_mode(InteractionMode mode);
    void use_automatic_interaction_mode();

    // Persisting a personal fact requires an explicit consent argument.
    StoreResult remember(KnowledgeRecord record, bool user_consented);
    MemoryRepositoryResult remember(MemoryRecord record, bool user_consented);
    StoreResult forget(const std::string& id);
    StoreResult add_knowledge(KnowledgeRecord record);
    VectorIndexResult rebuild_semantic_knowledge_index(std::stop_token cancellation = {});

private:
    std::vector<ChatMessage> build_context_locked(const std::string& query) const;
    void trim_history_locked();

    std::shared_ptr<IModelProvider> provider_;
    ConversationSettings settings_;
    std::shared_ptr<LocalKnowledgeStore> memory_store_;
    std::shared_ptr<IMemoryRepository> memory_repository_;
    std::shared_ptr<LocalKnowledgeStore> knowledge_store_;
    std::shared_ptr<class KnowledgeRetrievalPipeline> retrieval_pipeline_;
    mutable std::mutex mutex_;
    std::mutex send_mutex_;
    std::uint64_t history_revision_{0};
    std::vector<ChatMessage> history_;
    InteractionModeRouter mode_router_;
    bool automatic_interaction_mode_{true};
};

} // namespace automind::ai
