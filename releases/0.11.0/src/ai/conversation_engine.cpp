#include "ai/conversation_engine.hpp"
#include <cmath>
#include <exception>
#include <utility>
namespace automind::ai {
ConversationEngine::ConversationEngine(std::shared_ptr<IModelProvider> provider,ConversationSettings settings)
 :provider_(std::move(provider)),settings_(std::move(settings)) {
 if(settings_.max_history_messages==0) settings_.max_history_messages=2;
 if(!std::isfinite(settings_.generation.temperature)||settings_.generation.temperature<0.0||settings_.generation.temperature>2.0) settings_.generation.temperature=0.7;
 if(settings_.generation.max_output_tokens==0||settings_.generation.max_output_tokens>131072) settings_.generation.max_output_tokens=2048;
}
ConversationResult ConversationEngine::send(std::string user_text) {
 if(!provider_) return {false,{},"No AI model provider is configured"};
 if(user_text.empty()) return {false,{},"Message must not be empty"};
 if(user_text.size()>1024U*1024U) return {false,{},"Message exceeds the 1 MiB limit"};
 std::lock_guard lock(mutex_);
 auto candidate_history=history_;
 candidate_history.push_back({MessageRole::User,std::move(user_text)});
 while(candidate_history.size()>settings_.max_history_messages) candidate_history.erase(candidate_history.begin());
 std::vector<ChatMessage> context;
 context.reserve(candidate_history.size()+(settings_.system_prompt.empty()?0U:1U));
 if(!settings_.system_prompt.empty()) context.push_back({MessageRole::System,settings_.system_prompt});
 context.insert(context.end(),candidate_history.begin(),candidate_history.end());
 GenerationResult generated;
 try { generated=provider_->generate(context,settings_.generation); }
 catch(const std::exception& e) { return {false,{},std::string("Model provider threw an exception: ")+e.what()}; }
 catch(...) { return {false,{},"Model provider threw an unknown exception"}; }
 if(!generated.success) return {false,{},generated.error.empty()?"Model provider returned an unsuccessful result":generated.error};
 if(generated.content.empty()) return {false,{},"Model provider returned an empty response"};
 candidate_history.push_back({MessageRole::Assistant,generated.content});
 while(candidate_history.size()>settings_.max_history_messages) candidate_history.erase(candidate_history.begin());
 history_=std::move(candidate_history);
 return {true,std::move(generated.content),{}};
}
void ConversationEngine::reset(){std::lock_guard lock(mutex_);history_.clear();}
std::vector<ChatMessage> ConversationEngine::history() const {std::lock_guard lock(mutex_);return history_;}
std::string ConversationEngine::provider_id() const{return provider_?std::string(provider_->id()):std::string{};}
std::vector<ChatMessage> ConversationEngine::build_context_locked() const {
 std::vector<ChatMessage> context;
 context.reserve(history_.size()+(settings_.system_prompt.empty()?0U:1U));
 if(!settings_.system_prompt.empty()) context.push_back({MessageRole::System,settings_.system_prompt});
 context.insert(context.end(),history_.begin(),history_.end());
 return context;
}
void ConversationEngine::trim_history_locked(){while(history_.size()>settings_.max_history_messages) history_.erase(history_.begin());}
} // namespace automind::ai
