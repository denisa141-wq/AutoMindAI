#include "ai/conversation_mood_analyzer.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <string>

namespace automind::ai {
namespace {
struct Rule { std::string_view token; float ConversationalMood::*weight; };
constexpr std::array<Rule, 55> kRules{{
    {"рад", &ConversationalMood::joy}, {"счаст", &ConversationalMood::joy},
    {"отлично", &ConversationalMood::joy}, {"прекрасно", &ConversationalMood::joy},
    {"спасибо", &ConversationalMood::joy}, {"супер", &ConversationalMood::joy},
    {"здорово", &ConversationalMood::joy}, {"happy", &ConversationalMood::joy},
    {"great", &ConversationalMood::joy}, {"thanks", &ConversationalMood::joy},
    {"груст", &ConversationalMood::sadness}, {"печаль", &ConversationalMood::sadness},
    {"плохо", &ConversationalMood::sadness}, {"одинок", &ConversationalMood::sadness},
    {"расстро", &ConversationalMood::sadness}, {"sad", &ConversationalMood::sadness},
    {"lonely", &ConversationalMood::sadness}, {"upset", &ConversationalMood::sadness},
    {"удив", &ConversationalMood::surprise}, {"неожидан", &ConversationalMood::surprise},
    {"ого", &ConversationalMood::surprise}, {"wow", &ConversationalMood::surprise},
    {"surpris", &ConversationalMood::surprise},
    {"понимаю", &ConversationalMood::empathy}, {"сочувств", &ConversationalMood::empathy},
    {"поддерж", &ConversationalMood::empathy}, {"пережива", &ConversationalMood::empathy},
    {"support", &ConversationalMood::empathy}, {"understand", &ConversationalMood::empathy},
    {"интересно", &ConversationalMood::interest}, {"расскажи", &ConversationalMood::interest},
    {"подробнее", &ConversationalMood::interest}, {"объясни", &ConversationalMood::interest},
    {"интересует", &ConversationalMood::interest}, {"interesting", &ConversationalMood::interest},
    {"explain", &ConversationalMood::interest},
    {"устал", &ConversationalMood::fatigue}, {"выгор", &ConversationalMood::fatigue},
    {"нет сил", &ConversationalMood::fatigue}, {"измотан", &ConversationalMood::fatigue},
    {"tired", &ConversationalMood::fatigue}, {"exhausted", &ConversationalMood::fatigue},
    {"давай сделаем", &ConversationalMood::motivation}, {"вперёд", &ConversationalMood::motivation},
    {"вперед", &ConversationalMood::motivation}, {"получится", &ConversationalMood::motivation},
    {"добьюсь", &ConversationalMood::motivation}, {"motivated", &ConversationalMood::motivation},
    {"почему", &ConversationalMood::curiosity}, {"что если", &ConversationalMood::curiosity},
    {"любопыт", &ConversationalMood::curiosity}, {"why", &ConversationalMood::curiosity},
    {"what if", &ConversationalMood::curiosity}, {"curious", &ConversationalMood::curiosity}
}};

std::string normalize_ascii(std::string_view input) {
    std::string result(input);
    std::transform(result.begin(), result.end(), result.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return result;
}
float clamp01(float value) noexcept { return std::clamp(value, 0.0F, 1.0F); }
} // namespace

ConversationalEmotion ConversationalMood::dominant(float threshold) const noexcept {
    const std::array<std::pair<float, ConversationalEmotion>, 8> values{{
        {joy, ConversationalEmotion::Joy}, {sadness, ConversationalEmotion::Sadness},
        {surprise, ConversationalEmotion::Surprise}, {empathy, ConversationalEmotion::Empathy},
        {interest, ConversationalEmotion::Interest}, {fatigue, ConversationalEmotion::Fatigue},
        {motivation, ConversationalEmotion::Motivation}, {curiosity, ConversationalEmotion::Curiosity}
    }};
    const auto winner = std::max_element(values.begin(), values.end(),
        [](const auto& a, const auto& b) { return a.first < b.first; });
    return winner == values.end() || winner->first < clamp01(threshold)
        ? ConversationalEmotion::Neutral : winner->second;
}

ConversationMoodAnalyzer::ConversationMoodAnalyzer(float smoothing) noexcept
    : smoothing_(std::isfinite(smoothing) ? std::clamp(smoothing, 0.05F, 1.0F) : 0.35F) {}

const ConversationalMood& ConversationMoodAnalyzer::update(std::string_view user_text) noexcept {
    if (user_text.empty()) return current_;
    const auto text = normalize_ascii(user_text);
    ConversationalMood raw{};
    std::array<bool, 8> matched{};
    for (const auto& rule : kRules) {
        if (text.find(rule.token) != std::string::npos) {
            const auto index = static_cast<std::size_t>(rule.weight - &raw.joy);
            if (index < matched.size()) matched[index] = true;
        }
    }
    const std::array<float ConversationalMood::*, 8> fields{{
        &ConversationalMood::joy, &ConversationalMood::sadness,
        &ConversationalMood::surprise, &ConversationalMood::empathy,
        &ConversationalMood::interest, &ConversationalMood::fatigue,
        &ConversationalMood::motivation, &ConversationalMood::curiosity
    }};
    for (std::size_t i = 0; i < fields.size(); ++i) {
        raw.*fields[i] = matched[i] ? 0.28F : 0.0F;
        current_.*fields[i] = clamp01(current_.*fields[i] * (1.0F - smoothing_) +
                                      raw.*fields[i] * smoothing_);
    }
    return current_;
}

void ConversationMoodAnalyzer::reset() noexcept { current_ = {}; }

} // namespace automind::ai
