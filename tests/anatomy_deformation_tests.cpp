#include "anatomy/deformation_kernel.hpp"

#include <cassert>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

using automind::anatomy::DeformationKernel;
using automind::anatomy::DeformationResult;
using automind::anatomy::DeformationSample;
using automind::anatomy::SurfaceDeformationKernel;
using automind::anatomy::SurfaceVertexSample;

int main() {
    std::string error;
    DeformationResult result{};

    // 1. Zero activation preserves the rest pose.
    DeformationSample sample{{1.0, 2.0, 3.0}, {0.0, 1.0, 0.0}, 0.0, 1.0, 2.0};
    assert(DeformationKernel::evaluate(sample, result, error));
    assert(result.positionCm.x == 1.0 && result.positionCm.y == 2.0 && result.positionCm.z == 3.0);

    // 2. Full activation and full surface influence reach, but never exceed, the cap.
    sample.activation = 1.0;
    assert(DeformationKernel::evaluate(sample, result, error));
    assert(std::abs(result.displacementMagnitudeCm - 2.0) < 1e-12);
    assert(std::abs(result.positionCm.y - 4.0) < 1e-12);

    // 3. Partial muscle-surface influence scales displacement linearly.
    sample.skinWeight = 0.25;
    assert(DeformationKernel::evaluate(sample, result, error));
    assert(std::abs(result.displacementMagnitudeCm - 0.5) < 1e-12);

    // 4. Direction is normalized before applying displacement.
    sample.direction = {0.0, 4.0, 0.0};
    assert(DeformationKernel::evaluate(sample, result, error));
    assert(std::abs(result.displacementMagnitudeCm - 0.5) < 1e-12);
    assert(std::abs(result.displacementCm.y - 0.5) < 1e-12);

    // 5. Reject activation outside its normalized range.
    sample.activation = 1.1;
    assert(!DeformationKernel::evaluate(sample, result, error));
    assert(!error.empty());

    // 6. Reject negative surface influence weights.
    sample.activation = 1.0;
    sample.skinWeight = -0.1;
    assert(!DeformationKernel::evaluate(sample, result, error));

    // 7. Reject NaN coordinates.
    sample.skinWeight = 1.0;
    sample.restPositionCm.x = std::numeric_limits<double>::quiet_NaN();
    assert(!DeformationKernel::evaluate(sample, result, error));

    // 8. Reject zero direction when a non-zero deformation is requested.
    sample.restPositionCm = {0.0, 0.0, 0.0};
    sample.direction = {0.0, 0.0, 0.0};
    assert(!DeformationKernel::evaluate(sample, result, error));

    // 9. A zero displacement cap is valid and leaves the rest pose unchanged.
    sample.maxDisplacementCm = 0.0;
    assert(DeformationKernel::evaluate(sample, result, error));
    assert(result.displacementMagnitudeCm == 0.0);

    // 10. Batch evaluation applies distinct calibrated surface masks per vertex.
    const std::vector<SurfaceVertexSample> batch{
        {{0.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, 1.0, 0.0, 2.0},
        {{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, 1.0, 0.5, 2.0},
        {{2.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, 1.0, 1.0, 2.0}
    };
    std::vector<DeformationResult> batchResults;
    assert(SurfaceDeformationKernel::evaluateBatch(batch, batchResults, error));
    assert(batchResults.size() == 3);
    assert(batchResults[0].displacementMagnitudeCm == 0.0);
    assert(std::abs(batchResults[1].displacementMagnitudeCm - 1.0) < 1e-12);
    assert(std::abs(batchResults[2].displacementMagnitudeCm - 2.0) < 1e-12);

    // 11. Batch failure is atomic and identifies the failing vertex.
    auto invalidBatch = batch;
    invalidBatch[1].surfaceInfluenceWeight = 1.5;
    assert(!SurfaceDeformationKernel::evaluateBatch(invalidBatch, batchResults, error));
    assert(batchResults.empty());
    assert(error.find("surface vertex 1") != std::string::npos);

    // 12. Empty batch is a valid no-op.
    assert(SurfaceDeformationKernel::evaluateBatch({}, batchResults, error));
    assert(batchResults.empty());
    return 0;
}
