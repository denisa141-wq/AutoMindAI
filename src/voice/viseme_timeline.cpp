#include "voice/viseme_timeline.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace automind::voice {
namespace {

std::vector<std::uint32_t> decode_utf8(const std::string& text) {
    std::vector<std::uint32_t> out;
    for (std::size_t i = 0; i < text.size();) {
        const auto first = static_cast<unsigned char>(text[i]);
        std::uint32_t cp = 0;
        std::size_t count = 0;
        if (first < 0x80) { cp = first; count = 1; }
        else if ((first & 0xE0) == 0xC0) { cp = first & 0x1F; count = 2; }
        else if ((first & 0xF0) == 0xE0) { cp = first & 0x0F; count = 3; }
        else if ((first & 0xF8) == 0xF0) { cp = first & 0x07; count = 4; }
        else { out.push_back(0xFFFD); ++i; continue; }
        if (i + count > text.size()) { out.push_back(0xFFFD); break; }
        bool valid = true;
        for (std::size_t j = 1; j < count; ++j) {
            const auto next = static_cast<unsigned char>(text[i + j]);
            if ((next & 0xC0) != 0x80) { valid = false; break; }
            cp = (cp << 6) | (next & 0x3F);
        }
        const bool overlong = (count == 2 && cp < 0x80) ||
            (count == 3 && cp < 0x800) || (count == 4 && cp < 0x10000);
        if (!valid || overlong || cp > 0x10FFFF ||
            (cp >= 0xD800 && cp <= 0xDFFF)) {
            out.push_back(0xFFFD);
            ++i;
        } else {
            out.push_back(cp);
            i += count;
        }
    }
    return out;
}

struct WeightedViseme { std::string name; float weight; };

WeightedViseme classify(std::uint32_t cp) {
    // ASCII is normalized to lowercase; Cyrillic uppercase is mapped explicitly.
    if (cp >= 'A' && cp <= 'Z') cp += 'a' - 'A';
    if (cp == 0x401) cp = 0x451; // Ё is outside the contiguous А-Я block.
    if (cp >= 0x410 && cp <= 0x42F) cp += 0x20;
    switch (cp) {
    case 'a': return {"aa", 1.35F};
    case 'e': return {"E", 1.25F};
    case 'i': case 'y': return {"ih", 1.15F};
    case 'o': return {"oh", 1.3F};
    case 'u': return {"ou", 1.2F};
    case 0x430: case 0x44F: return {"aa", 1.35F}; // а я
    case 0x44D: case 0x435: return {"E", 1.25F}; // э е
    case 0x438: case 0x44B: return {"ih", 1.15F}; // и ы
    case 0x439: return {"RU_PALATAL", 0.9F}; // й
    case 0x43E: case 0x451: return {"oh", 1.3F}; // о ё (fallback approximation)
    case 0x443: case 0x44E: return {"ou", 1.2F}; // у ю
    case 0x431: case 0x43F: case 0x43C: case 'b': case 'p': case 'm':
        return {"PP", 0.9F};
    case 0x444: case 0x432: case 'f': case 'v': return {"FF", 0.85F};
    case 0x442: case 0x434: case 0x43D: case 't': case 'd': case 'n': return {"RU_DENTAL", 0.8F};
    case 0x43B: case 'l': return {"RU_LATERAL", 0.8F};
    case 0x43A: case 0x433: case 0x445: case 'k': case 'g': case 'h': return {"RU_VELAR", 0.82F};
    case 0x447: case 0x448: case 0x449: case 0x436: case 'j': return {"RU_POSTALVEOLAR", 0.95F};
    case 0x441: case 0x437: case 0x446: case 's': case 'z': case 'c': return {"RU_SIBILANT", 0.8F};
    case 0x440: case 'r': return {"RU_TRILL", 0.9F};
    case 0x44A: case 0x44C: return {"sil", 0.25F};
    default:
        if (cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r' ||
            cp == '.' || cp == ',' || cp == '!' || cp == '?' ||
            cp == ':' || cp == ';') return {"sil", 0.45F};
        if (cp < 0x80 && (cp < 'a' || cp > 'z')) return {"sil", 0.3F};
        return {"DD", 0.75F};
    }
}

} // namespace

