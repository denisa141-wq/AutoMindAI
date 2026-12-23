#include "avatar/mhr_expression_adapter.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>

using namespace automind::avatar;

int main() {
    MhrExpressionAdapter adapter;
    const auto report = adapter.validate(MhrExpressionAdapter::kCoefficientCount);
    assert(report.has_valid_input());
    assert(report.status == MhrExpressionStatus::Partial);
    assert(report.unsupported_targets.size() == 4);

    assert(!adapter.validate(71).has_valid_input());
    assert(!adapter.validate(73).has_valid_input());

    MhrExpressionAdapter::Coefficients coefficients{};
    coefficients[0] = 0.4F;
    coefficients[1] = 1.5F;   // Upper bound is enforced.
    coefficients[2] = -0.5F;  // Negative MHR deformation must be preserved.
    coefficients[3] = -1.5F;  // Lower bound is enforced.
    coefficients[12] = 0.8F;
    coefficients[13] = -0.35F;
    coefficients[14] = -0.1F;
    coefficients[15] = 0.2F;
    coefficients[16] = -0.3F;
    coefficients[17] = 0.4F;
    coefficients[18] = -0.5F;
    coefficients[19] = 0.6F;
    coefficients[20] = -0.7F;
    coefficients[21] = 0.8F;
    coefficients[22] = -0.25F;
    coefficients[24] = std::numeric_limits<float>::quiet_NaN();
    coefficients[32] = -0.65F;
    coefficients[40] = -0.2F;
    coefficients[41] = 0.6F;

    const auto mapped = adapter.map(coefficients);
    assert(mapped.size() == 14);
    assert(std::abs(mapped.at("browDownLeft") - 0.4F) < 0.0001F);
    assert(mapped.at("browDownRight") == 1.0F);
    assert(std::abs(mapped.at("cheekPuffLeft") + 0.5F) < 0.0001F);
    assert(mapped.at("cheekPuffRight") == -1.0F);
    assert(mapped.at("eyeBlinkLeft") == 0.8F);
    assert(std::abs(mapped.at("eyeBlinkRight") + 0.35F) < 0.0001F);
    assert(std::abs(mapped.at("browInnerUpLeft") + 0.25F) < 0.0001F);
    assert(mapped.at("jawOpen") == 0.0F); // Non-finite input is neutralized.
    assert(std::abs(mapped.at("mouthSmileLeft") + 0.65F) < 0.0001F);
    assert(std::abs(mapped.at("mouthPucker") - 0.2F) < 0.0001F);

    const auto gaze = adapter.map_gaze(coefficients);
    const MhrExpressionAdapter::GazeWeights expected{
        -0.1F, 0.2F, -0.3F, 0.4F, -0.5F, 0.6F, -0.7F, 0.8F
    };
    for (std::size_t i = 0; i < gaze.size(); ++i) {
        assert(std::abs(gaze[i] - expected[i]) < 0.0001F);
    }


    const auto eye_target = adapter.map_eye_target(coefficients);
    assert(std::abs(eye_target.left_yaw_degrees - 10.0F) < 0.0001F);
    assert(std::abs(eye_target.right_yaw_degrees - 5.0F) < 0.0001F);
    assert(std::abs(eye_target.left_pitch_degrees + 9.0F) < 0.0001F);
    assert(std::abs(eye_target.right_pitch_degrees - 3.0F) < 0.0001F);
    assert(std::abs(eye_target.blink_left - 0.8F) < 0.0001F);
    assert(eye_target.blink_right == 0.0F);

    MhrExpressionAdapter::Coefficients directional{};
    directional[16] = 0.75F;
    directional[18] = 0.25F;
    directional[14] = 0.5F;
    directional[20] = 0.5F;
    directional[17] = std::numeric_limits<float>::infinity();
    const auto directional_target = adapter.map_eye_target(directional);
    assert(std::abs(directional_target.left_yaw_degrees + 12.5F) < 0.0001F);
    assert(std::abs(directional_target.left_pitch_degrees) < 0.0001F);
    assert(directional_target.right_yaw_degrees == 0.0F);

    coefficients[14] = std::numeric_limits<float>::quiet_NaN();
    coefficients[15] = 1.7F;
    const auto sanitized_gaze = adapter.map_gaze(coefficients);
    assert(sanitized_gaze[0] == 0.0F);
    assert(sanitized_gaze[1] == 1.0F);

    for (const auto target : adapter.unsupported_targets()) {
        assert(!mapped.contains(std::string(target)));
    }

    std::cout << "MHR expression adapter tests passed\n";
    return 0;
}
