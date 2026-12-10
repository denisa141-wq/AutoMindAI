#include "ai/onnxruntime_genai_provider.hpp"

#include <iostream>

using namespace automind::ai;

int main() {
    OnnxRuntimeGenAISettings settings;
    OnnxRuntimeGenAIProvider provider(settings);

    if (provider.id() != "onnxruntime-genai") {
        std::cerr << "Unexpected provider ID\n";
        return 1;
    }
    if (provider.initialized()) {
        std::cerr << "Provider must not report initialized before model loading\n";
        return 1;
    }
    if (!OnnxRuntimeGenAIProvider::runtime_compiled_in()) {
        if (provider.initialize()) {
            std::cerr << "Provider initialized although GenAI support is disabled\n";
            return 1;
        }
        const auto result = provider.generate({{MessageRole::User, "test"}}, {});
        if (result.success || result.error.find("not enabled") == std::string::npos ||
            provider.initialization_error().find("not enabled") == std::string::npos) {
            std::cerr << "Disabled provider did not fail closed\n";
            return 1;
        }
    } else {
        const auto empty_request = provider.generate({}, {});
        if (empty_request.success ||
            empty_request.error.find("At least one chat message") == std::string::npos ||
            provider.initialized()) {
            std::cerr << "Invalid request triggered model loading or returned an unexpected result\\n";
            return 1;
        }
        const std::string oversized_prompt(8U * 1024U * 1024U, 'x');
        const auto oversized_request = provider.generate(
            {{MessageRole::User, oversized_prompt}}, {});
        if (oversized_request.success ||
            oversized_request.error.find("8 MiB limit") == std::string::npos ||
            provider.initialized()) {
            std::cerr << "Oversized request was not rejected before model loading\n";
            return 1;
        }
        if (provider.initialize()) {
            std::cerr << "Provider initialized without a model directory\n";
            return 1;
        }
        if (provider.initialized()) {
            std::cerr << "Provider reported initialized after invalid configuration\n";
            return 1;
        }
        if (provider.initialization_error().find("model directory") == std::string::npos) {
            std::cerr << "Invalid model configuration did not expose a diagnostic\n";
            return 1;
        }
    }

    std::cout << "ONNX Runtime GenAI provider contract tests passed\n";
    return 0;
}
