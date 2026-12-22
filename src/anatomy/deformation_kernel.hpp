#pragma once

#include <string>
#include <vector>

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
    double skinWeight{};       // legacy name: caller-supplied surface mask, not MHR skeletal Skin Weights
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

// A muscle-to-surface influence mask; it is not a skeletal Skin Weight.
struct SurfaceVertexSample final {
    Vec3 restPositionCm{};
    Vec3 direction{};
    double activation{};
    double surfaceInfluenceWeight{};
    double maxDisplacementCm{};
};

class SurfaceDeformationKernel final {
public:
    // Atomic batch evaluation: on any invalid vertex, results is cleared.
    [[nodiscard]] static bool evaluateBatch(
        const std::vector<SurfaceVertexSample>& samples,
        std::vector<DeformationResult>& results,
        std::string& error);
};

} // namespace automind::anatomy
