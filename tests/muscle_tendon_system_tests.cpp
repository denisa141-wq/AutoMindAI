#include "anatomy/muscle_tendon_system.hpp"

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
    assert(system.addTendon({"pectoralis_tendon_L", 1000.0, 10.0, 0.2}, error));
    assert(system.addSoftTissue({"chest_soft_tissue_L", 50.0, 1.0}, error));
    assert(system.addAttachment({"pectoralis_chain_L", "pectoralis_major_L", "pectoralis_tendon_L", "chest_soft_tissue_L"}, error));

    assert(system.evaluate("pectoralis_chain_L", {0.0}, result, error));
    assert(result.muscleForceN == 0.0 && result.tendonElongationCm == 0.0);

    assert(system.evaluate("pectoralis_chain_L", {0.5}, result, error));
    assert(std::abs(result.muscleForceN - 50.0) < 1e-12);
    assert(std::abs(result.tendonElongationCm - 0.05) < 1e-12);
    assert(std::abs(result.tendonStrain - 0.005) < 1e-12);
    assert(result.softTissueDisplacementCm == 1.0);

    assert(!system.evaluate("missing", {0.5}, result, error));
    assert(!error.empty());
    assert(!system.evaluate("pectoralis_chain_L", {1.1}, result, error));
    assert(!system.addMuscle({"bad", std::numeric_limits<double>::quiet_NaN()}, error));
    assert(!system.addAttachment({"broken", "missing_muscle", "pectoralis_tendon_L", "chest_soft_tissue_L"}, error));

    assert(system.evaluate("pectoralis_chain_L", {1.0}, result, error));
    assert(std::abs(result.tendonStrain - 0.01) < 1e-12);

    assert(system.addTendon({"overload_tendon", 100.0, 10.0, 0.05}, error));
    assert(system.addAttachment({"overload_chain", "pectoralis_major_L", "overload_tendon", "chest_soft_tissue_L"}, error));
    assert(!system.evaluate("overload_chain", {1.0}, result, error));
    assert(error.find("strain limit") != std::string::npos);
    return 0;
}
