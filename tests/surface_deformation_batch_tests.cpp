#include "anatomy/surface_deformation_kernel.hpp"

#include <cassert>
#include <cmath>
#include <string>
#include <vector>

int main() {
    using namespace automind::anatomy;

    const std::vector<SurfaceVertexSample> samples{
        {{0.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, 1.0, 0.0, 2.0},
        {{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, 1.0, 0.5, 2.0},
        {{2.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, 1.0, 1.0, 2.0}
    };

    std::vector<DeformationResult> results;
    std::string error;
    assert(SurfaceDeformationKernel::evaluateBatch(samples, results, error));
    assert(results.size() == 3);
    assert(results[0].displacementMagnitudeCm == 0.0);
    assert(std::abs(results[1].displacementMagnitudeCm - 1.0) < 1e-12);
    assert(std::abs(results[2].displacementMagnitudeCm - 2.0) < 1e-12);
    assert(std::abs(results[2].positionCm.y - 2.0) < 1e-12);

    // Invalid input rejects the whole batch and identifies the failing vertex.
    auto invalid = samples;
    invalid[1].surfaceInfluenceWeight = 1.5;
    assert(!SurfaceDeformationKernel::evaluateBatch(invalid, results, error));
    assert(results.empty());
    assert(error.find("surface vertex 1") != std::string::npos);

    // Empty input is a valid no-op.
    assert(SurfaceDeformationKernel::evaluateBatch({}, results, error));
    assert(results.empty());
    assert(error.empty());

    return 0;
}
