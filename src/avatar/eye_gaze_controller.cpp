#include "avatar/eye_gaze_controller.hpp"

#include <algorithm>
#include <cmath>

namespace automind::avatar {
namespace {
constexpr float kMaxYaw = 25.0F;
constexpr float kMaxPitch = 15.0F;
constexpr float kMinPupil = 0.28F;
constexpr float kMaxPupil = 0.82F;
constexpr float kGazeSpeed = 12.0F;
constexpr float kBlinkSpeed = 20.0F;
constexpr float kPupilSpeed = 5.0F;
constexpr float kHorizontalHalfFovRadians = 0.7853981633974483F; // 45 degrees
constexpr float kVerticalHalfFovRadians = 0.5235987755982988F;   // 30 degrees
constexpr float kMaxConvergenceDegrees = 4.0F;

float finite_or_zero(float value) noexcept {
    return std::isfinite(value) ? value : 0.0F;
}

float clamp(float value, float low, float high) noexcept {
    return std::max(low, std::min(high, value));
}

float approach(float current, float target, float speed, float dt) noexcept {
    const float alpha = 1.0F - std::exp(-speed * dt);
    return current + (target - current) * alpha;
}

struct ResolvedAngles {
    float left_yaw;
    float left_pitch;
    float right_yaw;
    float right_pitch;
};

ResolvedAngles resolve_angles(const EyeTarget& target) noexcept {
    if (!target.use_screen_target) {
        return {
            clamp(finite_or_zero(target.left_yaw_degrees), -kMaxYaw, kMaxYaw),
            clamp(finite_or_zero(target.left_pitch_degrees), -kMaxPitch, kMaxPitch),
            clamp(finite_or_zero(target.right_yaw_degrees), -kMaxYaw, kMaxYaw),
            clamp(finite_or_zero(target.right_pitch_degrees), -kMaxPitch, kMaxPitch)
        };
    }

    const float x = clamp(finite_or_zero(target.screen_x), -1.0F, 1.0F);
    const float y = clamp(finite_or_zero(target.screen_y), -1.0F, 1.0F);
    const float yaw = std::atan(x * std::tan(kHorizontalHalfFovRadians)) * 57.29577951308232F;
    const float pitch = -std::atan(y * std::tan(kVerticalHalfFovRadians)) * 57.29577951308232F;
    const float convergence = clamp(finite_or_zero(target.convergence), 0.0F, 1.0F) * kMaxConvergenceDegrees;
    return {
        clamp(yaw + convergence * 0.5F, -kMaxYaw, kMaxYaw),
        clamp(pitch, -kMaxPitch, kMaxPitch),
        clamp(yaw - convergence * 0.5F, -kMaxYaw, kMaxYaw),
        clamp(pitch, -kMaxPitch, kMaxPitch)
    };
}
} // namespace

void EyeGazeController::update(const EyeTarget& target, float delta_seconds) noexcept {
    if (!std::isfinite(delta_seconds) || delta_seconds <= 0.0F) return;
    const float dt = clamp(delta_seconds, 0.0F, 0.1F);
    const auto angles = resolve_angles(target);
    const float blink_left = clamp(finite_or_zero(target.blink_left), 0.0F, 1.0F);
    const float blink_right = clamp(finite_or_zero(target.blink_right), 0.0F, 1.0F);

    state_.left_yaw_degrees = approach(state_.left_yaw_degrees, angles.left_yaw, kGazeSpeed, dt);
    state_.left_pitch_degrees = approach(state_.left_pitch_degrees, angles.left_pitch, kGazeSpeed, dt);
    state_.right_yaw_degrees = approach(state_.right_yaw_degrees, angles.right_yaw, kGazeSpeed, dt);
    state_.right_pitch_degrees = approach(state_.right_pitch_degrees, angles.right_pitch, kGazeSpeed, dt);
    state_.blink_left = approach(state_.blink_left, blink_left, kBlinkSpeed, dt);
    state_.blink_right = approach(state_.blink_right, blink_right, kBlinkSpeed, dt);

    float pupil_target = 0.55F;
    if (target.has_ambient_luminance && std::isfinite(target.ambient_luminance)) {
        const float luminance = clamp(target.ambient_luminance, 0.0F, 1.0F);
        pupil_target = clamp(0.82F - 0.54F * luminance, kMinPupil, kMaxPupil);
    }
    state_.pupil_diameter = approach(state_.pupil_diameter, pupil_target, kPupilSpeed, dt);

    state_.left_yaw_degrees = clamp(state_.left_yaw_degrees, -kMaxYaw, kMaxYaw);
    state_.right_yaw_degrees = clamp(state_.right_yaw_degrees, -kMaxYaw, kMaxYaw);
    state_.left_pitch_degrees = clamp(state_.left_pitch_degrees, -kMaxPitch, kMaxPitch);
    state_.right_pitch_degrees = clamp(state_.right_pitch_degrees, -kMaxPitch, kMaxPitch);
    state_.blink_left = clamp(state_.blink_left, 0.0F, 1.0F);
    state_.blink_right = clamp(state_.blink_right, 0.0F, 1.0F);
    state_.pupil_diameter = clamp(state_.pupil_diameter, kMinPupil, kMaxPupil);
}

const EyeState& EyeGazeController::state() const noexcept { return state_; }

} // namespace automind::avatar
