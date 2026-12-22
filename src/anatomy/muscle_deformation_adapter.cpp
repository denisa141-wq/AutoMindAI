#include "anatomy/muscle_deformation_adapter.hpp"

#include <cmath>

namespace automind::anatomy {

bool evaluate_muscle_deformation(
    const MuscleDefinition& muscle,
    DeformationSample sample,
    DeformationResult& result,
    std::string& error) {
    if (muscle.id.empty() || !std::isfinite(muscle.activation) ||
        muscle.activation < 0.0 || muscle.activation > 1.0) {
        result = {};
        error = "muscle definition or activation is invalid";
        return false;
    }

    sample.activation = muscle.activation;
    return DeformationKernel::evaluate(sample, result, error);
}

bool evaluate_muscle_tendon_deformation(
    const MuscleTendonSystem& muscleTendonSystem,
    const std::string& attachmentId,
    const MuscleDefinition& muscle,
    DeformationSample sample,
    MuscleTendonDeformationResult& result,
    std::string& error) {
    result = {};
    error.clear();

    MuscleTendonResult mechanics{};
    if (!muscleTendonSystem.evaluateForMuscle(attachmentId, muscle, mechanics, error)) {
        return false;
    }

    // M10 has already applied muscle activation when calculating force and
    // tissue displacement. M9 therefore receives activation=1; reapplying it
    // would square activation. The surface mask is independent of MHR Skin Weights.
    sample.activation = 1.0;
    sample.maxDisplacementCm = mechanics.softTissueDisplacementCm;

    DeformationResult deformation{};
    if (!DeformationKernel::evaluate(sample, deformation, error)) {
        return false;
    }

    result.mechanics = mechanics;
    result.deformation = deformation;
    return true;
}

} // namespace automind::anatomy
