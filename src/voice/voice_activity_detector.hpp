#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace automindai::voice {

enum class VoiceActivityEvent {
    None,
    SpeechStarted,
    SpeechEnded
};

struct VoiceActivityConfig {
    float startThresholdRms{0.018F};
    float endThresholdRms{0.010F};
    float noiseAdaptation{0.02F};
    float noiseMultiplier{3.0F};
    float minimumNoiseThreshold{0.003F};
    // Adaptive end threshold remains below the adaptive start threshold.
    float endThresholdRatio{0.80F};
    std::size_t startConfirmationFrames{3};
    std::size_t endSilenceFrames{18};
    std::size_t minimumSpeechFrames{4};
};

struct VoiceActivitySnapshot {
    bool speechActive{false};
    float lastRms{0.0F};
    float estimatedNoiseRms{0.0F};
    std::size_t consecutiveSpeechFrames{0};
    std::size_t consecutiveSilenceFrames{0};
};

// Frame-based energy VAD. The caller supplies mono PCM16 frames at a fixed
// frame duration; this class does not own audio devices or perform resampling.
class VoiceActivityDetector final {
public:
    explicit VoiceActivityDetector(VoiceActivityConfig config = {});

    [[nodiscard]] VoiceActivityEvent processFrame(std::span<const std::int16_t> samples);
    void reset() noexcept;

    [[nodiscard]] const VoiceActivitySnapshot& snapshot() const noexcept { return state_; }
    [[nodiscard]] const VoiceActivityConfig& config() const noexcept { return config_; }

private:
    [[nodiscard]] float adaptiveNoiseLevel() const noexcept;
    [[nodiscard]] float effectiveStartThreshold() const noexcept;
    [[nodiscard]] float effectiveEndThreshold() const noexcept;

    VoiceActivityConfig config_;
    VoiceActivitySnapshot state_;
    std::size_t speechFrames_{0};
};

} // namespace automindai::voice
