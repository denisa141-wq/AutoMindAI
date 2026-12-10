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
constexpr float kMaxMicroSaccadeYawDegrees = 0.35F;
constexpr float kMaxMicroSaccadePitchDegrees = 0.20F;
constexpr float kMinBlinkIntervalSeconds = 2.5F;
constexpr float kBlinkIntervalVariationSeconds = 3.5F;
constexpr float kPi = 3.1415926535897932F;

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

unsigned int next_random(unsigned int& state) noexcept {
    // xorshift32: deterministic, allocation-free and independent of platform RNG.
    state ^= state << 13U;
    state ^= state >> 17U;
    state ^= state << 5U;
    return state;
}

float random_unit(unsigned int& state) noexcept {
    return static_cast<float>(next_random(state) & 0x00FFFFFFU) / 16777215.0F;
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

void EyeGazeController::update_micro_saccades(bool enabled, float delta_seconds) noexcept {
    if (!enabled) {
        micro_saccade_age_seconds_ = micro_saccade_duration_seconds_;
        micro_saccade_yaw_degrees_ = 0.0F;
        micro_saccade_pitch_degrees_ = 0.0F;
        return;
    }

    idle_elapsed_seconds_ += delta_seconds;
    if (micro_saccade_age_seconds_ >= micro_saccade_duration_seconds_ &&
        idle_elapsed_seconds_ >= next_micro_saccade_seconds_) {
        micro_saccade_yaw_degrees_ =
            (random_unit(random_state_) * 2.0F - 1.0F) * kMaxMicroSaccadeYawDegrees;
        micro_saccade_pitch_degrees_ =
            (random_unit(random_state_) * 2.0F - 1.0F) * kMaxMicroSaccadePitchDegrees;
        micro_saccade_duration_seconds_ = 0.07F + random_unit(random_state_) * 0.05F;
        micro_saccade_age_seconds_ = 0.0F;
        next_micro_saccade_seconds_ = idle_elapsed_seconds_ + 2.0F + random_unit(random_state_) * 2.0F;
    }

    if (micro_saccade_age_seconds_ < micro_saccade_duration_seconds_) {
        micro_saccade_age_seconds_ += delta_seconds;
    }
}

void EyeGazeController::update_automatic_blink(
    bool enabled, bool suppressed, float delta_seconds) noexcept {
    if (!enabled) {
        // Reset and reschedule only on the enabled -> disabled transition.
        // Repeated disabled updates must not consume RNG or shift the schedule.
        if (!automatic_blink_disabled_) {
            automatic_blink_active_ = false;
            blink_age_seconds_ = 0.0F;
            automatic_blink_weight_ = 0.0F;
            blink_elapsed_seconds_ = 0.0F;
            next_blink_seconds_ = kMinBlinkIntervalSeconds +
                random_unit(random_state_) * kBlinkIntervalVariationSeconds;
            automatic_blink_disabled_ = true;
        }
        return;
    }
    automatic_blink_disabled_ = false;
    if (suppressed) {
        // Defer a pending blink during a short speech accent without resetting
        // the interval; prolonged speech cannot postpone blinking indefinitely.
        if (automatic_blink_active_) {
            automatic_blink_active_ = false;
            blink_age_seconds_ = 0.0F;
            automatic_blink_weight_ = 0.0F;
        }
        return;
    }

    if (!automatic_blink_active_) {
        blink_elapsed_seconds_ += delta_seconds;
        if (blink_elapsed_seconds_ >= next_blink_seconds_) {
            automatic_blink_active_ = true;
            blink_age_seconds_ = 0.0F;
            blink_close_seconds_ = 0.075F + random_unit(random_state_) * 0.045F;
            blink_hold_seconds_ = 0.015F + random_unit(random_state_) * 0.035F;
            blink_open_seconds_ = 0.10F + random_unit(random_state_) * 0.065F;
        }
    }

    if (!automatic_blink_active_) {
        automatic_blink_weight_ = 0.0F;
        return;
    }

    blink_age_seconds_ += delta_seconds;
    const float close_end = blink_close_seconds_;
    const float hold_end = close_end + blink_hold_seconds_;
    const float open_end = hold_end + blink_open_seconds_;
    if (blink_age_seconds_ < close_end) {
        const float t = clamp(blink_age_seconds_ / close_end, 0.0F, 1.0F);
        automatic_blink_weight_ = t * t * (3.0F - 2.0F * t);
    } else if (blink_age_seconds_ < hold_end) {
        automatic_blink_weight_ = 1.0F;
    } else if (blink_age_seconds_ < open_end) {
        const float t = clamp((blink_age_seconds_ - hold_end) / blink_open_seconds_, 0.0F, 1.0F);
        const float smooth = t * t * (3.0F - 2.0F * t);
        automatic_blink_weight_ = 1.0F - smooth;
    } else {
        automatic_blink_weight_ = 0.0F;
        automatic_blink_active_ = false;
        blink_age_seconds_ = 0.0F;
        blink_elapsed_seconds_ = 0.0F;
        next_blink_seconds_ = kMinBlinkIntervalSeconds +
            random_unit(random_state_) * kBlinkIntervalVariationSeconds;
    }
}

void EyeGazeController::update(const EyeTarget& target, float delta_seconds) noexcept {
    if (!std::isfinite(delta_seconds) || delta_seconds <= 0.0F) return;
    const float dt = clamp(delta_seconds, 0.0F, 0.1F);
    auto angles = resolve_angles(target);
    const bool large_gaze_shift =
        std::abs(angles.left_yaw - state_.left_yaw_degrees) > 4.0F ||
        std::abs(angles.left_pitch - state_.left_pitch_degrees) > 3.0F ||
        std::abs(angles.right_yaw - state_.right_yaw_degrees) > 4.0F ||
        std::abs(angles.right_pitch - state_.right_pitch_degrees) > 3.0F;
    update_micro_saccades(target.micro_saccades_enabled && !large_gaze_shift, dt);
    const float emphasis = clamp(finite_or_zero(target.speech_emphasis), 0.0F, 1.0F);
    const bool speech_accent = target.speech_active && emphasis >= 0.82F;
    update_automatic_blink(target.automatic_blink_enabled,
                           target.suppress_automatic_blink || speech_accent, dt);
    float micro_envelope = 0.0F;
    if (target.micro_saccades_enabled &&
        micro_saccade_age_seconds_ < micro_saccade_duration_seconds_) {
        const float phase = clamp(micro_saccade_age_seconds_ / micro_saccade_duration_seconds_, 0.0F, 1.0F);
        micro_envelope = std::sin(kPi * phase);
    }
    const float micro_yaw = micro_saccade_yaw_degrees_ * micro_envelope;
    const float micro_pitch = micro_saccade_pitch_degrees_ * micro_envelope;
    angles.left_yaw = clamp(angles.left_yaw + micro_yaw, -kMaxYaw, kMaxYaw);
    angles.right_yaw = clamp(angles.right_yaw + micro_yaw, -kMaxYaw, kMaxYaw);
    angles.left_pitch = clamp(angles.left_pitch + micro_pitch, -kMaxPitch, kMaxPitch);
    angles.right_pitch = clamp(angles.right_pitch + micro_pitch, -kMaxPitch, kMaxPitch);

    const float blink_left = std::max(
        clamp(finite_or_zero(target.blink_left), 0.0F, 1.0F), automatic_blink_weight_);
    const float blink_right = std::max(
        clamp(finite_or_zero(target.blink_right), 0.0F, 1.0F), automatic_blink_weight_);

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
