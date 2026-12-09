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

struct InitializedInferenceBackend {
    std::string id;
    InferenceBackendKind kind{InferenceBackendKind::Cpu};
    std::string device_name;
    bool self_test_passed{false};
};

// Runtime adapters must register a backend only after creating a usable
// inference session and successfully executing their backend self-test.
// Merely finding a DLL, driver, GPU or SDK is not sufficient.
class InferenceBackendRegistry final {
public:
    [[nodiscard]] bool register_initialized(InitializedInferenceBackend backend);
    void unregister_backend(std::string_view id);
    void clear();

    [[nodiscard]] bool has_initialized_gpu_backend() const;
    [[nodiscard]] std::size_t size() const;

    // Preserves all hardware inventory fields. Only the inference-compute
    // capability is derived from validated initialized backend registrations.
    void apply_to(HardwareSnapshot& snapshot) const;

private:
    mutable std::mutex mutex_;
    std::unordered_map<std::string, InitializedInferenceBackend> backends_;
};

} // namespace automind::runtime
