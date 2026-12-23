#include "avatar/mhr_expression_adapter.hpp"

#include <algorithm>
#include <cmath>

namespace automind::avatar {
namespace {
float safe_signed_weight(float value) noexcept {
    return std::isfinite(value) ? std::clamp(value, -1.0F, 1.0F) : 0.0F;
}
float average_signed(float a, float b) noexcept {
    return (safe_signed_weight(a) + safe_signed_weight(b)) * 0.5F;
}
} // namespace

const std::vector<std::string_view>& MhrExpressionAdapter::unsupported_targets() {
    static const std::vector<std::string_view> names{
        "tongueOut", "tongueUp", "tongueDown", "tongueCurl"
    };
    return names;
}

MhrExpressionReport MhrExpressionAdapter::validate(std::size_t coefficient_count) const {
    MhrExpressionReport report;
    report.unsupported_targets.reserve(unsupported_targets().size());
    for (const auto name : unsupported_targets()) {
        report.unsupported_targets.emplace_back(name);
    }
    report.status = coefficient_count == kCoefficientCount
        ? MhrExpressionStatus::Partial
        : MhrExpressionStatus::InvalidCoefficientCount;
    return report;
}

MhrExpressionAdapter::MorphWeights MhrExpressionAdapter::map(
    const Coefficients& c) const {
    MorphWeights result;
    result.reserve(14);

    // MHR v1.x face_expr_coeffs are signed semantic blendshape weights.
    // Keep the [-1, 1] domain; do not convert negative values to zero.
    // Indices are kept in sync with assets/mhr_expression_map_v1.json.
    result.emplace("browDownLeft", safe_signed_weight(c[0]));
    result.emplace("browDownRight", safe_signed_weight(c[1]));
    result.emplace("cheekPuffLeft", safe_signed_weight(c[2]));
    result.emplace("cheekPuffRight", safe_signed_weight(c[3]));
    result.emplace("eyeBlinkLeft", safe_signed_weight(c[12]));
    result.emplace("eyeBlinkRight", safe_signed_weight(c[13]));
    result.emplace("browInnerUpLeft", safe_signed_weight(c[22]));
    result.emplace("browInnerUpRight", safe_signed_weight(c[23]));
    result.emplace("jawOpen", safe_signed_weight(c[24]));
    result.emplace("mouthFrownLeft", safe_signed_weight(c[30]));
    result.emplace("mouthFrownRight", safe_signed_weight(c[31]));
    result.emplace("mouthSmileLeft", safe_signed_weight(c[32]));
    result.emplace("mouthSmileRight", safe_signed_weight(c[33]));
    result.emplace("mouthPucker", average_signed(c[40], c[41]));
    return result;
}

MhrExpressionAdapter::GazeWeights MhrExpressionAdapter::map_gaze(
    const Coefficients& c) const {
    // Official MHR coefficient order from mhr_face_expression_catalog_v1.json:
    // 14 eyesLookDown_L, 15 eyesLookDown_R, 16 eyesLookLeft_L,
    // 17 eyesLookLeft_R, 18 eyesLookRight_L, 19 eyesLookRight_R,
    // 20 eyesLookUp_L, 21 eyesLookUp_R.
    GazeWeights result{};
    for (std::size_t i = 0; i < result.size(); ++i) {
        result[i] = safe_signed_weight(c[14 + i]);
    }
    return result;
}


EyeTarget MhrExpressionAdapter::map_eye_target(const Coefficients& c) const {
    const auto gaze = map_gaze(c);
    EyeTarget target;
    const auto axis = [](float positive, float negative) noexcept {
        return std::clamp(positive - negative, -1.0F, 1.0F);
    };
    constexpr float kMaxYawDegrees = 25.0F;
    constexpr float kMaxPitchDegrees = 15.0F;
    // MHR order: down_L, down_R, left_L, left_R, right_L, right_R, up_L, up_R.
    target.left_yaw_degrees = axis(gaze[4], gaze[2]) * kMaxYawDegrees;
    target.right_yaw_degrees = axis(gaze[5], gaze[3]) * kMaxYawDegrees;
    target.left_pitch_degrees = axis(gaze[6], gaze[0]) * kMaxPitchDegrees;
    target.right_pitch_degrees = axis(gaze[7], gaze[1]) * kMaxPitchDegrees;
    // Blink is unipolar: negative signed values cannot open the eyelid.
    target.blink_left = std::clamp(std::isfinite(c[12]) ? c[12] : 0.0F, 0.0F, 1.0F);
    target.blink_right = std::clamp(std::isfinite(c[13]) ? c[13] : 0.0F, 0.0F, 1.0F);
    return target;
}

} // namespace automind::avatar
