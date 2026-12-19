#include "avatar/avatar_controller.hpp"

#include <cmath>
#include <iostream>

using automind::avatar::Activity;
using automind::avatar::AvatarController;
using automind::avatar::Emotion;
using automind::avatar::RenderMode;

namespace {
int failures = 0;
void check(bool condition, const char* expression, int line) {
    if (!condition) { ++failures; std::cerr << "FAIL line " << line << ": " << expression << '\n'; }
}
#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)

void default_state_is_safe() {
    AvatarController avatar;
    CHECK(avatar.state().enabled); CHECK(avatar.state().voice_enabled);
    CHECK(avatar.state().render_mode == RenderMode::ThreeD);
    CHECK(avatar.state().emotion == Emotion::Neutral);
    CHECK(avatar.state().wind_strength == 0.0F);
    CHECK(!avatar.should_render_3d()); CHECK(avatar.lip_sync_level() == 0.0F);
}
void three_d_requires_asset() {
    AvatarController avatar;
    CHECK(avatar.set_asset_uri("assets/avatar/assistant.glb")); CHECK(avatar.should_render_3d());
    avatar.set_render_mode(RenderMode::StaticImage); CHECK(!avatar.should_render_3d());
    avatar.set_render_mode(RenderMode::ThreeD); CHECK(avatar.set_asset_uri("")); CHECK(!avatar.should_render_3d());
}
void lip_sync_is_gated_by_speaking_state() {
    AvatarController avatar; avatar.set_activity(Activity::Speaking); CHECK(avatar.set_speech_level(0.65F));
    CHECK(std::abs(avatar.lip_sync_level() - 0.65F) < 0.0001F);
    avatar.set_activity(Activity::Listening); CHECK(avatar.lip_sync_level() == 0.0F);
}
void invalid_audio_levels_are_rejected() {
    AvatarController avatar; CHECK(!avatar.set_speech_level(-0.1F)); CHECK(!avatar.set_speech_level(1.1F));
    CHECK(!avatar.set_speech_level(std::nanf(""))); CHECK(avatar.set_speech_level(0.0F)); CHECK(avatar.set_speech_level(1.0F));
}
void disabling_voice_or_avatar_silences_lip_sync() {
    AvatarController avatar; avatar.set_activity(Activity::Speaking); CHECK(avatar.set_speech_level(0.8F));
    avatar.set_voice_enabled(false); CHECK(avatar.lip_sync_level() == 0.0F);
    avatar.set_voice_enabled(true); CHECK(avatar.set_speech_level(0.8F)); avatar.set_enabled(false);
    CHECK(avatar.lip_sync_level() == 0.0F); CHECK(avatar.state().activity == Activity::Idle);
    CHECK(avatar.state().emotion == Emotion::Neutral); CHECK(avatar.state().wind_strength == 0.0F);
}
void emotion_and_wind_state_are_bounded() {
    AvatarController avatar; avatar.set_emotion(Emotion::Smile); CHECK(avatar.state().emotion == Emotion::Smile);
    avatar.set_emotion(Emotion::Crying); CHECK(avatar.state().emotion == Emotion::Crying);
    CHECK(avatar.set_wind_strength(0.0F)); CHECK(avatar.set_wind_strength(0.5F)); CHECK(avatar.set_wind_strength(1.0F));
    CHECK(std::abs(avatar.state().wind_strength - 1.0F) < 0.0001F);
    CHECK(!avatar.set_wind_strength(-0.01F)); CHECK(!avatar.set_wind_strength(1.01F)); CHECK(!avatar.set_wind_strength(std::nanf("")));
}
void all_eight_emotion_channels_are_independent_and_reset() {
    AvatarController avatar; avatar.set_emotion(Emotion::Surprise);
    CHECK(avatar.state().expression.surprise == 1.0F); CHECK(avatar.state().expression.interest == 0.25F);
    avatar.set_emotion(Emotion::Empathy); CHECK(avatar.state().expression.empathy == 1.0F);
    CHECK(avatar.state().expression.surprise == 0.0F);
    avatar.set_emotion(Emotion::Interest); CHECK(avatar.state().expression.interest == 1.0F);
    avatar.set_emotion(Emotion::Fatigue); CHECK(avatar.state().expression.fatigue == 1.0F);
    avatar.set_emotion(Emotion::Motivation); CHECK(avatar.state().expression.motivation == 1.0F);
    avatar.set_emotion(Emotion::Curiosity); CHECK(avatar.state().expression.curiosity == 1.0F);
    CHECK(avatar.state().expression.interest == 0.55F);
    avatar.set_emotion(Emotion::Neutral); CHECK(avatar.state().expression.curiosity == 0.0F);
    CHECK(avatar.state().expression.interest == 0.0F);
}
void emotions_map_to_bounded_facial_morph_channels() {
    AvatarController avatar; avatar.set_emotion(Emotion::Happy);
    CHECK(avatar.state().face.mouth_smile_left > 0.7F);
    CHECK(avatar.state().face.mouth_smile_right == avatar.state().face.mouth_smile_left);
    CHECK(avatar.state().face.mouth_frown_left == 0.0F);
    avatar.set_emotion(Emotion::Sad); CHECK(avatar.state().face.mouth_frown_left > 0.5F);
    CHECK(avatar.state().face.brow_inner_up_left > 0.5F);
    avatar.set_emotion(Emotion::Fatigue);
    CHECK(avatar.state().face.eye_blink_left == 0.0F);
    CHECK(avatar.state().face.eye_blink_right == 0.0F);
    CHECK(avatar.state().face.brow_down_left > 0.1F);
    CHECK(avatar.state().face.brow_down_right > 0.1F);
    avatar.set_emotion(Emotion::Surprise); CHECK(avatar.state().face.jaw_open > 0.3F);
    CHECK(avatar.state().face.jaw_open <= 1.0F);
}
void speech_level_drives_jaw_and_resets_outside_speaking() {
    AvatarController avatar; avatar.set_activity(Activity::Speaking); CHECK(avatar.set_speech_level(0.65F));
    CHECK(std::abs(avatar.state().face.jaw_open - 0.65F) < 0.0001F);
    avatar.set_activity(Activity::Idle); CHECK(avatar.state().face.jaw_open == 0.0F);
    avatar.set_emotion(Emotion::Happy); CHECK(avatar.state().face.mouth_smile_left > 0.0F);
    avatar.set_enabled(false); CHECK(avatar.state().face.mouth_smile_left == 0.0F);
}
void tongue_pose_rejects_invalid_values_and_updates_all_channels() {
    AvatarController avatar;
    CHECK(avatar.set_tongue_pose(0.1F, 0.2F, 0.3F, 0.4F));
    CHECK(std::abs(avatar.state().face.tongue_out - 0.1F) < 0.0001F);
    CHECK(std::abs(avatar.state().face.tongue_up - 0.2F) < 0.0001F);
    CHECK(std::abs(avatar.state().face.tongue_down - 0.3F) < 0.0001F);
    CHECK(std::abs(avatar.state().face.tongue_curl - 0.4F) < 0.0001F);
    CHECK(!avatar.set_tongue_pose(-0.1F, 0.0F, 0.0F, 0.0F));
    CHECK(!avatar.set_tongue_pose(0.0F, 1.1F, 0.0F, 0.0F));
    CHECK(!avatar.set_tongue_pose(0.0F, 0.0F, std::nanf(""), 0.0F));
    CHECK(!avatar.set_tongue_pose(0.0F, 0.0F, 0.0F, 2.0F));
}
void cheek_puff_channels_are_bounded_and_independent() {
    AvatarController avatar;
    CHECK(avatar.set_cheek_puff(0.25F, 0.75F));
    CHECK(std::abs(avatar.state().face.cheek_puff_left - 0.25F) < 0.0001F);
    CHECK(std::abs(avatar.state().face.cheek_puff_right - 0.75F) < 0.0001F);
    CHECK(!avatar.set_cheek_puff(-0.1F, 0.0F));
    CHECK(!avatar.set_cheek_puff(0.0F, 1.1F));
    CHECK(!avatar.set_cheek_puff(std::nanf(""), 0.0F));
}
void asset_uri_is_bounded() {
    AvatarController avatar; CHECK(!avatar.set_asset_uri(std::string(2049, 'a')));
    CHECK(avatar.set_asset_uri("file:///avatar.glb"));
}
}
int main() {
    default_state_is_safe(); three_d_requires_asset(); lip_sync_is_gated_by_speaking_state();
    invalid_audio_levels_are_rejected(); disabling_voice_or_avatar_silences_lip_sync();
    emotion_and_wind_state_are_bounded(); all_eight_emotion_channels_are_independent_and_reset();
    emotions_map_to_bounded_facial_morph_channels(); speech_level_drives_jaw_and_resets_outside_speaking();
    tongue_pose_rejects_invalid_values_and_updates_all_channels();
    cheek_puff_channels_are_bounded_and_independent();
    asset_uri_is_bounded();
    if (failures != 0) { std::cerr << failures << " avatar tests failed\n"; return 1; }
    std::cout << "All avatar controller tests passed\n"; return 0;
}
