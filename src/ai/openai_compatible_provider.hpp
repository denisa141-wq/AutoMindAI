#pragma once

#include "ai/model_provider.hpp"

#include <chrono>
#include <memory>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

namespace automind::ai {

struct HttpRequest {
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    std::chrono::milliseconds timeout{30000};
};

struct HttpResponse {
    long status_code{0};
    std::string body;
    std::string transport_error;

    HttpResponse() = default;
    HttpResponse(long status, std::string response_body,
                 std::string error = {})
        : status_code(status),
          body(std::move(response_body)),
          transport_error(std::move(error)) {}
};

class IHttpTransport {
public:
    virtual ~IHttpTransport() = default;
    virtual HttpResponse post(const HttpRequest& request) = 0;
    virtual HttpResponse post_cancellable(const HttpRequest& request, std::stop_token cancellation) {
        if (cancellation.stop_requested()) return {0, {}, "HTTP request cancelled"};
        auto response = post(request);
        if (cancellation.stop_requested()) return {0, {}, "HTTP request cancelled"};
        return response;
    }
};

struct OpenAICompatibleSettings {
    std::string base_url{"https://api.openai.com/v1"};
    std::string api_key;
    std::string model{"gpt-4o-mini"};
    std::chrono::milliseconds timeout{30000};
};

class OpenAICompatibleProvider final : public IModelProvider {
public:
    OpenAICompatibleProvider(std::shared_ptr<IHttpTransport> transport,
                             OpenAICompatibleSettings settings);

    std::string_view id() const noexcept override;
    GenerationResult generate(const std::vector<ChatMessage>& messages,
                              const GenerationOptions& options) override;
    GenerationResult generate_cancellable(const std::vector<ChatMessage>& messages,
        const GenerationOptions& options, std::stop_token cancellation) override;

private:
    std::shared_ptr<IHttpTransport> transport_;
    OpenAICompatibleSettings settings_;
};

} // namespace automind::ai
