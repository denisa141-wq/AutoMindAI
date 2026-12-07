#include "avatar/avatar_controller.hpp"

#include <cmath>
#include <iostream>

using automind::avatar::Activity;
using automind::avatar::AvatarController;
using automind::avatar::RenderMode;

namespace {
int failures = 0;

void check(bool condition, const char* expression, int line) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
    }
}

#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)

void default_state_is_safe() {
    AvatarController avatar;
    CHECK(avatar.state().enabled);
    CHECK(avatar.state().voice_enabled);
    CHECK(avatar.state().render_mode == RenderMode::ThreeD);
    CHECK(!avatar.should_render_3d());
    CHECK(avatar.lip_sync_level() == 0.0F);
}

void three_d_requires_asset() {
    AvatarController avatar;
    CHECK(avatar.set_asset_uri("assets/avatar/assistant.glb"));
    CHECK(avatar.should_render_3d());
    avatar.set_render_mode(RenderMode::StaticImage);
    CHECK(!avatar.should_render_3d());
    avatar.set_render_mode(RenderMode::ThreeD);
    avatar.set_asset_uri("");
    CHECK(!avatar.should_render_3d());
}

void lip_sync_is_gated_by_speaking_state() {
    AvatarController avatar;
    avatar.set_activity(Activity::Speaking);
    CHECK(avatar.set_speech_level(0.65F));
    CHECK(std::abs(avatar.lip_sync_level() - 0.65F) < 0.0001F);
    avatar.set_activity(Activity::Listening);
    CHECK(avatar.lip_sync_level() == 0.0F);
}

void invalid_audio_levels_are_rejected() {
    AvatarController avatar;
    CHECK(!avatar.set_speech_level(-0.1F));
    CHECK(!avatar.set_speech_level(1.1F));
    CHECK(!avatar.set_speech_level(std::nanf("")));
    CHECK(avatar.set_speech_level(0.0F));
    CHECK(avatar.set_speech_level(1.0F));
}

void disabling_voice_or_avatar_silences_lip_sync() {
    AvatarController avatar;
    avatar.set_activity(Activity::Speaking);
    CHECK(avatar.set_speech_level(0.8F));
    avatar.set_voice_enabled(false);
    CHECK(avatar.lip_sync_level() == 0.0F);
    avatar.set_voice_enabled(true);
    CHECK(avatar.set_speech_level(0.8F));
    avatar.set_enabled(false);
    CHECK(avatar.lip_sync_level() == 0.0F);
    CHECK(avatar.state().activity == Activity::Idle);
}

void asset_uri_is_bounded() {
    AvatarController avatar;
    CHECK(!avatar.set_asset_uri(std::string(2049, 'a')));
    CHECK(avatar.set_asset_uri("file:///avatar.glb"));
}
}

int main() {
    default_state_is_safe();
    three_d_requires_asset();
    lip_sync_is_gated_by_speaking_state();
    invalid_audio_levels_are_rejected();
    disabling_voice_or_avatar_silences_lip_sync();
    asset_uri_is_bounded();
    if (failures != 0) {
        std::cerr << failures << " avatar tests failed\n";
        return 1;
    }
    std::cout << "All avatar controller tests passed\n";
    return 0;
}
