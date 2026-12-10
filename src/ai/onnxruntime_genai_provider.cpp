#include "ai/onnxruntime_genai_provider.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <utility>

#ifdef AUTOMINDAI_HAS_ONNXRUNTIME_GENAI
#include <ort_genai.h>
#endif

namespace automind::ai {
namespace {

#ifdef AUTOMINDAI_HAS_ONNXRUNTIME_GENAI
// ONNX Runtime GenAI documents OgaHandle as a process-wide singleton:
// only one live handle is permitted and the runtime cannot be re-created
// after OgaShutdown(). Keep one function-local handle for the process.
OgaHandle& process_runtime_handle() {
    static OgaHandle handle;
    return handle;
}

std::string json_escape(const std::string& value) {
    std::ostringstream out;
    for (const unsigned char ch : value) {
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
                constexpr char digits[] = "0123456789abcdef";
                out << "\\u00" << digits[(ch >> 4) & 0x0f] << digits[ch & 0x0f];
            } else {
                out << static_cast<char>(ch);
            }
        }
    }
    return out.str();
}

const char* role_name(MessageRole role) noexcept {
    switch (role) {
    case MessageRole::System: return "system";
    case MessageRole::Assistant: return "assistant";
    case MessageRole::User: return "user";
    }
    return "user";
}

std::string serialize_messages(const std::vector<ChatMessage>& messages) {
    std::ostringstream out;
    out << '[';
    bool first = true;
    for (const auto& message : messages) {
        if (!first) out << ',';
        first = false;
        out << "{\"role\":\"" << role_name(message.role)
            << "\",\"content\":\"" << json_escape(message.content) << "\"}";
    }
    out << ']';
    return out.str();
}

bool serialized_messages_exceed_limit(const std::vector<ChatMessage>& messages,
                                      std::size_t limit) noexcept {
    constexpr std::string_view object_prefix = R"({"role":")";
    constexpr std::string_view content_prefix = R"(","content":")";
    std::size_t bytes = 1U; // opening '['
    const auto add = [&bytes, limit](std::size_t amount) {
        if (bytes > limit || amount > limit - bytes) return false;
        bytes += amount;
        return true;
    };
    bool first = true;
    for (const auto& message : messages) {
        if (!first && !add(1U)) return true;
        first = false;
        if (!add(object_prefix.size()) ||
            !add(std::string_view(role_name(message.role)).size()) ||
            !add(content_prefix.size())) {
            return true;
        }
        for (const unsigned char ch : message.content) {
            const bool escaped = ch == 0x22U || ch == 0x5cU ||
                ch == 0x08U || ch == 0x0cU || ch == 0x0aU ||
                ch == 0x0dU || ch == 0x09U;
            const std::size_t escaped_size = escaped ? 2U :
                (ch < 0x20U ? 6U : 1U);
            if (!add(escaped_size)) return true;
        }
        if (!add(2U)) return true; // closing quote and object brace
    }
    return !add(1U); // closing ']'
}

#endif // AUTOMINDAI_HAS_ONNXRUNTIME_GENAI

} // namespace

struct OnnxRuntimeGenAIProvider::Impl {
#ifdef AUTOMINDAI_HAS_ONNXRUNTIME_GENAI
    std::unique_ptr<OgaModel> model;
    std::unique_ptr<OgaTokenizer> tokenizer;
#endif
    bool ready{false};
};

OnnxRuntimeGenAIProvider::OnnxRuntimeGenAIProvider(OnnxRuntimeGenAISettings settings)
    : settings_(std::move(settings)), impl_(std::make_unique<Impl>()) {}

OnnxRuntimeGenAIProvider::~OnnxRuntimeGenAIProvider() = default;

std::string_view OnnxRuntimeGenAIProvider::id() const noexcept {
    return "onnxruntime-genai";
}

bool OnnxRuntimeGenAIProvider::runtime_compiled_in() noexcept {
#ifdef AUTOMINDAI_HAS_ONNXRUNTIME_GENAI
    return true;
#else
    return false;
#endif
}

bool OnnxRuntimeGenAIProvider::initialized() const noexcept {
    std::lock_guard lock(mutex_);
    return impl_ && impl_->ready;
}

std::string OnnxRuntimeGenAIProvider::initialization_error() const {
    std::lock_guard lock(mutex_);
    return initialization_error_;
}

bool OnnxRuntimeGenAIProvider::initialize() {
    std::lock_guard lock(mutex_);
    return initialize_locked();
}

