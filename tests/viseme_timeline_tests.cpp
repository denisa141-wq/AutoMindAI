#include "voice/viseme_timeline.hpp"

#include <cassert>
#include <cstdint>
#include <string>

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
            event.viseme == "ou");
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
    return 0;
}
