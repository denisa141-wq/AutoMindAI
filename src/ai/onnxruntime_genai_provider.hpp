#pragma once

#include "ai/model_provider.hpp"

#include <memory>
#include <mutex>
#include <string>

namespace automind::ai {

struct OnnxRuntimeGenAISettings {
    std::string model_directory;
    std::string execution_provider{"follow_config"};
    int device_id{0};
};

class OnnxRuntimeGenAIProvider final : public IModelProvider {
public:
    explicit OnnxRuntimeGenAIProvider(OnnxRuntimeGenAISettings settings);
    ~OnnxRuntimeGenAIProvider() override;

    OnnxRuntimeGenAIProvider(const OnnxRuntimeGenAIProvider&) = delete;
    OnnxRuntimeGenAIProvider& operator=(const OnnxRuntimeGenAIProvider&) = delete;

    std::string_view id() const noexcept override;
    bool initialize();
    bool initialized() const noexcept;
    std::string initialization_error() const;
    static bool runtime_compiled_in() noexcept;

    GenerationResult generate(const std::vector<ChatMessage>& messages,
                              const GenerationOptions& options) override;

private:
    bool initialize_locked();
    struct Impl;
    OnnxRuntimeGenAISettings settings_;
    std::unique_ptr<Impl> impl_;
    mutable std::mutex mutex_;
    std::string initialization_error_;
};

} // namespace automind::ai
