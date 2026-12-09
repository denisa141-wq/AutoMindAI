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

// Converts real provider alignment into visemes. Invalid or unsupported timing
// data returns an empty vector so the caller can explicitly use the text fallback.
[[nodiscard]] std::vector<VisemeEvent> build_viseme_timeline(
    const std::vector<PhonemeTiming>& phonemes,
    std::uint32_t source_audio_duration_ms,
    std::uint32_t playback_duration_ms,
    std::size_t max_events = 64);

} // namespace automind::voice
