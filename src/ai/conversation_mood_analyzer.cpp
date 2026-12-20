#include "ai/conversation_mood_analyzer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

namespace automind::ai {
namespace {
struct Rule { std::string_view token; std::size_t index; };
constexpr std::array<Rule, 54> kRules{{
    {"рад", 0},
    {"счаст", 0},
    {"отлично", 0},
    {"прекрасно", 0},
    {"спасибо", 0},
    {"супер", 0},
    {"здорово", 0},
    {"happy", 0},
    {"great", 0},
    {"thanks", 0},
    {"груст", 1},
    {"печаль", 1},
    {"плохо", 1},
    {"одинок", 1},
    {"расстро", 1},
    {"sad", 1},
    {"lonely", 1},
    {"upset", 1},
    {"удив", 2},
    {"неожидан", 2},
    {"ого", 2},
    {"wow", 2},
    {"surpris", 2},
    {"понимаю", 3},
    {"сочувств", 3},
    {"поддерж", 3},
    {"пережива", 3},
    {"support", 3},
    {"understand", 3},
    {"интересно", 4},
    {"расскажи", 4},
    {"подробнее", 4},
    {"объясни", 4},
    {"интересует", 4},
    {"interesting", 4},
    {"explain", 4},
    {"устал", 5},
    {"выгор", 5},
    {"нет сил", 5},
    {"измотан", 5},
    {"tired", 5},
    {"exhausted", 5},
    {"давай сделаем", 6},
    {"вперёд", 6},
    {"вперед", 6},
    {"получится", 6},
    {"добьюсь", 6},
    {"motivated", 6},
    {"почему", 7},
    {"что если", 7},
    {"любопыт", 7},
    {"why", 7},
    {"what if", 7},
    {"curious", 7}
}};

// Lowercase ASCII and Russian Cyrillic UTF-8 without a locale-dependent
// byte-wise tolower() call. UTF-8 bytes outside these explicitly supported
// ranges are preserved unchanged.
std::string normalize_utf8_case(std::string_view input) {
    std::string result;
    result.reserve(input.size());
    for (std::size_t i = 0; i < input.size();) {
        const auto first = static_cast<unsigned char>(input[i]);
        if (first < 0x80U) {
            result.push_back(static_cast<char>(
                first >= 'A' && first <= 'Z' ? first + ('a' - 'A') : first));
            ++i;
            continue;
        }

        if (i + 1 < input.size()) {
            const auto second = static_cast<unsigned char>(input[i + 1]);
            // U+0410..U+041F (А..П) -> U+0430..U+043F (а..п).
            // Both code points remain in the D0 UTF-8 block.
            if (first == 0xD0U && second >= 0x90U && second <= 0x9FU) {
                result.push_back(static_cast<char>(0xD0U));
                result.push_back(static_cast<char>(second + 0x20U));
                i += 2;
                continue;
            }
            // U+0420..U+042F (Р..Я) -> U+0440..U+044F (р..я).
            // These code points cross from D0 to D1.
            if (first == 0xD0U && second >= 0xA0U && second <= 0xAFU) {
                result.push_back(static_cast<char>(0xD1U));
                result.push_back(static_cast<char>(second - 0x20U));
                i += 2;
                continue;
            }
            // U+0401 (Ё) -> U+0451 (ё).
            if (first == 0xD0U && second == 0x81U) {
                result.push_back(static_cast<char>(0xD1U));
                result.push_back(static_cast<char>(0x91U));
                i += 2;
                continue;
            }
        }

        result.push_back(static_cast<char>(first));
        ++i;
    }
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

const ConversationalMood& ConversationMoodAnalyzer::update(std::string_view user_text) {
    if (user_text.empty()) return current_;
    const auto text = normalize_utf8_case(user_text);
    ConversationalMood raw{};
    std::array<std::size_t, 8> match_counts{};
    for (const auto& rule : kRules) {
        if (rule.index < match_counts.size() &&
            text.find(rule.token) != std::string::npos) {
            ++match_counts[rule.index];
        }
    }
    const auto exclamation_count = static_cast<std::size_t>(
        std::count(text.begin(), text.end(), '!'));
    const float emphasis = exclamation_count >= 2 ? 0.10F : 0.0F;
    const std::array<float ConversationalMood::*, 8> fields{{
        &ConversationalMood::joy, &ConversationalMood::sadness,
        &ConversationalMood::surprise, &ConversationalMood::empathy,
        &ConversationalMood::interest, &ConversationalMood::fatigue,
        &ConversationalMood::motivation, &ConversationalMood::curiosity
    }};
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const auto hits = match_counts[i];
        const float evidence = hits == 0 ? 0.0F :
            std::min(1.0F, 0.55F + static_cast<float>(hits - 1) * 0.12F + emphasis);
        raw.*fields[i] = evidence;
        current_.*fields[i] = clamp01(current_.*fields[i] * (1.0F - smoothing_) +
                                      raw.*fields[i] * smoothing_);
    }
    return current_;
}

void ConversationMoodAnalyzer::reset() noexcept { current_ = {}; }

} // namespace automind::ai
