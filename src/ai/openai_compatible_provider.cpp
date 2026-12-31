#include "ai/openai_compatible_provider.hpp"
#include "ai/openai_compatible_embedding_provider.hpp"

#include <algorithm>
#include <cstddef>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <variant>

namespace automind::ai {
namespace {

std::string json_escape(const std::string& value) {
    std::ostringstream out;
    for (unsigned char ch : value) {
        switch (ch) {
        case '"': out << "\\\""; break;
        case '\\': out << "\\\\"; break;
        case '\b': out << "\\b"; break;
        case '\f': out << "\\f"; break;
        case '\n': out << "\\n"; break;
        case '\r': out << "\\r"; break;
        case '\t': out << "\\t"; break;
        default:
            if (ch < 0x20) {
                out << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                    << static_cast<unsigned int>(ch) << std::dec;
            } else {
                out << static_cast<char>(ch);
            }
        }
    }
    return out.str();
}

void append_utf8(std::string& out, unsigned int cp) {
    if (cp <= 0x7f) out.push_back(static_cast<char>(cp));
    else if (cp <= 0x7ff) {
        out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else if (cp <= 0xffff) {
        out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else {
        out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    }
}

int hex_value(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

bool read_json_string(const std::string& json, std::size_t quote,
                      std::string& value, std::size_t* after = nullptr) {
    if (quote >= json.size() || json[quote] != '"') return false;
    value.clear();
    for (std::size_t i = quote + 1; i < json.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(json[i]);
        if (ch == '"') {
            if (after) *after = i + 1;
            return true;
        }
        if (ch != '\\') {
            if (ch < 0x20) return false;
            value.push_back(static_cast<char>(ch));
            continue;
        }
        if (++i >= json.size()) return false;
        switch (json[i]) {
        case '"': value.push_back('"'); break;
        case '\\': value.push_back('\\'); break;
        case '/': value.push_back('/'); break;
        case 'b': value.push_back('\b'); break;
        case 'f': value.push_back('\f'); break;
        case 'n': value.push_back('\n'); break;
        case 'r': value.push_back('\r'); break;
        case 't': value.push_back('\t'); break;
        case 'u': {
            if (i + 4 >= json.size()) return false;
            unsigned int cp = 0;
            for (int n = 0; n < 4; ++n) {
                const int digit = hex_value(json[++i]);
                if (digit < 0) return false;
                cp = (cp << 4) | static_cast<unsigned int>(digit);
            }
            if (cp >= 0xd800 && cp <= 0xdbff) {
                if (i + 6 >= json.size() || json[i + 1] != '\\' ||
                    json[i + 2] != 'u') return false;
                i += 2;
                unsigned int low = 0;
                for (int n = 0; n < 4; ++n) {
                    const int digit = hex_value(json[++i]);
                    if (digit < 0) return false;
                    low = (low << 4) | static_cast<unsigned int>(digit);
                }
                if (low < 0xdc00 || low > 0xdfff) return false;
                cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
            } else if (cp >= 0xdc00 && cp <= 0xdfff) {
                return false;
            }
            append_utf8(value, cp);
            break;
        }
        default: return false;
        }
    }
    return false;
}

struct JsonValue {
    using Array = std::vector<JsonValue>;
    using Object = std::vector<std::pair<std::string, JsonValue>>;
    std::variant<std::nullptr_t, bool, double, std::string, Array, Object> value;
};

class JsonParser {
public:
    explicit JsonParser(const std::string& input) : input_(input) {}
    bool parse(JsonValue& output) {
        skip_ws();
        if (!parse_value(output, 0)) return false;
        skip_ws();
        return position_ == input_.size();
    }
private:
    void skip_ws() {
        while (position_ < input_.size() &&
               (input_[position_] == ' ' || input_[position_] == '\t' ||
                input_[position_] == '\r' || input_[position_] == '\n')) ++position_;
    }
    bool consume(char ch) {
        skip_ws();
        if (position_ >= input_.size() || input_[position_] != ch) return false;
        ++position_;
        return true;
    }
    bool parse_string(std::string& out) {
        if (position_ >= input_.size() || input_[position_] != '"') return false;
        const std::size_t quote_position = position_;
        ++position_;
        std::size_t after_quote = position_;
        if (!read_json_string(input_, quote_position, out, &after_quote)) return false;
        position_ = after_quote;
        return true;
    }
    bool parse_value(JsonValue& out, unsigned depth) {
        if (depth > 64 || position_ >= input_.size()) return false;
        skip_ws();
        if (position_ >= input_.size()) return false;
        const char ch = input_[position_];
        if (ch == '"') {
            std::string value;
            if (!parse_string(value)) return false;
            out.value = std::move(value);
            return true;
        }
        if (ch == '{') {
            ++position_;
            JsonValue::Object object;
            skip_ws();
            if (consume('}')) { out.value = std::move(object); return true; }
            for (;;) {
                skip_ws();
                std::string key;
                if (!parse_string(key) || !consume(':')) return false;
                JsonValue value;
                if (!parse_value(value, depth + 1)) return false;
                object.emplace_back(std::move(key), std::move(value));
                skip_ws();
                if (consume('}')) break;
                if (!consume(',')) return false;
            }
            out.value = std::move(object);
            return true;
        }
        if (ch == '[') {
            ++position_;
            JsonValue::Array array;
            skip_ws();
            if (consume(']')) { out.value = std::move(array); return true; }
            for (;;) {
                JsonValue value;
                if (!parse_value(value, depth + 1)) return false;
                array.push_back(std::move(value));
                skip_ws();
                if (consume(']')) break;
                if (!consume(',')) return false;
            }
            out.value = std::move(array);
            return true;
        }
        if (input_.compare(position_, 4, "true") == 0) {
            position_ += 4; out.value = true; return true;
        }
        if (input_.compare(position_, 5, "false") == 0) {
            position_ += 5; out.value = false; return true;
        }
        if (input_.compare(position_, 4, "null") == 0) {
            position_ += 4; out.value = nullptr; return true;
        }
        const auto begin = position_;
        if (input_[position_] == '-') ++position_;
        if (position_ >= input_.size()) return false;
        if (input_[position_] == '0') ++position_;
        else {
            if (input_[position_] < '1' || input_[position_] > '9') return false;
            while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') ++position_;
        }
        if (position_ < input_.size() && input_[position_] == '.') {
            ++position_;
            const auto digits = position_;
            while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') ++position_;
            if (digits == position_) return false;
        }
        if (position_ < input_.size() && (input_[position_] == 'e' || input_[position_] == 'E')) {
            ++position_;
            if (position_ < input_.size() && (input_[position_] == '+' || input_[position_] == '-')) ++position_;
            const auto digits = position_;
            while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') ++position_;
            if (digits == position_) return false;
        }
        try { out.value = std::stod(input_.substr(begin, position_ - begin)); }
        catch (...) { return false; }
        return true;
    }
    const std::string& input_;
    std::size_t position_{0};
};

const JsonValue* object_field(const JsonValue& value, const std::string& key) {
    const auto* object = std::get_if<JsonValue::Object>(&value.value);
    if (!object) return nullptr;
    for (const auto& entry : *object) if (entry.first == key) return &entry.second;
    return nullptr;
}

std::string json_error_message(const std::string& body) {
    JsonValue root;
    if (!JsonParser(body).parse(root)) return {};
    const auto* error = object_field(root, "error");
    if (!error) return {};
    const auto* message = object_field(*error, "message");
    if (!message) return {};
    const auto* text = std::get_if<std::string>(&message->value);
    return text ? *text : std::string{};
}

bool extract_chat_content(const std::string& body, std::string& content) {
    JsonValue root;
    if (!JsonParser(body).parse(root)) return false;
    const auto* choices_value = object_field(root, "choices");
    if (!choices_value) return false;
    const auto* choices = std::get_if<JsonValue::Array>(&choices_value->value);
    if (!choices || choices->empty()) return false;
    const auto* message = object_field(choices->front(), "message");
    if (!message) return false;
    const auto* content_value = object_field(*message, "content");
    if (!content_value) return false;
    if (const auto* text = std::get_if<std::string>(&content_value->value)) {
        if (text->empty()) return false;
        content = *text;
        return true;
    }
    // OpenAI-compatible multimodal responses may represent message content as
    // typed parts. This text-only client extracts only explicit text blocks;
    // image/audio/video payloads are intentionally not interpreted as text.
    const auto* parts = std::get_if<JsonValue::Array>(&content_value->value);
    if (!parts) return false;
    content.clear();
    for (const auto& part : *parts) {
        const auto* type_value = object_field(part, "type");
        const auto* type = type_value ? std::get_if<std::string>(&type_value->value) : nullptr;
        if (!type || *type != "text") continue;
        const auto* text_value = object_field(part, "text");
        const auto* text = text_value ? std::get_if<std::string>(&text_value->value) : nullptr;
        if (!text || text->empty()) continue;
        if (!content.empty()) content.push_back('\n');
        content += *text;
    }
    return !content.empty();
}

bool is_loopback_http_endpoint(const std::string& url) {
    const auto starts_with_host = [&url](const std::string& prefix) {
        if (url.compare(0, prefix.size(), prefix) != 0) return false;
        return url.size() == prefix.size() || url[prefix.size()] == '/' ||
               url[prefix.size()] == ':' || url[prefix.size()] == '?';
    };
    return starts_with_host("http://127.0.0.1") ||
           starts_with_host("http://localhost") ||
           starts_with_host("http://[::1]");
}

bool is_https_endpoint(const std::string& url) {
    return url.rfind("https://", 0) == 0;
}

std::string make_endpoint(std::string base_url) {
    while (!base_url.empty() && base_url.back() == '/') base_url.pop_back();
    constexpr const char* suffix = "/chat/completions";
    constexpr std::size_t suffix_size = sizeof("/chat/completions") - 1U;
    if (base_url.size() >= suffix_size &&
        base_url.compare(base_url.size() - suffix_size, suffix_size, suffix) == 0) {
        return base_url;
    }
    return base_url + suffix;
}

std::string role_name(MessageRole role) {
    switch (role) {
    case MessageRole::System: return "system";
    case MessageRole::User: return "user";
    case MessageRole::Assistant: return "assistant";
    }
    return "user";
}

std::string make_request_body(const std::string& model,
                              const std::vector<ChatMessage>& messages,
                              const GenerationOptions& options) {
    std::ostringstream out;
    out << "{\"model\":\"" << json_escape(model) << "\",\"messages\":[";
    for (std::size_t i = 0; i < messages.size(); ++i) {
        if (i) out << ',';
        out << "{\"role\":\"" << role_name(messages[i].role)
            << "\",\"content\":\"" << json_escape(messages[i].content) << "\"}";
    }
    out << "],\"temperature\":" << std::setprecision(6) << options.temperature
        << ",\"max_tokens\":" << options.max_output_tokens << '}';
    return out.str();
}

} // namespace

OpenAICompatibleProvider::OpenAICompatibleProvider(
    std::shared_ptr<IHttpTransport> transport, OpenAICompatibleSettings settings)
    : transport_(std::move(transport)), settings_(std::move(settings)) {
    if (!transport_) throw std::invalid_argument("HTTP transport is required");
    if (settings_.base_url.empty()) throw std::invalid_argument("API base URL is required");
    if (settings_.model.empty()) throw std::invalid_argument("Model name is required");
    if (settings_.timeout.count() <= 0) settings_.timeout = std::chrono::milliseconds{30000};
}

std::string_view OpenAICompatibleProvider::id() const noexcept {
    return "openai-compatible";
}

GenerationResult OpenAICompatibleProvider::generate(
    const std::vector<ChatMessage>& messages, const GenerationOptions& options) {
    return generate_cancellable(messages, options, {});
}

GenerationResult OpenAICompatibleProvider::generate_cancellable(
    const std::vector<ChatMessage>& messages, const GenerationOptions& options,
    std::stop_token cancellation) {
    if (cancellation.stop_requested()) return {false, {}, "Generation cancelled"};
    const bool local_loopback = is_loopback_http_endpoint(settings_.base_url);
    if (!local_loopback && !is_https_endpoint(settings_.base_url)) {
        return {false, {}, "Non-loopback AI endpoints must use HTTPS"};
    }
    if (settings_.api_key.empty() && !local_loopback) {
        return {false, {}, "API key is not configured for a non-local endpoint"};
    }
    if (messages.empty()) return {false, {}, "At least one chat message is required"};
    if (!std::isfinite(options.temperature) || options.temperature < 0.0 ||
        options.temperature > 2.0 || options.max_output_tokens == 0 ||
        options.max_output_tokens > 131072) {
        return {false, {}, "Generation options are outside supported limits"};
    }

    HttpRequest request;
    request.url = make_endpoint(settings_.base_url);
    request.timeout = settings_.timeout;
    if (!settings_.api_key.empty()) {
        request.headers.emplace_back("Authorization", "Bearer " + settings_.api_key);
    }
    request.headers.emplace_back("Content-Type", "application/json");
    request.headers.emplace_back("Accept", "application/json");
    request.body = make_request_body(settings_.model, messages, options);

    const auto response = transport_->post_cancellable(request, cancellation);
    if (cancellation.stop_requested()) return {false, {}, "Generation cancelled"};
    constexpr std::size_t max_response_bytes = 4U * 1024U * 1024U;
    if (response.body.size() > max_response_bytes) {
        return {false, {}, "AI API response exceeds the 4 MiB safety limit"};
    }
    if (response.status_code == 0) {
        return {false, {}, response.transport_error.empty()
            ? "AI API transport failed before receiving an HTTP response"
            : response.transport_error};
    }
    if (response.status_code < 200 || response.status_code >= 300) {
        auto message = json_error_message(response.body);
        if (message.empty()) message = "HTTP request failed";
        return {false, {}, "AI API error (HTTP " +
            std::to_string(response.status_code) + "): " + message};
    }

    std::string answer;
    if (!extract_chat_content(response.body, answer)) {
        return {false, {}, "AI API returned an invalid or unsupported chat completion JSON response"};
    }
    return {true, std::move(answer), {}};
}


namespace {
std::string make_embeddings_endpoint(std::string base_url) {
    while (!base_url.empty() && base_url.back() == '/') base_url.pop_back();
    constexpr const char* suffix = "/embeddings";
    constexpr std::size_t suffix_size = sizeof("/embeddings") - 1U;
    if (base_url.size() >= suffix_size &&
        base_url.compare(base_url.size() - suffix_size, suffix_size, suffix) == 0) {
        return base_url;
    }
    return base_url + suffix;
}

std::string make_embedding_request_body(const std::string& model,
                                        const std::string& input) {
    return "{\"model\":\"" + json_escape(model) +
           "\",\"input\":\"" + json_escape(input) + "\"}";
}

std::vector<float> extract_embedding(const std::string& body) {
    JsonValue root;
    if (!JsonParser(body).parse(root)) {
        throw std::runtime_error("Embedding API returned invalid JSON");
    }
    const auto* data_value = object_field(root, "data");
    const auto* data = data_value
        ? std::get_if<JsonValue::Array>(&data_value->value) : nullptr;
    if (!data || data->size() != 1U) {
        throw std::runtime_error("Embedding API response must contain exactly one data item");
    }
    const auto* embedding_value = object_field(data->front(), "embedding");
    const auto* embedding = embedding_value
        ? std::get_if<JsonValue::Array>(&embedding_value->value) : nullptr;
    if (!embedding || embedding->empty() || embedding->size() > 65536U) {
        throw std::runtime_error("Embedding API returned an invalid vector dimension");
    }

    std::vector<float> result;
    result.reserve(embedding->size());
    for (const auto& component : *embedding) {
        const auto* number = std::get_if<double>(&component.value);
        if (!number || !std::isfinite(*number) ||
            *number > static_cast<double>(std::numeric_limits<float>::max()) ||
            *number < -static_cast<double>(std::numeric_limits<float>::max())) {
            throw std::runtime_error("Embedding API returned a non-numeric or non-finite vector component");
        }
        result.push_back(static_cast<float>(*number));
    }
    return result;
}
} // namespace

OpenAICompatibleEmbeddingProvider::OpenAICompatibleEmbeddingProvider(
    std::shared_ptr<IHttpTransport> transport, OpenAICompatibleSettings settings)
    : transport_(std::move(transport)), settings_(std::move(settings)) {
    if (!transport_) throw std::invalid_argument("HTTP transport is required");
    if (settings_.base_url.empty()) throw std::invalid_argument("Embedding API base URL is required");
    if (settings_.model.empty()) throw std::invalid_argument("Embedding model name is required");
    if (settings_.timeout.count() <= 0) settings_.timeout = std::chrono::milliseconds{30000};
}

std::string OpenAICompatibleEmbeddingProvider::id() const {
    return "openai-compatible-embedding:" + settings_.model + "@" + settings_.base_url;
}

std::vector<float> OpenAICompatibleEmbeddingProvider::embed(const std::string& text) {
    return embed_cancellable(text, {});
}

std::vector<float> OpenAICompatibleEmbeddingProvider::embed_cancellable(
    const std::string& text, std::stop_token cancellation) {
    if (cancellation.stop_requested()) throw std::runtime_error("Embedding cancelled");
    if (text.empty()) throw std::invalid_argument("Embedding input must not be empty");
    constexpr std::size_t max_input_bytes = 64U * 1024U;
    if (text.size() > max_input_bytes) {
        throw std::invalid_argument("Embedding input exceeds the 64 KiB safety limit");
    }

    const bool local_loopback = is_loopback_http_endpoint(settings_.base_url);
    if (!local_loopback && !is_https_endpoint(settings_.base_url)) {
        throw std::runtime_error("Non-loopback embedding endpoints must use HTTPS");
    }
    if (settings_.api_key.empty() && !local_loopback) {
        throw std::runtime_error("API key is not configured for a non-local embedding endpoint");
    }

    HttpRequest request;
    request.url = make_embeddings_endpoint(settings_.base_url);
    request.timeout = settings_.timeout;
    if (!settings_.api_key.empty()) {
        request.headers.emplace_back("Authorization", "Bearer " + settings_.api_key);
    }
    request.headers.emplace_back("Content-Type", "application/json");
    request.headers.emplace_back("Accept", "application/json");
    request.body = make_embedding_request_body(settings_.model, text);

    const auto response = transport_->post_cancellable(request, cancellation);
    if (cancellation.stop_requested()) throw std::runtime_error("Embedding cancelled");
    constexpr std::size_t max_response_bytes = 4U * 1024U * 1024U;
    if (response.body.size() > max_response_bytes) {
        throw std::runtime_error("Embedding API response exceeds the 4 MiB safety limit");
    }
    if (response.status_code == 0) {
        throw std::runtime_error(response.transport_error.empty()
            ? "Embedding API transport failed before receiving an HTTP response"
            : response.transport_error);
    }
    if (response.status_code < 200 || response.status_code >= 300) {
        auto message = json_error_message(response.body);
        if (message.empty()) message = "HTTP request failed";
        throw std::runtime_error("Embedding API error (HTTP " +
            std::to_string(response.status_code) + "): " + message);
    }
    return extract_embedding(response.body);
}

} // namespace automind::ai
