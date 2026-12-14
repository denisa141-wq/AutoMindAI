#include "anatomy/muscle_system.hpp"
#include <cassert>
#include <cmath>
using namespace automind::anatomy;
int main(){
 MuscleSystem s;
 assert(!s.add_muscle(MuscleDefinition{}));
 assert(s.set_skeleton_bones({"root","l_clavicle","l_uparm","l_lowarm","l_wrist"}));
 MuscleDefinition m;m.id="biceps_brachii_l";m.display_name="Biceps brachii (left)";
 m.side=Side::Left;m.attachments={{"l_clavicle",{0,0,0}},{"l_lowarm",{0,0,0}}};
 m.mesh_uri="Anatomy/Muscles/biceps_brachii_l.stl";m.rest_length_cm=28.0;m.max_contraction_ratio=0.25;
 assert(s.add_muscle(m));assert(!s.add_muscle(m));assert(s.find(m.id));assert(s.set_activation(m.id,0.75));
 assert(!s.set_activation(m.id,1.5));assert(!s.set_activation("missing",0.2));assert(s.validate().empty());
 MuscleDefinition bad=m;bad.id="bad";bad.attachments={{"Scapula",{0,0,0}},{"Radius",{0,0,0}}};
 assert(!s.add_muscle(bad));
 MuscleDefinition nan=m;nan.id="nan";nan.rest_length_cm=std::nan("");
 assert(!s.add_muscle(nan));
 assert(!s.set_skeleton_bones({"root","l_clavicle","l_clavicle"}));
 return 0;
}