std::vector<VisemeEvent> build_viseme_timeline(
    const std::string& utf8_text, std::uint32_t audio_duration_ms,
    std::size_t max_events) {
    if (utf8_text.empty() || audio_duration_ms == 0 || max_events == 0) return {};
    const std::uint32_t duration = std::min<std::uint32_t>(audio_duration_ms, 30000);
    max_events = std::min<std::size_t>(max_events, 64);
    const std::size_t minimumSlots = (duration + 1999U) / 2000U;
    if (max_events < minimumSlots) return {};

    const auto codepoints = decode_utf8(utf8_text);
    std::vector<WeightedViseme> raw;
    raw.reserve(codepoints.size());
    for (const auto cp : codepoints) {
        auto item = classify(cp);
        if (!raw.empty() && raw.back().name == item.name) {
            raw.back().weight = std::max(raw.back().weight, item.weight);
        } else {
            raw.push_back(std::move(item));
        }
    }
    if (raw.empty()) return {};

    // Compact long utterances before distributing the audio duration. The
    // output remains within the companion protocol's 64-event/2-second limits.
    if (raw.size() > max_events) {
        std::vector<WeightedViseme> compact;
        compact.reserve(max_events);
        for (std::size_t bucket = 0; bucket < max_events; ++bucket) {
            const std::size_t begin = bucket * raw.size() / max_events;
            const std::size_t end = (bucket + 1) * raw.size() / max_events;
            WeightedViseme selected = raw[begin];
            for (std::size_t i = begin + 1; i < end; ++i) {
                if (raw[i].weight > selected.weight) selected = raw[i];
            }
            if (!compact.empty() && compact.back().name == selected.name)
                compact.back().weight = std::max(compact.back().weight, selected.weight);
            else compact.push_back(std::move(selected));
        }
        raw = std::move(compact);
    }

    const std::size_t slots = std::min<std::size_t>(
        duration, std::min(max_events, std::max(raw.size(), minimumSlots)));
    std::vector<VisemeEvent> events;
    events.reserve(slots);
    std::uint32_t offset = 0;
    for (std::size_t i = 0; i < slots; ++i) {
        const auto remaining = duration - offset;
        const std::uint32_t slice = i + 1 == slots
            ? remaining
            : duration / static_cast<std::uint32_t>(slots);
        const std::size_t sourceIndex = std::min(
            raw.size() - 1, i * raw.size() / slots);
        // Preserve the relative articulation strength assigned by the fallback
        // grapheme classifier, normalized to the protocol's [0, 1] range.
        constexpr float kMaxFallbackVisemeWeight = 1.35F;
        const float normalizedWeight = std::clamp(
            raw[sourceIndex].weight / kMaxFallbackVisemeWeight, 0.0F, 1.0F);
        events.push_back({offset, slice, raw[sourceIndex].name, normalizedWeight});
        offset += slice;
    }
    return events;
}

