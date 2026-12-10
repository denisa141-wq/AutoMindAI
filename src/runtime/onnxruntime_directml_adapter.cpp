#include "runtime/onnxruntime_directml_adapter.hpp"

#include <cmath>
#include <limits>
#include <mutex>
#include <system_error>
#include <utility>

#if defined(AUTOMINDAI_HAS_ONNXRUNTIME_DIRECTML)
#include <dml_provider_factory.h>
#include <onnxruntime_cxx_api.h>
#endif

namespace automind::runtime {

struct OnnxRuntimeDirectMlAdapter::Impl {
    explicit Impl(OnnxRuntimeDirectMlConfig value) : config(std::move(value)) {}

    OnnxRuntimeDirectMlConfig config;
    mutable std::mutex mutex;
    bool initialized{false};

#if defined(AUTOMINDAI_HAS_ONNXRUNTIME_DIRECTML)
    // Keep Env alive longer than Session (members are destroyed in reverse order).
    Ort::Env environment{ORT_LOGGING_LEVEL_WARNING, "AutoMindAI"};
    std::unique_ptr<Ort::Session> session;
#endif
};

OnnxRuntimeDirectMlAdapter::OnnxRuntimeDirectMlAdapter(OnnxRuntimeDirectMlConfig config)
    : impl_(std::make_unique<Impl>(std::move(config))) {}

OnnxRuntimeDirectMlAdapter::~OnnxRuntimeDirectMlAdapter() = default;

std::string OnnxRuntimeDirectMlAdapter::id() const {
    return "onnxruntime-directml";
}

InferenceBackendKind OnnxRuntimeDirectMlAdapter::kind() const {
    return InferenceBackendKind::Gpu;
}

std::string OnnxRuntimeDirectMlAdapter::device_name() const {
    return impl_->config.device_name;
}

bool OnnxRuntimeDirectMlAdapter::initialize_and_self_test() {
    std::lock_guard lock(impl_->mutex);
    impl_->initialized = false;

#if defined(AUTOMINDAI_HAS_ONNXRUNTIME_DIRECTML)
    impl_->session.reset();
#endif
    const auto& config = impl_->config;
    std::error_code model_path_error;
    if (config.model_path.empty() ||
        !std::filesystem::is_regular_file(config.model_path, model_path_error) ||
        config.input_name.empty() ||
        config.output_name.empty() || config.input_shape.empty() ||
        config.input_values.empty() || config.device_id < 0 ||
        config.device_name.empty()) {
        return false;
    }

    std::size_t expected_elements = 1U;
    for (const std::int64_t dimension : config.input_shape) {
        if (dimension <= 0 ||
            static_cast<std::uint64_t>(dimension) >
                static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max()) ||
            expected_elements > std::numeric_limits<std::size_t>::max() /
                static_cast<std::size_t>(dimension)) {
            return false;
        }
        expected_elements *= static_cast<std::size_t>(dimension);
    }
    if (expected_elements != config.input_values.size()) {
        return false;
    }
    for (const float value : config.input_values) {
        if (!std::isfinite(value)) {
            return false;
        }
    }

#if defined(AUTOMINDAI_HAS_ONNXRUNTIME_DIRECTML)
    try {
        Ort::SessionOptions options;
        // DirectML requires sequential execution and disabled memory-pattern
        // optimization; these settings are provider requirements.
        options.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
        options.DisableMemPattern();
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        Ort::ThrowOnError(OrtSessionOptionsAppendExecutionProvider_DML(options, config.device_id));

        auto candidate = std::make_unique<Ort::Session>(
            impl_->environment, config.model_path.c_str(), options);

        Ort::MemoryInfo memory_info =
            Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        std::vector<float> input_values = config.input_values;
        Ort::Value input_tensor = Ort::Value::CreateTensor<float>(
            memory_info,
            input_values.data(),
            input_values.size(),
            config.input_shape.data(),
            config.input_shape.size());

        const char* input_names[] = {config.input_name.c_str()};
        const char* output_names[] = {config.output_name.c_str()};
        auto outputs = candidate->Run(
            Ort::RunOptions{nullptr},
            input_names,
            &input_tensor,
            1U,
            output_names,
            1U);

        if (outputs.size() != 1U || !outputs.front().IsTensor()) {
            return false;
        }
        const auto output_info = outputs.front().GetTensorTypeAndShapeInfo();
        if (output_info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
            output_info.GetElementCount() == 0U) {
            return false;
        }
        const float* output_values = outputs.front().GetTensorData<float>();
        for (std::size_t index = 0; index < output_info.GetElementCount(); ++index) {
            if (!std::isfinite(output_values[index])) {
                return false;
            }
        }

        impl_->session = std::move(candidate);
        impl_->initialized = true;
        return true;
    } catch (const Ort::Exception&) {
        impl_->session.reset();
        return false;
    } catch (...) {
        impl_->session.reset();
        return false;
    }
#else
    (void)config;
    return false;
#endif
}

bool OnnxRuntimeDirectMlAdapter::is_initialized() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->initialized;
}

bool OnnxRuntimeDirectMlAdapter::runtime_compiled_in() noexcept {
#if defined(AUTOMINDAI_HAS_ONNXRUNTIME_DIRECTML)
    return true;
#else
    return false;
#endif
}

} // namespace automind::runtime
