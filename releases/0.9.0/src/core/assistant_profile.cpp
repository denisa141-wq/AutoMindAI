#include "core/assistant_profile.hpp"
#include "common/error.hpp"
#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

namespace automind::core {
namespace {
template <std::size_t N>
bool one_of(const std::string& value, const std::array<std::string_view, N>& choices) {
    return std::find(choices.begin(), choices.end(), value) != choices.end();
}
common::Result<void> invalid(std::string message) {
    return common::Result<void>::failure(common::Error::make(
        common::ErrorCode::InvalidArgument, std::move(message)));
}
}

common::Result<AssistantProfile> AssistantProfile::from_config(const Config& config) {
    AssistantProfile p;
    p.name = config.get("assistant.name", p.name);
    p.language = config.get("assistant.language", p.language);
    p.avatar_gender = config.get("assistant.avatar_gender", p.avatar_gender);
    p.avatar_style = config.get("assistant.avatar_style", p.avatar_style);
    p.voice_id = config.get("assistant.voice_id", p.voice_id);
    p.voice_style = config.get("assistant.voice_style", p.voice_style);
    p.communication_style = config.get("assistant.communication_style", p.communication_style);

    const auto speech = config.get("assistant.speech_enabled", "true");
    if (speech == "true" || speech == "1") p.speech_enabled = true;
    else if (speech == "false" || speech == "0") p.speech_enabled = false;
    else return common::Result<AssistantProfile>::failure(common::Error::make(
        common::ErrorCode::Parse, "assistant.speech_enabled must be true/false or 1/0"));

    auto valid = p.validate();
    if (!valid) return common::Result<AssistantProfile>::failure(valid.error());
    return common::Result<AssistantProfile>::success(std::move(p));
}

common::Result<void> AssistantProfile::validate() const {
    if (name.empty() || name.size() > 48) return invalid("assistant.name must contain 1 to 48 characters");
    if (language.empty() || language.size() > 16) return invalid("assistant.language must contain 1 to 16 characters");
    if (!one_of(avatar_gender, std::array<std::string_view, 3>{"male", "female", "neutral"}))
        return invalid("assistant.avatar_gender must be male, female or neutral");
    if (!one_of(avatar_style, std::array<std::string_view, 4>{"realistic-3d", "stylized-3d", "2d", "minimal"}))
        return invalid("assistant.avatar_style must be realistic-3d, stylized-3d, 2d or minimal");
    if (voice_id.empty() || voice_id.size() > 64) return invalid("assistant.voice_id must contain 1 to 64 characters");
    if (!one_of(voice_style, std::array<std::string_view, 4>{"calm", "neutral", "energetic", "soft"}))
        return invalid("assistant.voice_style must be calm, neutral, energetic or soft");
    if (!one_of(communication_style, std::array<std::string_view, 4>{"technical", "concise", "detailed", "friendly"}))
        return invalid("assistant.communication_style must be technical, concise, detailed or friendly");
    return common::Result<void>::success();
}
} // namespace automind::core
