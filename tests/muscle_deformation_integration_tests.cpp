#include "anatomy/muscle_deformation_adapter.hpp"
#include <cassert>
#include <cmath>
#include <string>
int main(){
 using namespace automind::anatomy;
 MuscleDefinition m;m.id="pectoralis_major_L";m.display_name="Pectoralis major left";m.activation=0.5;
 DeformationSample sample{{1,2,3},{0,2,0},0.0,0.8,2.0};DeformationResult result{};std::string error;
 assert(evaluate_muscle_deformation(m,sample,result,error));
 assert(std::abs(result.displacementMagnitudeCm-0.8)<1e-12);
 assert(std::abs(result.positionCm.y-2.8)<1e-12);
 m.activation=1.5;assert(!evaluate_muscle_deformation(m,sample,result,error));assert(!error.empty());return 0;
}