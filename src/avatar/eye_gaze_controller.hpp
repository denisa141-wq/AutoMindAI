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
    // Applies bounded targets with frame-rate-independent smoothing.
    void update(const EyeTarget& target, float delta_seconds) noexcept;
    [[nodiscard]] const EyeState& state() const noexcept;

private:
    EyeState state_{};
};

} // namespace automind::avatar
