#include "ai/openai_compatible_provider.hpp"

#include <iostream>
#include <memory>
#include <stdexcept>
#include <stop_token>

using namespace automind::ai;

namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (!value) { ++failures; std::cerr << "FAIL line " << line << ": " << expression << '\n'; }
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)

class FakeTransport final : public IHttpTransport {
public:
    HttpResponse post(const HttpRequest& value) override {
        request = value;
        ++calls;
        return response;
    }
    HttpRequest request;
    HttpResponse response{200, R"({"choices":[{"message":{"content":"Привет, мир"}}]})"};
    int calls{0};
};


void rejects_cancelled_generation_before_transport() {
    auto transport = std::make_shared<FakeTransport>();
    OpenAICompatibleSettings settings;
    settings.api_key = "key";
    OpenAICompatibleProvider provider(transport, settings);
    std::stop_source cancellation;
    cancellation.request_stop();
    const auto result = provider.generate_cancellable(
        {{MessageRole::User, "Do not send"}}, {}, cancellation.get_token());
    CHECK(!result.success);
    CHECK(result.error == "Generation cancelled");
    CHECK(transport->calls == 0);
}

void sends_openai_compatible_request() {
    auto transport = std::make_shared<FakeTransport>();
    OpenAICompatibleSettings settings;
    settings.api_key = "test-secret";
    settings.model = "test-model";
    OpenAICompatibleProvider provider(transport, settings);
    const auto result = provider.generate({{MessageRole::User, "Hello \"AI\""}}, {});
    CHECK(result.success);
    CHECK(result.content == "Привет, мир");
    CHECK(provider.id() == "openai-compatible");
    CHECK(transport->request.url == "https://api.openai.com/v1/chat/completions");
    CHECK(transport->request.body.find("\"model\":\"test-model\"") != std::string::npos);
    CHECK(transport->request.body.find("Hello \\\"AI\\\"") != std::string::npos);
    CHECK(transport->request.headers.size() == 3);
    CHECK(transport->request.headers[0].second == "Bearer test-secret");
    CHECK(transport->calls == 1);
}

void supports_custom_compatible_endpoint() {
    auto transport = std::make_shared<FakeTransport>();
    OpenAICompatibleSettings settings;
    settings.base_url = "https://example.test/api/v1/";
    settings.api_key = "key";
    OpenAICompatibleProvider provider(transport, settings);
    CHECK(provider.generate({{MessageRole::User, "Hi"}}, {}).success);
    CHECK(transport->request.url == "https://example.test/api/v1/chat/completions");
}

void preserves_full_chat_completions_endpoint() {
    auto transport = std::make_shared<FakeTransport>();
    OpenAICompatibleSettings settings;
    settings.base_url = "https://example.test/v1/chat/completions";
    settings.api_key = "key";
    OpenAICompatibleProvider provider(transport, settings);
    CHECK(provider.generate({{MessageRole::User, "Hi"}}, {}).success);
    CHECK(transport->request.url == "https://example.test/v1/chat/completions");
}

void keyless_loopback_provider_sends_without_authorization_header() {
    auto transport = std::make_shared<FakeTransport>();
    OpenAICompatibleSettings settings;
    settings.base_url = "http://127.0.0.1:11434/v1";
    settings.model = "qwen2.5:7b";
    OpenAICompatibleProvider provider(transport, settings);
    const auto result = provider.generate({{MessageRole::User, "Локальный тест"}}, {});
    CHECK(result.success);
    CHECK(transport->request.url == "http://127.0.0.1:11434/v1/chat/completions");
    CHECK(transport->request.headers.size() == 2);
    CHECK(transport->request.headers[0].first == "Content-Type");
    CHECK(transport->calls == 1);
}

void keyless_remote_http_endpoint_is_rejected() {
    auto transport = std::make_shared<FakeTransport>();
    OpenAICompatibleSettings settings;
    settings.base_url = "http://example.com/v1";
    OpenAICompatibleProvider provider(transport, settings);
    const auto result = provider.generate({{MessageRole::User, "Hi"}}, {});
    CHECK(!result.success);
    CHECK(result.error.find("HTTPS") != std::string::npos);
    CHECK(transport->calls == 0);
}

void keyed_remote_http_endpoint_is_rejected() {
    auto transport = std::make_shared<FakeTransport>();
    OpenAICompatibleSettings settings;
    settings.base_url = "http://example.com/v1";
    settings.api_key = "must-not-leak";
    OpenAICompatibleProvider provider(transport, settings);
    const auto result = provider.generate({{MessageRole::User, "Hi"}}, {});
    CHECK(!result.success);
    CHECK(result.error.find("HTTPS") != std::string::npos);
    CHECK(transport->calls == 0);
}

void missing_key_does_not_send() {
    auto transport = std::make_shared<FakeTransport>();
    OpenAICompatibleSettings settings;
    OpenAICompatibleProvider provider(transport, settings);
    const auto result = provider.generate({{MessageRole::User, "Hi"}}, {});
    CHECK(!result.success);
    CHECK(result.error.find("API key") != std::string::npos);
    CHECK(transport->calls == 0);
}

void reports_api_errors_without_exposing_key() {
    auto transport = std::make_shared<FakeTransport>();
    transport->response = {401, R"({"error":{"message":"Invalid API key"}})"};
    OpenAICompatibleSettings settings;
    settings.api_key = "private-key-value";
    OpenAICompatibleProvider provider(transport, settings);
    const auto result = provider.generate({{MessageRole::User, "Hi"}}, {});
    CHECK(!result.success);
    CHECK(result.error.find("401") != std::string::npos);
    CHECK(result.error.find("Invalid API key") != std::string::npos);
    CHECK(result.error.find("private-key-value") == std::string::npos);
}

