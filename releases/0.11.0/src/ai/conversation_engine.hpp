#pragma once
#include "ai/model_provider.hpp"
#include <memory>
#include <mutex>
#include <string>
#include <vector>
namespace automind::ai {
struct ConversationSettings { std::string system_prompt; std::size_t max_history_messages{40}; GenerationOptions generation; };
struct ConversationResult { bool success{false}; std::string answer; std::string error; };
class ConversationEngine final {
public:
 explicit ConversationEngine(std::shared_ptr<IModelProvider> provider,ConversationSettings settings={});
 ConversationResult send(std::string user_text);
 void reset();
 std::vector<ChatMessage> history() const;
 std::string provider_id() const;
private:
 std::vector<ChatMessage> build_context_locked() const;
 void trim_history_locked();
 std::shared_ptr<IModelProvider> provider_;
 ConversationSettings settings_;
 mutable std::mutex mutex_;
 std::vector<ChatMessage> history_;
};
} // namespace automind::ai
