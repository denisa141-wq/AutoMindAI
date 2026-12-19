#pragma once

#include "ai/openai_compatible_provider.hpp"
#include "ai/semantic_memory.hpp"

#include <memory>
#include <string>
#include <vector>

namespace automind::ai {

// OpenAI-compatible /embeddings adapter. It is optional and does not download
// models: the configured endpoint must already expose the selected embedding model.
class OpenAICompatibleEmbeddingProvider final : public IEmbeddingProvider {
public:
    OpenAICompatibleEmbeddingProvider(std::shared_ptr<IHttpTransport> transport,
                                      OpenAICompatibleSettings settings);

    std::string id() const override;
    std::vector<float> embed(const std::string& text) override;

private:
    std::shared_ptr<IHttpTransport> transport_;
    OpenAICompatibleSettings settings_;
};

} // namespace automind::ai
