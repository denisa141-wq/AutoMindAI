#include "voice/voice_activity_detector.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <stdexcept>

using automindai::voice::VoiceActivityConfig;
using automindai::voice::VoiceActivityDetector;
using automindai::voice::VoiceActivityEvent;

namespace {
constexpr std::array<std::int16_t, 160> quietFrame{};
constexpr std::array<std::int16_t, 160> speechFrame = [] {
    std::array<std::int16_t, 160> samples{};
    for (std::size_t i = 0; i < samples.size(); ++i)
        samples[i] = (i % 2 == 0) ? 7000 : -7000;
    return samples;
}();
}

int main() {
    VoiceActivityConfig config;
    config.startConfirmationFrames = 2;
    config.endSilenceFrames = 3;
    config.minimumSpeechFrames = 2;
    config.noiseAdaptation = 0.0F;

    VoiceActivityDetector detector(config);
    assert(detector.processFrame(quietFrame) == VoiceActivityEvent::None);
    assert(detector.processFrame(speechFrame) == VoiceActivityEvent::None);
    assert(detector.processFrame(speechFrame) == VoiceActivityEvent::SpeechStarted);
    assert(detector.snapshot().speechActive);
    assert(detector.processFrame(quietFrame) == VoiceActivityEvent::None);
    assert(detector.processFrame(quietFrame) == VoiceActivityEvent::None);
    assert(detector.processFrame(quietFrame) == VoiceActivityEvent::SpeechEnded);
    assert(!detector.snapshot().speechActive);

    detector.reset();
    assert(detector.processFrame(speechFrame) == VoiceActivityEvent::None);
    assert(detector.processFrame(quietFrame) == VoiceActivityEvent::None);
    assert(detector.snapshot().consecutiveSpeechFrames == 0);

    const std::array<std::int16_t, 0> empty{};
    assert(detector.processFrame(empty) == VoiceActivityEvent::None);

    bool rejected = false;
    try {
        VoiceActivityConfig invalid;
        invalid.endThresholdRms = 0.5F;
        invalid.startThresholdRms = 0.1F;
        VoiceActivityDetector bad(invalid);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);
}
