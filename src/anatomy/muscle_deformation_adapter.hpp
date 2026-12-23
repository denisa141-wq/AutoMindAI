#pragma once

#include "anatomy/deformation_kernel.hpp"
#include "anatomy/muscle_system.hpp"
#include "anatomy/muscle_tendon_system.hpp"

#include <string>

namespace automind::anatomy {

[[nodiscard]] bool evaluate_muscle_deformation(
    const MuscleDefinition& muscle,
    DeformationSample sample,
    DeformationResult& result,
    std::string& error);

// Combined M10 -> M9 evaluation. M10 computes activation-dependent mechanics;
// M9 applies a caller-supplied muscle-surface influence mask, not MHR Skin Weights.
struct MuscleTendonDeformationResult final {
    MuscleTendonResult mechanics{};
    DeformationResult deformation{};
};

[[nodiscard]] bool evaluate_muscle_tendon_deformation(
    const MuscleTendonSystem& muscleTendonSystem,
    const std::string& attachmentId,
    const MuscleDefinition& muscle,
    DeformationSample sample,
    MuscleTendonDeformationResult& result,
    std::string& error);

} // namespace automind::anatomy