void rejects_malformed_success_response() {
    auto transport = std::make_shared<FakeTransport>();
    transport->response = {200, R"({"choices":[]})"};
    OpenAICompatibleSettings settings;
    settings.api_key = "key";
    OpenAICompatibleProvider provider(transport, settings);
    CHECK(!provider.generate({{MessageRole::User, "Hi"}}, {}).success);
}

void parses_nested_json_without_matching_decoy_text() {
    auto transport = std::make_shared<FakeTransport>();
    transport->response = {200,
        R"({"metadata":{"note":"choices message content are not response fields"},"choices":[{"index":0,"message":{"role":"assistant","content":"Line 1\nLine 2: \"quoted\""}}]})"};
    OpenAICompatibleSettings settings;
    settings.api_key = "key";
    OpenAICompatibleProvider provider(transport, settings);
    const auto result = provider.generate({{MessageRole::User, "Hi"}}, {});
    CHECK(result.success);
    CHECK(result.content == "Line 1\nLine 2: \"quoted\"");
}

void supports_qwen4_max_workspace_specific_endpoint_and_model_id() {
    auto transport = std::make_shared<FakeTransport>();
    OpenAICompatibleSettings settings;
    settings.base_url = "https://ws-auto-123.ap-southeast-1.maas.aliyuncs.com/compatible-mode/v1";
    settings.api_key = "region-scoped-test-key";
    settings.model = "qwen4-max";
    OpenAICompatibleProvider provider(transport, settings);
    const auto result = provider.generate({{MessageRole::System, "Be precise"},
                                           {MessageRole::User, "Check engine fault"}}, {});
    CHECK(result.success);
    CHECK(transport->request.url ==
        "https://ws-auto-123.ap-southeast-1.maas.aliyuncs.com/compatible-mode/v1/chat/completions");
    CHECK(transport->request.body.find("\"model\":\"qwen4-max\"") != std::string::npos);
    CHECK(transport->request.headers[0].second == "Bearer region-scoped-test-key");
}

void extracts_text_from_typed_chat_content_parts() {
    auto transport = std::make_shared<FakeTransport>();
    transport->response = {200, R"({"choices":[{"message":{"content":[{"type":"text","text":"Qwen4 text"},{"type":"image_url","image_url":{"url":"omitted"}},{"type":"text","text":"second line"}]}}]})"};
    OpenAICompatibleSettings settings;
    settings.base_url = "https://workspace.example/compatible-mode/v1";
    settings.api_key = "key";
    settings.model = "qwen4-35b-a3b";
    OpenAICompatibleProvider provider(transport, settings);
    const auto result = provider.generate({{MessageRole::User, "Hi"}}, {});
    CHECK(result.success);
    CHECK(result.content == "Qwen4 text\nsecond line");
}

void rejects_invalid_json_and_non_string_content() {
    auto transport = std::make_shared<FakeTransport>();
    OpenAICompatibleSettings settings;
    settings.api_key = "key";
    OpenAICompatibleProvider provider(transport, settings);
    transport->response = {200, R"({"choices":[{"message":{"content":"ok"}}]} trailing)"};
    CHECK(!provider.generate({{MessageRole::User, "Hi"}}, {}).success);
    transport->response = {200, R"({"choices":[{"message":{"content":null}}]})"};
    CHECK(!provider.generate({{MessageRole::User, "Hi"}}, {}).success);
}

void reports_transport_failure_without_http_status() {
    auto transport = std::make_shared<FakeTransport>();
    transport->response = {0, {}, "HTTPS request timed out"};
    OpenAICompatibleSettings settings;
    settings.api_key = "secret-token";
    OpenAICompatibleProvider provider(transport, settings);
    const auto result = provider.generate({{MessageRole::User, "Hi"}}, {});
    CHECK(!result.success);
    CHECK(result.error.find("timed out") != std::string::npos);
    CHECK(result.error.find("secret-token") == std::string::npos);
}

void rejects_oversized_response() {
    auto transport = std::make_shared<FakeTransport>();
    transport->response = {200, std::string(4U * 1024U * 1024U + 1U, ' ')};
    OpenAICompatibleSettings settings;
    settings.api_key = "key";
    OpenAICompatibleProvider provider(transport, settings);
    const auto result = provider.generate({{MessageRole::User, "Hi"}}, {});
    CHECK(!result.success);
    CHECK(result.error.find("4 MiB") != std::string::npos);
}
}

int main() {
    rejects_cancelled_generation_before_transport();
    sends_openai_compatible_request();
    supports_custom_compatible_endpoint();
    preserves_full_chat_completions_endpoint();
    missing_key_does_not_send();
    keyless_loopback_provider_sends_without_authorization_header();
    keyless_remote_http_endpoint_is_rejected();
    keyed_remote_http_endpoint_is_rejected();
    reports_api_errors_without_exposing_key();
    rejects_malformed_success_response();
    parses_nested_json_without_matching_decoy_text();
    supports_qwen4_max_workspace_specific_endpoint_and_model_id();
    extracts_text_from_typed_chat_content_parts();
    rejects_invalid_json_and_non_string_content();
    rejects_oversized_response();
    reports_transport_failure_without_http_status();
    if (failures) { std::cerr << failures << " provider tests failed\n"; return 1; }
    std::cout << "All OpenAI-compatible provider tests passed\n";
    return 0;
}
