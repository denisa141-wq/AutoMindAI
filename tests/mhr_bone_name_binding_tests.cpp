#include "anatomy/mhr_bone_name_binding.hpp"
#include <cassert>
#include <limits>
using namespace automind::anatomy::mhr;
int main(){
 BoneNameResolver r;
 assert(r.configure({"root","l_uparm","l_lowarm","r_uparm"}));
 assert(!r.configure({"root","root"}));
 assert(r.configure({"root","l_uparm","l_lowarm","r_uparm"}));
 assert(r.add_mapping({"l_uparm",{"left_upper_arm","upperarm_l"}}));
 assert(r.add_mapping({"l_lowarm",{"left_forearm"}}));
 assert(!r.add_mapping({"missing_bone",{"unknown"}}));
 assert(!r.add_mapping({"l_lowarm",{"left_upper_arm"}}));
 assert(r.resolve("l_uparm").matched);
 assert(r.resolve("left_upper_arm").canonical_name=="l_uparm");
 assert(!r.resolve("L_UpperArm").matched);
 MuscleBoneRoute route{"BicepsBrachii_L","left_upper_arm","left_forearm",{1,2,3},{4,5,6}};
 auto pending=resolve_muscle_route(r,route);
 assert(pending.bone_names_resolved && !pending.deformation_ready);
 assert(pending.origin_bone=="l_uparm" && pending.insertion_bone=="l_lowarm");
 // Name resolution and finite coordinates must never enable deformation.
 assert(!resolve_muscle_route(r,route).deformation_ready);
 route.insertion_bone="nonexistent";
 assert(!resolve_muscle_route(r,route).bone_names_resolved);
 route.insertion_bone="left_forearm"; route.origin_local.x=std::numeric_limits<double>::quiet_NaN();
 auto invalid=resolve_muscle_route(r,route);
 assert(invalid.bone_names_resolved && !invalid.deformation_ready);
 assert(invalid.status=="invalid_local_coordinates");
}
