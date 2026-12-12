#include "avatar/mhr_expression_adapter.hpp"

#include <algorithm>
#include <cmath>

namespace automind::avatar {
namespace {
float safe_weight(float value) noexcept {
    return std::isfinite(value) ? std::clamp(value, 0.0F, 1.0F) : 0.0F;
}
float average(float a, float b) noexcept {
    return (safe_weight(a) + safe_weight(b)) * 0.5F;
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

    // Indices are kept in sync with assets/mhr_expression_map_v1.json.
    result.emplace("browDownLeft", safe_weight(c[0]));
    result.emplace("browDownRight", safe_weight(c[1]));
    result.emplace("cheekPuffLeft", safe_weight(c[2]));
    result.emplace("cheekPuffRight", safe_weight(c[3]));
    result.emplace("eyeBlinkLeft", safe_weight(c[12]));
    result.emplace("eyeBlinkRight", safe_weight(c[13]));
    result.emplace("browInnerUpLeft", safe_weight(c[22]));
    result.emplace("browInnerUpRight", safe_weight(c[23]));
    result.emplace("jawOpen", safe_weight(c[24]));
    result.emplace("mouthFrownLeft", safe_weight(c[30]));
    result.emplace("mouthFrownRight", safe_weight(c[31]));
    result.emplace("mouthSmileLeft", safe_weight(c[32]));
    result.emplace("mouthSmileRight", safe_weight(c[33]));
    result.emplace("mouthPucker", average(c[40], c[41]));
    return result;
}

} // namespace automind::avatar
