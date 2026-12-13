#include "anatomy/muscle_system.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace automind::anatomy {

const MuscleDefinition* MuscleSystem::find(const std::string& id) const noexcept {
    const auto it = std::find_if(
        muscles_.begin(), muscles_.end(),
        [&](const MuscleDefinition& muscle) { return muscle.id == id; });
    return it == muscles_.end() ? nullptr : &*it;
}

bool MuscleSystem::add_muscle(MuscleDefinition muscle) {
    if (muscle.id.empty() || muscle.display_name.empty() || find(muscle.id) != nullptr) {
        return false;
    }

    if (muscle.attachments.size() < 2 ||
        !std::isfinite(muscle.rest_length_cm) || muscle.rest_length_cm <= 0.0 ||
        !std::isfinite(muscle.max_contraction_ratio) ||
        muscle.max_contraction_ratio <= 0.0 || muscle.max_contraction_ratio >= 1.0 ||
        !std::isfinite(muscle.activation) ||
        muscle.activation < 0.0 || muscle.activation > 1.0) {
        return false;
    }

    for (const MuscleAttachment& attachment : muscle.attachments) {
        if (attachment.bone_name.empty() ||
            !std::isfinite(attachment.local_position.x) ||
            !std::isfinite(attachment.local_position.y) ||
            !std::isfinite(attachment.local_position.z)) {
            return false;
        }
    }

    muscles_.push_back(std::move(muscle));
    return true;
}

bool MuscleSystem::set_activation(const std::string& id, double value) noexcept {
    if (!std::isfinite(value) || value < 0.0 || value > 1.0) {
        return false;
    }

    for (MuscleDefinition& muscle : muscles_) {
        if (muscle.id == id) {
            muscle.activation = value;
            return true;
        }
    }
    return false;
}

std::vector<ValidationIssue> MuscleSystem::validate() const {
    std::vector<ValidationIssue> issues;
    for (const MuscleDefinition& muscle : muscles_) {
        if (muscle.attachments.size() < 2) {
            issues.push_back({muscle.id, "Muscle requires at least two attachment points"});
        }
        if (muscle.mesh_uri.empty()) {
            issues.push_back({muscle.id, "Muscle mesh asset is not assigned"});
        }
        if (!std::isfinite(muscle.rest_length_cm) || muscle.rest_length_cm <= 0.0) {
            issues.push_back({muscle.id, "Rest length must be finite and positive"});
        }
        if (!std::isfinite(muscle.activation) ||
            muscle.activation < 0.0 || muscle.activation > 1.0) {
            issues.push_back({muscle.id, "Activation is outside [0,1]"});
        }
    }
    return issues;
}

} // namespace automind::anatomy
