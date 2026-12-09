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

    return 0;
}
