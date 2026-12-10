#include "ai/local_model_catalog.hpp"

#include <algorithm>
#include <system_error>
#include <utility>

namespace automind::ai {
namespace {

bool has_regular_file(const std::filesystem::path& path) {
    std::error_code error;
    return std::filesystem::is_regular_file(path, error) && !error;
}

} // namespace

LocalModelDescriptor LocalModelCatalog::inspect(
    const std::filesystem::path& model_directory) {
    LocalModelDescriptor result;
    result.directory = model_directory;
    result.id = model_directory.filename().string();
    if (result.id.empty()) result.id = model_directory.string();

    std::error_code error;
    if (!std::filesystem::is_directory(model_directory, error) || error) {
        result.diagnostic = "Model path is not an accessible directory";
        return result;
    }

    if (!has_regular_file(model_directory / "genai_config.json")) {
        result.diagnostic = "Missing genai_config.json";
        return result;
    }

    const bool tokenizer_present =
        has_regular_file(model_directory / "tokenizer.json") ||
        has_regular_file(model_directory / "tokenizer.model");
    if (!tokenizer_present) {
        result.diagnostic = "Missing tokenizer.json or tokenizer.model";
        return result;
    }

    bool onnx_graph_present = false;
    std::uint64_t total_bytes = 0;
    std::filesystem::recursive_directory_iterator it(
        model_directory, std::filesystem::directory_options::skip_permission_denied, error);
    const std::filesystem::recursive_directory_iterator end;
    if (error) {
        result.diagnostic = "Unable to enumerate model package: " + error.message();
        return result;
    }

    while (it != end) {
        const auto& entry = *it;
        std::error_code entry_error;
        if (entry.is_regular_file(entry_error) && !entry_error) {
            const auto extension = entry.path().extension().string();
            if (extension == ".onnx") onnx_graph_present = true;
            const auto bytes = entry.file_size(entry_error);
            if (entry_error) {
                result.diagnostic = "Unable to read model file size: " + entry.path().string();
                return result;
            }
            if (bytes > UINT64_MAX - total_bytes) {
                result.diagnostic = "Model package size exceeds supported range";
                return result;
            }
            total_bytes += bytes;
        }

        it.increment(error);
        if (error) {
            result.diagnostic = "Unable to enumerate model package: " + error.message();
            return result;
        }
    }

    if (!onnx_graph_present) {
        result.diagnostic = "No ONNX graph was found in the model package";
        return result;
    }

    result.valid = true;
    result.size_bytes = total_bytes;
    result.diagnostic = "Model package structure is valid";
    return result;
}

std::vector<LocalModelDescriptor> LocalModelCatalog::scan(
    const std::filesystem::path& models_root) {
    std::vector<LocalModelDescriptor> models;
    const auto root_model = inspect(models_root);
    if (root_model.valid) {
        models.push_back(root_model);
        return models;
    }

    std::error_code error;
    if (!std::filesystem::is_directory(models_root, error) || error) {
        models.push_back(root_model);
        return models;
    }

    std::filesystem::directory_iterator it(models_root, error);
    const std::filesystem::directory_iterator end;
    if (error) {
        auto scan_error = root_model;
        scan_error.diagnostic = "Unable to enumerate model directory: " + error.message();
        models.push_back(std::move(scan_error));
        return models;
    }

    while (it != end) {
        std::error_code entry_error;
        if (it->is_directory(entry_error) && !entry_error) {
            models.push_back(inspect(it->path()));
        }

        it.increment(error);
        if (error) {
            LocalModelDescriptor scan_error;
            scan_error.directory = models_root;
            scan_error.id = models_root.filename().string();
            scan_error.diagnostic = "Unable to enumerate model directory: " + error.message();
            models.push_back(std::move(scan_error));
            break;
        }
    }

    std::sort(models.begin(), models.end(),
        [](const LocalModelDescriptor& left, const LocalModelDescriptor& right) {
            return left.id < right.id;
        });
    return models;
}

} // namespace automind::ai
