#include "runtime/onnxruntime_directml_adapter.hpp"

#include <cassert>
#include <limits>

using namespace automind::runtime;

int main() {
    OnnxRuntimeDirectMlConfig config;
    config.model_path = "missing-model.onnx";
    config.input_name = "input";
    config.output_name = "output";
    config.input_shape = {1, 2};
    config.input_values = {0.25F, 0.75F};

    OnnxRuntimeDirectMlAdapter adapter(config);
    assert(adapter.id() == "onnxruntime-directml");
    assert(adapter.kind() == InferenceBackendKind::Gpu);
    assert(adapter.device_name() == "DirectML GPU");
    assert(!adapter.is_initialized());

    // A configured adapter must not claim GPU readiness until an actual model
    // session has been created and its inference self-test has succeeded.
    assert(!adapter.initialize_and_self_test());
    assert(!adapter.is_initialized());

    config.input_values = {std::numeric_limits<float>::quiet_NaN(), 1.0F};
    OnnxRuntimeDirectMlAdapter invalid_values(config);
    assert(!invalid_values.initialize_and_self_test());
    assert(!invalid_values.is_initialized());

    config.input_values = {1.0F};
    OnnxRuntimeDirectMlAdapter invalid_shape(config);
    assert(!invalid_shape.initialize_and_self_test());

    if (!OnnxRuntimeDirectMlAdapter::runtime_compiled_in()) {
        // Portable CI builds deliberately do not advertise a DirectML backend.
        assert(!adapter.initialize_and_self_test());
    }
    return 0;
}
