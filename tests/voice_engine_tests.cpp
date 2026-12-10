#include "voice/voice_engine.hpp"

#include <cassert>
#include <memory>
#include <string>
#include <utility>

namespace {

class FakeVoiceEngine final : public automind::voice::IVoiceEngine {
public:
    FakeVoiceEngine(std::string id, bool available, bool succeeds)
        : id_(std::move(id)), available_(available), succeeds_(succeeds) {}

    std::string engine_id() const override { return id_; }
    bool is_available() const noexcept override { return available_; }

    automind::voice::SynthesisResult synthesize(
        const automind::voice::VoiceRequest&) override {
        ++calls;
        if (!succeeds_) return {false, {}, "synthetic failure"};
        automind::voice::AudioBuffer audio;
        audio.sample_rate = 24'000;
        audio.channels = 1;
        audio.samples = {0.0F, 0.1F, -0.1F};
        return {true, std::move(audio), {}};
    }

    int calls{0};

private:
    std::string id_;
    bool available_;
    bool succeeds_;
};

} // namespace

int main() {
    using namespace automind::voice;

    VoiceManager manager;
    auto canora = std::make_shared<FakeVoiceEngine>("canora", true, false);
    auto piper = std::make_shared<FakeVoiceEngine>("piper", true, true);
    manager.add_engine(canora);
    manager.add_engine(piper);
    manager.set_preferred_engine("canora");

    VoiceRequest request{"Проверка голосового движка.", "vera", VoiceStyle::Calm, 1.0F};
    const auto result = manager.synthesize(request);
    assert(result.success);
    assert(manager.active_engine_id() == "canora");
    assert(canora->calls == 1);
    assert(piper->calls == 1);
    assert(result.audio.sample_rate == 24'000);

    VoiceRequest invalid{"", "vera", VoiceStyle::Neutral, 1.0F};
    const auto invalid_result = manager.synthesize(invalid);
    assert(!invalid_result.success);
    assert(canora->calls == 1);
    assert(piper->calls == 1);

    // A configured Qwen backend may fail at runtime (for example, CUDA/model load).
    // The manager must then use the next available local backend without losing audio.
    VoiceManager qwen_fallback_manager;
    auto qwen = std::make_shared<FakeVoiceEngine>("qwen3", true, false);
    auto canora_fallback = std::make_shared<FakeVoiceEngine>("canora", true, true);
    auto piper_fallback = std::make_shared<FakeVoiceEngine>("piper", true, true);
    qwen_fallback_manager.add_engine(qwen);
    qwen_fallback_manager.add_engine(canora_fallback);
    qwen_fallback_manager.add_engine(piper_fallback);
    qwen_fallback_manager.set_preferred_engine("qwen3");
    const auto fallback_result = qwen_fallback_manager.synthesize(request);
    assert(fallback_result.success);
    assert(qwen->calls == 1);
    assert(canora_fallback->calls == 1);
    assert(piper_fallback->calls == 0);

    auto unavailable = std::make_shared<FakeVoiceEngine>("offline", false, true);
    VoiceManager offline_manager;
    offline_manager.add_engine(unavailable);
    assert(offline_manager.active_engine_id().empty());
    assert(!offline_manager.synthesize(request).success);

    return 0;
}
