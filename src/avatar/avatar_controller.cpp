#include "avatar/avatar_controller.hpp"

#include <cmath>
#include <utility>

namespace automind::avatar {

const Snapshot& AvatarController::state() const noexcept { return state_; }

void AvatarController::set_enabled(bool enabled) noexcept {
    state_.enabled = enabled;
    if (!enabled) {
        state_.activity = Activity::Idle;
        state_.emotion = Emotion::Neutral;
        state_.expression = {};
        state_.speech_level = 0.0F;
        state_.wind_strength = 0.0F;
    }
}

void AvatarController::set_voice_enabled(bool enabled) noexcept {
    state_.voice_enabled = enabled;
    if (!enabled) state_.speech_level = 0.0F;
}

void AvatarController::set_render_mode(RenderMode mode) noexcept { state_.render_mode = mode; }

void AvatarController::set_activity(Activity activity) noexcept {
    state_.activity = activity;
    if (activity != Activity::Speaking) state_.speech_level = 0.0F;
}

void AvatarController::set_emotion(Emotion emotion) noexcept {
    state_.emotion = emotion;
    state_.expression = {};
    switch (emotion) {
    case Emotion::Smile: state_.expression.joy = 0.55F; state_.expression.empathy = 0.20F; break;
    case Emotion::Frown: state_.expression.fatigue = 0.15F; break;
    case Emotion::Sad: state_.expression.sadness = 0.80F; state_.expression.empathy = 0.20F; break;
    case Emotion::Happy: state_.expression.joy = 1.0F; state_.expression.motivation = 0.25F; break;
    case Emotion::Crying: state_.expression.sadness = 1.0F; break;
    case Emotion::Surprise: state_.expression.surprise = 1.0F; state_.expression.interest = 0.25F; break;
    case Emotion::Empathy: state_.expression.empathy = 1.0F; state_.expression.joy = 0.10F; break;
    case Emotion::Interest: state_.expression.interest = 1.0F; break;
    case Emotion::Fatigue: state_.expression.fatigue = 1.0F; break;
    case Emotion::Motivation: state_.expression.motivation = 1.0F; state_.expression.joy = 0.20F; break;
    case Emotion::Curiosity: state_.expression.curiosity = 1.0F; state_.expression.interest = 0.55F; break;
    case Emotion::Neutral: break;
    }
}

bool AvatarController::set_wind_strength(float strength) noexcept {
    if (!std::isfinite(strength) || strength < 0.0F || strength > 1.0F) return false;
    state_.wind_strength = strength;
    return true;
}

bool AvatarController::set_asset_uri(std::string uri) {
    if (uri.size() > 2048) return false;
    state_.asset_uri = std::move(uri);
    return true;
}

bool AvatarController::set_speech_level(float level) noexcept {
    if (!std::isfinite(level) || level < 0.0F || level > 1.0F) return false;
    state_.speech_level = level;
    return true;
}

bool AvatarController::should_render_3d() const noexcept {
    return state_.enabled && state_.render_mode == RenderMode::ThreeD && !state_.asset_uri.empty();
}

float AvatarController::lip_sync_level() const noexcept {
    if (!state_.enabled || !state_.voice_enabled || state_.activity != Activity::Speaking) return 0.0F;
    return state_.speech_level;
}

} // namespace automind::avatar
