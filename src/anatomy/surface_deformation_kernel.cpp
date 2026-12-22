#include "anatomy/surface_deformation_kernel.hpp"

namespace automind::anatomy {

bool SurfaceDeformationKernel::evaluateBatch(
    const std::vector<SurfaceVertexSample>& samples,
    std::vector<DeformationResult>& results,
    std::string& error) {
    results.clear();
    error.clear();
    results.reserve(samples.size());

    for (std::size_t index = 0; index < samples.size(); ++index) {
        const SurfaceVertexSample& vertex = samples[index];
        const DeformationSample pointSample{
            vertex.restPositionCm,
            vertex.direction,
            vertex.activation,
            vertex.surfaceInfluenceWeight,
            vertex.maxDisplacementCm
        };

        DeformationResult result{};
        std::string vertexError;
        if (!DeformationKernel::evaluate(pointSample, result, vertexError)) {
            results.clear();
            error = "surface vertex " + std::to_string(index) + ": " + vertexError;
            return false;
        }
        results.push_back(result);
    }

    return true;
}

} // namespace automind::anatomy
