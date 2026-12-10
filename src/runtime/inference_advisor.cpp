#include "runtime/inference_advisor.hpp"

#include <limits>

namespace automind::runtime {
namespace {

std::uint64_t bytes_to_mb_ceil(std::uint64_t bytes) noexcept {
    constexpr std::uint64_t bytes_per_mb = 1024ULL * 1024ULL;
    return bytes / bytes_per_mb + (bytes % bytes_per_mb == 0U ? 0U : 1U);
}

std::uint64_t estimate_working_memory(std::uint64_t package_bytes) noexcept {
    const auto package_mb = bytes_to_mb_ceil(package_bytes);
    if (package_mb > std::numeric_limits<std::uint64_t>::max() / 2U) {
        return std::numeric_limits<std::uint64_t>::max();
    }
    // Reserve 2x package size for weights, runtime buffers and transient tensors.
    return package_mb * 2U;
}

bool can_fit(std::uint64_t available, std::uint64_t required,
             std::uint64_t reserve) noexcept {
    return available >= reserve && required <= available - reserve;
}

} // namespace

InferenceRecommendation recommend_inference_device(
    const HardwareSnapshot& hardware,
    std::uint64_t model_package_size_bytes,
    std::uint64_t cpu_safety_margin_mb,
    std::uint64_t gpu_safety_margin_mb) {
    InferenceRecommendation recommendation;
    recommendation.estimated_working_memory_mb =
        estimate_working_memory(model_package_size_bytes);

    if (model_package_size_bytes == 0U) {
        recommendation.reason = "Model package size is unknown";
        return recommendation;
    }

    if (hardware.gpu_compute_available &&
        hardware.available_dedicated_gpu_memory_mb > 0U &&
        can_fit(hardware.available_dedicated_gpu_memory_mb,
                recommendation.estimated_working_memory_mb,
                gpu_safety_margin_mb)) {
        recommendation.device = InferenceDevice::DirectML;
        recommendation.available_memory_mb = hardware.available_dedicated_gpu_memory_mb;
        recommendation.reason = "Validated GPU compute capability and sufficient dedicated memory";
        return recommendation;
    }

    recommendation.available_memory_mb = hardware.available_ram_mb;
    if (can_fit(hardware.available_ram_mb,
                recommendation.estimated_working_memory_mb,
                cpu_safety_margin_mb)) {
        recommendation.device = InferenceDevice::Cpu;
        recommendation.reason = hardware.gpu_compute_available
            ? "GPU memory is insufficient; CPU memory is sufficient"
            : "No validated GPU compute capability; CPU memory is sufficient";
        return recommendation;
    }

    recommendation.device = InferenceDevice::InsufficientMemory;
    recommendation.reason = "Neither validated GPU memory nor available system RAM meets the safety margin";
    return recommendation;
}

} // namespace automind::runtime
