#pragma once

#include "anatomy/deformation_kernel.hpp"

#include <string>
#include <vector>

namespace automind::anatomy {

// This is a muscle-to-surface influence mask. It is not a skeletal Skin Weight.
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