std::vector<VisemeEvent> build_viseme_timeline(
    const std::vector<PhonemeTiming>& phonemes,
    std::uint32_t source_audio_duration_ms,
    std::uint32_t playback_duration_ms,
    std::size_t max_events, std::string* rejection_reason) {
    if (rejection_reason) rejection_reason->clear();
    const auto reject = [rejection_reason](const std::string& reason) {
        if (rejection_reason) *rejection_reason = reason;
        return std::vector<VisemeEvent>{};
    };
    if (phonemes.empty()) return reject("MFA returned no phone intervals");
    if (source_audio_duration_ms == 0 || playback_duration_ms == 0 ||
        source_audio_duration_ms > 30000 || playback_duration_ms > 30000 ||
        max_events == 0) return reject("invalid source/playback duration or event limit");

    max_events = std::min<std::size_t>(max_events, 512);
    if (phonemes.size() > 512) return reject("MFA phone count exceeds 512");

    const auto to_viseme = [](std::string token) -> std::string {
        const std::string original = token;
        // Russian MFA v3.1 phone set (IPA): these labels come from acoustic alignment.
        if (original == "a" || original == "æ" || original == "ɐ") return "aa";
        if (original == "ə" || original == "e" || original == "ɛ") return "E";
        if (original == "i" || original == "ɪ" || original == "ɨ") return "ih";
        if (original == "o" || original == "ɵ") return "oh";
        if (original == "u" || original == "ʉ" || original == "ʊ") return "ou";
        if (original == "p" || original == "pʲ" || original == "pʲː" || original == "pː" ||
            original == "b" || original == "bʲ" || original == "bʲː" || original == "bː" ||
            original == "m" || original == "mʲ" || original == "mʲː" || original == "mː")
            return "PP";
        if (original == "f" || original == "fʲ" || original == "fʲː" || original == "fː" ||
            original == "v" || original == "vʲ" || original == "vʲː" || original == "vː")
            return "FF";
        if (original == "t" || original == "t̪" || original == "t̪ː" || original == "d" ||
            original == "d̪" || original == "d̪ː" || original == "n" || original == "n̪" || original == "n̪ː") return "RU_DENTAL";
        if (original == "tʲ" || original == "tʲː" || original == "dʲ" || original == "dʲː" ||
            original == "ɲ" || original == "ɲː" || original == "nʲ" || original == "nʲː" ||
            original == "lʲ" || original == "ʎ" || original == "ʎː") return "RU_PALATAL";
        if (original == "l" || original == "ɫ" || original == "ɫː") return "RU_LATERAL";
        if (original == "k" || original == "kː" || original == "g" || original == "gː" ||
            original == "ɡ" || original == "ɡː" || original == "x" || original == "xː" || original == "ɣ") return "RU_VELAR";
        if (original == "kʲ" || original == "kʲː" || original == "gʲ" || original == "gʲː" ||
            original == "ɡʲ" || original == "ɡʲː" ||
            original == "c" || original == "cː" || original == "ɟ" || original == "ɟː" ||
            original == "xʲ" || original == "xʲː" || original == "ç") return "RU_PALATAL";
        if (original == "s" || original == "s̪" || original == "s̪ː" || original == "z" ||
            original == "z̪" || original == "z̪ː" || original == "ts" || original == "t̪s̪" ||
            original == "t̪s̪ː" || original == "d̪z̪" || original == "d̪z̪ː") return "RU_SIBILANT";
        if (original == "sʲ" || original == "sʲː" || original == "zʲ" || original == "zʲː" ||
            original == "tsʲ" || original == "dzʲː") return "RU_PALATAL";
        if (original == "tɕ" || original == "tɕː" || original == "tʂ" || original == "tʂː" ||
            original == "dʐː" || original == "ʂ" || original == "ʂː" || original == "ʐ" ||
            original == "ʐː" || original == "ɕ" || original == "ɕː" || original == "ʑ" || original == "ʑː") return "RU_POSTALVEOLAR";
        if (original == "r" || original == "rʲ" || original == "rʲː" || original == "rː") return "RU_TRILL";
        if (original == "j" || original == "jː") return "RU_PALATAL";
        std::transform(token.begin(), token.end(), token.begin(),
            [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });

        if (token == "AA" || token == "AE" || token == "AH" ||
            token == "AO" || token == "AW" || token == "AY" || token == "A")
            return "aa";
        if (token == "EH" || token == "ER" || token == "EY" ||
            token == "AX" || token == "E")
            return "E";
        if (token == "IH" || token == "IY" || token == "IX" ||
            token == "I" || token == "Y")
            return "ih";
        if (token == "OW" || token == "OY" || token == "O")
            return "oh";
        if (token == "UH" || token == "UW" || token == "U" || token == "W")
            return "ou";
        if (token == "P" || token == "B" || token == "M")
            return "PP";
        if (token == "F" || token == "V")
            return "FF";
        if (token == "TH" || token == "DH")
            return "TH";
        if (token == "T" || token == "D" || token == "N") return "RU_DENTAL";
        if (token == "L") return "RU_LATERAL";
        if (token == "K" || token == "G" || token == "NG" ||
            token == "KH" || token == "GH") return "RU_VELAR";
        if (token == "CH" || token == "JH" || token == "SH" ||
            token == "ZH" || token == "J") return "RU_POSTALVEOLAR";
        if (token == "S" || token == "Z" || token == "TS" || token == "DZ") return "RU_SIBILANT";
        if (token == "R" || token == "RR") return "RU_TRILL";
        if (token == "SIL" || token == "SP" || token == "SPN" ||
            token == "PAUSE" || token == "HH")
            return "sil";
        return {};
    };

    std::vector<VisemeEvent> events;
    events.reserve(std::min<std::size_t>(phonemes.size(), max_events));
    std::uint32_t previous_offset = 0;
    bool first = true;
    for (const auto& phoneme : phonemes) {
        if (phoneme.phoneme.empty() || phoneme.phoneme.size() > 16 ||
            phoneme.duration_ms == 0 || phoneme.duration_ms > 2000 ||
            !std::isfinite(phoneme.confidence) ||
            phoneme.confidence < 0.0F || phoneme.confidence > 1.0F ||
            phoneme.offset_ms >= source_audio_duration_ms ||
            static_cast<std::uint64_t>(phoneme.offset_ms) + phoneme.duration_ms >
                source_audio_duration_ms ||
            (!first && phoneme.offset_ms < previous_offset)) {
            return reject("invalid or out-of-range phone timing: " + phoneme.phoneme);
        }

        const std::string viseme = to_viseme(phoneme.phoneme);
        if (viseme.empty()) return reject("unsupported MFA phone: " + phoneme.phoneme);

        const std::uint64_t source_start = phoneme.offset_ms;
        const std::uint64_t source_end = source_start + phoneme.duration_ms;
        const auto scale = [source_audio_duration_ms, playback_duration_ms](
            std::uint64_t value) -> std::uint64_t {
            return (value * playback_duration_ms + source_audio_duration_ms / 2U) /
                source_audio_duration_ms;
        };
        const std::uint64_t start = scale(source_start);
        const std::uint64_t end = std::min<std::uint64_t>(
            playback_duration_ms, scale(source_end));
        if (start >= end || end - start > 2000U || start > 30000U)
            return reject("scaled phone timing is outside protocol bounds: " + phoneme.phoneme);

        const auto startMs = static_cast<std::uint32_t>(start);
        const auto endMs = static_cast<std::uint32_t>(end);
        if (!events.empty() && events.back().viseme == viseme) {
            const std::uint64_t previousEnd =
                static_cast<std::uint64_t>(events.back().offset_ms) + events.back().duration_ms;
            const std::uint64_t mergedEnd = std::max<std::uint64_t>(previousEnd, endMs);
            if (startMs <= previousEnd + 20U &&
                mergedEnd - events.back().offset_ms <= 2000U) {
                events.back().duration_ms = static_cast<std::uint32_t>(
                    mergedEnd - events.back().offset_ms);
                events.back().weight = std::max(events.back().weight, phoneme.confidence);
                previous_offset = phoneme.offset_ms;
                first = false;
                continue;
            }
        }
        if (events.size() >= max_events)
            return reject("viseme event count exceeds configured limit");
        events.push_back({startMs, static_cast<std::uint32_t>(end - start), viseme,
                          phoneme.confidence});
        previous_offset = phoneme.offset_ms;
        first = false;
    }
    return events;
}

} // namespace automind::voice
