#pragma once

#include "runtime/inference_backend_registry.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace automind::runtime {

// A small, explicitly configured float-tensor contract used to prove that a
// model can be loaded and executed by the DirectML execution provider.
struct OnnxRuntimeDirectMlConfig {
    std::filesystem::path model_path;
    std::string input_name;
    std::string output_name;
    std::vector<std::int64_t> input_shape;
    std::vector<float> input_values;
    int device_id{0};
    std::string device_name{"DirectML GPU"};
};

class OnnxRuntimeDirectMlAdapter final : public InferenceBackendAdapter {
public:
    explicit OnnxRuntimeDirectMlAdapter(OnnxRuntimeDirectMlConfig config);
    ~OnnxRuntimeDirectMlAdapter() override;

    OnnxRuntimeDirectMlAdapter(const OnnxRuntimeDirectMlAdapter&) = delete;
    OnnxRuntimeDirectMlAdapter& operator=(const OnnxRuntimeDirectMlAdapter&) = delete;

    [[nodiscard]] std::string id() const override;
    [[nodiscard]] InferenceBackendKind kind() const override;
    [[nodiscard]] std::string device_name() const override;
    [[nodiscard]] bool initialize_and_self_test() override;

    [[nodiscard]] bool is_initialized() const;
    [[nodiscard]] static bool runtime_compiled_in() noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace automind::runtime
