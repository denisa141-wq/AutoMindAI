#pragma once

#include "ai/model_provider.hpp"
#include "ai/openai_compatible_provider.hpp"

#include <chrono>
#include <memory>
#include <stop_token>
#include <string>
#include <vector>

namespace automind::ai {

struct AnthropicSettings {
    std::string base_url{"https://api.anthropic.com"};
    std::string api_key;
    std::string model{"claude-sonnet-5-5"};
    std::string api_version{"2026-10-21"};
    std::chrono::milliseconds timeout{30000};
};

class AnthropicProvider final : public IModelProvider {
public:
    AnthropicProvider(std::shared_ptr<IHttpTransport> transport, AnthropicSettings settings);
    std::string_view id() const noexcept override;
    GenerationResult generate(const std::vector<ChatMessage>& messages,
                              const GenerationOptions& options) override;
    GenerationResult generate_cancellable(const std::vector<ChatMessage>& messages,
        const GenerationOptions& options, std::stop_token cancellation) override;
private:
    std::shared_ptr<IHttpTransport> transport_;
    AnthropicSettings settings_;
};

} // namespace automind::ai
