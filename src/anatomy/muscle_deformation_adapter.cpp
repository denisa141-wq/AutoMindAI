#include "anatomy/muscle_deformation_adapter.hpp"
#include <cmath>
namespace automind::anatomy {
bool evaluate_muscle_deformation(const MuscleDefinition& muscle,DeformationSample sample,
 DeformationResult& result,std::string& error) {
 if(muscle.id.empty()||!std::isfinite(muscle.activation)||muscle.activation<0.0||muscle.activation>1.0){
  result={}; error="muscle definition or activation is invalid"; return false;
 }
 sample.activation=muscle.activation;
 return DeformationKernel::evaluate(sample,result,error);
}
}