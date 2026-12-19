#pragma once

#include <string>

namespace automind::avatar {

enum class RenderMode { Disabled, StaticImage, ThreeD };
enum class Activity { Idle, Listening, Thinking, Speaking, Alert };
enum class Emotion {
    Neutral, Smile, Frown, Sad, Happy, Crying,
    Surprise, Empathy, Interest, Fatigue, Motivation, Curiosity
};

struct EmotionWeights {
    float joy{0.0F};
    float sadness{0.0F};
    float surprise{0.0F};
    float empathy{0.0F};
    float interest{0.0F};
    float fatigue{0.0F};
    float motivation{0.0F};
    float curiosity{0.0F};
};

struct FacialMorphWeights {
    float eye_blink_left{0.0F};
    float eye_blink_right{0.0F};
    float brow_down_left{0.0F};
    float brow_down_right{0.0F};
    float brow_inner_up_left{0.0F};
    float brow_inner_up_right{0.0F};
    float mouth_smile_left{0.0F};
    float mouth_smile_right{0.0F};
    float mouth_frown_left{0.0F};
    float mouth_frown_right{0.0F};
    float jaw_open{0.0F};
    float mouth_pucker{0.0F};
    float cheek_puff_left{0.0F};
    float cheek_puff_right{0.0F};
    float tongue_out{0.0F};
    float tongue_up{0.0F};
    float tongue_down{0.0F};
    float tongue_curl{0.0F};
};

struct Snapshot {
    bool enabled{true};
    bool voice_enabled{true};
    RenderMode render_mode{RenderMode::ThreeD};
    Activity activity{Activity::Idle};
    Emotion emotion{Emotion::Neutral};
    EmotionWeights expression{};
    FacialMorphWeights face{};
    std::string asset_uri;
    float speech_level{0.0F};
    float wind_strength{0.0F};
};

class AvatarController final {
public:
    AvatarController() = default;
    [[nodiscard]] const Snapshot& state() const noexcept;
    void set_enabled(bool enabled) noexcept;
    void set_voice_enabled(bool enabled) noexcept;
    void set_render_mode(RenderMode mode) noexcept;
    void set_activity(Activity activity) noexcept;
    void set_emotion(Emotion emotion) noexcept;
    [[nodiscard]] bool set_wind_strength(float strength) noexcept;
    [[nodiscard]] bool set_asset_uri(std::string uri);
    [[nodiscard]] bool set_speech_level(float level) noexcept;
    [[nodiscard]] bool set_tongue_pose(float out, float up, float down, float curl) noexcept;
    [[nodiscard]] bool set_cheek_puff(float left, float right) noexcept;
    [[nodiscard]] bool should_render_3d() const noexcept;
    [[nodiscard]] float lip_sync_level() const noexcept;

private:
    void update_facial_pose() noexcept;
    Snapshot state_{};
};

} // namespace automind::avatar
