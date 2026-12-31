#include "ai/local_model_catalog.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "test_temp_directory.hpp"
namespace {

bool write_file(const std::filesystem::path& path, const std::string& content) {
    std::ofstream output(path, std::ios::binary);
    output << content;
    return output.good();
}

} // namespace

int main() {
    namespace fs = std::filesystem;
    const auto root = automindai::test_support::unique_temp_path("automindai-model-catalog-tests");
    std::error_code error;
    fs::remove_all(root, error);
    fs::create_directories(root / "valid-model", error);
    fs::create_directories(root / "invalid-model", error);
    if (error) {
        std::cerr << "Unable to create test model directories\n";
        return 1;
    }

    const auto valid = root / "valid-model";
    if (!write_file(valid / "genai_config.json", "{}") ||
        !write_file(valid / "tokenizer.json", "{}") ||
        !write_file(valid / "model.onnx", "onnx") ||
        !write_file(valid / "model.onnx.data", "weights") ||
        !write_file(root / "invalid-model" / "genai_config.json", "{}")) {
        std::cerr << "Unable to create model fixtures\n";
        fs::remove_all(root, error);
        return 1;
    }

    const auto inspected = automind::ai::LocalModelCatalog::inspect(valid);
    if (!inspected.valid || inspected.size_bytes == 0 ||
        inspected.diagnostic != "Model package structure is valid") {
        std::cerr << "Valid model package was rejected\n";
        fs::remove_all(root, error);
        return 1;
    }

    const auto invalid = automind::ai::LocalModelCatalog::inspect(root / "invalid-model");
    if (invalid.valid || invalid.diagnostic.find("tokenizer") == std::string::npos) {
        std::cerr << "Invalid model package did not report missing tokenizer\n";
        fs::remove_all(root, error);
        return 1;
    }

    const auto models = automind::ai::LocalModelCatalog::scan(root);
    if (models.size() != 2 || models.front().valid || !models.back().valid) {
        std::cerr << "Model catalog scan did not retain and sort candidates\n";
        fs::remove_all(root, error);
        return 1;
    }

    fs::remove_all(root, error);
    if (error) {
        std::cerr << "Unable to clean model catalog test fixtures\n";
        return 1;
    }
    std::cout << "Local model catalog tests passed\n";
    return 0;
}
