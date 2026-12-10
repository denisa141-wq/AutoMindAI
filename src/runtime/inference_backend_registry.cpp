#include "runtime/inference_backend_registry.hpp"

#include <utility>

namespace automind::runtime {

bool InferenceBackendRegistry::register_backend(InferenceBackendAdapter& adapter) {
    // Do not hold the registry lock while invoking platform/runtime code.
    // Adapter exceptions fail closed and never advertise GPU compute.
    try {
        const std::string backend_id = adapter.id();
        if (backend_id.empty()) {
            return false;
        }
        // A failed reinitialization must not leave a previously registered
        // backend advertised as healthy.
        {
            std::lock_guard lock(mutex_);
            backends_.erase(backend_id);
        }
        if (!adapter.initialize_and_self_test()) {
            return false;
        }

        InitializedInferenceBackend backend{
            backend_id, adapter.kind(), adapter.device_name()
        };
        std::lock_guard lock(mutex_);
        backends_.insert_or_assign(backend_id, std::move(backend));
        return true;
    } catch (...) {
        return false;
    }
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
