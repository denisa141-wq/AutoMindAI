#include "anatomy/muscle_deformation_adapter.hpp"

#include <cassert>
#include <cmath>
#include <string>

int main() {
    using namespace automind::anatomy;

    MuscleDefinition muscle;
    muscle.id = "pectoralis_major_L";
    muscle.display_name = "Pectoralis major left";
    muscle.activation = 0.5;

    DeformationSample sample{{1, 2, 3}, {0, 2, 0}, 0.0, 0.8, 2.0};
    DeformationResult result{};
    std::string error;

    // Legacy M9 adapter remains compatible.
    assert(evaluate_muscle_deformation(muscle, sample, result, error));
    assert(std::abs(result.displacementMagnitudeCm - 0.8) < 1e-12);
    assert(std::abs(result.positionCm.y - 2.8) < 1e-12);

    muscle.activation = 1.5;
    assert(!evaluate_muscle_deformation(muscle, sample, result, error));
    assert(!error.empty());

    // Configure the M10 chain and exercise the complete M10 -> M9 path.
    MuscleTendonSystem mechanics;
    assert(mechanics.addMuscle({"pectoralis_major_L", 100.0}, error));
    assert(mechanics.addTendon({"pectoralis_tendon_L", 1000.0, 10.0, 0.2}, error));
    assert(mechanics.addSoftTissue({"chest_soft_tissue_L", 50.0, 1.0}, error));
    assert(mechanics.addAttachment({"pectoralis_chain_L", "pectoralis_major_L",
                                    "pectoralis_tendon_L", "chest_soft_tissue_L"}, error));

    muscle.activation = 0.5;
    MuscleTendonDeformationResult combined{};
    assert(evaluate_muscle_tendon_deformation(
        mechanics, "pectoralis_chain_L", muscle, sample, combined, error));

    // M10 calculates 50 N and caps tissue displacement at 1 cm.
    assert(std::abs(combined.mechanics.muscleForceN - 50.0) < 1e-12);
    assert(std::abs(combined.mechanics.softTissueDisplacementCm - 1.0) < 1e-12);
    // M9 applies the caller-supplied surface influence once, not skeletal Skin Weights.
    assert(std::abs(combined.deformation.displacementMagnitudeCm - 0.8) < 1e-12);
    assert(std::abs(combined.deformation.positionCm.y - 2.8) < 1e-12);

    muscle.activation = 0.0;
    assert(evaluate_muscle_tendon_deformation(
        mechanics, "pectoralis_chain_L", muscle, sample, combined, error));
    assert(combined.mechanics.muscleForceN == 0.0);
    assert(combined.deformation.displacementMagnitudeCm == 0.0);

    // Invalid attachment must fail atomically and clear both result sections.
    combined.mechanics.muscleForceN = 999.0;
    combined.deformation.displacementMagnitudeCm = 999.0;
    assert(!evaluate_muscle_tendon_deformation(
        mechanics, "missing_chain", muscle, sample, combined, error));
    assert(!error.empty());
    assert(combined.mechanics.muscleForceN == 0.0);
    assert(combined.deformation.displacementMagnitudeCm == 0.0);

    return 0;
}