bool OnnxRuntimeGenAIProvider::initialize_locked() {
#ifdef AUTOMINDAI_HAS_ONNXRUNTIME_GENAI
    impl_->ready = false;
    impl_->tokenizer.reset();
    impl_->model.reset();
    initialization_error_.clear();

    if (settings_.model_directory.empty()) {
        initialization_error_ = "ONNX Runtime GenAI model directory is not configured";
        return false;
    }
    if (settings_.device_id < 0) {
        initialization_error_ = "ONNX Runtime GenAI device ID must not be negative";
        return false;
    }
    try {
        if (!std::filesystem::is_directory(settings_.model_directory) ||
            !std::filesystem::is_regular_file(
                std::filesystem::path(settings_.model_directory) / "genai_config.json")) {
            initialization_error_ = "model directory must contain genai_config.json";
            return false;
        }
        (void)process_runtime_handle();
        auto config = OgaConfig::Create(settings_.model_directory.c_str());
        std::string requested_provider = settings_.execution_provider;
        std::transform(requested_provider.begin(), requested_provider.end(),
                       requested_provider.begin(),
                       [](unsigned char ch) {
                           return static_cast<char>(std::tolower(ch));
                       });
        if (!requested_provider.empty() && requested_provider != "follow_config") {
            config->ClearProviders();
            const std::string provider =
                requested_provider == "cpu"
                    ? "CPUExecutionProvider"
                    : ((requested_provider == "dml" || requested_provider == "directml")
                        ? "DmlExecutionProvider" : settings_.execution_provider);
            config->AppendProvider(provider.c_str());
            if (provider == "DmlExecutionProvider") {
                const auto device_id = std::to_string(settings_.device_id);
                config->SetProviderOption(provider.c_str(), "device_id",
                                          device_id.c_str());
            }
        }
        impl_->model = OgaModel::Create(*config);
        impl_->tokenizer = OgaTokenizer::Create(*impl_->model);
        impl_->ready = true;
        return true;
    } catch (const std::exception& error) {
        impl_->tokenizer.reset();
        impl_->model.reset();
        initialization_error_ = std::string("ONNX Runtime GenAI initialization failed: ") + error.what();
        return false;
    } catch (...) {
        impl_->tokenizer.reset();
        impl_->model.reset();
        initialization_error_ = "ONNX Runtime GenAI initialization failed with an unknown error";
        return false;
    }
#else
    initialization_error_ = "ONNX Runtime GenAI support was not enabled at build time";
    return false;
#endif
}

GenerationResult OnnxRuntimeGenAIProvider::generate(
    const std::vector<ChatMessage>& messages, const GenerationOptions& options) {
    std::lock_guard lock(mutex_);
#ifndef AUTOMINDAI_HAS_ONNXRUNTIME_GENAI
    (void)messages;
    (void)options;
    return {false, {}, "ONNX Runtime GenAI support was not enabled at build time"};
#else
    if (messages.empty()) return {false, {}, "At least one chat message is required"};
    if (options.max_output_tokens == 0 || options.max_output_tokens > 131072) {
        return {false, {}, "Output token limit must be between 1 and 131072"};
    }
    if (!std::isfinite(options.temperature) || options.temperature < 0.0 ||
        options.temperature > 2.0) {
        return {false, {}, "Temperature must be finite and between 0 and 2"};
    }
    // Estimate escaped JSON size before allocating the serialized prompt or
    // loading a potentially multi-gigabyte model.
    constexpr std::size_t kMaxSerializedPromptBytes = 8U * 1024U * 1024U;
    if (serialized_messages_exceed_limit(messages, kMaxSerializedPromptBytes)) {
        return {false, {}, "Serialized conversation exceeds the 8 MiB limit"};
    }
    const auto serialized = serialize_messages(messages);

    if (!impl_ || !impl_->ready) {
        if (!initialize_locked()) {
            return {false, {}, initialization_error_.empty()
                ? "ONNX Runtime GenAI provider initialization failed" : initialization_error_};
        }
    }
    if (!impl_->model || !impl_->tokenizer) {
        return {false, {}, "ONNX Runtime GenAI provider is not ready"};
    }

    try {
        std::string chat_template;
        const auto template_path =
            std::filesystem::path(settings_.model_directory) / "chat_template.jinja";
        if (std::filesystem::is_regular_file(template_path)) {
            std::ifstream input(template_path, std::ios::binary);
            if (!input) {
                return {false, {}, "Unable to read model chat_template.jinja"};
            }
            std::ostringstream template_buffer;
            template_buffer << input.rdbuf();
            chat_template = template_buffer.str();
        }
        const auto prompt = impl_->tokenizer->ApplyChatTemplate(
            chat_template.c_str(), serialized.c_str(), "", true);
        const char* prompt_text = prompt;
        if (!prompt_text || *prompt_text == '\0') {
            return {false, {}, "ONNX Runtime GenAI chat template produced an empty prompt"};
        }
        auto sequences = OgaSequences::Create();
        impl_->tokenizer->Encode(prompt_text, *sequences);
        if (sequences->Count() == 0 || sequences->SequenceCount(0) == 0) {
            return {false, {}, "ONNX Runtime GenAI tokenizer produced no prompt tokens"};
        }

        const auto prompt_tokens = sequences->SequenceCount(0);
        if (prompt_tokens > static_cast<std::size_t>(std::numeric_limits<int>::max()) -
                                options.max_output_tokens) {
            return {false, {}, "Prompt and output token limits exceed supported range"};
        }
        const auto max_length = prompt_tokens + options.max_output_tokens;
        auto params = OgaGeneratorParams::Create(*impl_->model);
        params->SetSearchOption("max_length", static_cast<double>(max_length));
        params->SetSearchOptionBool("do_sample", options.temperature > 0.0);
        if (options.temperature > 0.0) {
            params->SetSearchOption("temperature", options.temperature);
        }
        auto generator = OgaGenerator::Create(*impl_->model, *params);
        generator->AppendTokenSequences(*sequences);
        auto stream = OgaTokenizerStream::Create(*impl_->tokenizer);

        std::string response;
        while (!generator->IsDone()) {
            generator->GenerateNextToken();
            const auto count = generator->GetSequenceCount(0);
            if (count <= prompt_tokens) continue;
            const auto* token_data = generator->GetSequenceData(0);
            const auto* chunk = stream->Decode(token_data[count - 1]);
            if (chunk) response += chunk;
        }
        if (response.empty()) {
            return {false, {}, "ONNX Runtime GenAI returned an empty response"};
        }
        return {true, std::move(response), {}};
    } catch (const std::exception& error) {
        return {false, {}, std::string("ONNX Runtime GenAI generation failed: ") + error.what()};
    } catch (...) {
        return {false, {}, "ONNX Runtime GenAI generation failed with an unknown error"};
    }
#endif
}

} // namespace automind::ai
