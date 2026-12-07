#include "avatar/avatar_controller.hpp"

#include <cmath>
#include <utility>

namespace automind::avatar {

const Snapshot& AvatarController::state() const noexcept {
    return state_;
}

void AvatarController::set_enabled(bool enabled) noexcept {
    state_.enabled = enabled;
    if (!enabled) {
        state_.activity = Activity::Idle;
        state_.emotion = Emotion::Neutral;
        state_.speech_level = 0.0F;
        state_.wind_strength = 0.0F;
    }
}

void AvatarController::set_voice_enabled(bool enabled) noexcept {
    state_.voice_enabled = enabled;
    if (!enabled) {
        state_.speech_level = 0.0F;
    }
}

void AvatarController::set_render_mode(RenderMode mode) noexcept {
    state_.render_mode = mode;
}

void AvatarController::set_activity(Activity activity) noexcept {
    state_.activity = activity;
    if (activity != Activity::Speaking) {
        state_.speech_level = 0.0F;
    }
}

void AvatarController::set_emotion(Emotion emotion) noexcept {
    state_.emotion = emotion;
}

bool AvatarController::set_wind_strength(float strength) noexcept {
    if (!std::isfinite(strength) || strength < 0.0F || strength > 1.0F) {
        return false;
    }
    state_.wind_strength = strength;
    return true;
}

bool AvatarController::set_asset_uri(std::string uri) {
    if (uri.size() > 2048) {
        return false;
    }
    state_.asset_uri = std::move(uri);
    return true;
}

bool AvatarController::set_speech_level(float level) noexcept {
    if (!std::isfinite(level) || level < 0.0F || level > 1.0F) {
        return false;
    }
    state_.speech_level = level;
    return true;
}

bool AvatarController::should_render_3d() const noexcept {
    return state_.enabled &&
           state_.render_mode == RenderMode::ThreeD &&
           !state_.asset_uri.empty();
}

float AvatarController::lip_sync_level() const noexcept {
    if (!state_.enabled || !state_.voice_enabled ||
        state_.activity != Activity::Speaking) {
        return 0.0F;
    }
    return state_.speech_level;
}

} // namespace automind::avatar
