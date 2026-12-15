#pragma once

#include "runtime/hardware_profile.hpp"

#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace automind::runtime {

enum class InferenceBackendKind {
    Cpu,
    Gpu
};

// Implemented by a trusted runtime adapter (for example ONNX Runtime/DirectML).
// The adapter must create a real inference session and execute a representative
// model operation before returning true. Discovery alone must return false.
class InferenceBackendAdapter {
public:
    virtual ~InferenceBackendAdapter() = default;
    [[nodiscard]] virtual std::string id() const = 0;
    [[nodiscard]] virtual InferenceBackendKind kind() const = 0;
    [[nodiscard]] virtual std::string device_name() const = 0;
    [[nodiscard]] virtual bool initialize_and_self_test() = 0;
};

struct InitializedInferenceBackend {
    std::string id;
    InferenceBackendKind kind{InferenceBackendKind::Cpu};
    std::string device_name;
};

// Registry owns only validated metadata. The runtime adapter is responsible
// for retaining and managing the actual inference session.
class InferenceBackendRegistry final {
public:
    [[nodiscard]] bool register_backend(InferenceBackendAdapter& adapter);
    void unregister_backend(std::string_view id);
    void clear();

    [[nodiscard]] bool has_initialized_gpu_backend() const;
    [[nodiscard]] std::size_t size() const;

    // Preserves all hardware inventory fields. Only the inference-compute
    // capability is derived from successfully initialized adapter registrations.
    void apply_to(HardwareSnapshot& snapshot) const;

private:
    mutable std::mutex mutex_;
    std::unordered_map<std::string, InitializedInferenceBackend> backends_;
};

} // namespace automind::runtime
