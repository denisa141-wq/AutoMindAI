#include "runtime/inference_backend_registry.hpp"

#include <cassert>
#include <string>

using namespace automind::runtime;

int main() {
    InferenceBackendRegistry registry;
    HardwareSnapshot snapshot;
    snapshot.graphics_adapter_available = true;
    snapshot.dedicated_gpu_memory_mb = 4096;

    registry.apply_to(snapshot);
    assert(!snapshot.gpu_compute_available);
    assert(snapshot.graphics_adapter_available);
    assert(snapshot.dedicated_gpu_memory_mb == 4096U);

    assert(!registry.register_initialized(
        {"", InferenceBackendKind::Gpu, "Invalid", true}));
    assert(registry.size() == 0U);

    // CPU execution is valid but must never advertise GPU compute.
    assert(registry.register_initialized(
        {"onnxruntime-cpu", InferenceBackendKind::Cpu, "CPU", true}));
    registry.apply_to(snapshot);
    assert(!snapshot.gpu_compute_available);
    assert(registry.size() == 1U);

    // A GPU backend becomes available only after its adapter has created and
    // self-tested a working inference session and explicitly registers it.
    assert(!registry.register_initialized(
        {"onnxruntime-directml", InferenceBackendKind::Gpu, "GPU without successful self-test", false}));
    assert(!snapshot.gpu_compute_available);
    assert(registry.size() == 1U);

    assert(registry.register_initialized(
        {"onnxruntime-directml", InferenceBackendKind::Gpu, "Validated GPU", true}));
    registry.apply_to(snapshot);
    assert(snapshot.gpu_compute_available);
    assert(snapshot.graphics_adapter_available);
    assert(snapshot.dedicated_gpu_memory_mb == 4096U);

    // Removing the GPU backend immediately withdraws the capability.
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
