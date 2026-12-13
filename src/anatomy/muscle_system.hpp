#pragma once
#include <string>
#include <vector>
namespace automind::anatomy {
struct Vec3 { double x{0.0}; double y{0.0}; double z{0.0}; };
enum class MuscleKind { Skeletal, Facial, Smooth, Cardiac, TendonProxy };
enum class Side { Midline, Left, Right, Bilateral };
struct MuscleAttachment { std::string bone_name; Vec3 local_position{}; };
struct MuscleDefinition {
 std::string id; std::string display_name; MuscleKind kind{MuscleKind::Skeletal};
 Side side{Side::Midline}; std::vector<MuscleAttachment> attachments; std::string mesh_uri;
 double activation{0.0}; double rest_length_cm{0.0}; double max_contraction_ratio{0.0};
};
struct ValidationIssue { std::string muscle_id; std::string message; };
class MuscleSystem final {
public:
 [[nodiscard]] bool add_muscle(MuscleDefinition muscle);
 [[nodiscard]] bool set_activation(const std::string& id, double value) noexcept;
 [[nodiscard]] const std::vector<MuscleDefinition>& muscles() const noexcept { return muscles_; }
 [[nodiscard]] std::vector<ValidationIssue> validate() const;
 [[nodiscard]] const MuscleDefinition* find(const std::string& id) const noexcept;
private: std::vector<MuscleDefinition> muscles_;
};
}