#include "runtime/inference_backend_registry.hpp"

#include <utility>

namespace automind::runtime {

bool InferenceBackendRegistry::register_initialized(
    InitializedInferenceBackend backend) {
    if (backend.id.empty() || !backend.self_test_passed) {
        return false;
    }

    std::lock_guard lock(mutex_);
    const std::string key = backend.id;
    backends_.insert_or_assign(key, std::move(backend));
    return true;
}

void InferenceBackendRegistry::unregister_backend(std::string_view id) {
    std::lock_guard lock(mutex_);
    backends_.erase(std::string(id));
}

void InferenceBackendRegistry::clear() {
    std::lock_guard lock(mutex_);
    backends_.clear();
}

bool InferenceBackendRegistry::has_initialized_gpu_backend() const {
    std::lock_guard lock(mutex_);
    for (const auto& [id, backend] : backends_) {
        (void)id;
        if (backend.kind == InferenceBackendKind::Gpu) {
            return true;
        }
    }
    return false;
}

std::size_t InferenceBackendRegistry::size() const {
    std::lock_guard lock(mutex_);
    return backends_.size();
}

void InferenceBackendRegistry::apply_to(HardwareSnapshot& snapshot) const {
    snapshot.gpu_compute_available = has_initialized_gpu_backend();
}

} // namespace automind::runtime
