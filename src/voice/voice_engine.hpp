#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace automind::voice {

enum class VoiceStyle { Neutral, Calm, Technical, Friendly };

struct VoiceRequest {
    std::string text;
    std::string voice_id;
    VoiceStyle style{VoiceStyle::Neutral};
    float speed{1.0F};
};

struct AudioBuffer {
    std::vector<float> samples;
    std::uint32_t sample_rate{0};
    std::uint8_t channels{1};
};

// Provider-supplied phoneme alignment, measured from the first sample of AudioBuffer.
struct PhonemeTiming {
    std::string phoneme;       // Canonical provider token (ARPABET-style, case-insensitive).
    std::uint32_t offset_ms{0};
    std::uint32_t duration_ms{0};
    float confidence{1.0F};
};

struct SynthesisResult {
    bool success{false};
    AudioBuffer audio;
    std::string error;
    // Empty means that this provider does not expose real phoneme timestamps.
    std::vector<PhonemeTiming> phoneme_timings;

    SynthesisResult() = default;
    SynthesisResult(bool succeeded, AudioBuffer buffer, std::string message,
                    std::vector<PhonemeTiming> timings = {})
        : success(succeeded), audio(std::move(buffer)), error(std::move(message)),
          phoneme_timings(std::move(timings)) {}
};

class IVoiceEngine {
public:
    virtual ~IVoiceEngine() = default;
    [[nodiscard]] virtual std::string engine_id() const = 0;
    [[nodiscard]] virtual bool is_available() const noexcept = 0;
    [[nodiscard]] virtual SynthesisResult synthesize(const VoiceRequest& request) = 0;
};

class VoiceManager final {
public:
    void add_engine(std::shared_ptr<IVoiceEngine> engine);
    void set_preferred_engine(std::string engine_id);
    [[nodiscard]] const std::string& preferred_engine() const noexcept;
    [[nodiscard]] std::string active_engine_id() const;
    [[nodiscard]] SynthesisResult synthesize(const VoiceRequest& request) const;

private:
    std::vector<std::shared_ptr<IVoiceEngine>> engines_;
    std::string preferred_engine_;
};

} // namespace automind::voice
