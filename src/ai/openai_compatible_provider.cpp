#include "ai/openai_compatible_provider.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>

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

std::string find_string_field(const std::string& json, const std::string& key,
                              std::size_t start = 0) {
    const std::string token = "\"" + key + "\"";
    const auto key_pos = json.find(token, start);
    if (key_pos == std::string::npos) return {};
    const auto colon = json.find(':', key_pos + token.size());
    if (colon == std::string::npos) return {};
    const auto quote = json.find('"', colon + 1);
    if (quote == std::string::npos) return {};
    std::string value;
    return read_json_string(json, quote, value) ? value : std::string{};
}

std::string make_endpoint(std::string base_url) {
    while (!base_url.empty() && base_url.back() == '/') base_url.pop_back();
    constexpr const char* suffix = "/chat/completions";
    constexpr std::size_t suffix_size = 16;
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
    if (settings_.api_key.empty()) return {false, {}, "API key is not configured"};
    if (messages.empty()) return {false, {}, "At least one chat message is required"};
    if (!std::isfinite(options.temperature) || options.temperature < 0.0 ||
        options.temperature > 2.0 || options.max_output_tokens == 0 ||
        options.max_output_tokens > 131072) {
        return {false, {}, "Generation options are outside supported limits"};
    }

    HttpRequest request;
    request.url = make_endpoint(settings_.base_url);
    request.timeout = settings_.timeout;
    request.headers = {
        {"Authorization", "Bearer " + settings_.api_key},
        {"Content-Type", "application/json"},
        {"Accept", "application/json"}
    };
    request.body = make_request_body(settings_.model, messages, options);

    const auto response = transport_->post(request);
    if (response.status_code < 200 || response.status_code >= 300) {
        auto message = find_string_field(response.body, "message");
        if (message.empty()) message = "HTTP request failed";
        return {false, {}, "AI API error (HTTP " +
            std::to_string(response.status_code) + "): " + message};
    }

    const auto choices = response.body.find("\"choices\"");
    const auto message = choices == std::string::npos
        ? std::string::npos : response.body.find("\"message\"", choices);
    const auto content = message == std::string::npos
        ? std::string::npos : response.body.find("\"content\"", message);
    if (content == std::string::npos) {
        return {false, {}, "AI API response does not contain choices[0].message.content"};
    }
    const auto colon = response.body.find(':', content);
    const auto quote = colon == std::string::npos
        ? std::string::npos : response.body.find('"', colon + 1);
    std::string answer;
    if (quote == std::string::npos || !read_json_string(response.body, quote, answer)) {
        return {false, {}, "AI API returned an invalid message content field"};
    }
    if (answer.empty()) return {false, {}, "AI API returned an empty response"};
    return {true, std::move(answer), {}};
}

} // namespace automind::ai
