#include "voice/voice_activity_detector.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <stdexcept>

using automindai::voice::VoiceActivityConfig;
using automindai::voice::VoiceActivityDetector;
using automindai::voice::VoiceActivityEvent;

namespace {
template <std::size_t N>
std::array<std::int16_t, N> constantFrame(std::int16_t value) {
    std::array<std::int16_t, N> frame{};
    frame.fill(value);
    return frame;
}
}

int main() {
    VoiceActivityConfig config;
    config.startConfirmationFrames = 2;
    config.endSilenceFrames = 3;
    config.minimumSpeechFrames = 2;
    config.noiseAdaptation = 0.0F;

    VoiceActivityDetector detector(config);
    const auto quiet = constantFrame<160>(0);
    const auto speech = constantFrame<160>(7000);
    assert(detector.processFrame(quiet) == VoiceActivityEvent::None);
    assert(detector.processFrame(speech) == VoiceActivityEvent::None);
    assert(detector.processFrame(speech) == VoiceActivityEvent::SpeechStarted);
    assert(detector.snapshot().speechActive);
    for (int i = 0; i < 2; ++i)
        assert(detector.processFrame(quiet) == VoiceActivityEvent::None);
    assert(detector.processFrame(quiet) == VoiceActivityEvent::SpeechEnded);

    // Noise adaptation must not classify a stable, sub-gate background as speech.
    VoiceActivityConfig noisy;
    noisy.noiseAdaptation = 1.0F;
    noisy.noiseMultiplier = 3.0F;
    noisy.startConfirmationFrames = 1;
    noisy.endSilenceFrames = 2;
    noisy.minimumSpeechFrames = 1;
    VoiceActivityDetector noisyDetector(noisy);
    const auto background = constantFrame<160>(500);
    for (int i = 0; i < 5; ++i)
        assert(noisyDetector.processFrame(background) == VoiceActivityEvent::None);
    assert(!noisyDetector.snapshot().speechActive);

    // Signal between end and start thresholds must hold an active speech segment.
    const auto loudSpeech = constantFrame<160>(7000);
    assert(noisyDetector.processFrame(loudSpeech) == VoiceActivityEvent::SpeechStarted);
    const auto midLevel = constantFrame<160>(1300);
    assert(noisyDetector.processFrame(midLevel) == VoiceActivityEvent::None);
    assert(noisyDetector.snapshot().speechActive);
    const auto silence = constantFrame<160>(0);
    assert(noisyDetector.processFrame(silence) == VoiceActivityEvent::None);
    assert(noisyDetector.processFrame(silence) == VoiceActivityEvent::SpeechEnded);

    detector.reset();
    assert(!detector.snapshot().speechActive);
    const std::array<std::int16_t, 0> empty{};
    assert(detector.processFrame(empty) == VoiceActivityEvent::None);

    bool rejected = false;
    try {
        VoiceActivityConfig invalid;
        invalid.endThresholdRatio = 1.0F;
        VoiceActivityDetector bad(invalid);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);
}
