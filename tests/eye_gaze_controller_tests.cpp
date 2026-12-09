#include "avatar/eye_gaze_controller.hpp"

#include <cassert>
#include <cmath>
#include <limits>

using automind::avatar::EyeGazeController;
using automind::avatar::EyeTarget;

int main() {
    EyeGazeController controller;
    EyeTarget target;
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
    return 0;
}
