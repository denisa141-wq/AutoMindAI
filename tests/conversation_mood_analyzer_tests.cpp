#include "ai/conversation_mood_analyzer.hpp"

#include <cassert>
#include <cmath>

using namespace automind::ai;

int main() {
    ConversationMoodAnalyzer analyzer(1.0F);
    const auto& positive = analyzer.update("я рад, спасибо, это отлично");
    assert(positive.joy > 0.2F);
    assert(positive.dominant() == ConversationalEmotion::Joy);

    analyzer.reset();
    const auto& uppercaseRussian = analyzer.update("РАД, СПАСИБО, ОТЛИЧНО");
    assert(uppercaseRussian.joy > 0.2F);
    assert(uppercaseRussian.dominant() == ConversationalEmotion::Joy);

    analyzer.reset();
    const auto& mixedCaseRussian = analyzer.update("Я РАд и СЧАСТЛИВ");
    assert(mixedCaseRussian.joy > 0.2F);

    analyzer.reset();
    const auto& yoCase = analyzer.update("ВПЕРЁД");
    assert(yoCase.motivation > 0.2F);
    assert(yoCase.dominant() == ConversationalEmotion::Motivation);

    analyzer.reset();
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

    // One clear cue in a single message must cross the default confidence threshold.
    ConversationMoodAnalyzer singleCue;
    const auto& curiosityCue = singleCue.update("почему?");
    assert(curiosityCue.curiosity >= 0.18F);
    assert(curiosityCue.dominant() == ConversationalEmotion::Curiosity);

    ConversationMoodAnalyzer singleSadCue;
    const auto& sadnessCue = singleSadCue.update("грустно");
    assert(sadnessCue.sadness >= 0.18F);
    assert(sadnessCue.dominant() == ConversationalEmotion::Sadness);
    return 0;
}
