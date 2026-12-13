#include "anatomy/muscle_system.hpp"
#include <cassert>
#include <cmath>
using namespace automind::anatomy;
int main(){
 MuscleSystem s; MuscleDefinition m; m.id="biceps_brachii_l";m.display_name="Biceps brachii (left)";
 m.side=Side::Left;m.attachments={{"Scapula",{0,0,0}},{"Radius",{0,0,0}}};
 m.mesh_uri="Anatomy/Muscles/biceps_brachii_l.stl";m.rest_length_cm=28.0;m.max_contraction_ratio=0.25;
 assert(s.add_muscle(m));assert(!s.add_muscle(m));assert(s.find(m.id));assert(s.set_activation(m.id,0.75));
 assert(!s.set_activation(m.id,1.5));assert(!s.set_activation("missing",0.2));assert(s.validate().empty());
 MuscleDefinition bad;bad.id="bad";bad.display_name="Bad";bad.attachments={{"Humerus",{0,0,0}}};
 bad.rest_length_cm=std::nan("");bad.max_contraction_ratio=0.2;assert(!s.add_muscle(bad));return 0;
}