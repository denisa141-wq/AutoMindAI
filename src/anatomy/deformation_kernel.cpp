#include "anatomy/deformation_kernel.hpp"

#include <cmath>

namespace automind::anatomy {
namespace {

[[nodiscard]] bool finite(const Vec3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

[[nodiscard]] double length(const Vec3& value) {
    return std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
}

} // namespace

bool DeformationKernel::evaluate(
    const DeformationSample& sample,
    DeformationResult& result,
    std::string& error) {
    result = {};
    error.clear();

    if (!finite(sample.restPositionCm) || !finite(sample.direction)) {
        error = "positions and direction must be finite";
        return false;
    }
    if (!std::isfinite(sample.activation) || sample.activation < 0.0 || sample.activation > 1.0) {
        error = "activation must be within [0, 1]";
        return false;
    }
    if (!std::isfinite(sample.skinWeight) || sample.skinWeight < 0.0 || sample.skinWeight > 1.0) {
        error = "skin weight must be within [0, 1]";
        return false;
    }
    if (!std::isfinite(sample.maxDisplacementCm) || sample.maxDisplacementCm < 0.0) {
        error = "maximum displacement must be finite and non-negative";
        return false;
    }

    const double directionLength = length(sample.direction);
    if (!std::isfinite(directionLength) || (sample.activation > 0.0 && sample.skinWeight > 0.0 &&
                                             sample.maxDisplacementCm > 0.0 && directionLength <= 1e-12)) {
        error = "non-zero direction is required for an active deformation";
        return false;
    }

    const double magnitude = sample.activation * sample.skinWeight * sample.maxDisplacementCm;
    result.displacementMagnitudeCm = magnitude;
    if (magnitude > 0.0) {
        const double scale = magnitude / directionLength;
        result.displacementCm = {sample.direction.x * scale,
                                 sample.direction.y * scale,
                                 sample.direction.z * scale};
    }
    result.positionCm = {sample.restPositionCm.x + result.displacementCm.x,
                         sample.restPositionCm.y + result.displacementCm.y,
                         sample.restPositionCm.z + result.displacementCm.z};

    if (!finite(result.positionCm) || !finite(result.displacementCm)) {
        result = {};
        error = "deformation produced a non-finite result";
        return false;
    }
    return true;
}

} // namespace automind::anatomy
