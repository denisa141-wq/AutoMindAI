#pragma once

#include <array>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "avatar/eye_gaze_controller.hpp"

namespace automind::avatar {

enum class MhrExpressionStatus {
    Partial,
    InvalidCoefficientCount
};

struct MhrExpressionReport {
    MhrExpressionStatus status{MhrExpressionStatus::InvalidCoefficientCount};
    std::vector<std::string> unsupported_targets;

    [[nodiscard]] bool has_valid_input() const noexcept {
        return status == MhrExpressionStatus::Partial;
    }
};

// Converts Meta MHR's 72 expression coefficients to the existing AutoMindAI
// facial morph contract. Only explicitly reviewed indices are mapped.
// Tongue controls intentionally remain unsupported until deformation is tested.
class MhrExpressionAdapter final {
public:
    static constexpr std::size_t kCoefficientCount = 72;
    using Coefficients = std::array<float, kCoefficientCount>;
    using MorphWeights = std::unordered_map<std::string, float>;

    // MHR gaze coefficients 14..21, in this exact order:
    // down_L, down_R, left_L, left_R, right_L, right_R, up_L, up_R.
    // These are kept separate from MorphWeights because native MHR values are
    // signed [-1,1] and must not be mixed with the semantic [0,1] morph writer.
    using GazeWeights = std::array<float, 8>;

    [[nodiscard]] MhrExpressionReport validate(std::size_t coefficient_count) const;
    [[nodiscard]] MorphWeights map(const Coefficients& coefficients) const;
    [[nodiscard]] GazeWeights map_gaze(const Coefficients& coefficients) const;
    // Positive yaw is screen-right; positive pitch is up.
    [[nodiscard]] EyeTarget map_eye_target(const Coefficients& coefficients) const;
    [[nodiscard]] static const std::vector<std::string_view>& unsupported_targets();
};

} // namespace automind::avatar
