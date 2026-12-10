#pragma once

#include "runtime/hardware_profile.hpp"

#include <cstdint>
#include <string>

namespace automind::runtime {

enum class InferenceDevice {
    Cpu,
    DirectML,
    InsufficientMemory
};

struct InferenceRecommendation {
    InferenceDevice device{InferenceDevice::InsufficientMemory};
    std::uint64_t estimated_working_memory_mb{0};
    std::uint64_t available_memory_mb{0};
    std::string reason;
};

// Uses only positively detected capabilities. GPU display memory alone never
// enables DirectML; gpu_compute_available must be set by a validated backend.
[[nodiscard]] InferenceRecommendation recommend_inference_device(
    const HardwareSnapshot& hardware,
    std::uint64_t model_package_size_bytes,
    std::uint64_t cpu_safety_margin_mb = 1024U,
    std::uint64_t gpu_safety_margin_mb = 512U);

} // namespace automind::runtime
