#include "ai/hybrid_model_provider.hpp"

#include <exception>
#include <string>

namespace automind::ai {

HybridModelProvider::HybridModelProvider(
    std::shared_ptr<IModelProvider> local_provider,
    std::shared_ptr<IModelProvider> cloud_provider,
    HybridProviderSettings settings)
    : local_provider_(std::move(local_provider)),
      cloud_provider_(std::move(cloud_provider)),
      settings_(settings) {}

std::string_view HybridModelProvider::id() const noexcept {
    return "hybrid";
}

void HybridModelProvider::set_settings(HybridProviderSettings settings) {
    std::lock_guard lock(settings_mutex_);
    settings_ = settings;
}

GenerationResult HybridModelProvider::invoke(
    const std::shared_ptr<IModelProvider>& provider,
    const std::vector<ChatMessage>& messages,
    const GenerationOptions& options) const {
    if (!provider) {
        return {false, {}, "Selected AI provider is not configured"};
    }
    try {
        auto result = provider->generate(messages, options);
        if (!result.success && result.error.empty()) {
            result.error = "AI provider returned an unsuccessful result";
        }
        if (result.success && result.content.empty()) {
            return {false, {}, "AI provider returned an empty response"};
        }
        return result;
    } catch (const std::exception& error) {
        return {false, {}, std::string("AI provider exception: ") + error.what()};
    } catch (...) {
        return {false, {}, "AI provider raised an unknown exception"};
    }
}

GenerationResult HybridModelProvider::generate(
    const std::vector<ChatMessage>& messages,
    const GenerationOptions& options) {
    HybridProviderSettings settings;
    {
        std::lock_guard lock(settings_mutex_);
        settings = settings_;
    }
    const bool cloud_first = settings.primary == HybridPrimary::Cloud;
    const auto& primary = cloud_first ? cloud_provider_ : local_provider_;
    const auto& secondary = cloud_first ? local_provider_ : cloud_provider_;

    auto result = invoke(primary, messages, options);
    if (result.success) {
        return result;
    }

    // Only local-to-cloud failover sends user context off-device. It requires
    // an explicit opt-in and is never inferred from a transport failure.
    const bool cloud_fallback = !cloud_first && settings.allow_cloud_fallback;
    const bool local_fallback = cloud_first && settings.allow_local_fallback &&
        static_cast<bool>(local_provider_);
    if (!secondary || (!cloud_fallback && !local_fallback)) {
        return result;
    }

    auto fallback = invoke(secondary, messages, options);
    if (fallback.success) {
        return fallback;
    }

    const std::string primary_error = result.error.empty()
        ? "Primary AI provider failed" : result.error;
    const std::string fallback_error = fallback.error.empty()
        ? "Fallback AI provider failed" : fallback.error;
    return {false, {}, primary_error + "; fallback: " + fallback_error};
}

} // namespace automind::ai
