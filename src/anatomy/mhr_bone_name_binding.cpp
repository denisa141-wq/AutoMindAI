#include "anatomy/mhr_bone_name_binding.hpp"
#include <cmath>
#include <utility>
namespace automind::anatomy::mhr {
bool BoneNameResolver::configure(const std::vector<std::string>& names) {
 if (names.empty()) return false;
 std::unordered_map<std::string,std::string> candidate;
 for (const auto& name:names) if(name.empty() || !candidate.emplace(name,name).second) return false;
 imported_names_=std::move(candidate); aliases_.clear(); return true;
}
bool BoneNameResolver::add_mapping(BoneNameEntry entry) {
 if(entry.canonical_name.empty() || !imported_names_.contains(entry.canonical_name)) return false;
 for(const auto& alias:entry.aliases) {
  if(alias.empty() || imported_names_.contains(alias)) return false;
  const auto it=aliases_.find(alias);
  if(it!=aliases_.end() && it->second!=entry.canonical_name) return false;
 }
 for(const auto& alias:entry.aliases) aliases_[alias]=entry.canonical_name;
 return true;
}
BoneNameResolution BoneNameResolver::resolve(const std::string& name) const {
 if(name.empty()) return {name,{},false};
 if(imported_names_.contains(name)) return {name,name,true};
 const auto it=aliases_.find(name);
 return it==aliases_.end()?BoneNameResolution{name,{},false}:BoneNameResolution{name,it->second,true};
}
bool BoneNameResolver::contains_canonical(const std::string& name) const { return imported_names_.contains(name); }
ResolvedMuscleRoute resolve_muscle_route(const BoneNameResolver& resolver,const MuscleBoneRoute& route) {
 ResolvedMuscleRoute out; out.muscle_id=route.muscle_id;
 const auto a=resolver.resolve(route.origin_bone), b=resolver.resolve(route.insertion_bone);
 out.bone_names_resolved=!route.muscle_id.empty() && a.matched && b.matched;
 if(!out.bone_names_resolved){out.status="unresolved_bone_name";return out;}
 const auto finite=[](const LocalPoint& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);};
 if(!finite(route.origin_local)||!finite(route.insertion_local)){out.status="invalid_local_coordinates";return out;}
 out.origin_bone=a.canonical_name; out.insertion_bone=b.canonical_name;
 out.origin_local=route.origin_local; out.insertion_local=route.insertion_local;
 out.deformation_ready=route.surface_landmarks_calibrated;
 out.status=out.deformation_ready?"resolved_and_surface_calibrated":"names_resolved_surface_calibration_pending";
 return out;
}
} // namespace automind::anatomy::mhr
