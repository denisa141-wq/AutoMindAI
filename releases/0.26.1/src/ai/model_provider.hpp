#pragma once
#include <cstddef>
#include <string>
#include <string_view>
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
};
} // namespace automind::ai
