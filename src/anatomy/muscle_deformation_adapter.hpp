#pragma once
#include "anatomy/deformation_kernel.hpp"
#include "anatomy/muscle_system.hpp"
#include <string>
namespace automind::anatomy {
[[nodiscard]] bool evaluate_muscle_deformation(const MuscleDefinition& muscle, DeformationSample sample,
 DeformationResult& result, std::string& error);
}