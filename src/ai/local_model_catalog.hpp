#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace automind::ai {

struct LocalModelDescriptor {
    std::string id;
    std::filesystem::path directory;
    bool valid{false};
    std::uint64_t size_bytes{0};
    std::string diagnostic;
};

// Discovers model packages without downloading or modifying user data.
// A valid package must contain genai_config.json, tokenizer.json or
// tokenizer.model, and at least one ONNX graph.
class LocalModelCatalog final {
public:
    [[nodiscard]] static LocalModelDescriptor inspect(
        const std::filesystem::path& model_directory);

    // Inspects the root itself and each immediate child directory. Invalid
    // candidates are retained so the UI can show why they cannot be loaded.
    [[nodiscard]] static std::vector<LocalModelDescriptor> scan(
        const std::filesystem::path& models_root);
};

} // namespace automind::ai
