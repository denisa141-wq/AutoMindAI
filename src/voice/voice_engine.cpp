#include "voice/voice_engine.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>

namespace automind::voice {
namespace {

bool valid_request(const VoiceRequest& request) noexcept {
    return !request.text.empty() &&
        request.text.size() <= 16'384 &&
        std::isfinite(request.speed) &&
        request.speed >= 0.5F &&
        request.speed <= 2.0F;
}

bool valid_audio(const AudioBuffer& audio) noexcept {
    if (audio.samples.empty() || audio.sample_rate < 8'000 ||
        audio.sample_rate > 192'000 ||
        (audio.channels != 1 && audio.channels != 2)) return false;

    return std::all_of(audio.samples.begin(), audio.samples.end(),
        [](float sample) {
            return std::isfinite(sample) && sample >= -1.0F && sample <= 1.0F;
        });
}

} // namespace

void VoiceManager::add_engine(std::shared_ptr<IVoiceEngine> engine) {
    if (!engine) return;
    const auto id = engine->engine_id();
    if (id.empty()) return;
    const auto existing = std::find_if(engines_.begin(), engines_.end(),
        [&id](const auto& candidate) { return candidate->engine_id() == id; });
    if (existing == engines_.end()) engines_.push_back(std::move(engine));
    else *existing = std::move(engine);
}

void VoiceManager::set_preferred_engine(std::string engine_id) {
    preferred_engine_ = std::move(engine_id);
}

const std::string& VoiceManager::preferred_engine() const noexcept {
    return preferred_engine_;
}

std::string VoiceManager::active_engine_id() const {
    const auto preferred = std::find_if(engines_.begin(), engines_.end(),
        [this](const auto& engine) {
            return engine->engine_id() == preferred_engine_ && engine->is_available();
        });
    if (preferred != engines_.end()) return (*preferred)->engine_id();

    const auto fallback = std::find_if(engines_.begin(), engines_.end(),
        [](const auto& engine) { return engine->is_available(); });
    return fallback == engines_.end() ? std::string{} : (*fallback)->engine_id();
}

SynthesisResult VoiceManager::synthesize(const VoiceRequest& request) const {
    if (!valid_request(request)) {
        return {false, {}, "Invalid voice request: text must contain 1..16384 bytes and speed must be between 0.5 and 2.0."};
    }

    const auto preferred = std::find_if(engines_.begin(), engines_.end(),
        [this](const auto& engine) {
            return engine->engine_id() == preferred_engine_ && engine->is_available();
        });

    const auto attempt = [&request](const std::shared_ptr<IVoiceEngine>& engine) {
        try {
            auto result = engine->synthesize(request);
            if (!result.success) return result;
            if (!valid_audio(result.audio)) {
                return SynthesisResult{false, {}, "Voice engine returned an invalid audio buffer."};
            }
            return result;
        } catch (const std::exception& error) {
            return SynthesisResult{false, {}, std::string("Voice engine exception: ") + error.what()};
        } catch (...) {
            return SynthesisResult{false, {}, "Voice engine failed with an unknown exception."};
        }
    };

    if (preferred != engines_.end()) {
        auto result = attempt(*preferred);
        if (result.success) return result;
    }

    for (const auto& engine : engines_) {
        if (!engine->is_available() ||
            (preferred != engines_.end() && engine == *preferred)) continue;
        auto result = attempt(engine);
        if (result.success) return result;
    }

    return {false, {}, "No available voice engine could synthesize the request."};
}

} // namespace automind::voice
