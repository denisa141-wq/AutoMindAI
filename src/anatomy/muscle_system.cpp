#include "anatomy/muscle_system.hpp"
#include <algorithm>
#include <cmath>
#include <utility>
namespace automind::anatomy {
const MuscleDefinition* MuscleSystem::find(const std::string& id) const noexcept {
 const auto it=std::find_if(muscles_.begin(),muscles_.end(),[&](const auto& m){return m.id==id;});
 return it==muscles_.end()?nullptr:&*it;
}
bool MuscleSystem::add_muscle(MuscleDefinition muscle) {
 if(muscle.id.empty()||muscle.display_name.empty()||find(muscle.id)) return false;
 if(muscle.attachments.size()<2||!std::isfinite(muscle.rest_length_cm)||muscle.rest_length_cm<=0.0||
    !std::isfinite(muscle.max_contraction_ratio)||muscle.max_contraction_ratio<=0.0||
    muscle.max_contraction_ratio>=1.0||!std::isfinite(muscle.activation)||
    muscle.activation<0.0||muscle.activation>1.0) return false;
 for(const auto& a:muscle.attachments)
  if(a.bone_name.empty()||!std::isfinite(a.local_position.x)||!std::isfinite(a.local_position.y)||!std::isfinite(a.local_position.z)) return false;
 muscles_.push_back(std::move(muscle)); return true;
}
bool MuscleSystem::set_activation(const std::string& id,double value) noexcept {
 if(!std::isfinite(value)||value<0.0||value>1.0) return false;
 for(auto& m:muscles_) if(m.id==id){m.activation=value;return true;} return false;
}
std::vector<ValidationIssue> MuscleSystem::validate() const {
 std::vector<ValidationIssue> issues;
 for(const auto& m:muscles_){
  if(m.attachments.size()<2) issues.push_back({m.id,"Muscle requires at least two attachment points"});
  if(m.mesh_uri.empty()) issues.push_back({m.id,"Muscle mesh asset is not assigned"});
  if(!std::isfinite(m.rest_length_cm)||m.rest_length_cm<=0.0) issues.push_back({m.id,"Rest length must be finite and positive"});
  if(!std::isfinite(m.activation)||m.activation<0.0||m.activation>1.0) issues.push_back({m.id,"Activation is outside [0,1]"});
 }
 return issues;
}
}