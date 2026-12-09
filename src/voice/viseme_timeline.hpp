#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "voice/voice_engine.hpp"

namespace automind::voice {

struct VisemeEvent {
    std::uint32_t offset_ms{0};
    std::uint32_t duration_ms{0};
    std::string viseme;
    float weight{1.0F};
};

// Builds an explicitly approximate Russian grapheme-to-viseme timeline.
// It is a fallback until the selected TTS backend exposes real phoneme timings.
[[nodiscard]] std::vector<VisemeEvent> build_viseme_timeline(
    const std::string& utf8_text, std::uint32_t audio_duration_ms,
    std::size_t max_events = 64);

// Converts real provider alignment into visemes. The larger provider limit is
// packetized by the transport into protocol-safe batches of at most 64 events.
// On rejection, an optional diagnostic identifies the reason and first unknown phone.
[[nodiscard]] std::vector<VisemeEvent> build_viseme_timeline(
    const std::vector<PhonemeTiming>& phonemes,
    std::uint32_t source_audio_duration_ms,
    std::uint32_t playback_duration_ms,
    std::size_t max_events = 512,
    std::string* rejection_reason = nullptr);

} // namespace automind::voice
