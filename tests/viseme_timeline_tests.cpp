#include "voice/viseme_timeline.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

int main() {
    using automind::voice::build_viseme_timeline;

    const auto russian = build_viseme_timeline("Привет, мир!", 1200);
    assert(!russian.empty());
    assert(russian.size() <= 64);
    assert(russian.front().offset_ms == 0);
    assert(russian.back().offset_ms + russian.back().duration_ms == 1200);
    for (const auto& event : russian) {
        assert(event.duration_ms > 0);
        assert(event.offset_ms <= 30000);
        assert(event.viseme == "sil" || event.viseme == "PP" ||
            event.viseme == "FF" || event.viseme == "TH" ||
            event.viseme == "DD" || event.viseme == "kk" ||
            event.viseme == "CH" || event.viseme == "SS" ||
            event.viseme == "nn" || event.viseme == "RR" ||
            event.viseme == "aa" || event.viseme == "E" ||
            event.viseme == "ih" || event.viseme == "oh" ||
            event.viseme == "ou" || event.viseme.rfind("RU_", 0) == 0);
    }

    const auto bounded = build_viseme_timeline(
        [] { std::string text; for (int i = 0; i < 250; ++i) text += "ab"; return text; }(), 30000, 64);
    assert(!bounded.empty() && bounded.size() <= 64);
    assert(bounded.back().offset_ms + bounded.back().duration_ms == 30000);
    for (const auto& event : bounded) assert(event.duration_ms <= 2000);
    assert(build_viseme_timeline("a", 30000, 4).empty());

    assert(build_viseme_timeline("", 1000).empty());
    assert(build_viseme_timeline("text", 0).empty());
    assert(build_viseme_timeline("text", 1000, 0).empty());

    // Provider phoneme timings remain anchored to source audio and are scaled
    // to the actual resampled playback duration.
    const std::vector<automind::voice::PhonemeTiming> aligned = {
        {"P", 0, 80, 1.0F},
        {"AA", 80, 120, 0.9F},
        {"M", 200, 200, 0.8F}
    };
    const automind::voice::SynthesisResult legacyResult{false, {}, "legacy result"};
    assert(!legacyResult.success && legacyResult.phoneme_timings.empty());
    const automind::voice::SynthesisResult alignedResult{true, {}, {}, aligned};
    assert(alignedResult.success && alignedResult.phoneme_timings.size() == aligned.size());

    const auto exact = build_viseme_timeline(aligned, 400, 800);
    assert(exact.size() == 3);
    assert(exact[0].viseme == "PP" && exact[0].offset_ms == 0 &&
        exact[0].duration_ms == 160 && exact[0].weight == 1.0F);
    assert(exact[1].viseme == "aa" && exact[1].offset_ms == 160 &&
        exact[1].duration_ms == 240);
    assert(exact[2].viseme == "PP" && exact[2].offset_ms == 400 &&
        exact[2].duration_ms == 400);

    assert(build_viseme_timeline(aligned, 0, 800).empty());
    assert(build_viseme_timeline(aligned, 400, 0).empty());
    assert(build_viseme_timeline(aligned, 400, 800, 2).empty());

    auto outOfBounds = aligned;
    outOfBounds.back().duration_ms = 250;
    assert(build_viseme_timeline(outOfBounds, 400, 800).empty());

    auto outOfOrder = aligned;
    outOfOrder[1].offset_ms = 210;
    outOfOrder[2].offset_ms = 190;
    assert(build_viseme_timeline(outOfOrder, 400, 800).empty());

    auto badConfidence = aligned;
    badConfidence[0].confidence = std::nanf("");
    assert(build_viseme_timeline(badConfidence, 400, 800).empty());

    auto unknownPhoneme = aligned;
    unknownPhoneme[1].phoneme = "UNMAPPED";
    assert(build_viseme_timeline(unknownPhoneme, 400, 800).empty());

    // Russian MFA IPA labels must be preserved (ASCII labels are case-sensitive).
    const std::vector<automind::voice::PhonemeTiming> russianIpa = {
        {"p", 0, 40, 1.0F},
        {"ɐ", 40, 80, 1.0F},
        {"tɕ", 120, 60, 1.0F}
    };
    const auto russianVisemes = build_viseme_timeline(russianIpa, 200, 200);
    assert(russianVisemes.size() == 3);
    assert(russianVisemes[0].viseme == "PP");
    assert(russianVisemes[1].viseme == "aa");
    assert(russianVisemes[2].viseme == "CH");

    // IPA phones that were previously missing must map instead of rejecting
    // the entire aligned utterance.
    const std::vector<automind::voice::PhonemeTiming> palatalizedIpa = {
        {"kʲ", 0, 80, 1.0F},
        {"ɡʲ", 80, 80, 1.0F},
        {"nʲ", 160, 80, 1.0F},
        {"xʲ", 240, 80, 1.0F},
        {"ʑ", 320, 80, 1.0F}
    };
    const auto palatalizedVisemes = build_viseme_timeline(palatalizedIpa, 400, 400);
    assert(palatalizedVisemes.size() == 2);
    assert(palatalizedVisemes[0].viseme == "RU_PALATAL");
    assert(palatalizedVisemes[0].duration_ms == 320);
    assert(palatalizedVisemes[1].viseme == "RU_POSTALVEOLAR");

    std::string rejectionReason;
    assert(build_viseme_timeline(unknownPhoneme, 400, 800, 512, &rejectionReason).empty());
    assert(rejectionReason.find("UNMAPPED") != std::string::npos);

    // Alphabet fallback covers special letters with their own broad articulation groups.
    const auto alphabetFallback = build_viseme_timeline("ЁЙЦШЩ", 500);
    assert(!alphabetFallback.empty());
    assert(alphabetFallback[0].viseme == "oh");
    assert(alphabetFallback[1].viseme == "RU_PALATAL");
    assert(alphabetFallback[2].viseme == "RU_SIBILANT");
    assert(alphabetFallback[3].viseme == "RU_POSTALVEOLAR");

    // Hard and soft Russian phones must not collapse into one tongue pose.
    const std::vector<automind::voice::PhonemeTiming> hardSoftPhones = {
        {"t", 0, 40, 1.0F}, {"tʲ", 40, 40, 1.0F},
        {"s", 80, 40, 1.0F}, {"sʲ", 120, 40, 1.0F},
        {"k", 160, 40, 1.0F}, {"kʲ", 200, 40, 1.0F},
        {"l", 240, 40, 1.0F}, {"r", 280, 40, 1.0F}
    };
    const auto hardSoft = build_viseme_timeline(hardSoftPhones, 320, 320);
    assert(hardSoft.size() == 8);
    assert(hardSoft[0].viseme == "RU_DENTAL");
    assert(hardSoft[1].viseme == "RU_PALATAL");
    assert(hardSoft[2].viseme == "RU_SIBILANT");
    assert(hardSoft[3].viseme == "RU_PALATAL");
    assert(hardSoft[4].viseme == "RU_VELAR");
    assert(hardSoft[5].viseme == "RU_PALATAL");
    assert(hardSoft[6].viseme == "RU_LATERAL");
    assert(hardSoft[7].viseme == "RU_TRILL");

    // Long exact timelines are retained; transport, not the aligner, splits them.
    std::vector<automind::voice::PhonemeTiming> longPhones;
    longPhones.reserve(130);
    for (std::uint32_t i = 0; i < 130; ++i) {
        longPhones.push_back({i % 2 == 0 ? "p" : "a", i * 10U, 10U, 1.0F});
    }
    const auto longTimeline = build_viseme_timeline(longPhones, 1300, 1300);
    assert(longTimeline.size() == 130);
    assert(longTimeline.front().offset_ms == 0);
    assert(longTimeline.back().offset_ms == 1290);
    assert(longTimeline.back().offset_ms + longTimeline.back().duration_ms == 1300);

    std::vector<automind::voice::PhonemeTiming> repeatedPhones;
    repeatedPhones.reserve(90);
    for (std::uint32_t i = 0; i < 90; ++i) {
        repeatedPhones.push_back({"p", i * 10U, 10U, 1.0F});
    }
    const auto compacted = build_viseme_timeline(repeatedPhones, 900, 900);
    assert(compacted.size() == 1);
    assert(compacted.front().viseme == "PP");
    assert(compacted.front().duration_ms == 900);
    return 0;
}
