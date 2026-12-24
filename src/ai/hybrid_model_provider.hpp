#pragma once

#include "ai/model_provider.hpp"

#include <memory>
#include <mutex>

namespace automind::ai {

// Selects between a local model and a cloud model. Cloud fallback is disabled
// by default because callers must explicitly authorize sending conversation
// context outside the device.
enum class HybridPrimary { Local, Cloud };

struct HybridProviderSettings {
    HybridPrimary primary{HybridPrimary::Local};
    bool allow_cloud_fallback{false};
    // Cloud-first operation must not retry a local model under resource pressure.
    bool allow_local_fallback{true};
};

class HybridModelProvider final : public IModelProvider {
public:
    HybridModelProvider(std::shared_ptr<IModelProvider> local_provider,
                        std::shared_ptr<IModelProvider> cloud_provider,
                        HybridProviderSettings settings = {});

    std::string_view id() const noexcept override;
    void set_settings(HybridProviderSettings settings);
    GenerationResult generate(const std::vector<ChatMessage>& messages,
                              const GenerationOptions& options) override;

private:
    GenerationResult invoke(const std::shared_ptr<IModelProvider>& provider,
                            const std::vector<ChatMessage>& messages,
                            const GenerationOptions& options) const;

    std::shared_ptr<IModelProvider> local_provider_;
    std::shared_ptr<IModelProvider> cloud_provider_;
    HybridProviderSettings settings_;
    mutable std::mutex settings_mutex_;
};

} // namespace automind::ai
