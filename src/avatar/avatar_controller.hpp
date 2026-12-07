#pragma once

#include <string>

namespace automind::avatar {

enum class RenderMode {
    Disabled,
    StaticImage,
    ThreeD
};

enum class Activity {
    Idle,
    Listening,
    Thinking,
    Speaking,
    Alert
};

enum class Emotion {
    Neutral,
    Smile,
    Frown,
    Sad,
    Happy,
    Crying
};

struct Snapshot {
    bool enabled{true};
    bool voice_enabled{true};
    RenderMode render_mode{RenderMode::ThreeD};
    Activity activity{Activity::Idle};
    Emotion emotion{Emotion::Neutral};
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

    [[nodiscard]] bool should_render_3d() const noexcept;
    [[nodiscard]] float lip_sync_level() const noexcept;

private:
    Snapshot state_{};
};

} // namespace automind::avatar
