#pragma once

#include <string_view>

namespace automind::ai {

enum class ConversationalEmotion {
    Neutral, Joy, Sadness, Surprise, Empathy, Interest, Fatigue, Motivation, Curiosity
};

struct ConversationalMood {
    float joy{0.0F};
    float sadness{0.0F};
    float surprise{0.0F};
    float empathy{0.0F};
    float interest{0.0F};
    float fatigue{0.0F};
    float motivation{0.0F};
    float curiosity{0.0F};
    [[nodiscard]] ConversationalEmotion dominant(float threshold = 0.18F) const noexcept;
};

class ConversationMoodAnalyzer final {
public:
    explicit ConversationMoodAnalyzer(float smoothing = 0.35F) noexcept;
    [[nodiscard]] const ConversationalMood& update(std::string_view user_text) noexcept;
    void reset() noexcept;
    [[nodiscard]] const ConversationalMood& state() const noexcept { return current_; }

private:
    float smoothing_;
    ConversationalMood current_{};
};

} // namespace automind::ai
