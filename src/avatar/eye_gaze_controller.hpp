#pragma once

namespace automind::avatar {

struct EyeTarget {
    float left_yaw_degrees{0.0F};
    float left_pitch_degrees{0.0F};
    float right_yaw_degrees{0.0F};
    float right_pitch_degrees{0.0F};
    float blink_left{0.0F};
    float blink_right{0.0F};
    float ambient_luminance{0.5F};
    bool has_ambient_luminance{false};

    // Optional normalized viewport target. Coordinates are in [-1,1], with
    // positive X to the right and positive Y downward.
    float screen_x{0.0F};
    float screen_y{0.0F};
    float convergence{0.0F}; // 0 = distant/parallel, 1 = near/max convergence.
    bool use_screen_target{false};
};

struct EyeState {
    float left_yaw_degrees{0.0F};
    float left_pitch_degrees{0.0F};
    float right_yaw_degrees{0.0F};
    float right_pitch_degrees{0.0F};
    float blink_left{0.0F};
    float blink_right{0.0F};
    float pupil_diameter{0.55F};
};

class EyeGazeController final {
public:
    // Applies bounded angular or normalized-screen targets with smoothing.
    void update(const EyeTarget& target, float delta_seconds) noexcept;
    [[nodiscard]] const EyeState& state() const noexcept;

private:
    EyeState state_{};
};

} // namespace automind::avatar
