#include "ai/openai_compatible_embedding_provider.hpp"

#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace automind::ai;

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

class FakeTransport final : public IHttpTransport {
public:
    HttpResponse response{200, R"({"object":"list","data":[{"object":"embedding","index":0,"embedding":[0.25,-0.5,1.0]}]})"};
    HttpRequest last_request;
    int calls{0};

    HttpResponse post(const HttpRequest& request) override {
        last_request = request;
        ++calls;
        return response;
    }
};

bool has_header(const HttpRequest& request, const std::string& name,
                const std::string& value) {
    for (const auto& header : request.headers) {
        if (header.first == name && header.second == value) return true;
    }
    return false;
}

void parses_vector_and_builds_request() {
    auto transport = std::make_shared<FakeTransport>();
    OpenAICompatibleSettings settings;
    settings.base_url = "http://127.0.0.1:11434/v1/";
    settings.model = "nomic-embed-text";
    settings.api_key = "local-test-key";
    OpenAICompatibleEmbeddingProvider provider(transport, settings);

    const auto vector = provider.embed("русский текст");
    require(vector.size() == 3, "embedding dimension");
    require(std::abs(vector[0] - 0.25F) < 0.0001F, "first component");
    require(std::abs(vector[1] + 0.5F) < 0.0001F, "second component");
    require(transport->last_request.url == "http://127.0.0.1:11434/v1/embeddings",
            "normalized embeddings endpoint");
    require(transport->last_request.body.find("\"model\":\"nomic-embed-text\"") != std::string::npos,
            "model is sent");
    require(transport->last_request.body.find("русский текст") != std::string::npos,
            "UTF-8 input is preserved");
    require(has_header(transport->last_request, "Authorization", "Bearer local-test-key"),
            "configured authorization header is sent");
    require(provider.id().find("nomic-embed-text") != std::string::npos,
            "provider id includes model identity");
}

void rejects_remote_http_without_credentials() {
    auto transport = std::make_shared<FakeTransport>();
    OpenAICompatibleSettings settings;
    settings.base_url = "http://192.0.2.10:11434/v1";
    settings.model = "embed-model";
    OpenAICompatibleEmbeddingProvider provider(transport, settings);
    bool rejected = false;
    try { (void)provider.embed("query"); }
    catch (const std::runtime_error&) { rejected = true; }
    require(rejected, "remote HTTP endpoint must be rejected");
    require(transport->calls == 0, "rejected endpoint must not be contacted");
}

void rejects_http_errors_and_invalid_vectors() {
    auto transport = std::make_shared<FakeTransport>();
    OpenAICompatibleSettings settings;
    settings.base_url = "http://localhost:11434/v1";
    settings.model = "embed-model";
    OpenAICompatibleEmbeddingProvider provider(transport, settings);

    transport->response = {401, R"({"error":{"message":"unauthorized"}})"};
    bool http_rejected = false;
    try { (void)provider.embed("query"); }
    catch (const std::runtime_error& error) {
        http_rejected = std::string(error.what()).find("unauthorized") != std::string::npos;
    }
    require(http_rejected, "HTTP error should preserve safe provider message");

    transport->response = {200, R"({"data":[{"embedding":[1.0,"bad"]}]})"};
    bool malformed_rejected = false;
    try { (void)provider.embed("query"); }
    catch (const std::runtime_error&) { malformed_rejected = true; }
    require(malformed_rejected, "non-numeric vector component must be rejected");

    transport->response = {200, R"({"data":[{"embedding":[]}]})"};
    bool empty_rejected = false;
    try { (void)provider.embed("query"); }
    catch (const std::runtime_error&) { empty_rejected = true; }
    require(empty_rejected, "empty embedding must be rejected");
}

void rejects_invalid_input_and_transport_failure() {
    auto transport = std::make_shared<FakeTransport>();
    OpenAICompatibleSettings settings;
    settings.base_url = "http://127.0.0.1:11434/v1";
    settings.model = "embed-model";
    OpenAICompatibleEmbeddingProvider provider(transport, settings);

    bool empty_rejected = false;
    try { (void)provider.embed(""); }
    catch (const std::runtime_error&) { empty_rejected = true; }
    require(empty_rejected, "empty input must be rejected");

    bool oversized_rejected = false;
    try { (void)provider.embed(std::string(65537, 'x')); }
    catch (const std::runtime_error&) { oversized_rejected = true; }
    require(oversized_rejected, "oversized input must be rejected");

    transport->response = {0, {}, "offline"};
    bool transport_rejected = false;
    try { (void)provider.embed("query"); }
    catch (const std::runtime_error& error) {
        transport_rejected = std::string(error.what()).find("offline") != std::string::npos;
    }
    require(transport_rejected, "transport failure must be reported");
}
}

int main() {
    try {
        parses_vector_and_builds_request();
        rejects_remote_http_without_credentials();
        rejects_http_errors_and_invalid_vectors();
        rejects_invalid_input_and_transport_failure();
        std::cout << "openai_compatible_embedding_provider_tests: all checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "openai_compatible_embedding_provider_tests: " << error.what() << '\n';
        return 1;
    }
}
