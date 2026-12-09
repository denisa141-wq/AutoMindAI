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
} // namespace

void EyeGazeController::update(const EyeTarget& target, float delta_seconds) noexcept {
    if (!std::isfinite(delta_seconds) || delta_seconds <= 0.0F) return;
    const float dt = clamp(delta_seconds, 0.0F, 0.1F);

    const float left_yaw = clamp(finite_or_zero(target.left_yaw_degrees), -kMaxYaw, kMaxYaw);
    const float left_pitch = clamp(finite_or_zero(target.left_pitch_degrees), -kMaxPitch, kMaxPitch);
    const float right_yaw = clamp(finite_or_zero(target.right_yaw_degrees), -kMaxYaw, kMaxYaw);
    const float right_pitch = clamp(finite_or_zero(target.right_pitch_degrees), -kMaxPitch, kMaxPitch);
    const float blink_left = clamp(finite_or_zero(target.blink_left), 0.0F, 1.0F);
    const float blink_right = clamp(finite_or_zero(target.blink_right), 0.0F, 1.0F);

    state_.left_yaw_degrees = approach(state_.left_yaw_degrees, left_yaw, kGazeSpeed, dt);
    state_.left_pitch_degrees = approach(state_.left_pitch_degrees, left_pitch, kGazeSpeed, dt);
    state_.right_yaw_degrees = approach(state_.right_yaw_degrees, right_yaw, kGazeSpeed, dt);
    state_.right_pitch_degrees = approach(state_.right_pitch_degrees, right_pitch, kGazeSpeed, dt);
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
