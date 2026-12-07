#pragma once

#include "ai/openai_compatible_provider.hpp"

namespace automind::ai {

// Synchronous HTTPS transport for desktop builds with Qt Network.
// Qt's default TLS certificate verification remains enabled.
class QtHttpTransport final : public IHttpTransport {
public:
    HttpResponse post(const HttpRequest& request) override;
};

} // namespace automind::ai
