#pragma once

#include <string>

namespace automind::anatomy {

struct Vec3 final {
    double x{};
    double y{};
    double z{};
};

struct DeformationSample final {
    Vec3 restPositionCm{};
    Vec3 direction{};
    double activation{};       // normalized [0, 1]
    double skinWeight{};       // normalized [0, 1]
    double maxDisplacementCm{};
};

struct DeformationResult final {
    Vec3 positionCm{};
    Vec3 displacementCm{};
    double displacementMagnitudeCm{};
};

// Deterministic, stateless prototype kernel. It is not a muscle simulation.
class DeformationKernel final {
public:
    [[nodiscard]] static bool evaluate(
        const DeformationSample& sample,
        DeformationResult& result,
        std::string& error);
};

} // namespace automind::anatomy
