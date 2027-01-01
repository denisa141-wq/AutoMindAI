#pragma once

#include "ai/openai_compatible_provider.hpp"

namespace automindai {

class LocalModelHttpTransport final : public automind::ai::IHttpTransport {
public:
    [[nodiscard]] automind::ai::HttpResponse post(
        const automind::ai::HttpRequest& request) override;
    [[nodiscard]] automind::ai::HttpResponse post_cancellable(
        const automind::ai::HttpRequest& request,
        std::stop_token cancellation) override;
};

} // namespace automindai
