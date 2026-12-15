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

bool MuscleSystem::set_skeleton_bones(const std::vector<std::string>& bone_names) {
    if (bone_names.empty()) {
        return false;
    }

    std::unordered_set<std::string> candidate;
    for (const std::string& name : bone_names) {
        if (name.empty() || !candidate.insert(name).second) {
            return false;
        }
    }

    for (const MuscleDefinition& muscle : muscles_) {
        for (const MuscleAttachment& attachment : muscle.attachments) {
            if (!candidate.contains(attachment.bone_name)) {
                return false;
            }
        }
    }

    skeleton_bones_ = std::move(candidate);
    return true;
}

bool MuscleSystem::add_muscle(MuscleDefinition muscle) {
    if (skeleton_bones_.empty() || muscle.id.empty() ||
        muscle.display_name.empty() || find(muscle.id) != nullptr) {
        return false;
    }

    if (muscle.attachments.size() < 2 ||
        !std::isfinite(muscle.rest_length_cm) || muscle.rest_length_cm <= 0.0 ||
        !std::isfinite(muscle.max_contraction_ratio) ||
        muscle.max_contraction_ratio <= 0.0 ||
        muscle.max_contraction_ratio >= 1.0 ||
        !std::isfinite(muscle.activation) ||
        muscle.activation < 0.0 || muscle.activation > 1.0) {
        return false;
    }

    for (const MuscleAttachment& attachment : muscle.attachments) {
        if (attachment.bone_name.empty() ||
            !skeleton_bones_.contains(attachment.bone_name) ||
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
    if (skeleton_bones_.empty()) {
        issues.push_back({"", "No canonical skeleton bone set configured"});
    }

    for (const MuscleDefinition& muscle : muscles_) {
        if (muscle.attachments.size() < 2) {
            issues.push_back({muscle.id, "Muscle requires at least two attachment points"});
        }
        if (muscle.mesh_uri.empty()) {
            issues.push_back({muscle.id, "Muscle mesh asset is not assigned"});
        }
        for (const MuscleAttachment& attachment : muscle.attachments) {
            if (!skeleton_bones_.contains(attachment.bone_name)) {
                issues.push_back({
                    muscle.id,
                    "Attachment references a bone absent from the configured skeleton: " +
                        attachment.bone_name});
            }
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
