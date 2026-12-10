#include "avatar/eye_gaze_controller.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>

using automind::avatar::EyeGazeController;
using automind::avatar::EyeTarget;

int main() {
    EyeGazeController controller;
    EyeTarget target;
    target.micro_saccades_enabled = false; // Keep legacy deterministic assertions isolated.
    target.left_yaw_degrees = 80.0F;
    target.left_pitch_degrees = -40.0F;
    target.right_yaw_degrees = -80.0F;
    target.right_pitch_degrees = 40.0F;
    target.blink_left = 1.0F;
    target.blink_right = 0.5F;
    target.has_ambient_luminance = true;
    target.ambient_luminance = 1.0F;

    for (int i = 0; i < 100; ++i) controller.update(target, 1.0F / 60.0F);
    const auto& bright = controller.state();
    assert(bright.left_yaw_degrees <= 25.0F && bright.left_yaw_degrees > 24.9F);
    assert(bright.left_pitch_degrees >= -15.0F && bright.left_pitch_degrees < -14.9F);
    assert(bright.right_yaw_degrees >= -25.0F && bright.right_yaw_degrees < -24.9F);
    assert(bright.blink_left > 0.99F && bright.blink_right > 0.49F);
    assert(bright.pupil_diameter >= 0.28F && bright.pupil_diameter < 0.30F);

    target.ambient_luminance = 0.0F;
    for (int i = 0; i < 100; ++i) controller.update(target, 1.0F / 60.0F);
    assert(controller.state().pupil_diameter > 0.80F);

    target.has_ambient_luminance = false;
    for (int i = 0; i < 100; ++i) controller.update(target, 1.0F / 60.0F);
    assert(std::abs(controller.state().pupil_diameter - 0.55F) < 0.001F);

    const auto before = controller.state().left_yaw_degrees;
    controller.update(target, std::numeric_limits<float>::quiet_NaN());
    assert(controller.state().left_yaw_degrees == before);

    target.left_yaw_degrees = std::numeric_limits<float>::infinity();
    target.left_pitch_degrees = std::numeric_limits<float>::quiet_NaN();
    controller.update(target, 0.1F);
    assert(std::isfinite(controller.state().left_yaw_degrees));
    assert(std::isfinite(controller.state().left_pitch_degrees));
    assert(controller.state().left_yaw_degrees <= 25.0F);
    assert(controller.state().left_pitch_degrees >= -15.0F);

    // Screen-space gaze maps the selected UI point to bounded eye rotations.
    EyeTarget screen_target;
    screen_target.use_screen_target = true;
    screen_target.micro_saccades_enabled = false;
    screen_target.screen_x = 0.5F;
    screen_target.screen_y = -0.7F;
    screen_target.convergence = 1.0F;
    for (int i = 0; i < 100; ++i) controller.update(screen_target, 1.0F / 60.0F);
    const auto& screen = controller.state();
    assert(screen.left_yaw_degrees > screen.right_yaw_degrees);
    assert(screen.left_yaw_degrees > 24.0F && screen.left_yaw_degrees <= 25.0F);
    assert(screen.right_yaw_degrees > 24.0F && screen.right_yaw_degrees < 25.0F);
    assert(screen.left_pitch_degrees > 14.0F && screen.left_pitch_degrees <= 15.0F);

    screen_target.screen_x = std::numeric_limits<float>::quiet_NaN();
    screen_target.screen_y = std::numeric_limits<float>::infinity();
    screen_target.convergence = std::numeric_limits<float>::quiet_NaN();
    for (int i = 0; i < 100; ++i) controller.update(screen_target, 1.0F / 60.0F);
    assert(std::abs(controller.state().left_yaw_degrees) < 0.001F);
    assert(std::abs(controller.state().right_yaw_degrees) < 0.001F);
    assert(std::abs(controller.state().left_pitch_degrees) < 0.001F);
    // Idle micro-saccades must be visible but remain inside strict angular bounds.
    EyeGazeController idle_controller;
    EyeTarget idle_target;
    idle_target.micro_saccades_enabled = true;
    float min_yaw = 0.0F, max_yaw = 0.0F, min_pitch = 0.0F, max_pitch = 0.0F;
    for (int i = 0; i < 2400; ++i) {
        idle_controller.update(idle_target, 1.0F / 60.0F);
        const auto& state = idle_controller.state();
        assert(std::isfinite(state.left_yaw_degrees));
        assert(std::isfinite(state.left_pitch_degrees));
        assert(std::abs(state.left_yaw_degrees) <= 25.0F);
        assert(std::abs(state.left_pitch_degrees) <= 15.0F);
        min_yaw = std::min(min_yaw, state.left_yaw_degrees);
        max_yaw = std::max(max_yaw, state.left_yaw_degrees);
        min_pitch = std::min(min_pitch, state.left_pitch_degrees);
        max_pitch = std::max(max_pitch, state.left_pitch_degrees);
    }
    assert(max_yaw - min_yaw > 0.01F || max_pitch - min_pitch > 0.01F);

    idle_target.micro_saccades_enabled = false;
    for (int i = 0; i < 120; ++i) idle_controller.update(idle_target, 1.0F / 60.0F);
    assert(std::abs(idle_controller.state().left_yaw_degrees) < 0.001F);
    assert(std::abs(idle_controller.state().left_pitch_degrees) < 0.001F);

    // Spontaneous blinks are deterministic, bilateral, bounded and naturally timed.
    EyeGazeController blink_a;
    EyeGazeController blink_b;
    EyeTarget blink_target;
    blink_target.micro_saccades_enabled = false;
    float first_blink_frame = -1.0F;
    float peak_blink = 0.0F;
    for (int frame = 0; frame < 1800; ++frame) {
        blink_a.update(blink_target, 1.0F / 60.0F);
        blink_b.update(blink_target, 1.0F / 60.0F);
        const auto& a = blink_a.state();
        const auto& b = blink_b.state();
        assert(std::abs(a.blink_left - b.blink_left) < 0.000001F);
        assert(std::abs(a.blink_right - b.blink_right) < 0.000001F);
        assert(std::isfinite(a.blink_left) && a.blink_left >= 0.0F && a.blink_left <= 1.0F);
        assert(std::isfinite(a.blink_right) && a.blink_right >= 0.0F && a.blink_right <= 1.0F);
        peak_blink = std::max(peak_blink, a.blink_left);
        if (first_blink_frame < 0.0F && a.blink_left > 0.90F) {
            first_blink_frame = static_cast<float>(frame);
        }
    }
    assert(first_blink_frame >= 120.0F && first_blink_frame <= 360.0F);
    assert(peak_blink > 0.90F);

    // Suppression aborts an in-progress automatic blink; manual blink input remains available.
    EyeGazeController suppressed_controller;
    EyeTarget suppressed_target;
    suppressed_target.micro_saccades_enabled = false;
    bool observed_automatic_blink = false;
    for (int i = 0; i < 600; ++i) {
        suppressed_controller.update(suppressed_target, 1.0F / 60.0F);
        if (suppressed_controller.state().blink_left > 0.20F) {
            observed_automatic_blink = true;
            break;
        }
    }
    assert(observed_automatic_blink);
    suppressed_target.suppress_automatic_blink = true;
    suppressed_target.blink_left = 0.0F;
    suppressed_target.blink_right = 0.0F;
    for (int i = 0; i < 30; ++i) suppressed_controller.update(suppressed_target, 1.0F / 60.0F);
    assert(suppressed_controller.state().blink_left < 0.01F);
    assert(suppressed_controller.state().blink_right < 0.01F);
    suppressed_target.blink_left = 0.6F;
    suppressed_target.blink_right = 0.4F;
    for (int i = 0; i < 30; ++i) suppressed_controller.update(suppressed_target, 1.0F / 60.0F);
    assert(suppressed_controller.state().blink_left > 0.59F);
    assert(suppressed_controller.state().blink_right > 0.39F);

    // Disabling automatic blinking never disables externally requested blink values.
    suppressed_target.automatic_blink_enabled = false;
    suppressed_target.suppress_automatic_blink = false;
    for (int i = 0; i < 30; ++i) suppressed_controller.update(suppressed_target, 1.0F / 60.0F);
    assert(suppressed_controller.state().blink_left > 0.59F);
    assert(suppressed_controller.state().blink_right > 0.39F);

    // Ordinary speech preserves spontaneous blinking.
    EyeGazeController speaking_controller;
    EyeTarget speaking_target;
    speaking_target.micro_saccades_enabled = false;
    speaking_target.speech_active = true;
    speaking_target.speech_emphasis = 0.35F;
    bool blink_during_speech = false;
    for (int i = 0; i < 1800; ++i) {
        speaking_controller.update(speaking_target, 1.0F / 60.0F);
        if (speaking_controller.state().blink_left > 0.90F) blink_during_speech = true;
    }
    assert(blink_during_speech);

    // A sustained emphasis window defers blinking, then the scheduler resumes.
    EyeGazeController accent_controller;
    EyeTarget accent_target;
    accent_target.micro_saccades_enabled = false;
    accent_target.speech_active = true;
    accent_target.speech_emphasis = 1.0F;
    for (int i = 0; i < 360; ++i) accent_controller.update(accent_target, 1.0F / 60.0F);
    assert(accent_controller.state().blink_left < 0.01F);
    accent_target.speech_emphasis = 0.0F;
    bool blink_after_accent = false;
    for (int i = 0; i < 360; ++i) {
        accent_controller.update(accent_target, 1.0F / 60.0F);
        if (accent_controller.state().blink_left > 0.90F) blink_after_accent = true;
    }
    assert(blink_after_accent);

    // Disabling automatic blinking for different durations must not consume
    // additional random values or alter the schedule after it is re-enabled.
    EyeGazeController short_disabled_controller;
    EyeGazeController long_disabled_controller;
    EyeTarget disabled_target;
    disabled_target.micro_saccades_enabled = false;
    disabled_target.automatic_blink_enabled = false;
    short_disabled_controller.update(disabled_target, 1.0F / 60.0F);
    for (int i = 0; i < 600; ++i) {
        long_disabled_controller.update(disabled_target, 1.0F / 60.0F);
    }
    disabled_target.automatic_blink_enabled = true;
    for (int i = 0; i < 600; ++i) {
        short_disabled_controller.update(disabled_target, 1.0F / 60.0F);
        long_disabled_controller.update(disabled_target, 1.0F / 60.0F);
        assert(std::abs(short_disabled_controller.state().blink_left -
                        long_disabled_controller.state().blink_left) < 0.000001F);
        assert(std::abs(short_disabled_controller.state().blink_right -
                        long_disabled_controller.state().blink_right) < 0.000001F);
    }
    return 0;
}
