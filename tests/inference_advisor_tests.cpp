#include "runtime/inference_advisor.hpp"

#include <iostream>

int main() {
    using namespace automind::runtime;
    constexpr std::uint64_t model_bytes = 400ULL * 1024ULL * 1024ULL;

    HardwareSnapshot cpu{};
    cpu.available_ram_mb = 4096U;
    auto recommendation = recommend_inference_device(cpu, model_bytes);
    if (recommendation.device != InferenceDevice::Cpu ||
        recommendation.estimated_working_memory_mb != 800U) {
        std::cerr << "CPU fallback recommendation failed\n";
        return 1;
    }

    HardwareSnapshot gpu{};
    gpu.available_ram_mb = 4096U;
    gpu.gpu_compute_available = true;
    gpu.dedicated_gpu_memory_mb = 8192U;
    gpu.available_dedicated_gpu_memory_mb = 4096U;
    recommendation = recommend_inference_device(gpu, model_bytes);
    if (recommendation.device != InferenceDevice::DirectML) {
        std::cerr << "Validated GPU recommendation failed\n";
        return 1;
    }

    gpu.dedicated_gpu_memory_mb = 8192U;
    gpu.available_dedicated_gpu_memory_mb = 1024U;
    recommendation = recommend_inference_device(gpu, model_bytes);
    if (recommendation.device != InferenceDevice::Cpu) {
        std::cerr << "GPU-to-CPU fallback recommendation failed\n";
        return 1;
    }

    HardwareSnapshot constrained{};
    constrained.available_ram_mb = 1200U;
    recommendation = recommend_inference_device(constrained, model_bytes);
    if (recommendation.device != InferenceDevice::InsufficientMemory) {
        std::cerr << "Insufficient-memory guard failed\n";
        return 1;
    }

    recommendation = recommend_inference_device(cpu, 0U);
    if (recommendation.device != InferenceDevice::InsufficientMemory) {
        std::cerr << "Unknown model size must fail closed\n";
        return 1;
    }

    std::cout << "Inference advisor tests passed\n";
    return 0;
}
