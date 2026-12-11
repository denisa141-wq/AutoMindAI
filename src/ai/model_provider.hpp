#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <stop_token>
#include <vector>
namespace automind::ai {
enum class MessageRole { System, User, Assistant };
struct ChatMessage { MessageRole role{MessageRole::User}; std::string content; };
struct GenerationOptions { double temperature{0.7}; std::size_t max_output_tokens{2048}; };
struct GenerationResult { bool success{false}; std::string content; std::string error; };
class IModelProvider {
public:
 virtual ~IModelProvider()=default;
 virtual std::string_view id() const noexcept=0;
 virtual GenerationResult generate(const std::vector<ChatMessage>& messages,const GenerationOptions& options)=0;
 // Providers with cancellable transports override this. Legacy providers get cooperative checks.
 virtual GenerationResult generate_cancellable(const std::vector<ChatMessage>& messages,
     const GenerationOptions& options, std::stop_token cancellation) {
  if (cancellation.stop_requested()) return {false, {}, "Generation cancelled"};
  auto result = generate(messages, options);
  if (cancellation.stop_requested()) return {false, {}, "Generation cancelled"};
  return result;
 }
};
} // namespace automind::ai
