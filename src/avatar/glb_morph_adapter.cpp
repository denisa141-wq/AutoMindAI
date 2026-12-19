#include "avatar/glb_morph_adapter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_set>

namespace automind::avatar {
namespace {
constexpr std::array<std::string_view, 18> kRequiredTargets{
    "eyeBlinkLeft", "eyeBlinkRight",
    "browDownLeft", "browDownRight",
    "browInnerUpLeft", "browInnerUpRight",
    "mouthSmileLeft", "mouthSmileRight",
    "mouthFrownLeft", "mouthFrownRight",
    "jawOpen", "mouthPucker",
    "tongueOut", "tongueUp", "tongueDown", "tongueCurl",
    "cheekPuffLeft", "cheekPuffRight"
};

float normalized(float value) noexcept {
    return std::isfinite(value) ? std::clamp(value, 0.0F, 1.0F) : 0.0F;
}
} // namespace

const std::vector<std::string_view>& GlbMorphAdapter::required_target_names() {
    static const std::vector<std::string_view> names(
        kRequiredTargets.begin(), kRequiredTargets.end());
    return names;
}

GlbMorphBindReport GlbMorphAdapter::bind(
    const std::vector<std::string>& imported_target_names) {
    report_ = {};
    bound_ = false;

    std::unordered_set<std::string> seen;
    std::unordered_set<std::string> duplicates;
    for (const auto& name : imported_target_names) {
        if (name.empty()) {
            report_.status = GlbMorphBindStatus::InvalidTargetName;
            return report_;
        }
        if (!seen.insert(name).second) {
            duplicates.insert(name);
        }
    }

    report_.duplicates.assign(duplicates.begin(), duplicates.end());
    std::sort(report_.duplicates.begin(), report_.duplicates.end());
    if (!report_.duplicates.empty()) {
        report_.status = GlbMorphBindStatus::DuplicateTargetNames;
        return report_;
    }

    for (const auto required : kRequiredTargets) {
        if (!seen.contains(std::string(required))) {
            report_.missing.emplace_back(required);
        }
    }
    if (!report_.missing.empty()) {
        report_.status = GlbMorphBindStatus::MissingRequiredTargets;
        return report_;
    }

    report_.status = GlbMorphBindStatus::Ready;
    bound_ = true;
    return report_;
}

GlbMorphAdapter::Weights GlbMorphAdapter::map_weights(
    const FacialMorphWeights& weights) const {
    if (!bound_) {
        return {};
    }

    return {
        {"eyeBlinkLeft", normalized(weights.eye_blink_left)},
        {"eyeBlinkRight", normalized(weights.eye_blink_right)},
        {"browDownLeft", normalized(weights.brow_down_left)},
        {"browDownRight", normalized(weights.brow_down_right)},
        {"browInnerUpLeft", normalized(weights.brow_inner_up_left)},
        {"browInnerUpRight", normalized(weights.brow_inner_up_right)},
        {"mouthSmileLeft", normalized(weights.mouth_smile_left)},
        {"mouthSmileRight", normalized(weights.mouth_smile_right)},
        {"mouthFrownLeft", normalized(weights.mouth_frown_left)},
        {"mouthFrownRight", normalized(weights.mouth_frown_right)},
        {"jawOpen", normalized(weights.jaw_open)},
        {"mouthPucker", normalized(weights.mouth_pucker)},
        {"tongueOut", normalized(weights.tongue_out)},
        {"tongueUp", normalized(weights.tongue_up)},
        {"tongueDown", normalized(weights.tongue_down)},
        {"tongueCurl", normalized(weights.tongue_curl)},
        {"cheekPuffLeft", normalized(weights.cheek_puff_left)},
        {"cheekPuffRight", normalized(weights.cheek_puff_right)}
    };
}

} // namespace automind::avatar
