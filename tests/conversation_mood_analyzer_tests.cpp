#include "ai/conversation_mood_analyzer.hpp"

#include <cassert>
#include <cmath>

using namespace automind::ai;

int main() {
    ConversationMoodAnalyzer analyzer(1.0F);
    const auto& positive = analyzer.update("я рад, спасибо, это отлично");
    assert(positive.joy > 0.2F);
    assert(positive.dominant() == ConversationalEmotion::Joy);\n\n    analyzer.reset();\n    const auto& uppercaseRussian = analyzer.update("РАД, СПАСИБО, ОТЛИЧНО");\n    assert(uppercaseRussian.joy > 0.2F);\n    assert(uppercaseRussian.dominant() == ConversationalEmotion::Joy);\n\n    analyzer.reset();\n    const auto& mixedCaseRussian = analyzer.update("Я РАд и СЧАСТЛИВ");\n    assert(mixedCaseRussian.joy > 0.2F);\n\n    analyzer.reset();\n    const auto& yoCase = analyzer.update("ВПЕРЁД");\n    assert(yoCase.motivation > 0.2F);\n    assert(yoCase.dominant() == ConversationalEmotion::Motivation);

    const auto& tired = analyzer.update("я устал, нет сил");
    assert(tired.fatigue > 0.2F);
    assert(tired.joy == 0.0F);

    const auto& neutral = analyzer.update("проверим параметры двигателя");
    assert(neutral.dominant() == ConversationalEmotion::Neutral);
    analyzer.reset();
    assert(analyzer.state().joy == 0.0F);

    ConversationMoodAnalyzer smoothed(0.25F);
    const auto& first = smoothed.update("great");
    const float initial = first.joy;
    const auto& second = smoothed.update("neutral text");
    assert(second.joy > 0.0F && second.joy < initial);

    ConversationMoodAnalyzer invalid(std::nanf(""));
    assert(invalid.update("wow").surprise > 0.0F);
    return 0;
}
