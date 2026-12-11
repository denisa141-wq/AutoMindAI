#include "voice/voice_activity_detector.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace automindai::voice {
namespace {
constexpr float kPcm16Scale = 1.0F / 32768.0F;
}

VoiceActivityDetector::VoiceActivityDetector(VoiceActivityConfig config)
    : config_(config) {
    if (!std::isfinite(config_.startThresholdRms) ||
        !std::isfinite(config_.endThresholdRms) ||
        !std::isfinite(config_.noiseAdaptation) ||
        !std::isfinite(config_.noiseMultiplier) ||
        !std::isfinite(config_.minimumNoiseThreshold) ||
        config_.startThresholdRms <= 0.0F ||
        config_.endThresholdRms <= 0.0F ||
        config_.endThresholdRms > config_.startThresholdRms ||
        config_.noiseAdaptation < 0.0F || config_.noiseAdaptation > 1.0F ||
        config_.noiseMultiplier < 1.0F || config_.minimumNoiseThreshold <= 0.0F ||
        config_.startConfirmationFrames == 0 ||
        config_.endSilenceFrames == 0 ||
        config_.minimumSpeechFrames == 0) {
        throw std::invalid_argument("Invalid voice activity detector configuration");
    }
}

float VoiceActivityDetector::effectiveStartThreshold() const noexcept {
    return std::max(config_.startThresholdRms,
                    std::max(state_.estimatedNoiseRms, config_.minimumNoiseThreshold) * config_.noiseMultiplier);
}

float VoiceActivityDetector::effectiveEndThreshold() const noexcept {
    const float adaptive = std::max(state_.estimatedNoiseRms, config_.minimumNoiseThreshold) * config_.noiseMultiplier;
    return std::max(config_.endThresholdRms, adaptive);
}

VoiceActivityEvent VoiceActivityDetector::processFrame(
    std::span<const std::int16_t> samples) {
    if (samples.empty()) return VoiceActivityEvent::None;

    double sumSquares = 0.0;
    for (const std::int16_t sample : samples) {
        const double normalized = static_cast<double>(sample) * kPcm16Scale;
        sumSquares += normalized * normalized;
    }
    const float rms = static_cast<float>(std::sqrt(sumSquares /
                                                   static_cast<double>(samples.size())));
    state_.lastRms = rms;

    if (!state_.speechActive) {
        const float alpha = config_.noiseAdaptation;
        state_.estimatedNoiseRms += alpha * (rms - state_.estimatedNoiseRms);
        if (rms >= effectiveStartThreshold()) {
            ++state_.consecutiveSpeechFrames;
            if (state_.consecutiveSpeechFrames >= config_.startConfirmationFrames) {
                state_.speechActive = true;
                speechFrames_ = state_.consecutiveSpeechFrames;
                state_.consecutiveSilenceFrames = 0;
                return VoiceActivityEvent::SpeechStarted;
            }
        } else {
            state_.consecutiveSpeechFrames = 0;
        }
        return VoiceActivityEvent::None;
    }

    ++speechFrames_;
    if (rms < effectiveEndThreshold()) {
        ++state_.consecutiveSilenceFrames;
        if (state_.consecutiveSilenceFrames >= config_.endSilenceFrames) {
            state_.speechActive = false;
            state_.consecutiveSpeechFrames = 0;
            const bool validSpeech = speechFrames_ >= config_.minimumSpeechFrames;
            speechFrames_ = 0;
            state_.consecutiveSilenceFrames = 0;
            return validSpeech ? VoiceActivityEvent::SpeechEnded
                               : VoiceActivityEvent::None;
        }
    } else {
        state_.consecutiveSilenceFrames = 0;
    }
    return VoiceActivityEvent::None;
}

void VoiceActivityDetector::reset() noexcept {
    state_ = {};
    speechFrames_ = 0;
}

} // namespace automindai::voice
