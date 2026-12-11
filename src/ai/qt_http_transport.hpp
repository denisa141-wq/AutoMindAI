#pragma once

#include "ai/openai_compatible_provider.hpp"
#include <stop_token>

namespace automind::ai {

// Synchronous HTTPS transport for desktop builds with Qt Network.
// Qt's default TLS certificate verification remains enabled.
class QtHttpTransport final : public IHttpTransport {
public:
    HttpResponse post(const HttpRequest& request) override;
    HttpResponse post_cancellable(const HttpRequest& request, std::stop_token cancellation) override;
};

} // namespace automind::ai
