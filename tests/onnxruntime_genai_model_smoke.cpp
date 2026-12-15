#include "ai/onnxruntime_genai_provider.hpp"

#include <iostream>
#include <string>
#include <utility>

using namespace automind::ai;

int main(int argc, char** argv) {
    if (argc != 2 || argv[1] == nullptr || std::string(argv[1]).empty()) {
        std::cerr << "Usage: onnxruntime_genai_model_smoke <model-directory>\n";
        return 2;
    }
    if (!OnnxRuntimeGenAIProvider::runtime_compiled_in()) {
        std::cerr << "ONNX Runtime GenAI was not enabled in this build\n";
        return 2;
    }

    OnnxRuntimeGenAISettings settings;
    settings.model_directory = argv[1];
    settings.execution_provider = "cpu";

    OnnxRuntimeGenAIProvider provider(std::move(settings));
    GenerationOptions options;
    options.temperature = 0.0;
    options.max_output_tokens = 32;

    const auto result = provider.generate(
        {{MessageRole::User, "Reply briefly with the words: AutoMindAI model test passed."}},
        options);

    if (!result.success || result.content.empty()) {
        std::cerr << "Model inference failed: "
                  << (result.error.empty() ? "empty response" : result.error) << '\n';
        return 1;
    }

    std::cout << "CPU model inference succeeded. Response: " << result.content << '\n';
    return 0;
}
