#include "anatomy/muscle_tendon_system.hpp"
#include "anatomy/muscle_system.hpp"

#include <cassert>
#include <cmath>
#include <limits>
#include <string>

using namespace automind::anatomy;

int main() {
    MuscleTendonSystem system;
    std::string error;
    MuscleTendonResult result{};

    assert(system.addMuscle({"pectoralis_major_L", 100.0}, error));
    assert(!system.addMuscle({"   ", 100.0}, error));
    assert(!system.addMuscle({"bad_force", std::numeric_limits<double>::quiet_NaN()}, error));
    assert(!system.addMuscle({"bad_force_inf", std::numeric_limits<double>::infinity()}, error));
    assert(system.addTendon({"pectoralis_tendon_L", 1000.0, 10.0, 0.2}, error));
    assert(!system.addTendon({"bad_tendon", -1.0, 10.0, 0.2}, error));
    assert(!system.addTendon({"bad_strain", 1.0, 1.0, 1.01}, error));
    assert(system.addSoftTissue({"chest_soft_tissue_L", 50.0, 1.0}, error));
    assert(!system.addSoftTissue({"bad_tissue", 1.0, -0.1}, error));
    assert(system.addAttachment({"pectoralis_chain_L", "pectoralis_major_L",
                                 "pectoralis_tendon_L", "chest_soft_tissue_L"}, error));
    assert(!system.addAttachment({"broken", "missing_muscle",
                                  "pectoralis_tendon_L", "chest_soft_tissue_L"}, error));
    assert(!system.addAttachment({"   ", "pectoralis_major_L",
                                  "pectoralis_tendon_L", "chest_soft_tissue_L"}, error));
    assert(!system.addAttachment({"pectoralis_chain_L", "pectoralis_major_L",
                                  "pectoralis_tendon_L", "chest_soft_tissue_L"}, error));

    assert(system.evaluate("pectoralis_chain_L", {0.0}, result, error));
    assert(result.muscleForceN == 0.0 && result.tendonElongationCm == 0.0);

    assert(system.evaluate("pectoralis_chain_L", {0.5}, result, error));
    assert(std::abs(result.muscleForceN - 50.0) < 1e-12);
    assert(std::abs(result.tendonElongationCm - 0.05) < 1e-12);
    assert(std::abs(result.tendonStrain - 0.005) < 1e-12);
    assert(result.softTissueDisplacementCm == 1.0);

    assert(system.evaluate("pectoralis_chain_L", {1.0}, result, error));
    assert(std::abs(result.tendonStrain - 0.01) < 1e-12);
    assert(result.softTissueDisplacementCm == 1.0);

    // Integration contract: reuse the existing MuscleSystem muscle and activation.
    MuscleDefinition existingMuscle;
    existingMuscle.id = "pectoralis_major_L";
    existingMuscle.activation = 0.25;
    assert(system.evaluateForMuscle("pectoralis_chain_L", existingMuscle, result, error));
    assert(std::abs(result.muscleForceN - 25.0) < 1e-12);

    MuscleDefinition wrongMuscle;
    wrongMuscle.id = "biceps_brachii_L";
    wrongMuscle.activation = 0.25;
    assert(!system.evaluateForMuscle("pectoralis_chain_L", wrongMuscle, result, error));
    assert(result.muscleForceN == 0.0);

    existingMuscle.activation = std::numeric_limits<double>::quiet_NaN();
    assert(!system.evaluateForMuscle("pectoralis_chain_L", existingMuscle, result, error));
    assert(result.muscleForceN == 0.0);

    assert(!system.evaluate("missing", {0.5}, result, error));
    assert(!error.empty());
    assert(result.muscleForceN == 0.0 && result.tendonStrain == 0.0);
    assert(!system.evaluate("pectoralis_chain_L", {1.1}, result, error));
    assert(!system.evaluate("pectoralis_chain_L", {std::numeric_limits<double>::quiet_NaN()}, result, error));
    assert(!system.evaluate("pectoralis_chain_L", {std::numeric_limits<double>::infinity()}, result, error));

    assert(system.addTendon({"overload_tendon", 100.0, 10.0, 0.05}, error));
    assert(system.addAttachment({"overload_chain", "pectoralis_major_L",
                                 "overload_tendon", "chest_soft_tissue_L"}, error));
    assert(!system.evaluate("overload_chain", {1.0}, result, error));
    assert(error.find("strain limit") != std::string::npos);
    assert(result.muscleForceN == 0.0);

    assert(system.addMuscle({"overflow_muscle", std::numeric_limits<double>::max()}, error));
    assert(system.addTendon({"overflow_tendon", 1e-300, 1e-300, 1.0}, error));
    assert(system.addSoftTissue({"overflow_tissue", 1e-300, 1.0}, error));
    assert(system.addAttachment({"overflow_chain", "overflow_muscle",
                                 "overflow_tendon", "overflow_tissue"}, error));
    assert(!system.evaluate("overflow_chain", {1.0}, result, error));
    assert(error.find("non-finite") != std::string::npos);
    assert(result.muscleForceN == 0.0);

    return 0;
}
