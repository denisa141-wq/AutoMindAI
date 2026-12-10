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

    // Adds subtle, bounded idle eye movements when enabled. Disable while
    // a cinematic/animation system owns the eyes.
    bool micro_saccades_enabled{true};

    // Automatic spontaneous blinking. Suppress during speech emphasis,
    // emotion-driven facial animation or externally owned/cinematic shots.
    bool automatic_blink_enabled{true};
    bool suppress_automatic_blink{false};
    // Speech activity alone never disables blinking; only brief high-emphasis
    // windows defer the automatic blink scheduler.
    bool speech_active{false};
    float speech_emphasis{0.0F};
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
    void update_micro_saccades(bool enabled, float delta_seconds) noexcept;
    void update_automatic_blink(bool enabled, bool suppressed, float delta_seconds) noexcept;

    EyeState state_{};
    float idle_elapsed_seconds_{0.0F};
    float next_micro_saccade_seconds_{2.4F};
    float micro_saccade_age_seconds_{1.0F};
    float micro_saccade_duration_seconds_{0.08F};
    float micro_saccade_yaw_degrees_{0.0F};
    float micro_saccade_pitch_degrees_{0.0F};
    unsigned int random_state_{0xA17E5EEDU};

    float blink_elapsed_seconds_{0.0F};
    float next_blink_seconds_{3.2F};
    float blink_age_seconds_{0.0F};
    float blink_close_seconds_{0.09F};
    float blink_hold_seconds_{0.03F};
    float blink_open_seconds_{0.13F};
    float automatic_blink_weight_{0.0F};
    bool automatic_blink_active_{false};
    bool automatic_blink_disabled_{false};
};

} // namespace automind::avatar
