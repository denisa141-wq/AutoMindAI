#include "runtime/inference_backend_registry.hpp"

#include <cassert>
#include <stdexcept>
#include <string>

using namespace automind::runtime;

namespace {
class TestBackendAdapter final : public InferenceBackendAdapter {
public:
    std::string backend_id{"onnxruntime-directml"};
    InferenceBackendKind backend_kind{InferenceBackendKind::Gpu};
    std::string device{"Test GPU"};
    bool self_test_result{true};
    bool throw_during_test{false};

    std::string id() const override { return backend_id; }
    InferenceBackendKind kind() const override { return backend_kind; }
    std::string device_name() const override { return device; }
    bool initialize_and_self_test() override {
        if (throw_during_test) throw std::runtime_error("runtime initialization failed");
        return self_test_result;
    }
};
}

int main() {
    InferenceBackendRegistry registry;
    HardwareSnapshot snapshot;
    snapshot.graphics_adapter_available = true;
    snapshot.dedicated_gpu_memory_mb = 4096;

    registry.apply_to(snapshot);
    assert(!snapshot.gpu_compute_available);
    assert(snapshot.graphics_adapter_available);
    assert(snapshot.dedicated_gpu_memory_mb == 4096U);

    TestBackendAdapter invalid;
    invalid.backend_id.clear();
    assert(!registry.register_backend(invalid));
    assert(registry.size() == 0U);

    // CPU execution is valid but must never advertise GPU compute.
    TestBackendAdapter cpu;
    cpu.backend_id = "onnxruntime-cpu";
    cpu.backend_kind = InferenceBackendKind::Cpu;
    assert(registry.register_backend(cpu));
    registry.apply_to(snapshot);
    assert(!snapshot.gpu_compute_available);
    assert(registry.size() == 1U);

    // A failed model/session self-test cannot advertise GPU compute.
    TestBackendAdapter gpu;
    gpu.self_test_result = false;
    assert(!registry.register_backend(gpu));
    assert(!snapshot.gpu_compute_available);
    assert(registry.size() == 1U);

    // Runtime exceptions fail closed.
    gpu.self_test_result = true;
    gpu.throw_during_test = true;
    assert(!registry.register_backend(gpu));
    assert(!snapshot.gpu_compute_available);

    // A failed reinitialization also withdraws a previously registered backend.
    gpu.throw_during_test = false;
    assert(registry.register_backend(gpu));
    gpu.self_test_result = false;
    assert(!registry.register_backend(gpu));
    registry.apply_to(snapshot);
    assert(!snapshot.gpu_compute_available);
    gpu.self_test_result = true;
    assert(registry.register_backend(gpu));
    registry.apply_to(snapshot);
    assert(snapshot.gpu_compute_available);
    assert(snapshot.graphics_adapter_available);
    assert(snapshot.dedicated_gpu_memory_mb == 4096U);

    registry.unregister_backend("onnxruntime-directml");
    registry.apply_to(snapshot);
    assert(!snapshot.gpu_compute_available);
    assert(registry.size() == 1U);

    registry.clear();
    assert(registry.size() == 0U);
    registry.apply_to(snapshot);
    assert(!snapshot.gpu_compute_available);
    return 0;
}
