#pragma once
#include <string>
#include <unordered_map>
#include <vector>
namespace automind::anatomy::mhr {
struct BoneNameEntry { std::string canonical_name; std::vector<std::string> aliases; };
struct BoneNameResolution { std::string requested_name; std::string canonical_name; bool matched{false}; };
class BoneNameResolver final {
public:
 [[nodiscard]] bool configure(const std::vector<std::string>& imported_bone_names);
 [[nodiscard]] bool add_mapping(BoneNameEntry entry);
 [[nodiscard]] BoneNameResolution resolve(const std::string& name) const;
 [[nodiscard]] bool contains_canonical(const std::string& name) const;
private:
 std::unordered_map<std::string,std::string> imported_names_;
 std::unordered_map<std::string,std::string> aliases_;
};
struct LocalPoint { double x{0.0}; double y{0.0}; double z{0.0}; };
struct MuscleBoneRoute {
 std::string muscle_id, origin_bone, insertion_bone;
 LocalPoint origin_local, insertion_local;
 bool surface_landmarks_calibrated{false};
};
struct ResolvedMuscleRoute {
 std::string muscle_id, origin_bone, insertion_bone;
 LocalPoint origin_local, insertion_local;
 bool bone_names_resolved{false}, deformation_ready{false};
 std::string status;
};
[[nodiscard]] ResolvedMuscleRoute resolve_muscle_route(const BoneNameResolver&, const MuscleBoneRoute&);
} // namespace automind::anatomy::mhr
