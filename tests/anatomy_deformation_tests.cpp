#include "anatomy/deformation_kernel.hpp"

#include <cassert>
#include <cmath>
#include <limits>
#include <string>

using automind::anatomy::DeformationKernel;
using automind::anatomy::DeformationResult;
using automind::anatomy::DeformationSample;

int main() {
    std::string error;
    DeformationResult result{};

    // 1. Zero activation preserves the rest pose.
    DeformationSample sample{{1.0, 2.0, 3.0}, {0.0, 1.0, 0.0}, 0.0, 1.0, 2.0};
    assert(DeformationKernel::evaluate(sample, result, error));
    assert(result.positionCm.x == 1.0 && result.positionCm.y == 2.0 && result.positionCm.z == 3.0);

    // 2. Full activation and full weight reach, but never exceed, the cap.
    sample.activation = 1.0;
    assert(DeformationKernel::evaluate(sample, result, error));
    assert(std::abs(result.displacementMagnitudeCm - 2.0) < 1e-12);
    assert(std::abs(result.positionCm.y - 4.0) < 1e-12);

    // 3. Partial skin weight scales displacement linearly.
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

    // 6. Reject negative skin weights.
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
    return 0;
}
