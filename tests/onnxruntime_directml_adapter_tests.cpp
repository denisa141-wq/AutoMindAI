#include "runtime/onnxruntime_directml_adapter.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <limits>
#include <system_error>

#include "test_temp_directory.hpp"
using namespace automind::runtime;

int main() {
    const auto model_path =
        automindai::test_support::unique_temp_path("automindai_directml_adapter_contract.onnx");
    {
        std::ofstream model_file(model_path, std::ios::binary | std::ios::trunc);
        assert(model_file.good());
        model_file << "invalid ONNX model fixture";
        assert(model_file.good());
    }

    OnnxRuntimeDirectMlConfig config;
    config.model_path = model_path;
    config.input_name = "input";
    config.output_name = "output";
    config.input_shape = {1, 2};
    config.input_values = {0.25F, 0.75F};

    OnnxRuntimeDirectMlAdapter adapter(config);
    assert(adapter.id() == "onnxruntime-directml");
    assert(adapter.kind() == InferenceBackendKind::Gpu);
    assert(adapter.device_name() == "DirectML GPU");
    assert(!adapter.is_initialized());

    // The fixture is a file, but not a valid ONNX graph. No backend can be
    // advertised unless a real session and inference run both succeed.
    assert(!adapter.initialize_and_self_test());
    assert(!adapter.is_initialized());

    config.input_values = {std::numeric_limits<float>::quiet_NaN(), 1.0F};
    OnnxRuntimeDirectMlAdapter invalid_values(config);
    assert(!invalid_values.initialize_and_self_test());
    assert(!invalid_values.is_initialized());

    config.input_values = {1.0F};
    OnnxRuntimeDirectMlAdapter invalid_shape(config);
    assert(!invalid_shape.initialize_and_self_test());
    assert(!invalid_shape.is_initialized());

    if (!OnnxRuntimeDirectMlAdapter::runtime_compiled_in()) {
        // Portable CI builds deliberately do not advertise a DirectML backend.
        assert(!adapter.initialize_and_self_test());
    }

    std::error_code cleanup_error;
    std::filesystem::remove(model_path, cleanup_error);
    return 0;
}
